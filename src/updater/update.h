#ifndef UPDATER_UPDATE_H_
#define UPDATER_UPDATE_H_

// The signed update manifest, version rules and the small files of the update folder. No platform calls.

#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace update {

const char TitleId[] = "NFSU2VITA";
const char HelperTitleId[] = "NFSU2UPDT";
const char ManifestName[] = "NFSU2VITA-update.txt";
const char ManifestUrl[] = "https://github.com/danos-x5/NFSUG2_VITA/releases/latest/download/NFSU2VITA-update.txt";
const size_t ManifestMaxBytes = 16 * 1024;
const uint64_t VpkMaxBytes = 256ull * 1024 * 1024;
const size_t NotesMaxLines = 40;

struct Version
{
    int major = 0, minor = 0, patch = 0;
};

// Strict MAJOR.MINOR.PATCH: digits only, no leading zeros, no suffix.
bool parseVersion(const std::string& text, Version* out);
int compare(const Version& a, const Version& b);
std::string toString(const Version& v);

struct Manifest
{
    std::string titleId;
    Version version;
    std::string vpkUrl;
    uint64_t vpkSize = 0;
    std::string vpkSha256;              // 64 lower-case hex digits
    std::vector<std::string> notes;     // release notes, a paragraph a line
    std::string onlineMin;              // online_min: the oldest version that plays online; empty when not given
    int onlineSet = 0;                  // online_set; 0 when not given
};

// The text before the final "signature: <128 hex>" line, and the signature's 64 bytes.
bool splitSigned(const std::string& text, std::string* body, std::vector<uint8_t>* signature, std::string* error);
bool parseManifest(const std::string& body, Manifest* out, std::string* error);
bool verifySignature(const std::string& body, const std::vector<uint8_t>& signature, const uint8_t publicKey[32]);

enum class Verdict { Invalid, UpToDate, Available };

struct Check
{
    Verdict verdict = Verdict::Invalid;
    Manifest manifest;
    std::string error;
};

// Signature, contents and version of a fetched manifest against the running build.
Check evaluate(const std::string& text, const char* currentVersion, const uint8_t publicKey[32]);

// SHA-256 of a file as 64 lower-case hex digits; empty when it cannot be read.
std::string sha256File(const std::string& path);

// The start-up prompt with the screen off: once per new version.
bool offerDue(const std::string& offeredText, const Version& available);

// What the updater title wrote to its log.
enum class Outcome { None, Succeeded, Failed, Interrupted };
struct Journal
{
    Outcome outcome = Outcome::None;
    std::string message;
};
Journal parseJournal(const std::string& log);
// folder: where the update and the journal are.
std::string journalNotice(const Journal& journal, const char* currentVersion, const std::string& folder);

}}

#endif
