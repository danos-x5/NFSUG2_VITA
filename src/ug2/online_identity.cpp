// The online identity's file: text lines, a checksum over them, written to .tmp and renamed.

#include "online_identity.h"
#include "../roam/xyzphrase.h"
#include "../updater/monocypher/monocypher-ed25519.h"
#include "../updater/monocypher/monocypher.h"
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace ug2 { namespace identity {

namespace
{

const char Header[] = "# The nfsu2.xyz key made from your passphrase. Anyone with this file can play under your claimed name: "
                      "never share it.\nnfsu2-online-identity=2\n";
const size_t FileMax = 4096;
const char FingerprintKey[] = "NFSU2 Vita passphrase fingerprint";
const size_t FingerprintBytes = 16;
const char* const CheckedNames[] = { "", "free", "yours", "taken", "not_allowed" };

std::string hex(const uint8_t* bytes, size_t n)
{
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < n; ++i)
    {
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
    }
    return out;
}

bool unhex(const std::string& text, uint8_t* out, size_t n)
{
    if (text.size() != 2 * n)
        return false;
    for (size_t i = 0; i < 2 * n; ++i)
    {
        const char c = text[i];
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0)
            return false;
        out[i / 2] = uint8_t(i % 2 ? (out[i / 2] << 4 | v) : v);
    }
    return true;
}

bool isHex(const std::string& text, size_t n)
{
    uint8_t bytes[64];
    return n <= sizeof(bytes) && unhex(text, bytes, n);
}

bool isToken(const std::string& text)
{
    if (text.size() != TokenChars)
        return false;
    for (char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    return true;
}

std::string base64url(const uint8_t* bytes, size_t n)
{
    static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    for (size_t i = 0; i < n; i += 3)
    {
        const uint32_t v = uint32_t(bytes[i]) << 16 | (i + 1 < n ? uint32_t(bytes[i + 1]) << 8 : 0) |
                           (i + 2 < n ? bytes[i + 2] : 0);
        const size_t chars = i + 2 < n ? 4 : i + 1 < n ? 3 : 2;
        for (size_t c = 0; c < chars; ++c)
            out += letters[(v >> (18 - 6 * c)) & 63];
    }
    return out;
}

std::string checksum(const std::string& text)
{
    uint8_t hash[8];
    crypto_blake2b(hash, sizeof(hash), reinterpret_cast<const uint8_t*>(text.data()), text.size());
    return hex(hash, sizeof(hash));
}

void publicOf(Identity* identity)
{
    uint8_t seed[SeedBytes], secret[64];
    memcpy(seed, identity->seed, sizeof(seed));
    crypto_ed25519_key_pair(secret, identity->publicKey, seed);
    crypto_wipe(secret, sizeof(secret));
}

bool readAll(const std::string& path, std::string* text)
{
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
        return false;
    char buffer[1024];
    size_t got;
    while (text->size() <= FileMax && (got = fread(buffer, 1, sizeof(buffer), file)) > 0)
        text->append(buffer, got);
    crypto_wipe(buffer, sizeof(buffer));
    const bool ok = !ferror(file);
    fclose(file);
    return ok;
}

bool exists(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0;
}

Loaded loadFile(const std::string& path, Identity* out)
{
    if (!exists(path))
        return Loaded::Missing;
    std::string text;
    const bool ok = readAll(path, &text) && parse(text, out);
    crypto_wipe(&text[0], text.size());
    return ok ? Loaded::Ok : Loaded::Damaged;
}

// Names of up to 24 characters were allowed once.
bool readable(const std::string& name)
{
    return roam::username::check(name, true) == roam::username::Rule::Ok;
}

// A damaged file moves to a free name.
bool setAside(const std::string& path)
{
    for (int i = 1; i < 1000; ++i)
    {
        const std::string to = path + ".damaged" + std::to_string(i);
        if (!exists(to))
            return rename(path.c_str(), to.c_str()) == 0;
    }
    return false;
}

bool checkedOf(const std::string& text, Checked* out)
{
    for (int i = 1; i < int(sizeof(CheckedNames) / sizeof(CheckedNames[0])); ++i)
        if (text == CheckedNames[i])
        {
            *out = Checked(i);
            return true;
        }
    return false;
}

}

std::string fileText(const Identity& identity)
{
    std::string text = Header;
    if (!identity.autoName.empty())
        text += "auto_name=" + identity.autoName + "\nauto_base=" + identity.autoBase + "\n";
    if (!identity.checkedName.empty() && identity.checked != Checked::None)
        text += "checked_name=" + identity.checkedName + "\nchecked=" + CheckedNames[int(identity.checked)] + "\n";
    if (!identity.claim.empty())
        text += "claim=" + identity.claim + "\nclaim_of=" + identity.claimOf + "\n";
    return text + "check=" + checksum(text) + "\n";
}

bool parse(const std::string& text, Identity* out)
{
    Identity found;
    bool seed = false, checked = false, bad = false;
    for (size_t at = 0; at < text.size() && !checked;)
    {
        const size_t end = text.find('\n', at);
        if (end == std::string::npos)
            return false;
        const std::string line = text.substr(at, end - at);
        const size_t equals = line.find('=');
        const std::string key = equals == std::string::npos ? "" : line.substr(0, equals);
        const std::string value = equals == std::string::npos ? "" : line.substr(equals + 1);
        if (key == "nfsu2-online-identity")
            found.version = value == "1" ? 1 : value == "2" ? 2 : 0;
        else if (key == "name")
            found.name = value;
        else if (key == "automatic")
            found.automatic = value == "1";
        else if (key == "kept")
            found.kept = value;
        else if (key == "kept_automatic")
            found.keptAutomatic = value == "1";
        else if (key == "seed")
            seed = unhex(value, found.seed, SeedBytes);
        else if (key == "auto_name")
            found.autoName = value;
        else if (key == "auto_base")
            found.autoBase = value;
        else if (key == "checked_name")
            found.checkedName = value;
        else if (key == "checked")
            bad |= !checkedOf(value, &found.checked);
        else if (key == "claim")
            found.claim = value;
        else if (key == "claim_of")
            found.claimOf = value;
        else if (key == "check")
        {
            if (value != checksum(text.substr(0, at)))
                return false;
            checked = true;
        }
        at = end + 1;
    }
    if (!found.version || !checked || bad)
        return false;
    if (found.version == 1)
    {
        if (!seed || !readable(found.name))
            return false;
        if (!readable(found.kept))
            found.kept.clear();
        publicOf(&found);
    }
    else
    {
        const bool autoOk = found.autoName.empty() ? found.autoBase.empty()
                                                   : roam::username::check(found.autoName) == roam::username::Rule::Ok;
        const bool checkOk = found.checkedName.empty() == (found.checked == Checked::None) &&
                             (found.checkedName.empty() || readable(found.checkedName));
        const bool claimOk = found.claim.empty() ? found.claimOf.empty()
                                                 : isToken(found.claim) && isHex(found.claimOf, FingerprintBytes);
        if (!autoOk || !checkOk || !claimOk || !found.name.empty())
            return false;
    }
    *out = found;
    return true;
}

Loaded load(const std::string& folder, Identity* out)
{
    const std::string path = folder + "/" + FileName;
    const Loaded main = loadFile(path, out);
    if (main == Loaded::Ok || loadFile(path + ".tmp", out) == Loaded::Ok)
        return Loaded::Ok;
    return main;
}

bool save(const std::string& folder, const Identity& identity, std::string* error)
{
    const std::string path = folder + "/" + FileName, temporary = path + ".tmp";
    std::string text = fileText(identity);
    FILE* file = fopen(temporary.c_str(), "wb");
    bool ok = file && fwrite(text.data(), 1, text.size(), file) == text.size();
    crypto_wipe(&text[0], text.size());
    if (file)
    {
        ok = fflush(file) == 0 && ok;
        ok = fsync(fileno(file)) == 0 && ok;
        ok = fclose(file) == 0 && ok;
    }
    if (ok && rename(temporary.c_str(), path.c_str()) != 0)
        // The Vita refuses to rename over an existing file; load takes the .tmp if this is cut off here.
        ok = remove(path.c_str()) == 0 && rename(temporary.c_str(), path.c_str()) == 0;
    if (!ok && error)
        *error = "writing " + path + " failed";
    return ok;
}

Identity make(const std::string& vitaName, roam::username::Random random)
{
    Identity identity;
    identity.version = Version;
    identity.base = roam::username::base(vitaName);
    if (identity.base == roam::username::Fallback)
    {
        identity.autoName = roam::username::automatic(vitaName, random);
        identity.autoBase = identity.base;
    }
    random(identity.seed, SeedBytes);
    publicOf(&identity);
    return identity;
}

bool ensure(const std::string& folder, const std::string& vitaName, roam::username::Random random, Identity* out,
            bool* made, std::string* error)
{
    *made = false;
    const Loaded loaded = load(folder, out);
    if (loaded == Loaded::Ok)
    {
        out->base = roam::username::base(vitaName);
        return true;
    }
    const std::string path = folder + "/" + FileName;
    if (loaded == Loaded::Damaged && !setAside(path))
    {
        *out = Identity();
        *error = path + " is damaged and cannot be moved";
        return false;
    }
    const Identity fresh = make(vitaName, random);
    if (!save(folder, fresh, error))
    {
        *out = Identity();
        return false;
    }
    *out = fresh;
    *made = true;
    return true;
}

std::string automaticName(const Identity& identity, const std::string& vitaName)
{
    const std::string base = roam::username::base(vitaName);
    return !identity.autoName.empty() && identity.autoBase == base ? identity.autoName : base;
}

std::string playName(const std::string& cfgName, bool claimed, const Identity& identity, const std::string& vitaName)
{
    if (!cfgName.empty() && roam::username::check(cfgName, claimed) == roam::username::Rule::Ok)
        return cfgName;
    return automaticName(identity, vitaName);
}

std::string fingerprint(const std::string& phrase)
{
    uint8_t hash[FingerprintBytes];
    crypto_blake2b_keyed(hash, sizeof(hash), reinterpret_cast<const uint8_t*>(FingerprintKey), sizeof(FingerprintKey) - 1,
                         reinterpret_cast<const uint8_t*>(phrase.data()), phrase.size());
    return hex(hash, sizeof(hash));
}

std::string makeToken(const std::string& phrase, Pbkdf2 pbkdf2)
{
    uint8_t bits[64];
    if (phrase.empty() || !pbkdf2 ||
        !pbkdf2(reinterpret_cast<const uint8_t*>(phrase.data()), phrase.size(),
                reinterpret_cast<const uint8_t*>(TokenSalt), sizeof(TokenSalt) - 1, TokenRounds, bits, sizeof(bits)))
        return std::string();
    const std::string token = base64url(bits + 32, 32);
    crypto_wipe(bits, sizeof(bits));
    return token;
}

std::string cachedToken(const Identity& identity, const std::string& passphraseText)
{
    std::string phrase = roam::xyz::phrase(passphraseText);
    const bool ours = !phrase.empty() && isToken(identity.claim) && identity.claimOf == fingerprint(phrase);
    if (!phrase.empty())
        crypto_wipe(&phrase[0], phrase.size());
    return ours ? identity.claim : std::string();
}

Identity derived(const Identity& identity, const std::string& name)
{
    const std::string text = "NFSU2 Vita test name " + roam::username::folded(name);
    Identity test;
    test.version = Version;
    test.name = name;
    test.automatic = false;
    crypto_blake2b_keyed(test.seed, SeedBytes, identity.seed, SeedBytes, reinterpret_cast<const uint8_t*>(text.data()),
                         text.size());
    publicOf(&test);
    return test;
}

void sign(const uint8_t seed[SeedBytes], const uint8_t* data, size_t size, uint8_t signature[SignatureBytes],
          uint8_t publicKey[PublicBytes])
{
    uint8_t copy[SeedBytes], secret[64];
    memcpy(copy, seed, sizeof(copy));
    crypto_ed25519_key_pair(secret, publicKey, copy);
    crypto_ed25519_sign(signature, secret, data, size);
    crypto_wipe(secret, sizeof(secret));
}

bool parseRaceKey(const std::string& text, uint8_t seed[SeedBytes])
{
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    if (text.size() != 2 * SeedBytes)
        return false;
    for (size_t i = 0; i < SeedBytes; ++i)
    {
        const int hi = hex(text[2 * i]), lo = hex(text[2 * i + 1]);
        if (hi < 0 || lo < 0)
            return false;
        seed[i] = uint8_t(hi << 4 | lo);
    }
    return true;
}

std::string raceKeyText(const uint8_t seed[SeedBytes])
{
    char made[2 * SeedBytes + 1];
    for (size_t i = 0; i < SeedBytes; ++i)
        snprintf(made + 2 * i, 3, "%02x", seed[i]);
    return made;
}

}}
