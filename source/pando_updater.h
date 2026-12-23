// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_UPDATER_H
#define PANDO_UPDATER_H

#include <stdbool.h>
#include <stddef.h>

#define PANDO_GITHUB_LATEST_API "https://api.github.com/repos/Anakinxxsky05-dev/roots-launcher/releases/latest"

typedef struct {
    bool checked;
    bool update_available;
    char latest_tag[64];
    char download_url[512];
    char status_msg[160];
} PandoUpdateInfo;

bool pando_updater_check(PandoUpdateInfo *out);
bool pando_updater_install(const PandoUpdateInfo *info, const char *self_nro_path, char *err_buf, size_t err_cap);

#endif // PANDO_UPDATER_H
