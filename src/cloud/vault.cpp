// The cloud saves' /vault protocol (vault.h). Keys, sealing and the requests are the fork
// unclejahjah/NFSUG2Revived-vita's src/platform/cloud_saves.cpp (MIT, THIRD_PARTY.md); the syncs are the port's.
//
// The server keeps one sealed box per passphrase (web/src/app/vault.ts): the passphrase's PBKDF2-SHA-256 (100,000
// rounds, a fixed salt) gives 64 bytes, the first 32 an AES-256-GCM key and the second 32 the token that names the
// box (Bearer, base64url). A box is a version byte (1), a 12-byte IV and the ciphertext with its 16-byte tag; its
// plain text is a raw deflate stream of a zip of the save folder's files (vault_zip.h). A PUT with If-Match
// (the version it follows) or If-None-Match: * (a new passphrase) saves it; a 412 answers with the version that is there.

#include "vault.h"
#include "../roam/xyzphrase.h"
#include <platform/log.h>
#include <platform/sha256.h>

#include <mbedtls/base64.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/platform_util.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace ug2 { namespace cloud {

namespace
{

const char Salt[] = "nfsu2-xyz keyphrase saves v1";    // the key's salt and the box's associated data
const unsigned Rounds = 100000;

std::string base64Url(const uint8_t* data, size_t size)
{
    uint8_t out[96];
    size_t n = 0;
    mbedtls_base64_encode(out, sizeof(out), &n, data, size);
    std::string text;
    for (size_t i = 0; i < n; ++i)
    {
        if (out[i] == '+')
            text += '-';
        else if (out[i] == '/')
            text += '_';
        else if (out[i] != '=')
            text += char(out[i]);
    }
    mbedtls_platform_zeroize(out, sizeof(out));
    return text;
}

std::string sizeText(size_t files, uint64_t bytes, const std::string& hash)
{
    char text[96];
    snprintf(text, sizeof(text), "%u files %llu B #%s", unsigned(files), (unsigned long long)bytes, shortHash(hash).c_str());
    return text;
}

std::vector<Entry> sorted(std::vector<Entry> files)
{
    std::sort(files.begin(), files.end(), [](const Entry& a, const Entry& b) { return a.path < b.path; });
    return files;
}

uint64_t bytesOf(const std::vector<Entry>& files)
{
    uint64_t n = 0;
    for (const Entry& e : files)
        n += e.data.size();
    return n;
}

std::string httpWhy(int status)
{
    return status == 401 ? "wrong passphrase" : status == 413 ? "saves too large" : status == 429 ? "wait a minute"
                         : "server error " + std::to_string(status);
}

}

bool parseServer(const std::string& text, Server* server)
{
    std::string rest = text.empty() ? std::string(DefaultServer) : text;
    server->secure = true;
    if (rest.compare(0, 8, "https://") == 0)
        rest = rest.substr(8);
    else if (rest.compare(0, 7, "http://") == 0)
    {
        rest = rest.substr(7);
        server->secure = false;
    }
    while (!rest.empty() && rest.back() == '/')
        rest.pop_back();
    server->port = server->secure ? 443 : 80;
    const size_t colon = rest.find(':');
    if (colon != std::string::npos)
    {
        const long port = strtol(rest.c_str() + colon + 1, nullptr, 10);
        if (port <= 0 || port > 65535)
            return false;
        server->port = uint16_t(port);
        rest = rest.substr(0, colon);
    }
    for (char c : rest)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-')
            return false;
    server->host = rest;
    return !rest.empty();
}

std::string vaultUrl(const Server& server)
{
    const bool usual = server.port == (server.secure ? 443 : 80);
    return std::string(server.secure ? "https://" : "http://") + server.host +
           (usual ? std::string() : ":" + std::to_string(server.port)) + "/vault";
}

Keys::~Keys()
{
    mbedtls_platform_zeroize(key, sizeof(key));
    if (!token.empty())
        mbedtls_platform_zeroize(&token[0], token.size());
}

bool makeKeys(const std::string& passphraseText, Keys* keys)
{
    std::string phrase = roam::xyz::phrase(passphraseText);
    if (phrase.empty())
        return false;
    uint8_t bits[64];
    const bool ok = mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, reinterpret_cast<const uint8_t*>(phrase.data()),
                                                  phrase.size(), reinterpret_cast<const uint8_t*>(Salt), sizeof(Salt) - 1,
                                                  Rounds, sizeof(bits), bits) == 0;
    mbedtls_platform_zeroize(&phrase[0], phrase.size());
    if (ok)
    {
        memcpy(keys->key, bits, 32);
        keys->token = base64Url(bits + 32, 32);
        const std::string named = "nfsu2vita cloud box " + keys->token;
        keys->box = pf::sha256Hex(reinterpret_cast<const uint8_t*>(named.data()), named.size()).substr(0, 16);
    }
    mbedtls_platform_zeroize(bits, sizeof(bits));
    return ok;
}

bool seal(const Keys& keys, const Bytes& plain, Random random, Bytes* sealed)
{
    Bytes& box = *sealed;
    box.assign(1 + 12 + plain.size() + 16, 0);
    box[0] = 1;
    random(&box[1], 12);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int result = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, keys.key, 256);
    if (result == 0)
        result = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, plain.size(), &box[1], 12,
                                           reinterpret_cast<const uint8_t*>(Salt), sizeof(Salt) - 1, plain.data(),
                                           &box[13], 16, &box[13 + plain.size()]);
    mbedtls_gcm_free(&gcm);
    return result == 0;
}

bool unseal(const Keys& keys, const Bytes& box, Bytes* opened)
{
    if (box.size() < 1 + 12 + 16 || box[0] != 1)
        return false;
    const size_t size = box.size() - 29;
    Bytes& plain = *opened;
    plain.assign(size, 0);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int result = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, keys.key, 256);
    if (result == 0)
        result = mbedtls_gcm_auth_decrypt(&gcm, size, &box[1], 12, reinterpret_cast<const uint8_t*>(Salt), sizeof(Salt) - 1,
                                          &box[13 + size], 16, &box[13], plain.data());
    mbedtls_gcm_free(&gcm);
    return result == 0;
}

const char* resultName(Result result)
{
    switch (result)
    {
    case Result::InSync: return "in sync";
    case Result::Uploaded: return "uploaded";
    case Result::Downloaded: return "downloaded";
    case Result::Empty: return "empty";
    case Result::Conflict: return "both changed";
    case Result::KeptHere: return "kept this Vita's";
    case Result::TookCloud: return "took the cloud's";
    case Result::Offline: return "offline";
    case Result::Failed: return "failed";
    case Result::Cancelled: return "cancelled";
    }
    return "?";
}

Vault::Vault(const std::string& folder, const Keys& keys, Transport& net, Random random, const char* who,
             const std::atomic<bool>* abort)
    :   m_folder(folder), m_keys(keys), m_net(net), m_random(random), m_who(who), m_abort(abort)
{
}

Headers Vault::auth() const
{
    return Headers{ { "Authorization", "Bearer " + m_keys.token } };
}

Vault::Got Vault::get(const std::string& rev, std::vector<Entry>* files, std::string* now, size_t* boxBytes,
                      std::string* why, bool* offline)
{
    Headers headers = auth();
    if (!rev.empty())
        headers.push_back({ "If-None-Match", rev });
    Response r;
    *offline = false;
    if (!m_net.exchange("GET", headers, nullptr, &r, why))
    {
        *offline = true;
        return Got::Error;
    }
    if (r.status == 404)
        return Got::None;
    if (r.status == 304)
        return Got::Same;
    if (r.status != 200 || r.etag.empty())
    {
        *why = httpWhy(r.status);
        return Got::Error;
    }
    Bytes packed, zipBytes;
    if (!unseal(m_keys, r.body, &packed))
    {
        *why = "the cloud save does not open with this passphrase";
        return Got::Error;
    }
    if (!pf::vaultzip::inflate(packed.data(), packed.size(), &zipBytes, MaxPlain) ||
        !pf::vaultzip::unzip(zipBytes, files, MaxPlain))
    {
        *why = "the cloud save is damaged";
        return Got::Error;
    }
    *now = r.etag;
    *boxBytes = r.body.size();
    return Got::Files;
}

Vault::Put Vault::put(const Local& here, const std::string& rev, std::string* now, std::string* why, bool* offline)
{
    *offline = false;
    Bytes box;
    if (!seal(m_keys, pf::vaultzip::deflateStored(pf::vaultzip::zip(here.files)), m_random, &box))
    {
        *why = "sealing failed";
        return Put::Error;
    }
    if (box.size() > MaxBox)
    {
        *why = "saves too large";
        return Put::Error;
    }
    Headers headers = auth();
    headers.push_back(rev.empty() ? std::make_pair(std::string("If-None-Match"), std::string("*"))
                                  : std::make_pair(std::string("If-Match"), rev));
    Response r;
    if (!m_net.exchange("PUT", headers, &box, &r, why))
    {
        *offline = true;
        return Put::Error;
    }
    if (r.status == 412)
        return Put::Other;
    if (r.status < 200 || r.status > 299 || r.etag.empty())
    {
        *why = httpWhy(r.status);
        return Put::Error;
    }
    *now = r.etag;
    return Put::Sent;
}

void Vault::keepPending(const State& state)
{
    if (state.pending)
        return;
    State s = state;
    s.pending = true;
    s.pendingAfter = s.rev;
    if (!writeState(m_folder, s))
        pf::logError("cloud saves: %s/%s not written", m_folder.c_str(), StateName);
}

void Vault::saveState(const std::string& rev, const std::string& hash, bool pending, const std::string& after)
{
    State s;
    s.box = m_keys.box;
    s.rev = rev;
    s.hash = hash;
    s.pending = pending;
    s.pendingAfter = pending ? after : std::string();
    if (!writeState(m_folder, s))
        pf::logError("cloud saves: %s/%s not written", m_folder.c_str(), StateName);
}

Report Vault::finish(Result result, const std::string& decision, const std::string& why, const std::string& kept)
{
    Report r;
    r.result = result;
    r.why = why;
    r.kept = kept;
    r.line = std::string("cloud saves (") + m_who + "): here " + m_here + "; cloud " + m_cloud + "; " + decision +
             (why.empty() ? "" : " (" + why + ")") + (kept.empty() ? "" : ", kept " + kept);
    pf::logInfo("%s", r.line.c_str());
    return r;
}

Report Vault::startUp()
{
    const State state = readState(m_folder);
    const Local here = readLocal(m_folder);
    const bool follows = known(state);
    const bool changedHere = !here.files.empty() && (!follows || state.pending || here.hash != state.hash);
    m_here = sizeText(here.files.size(), here.bytes, here.hash) + (follows ? ", follows " + state.rev : ", follows nothing") +
             (state.pending ? ", upload pending" : "") + (changedHere ? ", changed" : ", unchanged");
    m_cloud = "not asked";
    std::string why, now;
    bool offline = false;
    for (int round = 0; round < 2; ++round)
    {
        if (aborted())
            return finish(Result::Cancelled, "skipped");
        std::vector<Entry> theirs;
        size_t boxBytes = 0;
        Got got = get(follows && round == 0 ? state.rev : std::string(), &theirs, &now, &boxBytes, &why, &offline);
        if (got == Got::Error)
        {
            m_cloud = "no answer";
            return finish(offline ? Result::Offline : Result::Failed, "nothing changed", why);
        }
        std::string emptyRev;
        if (got == Got::Files && theirs.empty())
        {
            got = Got::None;
            emptyRev = now;
        }
        if (got == Got::Files)
        {
            theirs = sorted(theirs);
            const std::string theirsHash = hashOf(theirs);
            m_cloud = now + " " + sizeText(theirs.size(), bytesOf(theirs), theirsHash) + ", box " + std::to_string(boxBytes) + " B";
            if (!here.files.empty() && theirsHash == here.hash)
            {
                saveState(now, here.hash, false, std::string());
                return finish(Result::InSync, "same saves, version recorded");
            }
            if (!here.files.empty() && changedHere)
            {
                m_theirs = theirs;
                m_theirsRev = now;
                return finish(Result::Conflict, "both changed: the player chooses");
            }
            if (aborted())
                return finish(Result::Cancelled, "skipped");
            std::string backup;
            if (!here.files.empty() && (backup = keepZip(m_folder, BackupsName, "saves", here.files, BackupsKept)).empty())
                return finish(Result::Failed, "nothing changed", "the backup was not written");
            if (!restore(m_folder, theirs, here))
                return finish(Result::Failed, "download cut short", "a save file was not written", backup);
            saveState(now, readLocal(m_folder).hash, false, std::string());
            return finish(Result::Downloaded, "download -> here", std::string(), backup);
        }
        if (got == Got::Same)
        {
            m_cloud = state.rev + " unchanged";
            if (!changedHere)
                return finish(Result::InSync, "nothing to do");
        }
        else
            m_cloud = emptyRev.empty() ? "empty" : emptyRev + " with no saves";
        Local mine = here;
        std::string seeded;
        if (got == Got::None && mine.files.empty() && !m_seedFrom.empty())
        {
            const Local usual = readLocal(m_seedFrom);
            if (!usual.files.empty())
            {
                if (aborted())
                    return finish(Result::Cancelled, "skipped");
                if (!restore(m_folder, usual.files, mine))
                    return finish(Result::Failed, "seeding cut short", "a save file was not written");
                mine = readLocal(m_folder);
                seeded = ", seeded from the offline save (" + std::to_string(usual.files.size()) + " files)";
            }
        }
        if (mine.files.empty())
        {
            if (!emptyRev.empty())
                saveState(emptyRev, mine.hash, false, std::string());
            return finish(Result::Empty, "nothing to send");
        }
        if (aborted())
            return finish(Result::Cancelled, "skipped");
        const Put sent = put(mine, got == Got::Same ? state.rev : emptyRev, &now, &why, &offline);
        if (sent == Put::Sent)
        {
            saveState(now, mine.hash, false, std::string());
            return finish(Result::Uploaded, "here -> upload, now " + now + seeded);
        }
        if (sent == Put::Error)
        {
            keepPending(state);
            return finish(offline ? Result::Offline : Result::Failed, "upload pending" + seeded, why);
        }
    }
    return finish(Result::Failed, "nothing changed", "the cloud save kept changing");
}

Report Vault::resolve(bool keepHere)
{
    const Local here = readLocal(m_folder);
    if (m_theirsRev.empty())
    {
        m_here = sizeText(here.files.size(), here.bytes, here.hash);
        m_cloud = "not asked";
        return finish(Result::Failed, "nothing changed", "no conflict to resolve");
    }
    m_here = sizeText(here.files.size(), here.bytes, here.hash);
    m_cloud = m_theirsRev + " " + sizeText(m_theirs.size(), bytesOf(m_theirs), hashOf(m_theirs));
    const std::string cloudZip = keepZip(m_folder, KeptName, "cloud", m_theirs, 0);
    const std::string hereZip = keepZip(m_folder, KeptName, "vita", here.files, 0);
    if (cloudZip.empty() || hereZip.empty())
        return finish(Result::Failed, "nothing changed", "the kept copies were not written");
    const std::string both = cloudZip + " and " + hereZip;
    if (!keepHere)
    {
        if (!restore(m_folder, m_theirs, here))
            return finish(Result::Failed, "took the cloud's, cut short", "a save file was not written", both);
        saveState(m_theirsRev, readLocal(m_folder).hash, false, std::string());
        return finish(Result::TookCloud, "both changed, the player took the cloud's: download -> here", std::string(), both);
    }
    std::string now, why;
    bool offline = false;
    const Put sent = put(here, m_theirsRev, &now, &why, &offline);
    if (sent == Put::Sent)
    {
        saveState(now, here.hash, false, std::string());
        return finish(Result::KeptHere, "both changed, the player kept this Vita's: here -> upload, now " + now,
                      std::string(), both);
    }
    saveState(m_theirsRev, here.hash, true, m_theirsRev);
    return finish(Result::KeptHere, "both changed, the player kept this Vita's: upload pending",
                  sent == Put::Other ? "the cloud save changed again" : why, both);
}

Report Vault::upload()
{
    const State state = readState(m_folder);
    const Local here = readLocal(m_folder);
    const bool follows = known(state);
    m_here = sizeText(here.files.size(), here.bytes, here.hash) + (follows ? ", follows " + state.rev : ", follows nothing");
    m_cloud = "not asked";
    if (here.files.empty())
        return finish(Result::Empty, "nothing to send");
    if (follows && here.hash == state.hash)
    {
        if (state.pending)
            saveState(state.rev, state.hash, false, std::string());
        return finish(Result::InSync, "unchanged since " + state.rev);
    }
    std::string now, why;
    bool offline = false;
    const Put sent = put(here, follows ? state.rev : std::string(), &now, &why, &offline);
    if (sent == Put::Sent)
    {
        m_cloud = "now " + now;
        saveState(now, here.hash, false, std::string());
        return finish(Result::Uploaded, "here -> upload");
    }
    if (sent == Put::Error)
    {
        keepPending(state);
        return finish(offline ? Result::Offline : Result::Failed, "upload pending", why);
    }
    std::vector<Entry> theirs;
    size_t boxBytes = 0;
    const Got got = get(std::string(), &theirs, &now, &boxBytes, &why, &offline);
    if (got == Got::Files)
    {
        theirs = sorted(theirs);
        m_cloud = now + " " + sizeText(theirs.size(), bytesOf(theirs), hashOf(theirs));
        if (hashOf(theirs) == here.hash)
        {
            saveState(now, here.hash, false, std::string());
            return finish(Result::InSync, "the cloud already has these saves, version recorded");
        }
        if (theirs.empty() && put(here, now, &now, &why, &offline) == Put::Sent)
        {
            saveState(now, here.hash, false, std::string());
            return finish(Result::Uploaded, "the cloud had no saves: here -> upload");
        }
    }
    else
        m_cloud = "changed";
    keepPending(state);
    return finish(Result::Conflict, "the cloud save changed meanwhile: nothing sent, the next start asks");
}

}}
