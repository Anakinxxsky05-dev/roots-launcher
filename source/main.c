// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "pando_addons.h"
#include "pando_config.h"
#include "pando_diag.h"
#include "pando_npln.h"
#include "pando_pki.h"
#include "pando_updater.h"
#include "ui.h"

#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

typedef enum {
    SCR_MAIN = 0,
    SCR_ADDONS,
    SCR_NPLN,
    SCR_QUICKSTART,
    SCR_DIAG,
    SCR_STOCK_CONFIRM,
    SCR_STOCK_DONE,
    SCR_PKI_PROMPT,
} AppScreen;

static void on_ssbu_progress(int step, int total, const char *label) {
    ui_draw_progress("Installing Smash Ultimate — Pando Online Deluxe", step, total, label);
}

static void on_npln_progress(int step, int total, const char *label) {
    ui_draw_progress("Syncing Online NPLN Game Patches", step, total, label);
}

int main(int argc, char **argv) {
    const char *self_nro = (argc > 0 && argv[0]) ? argv[0] : "";

    romfsInit();
    setsysInitialize();
    splInitialize();
    nsInitialize();
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    if (!ui_init()) {
        curl_global_cleanup();
        socketExit();
        nsExit();
        splExit();
        setsysExit();
        romfsExit();
        return 1;
    }

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    PandoSystemInfo info;
    pando_query_system_info(&info);
    bool pki_installed = pando_pki_is_installed();
    bool ssbu_installed = pando_addon_ssbu_is_installed();
    int stale_count = pando_stale_count();
    int npln_count = pando_npln_installed_count();
    int npln_rev = pando_npln_local_revision();
    PandoNplnCatalogView npln_view;
    memset(&npln_view, 0, sizeof(npln_view));
    pando_trace("=== Roots Launcher v%s started ===", ROOTS_VERSION_STR);
    pando_trace("sys: HOS=%s AMS=%s boot=%d mode=%s pki=%d ssbu=%d stale=%d blank_emu=%d",
                info.hos_display, info.ams_display, (int)info.boot,
                info.mode == PANDO_MODE_PANDO ? "PANDO" : "STOCK",
                (int)pki_installed, (int)ssbu_installed, stale_count, info.blank_prodinfo_emummc);

    PandoUpdateInfo upd;
    memset(&upd, 0, sizeof(upd));
    PandoDiagRow diag_rows[PANDO_DIAG_MAX_ROWS];
    int diag_count = 0;

    AppScreen screen = SCR_MAIN;
    if (info.mode == PANDO_MODE_PANDO &&
        pando_pki_is_recommended(&info) &&
        !pki_installed &&
        pando_pki_check_support(&info) != PANDO_PKI_SUPPORT_BLOCKED) {
        screen = SCR_PKI_PROMPT;
    }
    int selected = 0;
    int addon_sel = 0;
    int qs_page = 0;
    bool qs_spanish = false;
    char toast[160] = "";
    bool dirty = true;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 k = padGetButtonsDown(&pad);

        if (k == 0 && !dirty) {
            svcSleepThread(16000000ULL); // ~60 Hz input polling when idle
            continue;
        }

        if (screen == SCR_MAIN) {
            if (k & HidNpadButton_Plus) break;
            if (k & HidNpadButton_Minus) {
                ui_draw_modal("Rebooting Console", "Applying changes and restarting Atmosphère...", NULL);
                svcSleepThread(900000000ULL);
                pando_reboot_console();
            }
            if (k & HidNpadButton_AnyUp) { selected = (selected + 5) % 6; dirty = true; }
            if (k & HidNpadButton_AnyDown) { selected = (selected + 1) % 6; dirty = true; }
            if (k & (HidNpadButton_R | HidNpadButton_L)) {
                ssbu_installed = pando_addon_ssbu_is_installed();
                stale_count = pando_stale_count();
                npln_count = pando_npln_installed_count();
                npln_rev = pando_npln_local_revision();
                screen = SCR_ADDONS;
                dirty = true;
            }

            if (k & HidNpadButton_Y) {
                dirty = true;
                if (upd.update_available) {
                    ui_draw_modal("Installing Update", "Downloading latest Roots Launcher from GitHub...", upd.latest_tag);
                    char err[128] = {0};
                    if (pando_updater_install(&upd, self_nro, err, sizeof(err))) {
                        snprintf(toast, sizeof(toast), "Updated to %s! Reopen Roots Launcher from hbmenu.", upd.latest_tag);
                        upd.update_available = false;
                    } else {
                        snprintf(toast, sizeof(toast), "Update error: %s", err);
                    }
                } else {
                    ui_draw_modal("Checking for Updates", "Querying GitHub Releases...", NULL);
                    pando_updater_check(&upd);
                    snprintf(toast, sizeof(toast), "%s", upd.status_msg);
                }
            }

            if (k & HidNpadButton_A) {
                dirty = true;
                char err[128] = {0};
                if (selected == 0) {
                    ui_draw_modal("Applying Pando Mode", "Writing DNS-MITM hosts, Root CA, and system patches...", NULL);
                    if (pando_apply_pando_mode(err, sizeof(err))) {
                        pando_query_system_info(&info);
                        // Automatically sync fresh NPLN game patches from pandoproject.net (best-effort if offline).
                        int synced = 0;
                        char npln_err[128] = {0};
                        if (pando_npln_sync(on_npln_progress, &synced, npln_err, sizeof(npln_err))) {
                            npln_count = pando_npln_installed_count();
                            npln_rev = pando_npln_local_revision();
                            snprintf(toast, sizeof(toast), "Pando Mode enabled + %d NPLN patch(es) synced (Rev %d)! Press '-' to reboot.", synced, npln_rev);
                        } else {
                            snprintf(toast, sizeof(toast), "Pando Mode enabled! (NPLN catalog offline: sync later in Add-ons)");
                        }
                    } else {
                        snprintf(toast, sizeof(toast), "Error: %s", err);
                    }
                } else if (selected == 1) {
                    screen = SCR_STOCK_CONFIRM;
                } else if (selected == 2) {
                    if (pki_installed) {
                        ui_draw_modal("Removing Client-PKI Fallback", "Disabling network_mitm...", NULL);
                        if (pando_pki_uninstall(err, sizeof(err))) {
                            pki_installed = false;
                            snprintf(toast, sizeof(toast), "Client-PKI Fallback removed. Press '-' to reboot.");
                        } else {
                            snprintf(toast, sizeof(toast), "Error: %s", err);
                        }
                    } else {
                        ui_draw_modal("Installing Client-PKI Fallback", pando_pki_required_ams_hint(&info), NULL);
                        if (pando_pki_install(&info, err, sizeof(err))) {
                            pki_installed = true;
                            snprintf(toast, sizeof(toast), "Client-PKI Fallback installed! exosphere.ini untouched. Press '-' to reboot.");
                        } else {
                            snprintf(toast, sizeof(toast), "PKI Fallback: %s", err);
                        }
                    }
                } else if (selected == 3) {
                    qs_page = 0;
                    screen = SCR_QUICKSTART;
                } else if (selected == 4) {
                    ui_draw_modal("Running Diagnostics", "Checking firmware, DNS, conflicts, and server...", NULL);
                    pando_query_system_info(&info);
                    diag_count = pando_diag_run(&info, diag_rows, PANDO_DIAG_MAX_ROWS);
                    pando_trace("diag: ran %d checks", diag_count);
                    for (int i = 0; i < diag_count; i++) {
                        pando_trace("diag[%d]: %s = %s (lvl=%d)", i, diag_rows[i].label, diag_rows[i].value, (int)diag_rows[i].level);
                    }
                    screen = SCR_DIAG;
                } else if (selected == 5) {
                    ui_draw_modal("Checking for Updates", "Querying GitHub Releases...", NULL);
                    pando_updater_check(&upd);
                    pando_trace("updater: %s (avail=%d tag=%s)", upd.status_msg, (int)upd.update_available, upd.latest_tag);
                    snprintf(toast, sizeof(toast), "%s", upd.status_msg);
                }
            }

            if (screen == SCR_MAIN && dirty) {
                ui_draw_main(&info, pki_installed, selected, &upd, toast);
                dirty = false;
            }

        } else if (screen == SCR_ADDONS) {
            if (k & HidNpadButton_Plus) break;
            if (k & (HidNpadButton_L | HidNpadButton_R | HidNpadButton_B)) {
                screen = SCR_MAIN;
                dirty = true;
            }
            if (k & HidNpadButton_AnyUp) { addon_sel = (addon_sel + 5) % 6; dirty = true; }
            if (k & HidNpadButton_AnyDown) { addon_sel = (addon_sel + 1) % 6; dirty = true; }

            if (k & HidNpadButton_A) {
                dirty = true;
                char err[160] = {0};
                if (addon_sel == 0) {
                    if (pando_addon_ssbu_install(on_ssbu_progress, err, sizeof(err))) {
                        ssbu_installed = true;
                        snprintf(toast, sizeof(toast), "Smash Ultimate — Pando Online Deluxe installed!");
                    } else {
                        snprintf(toast, sizeof(toast), "Smash Add-on error: %s", err);
                    }
                } else if (addon_sel == 1) {
                    ui_draw_modal("Stale Files Cleaner", "Scanning and removing legacy Prelude/Nextendo files...", NULL);
                    pando_stale_clean(toast, sizeof(toast));
                    stale_count = pando_stale_count();
                } else if (addon_sel == 2) {
                    ui_draw_modal("Checking NPLN Catalog", "Fetching available patches from pandoproject.net...", NULL);
                    pando_npln_fetch_view(&npln_view);
                    screen = SCR_NPLN;
                } else {
                    snprintf(toast, sizeof(toast), "This Add-on slot is reserved for future Pando Network tools.");
                }
            }

            if (k & HidNpadButton_X) {
                if (addon_sel == 0 && ssbu_installed) {
                    dirty = true;
                    char err[128] = {0};
                    ui_draw_modal("Uninstalling Smash Add-on", "Removing 01006A800016E000 mod files...", NULL);
                    if (pando_addon_ssbu_uninstall(err, sizeof(err))) {
                        ssbu_installed = false;
                        snprintf(toast, sizeof(toast), "Smash Ultimate — Pando Online Deluxe uninstalled.");
                    } else {
                        snprintf(toast, sizeof(toast), "Uninstall error: %s", err);
                    }
                } else if (addon_sel == 2 && npln_count > 0) {
                    dirty = true;
                    pando_npln_clear();
                    npln_count = 0;
                    npln_rev = 0;
                    snprintf(toast, sizeof(toast), "Cleared synced NPLN game patches (pando_npln).");
                }
            }

            if (screen == SCR_ADDONS && dirty) {
                ui_draw_addons(&info, ssbu_installed, stale_count, npln_count, npln_rev, addon_sel, toast);
                dirty = false;
            }

        } else if (screen == SCR_NPLN) {
            if (k & (HidNpadButton_B | HidNpadButton_Plus)) {
                npln_count = pando_npln_installed_count();
                npln_rev = pando_npln_local_revision();
                screen = SCR_ADDONS;
                dirty = true;
            }
            if (k & HidNpadButton_Y) {
                ui_draw_modal("Refreshing NPLN Catalog", "Querying pandoproject.net/api/npln/v1/titles...", NULL);
                pando_npln_fetch_view(&npln_view);
                snprintf(toast, sizeof(toast), npln_view.fetched ? "Catalog refreshed (Rev %d)." : "Catalog fetch failed.", npln_view.remote_revision);
                dirty = true;
            }
            if (k & HidNpadButton_A) {
                int synced = 0;
                char err[128] = {0};
                if (pando_npln_sync(on_npln_progress, &synced, err, sizeof(err))) {
                    pando_npln_fetch_view(&npln_view);
                    npln_count = pando_npln_installed_count();
                    npln_rev = pando_npln_local_revision();
                    snprintf(toast, sizeof(toast), "Synced %d patch(es) at Rev %d! Press '-' in Main to reboot.", synced, npln_rev);
                } else {
                    snprintf(toast, sizeof(toast), "Sync error: %s", err);
                }
                dirty = true;
            }
            if (k & HidNpadButton_X) {
                pando_npln_clear();
                pando_npln_fetch_view(&npln_view);
                npln_count = 0;
                npln_rev = 0;
                snprintf(toast, sizeof(toast), "Cleared local NPLN patches.");
                dirty = true;
            }
            if (screen == SCR_NPLN && dirty) {
                ui_draw_npln_catalog(&npln_view, toast);
                dirty = false;
            }

        } else if (screen == SCR_QUICKSTART) {
            if (k & (HidNpadButton_B | HidNpadButton_Plus)) { screen = SCR_MAIN; dirty = true; }
            if (k & (HidNpadButton_AnyLeft | HidNpadButton_L)) { qs_page = (qs_page + 1) % 2; dirty = true; }
            if (k & (HidNpadButton_AnyRight | HidNpadButton_R)) { qs_page = (qs_page + 1) % 2; dirty = true; }
            if (k & HidNpadButton_X) { qs_spanish = !qs_spanish; dirty = true; }
            if (screen == SCR_QUICKSTART && dirty) { ui_draw_quickstart(qs_page, qs_spanish); dirty = false; }

        } else if (screen == SCR_DIAG) {
            if (k & (HidNpadButton_B | HidNpadButton_Plus)) { screen = SCR_MAIN; dirty = true; }
            if (k & HidNpadButton_X) {
                ui_draw_modal("Running Diagnostics", "Re-checking firmware, DNS, conflicts, and server...", NULL);
                pando_query_system_info(&info);
                diag_count = pando_diag_run(&info, diag_rows, PANDO_DIAG_MAX_ROWS);
                dirty = true;
            }
            if (screen == SCR_DIAG && dirty) { ui_draw_diagnostics(diag_rows, diag_count); dirty = false; }

        } else if (screen == SCR_STOCK_CONFIRM) {
            if (k & (HidNpadButton_B | HidNpadButton_Plus)) {
                screen = SCR_MAIN;
                dirty = true;
            } else if (k & (HidNpadButton_A | HidNpadButton_Y)) {
                bool blank = (k & HidNpadButton_A) != 0;
                char err[128] = {0};
                ui_draw_modal("Applying Stock Mode", "Cleaning Pando files and restoring Nintendo DNS block...", NULL);
                if (pando_apply_stock_mode(blank, err, sizeof(err))) {
                    pando_query_system_info(&info);
                    pki_installed = pando_pki_is_installed();
                    npln_count = pando_npln_installed_count();
                    npln_rev = pando_npln_local_revision();
                    screen = SCR_STOCK_DONE;
                } else {
                    snprintf(toast, sizeof(toast), "Error: %s", err);
                    screen = SCR_MAIN;
                }
                dirty = true;
            }
            if (screen == SCR_STOCK_CONFIRM && dirty) { ui_draw_stock_confirm(&info); dirty = false; }

        } else if (screen == SCR_STOCK_DONE) {
            if (k & HidNpadButton_A) {
                ui_draw_modal("Rebooting Console", "Stock Mode applied. Restarting Atmosphère...", NULL);
                svcSleepThread(900000000ULL);
                pando_reboot_console();
            }
            if (screen == SCR_STOCK_DONE && dirty) { ui_draw_stock_done(); dirty = false; }

        } else if (screen == SCR_PKI_PROMPT) {
            if (k & (HidNpadButton_B | HidNpadButton_Plus)) {
                screen = SCR_MAIN;
                dirty = true;
            } else if (k & HidNpadButton_A) {
                char err[128] = {0};
                ui_draw_modal("Installing Client-PKI Fallback", pando_pki_required_ams_hint(&info), NULL);
                if (pando_pki_install(&info, err, sizeof(err))) {
                    pki_installed = true;
                    ui_draw_modal("Rebooting Console", "Client-PKI Fallback enabled. Restarting Atmosphère...", NULL);
                    svcSleepThread(900000000ULL);
                    pando_reboot_console();
                } else {
                    snprintf(toast, sizeof(toast), "PKI Fallback: %s", err);
                    screen = SCR_MAIN;
                    dirty = true;
                }
            }
            if (screen == SCR_PKI_PROMPT && dirty) { ui_draw_pki_prompt(&info); dirty = false; }
        }
    }

    ui_exit();
    curl_global_cleanup();
    socketExit();
    nsExit();
    splExit();
    setsysExit();
    romfsExit();
    return 0;
}
