#ifndef UPDATER_SESSION_H_
#define UPDATER_SESSION_H_

// The update check and install on worker threads, for the tools app (eboot.bin). Vita only.

#include "update.h"
#include <atomic>
#include <string>

namespace ug2 { namespace update {

// update/ in the game folder (ug2::gameFolder).
std::string folder();

// Takes the updater title's journal and removes that title after it ran.
Journal startUp();
bool helperInstalled();
void removeHelper();
std::string readOffered();
void writeOffered(const Version& version);

// Fetches and evaluates the manifest; a valid one's online values go to the game folder's online_set.txt.
Check checkNow(const std::string& url, long timeoutMs, const std::atomic<bool>* abort);
const long CheckTimeoutMs = 10000;

enum class Stage { Idle, Download, Extract, Helper, Ready, Failed, Cancelled };

class Session
{
public:
    ~Session() { finish(); }

    void startCheck(const std::string& url, long timeoutMs = CheckTimeoutMs);
    bool checkDone() const { return m_checkDone.load(); }
    const Check& check() const { return m_check; }       // once checkDone
    unsigned checkMs() const { return m_checkMs; }

    // Installs check's update, fetched from url.
    void startApply(const std::string& url, const Check& check);
    Stage stage() const { return Stage(m_stage.load()); }
    uint64_t done() const { return m_done.load(); }
    uint64_t total() const { return m_total.load(); }
    const std::string& applyError() const { return m_applyError; }  // once Failed
    void cancel();

    // Stops the workers and the network; nothing is left running.
    void finish();
    [[noreturn]] void launchHelper();

private:
    static int checkEntry(unsigned args, void* argp);
    static int applyEntry(unsigned args, void* argp);
    void runCheck();
    void runApply();
    static void join(int& thread);
    bool plainHttp() const { return m_url.compare(0, 7, "http://") == 0; }    // a developer's update_url

    std::string m_url;
    Check m_check;
    std::string m_applyError;
    int m_checkThread = -1, m_applyThread = -1;
    unsigned m_checkMs = 0;
    long m_timeoutMs = CheckTimeoutMs;
    bool m_used = false;                // started a worker, so finish() stops the network
    std::atomic<bool> m_checkDone{ false }, m_abort{ false };
    std::atomic<int> m_stage{ int(Stage::Idle) };
    std::atomic<uint64_t> m_done{ 0 }, m_total{ 0 };
};

}}

#endif
