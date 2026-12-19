#ifndef PF_RELEASE_TEST_H_
#define PF_RELEASE_TEST_H_

// Host builds with NFSU_HOST_RELEASE_TEST: release settings, but these Developer keys (local servers, scripted input)
// come from the cfg. Every other build: none.

#include <cstring>

namespace pf {

#ifdef NFSU_HOST_RELEASE_TEST
inline bool releaseTestKey(const char* key)
{
    static const char* const Keys[] = { "revived_server", "online_server_us", "boot_steps", "boot_script", "boot_quit_after",
                                        "free_roam_test", "free_roam_test_crib", "free_roam_test_laps", "trip_race_test" };
    for (const char* k : Keys)
        if (!strcmp(k, key))
            return true;
    return false;
}
#else
constexpr bool releaseTestKey(const char*) { return false; }
#endif

}

#endif /* !PF_RELEASE_TEST_H_ */
