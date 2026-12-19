// The online identity's two system calls: random bytes and the Vita's user name.

#include "online_identity.h"
#ifdef __vita__
#include <psp2/apputil.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/system_param.h>
#include <algorithm>
#else
#include <cstdlib>
#endif
#include <cstring>

namespace ug2 { namespace identity {

void systemRandom(void* out, size_t bytes)
{
#ifdef __vita__
    for (uint8_t* p = static_cast<uint8_t*>(out); bytes;)
    {
        const size_t n = std::min<size_t>(bytes, 64);
        if (sceKernelGetRandomNumber(p, SceSize(n)) < 0)
        {
            sceKernelDelayThread(1000);
            continue;
        }
        p += n;
        bytes -= n;
    }
#else
    arc4random_buf(out, bytes);
#endif
}

std::string vitaUserName()
{
#ifdef __vita__
    SceChar8 name[SCE_SYSTEM_PARAM_USERNAME_MAXSIZE + 1];
    memset(name, 0, sizeof(name));
    if (sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, name, SCE_SYSTEM_PARAM_USERNAME_MAXSIZE) < 0)
    {
        SceAppUtilInitParam init;
        SceAppUtilBootParam boot;
        memset(&init, 0, sizeof(init));
        memset(&boot, 0, sizeof(boot));
        const int opened = sceAppUtilInit(&init, &boot);
        memset(name, 0, sizeof(name));
        if (sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, name, SCE_SYSTEM_PARAM_USERNAME_MAXSIZE) < 0)
            memset(name, 0, sizeof(name));
        if (opened >= 0)
            sceAppUtilShutdown();
    }
    return reinterpret_cast<const char*>(name);
#else
    const char* name = getenv("NFSU2_VITA_NAME");
    return name ? name : "";
#endif
}

}}
