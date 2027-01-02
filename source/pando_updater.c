// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_updater.h"
#include "pando_config.h"

#include <curl/curl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <unistd.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} MemBuf;

static size_t write_mem_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    MemBuf *m = (MemBuf *)userdata;
    if (m->len + n + 1 > m->cap) {
        size_t ncap = (m->len + n + 1) * 2;
        if (ncap > 256 * 1024) return 0;
        char *nd = (char *)realloc(m->data, ncap);
        if (!nd) return 0;
        m->data = nd;
        m->cap = ncap;
    }
    memcpy(m->data + m->len, ptr, n);
    m->len += n;
    m->data[m->len] = '\0';
    return n;
}

static bool json_extract_string(const char *json, const char *key, char *out, size_t cap) {
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < cap) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return i > 0;
}

static void parse_semver(const char *s, int *maj, int *min, int *pat) {
    *maj = *min = *pat = 0;
    if (*s == 'v' || *s == 'V') s++;
    sscanf(s, "%d.%d.%d", maj, min, pat);
}

bool pando_updater_check(PandoUpdateInfo *out) {
    memset(out, 0, sizeof(*out));
    CURL *c = curl_easy_init();
    if (!c) {
        snprintf(out->status_msg, sizeof(out->status_msg), "curl init failed");
        return false;
    }

    MemBuf buf = {0};
    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "User-Agent: Roots-Launcher/" ROOTS_VERSION_STR);
    hdrs = curl_slist_append(hdrs, "Accept: application/vnd.github+json");

    curl_easy_setopt(c, CURLOPT_URL, PANDO_GITHUB_LATEST_API);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &buf);

    CURLcode res = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);

    if (res != CURLE_OK || code != 200 || !buf.data) {
        free(buf.data);
        snprintf(out->status_msg, sizeof(out->status_msg), "Update check failed (HTTP %ld)", code);
        return false;
    }

    out->checked = true;
    if (!json_extract_string(buf.data, "tag_name", out->latest_tag, sizeof(out->latest_tag))) {
        free(buf.data);
        snprintf(out->status_msg, sizeof(out->status_msg), "No GitHub releases published yet");
        return false;
    }

    // Find browser_download_url ending in roots-launcher.nro
    const char *cursor = buf.data;
    while ((cursor = strstr(cursor, "\"browser_download_url\"")) != NULL) {
        char url[512] = {0};
        if (json_extract_string(cursor, "browser_download_url", url, sizeof(url))) {
            if (strstr(url, ".nro") != NULL) {
                snprintf(out->download_url, sizeof(out->download_url), "%s", url);
                break;
            }
        }
        cursor += 22;
    }
    free(buf.data);

    int cmaj, cmin, cpat, lmaj, lmin, lpat;
    parse_semver(ROOTS_VERSION_STR, &cmaj, &cmin, &cpat);
    parse_semver(out->latest_tag, &lmaj, &lmin, &lpat);

    if ((lmaj > cmaj) || (lmaj == cmaj && lmin > cmin) || (lmaj == cmaj && lmin == cmin && lpat > cpat)) {
        out->update_available = (out->download_url[0] != '\0');
        snprintf(out->status_msg, sizeof(out->status_msg), "Update available: %s", out->latest_tag);
    } else {
        out->update_available = false;
        snprintf(out->status_msg, sizeof(out->status_msg), "Up to date (%s)", ROOTS_VERSION_STR);
    }
    return true;
}

static size_t write_file_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    return fwrite(ptr, size, nmemb, (FILE *)userdata);
}

bool pando_updater_install(const PandoUpdateInfo *info, const char *self_nro_path, char *err_buf, size_t err_cap) {
    if (!info->update_available || info->download_url[0] == '\0') {
        snprintf(err_buf, err_cap, "No update URL available");
        return false;
    }

    const char *dst = (self_nro_path && self_nro_path[0]) ? self_nro_path
                                                          : "sdmc:/switch/roots-launcher/roots-launcher.nro";
    char tmp[540];
    snprintf(tmp, sizeof(tmp), "%s.new", dst);

    FILE *f = fopen(tmp, "wb");
    if (!f) {
        snprintf(err_buf, err_cap, "Cannot open temp file for update");
        return false;
    }

    CURL *c = curl_easy_init();
    if (!c) {
        fclose(f);
        unlink(tmp);
        snprintf(err_buf, err_cap, "curl init failed");
        return false;
    }

    struct curl_slist *hdrs = curl_slist_append(NULL, "User-Agent: Roots-Launcher/" ROOTS_VERSION_STR);
    curl_easy_setopt(c, CURLOPT_URL, info->download_url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_file_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);

    CURLcode res = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);
    fclose(f);

    if (res != CURLE_OK || code != 200) {
        unlink(tmp);
        snprintf(err_buf, err_cap, "Download failed (HTTP %ld)", code);
        return false;
    }

    // Verify NRO0 magic at offset 0x10
    FILE *chk = fopen(tmp, "rb");
    unsigned char hdr[20] = {0};
    bool valid = chk && fread(hdr, 1, sizeof(hdr), chk) == sizeof(hdr) && memcmp(hdr + 16, "NRO0", 4) == 0;
    if (chk) fclose(chk);
    if (!valid) {
        unlink(tmp);
        snprintf(err_buf, err_cap, "Downloaded file is not a valid NRO");
        return false;
    }

    // Release RomFS handle on the running NRO so Horizon OS allows replacing it.
    romfsExit();

    unlink(dst);
    bool replaced = (rename(tmp, dst) == 0);
    if (!replaced) {
        int r_err = errno;
        // Fallback: copy tmp -> dst in-place if rename fails across/within sdmc.
        FILE *src = fopen(tmp, "rb");
        FILE *out = src ? fopen(dst, "wb") : NULL;
        if (src && out) {
            char buf[16384];
            size_t n;
            bool io_ok = true;
            while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
                if (fwrite(buf, 1, n, out) != n) {
                    io_ok = false;
                    break;
                }
            }
            if (ferror(src)) io_ok = false;
            fclose(out);
            fclose(src);
            if (io_ok) {
                unlink(tmp);
                replaced = true;
            }
        } else {
            if (src) fclose(src);
            if (out) fclose(out);
        }
        if (!replaced) {
            unlink(tmp);
            romfsInit();
            snprintf(err_buf, err_cap, "Failed to replace NRO on SD (err %d)", r_err);
            return false;
        }
    }

    fsdevCommitDevice("sdmc");
    romfsInit();
    return true;
}
