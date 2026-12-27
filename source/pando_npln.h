// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_NPLN_H
#define PANDO_NPLN_H

#include <stdbool.h>
#include <stddef.h>

#define PANDO_NPLN_TITLES_URL   "https://pandoproject.net/api/npln/v1/titles"
#define PANDO_NPLN_PATCHES_BASE "https://pandoproject.net/api/npln/v1/patches"
#define PANDO_NPLN_PATCH_DIR    "sdmc:/atmosphere/exefs_patches/pando_npln"

typedef void (*PandoNplnProgressFn)(int step, int total, const char *label);

int pando_npln_installed_count(void);
bool pando_npln_sync(PandoNplnProgressFn cb, int *out_synced, char *err_buf, size_t err_cap);
bool pando_npln_clear(void);

#endif // PANDO_NPLN_H
