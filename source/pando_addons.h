// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_ADDONS_H
#define PANDO_ADDONS_H

#include <stdbool.h>
#include <stddef.h>

typedef void (*PandoAddonProgressFn)(int step, int total, const char *label);

// Add-on #1: Super Smash Bros. Ultimate — Pando Online Deluxe (Input Delay & Quickplay)
bool pando_addon_ssbu_is_installed(void);
bool pando_addon_ssbu_install(PandoAddonProgressFn cb, char *err_buf, size_t err_cap);
bool pando_addon_ssbu_uninstall(char *err_buf, size_t err_cap);

// Add-on #2: Stale Files Cleaner (legacy Prelude / Nextendo leftovers)
int pando_stale_count(void);
int pando_stale_clean(char *summary_buf, size_t summary_cap);

#endif // PANDO_ADDONS_H
