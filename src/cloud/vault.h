#ifndef CLOUD_VAULT_H_
#define CLOUD_VAULT_H_

// nfsu2.xyz's /vault for one cloud save folder: the passphrase's keys, the sealed box, and the start-up and
// after-save syncs over a given HTTP exchange.

#include "folder.h"
#include <atomic>
#include <utility>

namespace ug2 { namespace cloud {

const size_t MaxBox = 256 << 10;        // what the server takes
const size_t MaxPlain = 64 << 20;
const char DefaultServer[] = "nfsu2.xyz";
const char ServerKey[] = "cloud_saves_server";

struct Server
{
    std::string host;
    uint16_t port = 443;
    bool secure = true;
};
// "host[:port]", "https://..." or "http://..." (a local test server).
bool parseServer(const std::string& text, Server* server);
// Its /vault URL.
std::string vaultUrl(const Server& server);

struct Keys
{
    uint8_t key[32] = {};       // AES-256-GCM
    std::string token;          // names the box (Bearer)
    std::string box;            // a fingerprint of the token, for State::box
    Keys() {}
    ~Keys();
    Keys(const Keys&) = delete;
    Keys& operator=(const Keys&) = delete;
};
// From revived_passphrase as typed; false without a passphrase.
bool makeKeys(const std::string& passphraseText, Keys* keys);
typedef void (*Random)(void* out, size_t bytes);
bool seal(const Keys& keys, const Bytes& plain, Random random, Bytes* box);
bool unseal(const Keys& keys, const Bytes& box, Bytes* plain);

typedef std::vector<std::pair<std::string, std::string>> Headers;
struct Response
{
    int status = 0;
    std::string etag;
    Bytes body;
};

// One request to the server's /vault; false without an answer.
class Transport
{
public:
    virtual ~Transport() {}
    virtual bool exchange(const char* method, const Headers& headers, const Bytes* body, Response* response,
                          std::string* why) = 0;
};

enum class Result { InSync, Uploaded, Downloaded, Empty, Conflict, KeptHere, TookCloud, Offline, Failed, Cancelled };
const char* resultName(Result result);

struct Report
{
    Result result = Result::Failed;
    std::string why;            // Offline, Failed: in a few words
    std::string kept;           // a download's backup or a conflict's zips
    std::string line;           // as logged
};

class Vault
{
public:
    Vault(const std::string& folder, const Keys& keys, Transport& net, Random random, const char* who,
          const std::atomic<bool>* abort = nullptr);
    // Cloud and folder empty: startUp copies this folder's profiles first.
    void seedFrom(const std::string& folder) { m_seedFrom = folder; }
    // Before the game; Conflict when both sides changed.
    Report startUp();
    // After startUp's Conflict; both sides are kept in kept/.
    Report resolve(bool keepHere);
    // After a save; Conflict, sending nothing, when the cloud changed.
    Report upload();

private:
    enum class Got { Files, None, Same, Error };
    enum class Put { Sent, Other, Error };

    Got get(const std::string& rev, std::vector<Entry>* files, std::string* now, size_t* boxBytes, std::string* why,
            bool* offline);
    Put put(const Local& here, const std::string& rev, std::string* now, std::string* why, bool* offline);
    Headers auth() const;
    bool aborted() const { return m_abort && m_abort->load(); }
    bool known(const State& state) const { return state.box == m_keys.box && !state.rev.empty(); }
    void saveState(const std::string& rev, const std::string& hash, bool pending, const std::string& after);
    void keepPending(const State& state);
    Report finish(Result result, const std::string& decision, const std::string& why = std::string(),
                  const std::string& kept = std::string());

    const std::string m_folder;
    const Keys& m_keys;
    Transport& m_net;
    Random m_random;
    const char* m_who;
    const std::atomic<bool>* m_abort;
    std::string m_here;                 // the log line's parts
    std::string m_cloud;
    std::vector<Entry> m_theirs;        // a conflict's cloud save
    std::string m_theirsRev;
    std::string m_seedFrom;
};

}}

#endif
