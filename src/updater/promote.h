#ifndef UPDATER_PROMOTE_H_
#define UPDATER_PROMOTE_H_

/* Installing an extracted package folder with the system's package promoter, shared by the game and NFSU2UPDT. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VITACOMPANION_PROMOTE_ERROR_NOT_DIRECTORY = -0x7101,
    VITACOMPANION_PROMOTE_ERROR_PATH_TOO_LONG = -0x7102,
    VITACOMPANION_PROMOTE_ERROR_INVALID_LAYOUT = -0x7103,
    VITACOMPANION_PROMOTE_ERROR_INVALID_SFO = -0x7104,
    VITACOMPANION_PROMOTE_ERROR_INVALID_TITLE_ID = -0x7105,
    VITACOMPANION_PROMOTE_ERROR_NO_MEMORY = -0x7106,
    VITACOMPANION_PROMOTE_ERROR_INCOMPLETE_IO = -0x7107
} vitacompanion_promote_error;

extern void (*promote_log)(const char *line);

/* Writes sce_sys/package/head.bin unless the folder has one. */
int promote_prepare_head(const char *path);
/* 1 found, 0 absent, negative on error. */
int promote_sfo_string(const char *sfo_path, const char *key, char *destination, size_t capacity);
/* Installs the folder; it is consumed on success. */
int promote_package(const char *path, int unload_paf);
int promote_delete_title(const char *title_id, int unload_paf);

#ifdef __cplusplus
}
#endif

#endif
