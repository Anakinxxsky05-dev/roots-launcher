// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_config.h"
#include "pando_npln.h"
#include "pando_pki.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SPL_CFG_EXOSPHERE_API_VER  ((SplConfigItem)65000)
#define SPL_CFG_EXOSPHERE_EMUMMC   ((SplConfigItem)65007)

#include <time.h>

static const char *kBrowserCaPaths[] = {
    "sdmc:/atmosphere/contents/0100000000000803/romfs/browser/RootCaEtc.pem",
    "sdmc:/atmosphere/contents/0100000000000803/romfs/browser/RootCaSdkAdditional.pem",
    "sdmc:/atmosphere/contents/0100000000000803/romfs/0/browser/RootCaEtc.pem",
    "sdmc:/atmosphere/contents/0100000000000803/romfs/0/browser/RootCaSdkAdditional.pem",
};

static const char *kManagedExefsPatches[] = {
    "disable_ca_verification",
    "nextendo_bcat_signature",
    "pando_npln",
};

void pando_trace(const char *fmt, ...) {
    pando_ensure_dir("sdmc:/switch/roots-launcher");
    FILE *f = fopen(PANDO_TRACE_LOG, "ab");
    if (!f) return;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] ",
                tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                tm->tm_hour, tm->tm_min, tm->tm_sec);
    }
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

bool pando_file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

bool pando_ensure_dir(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';

    char *p = strchr(tmp, ':');
    p = p ? p + 1 : tmp;
    if (*p == '/') p++;

    for (; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST) {
        struct stat st;
        if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    }
    return true;
}

char *pando_read_text(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0 || sz > 512 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

bool pando_write_text(const char *path, const char *text) {
    char parent[512];
    snprintf(parent, sizeof(parent), "%s", path);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        if (!pando_ensure_dir(parent)) return false;
    }

    char tmp[540];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    size_t len = strlen(text);
    bool ok = (len == 0) || (fwrite(text, 1, len, f) == len);
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        unlink(tmp);
        return false;
    }
    unlink(path);
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

bool pando_copy_file(const char *src, const char *dst) {
    char parent[512];
    snprintf(parent, sizeof(parent), "%s", dst);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        if (!pando_ensure_dir(parent)) return false;
    }

    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }

    unsigned char buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

bool pando_copy_tree(const char *src_dir, const char *dst_dir) {
    DIR *d = opendir(src_dir);
    if (!d) return false;
    if (!pando_ensure_dir(dst_dir)) {
        closedir(d);
        return false;
    }

    bool ok = true;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", src_dir, ent->d_name);
        snprintf(dp, sizeof(dp), "%s/%s", dst_dir, ent->d_name);
        struct stat st;
        if (stat(sp, &st) != 0) {
            ok = false;
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!pando_copy_tree(sp, dp)) ok = false;
        } else {
            if (!pando_copy_file(sp, dp)) ok = false;
        }
    }
    closedir(d);
    return ok;
}

bool pando_remove_tree(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return true;
    if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;

    DIR *d = opendir(path);
    if (!d) return false;
    bool ok = true;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char child[512];
        snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
        if (!pando_remove_tree(child)) ok = false;
    }
    closedir(d);
    if (rmdir(path) != 0) ok = false;
    return ok;
}

static void trim_ws(const char **p) {
    while (**p == ' ' || **p == '\t') (*p)++;
}

int pando_ini_read_int(const char *path, const char *section, const char *key, int fallback) {
    char *text = pando_read_text(path, NULL);
    if (!text) return fallback;

    char sec_hdr[96];
    snprintf(sec_hdr, sizeof(sec_hdr), "[%s]", section);
    size_t sec_len = strlen(sec_hdr);
    size_t key_len = strlen(key);

    bool in_sec = false;
    int result = fallback;
    char *line = text;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        const char *t = line;
        trim_ws(&t);
        if (*t == '[') {
            in_sec = (strncmp(t, sec_hdr, sec_len) == 0);
        } else if (in_sec && *t != ';' && *t != '#' && *t != '\0') {
            if (strncmp(t, key, key_len) == 0) {
                const char *eq = t + key_len;
                trim_ws(&eq);
                if (*eq == '=') {
                    eq++;
                    trim_ws(&eq);
                    if (strncmp(eq, "u8!", 3) == 0) eq += 3;
                    char *endp = NULL;
                    long v = strtol(eq, &endp, 0);
                    if (endp != eq) result = (int)v;
                }
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(text);
    return result;
}

bool pando_ini_set_key(const char *path, const char *section, const char *key, const char *value_line) {
    char *text = pando_read_text(path, NULL);
    if (!text) text = strdup("");
    if (!text) return false;

    char sec_hdr[96];
    snprintf(sec_hdr, sizeof(sec_hdr), "[%s]", section);
    size_t sec_len = strlen(sec_hdr);
    size_t key_len = strlen(key);

    size_t cap = strlen(text) + strlen(value_line) + 256;
    char *out = (char *)malloc(cap);
    if (!out) {
        free(text);
        return false;
    }
    size_t olen = 0;
    out[0] = '\0';

#define APPEND_STR(s, n) do { \
    if (olen + (n) + 1 > cap) { \
        cap = (olen + (n) + 1) * 2; \
        char *nb = (char *)realloc(out, cap); \
        if (!nb) { free(out); free(text); return false; } \
        out = nb; \
    } \
    memcpy(out + olen, (s), (n)); \
    olen += (n); \
    out[olen] = '\0'; \
} while (0)

    bool in_sec = false, saw_sec = false, written = false;
    char *line = text;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line + 1) : strlen(line);
        const char *t = line;
        trim_ws(&t);

        if (*t == '[') {
            if (in_sec && !written) {
                APPEND_STR(value_line, strlen(value_line));
                APPEND_STR("\n", 1);
                written = true;
            }
            in_sec = (strncmp(t, sec_hdr, sec_len) == 0);
            if (in_sec) saw_sec = true;
            APPEND_STR(line, llen);
        } else if (in_sec) {
            const char *k = t;
            if (*k == ';' || *k == '#') {
                k++;
                trim_ws(&k);
            }
            if (strncmp(k, key, key_len) == 0) {
                const char *after = k + key_len;
                trim_ws(&after);
                if (*after == '=') {
                    if (!written) {
                        APPEND_STR(value_line, strlen(value_line));
                        APPEND_STR("\n", 1);
                        written = true;
                    }
                    line = nl ? nl + 1 : NULL;
                    continue;
                }
            }
            APPEND_STR(line, llen);
        } else {
            APPEND_STR(line, llen);
        }
        line = nl ? nl + 1 : NULL;
    }

    if (in_sec && !written) {
        if (olen > 0 && out[olen - 1] != '\n') APPEND_STR("\n", 1);
        APPEND_STR(value_line, strlen(value_line));
        APPEND_STR("\n", 1);
        written = true;
    }
    if (!saw_sec) {
        if (olen > 0 && out[olen - 1] != '\n') APPEND_STR("\n", 1);
        APPEND_STR(sec_hdr, sec_len);
        APPEND_STR("\n", 1);
        APPEND_STR(value_line, strlen(value_line));
        APPEND_STR("\n", 1);
    }

#undef APPEND_STR

    free(text);
    bool ok = pando_write_text(path, out);
    free(out);
    return ok;
}

const char *pando_active_hosts_path(PandoBootType boot) {
    return (boot == PANDO_BOOT_EMUMMC) ? PANDO_HOSTS_EMUMMC : PANDO_HOSTS_SYSMMC;
}

void pando_query_system_info(PandoSystemInfo *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->hos_display, sizeof(out->hos_display), "Unknown");
    snprintf(out->ams_display, sizeof(out->ams_display), "Unknown");

    SetSysFirmwareVersion fw;
    memset(&fw, 0, sizeof(fw));
    if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) {
        out->hos_major = fw.major;
        out->hos_minor = fw.minor;
        out->hos_micro = fw.micro;
        snprintf(out->hos_display, sizeof(out->hos_display), "%u.%u.%u", fw.major, fw.minor, fw.micro);
    }

    u64 ams_ver = 0;
    if (R_SUCCEEDED(splGetConfig(SPL_CFG_EXOSPHERE_API_VER, &ams_ver))) {
        out->ams_detected = true;
        out->ams_major = (u32)((ams_ver >> 56) & 0xFF);
        out->ams_minor = (u32)((ams_ver >> 48) & 0xFF);
        out->ams_micro = (u32)((ams_ver >> 40) & 0xFF);
        snprintf(out->ams_display, sizeof(out->ams_display), "%u.%u.%u", out->ams_major, out->ams_minor, out->ams_micro);
    }

    u64 emummc = 0;
    if (R_SUCCEEDED(splGetConfig(SPL_CFG_EXOSPHERE_EMUMMC, &emummc))) {
        out->boot = (emummc != 0) ? PANDO_BOOT_EMUMMC : PANDO_BOOT_SYSMMC;
    } else {
        out->boot = PANDO_BOOT_UNKNOWN;
    }

    out->blank_prodinfo_emummc = pando_ini_read_int(PANDO_EXOSPHERE_INI, "exosphere", "blank_prodinfo_emummc", -1);
    out->blank_prodinfo_sysmmc = pando_ini_read_int(PANDO_EXOSPHERE_INI, "exosphere", "blank_prodinfo_sysmmc", -1);

    const char *hosts_path = pando_active_hosts_path(out->boot);
    char *hosts = pando_read_text(hosts_path, NULL);
    if (hosts && strstr(hosts, PANDO_HOSTS_MARK) != NULL) {
        out->mode = PANDO_MODE_PANDO;
    } else {
        out->mode = PANDO_MODE_STOCK;
    }
    free(hosts);
}

static char *build_pando_hosts(void) {
    static const char *kTemplate =
        "# ============================================================\n"
        "#  " PANDO_HOSTS_MARK " (Pando Mode)\n"
        "#  Generated by Roots Launcher (AGPL-3.0). Last rule wins.\n"
        "# ============================================================\n\n"
        "# --- Core account, BAAS, push, BCAT, and NEX/NPLN services ---\n"
        PANDO_PRIMARY_IP " *.nintendo.com\n"
        PANDO_PRIMARY_IP " *.nintendo.co.jp\n"
        PANDO_PRIMARY_IP " accounts.nintendo.com\n"
        PANDO_PRIMARY_IP " api.accounts.nintendo.com\n"
        PANDO_PRIMARY_IP " m-lp1.baas.nintendo.com\n"
        PANDO_PRIMARY_IP " e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com\n"
        PANDO_PRIMARY_IP " cdn-image-e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com\n"
        PANDO_PRIMARY_IP " capi.lp1.op2.nintendo.net\n"
        PANDO_PRIMARY_IP " storage.hac.lp1.scsi.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " val.hac.penne.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " val.hac.lp1.penne.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " god.hac.lp1.penne.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " fro-3.hac.lp1.penne.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " dauth-lp1.ndas.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " aauth.hac.lp1.ndas.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " *.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " *srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g2*.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g2b309e01-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g23380901-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g2ee2e300-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g26cfaf00-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g20de2100-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g23932a00-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g25c08801-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g2df33d01-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g21f19300-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g21b61a00-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g23cb8900-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " g25b8e100-lp1.s.n.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " lp1.nso.nintendo.net\n"
        PANDO_PRIMARY_IP " app.lp1.five.nintendo.net\n"
        PANDO_PRIMARY_IP " api-lp1.znc.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " gw.hac.lp1.vermillion.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " dragons.hac.lp1.dragons.nintendo.net\n"
        PANDO_PRIMARY_IP " *.npln.nintendo.net\n"
        PANDO_PRIMARY_IP " gamesync.npln.nintendo.net\n"
        PANDO_PRIMARY_IP " bcat-list-lp1.cdn.nintendo.net\n"
        PANDO_PRIMARY_IP " bcat-data-lp1.cdn.nintendo.net\n"
        PANDO_PRIMARY_IP " bcat-topics-lp1.cdn.nintendo.net\n"
        PANDO_PRIMARY_IP " bvc-hac-lp1.cdn.nintendo.net\n\n"
        "# --- NAT-check (distinct primary/secondary IPs for PIA / MK8D) ---\n"
        PANDO_PRIMARY_IP " nncs1-lp1.n.n.srv.nintendo.net\n"
        PANDO_NNCS2_IP   " nncs2-lp1.n.n.srv.nintendo.net\n"
        PANDO_NNCS2_IP   " nncs2-*.n.n.srv.nintendo.net\n\n"
        "# --- Telemetry sink (200 OK on Pando server, never reaches Nintendo) ---\n"
        PANDO_PRIMARY_IP " receive-%.dg.srv.nintendo.net\n"
        PANDO_PRIMARY_IP " receive-%.er.srv.nintendo.net\n\n"
        "# --- Connectivity & speed test ---\n"
        PANDO_PRIMARY_IP " conntest.nintendowifi.net\n"
        PANDO_PRIMARY_IP " ctest.cdn.nintendo.net\n"
        PANDO_PRIMARY_IP " ctest-dl-lp1.cdn.nintendo.net\n"
        PANDO_PRIMARY_IP " ctest-ul-lp1.cdn.nintendo.net\n";
    return strdup(kTemplate);
}

static const char *kStockHostsBlock =
    "# Stock / Safe Nintendo DNS Block (generated by Roots Launcher)\n"
    "127.0.0.1 *nintendo*\n"
    "127.0.0.1 *nintendowifi.net\n"
    "95.216.149.205 *conntest.nintendowifi.net\n"
    "95.216.149.205 *ctest.cdn.nintendo.net\n";

bool pando_apply_pando_mode(char *err_buf, size_t err_cap) {
    PandoSystemInfo info;
    pando_query_system_info(&info);
    pando_trace("apply_pando: HOS=%s AMS=%s boot=%d", info.hos_display, info.ams_display, (int)info.boot);

    // 1. Copy Root CA to SD root and browser paths (never copy firmware-specific romfs_metadata.bin).
    if (!pando_copy_file("romfs:/certs/rootCA.pem", PANDO_ROOT_CA_SD)) {
        snprintf(err_buf, err_cap, "Failed to install sdmc:/rootCA.pem");
        return false;
    }
    for (size_t i = 0; i < sizeof(kBrowserCaPaths) / sizeof(kBrowserCaPaths[0]); i++) {
        if (!pando_copy_file("romfs:/certs/rootCA.pem", kBrowserCaPaths[i])) {
            snprintf(err_buf, err_cap, "Failed to install browser Root CA");
            return false;
        }
    }
    // Remove legacy romfs_metadata.bin if left over from older versions (prevents error 2210-1024).
    unlink("sdmc:/atmosphere/contents/0100000000000803/romfs_metadata.bin");

    // 2. Copy TLS / BCAT / game patches.
    if (!pando_copy_tree("romfs:/patches/exefs_patches", "sdmc:/atmosphere/exefs_patches") ||
        !pando_copy_tree("romfs:/patches/nro_patches", "sdmc:/atmosphere/nro_patches")) {
        snprintf(err_buf, err_cap, "Failed to copy Atmosphère patches");
        return false;
    }

    // 3. Configure DNS-MITM in system_settings.ini.
    if (!pando_ini_set_key(PANDO_SETTINGS_INI, "atmosphere", "enable_dns_mitm", "enable_dns_mitm = u8!0x1") ||
        !pando_ini_set_key(PANDO_SETTINGS_INI, "atmosphere", "add_defaults_to_dns_hosts", "add_defaults_to_dns_hosts = u8!0x0")) {
        snprintf(err_buf, err_cap, "Failed to update system_settings.ini");
        return false;
    }

    // 4. Write active NAND hosts file.
    char *hosts = build_pando_hosts();
    if (!hosts) {
        snprintf(err_buf, err_cap, "Out of memory building hosts");
        return false;
    }
    bool hosts_ok = pando_write_text(pando_active_hosts_path(info.boot), hosts);
    free(hosts);
    if (!hosts_ok) {
        snprintf(err_buf, err_cap, "Failed to write DNS-MITM hosts file");
        return false;
    }

    // 5. Preserve exosphere.ini when Client-PKI Fallback is installed!
    if (info.boot == PANDO_BOOT_EMUMMC) {
        if (pando_pki_is_installed()) {
            pando_trace("apply_pando: Client-PKI Fallback active -> exosphere.ini untouched");
        } else {
            pando_ini_set_key(PANDO_EXOSPHERE_INI, "exosphere", "blank_prodinfo_emummc", "blank_prodinfo_emummc=0");
        }
    }

    fsdevCommitDevice("sdmc");
    pando_trace("apply_pando: success");
    return true;
}

bool pando_apply_stock_mode(bool blank_prodinfo_emummc, char *err_buf, size_t err_cap) {
    PandoSystemInfo info;
    pando_query_system_info(&info);
    pando_trace("apply_stock: boot=%d blank=%d", (int)info.boot, (int)blank_prodinfo_emummc);

    // 1. Remove Pando Root CAs & patches & Client-PKI Fallback.
    unlink(PANDO_ROOT_CA_SD);
    pando_remove_tree("sdmc:/atmosphere/contents/0100000000000803");
    pando_remove_tree("sdmc:/atmosphere/nro_patches/disable_browser_ca_verification");
    for (size_t i = 0; i < sizeof(kManagedExefsPatches) / sizeof(kManagedExefsPatches[0]); i++) {
        char p[256];
        snprintf(p, sizeof(p), "sdmc:/atmosphere/exefs_patches/%s", kManagedExefsPatches[i]);
        pando_remove_tree(p);
    }
    if (pando_pki_is_installed()) {
        char pki_err[128] = {0};
        pando_pki_uninstall(pki_err, sizeof(pki_err));
    }
    pando_npln_clear();

    // 2. Restore Atmosphère DNS defaults + safe Nintendo block in hosts.
    if (!pando_ini_set_key(PANDO_SETTINGS_INI, "atmosphere", "enable_dns_mitm", "enable_dns_mitm = u8!0x1") ||
        !pando_ini_set_key(PANDO_SETTINGS_INI, "atmosphere", "add_defaults_to_dns_hosts", "add_defaults_to_dns_hosts = u8!0x1")) {
        snprintf(err_buf, err_cap, "Failed to update system_settings.ini");
        return false;
    }

    if (!pando_write_text(pando_active_hosts_path(info.boot), kStockHostsBlock)) {
        snprintf(err_buf, err_cap, "Failed to write Stock hosts file");
        return false;
    }

    // 3. Apply chosen blank_prodinfo_emummc (defaults to 1 = safe).
    if (info.boot == PANDO_BOOT_EMUMMC) {
        const char *val = blank_prodinfo_emummc ? "blank_prodinfo_emummc=1" : "blank_prodinfo_emummc=0";
        pando_ini_set_key(PANDO_EXOSPHERE_INI, "exosphere", "blank_prodinfo_emummc", val);
    }

    fsdevCommitDevice("sdmc");
    pando_trace("apply_stock: success");
    return true;
}

void pando_reboot_console(void) {
    fsdevCommitDevice("sdmc");
    spsmInitialize();
    spsmShutdown(true);
    spsmExit();
}
