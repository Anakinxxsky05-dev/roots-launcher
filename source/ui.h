// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef UI_H
#define UI_H

#include "pando_config.h"
#include "pando_diag.h"
#include "pando_updater.h"

#include <stdbool.h>

#define UI_WIDTH  1280
#define UI_HEIGHT 720

bool ui_init(void);
void ui_exit(void);

void ui_begin_frame(void);
void ui_end_frame(void);

void ui_draw_main(const PandoSystemInfo *info, bool pki_installed,
                  int selected_idx, const PandoUpdateInfo *upd, const char *toast);
void ui_draw_quickstart(int page, bool spanish);
void ui_draw_diagnostics(const PandoDiagRow *rows, int count);
void ui_draw_stock_confirm(const PandoSystemInfo *info);
void ui_draw_modal(const char *title, const char *line1, const char *line2);

#endif // UI_H
