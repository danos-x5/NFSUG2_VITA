// Manifest format: "key: value" lines (format, title_id, version, vpk_url, vpk_size, vpk_sha256, notes, online_min,
// online_set), then a last line "signature: " with the Ed25519 signature of every byte before it, in hex.

#include "update.h"
#include "monocypher/monocypher-ed25519.h"
#include <platform/sha256.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ug2 { namespace update {

namespace
{

int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

bool lowerHex(const std::string& s, size_t digits)
{
    if (s.size() != digits)
        return false;
    for (char c : s)
        if (hexDigit(c) < 0)
            return false;
    return true;
}

bool parseNumber(const std::string& s, size_t maxDigits, uint64_t* out)
{
    if (s.empty() || s.size() > maxDigits || (s.size() > 1 && s[0] == '0'))
        return false;
    uint64_t n = 0;
    for (char c : s)
    {
        if (c < '0' || c > '9')
            return false;
        n = n * 10 + uint64_t(c - '0');
    }
    *out = n;
    return true;
}

bool fail(std::string* error, const std::string& text)
{
    if (error)
        *error = text;
    return false;
}

}

bool parseVersion(const std::string& text, Version* out)
{
    uint64_t parts[3];
    size_t pos = 0;
    for (int i = 0; i < 3; ++i)
    {
        const size_t end = i < 2 ? text.find('.', pos) : text.size();
        if (end == std::string::npos || !parseNumber(text.substr(pos, end - pos), 5, &parts[i]) || parts[i] > 65535)
            return false;
        pos = end + 1;
    }
    out->major = int(parts[0]);
    out->minor = int(parts[1]);
    out->patch = int(parts[2]);
    return true;
}

int compare(const Version& a, const Version& b)
{
    if (a.major != b.major)
        return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor)
        return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch)
        return a.patch < b.patch ? -1 : 1;
    return 0;
}

std::string toString(const Version& v)
{
    return std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
}

bool splitSigned(const std::string& text, std::string* body, std::vector<uint8_t>* signature, std::string* error)
{
    static const char Prefix[] = "signature: ";
    if (text.size() > ManifestMaxBytes)
        return fail(error, "manifest larger than 16 KB");
    size_t end = text.size();
    if (end && text[end - 1] == '\n')
        --end;
    const size_t start = text.rfind('\n', end ? end - 1 : 0);
    const size_t lineStart = start == std::string::npos ? 0 : start + 1;
    const std::string line = text.substr(lineStart, end - lineStart);
    if (line.compare(0, sizeof(Prefix) - 1, Prefix) != 0 || !lowerHex(line.substr(sizeof(Prefix) - 1), 128))
        return fail(error, "no signature line at the end");
    signature->resize(64);
    for (size_t i = 0; i < 64; ++i)
        (*signature)[i] = uint8_t(hexDigit(line[sizeof(Prefix) - 1 + 2 * i]) << 4 | hexDigit(line[sizeof(Prefix) + 2 * i]));
    *body = text.substr(0, lineStart);
    return true;
}

bool parseManifest(const std::string& body, Manifest* out, std::string* error)
{
    Manifest m;
    bool format = false, title = false, version = false, url = false, size = false, sha = false, onlineMin = false,
         onlineSet = false;
    size_t pos = 0;
    while (pos < body.size())
    {
        size_t end = body.find('\n', pos);
        if (end == std::string::npos)
            end = body.size();
        std::string line = body.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        const size_t colon = line.find(": ");
        if (colon == std::string::npos || colon == 0)
            return fail(error, "malformed line: " + line.substr(0, 40));
        const std::string key = line.substr(0, colon), value = line.substr(colon + 2);
        for (char c : key)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                return fail(error, "malformed key: " + key.substr(0, 40));
        auto once = [&](bool& seen) {
            if (seen)
                return false;
            seen = true;
            return true;
        };
        if (key == "notes")
        {
            if (m.notes.size() >= NotesMaxLines || value.size() > 600)
                return fail(error, "release notes too long");
            m.notes.push_back(value);
        }
        else if (key == "format")
        {
            if (!once(format) || value != "1")
                return fail(error, "unsupported manifest format " + value.substr(0, 20));
        }
        else if (key == "title_id")
        {
            if (!once(title))
                return fail(error, "title_id given twice");
            m.titleId = value;
        }
        else if (key == "version")
        {
            if (!once(version) || !parseVersion(value, &m.version))
                return fail(error, "bad version " + value.substr(0, 20));
        }
        else if (key == "vpk_url")
        {
            const bool scheme = value.compare(0, 8, "https://") == 0 || value.compare(0, 7, "http://") == 0;
            if (!once(url) || !scheme || value.size() > 512 || value.find_first_of(" \t\"<>\\") != std::string::npos)
                return fail(error, "bad vpk_url");
            m.vpkUrl = value;
        }
        else if (key == "vpk_size")
        {
            if (!once(size) || !parseNumber(value, 12, &m.vpkSize) || m.vpkSize == 0 || m.vpkSize > VpkMaxBytes)
                return fail(error, "bad vpk_size " + value.substr(0, 20));
        }
        else if (key == "vpk_sha256")
        {
            if (!once(sha) || !lowerHex(value, 64))
                return fail(error, "bad vpk_sha256");
            m.vpkSha256 = value;
        }
        else if (key == "online_min")
        {
            Version v;
            if (!once(onlineMin) || !parseVersion(value, &v))
                return fail(error, "bad online_min " + value.substr(0, 20));
            m.onlineMin = value;
        }
        else if (key == "online_set")
        {
            uint64_t n = 0;
            if (!once(onlineSet) || !parseNumber(value, 6, &n) || n == 0)
                return fail(error, "bad online_set " + value.substr(0, 20));
            m.onlineSet = int(n);
        }
    }
    if (!(format && title && version && url && size && sha))
        return fail(error, "manifest is missing a field");
    *out = m;
    return true;
}

bool verifySignature(const std::string& body, const std::vector<uint8_t>& signature, const uint8_t publicKey[32])
{
    return signature.size() == 64 &&
           crypto_ed25519_check(signature.data(), publicKey, reinterpret_cast<const uint8_t*>(body.data()),
                                body.size()) == 0;
}

Check evaluate(const std::string& text, const char* currentVersion, const uint8_t publicKey[32])
{
    Check result;
    std::string body;
    std::vector<uint8_t> signature;
    Version current;
    if (!parseVersion(currentVersion ? currentVersion : "", &current))
    {
        result.error = std::string("this build's version is not X.Y.Z: ") + (currentVersion ? currentVersion : "");
        return result;
    }
    if (!splitSigned(text, &body, &signature, &result.error))
        return result;
    if (!verifySignature(body, signature, publicKey))
    {
        result.error = "the manifest's signature does not match the update key";
        return result;
    }
    if (!parseManifest(body, &result.manifest, &result.error))
        return result;
    if (result.manifest.titleId != TitleId)
    {
        result.error = "the manifest is for " + result.manifest.titleId.substr(0, 20);
        return result;
    }
    result.verdict = compare(result.manifest.version, current) > 0 ? Verdict::Available : Verdict::UpToDate;
    return result;
}

std::string sha256File(const std::string& path)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return std::string();
    pf::Sha256 hash;
    std::vector<uint8_t> buffer(256 * 1024);
    size_t n;
    while ((n = fread(buffer.data(), 1, buffer.size(), f)) > 0)
        hash.update(buffer.data(), n);
    const bool failed = ferror(f) != 0;
    fclose(f);
    return failed ? std::string() : hash.hex();
}

bool offerDue(const std::string& offeredText, const Version& available)
{
    std::string text = offeredText;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
        text.pop_back();
    Version offered;
    return !parseVersion(text, &offered) || compare(offered, available) != 0;
}

Journal parseJournal(const std::string& log)
{
    Journal journal;
    if (log.empty())
        return journal;
    journal.outcome = Outcome::Interrupted;
    size_t pos = 0;
    while (pos < log.size())
    {
        size_t end = log.find('\n', pos);
        if (end == std::string::npos)
            end = log.size();
        const std::string line = log.substr(pos, end - pos);
        pos = end + 1;
        if (line.compare(0, 6, "FAIL: ") == 0)
        {
            const size_t a = line.find(" | "), b = a == std::string::npos ? a : line.find(" | ", a + 3);
            journal.outcome = Outcome::Failed;
            journal.message = a == std::string::npos ? line.substr(6, 200) : line.substr(a + 3, std::min<size_t>(b - a - 3, 200));
        }
        else if (line.find("Updater SUCCESS") != std::string::npos && journal.outcome != Outcome::Failed)
            journal.outcome = Outcome::Succeeded;
    }
    return journal;
}

std::string journalNotice(const Journal& journal, const char* currentVersion, const std::string& folder)
{
    switch (journal.outcome)
    {
    case Outcome::None:
        return std::string();
    case Outcome::Succeeded:
        return std::string("Updated to version ") + (currentVersion ? currentVersion : "") + ".";
    case Outcome::Failed:
        return "The last update failed: " + journal.message + ". NFSU2VITA.vpk in " + folder +
               " can be installed with VitaShell.";
    case Outcome::Interrupted:
        return "The last update did not finish. Its log is " + folder + "/updater.log.";
    }
    return std::string();
}

}}
