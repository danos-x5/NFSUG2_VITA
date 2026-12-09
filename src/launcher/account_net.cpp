// nfsu2.xyz accounts from the launcher (account_net.h).

#include "account_net.h"
#include "net.h"
#include "net_names.h"
#include <platform/log.h>
#include <algorithm>

namespace ug2 { namespace launcher { namespace net {

namespace
{

const size_t AnswerBytes = 4096;

void wipe(std::string& text)
{
    std::fill(text.begin(), text.end(), '\0');
    text.clear();
}

std::string escaped(const std::string& name)
{
    std::string out;
    for (char c : name)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        if (static_cast<unsigned char>(c) >= 0x20)
            out += c;
    }
    return out;
}

}

std::string baseUrl(const cloud::Server& server)
{
    const std::string url = cloud::vaultUrl(server);
    return url.substr(0, url.size() - 6);
}

std::string claimBody(const std::string& name)
{
    return "{\"name\":\"" + escaped(name) + "\",\"captcha\":\"\"}";
}

Claim askName(const std::string& base, const std::string& name, const std::string& token)
{
    const size_t at = base.find("://");
    const std::string url = namesUrl(at == std::string::npos ? base : base.substr(at + 3), name);
    if (url.empty())
        return Claim::NoAnswer;
    std::string full = base.substr(0, at + 3) + url.substr(8), text, error, etag;
    std::string bearer = "Authorization: Bearer " + token;
    long status = 0;
    exchange(full, "GET", { bearer, "Accept: application/json" }, nullptr, AnswerBytes, NamesTimeoutMs, nullptr, &status,
             &etag, &text, &error);
    wipe(bearer);
    const Claim claim = claimOfAnswer(status, text);
    pf::logInfo("launcher: nfsu2.xyz's name check: HTTP %ld, state \"%s\"", status, stateOfAnswer(text).c_str());
    return claim;
}

Created makeAccount(const std::string& base, const std::string& phrase, const std::string& name, std::string* token,
                    cloud::Random random)
{
    cloud::Keys keys;
    if (!cloud::makeKeys(phrase, &keys))
        return Created::Failed;
    cloud::Bytes box;
    if (!cloud::seal(keys, pf::vaultzip::deflateStored(pf::vaultzip::zip({})), random, &box))
        return Created::Failed;
    std::string bearer = "Authorization: Bearer " + keys.token, text, error, etag;
    long status = 0;
    exchange(base + "/vault", "PUT", { bearer, "If-None-Match: *" }, &box, AnswerBytes, AccountTimeoutMs, nullptr,
             &status, &etag, &text, &error);
    pf::logInfo("launcher: a new passphrase's cloud box: HTTP %ld", status);
    Created result = Created::Failed;
    if (status == 0)
        result = Created::NoAnswer;
    else if (status == 429 || status == 503)
        result = Created::Limited;
    else if (status == 200 || status == 201 || status == 412)
    {
        const std::string body = claimBody(name);
        const std::vector<uint8_t> bytes(body.begin(), body.end());
        exchange(base + "/names", "POST", { bearer, "Content-Type: application/json", "Accept: application/json" },
                 &bytes, AnswerBytes, AccountTimeoutMs, nullptr, &status, &etag, &text, &error);
        pf::logInfo("launcher: the claim of %s: HTTP %ld", name.c_str(), status);
        if (status == 200)
            result = Created::Yes;
        else if (status == 403)
            result = Created::NeedsBrowser;
        else if (status == 409)
            result = Created::Taken;
        else if (status == 400)
            result = Created::NotAllowed;
        else if (status == 429 || status == 503)
            result = Created::Limited;
        else if (status == 0)
            result = Created::NoAnswer;
    }
    wipe(bearer);
    if (result == Created::Yes || result == Created::NeedsBrowser)
        *token = keys.token;
    return result;
}

}}}
