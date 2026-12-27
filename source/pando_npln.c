// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_npln.h"
#include "pando_config.h"

#include <curl/curl.h>
#include <dirent.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

static bool resolve_console_game_name(const char *title_id_hex, char *out_name, size_t cap) {
    u64 tid = strtoull(title_id_hex, NULL, 16);
    if (tid == 0) return false;
    NsApplicationControlData *ctrl = (NsApplicationControlData *)calloc(1, sizeof(NsApplicationControlData));
    if (!ctrl) return false;
    u64 actual = 0;
    bool ok = false;
    if (R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage, tid, ctrl, sizeof(*ctrl), &actual)) &&
        actual >= sizeof(NacpStruct)) {
        NacpLanguageEntry *lang = NULL;
        if (R_SUCCEEDED(nacpGetLanguageEntry(&ctrl->nacp, &lang)) && lang && lang->name[0] != '\0') {
            snprintf(out_name, cap, "%s", lang->name);
            ok = true;
        }
    }
    free(ctrl);
    return ok;
}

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
        if (ncap > 512 * 1024) return 0;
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

static char *http_get_json(const char *url, long *out_code) {
    if (out_code) *out_code = 0;
    CURL *c = curl_easy_init();
    if (!c) return NULL;

    MemBuf buf = {0};
    struct curl_slist *hdrs = curl_slist_append(NULL, "User-Agent: Roots-Launcher/" ROOTS_VERSION_STR);
    hdrs = curl_slist_append(hdrs, "Accept: application/json");

    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &buf);

    CURLcode res = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (out_code) *out_code = code;

    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);

    if (res != CURLE_OK || code != 200 || !buf.data) {
        free(buf.data);
        return NULL;
    }
    return buf.data;
}

static bool json_get_str(const char *src, const char *key, char *out, size_t cap) {
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(src, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n') p++;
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

static int json_get_int(const char *src, const char *key, int fallback) {
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(src, pat);
    if (!p) return fallback;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n') p++;
    char *endp = NULL;
    long v = strtol(p, &endp, 10);
    return (endp != p) ? (int)v : fallback;
}

static unsigned char *b64_decode_alloc(const char *b64, size_t *out_len) {
    size_t in_len = strlen(b64);
    size_t buf_sz = (in_len * 3) / 4 + 8;
    unsigned char *out = (unsigned char *)malloc(buf_sz + 1);
    if (!out) return NULL;
    size_t olen = 0;
    if (mbedtls_base64_decode(out, buf_sz, &olen, (const unsigned char *)b64, in_len) != 0) {
        free(out);
        return NULL;
    }
    out[olen] = '\0';
    if (out_len) *out_len = olen;
    return out;
}

static bool verify_sha256_hex(const unsigned char *data, size_t len, const char *expected_hex) {
    unsigned char digest[32];
    mbedtls_sha256(data, len, digest, 0);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    hex[64] = '\0';
    return strcasecmp(hex, expected_hex) == 0;
}

int pando_npln_installed_count(void) {
    DIR *d = opendir(PANDO_NPLN_PATCH_DIR);
    if (!d) return 0;
    int n = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t l = strlen(ent->d_name);
        if (l > 4 && strcmp(ent->d_name + l - 4, ".ips") == 0) n++;
    }
    closedir(d);
    return n;
}

int pando_npln_local_revision(void) {
    char *txt = pando_read_text(PANDO_NPLN_REV_FILE, NULL);
    if (!txt) return 0;
    int rev = atoi(txt);
    free(txt);
    return rev;
}

bool pando_npln_clear(void) {
    pando_remove_tree(PANDO_NPLN_PATCH_DIR);
    fsdevCommitDevice("sdmc");
    return true;
}

bool pando_npln_fetch_view(PandoNplnCatalogView *out) {
    memset(out, 0, sizeof(*out));
    out->local_revision = pando_npln_local_revision();

    long code = 0;
    char *idx_env = http_get_json(PANDO_NPLN_TITLES_URL, &code);
    if (!idx_env) {
        snprintf(out->error_msg, sizeof(out->error_msg), "Catalog fetch failed (HTTP %ld)", code);
        return false;
    }

    char *b64_payload = (char *)malloc(strlen(idx_env) + 1);
    if (!b64_payload) {
        free(idx_env);
        snprintf(out->error_msg, sizeof(out->error_msg), "Out of memory");
        return false;
    }
    bool got_b64 = json_get_str(idx_env, "payload", b64_payload, strlen(idx_env) + 1);
    free(idx_env);
    if (!got_b64) {
        free(b64_payload);
        snprintf(out->error_msg, sizeof(out->error_msg), "Invalid catalog envelope");
        return false;
    }

    size_t idx_len = 0;
    char *idx_json = (char *)b64_decode_alloc(b64_payload, &idx_len);
    free(b64_payload);
    if (!idx_json) {
        snprintf(out->error_msg, sizeof(out->error_msg), "Failed to decode catalog payload");
        return false;
    }

    out->remote_revision = json_get_int(idx_json, "revision", 0);
    out->fetched = true;

    const char *tcur = strstr(idx_json, "\"titles\"");
    if (tcur) {
        while (out->count < PANDO_NPLN_MAX_ITEMS && (tcur = strstr(tcur, "\"title_id\"")) != NULL) {
            char tid[32] = {0};
            if (!json_get_str(tcur, "title_id", tid, sizeof(tid))) {
                tcur += 10;
                continue;
            }
            const char *next_title = strstr(tcur + 10, "\"title_id\"");
            const char *en = strstr(tcur, "\"enabled\"");
            bool enabled = true;
            if (en && (!next_title || en < next_title)) {
                const char *fpos = strstr(en, "false");
                const char *tpos = strstr(en, "true");
                if (fpos && (!tpos || fpos < tpos) && (!next_title || fpos < next_title)) {
                    enabled = false;
                }
            }
            if (enabled) {
                const char *bcur = tcur;
                while (out->count < PANDO_NPLN_MAX_ITEMS && (bcur = strstr(bcur, "\"build_id\"")) != NULL) {
                    if (next_title && bcur >= next_title) break;
                    char bid[72] = {0};
                    char gver[32] = "?";
                    // Look slightly before/around build_id for game_version
                    const char *search_start = (bcur - tcur > 64) ? (bcur - 64) : tcur;
                    json_get_str(search_start, "game_version", gver, sizeof(gver));
                    if (json_get_str(bcur, "build_id", bid, sizeof(bid))) {
                        PandoNplnItem *it = &out->items[out->count++];
                        snprintf(it->title_id, sizeof(it->title_id), "%s", tid);
                        snprintf(it->game_version, sizeof(it->game_version), "%s", gver);
                        snprintf(it->build_id, sizeof(it->build_id), "%s", bid);
                        it->game_present = resolve_console_game_name(tid, it->game_name, sizeof(it->game_name));
                        if (!it->game_present) {
                            snprintf(it->game_name, sizeof(it->game_name), "Title %s (Not on console)", tid);
                        }

                        char local_path[256];
                        snprintf(local_path, sizeof(local_path), "%s/%s.ips", PANDO_NPLN_PATCH_DIR, bid);
                        if (pando_file_exists(local_path)) {
                            if (out->remote_revision > 0 && out->local_revision < out->remote_revision) {
                                it->status = NPLN_STATUS_UPDATE_PENDING;
                                out->pending_count++;
                            } else {
                                it->status = NPLN_STATUS_INSTALLED;
                                out->installed_count++;
                            }
                        } else {
                            it->status = NPLN_STATUS_AVAILABLE;
                            out->available_count++;
                        }
                    }
                    bcur += 10;
                }
            }
            tcur += 10;
        }
    }

    free(idx_json);
    pando_trace("npln_view: remote_rev=%d local_rev=%d total=%d inst=%d pend=%d avail=%d",
                out->remote_revision, out->local_revision, out->count,
                out->installed_count, out->pending_count, out->available_count);
    return true;
}

bool pando_npln_sync(PandoNplnProgressFn cb, int *out_synced, char *err_buf, size_t err_cap) {
    if (out_synced) *out_synced = 0;
    pando_trace("npln_sync: fetching %s", PANDO_NPLN_TITLES_URL);
    if (cb) cb(1, 2, "Fetching online NPLN title index from pandoproject.net...");

    PandoNplnCatalogView view;
    if (!pando_npln_fetch_view(&view)) {
        snprintf(err_buf, err_cap, "%s", view.error_msg);
        return false;
    }

    // Clear old pando_npln directory before writing fresh verified patches (prevents stale/revoked patches).
    pando_remove_tree(PANDO_NPLN_PATCH_DIR);
    pando_ensure_dir(PANDO_NPLN_PATCH_DIR);

    int synced = 0;
    for (int i = 0; i < view.count; i++) {
        const PandoNplnItem *it = &view.items[i];
        char url[256];
        snprintf(url, sizeof(url), "%s/%s/%s", PANDO_NPLN_PATCHES_BASE, it->title_id, it->build_id);
        if (cb) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Downloading patch for %s (v%s)...", it->title_id, it->game_version);
            cb(i + 1, view.count, msg);
        }

        long pcode = 0;
        char *penv = http_get_json(url, &pcode);
        if (!penv) {
            pando_trace("npln_sync: skip %s/%s (HTTP %ld)", it->title_id, it->build_id, pcode);
            continue;
        }

        char *pb64 = (char *)malloc(strlen(penv) + 1);
        if (!pb64) {
            free(penv);
            continue;
        }
        bool ok_pb64 = json_get_str(penv, "payload", pb64, strlen(penv) + 1);
        free(penv);
        if (!ok_pb64) {
            free(pb64);
            continue;
        }

        size_t pjson_len = 0;
        char *pjson = (char *)b64_decode_alloc(pb64, &pjson_len);
        free(pb64);
        if (!pjson) continue;

        char ips_b64[8192] = {0};
        char sha_hex[80] = {0};
        if (json_get_str(pjson, "ips32_base64", ips_b64, sizeof(ips_b64)) &&
            json_get_str(pjson, "sha256", sha_hex, sizeof(sha_hex))) {
            size_t ips_len = 0;
            unsigned char *ips_bytes = b64_decode_alloc(ips_b64, &ips_len);
            if (ips_bytes) {
                bool valid_hdr = (ips_len >= 9 && memcmp(ips_bytes, "IPS32", 5) == 0);
                bool valid_sha = verify_sha256_hex(ips_bytes, ips_len, sha_hex);
                if (valid_hdr && valid_sha) {
                    char out_path[256];
                    snprintf(out_path, sizeof(out_path), "%s/%s.ips", PANDO_NPLN_PATCH_DIR, it->build_id);
                    FILE *f = fopen(out_path, "wb");
                    if (f) {
                        if (fwrite(ips_bytes, 1, ips_len, f) == ips_len) {
                            synced++;
                            pando_trace("npln_sync: installed %s (%zu bytes, sha256 OK)", out_path, ips_len);
                        }
                        fclose(f);
                    }
                } else {
                    pando_trace("npln_sync: rejected %s (hdr=%d sha=%d)", it->build_id, (int)valid_hdr, (int)valid_sha);
                }
                free(ips_bytes);
            }
        }
        free(pjson);
    }

    char rev_str[32];
    snprintf(rev_str, sizeof(rev_str), "%d\n", view.remote_revision);
    pando_write_text(PANDO_NPLN_REV_FILE, rev_str);
    fsdevCommitDevice("sdmc");

    if (out_synced) *out_synced = synced;
    pando_trace("npln_sync: done (rev=%d, %d/%d patches installed)", view.remote_revision, synced, view.count);
    return true;
}
