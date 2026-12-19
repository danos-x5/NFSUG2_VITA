/*
 * NFS Underground 2 Updater (NFSU2UPDT): PS Vita Alive's PSVAUPDT1 updater/main.c (Copyright (c) 2026 VegettoSan,
 * MIT) with our titles, a TITLE_ID check, a power lock and param=updated on relaunch. Notices: THIRD_PARTY.md.
 */

#include "power_lock.h"
#include "promote.h"

#include <psp2/appmgr.h>
#include <psp2/display.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/types.h>

#include <vita2d.h>

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define CLIENT_TITLE_ID    "NFSU2VITA"
#define PROMOTE_DIR        "ux0:data/nfsu2_vpk"
#define LONG_GAME_DIR      "ux0:data/NeedForSpeedUnderground2"
#define SHORT_GAME_DIR     "ux0:data/NFSU2"
#define SCREEN_W           960
#define SCREEN_H           544

static SceUID gLogFd = -1;
static char gGameDir[64], gLogDir[96], gLogPath[128], gVpkPath[128];

static int isDir(const char* path) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    return sceIoGetstat(path, &st) >= 0 && SCE_S_ISDIR(st.st_mode);
}

/* The game folder, by src/ug2/game_folder.h's rule. */
static void chooseFolders(void) {
    const char* game = !isDir(LONG_GAME_DIR) && isDir(SHORT_GAME_DIR) ? SHORT_GAME_DIR : LONG_GAME_DIR;
    sceClibSnprintf(gGameDir, sizeof(gGameDir), "%s", game);
    sceClibSnprintf(gLogDir, sizeof(gLogDir), "%s/update", game);
    sceClibSnprintf(gLogPath, sizeof(gLogPath), "%s/update/updater.log", game);
    sceClibSnprintf(gVpkPath, sizeof(gVpkPath), "%s/update/NFSU2VITA.vpk", game);
}

static void logClose(void) {
    if (gLogFd >= 0) {
        sceIoClose(gLogFd);
        gLogFd = -1;
    }
}

static void logOpen(void) {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(gGameDir, 0777);
    sceIoMkdir(gLogDir, 0777);
    gLogFd = sceIoOpen(gLogPath, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
}

static void logLine(const char* msg) {
    char line[512];
    sceClibSnprintf(line, sizeof(line), "%s\n", msg ? msg : "");
    sceClibPrintf("[NFSU2UPDT] %s", line);
    if (gLogFd >= 0) {
        sceIoWrite(gLogFd, line, (SceSize)strlen(line));
    }
}


static int fileExists(const char* path) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    return sceIoGetstat(path, &st) >= 0;
}

static void logPathState(const char* label, const char* path) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    const int r = sceIoGetstat(path, &st);
    if (r < 0) {
        char b[256];
        sceClibSnprintf(b, sizeof(b), "%s: MISSING path=%s err=0x%08X", label, path, (unsigned)r);
        logLine(b);
    } else {
        char b[256];
        sceClibSnprintf(
            b, sizeof(b),
            "%s: OK path=%s size=%u mode=0x%X",
            label, path, (unsigned)st.st_size, (unsigned)st.st_mode
        );
        logLine(b);
    }
}

static int removeTree(const char* path);

static int removeTreeContents(const char* path) {
    SceUID fd = sceIoDopen(path);
    if (fd < 0) return 0;
    int ok = 1;
    SceIoDirent de;
    memset(&de, 0, sizeof(de));
    while (sceIoDread(fd, &de) > 0) {
        if (strcmp(de.d_name, ".") == 0 || strcmp(de.d_name, "..") == 0) continue;
        char child[512];
        sceClibSnprintf(child, sizeof(child), "%s/%s", path, de.d_name);
        if (SCE_S_ISDIR(de.d_stat.st_mode)) {
            if (removeTree(child) != 0) ok = 0;
        } else {
            if (sceIoRemove(child) < 0) ok = 0;
        }
        memset(&de, 0, sizeof(de));
    }
    sceIoDclose(fd);
    return ok ? 0 : -1;
}

static int removeTree(const char* path) {
    if (!fileExists(path)) return 0;
    removeTreeContents(path);
    if (sceIoRmdir(path) < 0) sceIoRemove(path);
    return 0;
}

static int launchClientAndExit(void) {
    char uri[64];
    sceClibSnprintf(uri, sizeof(uri), "psgm:play?titleid=%s&param=updated", CLIENT_TITLE_ID);
    { char _lb[480]; sceClibSnprintf(_lb, sizeof(_lb), "launchClient uri=%s", uri); logLine(_lb); };
    logClose();
    power_unlock();
    sceAppMgrLaunchAppByUri(0xFFFFF, uri);
    sceKernelExitProcess(0);
    return 0;
}

static int promotePackageHomebrewStyle(const char* path) {
    logPathState("package root", path);
    logPathState("eboot.bin", PROMOTE_DIR "/eboot.bin");
    logPathState("param.sfo", PROMOTE_DIR "/sce_sys/param.sfo");
    logPathState("head.bin", PROMOTE_DIR "/sce_sys/package/head.bin");

    if (!fileExists(PROMOTE_DIR "/eboot.bin") ||
        !fileExists(PROMOTE_DIR "/sce_sys/param.sfo")) {
        logLine("ERROR: invalid package layout before promote");
        return -1;
    }
    if (!fileExists(PROMOTE_DIR "/sce_sys/package/head.bin")) {
        logLine("ERROR: missing head.bin before promote");
        return -2;
    }
    char titleId[16];
    if (promote_sfo_string(PROMOTE_DIR "/sce_sys/param.sfo", "TITLE_ID", titleId, sizeof(titleId)) != 1 ||
        strcmp(titleId, CLIENT_TITLE_ID) != 0) {
        logLine("ERROR: staged package is not " CLIENT_TITLE_ID);
        return -4;
    }
    return promote_package(path, 1);
}

static int ensurePromoteDirReady(void) {
    if (fileExists(PROMOTE_DIR "/eboot.bin")) {
        logLine("promote dir already has eboot.bin");
        return 0;
    }
    logLine("ERROR: no staged package at " PROMOTE_DIR);
    return -1;
}

static void drawFrame(
    vita2d_pgf* font,
    const char* title,
    const char* line1,
    const char* line2,
    float progress01,
    int showBar
) {
    const unsigned ACCENT = RGBA8(0x8B, 0xE3, 0x8B, 255);
    const unsigned WHITE  = RGBA8(255, 255, 255, 255);
    const unsigned TEXT   = RGBA8(0xAA, 0xAA, 0xAA, 255);
    const unsigned DIM    = RGBA8(0x6E, 0x6E, 0x6E, 255);
    const unsigned BAR_BG = RGBA8(0x28, 0x28, 0x28, 255);

    vita2d_start_drawing();
    vita2d_clear_screen();

    vita2d_draw_rectangle(0, 0, SCREEN_W, SCREEN_H, RGBA8(0x14, 0x15, 0x17, 255));

    vita2d_pgf_draw_text(font, 48, 120, ACCENT, 0.70f, "NFS Underground 2");
    vita2d_pgf_draw_text(font, 48, 165, WHITE, 1.15f, title ? title : "Updating");
    if (line1 && line1[0]) vita2d_pgf_draw_text(font, 48, 210, TEXT, 0.72f, line1);
    if (line2 && line2[0]) vita2d_pgf_draw_text(font, 48, 240, DIM, 0.60f, line2);

    if (showBar) {
        const int barX = 48, barY = 300, barW = SCREEN_W - 96, barH = 18;
        vita2d_draw_rectangle(barX, barY, barW, barH, BAR_BG);
        float p = progress01;
        if (p < 0.f) p = 0.f;
        if (p > 1.f) p = 1.f;
        if (p < 0.05f) p = 0.05f;
        vita2d_draw_rectangle(barX, barY, (int)(barW * p), barH, ACCENT);
    }

    vita2d_end_drawing();
    vita2d_swap_buffers();
}

static void waitFrames(vita2d_pgf* font,
                       const char* title, const char* l1, const char* l2,
                       float progress, int showBar, int frames) {
    for (int i = 0; i < frames; ++i) {
        drawFrame(font, title, l1, l2, progress, showBar);
        sceKernelDelayThread(16 * 1000);
    }
}

/* The old version stays: start it, it shows the failure. */
static void failAndRelaunch(vita2d_pgf* font,
                            const char* title, const char* l1, const char* l2) {
    { char _lb[480]; sceClibSnprintf(_lb, sizeof(_lb), "FAIL: %s | %s | %s", title ? title : "", l1 ? l1 : "", l2 ? l2 : ""); logLine(_lb); };
    waitFrames(font, title, l1, l2, 0.f, 0, 180);
    if (font) vita2d_free_pgf(font);
    vita2d_fini();
    launchClientAndExit();
}

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    chooseFolders();
    logOpen();
    promote_log = logLine;
    logLine("============================================================");
    logLine("NFS Underground 2 Updater (NFSU2UPDT) BEGIN");
    logLine("============================================================");
    power_lock_init();
    power_lock();

    vita2d_init();
    vita2d_set_clear_color(RGBA8(0x14, 0x15, 0x17, 255));
    vita2d_pgf* font = vita2d_load_default_pgf();
    { char _lb[480]; sceClibSnprintf(_lb, sizeof(_lb), "ui font=%p", (void*)font); logLine(_lb); };

    waitFrames(font, "Installing update", "Closing other applications...", "", 0.10f, 1, 20);
    logLine("sceAppMgrDestroyOtherApp()");
    sceAppMgrDestroyOtherApp();

    waitFrames(font, "Installing update", "Preparing package...", "", 0.25f, 1, 12);

    if (ensurePromoteDirReady() < 0) {
        char line2[160];
        sceClibSnprintf(line2, sizeof(line2), "Manual VPK: %s", gVpkPath);
        failAndRelaunch(font, "Update failed", "Update package not found.", line2);
    }

    waitFrames(font, "Installing update", "Installing NFS Underground 2...",
               "Please do not power off the device.", 0.45f, 1, 10);

    const int promoteRes = promotePackageHomebrewStyle(PROMOTE_DIR);
    if (promoteRes < 0) {
        char line1[96];
        sceClibSnprintf(line1, sizeof(line1), "Promoter error: 0x%08X", (unsigned)promoteRes);
        char line2[160];
        sceClibSnprintf(line2, sizeof(line2), "Install manually: %s", gVpkPath);
        failAndRelaunch(font, "Update failed", line1, line2);
    }

    waitFrames(font, "Installing update", "Verifying installation...", "", 0.80f, 1, 15);

    const int ok =
        fileExists("ux0:app/" CLIENT_TITLE_ID "/eboot.bin") ||
        fileExists("ux0:/app/" CLIENT_TITLE_ID "/eboot.bin");
    { char _lb[480]; sceClibSnprintf(_lb, sizeof(_lb), "verify client eboot -> %s", ok ? "OK" : "MISSING"); logLine(_lb); };
    logPathState("client eboot", "ux0:app/" CLIENT_TITLE_ID "/eboot.bin");
    logPathState("client param", "ux0:app/" CLIENT_TITLE_ID "/sce_sys/param.sfo");

    if (!ok) {
        char line2[160];
        sceClibSnprintf(line2, sizeof(line2), "Install manually with VitaShell: %s", gVpkPath);
        failAndRelaunch(font, "Update failed", "Game files were not found after install.", line2);
    }

    removeTree(PROMOTE_DIR);
    logLine("staging cleanup done");

    waitFrames(font, "Update complete", "Returning to NFS Underground 2...",
               "The updater removes itself", 1.0f, 1, 25);

    logLine("NFSU2UPDT Updater SUCCESS - launching client");
    if (font) vita2d_free_pgf(font);
    vita2d_fini();
    return launchClientAndExit();
}
