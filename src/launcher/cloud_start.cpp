// The launcher's cloud saves before the game (cloud_start.h).

#include "cloud_start.h"
#include "../roam/xyzphrase.h"
#include <platform/cfgfile.h>
#include <platform/log.h>
#include <algorithm>
#ifdef NFSU_LAUNCHER_NET
#include "net.h"
#endif

namespace ug2 { namespace launcher {

namespace
{

bool cfgBool(const std::string& text, const char* key, bool otherwise)
{
    std::string value;
    bool on = otherwise;
    return pf::cfgfile::find(text, key, &value) && pf::cfgfile::parseBool(value.c_str(), &on) ? on : otherwise;
}

}

CloudPlan planCloud(const std::string& gameFolder, const std::string& cfgText, const std::string& name)
{
    CloudPlan plan;
    plan.name = name;
    plan.folder = cloud::userFolder(gameFolder, name);
    plan.on = cfgBool(cfgText, cloud::CfgKey, false) && !plan.folder.empty();
    if (!plan.on)
    {
        cloud::removeSession(gameFolder);
        if (cfgBool(cfgText, cloud::CfgKey, false))
            pf::logError("launcher: cloud saves: no username: the usual save folder is played");
        return plan;
    }
    cloud::makeFolders(plan.folder + "/");
    if (!cloud::writeSession(gameFolder, cloud::Session{ cloud::folderName(name), name }))
        pf::logError("launcher: cloud saves: %s/%s/%s not written", gameFolder.c_str(), cloud::RootName, cloud::SessionName);
    std::string phrase;
    pf::cfgfile::find(cfgText, "revived_passphrase", &phrase);
    const bool hasPhrase = !roam::xyz::phrase(phrase).empty();
    std::fill(phrase.begin(), phrase.end(), '\0');
    if (!cfgBool(cfgText, "online_features", true))
        plan.skip = "online features are off";
    else if (!hasPhrase)
        plan.skip = "no passphrase";
    plan.sync = plan.skip.empty();
    return plan;
}

#ifdef NFSU_LAUNCHER_NET
namespace
{

const long RequestMs = 30000;

class CurlTransport : public cloud::Transport
{
public:
    CurlTransport(const std::string& url, const std::atomic<bool>* abort) : m_url(url), m_abort(abort) {}

    bool exchange(const char* method, const cloud::Headers& headers, const cloud::Bytes* body, cloud::Response* response,
                  std::string* why) override
    {
        std::vector<std::string> lines;
        for (const auto& h : headers)
            lines.push_back(h.first + ": " + h.second);
        long status = 0;
        std::string text;
        *response = cloud::Response();
        const net::Result result = net::exchange(m_url, method, lines, body, cloud::MaxBox * 2, RequestMs, m_abort,
                                                 &status, &response->etag, &text, why);
        for (std::string& line : lines)
            std::fill(line.begin(), line.end(), '\0');
        if (result != net::Result::Ok)
            return false;
        response->status = int(status);
        response->body.assign(text.begin(), text.end());
        return true;
    }

private:
    const std::string m_url;
    const std::atomic<bool>* m_abort;
};

}

CloudSync::CloudSync(const std::string& folder, const cloud::Server& server, const std::string& passphraseText,
                     cloud::Random random, const std::string& seedFrom)
    :   m_folder(folder), m_seedFrom(seedFrom), m_server(server), m_phrase(passphraseText), m_random(random)
{
}

CloudSync::~CloudSync()
{
    m_abort.store(true);
    if (m_thread.joinable())
        m_thread.join();
    std::fill(m_phrase.begin(), m_phrase.end(), '\0');
}

void CloudSync::start()
{
    m_done.store(false);
    m_thread = std::thread([this] { run(false, false); });
}

void CloudSync::resolve(bool keepHere)
{
    if (m_thread.joinable())
        m_thread.join();
    m_done.store(false);
    m_thread = std::thread([this, keepHere] { run(true, keepHere); });
}

cloud::Report CloudSync::report()
{
    std::lock_guard<std::mutex> hold(m_lock);
    return m_report;
}

void CloudSync::run(bool resolving, bool keepHere)
{
    cloud::Report report;
    if (!m_keysMade)
    {
        m_keysMade = cloud::makeKeys(m_phrase, &m_keys);
        std::fill(m_phrase.begin(), m_phrase.end(), '\0');
        m_phrase.clear();
        if (!m_keysMade)
        {
            report.result = cloud::Result::Failed;
            report.why = "no key from the passphrase";
            pf::logError("launcher: cloud saves: %s", report.why.c_str());
        }
        else
        {
            m_net.reset(new CurlTransport(cloud::vaultUrl(m_server), &m_abort));
            m_vault.reset(new cloud::Vault(m_folder, m_keys, *m_net, m_random, "start-up", &m_abort));
            m_vault->seedFrom(m_seedFrom);
        }
    }
    if (m_vault)
        report = resolving ? m_vault->resolve(keepHere) : m_vault->startUp();
    std::lock_guard<std::mutex> hold(m_lock);
    m_report = report;
    m_done.store(true);
}
#endif

}}
