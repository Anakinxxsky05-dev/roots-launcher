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
#define PANDO_NPLN_REV_FILE     "sdmc:/atmosphere/exefs_patches/pando_npln/revision.txt"
#define PANDO_NPLN_MAX_ITEMS    32

typedef enum {
    NPLN_STATUS_AVAILABLE      = 0, // In catalog, not yet installed locally
    NPLN_STATUS_INSTALLED      = 1, // Installed and matches current catalog revision
    NPLN_STATUS_UPDATE_PENDING = 2, // Installed, but remote catalog has newer revision
} PandoNplnItemStatus;

typedef struct {
    char title_id[32];
    char game_name[96];
    char game_version[32];
    char build_id[72];
    bool game_present;
    PandoNplnItemStatus status;
} PandoNplnItem;

typedef struct {
    bool fetched;
    int remote_revision;
    int local_revision;
    int count;
    int installed_count;
    int pending_count;
    int available_count;
    PandoNplnItem items[PANDO_NPLN_MAX_ITEMS];
    char error_msg[128];
} PandoNplnCatalogView;

typedef void (*PandoNplnProgressFn)(int step, int total, const char *label);

int pando_npln_installed_count(void);
int pando_npln_local_revision(void);
bool pando_npln_fetch_view(PandoNplnCatalogView *out);
bool pando_npln_sync(PandoNplnProgressFn cb, int *out_synced, char *err_buf, size_t err_cap);
bool pando_npln_clear(void);

#endif // PANDO_NPLN_H
