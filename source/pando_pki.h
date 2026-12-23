// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PANDO_PKI_H
#define PANDO_PKI_H

#include "pando_config.h"
#include <stdbool.h>
#include <stddef.h>

#define PANDO_PKI_DIR       "sdmc:/atmosphere/contents/4200000000000666"
#define PANDO_PKI_BOOTFLAG  "sdmc:/atmosphere/contents/4200000000000666/flags/boot2.flag"
#define PANDO_PKI_EXEFS     "sdmc:/atmosphere/contents/4200000000000666/exefs.nsp"
#define PANDO_PKI_MITM_LST  "sdmc:/atmosphere/contents/4200000000000666/mitm.lst"

typedef enum {
    PANDO_PKI_SUPPORT_OK_HOS22 = 0,
    PANDO_PKI_SUPPORT_OK_HOS23 = 1,
    PANDO_PKI_SUPPORT_BLOCKED  = 2, // HOS >= 23.6.0
} PandoPkiSupport;

bool pando_pki_is_installed(void);
bool pando_pki_is_recommended(const PandoSystemInfo *info);
PandoPkiSupport pando_pki_check_support(const PandoSystemInfo *info);
const char *pando_pki_required_ams_hint(const PandoSystemInfo *info);

bool pando_pki_install(const PandoSystemInfo *info, char *err_buf, size_t err_cap);
bool pando_pki_uninstall(char *err_buf, size_t err_cap);

#endif // PANDO_PKI_H
