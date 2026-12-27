// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_diag.h"
#include "pando_addons.h"
#include "pando_pki.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static void add_row(PandoDiagRow *rows, int *count, int max_rows,
                    const char *label, const char *value, PandoDiagLevel level) {
    if (*count >= max_rows) return;
    snprintf(rows[*count].label, sizeof(rows[*count].label), "%s", label);
    snprintf(rows[*count].value, sizeof(rows[*count].value), "%s", value);
    rows[*count].level = level;
    (*count)++;
}

static bool probe_tcp(const char *ip, int port, int timeout_ms) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    inet_pton(AF_INET, ip, &addr.sin_addr);

    int rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
    bool ok = (rc == 0);
    if (!ok) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(fd, &wfds);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        if (select(fd + 1, NULL, &wfds, NULL, &tv) > 0) {
            int so_err = 0;
            socklen_t slen = sizeof(so_err);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 && so_err == 0) {
                ok = true;
            }
        }
    }
    close(fd);
    return ok;
}

int pando_diag_run(const PandoSystemInfo *info, PandoDiagRow *rows, int max_rows) {
    int n = 0;
    char buf[112];

    // 1. Firmware & Atmosphere version check
    snprintf(buf, sizeof(buf), "HOS %s  |  Atmosphere %s", info->hos_display, info->ams_display);
    PandoDiagLevel fw_lvl = info->ams_detected ? DIAG_OK : DIAG_WARN;
    add_row(rows, &n, max_rows, "System / CFW", buf, fw_lvl);

    // 2. NAND & exosphere.ini
    const char *boot_str = (info->boot == PANDO_BOOT_EMUMMC) ? "emuMMC" :
                           (info->boot == PANDO_BOOT_SYSMMC) ? "sysNAND" : "Unknown";
    int active_blank = (info->boot == PANDO_BOOT_EMUMMC) ? info->blank_prodinfo_emummc : info->blank_prodinfo_sysmmc;
    snprintf(buf, sizeof(buf), "%s  |  blank_prodinfo=%s",
             boot_str, active_blank == 1 ? "1 (Blanked)" : (active_blank == 0 ? "0 (Real)" : "unset"));
    add_row(rows, &n, max_rows, "NAND / Exosphere", buf,
            (info->boot == PANDO_BOOT_EMUMMC) ? DIAG_OK : DIAG_WARN);

    // 3. Client-PKI Fallback + Atmosphere version match
    bool pki = pando_pki_is_installed();
    PandoPkiSupport sup = pando_pki_check_support(info);
    if (pki) {
        bool ams_ok = true;
        if (sup == PANDO_PKI_SUPPORT_OK_HOS23 && info->ams_detected &&
            (info->ams_major < 1 || (info->ams_major == 1 && info->ams_minor < 12))) {
            ams_ok = false;
        }
        snprintf(buf, sizeof(buf), "Installed (%s)", pando_pki_required_ams_hint(info));
        add_row(rows, &n, max_rows, "Client-PKI Fallback", buf, ams_ok ? DIAG_OK : DIAG_WARN);
    } else if (pando_pki_is_recommended(info)) {
        snprintf(buf, sizeof(buf), "Not installed — recommended (%s)", pando_pki_required_ams_hint(info));
        add_row(rows, &n, max_rows, "Client-PKI Fallback", buf, DIAG_WARN);
    } else {
        add_row(rows, &n, max_rows, "Client-PKI Fallback", "Not needed (real PRODINFO)", DIAG_INFO);
    }

    // 4. DNS-MITM hosts file
    const char *hpath = pando_active_hosts_path(info->boot);
    char *htext = pando_read_text(hpath, NULL);
    bool has_mark = htext && strstr(htext, PANDO_HOSTS_MARK) != NULL;
    bool has_ip = htext && strstr(htext, PANDO_PRIMARY_IP) != NULL;
    bool has_nncs2 = htext && strstr(htext, PANDO_NNCS2_IP) != NULL;
    free(htext);
    if (has_mark && has_ip && has_nncs2) {
        add_row(rows, &n, max_rows, "DNS-MITM Hosts", "Pando Mode active (Primary + NNCS2 OK)", DIAG_OK);
    } else if (has_mark) {
        add_row(rows, &n, max_rows, "DNS-MITM Hosts", "Pando hosts outdated — re-apply Pando Mode", DIAG_WARN);
    } else {
        add_row(rows, &n, max_rows, "DNS-MITM Hosts", "Stock / Nintendo DNS block", DIAG_INFO);
    }

    // 5. system_settings.ini flags
    int dns_mitm = pando_ini_read_int(PANDO_SETTINGS_INI, "atmosphere", "enable_dns_mitm", -1);
    int add_def  = pando_ini_read_int(PANDO_SETTINGS_INI, "atmosphere", "add_defaults_to_dns_hosts", -1);
    snprintf(buf, sizeof(buf), "dns_mitm=%d  |  add_defaults=%d", dns_mitm, add_def);
    PandoDiagLevel ini_lvl = (dns_mitm == 1) ? DIAG_OK : DIAG_ERR;
    if (info->mode == PANDO_MODE_PANDO && add_def == 1) ini_lvl = DIAG_WARN;
    add_row(rows, &n, max_rows, "system_settings.ini", buf, ini_lvl);

    // 6. Root CA & TLS patches
    bool ca_sd = pando_file_exists(PANDO_ROOT_CA_SD);
    bool ca_br = pando_file_exists("sdmc:/atmosphere/contents/0100000000000803/romfs/browser/RootCaEtc.pem");
    bool ssl_p = pando_file_exists("sdmc:/atmosphere/exefs_patches/disable_ca_verification");
    snprintf(buf, sizeof(buf), "rootCA=%s | BrowserCA=%s | TLS patches=%s",
             ca_sd ? "OK" : "NO", ca_br ? "OK" : "NO", ssl_p ? "OK" : "NO");
    add_row(rows, &n, max_rows, "Certificates & Patches", buf,
            (info->mode == PANDO_MODE_PANDO) ? ((ca_sd && ca_br && ssl_p) ? DIAG_OK : DIAG_ERR) : DIAG_INFO);

    // 7. Residual files & conflicts
    bool legacy_meta = pando_file_exists("sdmc:/atmosphere/contents/0100000000000803/romfs_metadata.bin");
    char *def_hosts = pando_read_text(PANDO_HOSTS_DEFAULT, NULL);
    bool def_conflict = def_hosts && strstr(def_hosts, "127.0.0.1") != NULL && info->mode == PANDO_MODE_PANDO;
    free(def_hosts);
    bool salty_conflict = false;
    if (pando_addon_ssbu_is_installed() && pando_file_exists("sdmc:/atmosphere/contents/0000000000534C56")) {
        char *exc = pando_read_text("sdmc:/SaltySD/exceptions.txt", NULL);
        if (!exc || (strstr(exc, "01006A800016E000") == NULL && strstr(exc, "01006a800016e000") == NULL)) {
            salty_conflict = true;
        }
        free(exc);
    }
    if (legacy_meta) {
        add_row(rows, &n, max_rows, "Residual / Conflicts", "Legacy romfs_metadata.bin found — re-apply Pando Mode", DIAG_ERR);
    } else if (salty_conflict) {
        add_row(rows, &n, max_rows, "Residual / Conflicts", "SaltyNX active without Smash exception — reinstall Smash Add-on", DIAG_WARN);
    } else if (def_conflict) {
        add_row(rows, &n, max_rows, "Residual / Conflicts", "default.txt has 127.0.0.1 rules (check for DNS conflicts)", DIAG_WARN);
    } else {
        add_row(rows, &n, max_rows, "Residual / Conflicts", "No known conflicts or stale files detected", DIAG_OK);
    }

    // 8. Live server connectivity probe
    bool reach = probe_tcp(PANDO_PRIMARY_IP, 443, 2500);
    snprintf(buf, sizeof(buf), "%s:443 -> %s", PANDO_PRIMARY_IP, reach ? "Reachable (OK)" : "Unreachable (check Wi-Fi)");
    add_row(rows, &n, max_rows, "Pando Server Probe", buf, reach ? DIAG_OK : DIAG_ERR);

    return n;
}
