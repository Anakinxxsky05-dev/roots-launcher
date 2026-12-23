// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_CONFIG_H
#define PANDO_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <switch.h>

#define PANDO_PRIMARY_IP     "38.7.24.63"
#define PANDO_NNCS2_IP       "18.224.159.34"
#define PANDO_HOSTS_MARK     "PANDO PROJECT - Atmosphere DNS-MITM"

#define PANDO_HOSTS_DIR      "sdmc:/atmosphere/hosts"
#define PANDO_HOSTS_EMUMMC   "sdmc:/atmosphere/hosts/emummc.txt"
#define PANDO_HOSTS_SYSMMC   "sdmc:/atmosphere/hosts/sysmmc.txt"
#define PANDO_HOSTS_DEFAULT  "sdmc:/atmosphere/hosts/default.txt"

#define PANDO_SETTINGS_INI   "sdmc:/atmosphere/config/system_settings.ini"
#define PANDO_EXOSPHERE_INI  "sdmc:/exosphere.ini"
#define PANDO_ROOT_CA_SD     "sdmc:/rootCA.pem"
#define PANDO_TRACE_LOG      "sdmc:/switch/roots-launcher/roots_trace.log"

typedef enum {
    PANDO_BOOT_UNKNOWN = 0,
    PANDO_BOOT_SYSMMC  = 1,
    PANDO_BOOT_EMUMMC  = 2,
} PandoBootType;

typedef enum {
    PANDO_MODE_STOCK = 0,
    PANDO_MODE_PANDO = 1,
} PandoMode;

typedef struct {
    u32 hos_major;
    u32 hos_minor;
    u32 hos_micro;
    char hos_display[32];

    bool ams_detected;
    u32 ams_major;
    u32 ams_minor;
    u32 ams_micro;
    char ams_display[32];

    PandoBootType boot;
    PandoMode mode;
    int blank_prodinfo_emummc; // -1 = unset/missing, 0 = false, 1 = true
    int blank_prodinfo_sysmmc; // -1 = unset/missing, 0 = false, 1 = true
} PandoSystemInfo;

void pando_trace(const char *fmt, ...);
void pando_query_system_info(PandoSystemInfo *out);
const char *pando_active_hosts_path(PandoBootType boot);

// File helpers shared across modules
bool pando_file_exists(const char *path);
bool pando_ensure_dir(const char *path);
char *pando_read_text(const char *path, size_t *out_len);
bool pando_write_text(const char *path, const char *text);
bool pando_copy_file(const char *src, const char *dst);
bool pando_copy_tree(const char *src_dir, const char *dst_dir);
bool pando_remove_tree(const char *path);

// INI helpers
int pando_ini_read_int(const char *path, const char *section, const char *key, int fallback);
bool pando_ini_set_key(const char *path, const char *section, const char *key, const char *value_line);

// Mode switching
bool pando_apply_pando_mode(char *err_buf, size_t err_cap);
bool pando_apply_stock_mode(bool blank_prodinfo_emummc, char *err_buf, size_t err_cap);
void pando_reboot_console(void);

#endif // PANDO_CONFIG_H
