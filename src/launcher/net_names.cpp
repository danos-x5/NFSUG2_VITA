// The launcher's nfsu2.xyz calls through curl and mbedTLS.

#include "net_names.h"
#include "net.h"
#include <mbedtls/pkcs5.h>
#include <platform/log.h>
#include <chrono>

namespace ug2 { namespace launcher { namespace net {

Claim checkName(const std::string& server, const std::string& name, const std::string& token)
{
    const std::string url = namesUrl(server, name);
    if (url.empty())
    {
        pf::logError("launcher: \"%s\" is no server name: the name is not checked", server.c_str());
        return Claim::NoAnswer;
    }
    long status = 0;
    std::string body, error;
    const Result result = ask(url, token, AnswerMax, NamesTimeoutMs, &status, &body, &error);
    const Claim claim = claimOfAnswer(status, body);
    pf::logInfo("launcher: %s's name check: HTTP %ld, state \"%s\"%s%s", server.c_str(), status,
                stateOfAnswer(body).c_str(), result == Result::Ok ? "" : ", ", result == Result::Ok ? "" : error.c_str());
    return claim;
}

bool pingServer(const std::string& server, long timeoutMs, int* ms)
{
    const std::string url = namesUrl(server, "");
    if (url.empty())
        return false;
    const std::string players = url.substr(0, url.find("/names?")) + "/players?rooms=0&spots=0";
    const auto start = std::chrono::steady_clock::now();
    long status = 0;
    std::string etag, body, error;
    exchange(players, "GET", { "Accept: application/json" }, nullptr, AnswerMax, timeoutMs, nullptr, &status, &etag,
             &body, &error);
    *ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
    if (!status)
        pf::logInfo("launcher: %s does not answer: %s", server.c_str(), error.c_str());
    return status != 0;
}

bool pbkdf2(const uint8_t* password, size_t passwordBytes, const uint8_t* salt, size_t saltBytes, unsigned rounds,
            uint8_t* out, size_t outBytes)
{
    return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, password, passwordBytes, salt, saltBytes, rounds,
                                         uint32_t(outBytes), out) == 0;
}

}}}
