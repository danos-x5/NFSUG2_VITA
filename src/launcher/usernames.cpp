// The nfsu2.xyz username and passphrase's state, shared by the drawing thread and the worker.

#include "usernames.h"
#include "xyz_words.h"
#include "../roam/xyzphrase.h"
#include "../updater/monocypher/monocypher.h"
#include <platform/cfgfile.h>
#include <platform/log.h>

namespace ug2 { namespace launcher {

using cfgui::NameState;
using cfgui::PassState;
using identity::Checked;

namespace
{

NameState stateOf(Claim result)
{
    switch (result)
    {
    case Claim::Yours:
        return NameState::Yours;
    case Claim::Free:
        return NameState::Free;
    case Claim::Taken:
        return NameState::Taken;
    case Claim::NotAllowed:
        return NameState::NotAllowed;
    case Claim::Limited:
        return NameState::Limited;
    case Claim::NoAnswer:
        break;
    }
    return NameState::NoConnection;
}

NameState stateOf(Checked checked)
{
    switch (checked)
    {
    case Checked::Free:
        return NameState::Free;
    case Checked::Yours:
        return NameState::Yours;
    case Checked::Taken:
        return NameState::Taken;
    case Checked::NotAllowed:
        return NameState::NotAllowed;
    case Checked::None:
        break;
    }
    return NameState::Unknown;
}

Checked checkedOf(Claim result)
{
    switch (result)
    {
    case Claim::Yours:
        return Checked::Yours;
    case Claim::Free:
        return Checked::Free;
    case Claim::Taken:
        return Checked::Taken;
    case Claim::NotAllowed:
        return Checked::NotAllowed;
    default:
        return Checked::None;
    }
}

void wipe(std::string& text)
{
    if (!text.empty())
        crypto_wipe(&text[0], text.size());
    text.clear();
}

bool hostCharacter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == ':';
}

}

std::string newPhrase(roam::username::Random random)
{
    const unsigned limit = 65536 / XyzWordCount * XyzWordCount;
    std::string phrase = roam::xyz::PhrasePrefix;
    for (int words = 0; words < roam::xyz::PhraseWords;)
    {
        uint8_t bytes[2];
        random(bytes, sizeof(bytes));
        const unsigned v = bytes[0] | (unsigned(bytes[1]) << 8);
        if (v >= limit)
            continue;
        phrase += std::string("-") + XyzWords[v % XyzWordCount];
        ++words;
    }
    return phrase;
}

std::string stateOfAnswer(const std::string& body)
{
    size_t at = body.find("\"state\"");
    if (at == std::string::npos)
        return std::string();
    at += 7;
    while (at < body.size() && (body[at] == ' ' || body[at] == ':'))
        ++at;
    const size_t end = at < body.size() && body[at] == '"' ? body.find('"', at + 1) : std::string::npos;
    if (end == std::string::npos || end - at > 33)
        return std::string();
    return body.substr(at + 1, end - at - 1);
}

Claim claimOfAnswer(long status, const std::string& body)
{
    if (status == 429)
        return Claim::Limited;
    if (status != 200)
        return Claim::NoAnswer;
    const std::string state = stateOfAnswer(body);
    if (state.empty())
        return Claim::NoAnswer;
    if (state == "free" || state == "default")
        return Claim::Free;
    if (state == "yours" || state == "old")
        return Claim::Yours;
    if (state == "taken")
        return Claim::Taken;
    if (state == "blocked" || state == "invalid")
        return Claim::NotAllowed;
    return Claim::NoAnswer;
}

std::string namesUrl(const std::string& server, const std::string& name)
{
    if (server.empty() || server.find("..") != std::string::npos || server[0] == '.' || server[0] == '-')
        return std::string();
    for (char c : server)
        if (!hostCharacter(c))
            return std::string();
    static const char digits[] = "0123456789ABCDEF";
    std::string query;
    for (unsigned char c : name)
    {
        if (roam::username::character(char(c)))
            query += char(c);
        else
        {
            query += '%';
            query += digits[c >> 4];
            query += digits[c & 15];
        }
    }
    return "https://" + server + "/names?name=" + query;
}

OnlineNames::OnlineNames(const Options& options) : m_o(options)
{
}

OnlineNames::~OnlineNames()
{
    wipePhrase();
}

// Holding the lock, as every private one.
std::string OnlineNames::automatic() const
{
    return identity::automaticName(m_identity, m_o.vitaName);
}

bool OnlineNames::writeCfg(const char* key, const std::string& value)
{
    std::string text;
    const pf::cfgfile::FileState state = pf::cfgfile::readText(m_o.cfgPath.c_str(), &text);
    if (state == pf::cfgfile::FileState::Unreadable)
    {
        m_view.error = m_o.cfgPath + " is unreadable";
        return false;
    }
    if (state == pf::cfgfile::FileState::Missing)
        text = m_o.defaultCfg;
    std::string out = pf::cfgfile::apply(text, { { key, value, value.empty() } });
    const bool ok = pf::cfgfile::writeFile(m_o.cfgPath.c_str(), out);
    wipe(text);
    wipe(out);
    if (!ok)
        m_view.error = "writing " + m_o.cfgPath + " failed";
    return ok;
}

void OnlineNames::storeName(const std::string& name)
{
    const std::string value = name == automatic() ? std::string() : name;
    m_unsaved = !writeCfg("revived_name", value);
    if (!m_unsaved)
        m_cfgName = value;
    ++m_change;
}

void OnlineNames::saveIdentity()
{
    m_unsaved = !identity::save(m_o.folder, m_identity, &m_view.error);
}

void OnlineNames::record(const std::string& name, Claim result)
{
    const Checked checked = checkedOf(result);
    if (checked == Checked::None)
        return;
    m_identity.checkedName = name;
    m_identity.checked = checked;
    saveIdentity();
}

void OnlineNames::forgetClaim()
{
    wipe(m_identity.claim);
    m_identity.claimOf.clear();
    m_identity.checkedName.clear();
    m_identity.checked = Checked::None;
}

void OnlineNames::wipePhrase()
{
    wipe(m_phrase);
}

void OnlineNames::answered(const std::string& wanted, Claim result)
{
    m_view.wanted = wanted;
    m_view.answer = stateOf(result);
    ++m_view.answers;
}

bool OnlineNames::ensure()
{
    std::lock_guard<std::mutex> hold(m_lock);
    if (m_loaded)
        return m_identity.valid();
    bool made = false;
    if (!identity::ensure(m_o.folder, m_o.vitaName, m_o.random, &m_identity, &made, &m_view.error))
    {
        m_unsaved = true;
        show();
        return false;
    }
    m_loaded = true;
    std::string text, phraseText;
    const pf::cfgfile::FileState state = pf::cfgfile::readText(m_o.cfgPath.c_str(), &text);
    if (state == pf::cfgfile::FileState::Missing)
        text = m_o.defaultCfg;
    pf::cfgfile::find(text, "revived_name", &m_cfgName);
    pf::cfgfile::find(text, "revived_passphrase", &phraseText);
    m_shownPhrase = phraseText;
    wipe(text);
    bool changed = false;
    if (m_identity.version == 1)
    {
        const identity::Identity old = m_identity;
        m_identity.version = identity::Version;
        m_identity.name.clear();
        m_identity.kept.clear();
        const bool chosen = !old.automatic && roam::username::check(old.name, true) == roam::username::Rule::Ok;
        if (chosen && m_cfgName.empty() && old.name != automatic() && writeCfg("revived_name", old.name))
        {
            m_cfgName = old.name;
            pf::logInfo("launcher: the online name of %s moves to revived_name", identity::FileName);
        }
        changed = true;
    }
    if (roam::username::base(m_o.vitaName) == roam::username::Fallback && automatic() == roam::username::Fallback)
    {
        m_identity.autoName = roam::username::automatic(m_o.vitaName, m_o.random);
        m_identity.autoBase = roam::username::Fallback;
        changed = true;
    }
    std::string phrase = roam::xyz::phrase(phraseText);
    const bool cached = !m_identity.claim.empty();
    if (phraseText.empty())
    {
        if (cached)
            forgetClaim();
        changed |= cached;
        m_pass = PassState::None;
    }
    else if (phrase.empty())
    {
        m_pass = PassState::Invalid;
        pf::logError("launcher: revived_passphrase is not a passphrase (nfsu2-xyz and 8 words): not used");
    }
    else if (!identity::cachedToken(m_identity, phrase).empty())
        m_pass = PassState::Ready;
    else
    {
        if (cached)
            forgetClaim();
        changed |= cached;
        m_phrase = phrase;
        m_makeToken = true;
        m_pass = m_o.pbkdf2 ? PassState::Making : PassState::Unavailable;
    }
    wipe(phrase);
    wipe(phraseText);
    if (changed)
        saveIdentity();
    show();
    return true;
}

void OnlineNames::show()
{
    View& v = m_view;
    v.name = m_cfgName.empty() ? automatic() : m_cfgName;
    v.automatic = m_cfgName.empty();
    v.cfgName = m_cfgName;
    v.pass = m_pass;
    v.state = m_checking ? NameState::Checking
              : m_identity.checkedName == v.name ? stateOf(m_identity.checked) : NameState::Unknown;
    const bool claimed = m_pass == PassState::Ready || m_pass == PassState::Making;
    std::string problem;
    if (m_unsaved)
        problem = "The online username could not be saved";
    else if (!m_cfgName.empty() && roam::username::check(m_cfgName, claimed) != roam::username::Rule::Ok)
        problem = roam::username::check(m_cfgName, claimed) == roam::username::Rule::Long ? "This username is too long"
                                                                                           : "This username is not allowed";
    else if (v.state == NameState::Taken)
        problem = "This username is claimed by another player";
    else if (v.state == NameState::NotAllowed)
        problem = "This username is not allowed";
    v.problem = problem;
    v.account = m_pass == PassState::Ready && m_identity.checkedName == v.name && m_identity.checked == Checked::Yours;
    v.phrase = m_shownPhrase;
}

cfgui::Usernames::View OnlineNames::view()
{
    std::lock_guard<std::mutex> hold(m_lock);
    return m_view;
}

void OnlineNames::verify()
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    m_view.notice.clear();
    if (there && m_o.network)
    {
        m_verify = true;
        return;
    }
    answered(m_view.name, Claim::NoAnswer);
    show();
}

void OnlineNames::choose(const std::string& name)
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    m_view.notice.clear();
    m_view.wanted = name;
    if (there && m_o.network)
    {
        m_choose = name;
        return;
    }
    if (there)
        storeName(name);
    answered(name, Claim::NoAnswer);
    show();
}

bool OnlineNames::makeNew(std::string* error)
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    if (!there)
    {
        *error = m_view.error;
        return false;
    }
    storeName(std::string());
    const std::string name = automatic();
    if (!m_unsaved && m_identity.checkedName == name &&
        (m_identity.checked == Checked::Taken || m_identity.checked == Checked::NotAllowed))
    {
        const std::string base = roam::username::base(m_o.vitaName);
        m_identity.autoName = roam::username::another(m_identity.checked == Checked::Taken ? base : std::string(), m_o.random);
        m_identity.autoBase = base;
        saveIdentity();
    }
    m_view.notice.clear();
    show();
    *error = m_view.error;
    return !m_unsaved;
}

void OnlineNames::setPassphrase(const std::string& text)
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    std::string phrase = roam::xyz::phrase(text);
    if (!there || (!text.empty() && phrase.empty()))
        return;
    ++m_phraseChange;
    wipePhrase();
    m_makeToken = false;
    if (!writeCfg("revived_passphrase", phrase))
    {
        m_unsaved = true;
        wipe(phrase);
        show();
        return;
    }
    pf::logInfo("launcher: the nfsu2.xyz passphrase is %s", phrase.empty() ? "removed" : "set");
    m_shownPhrase = phrase;
    if (phrase.empty())
    {
        forgetClaim();
        m_pass = PassState::None;
    }
    else if (!identity::cachedToken(m_identity, phrase).empty())
        m_pass = PassState::Ready;
    else
    {
        forgetClaim();
        m_phrase = phrase;
        m_makeToken = true;
        m_pass = m_o.pbkdf2 ? PassState::Making : PassState::Unavailable;
    }
    wipe(phrase);
    saveIdentity();
    show();
}

void OnlineNames::abandon()
{
    std::lock_guard<std::mutex> hold(m_lock);
    ++m_change;
}

bool OnlineNames::pending()
{
    std::lock_guard<std::mutex> hold(m_lock);
    return (m_makeToken && m_o.pbkdf2) || m_verify || !m_choose.empty() || !m_create.empty() || !m_signInName.empty();
}

void OnlineNames::work(const Checker& check)
{
    std::string phrase;
    unsigned phraseChange = 0;
    {
        std::lock_guard<std::mutex> hold(m_lock);
        if (m_makeToken && m_o.pbkdf2)
        {
            phrase = m_phrase;
            phraseChange = m_phraseChange;
        }
    }
    if (!phrase.empty())
    {
        const std::string print = identity::fingerprint(phrase);
        std::string token = identity::makeToken(phrase, m_o.pbkdf2);
        wipe(phrase);
        std::lock_guard<std::mutex> hold(m_lock);
        if (phraseChange == m_phraseChange)
        {
            m_makeToken = false;
            wipePhrase();
            if (token.empty())
            {
                m_pass = PassState::Failed;
                pf::logError("launcher: the passphrase's key could not be made");
            }
            else
            {
                forgetClaim();
                m_identity.claim = token;
                m_identity.claimOf = print;
                saveIdentity();
                m_pass = PassState::Ready;
                pf::logInfo("launcher: the passphrase's key is made");
            }
            show();
        }
        wipe(token);
    }
    accountWork(check);
    if (!check)
        return;
    std::string name, token;
    bool chosen = false;
    unsigned change = 0;
    {
        std::lock_guard<std::mutex> hold(m_lock);
        if ((!m_verify && m_choose.empty()) || !m_identity.valid())
            return;
        chosen = !m_choose.empty();
        name = chosen ? m_choose : m_view.name;
        if (chosen)
            m_choose.clear();
        else
            m_verify = false;
        token = m_pass == PassState::Ready ? m_identity.claim : std::string();
        change = m_change;
        m_checking = true;
        show();
    }
    const Claim result = check(name, token);
    wipe(token);
    std::lock_guard<std::mutex> hold(m_lock);
    m_checking = false;
    if (chosen)
    {
        const bool fits = name.size() <= roam::username::MaxChars || result == Claim::Yours;
        if (fits && (result == Claim::Yours || result == Claim::Free || result == Claim::NoAnswer))
        {
            storeName(name);
            record(name, result);
        }
        answered(name, result);
    }
    else if (change == m_change)
    {
        record(name, result);
        if (m_cfgName.empty() && (result == Claim::Taken || result == Claim::NotAllowed))
        {
            const std::string base = roam::username::base(m_o.vitaName);
            m_identity.autoName = roam::username::another(result == Claim::Taken ? base : std::string(), m_o.random);
            m_identity.autoBase = base;
            saveIdentity();
            m_view.notice = name + (result == Claim::Taken ? " is claimed by another player at " + cfgui::ServerName
                                                           : " is not allowed at " + cfgui::ServerName) +
                            ". Your username is now " + automatic() + ".";
        }
        answered(name, result);
    }
    show();
}

void OnlineNames::createAccount(const std::string& name)
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    m_view.accountName = name;
    if (!there || !m_o.network || !m_o.makeAccount)
    {
        accountAnswered(cfgui::AccountStep::Failed);
        return;
    }
    m_create = name;
    m_view.step = cfgui::AccountStep::Creating;
}

void OnlineNames::signIn(const std::string& name, const std::string& phraseText)
{
    const bool there = ensure();
    std::lock_guard<std::mutex> hold(m_lock);
    m_view.accountName = name;
    std::string phrase = roam::xyz::phrase(phraseText);
    if (!there || phrase.empty() || !m_o.network || !m_o.pbkdf2)
    {
        wipe(phrase);
        accountAnswered(phrase.empty() && there ? cfgui::AccountStep::WrongPassphrase : cfgui::AccountStep::Failed);
        return;
    }
    wipe(m_signInPhrase);
    m_signInName = name;
    m_signInPhrase = phrase;
    wipe(phrase);
    m_view.step = cfgui::AccountStep::Verifying;
}

// Holding the lock.
void OnlineNames::accountAnswered(cfgui::AccountStep step)
{
    m_view.step = step;
    ++m_view.accountAnswers;
    show();
}

// Holding the lock: saves passphrase, token and name.
void OnlineNames::keepAccount(const std::string& name, const std::string& phrase, const std::string& token, bool confirmed)
{
    ++m_phraseChange;
    m_makeToken = false;
    wipePhrase();
    if (!writeCfg("revived_passphrase", phrase))
    {
        m_unsaved = true;
        return;
    }
    m_shownPhrase = phrase;
    storeName(name);
    forgetClaim();
    m_identity.claim = token;
    m_identity.claimOf = identity::fingerprint(phrase);
    if (confirmed)
    {
        m_identity.checkedName = name;
        m_identity.checked = Checked::Yours;
    }
    saveIdentity();
    m_pass = PassState::Ready;
}

void OnlineNames::accountWork(const Checker& check)
{
    std::string create, name, phrase, made;
    {
        std::lock_guard<std::mutex> hold(m_lock);
        create.swap(m_create);
        name.swap(m_signInName);
        phrase.swap(m_signInPhrase);
        if (!create.empty() && m_pass == PassState::Ready)
            made = roam::xyz::phrase(m_shownPhrase);
    }
    if (!create.empty())
    {
        if (made.empty() && m_o.random)
            made = newPhrase(m_o.random);
        std::string token;
        const Created result = m_o.makeAccount && !made.empty() ? m_o.makeAccount(made, create, &token) : Created::Failed;
        std::lock_guard<std::mutex> hold(m_lock);
        cfgui::AccountStep step = cfgui::AccountStep::Failed;
        switch (result)
        {
        case Created::Yes:
        case Created::NeedsBrowser:
            keepAccount(create, made, token, result == Created::Yes);
            step = m_unsaved ? cfgui::AccountStep::Failed
                   : result == Created::Yes ? cfgui::AccountStep::Created : cfgui::AccountStep::NeedsBrowser;
            break;
        case Created::Taken:
            step = cfgui::AccountStep::Taken;
            break;
        case Created::NotAllowed:
            step = cfgui::AccountStep::Failed;
            break;
        case Created::Limited:
            step = cfgui::AccountStep::Limited;
            break;
        case Created::NoAnswer:
            step = cfgui::AccountStep::NoConnection;
            break;
        case Created::Failed:
            break;
        }
        pf::logInfo("launcher: nfsu2.xyz account %s: %s", create.c_str(),
                    step == cfgui::AccountStep::Created ? "made, its passphrase saved"
                    : step == cfgui::AccountStep::NeedsBrowser ? "passphrase made and saved, the name's claim wants a browser"
                                                               : "not made");
        wipe(made);
        wipe(token);
        accountAnswered(step);
    }
    if (!name.empty())
    {
        std::string token = identity::makeToken(phrase, m_o.pbkdf2);
        const Claim result = token.empty() || !check ? Claim::NoAnswer : check(name, token);
        std::lock_guard<std::mutex> hold(m_lock);
        cfgui::AccountStep step = cfgui::AccountStep::NoConnection;
        if (result == Claim::Yours)
        {
            keepAccount(name, phrase, token, true);
            step = m_unsaved ? cfgui::AccountStep::Failed : cfgui::AccountStep::Verified;
        }
        else if (result == Claim::Taken)
            step = cfgui::AccountStep::WrongPassphrase;
        else if (result == Claim::Free)
            step = cfgui::AccountStep::NotClaimed;
        else if (result == Claim::Limited)
            step = cfgui::AccountStep::Limited;
        else if (result == Claim::NotAllowed)
            step = cfgui::AccountStep::Failed;
        pf::logInfo("launcher: nfsu2.xyz sign-in as %s: %s", name.c_str(),
                    step == cfgui::AccountStep::Verified ? "the passphrase owns it, saved" : "not signed in");
        wipe(phrase);
        wipe(token);
        accountAnswered(step);
    }
}

}}
