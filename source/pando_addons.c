// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_addons.h"
#include "pando_config.h"

#include <curl/curl.h>
#include <minizip/unzip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SSBU_ROOT     "sdmc:/atmosphere/contents/01006A800016E000"
#define SSBU_EXEFS    SSBU_ROOT "/exefs"
#define SSBU_PLUGINS  SSBU_ROOT "/romfs/skyline/plugins"
#define ADDON_TMP_DIR "sdmc:/switch/roots-launcher/tmp"

static size_t write_file_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    return fwrite(ptr, size, nmemb, (FILE *)userdata);
}

static bool download_to_file(const char *url, const char *dst, char *err_buf, size_t err_cap) {
    char parent[512];
    snprintf(parent, sizeof(parent), "%s", dst);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        if (!pando_ensure_dir(parent)) {
            snprintf(err_buf, err_cap, "Cannot create directory for download");
            return false;
        }
    }

    char tmp[540];
    snprintf(tmp, sizeof(tmp), "%s.part", dst);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        snprintf(err_buf, err_cap, "Cannot open temp file on SD");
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
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 12L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 90L);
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

    unlink(dst);
    if (rename(tmp, dst) != 0) {
        unlink(tmp);
        snprintf(err_buf, err_cap, "Failed to save downloaded file");
        return false;
    }
    return true;
}

// Extracts matching files from a ZIP archive.
// mode 0: extract files matching exact basenames into flat_dst_dir (e.g. main.npdm / subsdk9 / *.nro)
// mode 1: extract paths starting with "atmosphere/" relative to "sdmc:/"
static bool extract_zip(const char *zip_path, int mode, const char *flat_dst_dir,
                        const char *suffix_filter, char *err_buf, size_t err_cap) {
    unzFile uf = unzOpen(zip_path);
    if (!uf) {
        snprintf(err_buf, err_cap, "Failed to open downloaded ZIP");
        return false;
    }

    int extracted = 0;
    int status = unzGoToFirstFile(uf);
    unsigned char buf[16384];

    while (status == UNZ_OK) {
        char fname[256] = {0};
        unz_file_info finfo;
        if (unzGetCurrentFileInfo(uf, &finfo, fname, sizeof(fname) - 1, NULL, 0, NULL, 0) != UNZ_OK) {
            break;
        }
        size_t flen = strlen(fname);
        if (flen > 0 && fname[flen - 1] != '/' && strstr(fname, "..") == NULL) {
            const char *base = strrchr(fname, '/');
            base = base ? base + 1 : fname;

            char out_path[512] = {0};
            if (mode == 1) {
                if (strncmp(fname, "atmosphere/", 11) == 0 || strncmp(fname, "ultimate/", 9) == 0) {
                    snprintf(out_path, sizeof(out_path), "sdmc:/%s", fname);
                }
            } else {
                bool match = false;
                if (suffix_filter && suffix_filter[0]) {
                    size_t sl = strlen(suffix_filter);
                    size_t bl = strlen(base);
                    if (bl >= sl && strcmp(base + bl - sl, suffix_filter) == 0) match = true;
                } else {
                    if (strcmp(base, "main.npdm") == 0 || strcmp(base, "subsdk9") == 0) match = true;
                }
                if (match) {
                    snprintf(out_path, sizeof(out_path), "%s/%s", flat_dst_dir, base);
                }
            }

            if (out_path[0]) {
                char parent[512];
                snprintf(parent, sizeof(parent), "%s", out_path);
                char *sl = strrchr(parent, '/');
                if (sl) {
                    *sl = '\0';
                    pando_ensure_dir(parent);
                }
                if (unzOpenCurrentFile(uf) == UNZ_OK) {
                    FILE *out = fopen(out_path, "wb");
                    if (out) {
                        int rd;
                        while ((rd = unzReadCurrentFile(uf, buf, sizeof(buf))) > 0) {
                            fwrite(buf, 1, (size_t)rd, out);
                        }
                        fclose(out);
                        extracted++;
                    }
                    unzCloseCurrentFile(uf);
                }
            }
        }
        status = unzGoToNextFile(uf);
    }

    unzClose(uf);
    if (extracted == 0) {
        snprintf(err_buf, err_cap, "ZIP archive contained no expected files");
        return false;
    }
    return true;
}

bool pando_addon_ssbu_is_installed(void) {
    return pando_file_exists(SSBU_EXEFS "/subsdk9") &&
           pando_file_exists(SSBU_PLUGINS "/libssbu_online_deluxe.nro");
}

static void ensure_saltysd_ssbu_exception(void) {
    if (!pando_file_exists("sdmc:/atmosphere/contents/0000000000534C56") &&
        !pando_file_exists("sdmc:/SaltySD")) {
        return;
    }
    const char *exc_path = "sdmc:/SaltySD/exceptions.txt";
    char *txt = pando_read_text(exc_path, NULL);
    if (txt) {
        if (strstr(txt, "01006A800016E000") != NULL || strstr(txt, "01006a800016e000") != NULL) {
            free(txt);
            return;
        }
        size_t len = strlen(txt);
        char *out = (char *)malloc(len + 32);
        if (out) {
            snprintf(out, len + 32, "%s%sX01006A800016E000\n",
                     txt, (len > 0 && txt[len - 1] != '\n') ? "\n" : "");
            if (pando_write_text(exc_path, out)) {
                pando_trace("addon_ssbu: added X01006A800016E000 to %s (SaltyNX conflict guard)", exc_path);
            }
            free(out);
        }
        free(txt);
    } else {
        pando_ensure_dir("sdmc:/SaltySD");
        if (pando_write_text(exc_path, "X01006A800016E000\n")) {
            pando_trace("addon_ssbu: created %s with X01006A800016E000 (SaltyNX conflict guard)", exc_path);
        }
    }
}

bool pando_addon_ssbu_install(PandoAddonProgressFn cb, char *err_buf, size_t err_cap) {
    pando_trace("addon_ssbu: install start");
    pando_ensure_dir(SSBU_EXEFS);
    pando_ensure_dir(SSBU_PLUGINS);
    pando_ensure_dir(ADDON_TMP_DIR);

    const int total = 8;

    // 1. Skyline (exefs/main.npdm + exefs/subsdk9 from saad-script v1.4.3 — avoids skyline-dev beta crashes)
    if (cb) cb(1, total, "Downloading Skyline (compatible SSBU build)...");
    if (!download_to_file("https://github.com/saad-script/ssbu-online-deluxe/releases/download/v1.4.3/ssbu-online-deluxe-v1.4.3.zip",
                          ADDON_TMP_DIR "/skyline.zip", err_buf, err_cap) ||
        !extract_zip(ADDON_TMP_DIR "/skyline.zip", 0, SSBU_EXEFS, NULL, err_buf, err_cap)) {
        pando_remove_tree(ADDON_TMP_DIR);
        return false;
    }
    unlink(ADDON_TMP_DIR "/skyline.zip");

    // 2. ARCropolis v4.1.4 (Raytwo/ARCropolis — extracts both atmosphere/ and ultimate/arcropolis/resources/)
    if (cb) cb(2, total, "Downloading ARCropolis v4.1.4 (Raytwo/ARCropolis)...");
    if (!download_to_file("https://github.com/Raytwo/ARCropolis/releases/download/v4.1.4/release.zip",
                          ADDON_TMP_DIR "/arcropolis.zip", err_buf, err_cap) ||
        !extract_zip(ADDON_TMP_DIR "/arcropolis.zip", 1, NULL, NULL, err_buf, err_cap)) {
        pando_remove_tree(ADDON_TMP_DIR);
        return false;
    }
    unlink(ADDON_TMP_DIR "/arcropolis.zip");

    // 3. SsbuSync API 3 (project-ultelier/smash-ultelier)
    if (cb) cb(3, total, "Downloading SsbuSync API 3 (project-ultelier)...");
    if (!download_to_file("https://github.com/project-ultelier/smash-ultelier/releases/download/v2.0.0/ssbusync.zip",
                          ADDON_TMP_DIR "/ssbusync.zip", err_buf, err_cap) ||
        !extract_zip(ADDON_TMP_DIR "/ssbusync.zip", 0, SSBU_PLUGINS, ".nro", err_buf, err_cap)) {
        pando_remove_tree(ADDON_TMP_DIR);
        return false;
    }
    unlink(ADDON_TMP_DIR "/ssbusync.zip");
    // Remove optional OC bridge plugin (requires external 00FF0000BEEFB001 sysmodule)
    unlink(SSBU_PLUGINS "/libssbu_oc_bridge.nro");

    // 4-8. Individual Skyline plugin .nro files from their official GitHub Releases
    static const struct {
        const char *label;
        const char *url;
        const char *dst;
    } kPlugins[] = {
        {
            "Downloading nro-hook (ultimate-research)...",
            "https://github.com/ultimate-research/nro-hook-plugin/releases/download/v0.4.0/libnro_hook.nro",
            SSBU_PLUGINS "/libnro_hook.nro",
        },
        {
            "Downloading Smashline v1.6.7 (HDR-Development)...",
            "https://github.com/HDR-Development/smashline/releases/download/v1.6.7/libsmashline_plugin.nro",
            SSBU_PLUGINS "/libsmashline_plugin.nro",
        },
        {
            "Downloading imgui-smash (Coolsonickirby)...",
            "https://github.com/Coolsonickirby/imgui-smash/releases/download/v1.1.0/libimgui_smash.nro",
            SSBU_PLUGINS "/libimgui_smash.nro",
        },
        {
            "Downloading ssbu-pia-manager (project-ultelier)...",
            "https://github.com/project-ultelier/ssbu-pia-interface/releases/download/v2.0.0/libssbu_pia_manager.nro",
            SSBU_PLUGINS "/libssbu_pia_manager.nro",
        },
        {
            "Downloading SSBU Online Deluxe — Pando Edition (denebblue)...",
            "https://github.com/denebblue/ssbu-online-deluxe/releases/download/pando-v2.0.0-pia3-test.1/libssbu_online_deluxe.nro",
            SSBU_PLUGINS "/libssbu_online_deluxe.nro",
        },
    };

    for (int i = 0; i < 5; i++) {
        if (cb) cb(4 + i, total, kPlugins[i].label);
        if (!download_to_file(kPlugins[i].url, kPlugins[i].dst, err_buf, err_cap)) {
            pando_remove_tree(ADDON_TMP_DIR);
            return false;
        }
    }

    pando_remove_tree(ADDON_TMP_DIR);
    ensure_saltysd_ssbu_exception();
    fsdevCommitDevice("sdmc");
    pando_trace("addon_ssbu: install complete");
    return true;
}

bool pando_addon_ssbu_uninstall(char *err_buf, size_t err_cap) {
    (void)err_buf;
    (void)err_cap;
    pando_trace("addon_ssbu: uninstalling %s", SSBU_ROOT);
    pando_remove_tree(SSBU_ROOT);
    fsdevCommitDevice("sdmc");
    return true;
}

// --- Stale Files Cleaner (legacy Prelude / Nextendo leftovers & bundled game IPS) ---
static const char *kStalePaths[] = {
    "sdmc:/atmosphere/contents/010000000000B240",
    "sdmc:/atmosphere/contents/0100000000000803/romfs_metadata.bin",
    "sdmc:/atmosphere/contents/0100000000000803/romfs_metadata.bin.prelude-backup",
    "sdmc:/atmosphere/contents/00FF0000A11CE0FF",
    "sdmc:/atmosphere/exefs_patches/smb35spbattle",
    "sdmc:/atmosphere/contents/0100277011F1A000/romfs/Dat/sp_battle.dat",
    "sdmc:/prelude_trace.txt",
    "sdmc:/nextendo",
    "sdmc:/atmosphere/exefs_patches/amongus_no_dtls",
    "sdmc:/atmosphere/exefs_patches/dungeons2-nextendo",
    "sdmc:/atmosphere/exefs_patches/dwctrfriendlookup",
    "sdmc:/atmosphere/exefs_patches/dwctrtrustcertbypass",
    "sdmc:/atmosphere/exefs_patches/jamboreecertbypass",
    "sdmc:/atmosphere/exefs_patches/jd22-nextendo",
    "sdmc:/atmosphere/exefs_patches/legendsza-nextendo",
    "sdmc:/atmosphere/exefs_patches/mgspwcertbypass",
    "sdmc:/atmosphere/exefs_patches/mhrise-nextendo",
    "sdmc:/atmosphere/exefs_patches/nsogameboycertbypass",
    "sdmc:/atmosphere/exefs_patches/nsogbacertbypass",
    "sdmc:/atmosphere/exefs_patches/nsogenesiscertbypass",
    "sdmc:/atmosphere/exefs_patches/nson64certbypass",
    "sdmc:/atmosphere/exefs_patches/nson64peername",
    "sdmc:/atmosphere/exefs_patches/nsonescertbypass",
    "sdmc:/atmosphere/exefs_patches/nsosnescertbypass",
    "sdmc:/atmosphere/exefs_patches/overcooked2-nextendo",
    "sdmc:/atmosphere/exefs_patches/pkmn9gen-patches",
    "sdmc:/atmosphere/exefs_patches/pkmnswsh-nextendo",
    "sdmc:/atmosphere/exefs_patches/s3certbypass",
    "sdmc:/atmosphere/exefs_patches/s3peername",
    "sdmc:/atmosphere/exefs_patches/stardew-nextendo",
    "sdmc:/atmosphere/exefs_patches/terraria-nextendo",
    "sdmc:/atmosphere/exefs_patches/wondercertbypass",
    "sdmc:/atmosphere/exefs_patches/wonderpeername",
};

int pando_stale_count(void) {
    int count = 0;
    for (size_t i = 0; i < sizeof(kStalePaths) / sizeof(kStalePaths[0]); i++) {
        if (pando_file_exists(kStalePaths[i])) count++;
    }
    return count;
}

int pando_stale_clean(char *summary_buf, size_t summary_cap) {
    int removed = 0;
    for (size_t i = 0; i < sizeof(kStalePaths) / sizeof(kStalePaths[0]); i++) {
        if (pando_file_exists(kStalePaths[i])) {
            if (pando_remove_tree(kStalePaths[i])) {
                pando_trace("stale_clean: removed %s", kStalePaths[i]);
                removed++;
            }
        }
    }
    fsdevCommitDevice("sdmc");
    if (removed == 0) {
        snprintf(summary_buf, summary_cap, "No legacy/stale files found on SD card.");
    } else {
        snprintf(summary_buf, summary_cap, "Cleaned %d legacy Prelude/Nextendo item(s) cleanly!", removed);
    }
    return removed;
}
