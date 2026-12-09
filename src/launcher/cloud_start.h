#ifndef LAUNCHER_CLOUD_START_H_
#define LAUNCHER_CLOUD_START_H_

// The launcher's cloud saves before the game: the folder the game plays for this username, and its sync with
// nfsu2.xyz on a worker thread.

#include "../cloud/folder.h"
#include <string>

namespace ug2 { namespace launcher {

struct CloudPlan
{
    bool on = false;            // cloud_saves, with a username
    std::string folder;         // the user's cloud save folder
    std::string name;
    bool sync = false;          // online features on and a passphrase
    std::string skip;           // why it is not synced
};
// From the cfg; writes or removes the game's session file.
CloudPlan planCloud(const std::string& gameFolder, const std::string& cfgText, const std::string& name);

}}

#ifdef NFSU_LAUNCHER_NET
#include "../cloud/vault.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace ug2 { namespace launcher {

// startUp, then resolve after a Conflict, on threads.
class CloudSync
{
public:
    // seedFrom: the offline save folder, for an empty cloud.
    CloudSync(const std::string& folder, const cloud::Server& server, const std::string& passphraseText,
              cloud::Random random, const std::string& seedFrom = std::string());
    ~CloudSync();
    void start();
    void resolve(bool keepHere);
    bool done() const { return m_done.load(); }
    cloud::Report report();
    // Ends a transfer under way; nothing more is written here.
    void cancel() { m_abort.store(true); }

private:
    void run(bool resolving, bool keepHere);

    const std::string m_folder;
    const std::string m_seedFrom;
    const cloud::Server m_server;
    std::string m_phrase;
    cloud::Random m_random;
    cloud::Keys m_keys;
    bool m_keysMade = false;
    std::unique_ptr<cloud::Transport> m_net;
    std::unique_ptr<cloud::Vault> m_vault;
    std::atomic<bool> m_abort{ false }, m_done{ false };
    std::mutex m_lock;
    cloud::Report m_report;
    std::thread m_thread;
};

}}
#endif

#endif
