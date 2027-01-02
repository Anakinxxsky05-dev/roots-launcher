// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_pki.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool pando_pki_is_installed(void) {
    return pando_file_exists(PANDO_PKI_BOOTFLAG) && pando_file_exists(PANDO_PKI_EXEFS);
}

bool pando_pki_is_recommended(const PandoSystemInfo *info) {
    if (info->boot == PANDO_BOOT_EMUMMC && info->blank_prodinfo_emummc == 1) return true;
    if (info->boot == PANDO_BOOT_SYSMMC && info->blank_prodinfo_sysmmc == 1) return true;
    return false;
}

PandoPkiSupport pando_pki_check_support(const PandoSystemInfo *info) {
    // Experimental: allow HOS 23.6.x using the 23.5.0 network_mitm binary; block >= 23.7.0.
    if (info->hos_major > 23 || (info->hos_major == 23 && info->hos_minor >= 7)) {
        return PANDO_PKI_SUPPORT_BLOCKED;
    }
    if (info->hos_major == 23) {
        return PANDO_PKI_SUPPORT_OK_HOS23;
    }
    return PANDO_PKI_SUPPORT_OK_HOS22;
}

const char *pando_pki_required_ams_hint(const PandoSystemInfo *info) {
    PandoPkiSupport sup = pando_pki_check_support(info);
    if (sup == PANDO_PKI_SUPPORT_BLOCKED) return "Blocked on HOS 23.7.0+ (safety guard)";
    if (sup == PANDO_PKI_SUPPORT_OK_HOS23) {
        if (info->hos_minor >= 6) return "HOS 23.6.0 experimental (uses 23.5.0 binary)";
        return "HOS 23.5.0 requires Atmosphere 1.12.3";
    }
    return "HOS 22.5.0 requires Atmosphere 1.11.2";
}

static bool write_network_mitm_section(bool enable, bool hos23) {
    static const char *kHos22Enabled =
        "[network_mitm]\n"
        "enable_ssl = u8!0x1\n"
        "targeted_device_pki_mode = u8!0x1\n"
        "mitm_program_ids = str!0100000000000025 010000000000001E 010000000000002F\n"
        "trace_internal_pki = u8!0x1\n"
        "enable_device_cert_fallback = u8!0x1\n"
        "device_cert_fallback_program_ids = str!0100000000000025 010000000000001E 010000000000002F\n"
        "enable_account_link_diagnostic = u8!0x0\n"
        "should_mitm_all = u8!0x0\n"
        "should_dump_ssl_traffic = u8!0x0\n"
        "should_disable_ssl_verification = u8!0x0\n";

    static const char *kHos23Enabled =
        "[network_mitm]\n"
        "enable_ssl = u8!0x1\n"
        "targeted_device_pki_mode = u8!0x1\n"
        "mitm_program_ids = str!0100000000000025 010000000000001E 010000000000002F 0100000000000030\n"
        "trace_internal_pki = u8!0x1\n"
        "enable_device_cert_fallback = u8!0x1\n"
        "device_cert_fallback_program_ids = str!0100000000000025 010000000000001E 010000000000002F 0100000000000030\n"
        "enable_account_link_diagnostic = u8!0x0\n"
        "should_mitm_all = u8!0x0\n"
        "should_dump_ssl_traffic = u8!0x0\n"
        "should_disable_ssl_verification = u8!0x0\n";

    static const char *kDisabled =
        "[network_mitm]\n"
        "enable_ssl = u8!0x0\n"
        "enable_device_cert_fallback = u8!0x0\n";

    const char *block = !enable ? kDisabled : (hos23 ? kHos23Enabled : kHos22Enabled);

    char *text = pando_read_text(PANDO_SETTINGS_INI, NULL);
    if (!text) text = strdup("");
    if (!text) return false;

    size_t cap = strlen(text) + strlen(block) + 128;
    char *out = (char *)malloc(cap);
    if (!out) {
        free(text);
        return false;
    }
    size_t olen = 0;
    out[0] = '\0';

#define EMIT(s, n) do { \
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

    bool in_sec = false, saw_sec = false;
    char *line = text;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line + 1) : strlen(line);
        const char *t = line;
        while (*t == ' ' || *t == '\t') t++;
        if (*t == '[') {
            in_sec = (strncmp(t, "[network_mitm]", 14) == 0);
            if (in_sec) {
                saw_sec = true;
                EMIT(block, strlen(block));
            } else {
                EMIT(line, llen);
            }
        } else if (!in_sec) {
            EMIT(line, llen);
        }
        line = nl ? nl + 1 : NULL;
    }
    if (!saw_sec) {
        if (olen > 0 && out[olen - 1] != '\n') EMIT("\n", 1);
        EMIT(block, strlen(block));
    }

#undef EMIT
    free(text);
    bool ok = pando_write_text(PANDO_SETTINGS_INI, out);
    free(out);
    return ok;
}

bool pando_pki_install(const PandoSystemInfo *info, char *err_buf, size_t err_cap) {
    PandoPkiSupport sup = pando_pki_check_support(info);
    if (sup == PANDO_PKI_SUPPORT_BLOCKED) {
        snprintf(err_buf, err_cap, "Blocked on HOS %s (safety guard for >= 23.7.0)", info->hos_display);
        return false;
    }

    bool hos23 = (sup == PANDO_PKI_SUPPORT_OK_HOS23);
    const char *src_nsp = hos23 ? "romfs:/pki_fallback/exefs_hos23.nsp"
                                : "romfs:/pki_fallback/exefs_hos22.nsp";

    if (!pando_file_exists(src_nsp)) {
        snprintf(err_buf, err_cap, "Missing bundled %s", hos23 ? "exefs_hos23.nsp" : "exefs_hos22.nsp");
        return false;
    }

    if (!pando_copy_file(src_nsp, PANDO_PKI_EXEFS) ||
        !pando_copy_file("romfs:/pki_fallback/mitm.lst", PANDO_PKI_MITM_LST) ||
        !pando_copy_file("romfs:/pki_fallback/boot2.flag", PANDO_PKI_BOOTFLAG)) {
        snprintf(err_buf, err_cap, "Failed to install network_mitm files to SD");
        return false;
    }

    if (!write_network_mitm_section(true, hos23)) {
        snprintf(err_buf, err_cap, "Failed to update [network_mitm] in system_settings.ini");
        return false;
    }

    fsdevCommitDevice("sdmc");
    pando_trace("pki_install: installed %s (HOS %s)", hos23 ? "hos23" : "hos22", info->hos_display);
    return true;
}

bool pando_pki_uninstall(char *err_buf, size_t err_cap) {
    pando_remove_tree(PANDO_PKI_DIR);
    if (!write_network_mitm_section(false, false)) {
        snprintf(err_buf, err_cap, "Failed to disable [network_mitm] in system_settings.ini");
        return false;
    }
    fsdevCommitDevice("sdmc");
    pando_trace("pki_uninstall: removed network_mitm");
    return true;
}
