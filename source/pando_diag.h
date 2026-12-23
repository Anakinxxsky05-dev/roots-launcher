// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_DIAG_H
#define PANDO_DIAG_H

#include "pando_config.h"

#define PANDO_DIAG_MAX_ROWS 14

typedef enum {
    DIAG_OK   = 0,
    DIAG_WARN = 1,
    DIAG_ERR  = 2,
    DIAG_INFO = 3,
} PandoDiagLevel;

typedef struct {
    char label[48];
    char value[112];
    PandoDiagLevel level;
} PandoDiagRow;

int pando_diag_run(const PandoSystemInfo *info, PandoDiagRow *rows, int max_rows);

#endif // PANDO_DIAG_H
