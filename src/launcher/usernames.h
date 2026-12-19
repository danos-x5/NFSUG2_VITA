#ifndef LAUNCHER_USERNAMES_H_
#define LAUNCHER_USERNAMES_H_

// The launcher's nfsu2.xyz sign-in: revived_name and revived_passphrase in the cfg, the identity file with the
// passphrase's token, and nfsu2.xyz's word on a name. The check and PBKDF2 are given, so host tests answer for them.

#include "cfgui.h"
#include "online_identity.h"
#include <functional>
#include <mutex>
#include <string>

namespace ug2 { namespace launcher {

enum class Claim { Yours, Free, Taken, NotAllowed, Limited, NoAnswer };
// One question to nfsu2.xyz about a name, with the claim token or "".
typedef std::function<Claim(const std::string& name, const std::string& token)> Checker;
// NeedsBrowser: the passphrase's box is made, but claiming the name wants the browser's captcha.
enum class Created { Yes, NeedsBrowser, Taken, NotAllowed, Limited, NoAnswer, Failed };
// The passphrase's vault box, then its claim of name.
typedef std::function<Created(const std::string& phrase, const std::string& name, std::string* token)> AccountMaker;

// A new passphrase, as the browser makes one.
std::string newPhrase(roam::username::Random random);

const char DefaultServer[] = "nfsu2.xyz";
const size_t AnswerMax = 4096;          // bytes of a /names answer read

// GET /names's answer, by its HTTP status and body.
// The answer's "state" word, or "" without one.
std::string stateOfAnswer(const std::string& body);
Claim claimOfAnswer(long status, const std::string& body);
// https://<server>/names?name=<name>; empty when server is no host name.
std::string namesUrl(const std::string& server, const std::string& name);

class OnlineNames : public cfgui::Usernames
{
public:
    struct Options
    {
        std::string folder;             // the game folder, with the identity file
        std::string cfgPath;
        std::string defaultCfg;         // what a missing cfg starts from
        std::string vitaName;
        roam::username::Random random = nullptr;
        bool network = false;
        identity::Pbkdf2 pbkdf2 = nullptr;
        AccountMaker makeAccount;       // empty: accounts cannot be made in this build
    };
    explicit OnlineNames(const Options& options);
    ~OnlineNames() override;

    // Loads the identity and the cfg's two keys; moves a version 1 name to revived_name.
    bool ensure();
    View view() override;
    void verify() override;
    void choose(const std::string& name) override;
    bool makeNew(std::string* error) override;
    void setPassphrase(const std::string& text) override;
    void createAccount(const std::string& name) override;
    void signIn(const std::string& name, const std::string& phraseText) override;

    // A check still running changes nothing any more.
    void abandon();

    // The worker thread's part: the token when due, then one request when asked.
    bool pending();
    void work(const Checker& check);

private:
    std::string automatic() const;
    bool writeCfg(const char* key, const std::string& value);
    void storeName(const std::string& name);
    void record(const std::string& name, Claim result);
    void saveIdentity();
    void forgetClaim();
    void wipePhrase();
    void answered(const std::string& wanted, Claim result);
    void show();
    void accountWork(const Checker& check);
    void keepAccount(const std::string& name, const std::string& phrase, const std::string& token, bool confirmed);
    void accountAnswered(cfgui::AccountStep step);

    const Options m_o;
    std::mutex m_lock;
    bool m_loaded = false;
    identity::Identity m_identity;
    std::string m_cfgName;              // revived_name
    std::string m_phrase;               // until its token is made
    bool m_makeToken = false;
    unsigned m_phraseChange = 0;        // so a token of an old passphrase is dropped
    cfgui::PassState m_pass = cfgui::PassState::None;
    View m_view;
    std::string m_choose;
    bool m_verify = false;
    bool m_checking = false;
    bool m_unsaved = false;
    unsigned m_change = 0;              // the name's, so a late answer is dropped
    std::string m_shownPhrase;          // revived_passphrase as saved
    std::string m_create;               // a name to make an account for
    std::string m_signInName, m_signInPhrase;
};

}}

#endif
