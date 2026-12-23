#ifndef UG2_ONLINE_IDENTITY_H_
#define UG2_ONLINE_IDENTITY_H_

// The online identity file of the game folder: the nfsu2.xyz claim token made from revived_passphrase, the automatic
// name and the last name check. Shared by the launcher and the game; the token never leaves the file.

#include "../roam/username.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace ug2 { namespace identity {

const char FileName[] = "online_identity.txt";
const int Version = 2;                  // 1: our server's name and Ed25519 key
const size_t SeedBytes = 32;
const size_t PublicBytes = 32;
const size_t SignatureBytes = 64;
const size_t TokenChars = 43;
const unsigned TokenRounds = 100000;
const char TokenSalt[] = "nfsu2-xyz keyphrase saves v1";

// What nfsu2.xyz last said of a name.
enum class Checked { None, Free, Yours, Taken, NotAllowed };

struct Identity
{
    int version = 0;                // of the file; 0: none
    std::string autoName;           // made when the Vita's name is claimed or unusable
    std::string autoBase;           // the Vita's name, as username::base makes it, autoName was made for
    std::string checkedName;
    Checked checked = Checked::None;
    std::string claim;              // the passphrase's token
    std::string claimOf;            // the fingerprint of the passphrase claim was made from
    std::string name;               // a version 1 file's, moved to revived_name; else the name played under
    bool automatic = true;
    std::string base;               // the Vita's user name as an online name; not in the file
    std::string kept;
    bool keptAutomatic = false;
    uint8_t seed[SeedBytes] = {};   // our server's key: dormant, never in a version 2 file
    uint8_t publicKey[PublicBytes] = {};
    bool valid() const { return version != 0; }
};

enum class Loaded { Ok, Missing, Damaged };

std::string fileText(const Identity& identity);
bool parse(const std::string& text, Identity* out);
// The file, or the .tmp of a cut write.
Loaded load(const std::string& folder, Identity* out);
bool save(const std::string& folder, const Identity& identity, std::string* error);
// A new identity, not saved.
Identity make(const std::string& vitaName, roam::username::Random random);
// Loads it or makes one; a damaged file moves aside. A version 1 file stays as read.
bool ensure(const std::string& folder, const std::string& vitaName, roam::username::Random random, Identity* out,
            bool* made, std::string* error);

// The Vita's name as an online name, else the one made for it.
std::string automaticName(const Identity& identity, const std::string& vitaName);
// revived_name when it is a name, else the automatic one.
std::string playName(const std::string& cfgName, bool claimed, const Identity& identity, const std::string& vitaName);

// PBKDF2-HMAC-SHA256; false when it failed.
typedef bool (*Pbkdf2)(const uint8_t* password, size_t passwordBytes, const uint8_t* salt, size_t saltBytes,
                       unsigned rounds, uint8_t* out, size_t outBytes);
// Of a phrase as xyz::phrase makes it.
std::string fingerprint(const std::string& phrase);
// The second 32 bytes in base64url, as the fork and vault.ts make it; empty when it failed.
std::string makeToken(const std::string& phrase, Pbkdf2 pbkdf2);
// The cached token when it is that passphrase's, else empty.
std::string cachedToken(const Identity& identity, const std::string& passphraseText);

// A test name's own key, made from the identity's (dormant).
Identity derived(const Identity& identity, const std::string& name);
void sign(const uint8_t seed[SeedBytes], const uint8_t* data, size_t size, uint8_t signature[SignatureBytes],
          uint8_t publicKey[PublicBytes]);

// System random bytes and the Vita's user name.
void systemRandom(void* out, size_t bytes);
std::string vitaUserName();
// Our server's key for this Vita, the cfg's online_races_key: 64 hex digits of its seed. The game and the launcher
// prove names with it, so both must use the same.
const char RaceKeyName[] = "online_races_key";
bool parseRaceKey(const std::string& text, uint8_t seed[SeedBytes]);
std::string raceKeyText(const uint8_t seed[SeedBytes]);

}}

#endif
