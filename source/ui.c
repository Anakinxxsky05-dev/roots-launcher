// Roots Launcher — Nintendo Switch homebrew launcher for Pando Project.
// Copyright (C) 2026 Pando Project
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui.h"
#include "pando_pki.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

// Color palette: Pure Black background + Indigo accent (RGBA8888 little-endian ABGR)
static inline u32 rgba(u8 r, u8 g, u8 b, u8 a) {
    return ((u32)a << 24) | ((u32)b << 16) | ((u32)g << 8) | (u32)r;
}

#define COL_BG          rgba(0, 0, 0, 255)
#define COL_CARD        rgba(18, 18, 26, 255)
#define COL_CARD_SEL    rgba(30, 27, 60, 255)
#define COL_BORDER      rgba(55, 58, 92, 255)
#define COL_INDIGO      rgba(99, 102, 241, 255)
#define COL_INDIGO_LT   rgba(165, 180, 252, 255)
#define COL_TEXT        rgba(245, 246, 252, 255)
#define COL_MUTED       rgba(156, 163, 184, 255)
#define COL_OK          rgba(52, 211, 153, 255)
#define COL_WARN        rgba(251, 191, 36, 255)
#define COL_ERR         rgba(248, 113, 113, 255)

static NWindow *g_win = NULL;
static Framebuffer g_fb;
static u32 *g_frame = NULL;
static u32 g_stride = 0;

static FT_Library g_ft = NULL;
static FT_Face g_font_reg = NULL;
static FT_Face g_font_bold = NULL;

// Simple in-memory glyph cache so FreeType only rasterizes each (font, size, codepoint) once.
#define GLYPH_CACHE_CAP 1024
typedef struct {
    u64 key; // (bold << 40) | (size_px << 32) | codepoint
    bool used;
    int width;
    int rows;
    int left;
    int top;
    int advance;
    u8 *bitmap;
} CachedGlyph;

static CachedGlyph g_glyph_cache[GLYPH_CACHE_CAP];

static void glyph_cache_clear(void) {
    for (int i = 0; i < GLYPH_CACHE_CAP; i++) {
        free(g_glyph_cache[i].bitmap);
        g_glyph_cache[i].bitmap = NULL;
        g_glyph_cache[i].used = false;
    }
}

static const CachedGlyph *glyph_cache_get(bool bold, int size_px, u32 cp) {
    u64 key = ((u64)(bold ? 1 : 0) << 40) | ((u64)(size_px & 0xFF) << 32) | (u64)cp;
    u32 idx = (u32)((key * 2654435761ULL) >> 22) & (GLYPH_CACHE_CAP - 1);
    for (int probe = 0; probe < GLYPH_CACHE_CAP; probe++) {
        CachedGlyph *e = &g_glyph_cache[(idx + (u32)probe) & (GLYPH_CACHE_CAP - 1)];
        if (!e->used) {
            FT_Face face = (bold && g_font_bold) ? g_font_bold : g_font_reg;
            if (!face) return NULL;
            FT_Set_Pixel_Sizes(face, 0, (FT_UInt)size_px);
            if (FT_Load_Char(face, cp, FT_LOAD_RENDER) != 0) return NULL;
            FT_GlyphSlot g = face->glyph;
            e->key = key;
            e->used = true;
            e->width = (int)g->bitmap.width;
            e->rows = (int)g->bitmap.rows;
            e->left = g->bitmap_left;
            e->top = g->bitmap_top;
            e->advance = (int)(g->advance.x >> 6);
            if (e->width > 0 && e->rows > 0) {
                size_t bytes = (size_t)e->width * (size_t)e->rows;
                e->bitmap = (u8 *)malloc(bytes);
                if (e->bitmap) {
                    for (int r = 0; r < e->rows; r++) {
                        memcpy(e->bitmap + (size_t)r * (size_t)e->width,
                               g->bitmap.buffer + r * g->bitmap.pitch,
                               (size_t)e->width);
                    }
                }
            }
            return e;
        }
        if (e->key == key) return e;
    }
    return NULL;
}

bool ui_init(void) {
    g_win = nwindowGetDefault();
    if (R_FAILED(framebufferCreate(&g_fb, g_win, UI_WIDTH, UI_HEIGHT, PIXEL_FORMAT_RGBA_8888, 2))) {
        return false;
    }
    if (R_FAILED(framebufferMakeLinear(&g_fb))) {
        framebufferClose(&g_fb);
        return false;
    }
    if (FT_Init_FreeType(&g_ft) != 0) {
        framebufferClose(&g_fb);
        return false;
    }
    FT_New_Face(g_ft, "romfs:/fonts/Montserrat-Regular.ttf", 0, &g_font_reg);
    FT_New_Face(g_ft, "romfs:/fonts/Montserrat-Bold.ttf", 0, &g_font_bold);
    if (!g_font_bold) g_font_bold = g_font_reg;
    return g_font_reg != NULL;
}

void ui_exit(void) {
    glyph_cache_clear();
    if (g_font_bold && g_font_bold != g_font_reg) FT_Done_Face(g_font_bold);
    if (g_font_reg) FT_Done_Face(g_font_reg);
    if (g_ft) FT_Done_FreeType(g_ft);
    framebufferClose(&g_fb);
}

void ui_begin_frame(void) {
    g_frame = (u32 *)framebufferBegin(&g_fb, &g_stride);
    g_stride /= 4;
    if (!g_frame) return;
    // COL_BG is pure black (0xFF000000); alpha isn't needed on opaque XRGB/RGBA scanout,
    // so memset 0 clears the entire 1280x720 framebuffer in <1 ms.
    memset(g_frame, 0, (size_t)UI_HEIGHT * (size_t)g_stride * sizeof(u32));
}

void ui_end_frame(void) {
    framebufferEnd(&g_fb);
    g_frame = NULL;
}

static void fill_rect(int x, int y, int w, int h, u32 col) {
    if (!g_frame) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > UI_WIDTH) w = UI_WIDTH - x;
    if (y + h > UI_HEIGHT) h = UI_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (int row = y; row < y + h; row++) {
        u32 *p = g_frame + (u32)row * g_stride + x;
        for (int colx = 0; colx < w; colx++) p[colx] = col;
    }
}

static void stroke_rect(int x, int y, int w, int h, int t, u32 col) {
    fill_rect(x, y, w, t, col);
    fill_rect(x, y + h - t, w, t, col);
    fill_rect(x, y, t, h, col);
    fill_rect(x + w - t, y, t, h, col);
}

static u32 ui_decode_utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)(*s);
    if (*p < 0x80) { (*s)++; return *p; }
    if ((*p & 0xE0) == 0xC0 && p[1]) {
        u32 cp = ((u32)(p[0] & 0x1F) << 6) | (u32)(p[1] & 0x3F);
        (*s) += 2;
        return cp;
    }
    if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) {
        u32 cp = ((u32)(p[0] & 0x0F) << 12) | ((u32)(p[1] & 0x3F) << 6) | (u32)(p[2] & 0x3F);
        (*s) += 3;
        return cp;
    }
    (*s)++;
    return '?';
}

static void draw_text(int x, int y, int size_px, u32 col, bool bold, const char *text) {
    if (!g_frame || !text) return;
    u8 cr = col & 0xFF, cg = (col >> 8) & 0xFF, cb = (col >> 16) & 0xFF;
    int pen_x = x;
    int baseline = y + size_px;
    const char *p = text;
    while (*p) {
        u32 cp = ui_decode_utf8(&p);
        const CachedGlyph *g = glyph_cache_get(bold, size_px, cp);
        if (!g) continue;
        if (g->bitmap) {
            int gx = pen_x + g->left;
            int gy = baseline - g->top;
            for (int by = 0; by < g->rows; by++) {
                int dy = gy + by;
                if (dy < 0 || dy >= UI_HEIGHT) continue;
                u32 *dst = g_frame + (u32)dy * g_stride;
                const u8 *src = g->bitmap + (size_t)by * (size_t)g->width;
                for (int bx = 0; bx < g->width; bx++) {
                    int dx = gx + bx;
                    if (dx < 0 || dx >= UI_WIDTH) continue;
                    u8 a = src[bx];
                    if (a == 0) continue;
                    if (a == 255) {
                        dst[dx] = rgba(cr, cg, cb, 255);
                    } else {
                        u32 bg = dst[dx];
                        u8 br = bg & 0xFF, bgc = (bg >> 8) & 0xFF, bb = (bg >> 16) & 0xFF;
                        u8 nr = (u8)((cr * a + br * (255 - a)) / 255);
                        u8 ng = (u8)((cg * a + bgc * (255 - a)) / 255);
                        u8 nb = (u8)((cb * a + bb * (255 - a)) / 255);
                        dst[dx] = rgba(nr, ng, nb, 255);
                    }
                }
            }
        }
        pen_x += g->advance;
    }
}

static void draw_header_tabs(const char *subtitle, int active_tab) {
    fill_rect(0, 0, UI_WIDTH, 86, COL_CARD);
    fill_rect(0, 84, UI_WIDTH, 2, COL_INDIGO);
    draw_text(48, 18, 30, COL_TEXT, true, "Roots Launcher");
    draw_text(305, 25, 18, COL_INDIGO_LT, true, "v" ROOTS_VERSION_STR "  •  Pando Project");
    if (subtitle) draw_text(48, 54, 16, COL_MUTED, false, subtitle);

    if (active_tab >= 0) {
        // Tab pills on the right: [ Main ]  [ Add-ons ]  (L / R)
        int tx1 = 918, tx2 = 1068, ty = 22, tw = 136, th = 42;
        bool t0 = (active_tab == 0);
        bool t1 = (active_tab == 1);
        fill_rect(tx1, ty, tw, th, t0 ? COL_INDIGO : COL_BG);
        stroke_rect(tx1, ty, tw, th, 1, t0 ? COL_INDIGO : COL_BORDER);
        draw_text(tx1 + 36, ty + 11, 17, t0 ? COL_TEXT : COL_MUTED, true, "Main");

        fill_rect(tx2, ty, tw, th, t1 ? COL_INDIGO : COL_BG);
        stroke_rect(tx2, ty, tw, th, 1, t1 ? COL_INDIGO : COL_BORDER);
        draw_text(tx2 + 24, ty + 11, 17, t1 ? COL_TEXT : COL_MUTED, true, "Add-ons");
    }
}

static void draw_header(const char *subtitle) {
    draw_header_tabs(subtitle, -1);
}

static void draw_footer(const char *hints) {
    fill_rect(0, UI_HEIGHT - 54, UI_WIDTH, 54, COL_CARD);
    fill_rect(0, UI_HEIGHT - 54, UI_WIDTH, 2, COL_BORDER);
    draw_text(48, UI_HEIGHT - 38, 17, COL_MUTED, false, hints);
}

void ui_draw_main(const PandoSystemInfo *info, bool pki_installed,
                  int selected_idx, const PandoUpdateInfo *upd, const char *toast) {
    ui_begin_frame();
    draw_header_tabs("Open-Source Switch Launcher (AGPL-3.0)  |  pandoproject.net", 0);

    // Status summary card
    fill_rect(48, 108, 1184, 96, COL_CARD);
    stroke_rect(48, 108, 1184, 96, 2, COL_BORDER);

    bool is_pando = (info->mode == PANDO_MODE_PANDO);
    draw_text(72, 122, 20, COL_MUTED, false, "Current Mode:");
    draw_text(228, 120, 22, is_pando ? COL_OK : COL_INDIGO_LT, true,
              is_pando ? "PANDO NETWORK" : "STOCK / NINTENDO");

    char sysline[160];
    snprintf(sysline, sizeof(sysline), "HOS %s  •  Atmosphere %s  •  %s  •  Client-PKI Fallback: %s",
             info->hos_display, info->ams_display,
             (info->boot == PANDO_BOOT_EMUMMC) ? "emuMMC" : "sysNAND",
             pki_installed ? "INSTALLED" : "OFF");
    draw_text(72, 160, 17, COL_MUTED, false, sysline);

    // Update banner if available
    if (upd && upd->update_available) {
        fill_rect(860, 122, 348, 34, COL_INDIGO);
        char ustr[96];
        snprintf(ustr, sizeof(ustr), "Update %s ready! Press Y", upd->latest_tag);
        draw_text(876, 128, 16, COL_TEXT, true, ustr);
    }

    // Menu items
    const char *titles[6] = {
        "Enable / Refresh Pando Mode",
        "Return to Stock / Nintendo Mode",
        pki_installed ? "Uninstall Client-PKI Fallback (network_mitm)"
                      : "Install Client-PKI Fallback (for blanked serials)",
        "Quick Start: How to Sign In (EN / ES)",
        "Diagnostics (Firmware, DNS, Conflicts, Server)",
        "Check for Updates (GitHub Releases)",
    };
    const char *descs[6] = {
        "Write Pando DNS-MITM hosts, Root CA, and patches. Preserves exosphere.ini if PKI Fallback is active.",
        "Cleanly remove Pando files, block Nintendo DNS, and keep blank_prodinfo_emummc=1 (recommended).",
        pando_pki_required_ams_hint(info),
        "Step-by-step login instructions for first-time users on pandoproject.net.",
        "Inspect HOS/Atmosphere versions, exosphere.ini, DNS-MITM, residual files, and server reachability.",
        (upd && upd->checked) ? upd->status_msg : "Check GitHub Releases for a newer version of Roots Launcher.",
    };

    for (int i = 0; i < 6; i++) {
        int y = 224 + i * 68;
        bool sel = (i == selected_idx);
        fill_rect(48, y, 1184, 58, sel ? COL_CARD_SEL : COL_CARD);
        stroke_rect(48, y, 1184, 58, sel ? 2 : 1, sel ? COL_INDIGO : COL_BORDER);
        if (sel) fill_rect(48, y, 6, 58, COL_INDIGO);
        draw_text(72, y + 8, 19, sel ? COL_TEXT : COL_INDIGO_LT, true, titles[i]);
        draw_text(72, y + 33, 14, COL_MUTED, false, descs[i]);
    }

    if (toast && toast[0]) {
        fill_rect(48, 636, 1184, 24, COL_BG);
        draw_text(56, 636, 16, COL_OK, true, toast);
    }

    draw_footer("D-Pad: Navigate  |  A: Select  |  L/R: Add-ons  |  Y: Update  |  -: Reboot  |  +: Exit");
    ui_end_frame();
}

void ui_draw_addons(const PandoSystemInfo *info, bool ssbu_installed, int stale_count,
                    int npln_count, int npln_rev, int selected_idx, const char *toast) {
    ui_begin_frame();
    draw_header_tabs("Optional Community Add-ons & Online Game Patches (pandoproject.net)", 1);

    // Info banner
    fill_rect(48, 108, 1184, 72, COL_CARD);
    stroke_rect(48, 108, 1184, 72, 2, COL_BORDER);
    char hdr[160];
    snprintf(hdr, sizeof(hdr), "Active Mode: %s  •  Game mods and NPLN patches are downloaded on-demand (zero game IPS bundled in NRO)",
             (info->mode == PANDO_MODE_PANDO) ? "PANDO NETWORK" : "STOCK / NINTENDO");
    draw_text(72, 134, 16, COL_MUTED, false, hdr);

    char stale_title[96];
    char stale_desc[140];
    if (stale_count > 0) {
        snprintf(stale_title, sizeof(stale_title), "Stale Files Cleaner  [%d legacy item(s) found]", stale_count);
        snprintf(stale_desc, sizeof(stale_desc), "Clean old Prelude/Nextendo leftovers and legacy bundled game IPS folders.");
    } else {
        snprintf(stale_title, sizeof(stale_title), "Stale Files Cleaner  [Clean]");
        snprintf(stale_desc, sizeof(stale_desc), "No legacy Prelude/Nextendo leftovers detected on your SD card.");
    }

    char npln_title[96];
    if (npln_count > 0) {
        snprintf(npln_title, sizeof(npln_title), "Online Game Patches (NPLN Catalog)  [%d synced • Rev %d]", npln_count, npln_rev);
    } else {
        snprintf(npln_title, sizeof(npln_title), "Online Game Patches (NPLN Catalog)  [Not synced]");
    }

    const char *titles[6] = {
        ssbu_installed ? "Smash Ultimate — Pando Online Deluxe  [INSTALLED]"
                       : "Smash Ultimate — Pando Online Deluxe  [NOT INSTALLED]",
        stale_title,
        npln_title,
        "Reserved Slot — Future Add-on",
        "Reserved Slot — Future Add-on",
        "Reserved Slot — Future Add-on",
    };
    const char *descs[6] = {
        ssbu_installed ? "denebblue/ssbu-online-deluxe (AGPL-3.0). Press A to Reinstall/Update, or X to Uninstall."
                       : "Downloads Skyline, ARCropolis, SsbuSync API 3, nro-hook, Smashline, imgui, PIA & Pando Online Deluxe.",
        stale_desc,
        "Inspect available, installed, and pending game patches from pandoproject.net/api/npln/v1.",
        "Available space for upcoming Pando Network game add-ons and tools.",
        "Available space for upcoming Pando Network game add-ons and tools.",
        "Available space for upcoming Pando Network game add-ons and tools.",
    };

    for (int i = 0; i < 6; i++) {
        int y = 200 + i * 70;
        bool sel = (i == selected_idx);
        bool reserved = (i >= 3);
        fill_rect(48, y, 1184, 60, sel ? COL_CARD_SEL : COL_CARD);
        stroke_rect(48, y, 1184, 60, sel ? 2 : 1, sel ? COL_INDIGO : COL_BORDER);
        if (sel) fill_rect(48, y, 6, 60, COL_INDIGO);

        u32 tcol = reserved ? COL_MUTED : (sel ? COL_TEXT : COL_INDIGO_LT);
        if (i == 0 && ssbu_installed) tcol = COL_OK;
        if (i == 1 && stale_count > 0) tcol = COL_WARN;
        if (i == 2 && npln_count > 0) tcol = COL_OK;
        draw_text(72, y + 9, 19, tcol, !reserved, titles[i]);
        draw_text(72, y + 35, 14, COL_MUTED, false, descs[i]);
    }

    if (toast && toast[0]) {
        fill_rect(48, 636, 1184, 24, COL_BG);
        draw_text(56, 636, 16, COL_OK, true, toast);
    }

    draw_footer("D-Pad: Navigate  |  A: Install / Open  |  X: Uninstall / Clear  |  L/R: Main Menu  |  +: Exit");
    ui_end_frame();
}

void ui_draw_npln_catalog(const PandoNplnCatalogView *view, const char *toast) {
    ui_begin_frame();
    draw_header("Online Game Patches — NPLN Catalog (pandoproject.net)");

    // Summary banner
    fill_rect(48, 108, 1184, 76, COL_CARD);
    stroke_rect(48, 108, 1184, 76, 2, COL_BORDER);
    if (!view->fetched) {
        draw_text(72, 126, 19, COL_ERR, true, "Unable to reach pandoproject.net/api/npln/v1/titles");
        draw_text(72, 154, 15, COL_MUTED, false, view->error_msg[0] ? view->error_msg : "Check Wi-Fi connection and press X to retry.");
    } else {
        char line1[160], line2[160];
        bool outdated = (view->remote_revision > 0 && view->local_revision > 0 && view->local_revision < view->remote_revision);
        snprintf(line1, sizeof(line1), "Catalog Revision: %d   •   Installed Revision: %d%s",
                 view->remote_revision, view->local_revision,
                 outdated ? "  (UPDATE PENDING)" : (view->local_revision >= view->remote_revision && view->installed_count > 0 ? "  (UP TO DATE)" : ""));
        draw_text(72, 122, 19, outdated ? COL_WARN : COL_OK, true, line1);

        snprintf(line2, sizeof(line2), "Total: %d   •   Installed: %d   •   Pending Update: %d   •   Available: %d",
                 view->count, view->installed_count, view->pending_count, view->available_count);
        draw_text(72, 152, 16, COL_MUTED, false, line2);
    }

    if (view->fetched && view->count == 0) {
        fill_rect(48, 206, 1184, 60, COL_CARD);
        stroke_rect(48, 206, 1184, 60, 1, COL_BORDER);
        draw_text(72, 226, 18, COL_MUTED, false, "No active NPLN patches are currently published in the catalog.");
    } else {
        for (int i = 0; i < view->count && i < 7; i++) {
            const PandoNplnItem *it = &view->items[i];
            int y = 204 + i * 58;
            fill_rect(48, y, 1184, 50, COL_CARD);
            stroke_rect(48, y, 1184, 50, 1, COL_BORDER);

            u32 badge = COL_INDIGO_LT;
            const char *st_label = "AVAILABLE (Not installed)";
            if (it->status == NPLN_STATUS_INSTALLED) {
                badge = COL_OK;
                st_label = "INSTALLED (Up to date)";
            } else if (it->status == NPLN_STATUS_UPDATE_PENDING) {
                badge = COL_WARN;
                st_label = "UPDATE PENDING (Old revision)";
            }

            fill_rect(48, y, 6, 50, badge);
            char left[160];
            snprintf(left, sizeof(left), "%s  (v%s)", it->game_name, it->game_version);
            draw_text(70, y + 15, 16, it->game_present ? COL_TEXT : COL_MUTED, it->game_present, left);
            draw_text(860, y + 15, 16, badge, true, st_label);
        }
    }

    if (toast && toast[0]) {
        fill_rect(48, 636, 1184, 24, COL_BG);
        draw_text(56, 636, 16, COL_OK, true, toast);
    }

    draw_footer("A: Sync / Update All Patches  |  Y: Refresh Catalog  |  X: Clear Local Patches  |  B: Back");
    ui_end_frame();
}

void ui_draw_quickstart(int page, bool spanish) {
    ui_begin_frame();
    draw_header(spanish ? "Guía Rápida — Cómo iniciar sesión en Pando Project"
                        : "Quick Start — How to Sign In to Pando Project");

    fill_rect(48, 110, 1184, 520, COL_CARD);
    stroke_rect(48, 110, 1184, 520, 2, COL_INDIGO);

    if (!spanish) {
        if (page == 0) {
            draw_text(80, 134, 24, COL_INDIGO_LT, true, "Page 1/2 — Setup & Atmosphere Requirements");
            draw_text(80, 184, 19, COL_TEXT, true, "1. Create a Pando Project account");
            draw_text(104, 214, 17, COL_MUTED, false, "Visit https://pandoproject.net on your phone or PC and register for free.");
            draw_text(80, 260, 19, COL_TEXT, true, "2. Enable Pando Mode in Roots Launcher");
            draw_text(104, 290, 17, COL_MUTED, false, "Select 'Enable / Refresh Pando Mode' and press A to configure DNS-MITM and Root CA.");
            draw_text(80, 336, 19, COL_TEXT, true, "3. Blanked Serial? (XAW00000000000) -> Client-PKI Fallback");
            draw_text(104, 366, 17, COL_MUTED, false, "If blank_prodinfo_emummc=1, install Client-PKI Fallback before rebooting:");
            draw_text(124, 398, 17, COL_WARN, true, "• HOS 22.5.0 requires Atmosphere 1.11.2");
            draw_text(124, 426, 17, COL_WARN, true, "• HOS 23.5.0 requires Atmosphere 1.12.3   |   23.6.0 Experimental (23.7.0+ blocked)");
            draw_text(104, 462, 17, COL_OK, false, "Roots Launcher keeps your exosphere.ini untouched when Client-PKI Fallback is active.");
        } else {
            draw_text(80, 134, 24, COL_INDIGO_LT, true, "Page 2/2 — Reboot & Link Your Switch Profile");
            draw_text(80, 184, 19, COL_TEXT, true, "4. Reboot your Nintendo Switch");
            draw_text(104, 214, 17, COL_MUTED, false, "Press '-' in the main menu to reboot so Atmosphere loads the new settings.");
            draw_text(80, 260, 19, COL_TEXT, true, "5. Link your Pando Account on the Switch");
            draw_text(104, 290, 17, COL_MUTED, false, "Go to System Settings -> Users -> [Your Profile] -> Link a Nintendo Account.");
            draw_text(104, 320, 17, COL_MUTED, false, "Choose 'Sign in using an e-mail address or sign-in ID' and log in with your Pando account.");
            draw_text(80, 370, 19, COL_TEXT, true, "6. Returning to Stock / Nintendo Mode");
            draw_text(104, 400, 17, COL_MUTED, false, "Select 'Return to Stock / Nintendo Mode' and press A (safe) to keep serial blanked & block Nintendo.");
            draw_text(80, 460, 17, COL_OK, true, "Tip: Run Diagnostics anytime to check firmware, DNS, conflicts, and server connectivity.");
        }
    } else {
        if (page == 0) {
            draw_text(80, 134, 24, COL_INDIGO_LT, true, "Página 1/2 — Preparación y Requisitos de Atmosphere");
            draw_text(80, 184, 19, COL_TEXT, true, "1. Crea tu cuenta en Pando Project");
            draw_text(104, 214, 17, COL_MUTED, false, "Entra a https://pandoproject.net desde tu teléfono o PC y regístrate gratis.");
            draw_text(80, 260, 19, COL_TEXT, true, "2. Activa el Modo Pando en Roots Launcher");
            draw_text(104, 290, 17, COL_MUTED, false, "Elige 'Enable / Refresh Pando Mode' y presiona A para instalar DNS-MITM y Root CA.");
            draw_text(80, 336, 19, COL_TEXT, true, "3. ¿Serial blanqueado (XAW00000000000)? -> Client-PKI Fallback");
            draw_text(104, 366, 17, COL_MUTED, false, "Si usas blank_prodinfo_emummc=1, instala Client-PKI Fallback antes de reiniciar:");
            draw_text(124, 398, 17, COL_WARN, true, "• HOS 22.5.0 requiere Atmosphere 1.11.2");
            draw_text(124, 426, 17, COL_WARN, true, "• HOS 23.5.0 requiere Atmosphere 1.12.3   |   23.6.0 Experimental (23.7.0+ bloqueado)");
            draw_text(104, 462, 17, COL_OK, false, "Roots Launcher no modifica tu exosphere.ini cuando Client-PKI Fallback está activo.");
        } else {
            draw_text(80, 134, 24, COL_INDIGO_LT, true, "Página 2/2 — Reinicia y Vincula tu Perfil");
            draw_text(80, 184, 19, COL_TEXT, true, "4. Reinicia tu Nintendo Switch");
            draw_text(104, 214, 17, COL_MUTED, false, "Presiona '-' en el menú principal para reiniciar y que Atmosphere cargue los cambios.");
            draw_text(80, 260, 19, COL_TEXT, true, "5. Inicia sesión con tu cuenta de Pando");
            draw_text(104, 290, 17, COL_MUTED, false, "Ve a Configuración -> Usuarios -> [Tu usuario] -> Vincular una cuenta Nintendo.");
            draw_text(104, 320, 17, COL_MUTED, false, "Elige 'Iniciar sesión con correo o ID' e ingresa tu cuenta de pandoproject.net.");
            draw_text(80, 370, 19, COL_TEXT, true, "6. Volver a Modo Stock / Nintendo");
            draw_text(104, 400, 17, COL_MUTED, false, "Elige 'Return to Stock / Nintendo Mode' y presiona A para mantener el serial blanqueado.");
            draw_text(80, 460, 17, COL_OK, true, "Tip: Usa Diagnóstico en cualquier momento para verificar firmware, DNS y conexión.");
        }
    }

    draw_footer("L / R or Left / Right: Page   |   X: Switch EN / ES   |   B: Back to Menu");
    ui_end_frame();
}

void ui_draw_diagnostics(const PandoDiagRow *rows, int count) {
    ui_begin_frame();
    draw_header("System & Network Diagnostics");

    for (int i = 0; i < count && i < 10; i++) {
        int y = 108 + i * 54;
        fill_rect(48, y, 1184, 46, COL_CARD);
        stroke_rect(48, y, 1184, 46, 1, COL_BORDER);
        u32 badge = COL_INDIGO_LT;
        if (rows[i].level == DIAG_OK) badge = COL_OK;
        else if (rows[i].level == DIAG_WARN) badge = COL_WARN;
        else if (rows[i].level == DIAG_ERR) badge = COL_ERR;
        fill_rect(48, y, 6, 46, badge);
        draw_text(70, y + 13, 17, COL_TEXT, true, rows[i].label);
        draw_text(340, y + 13, 16, badge, false, rows[i].value);
    }

    draw_footer("X: Re-run Diagnostics   |   B: Back to Menu");
    ui_end_frame();
}

void ui_draw_stock_confirm(const PandoSystemInfo *info) {
    ui_begin_frame();
    draw_header("Return to Stock / Nintendo Mode");

    fill_rect(120, 160, 1040, 360, COL_CARD);
    stroke_rect(120, 160, 1040, 360, 2, COL_INDIGO);

    draw_text(160, 195, 24, COL_TEXT, true, "Confirm Stock Mode & exosphere.ini Protection");
    draw_text(160, 245, 18, COL_MUTED, false, "This will remove Pando Root CA, patches, and Client-PKI Fallback, and block Nintendo DNS.");

    if (info->boot == PANDO_BOOT_EMUMMC) {
        draw_text(160, 305, 19, COL_OK, true, "Press A (Recommended): Set blank_prodinfo_emummc=1 (keep serial blanked)");
        draw_text(160, 350, 18, COL_WARN, false, "Press Y (Advanced): Set blank_prodinfo_emummc=0 (real PRODINFO on emuMMC)");
    } else {
        draw_text(160, 315, 19, COL_OK, true, "Press A: Apply Stock Mode on sysNAND (exosphere.ini is never modified)");
    }
    draw_text(160, 435, 17, COL_MUTED, false, "Press B to cancel and return to the main menu.");

    draw_footer("A: Confirm (Safe)   |   Y: Keep Real PRODINFO (emuMMC only)   |   B: Cancel");
    ui_end_frame();
}

void ui_draw_stock_done(void) {
    ui_begin_frame();
    draw_header("Stock / Nintendo Mode Applied");

    fill_rect(120, 160, 1040, 360, COL_CARD);
    stroke_rect(120, 160, 1040, 360, 2, COL_OK);

    draw_text(160, 195, 24, COL_OK, true, "All Pando Network Modifications Removed");
    draw_text(160, 248, 18, COL_TEXT, false, "• Pando Root CA, TLS/BCAT/NPLN patches, and Client-PKI Fallback removed.");
    draw_text(160, 282, 18, COL_TEXT, false, "• Atmosphère DNS-MITM restored to default Nintendo block.");
    draw_text(160, 316, 18, COL_MUTED, false, "• A console reboot is required to unload active sysmodules and patches.");
    draw_text(160, 395, 20, COL_INDIGO_LT, true, "Press A (OK) to reboot the console now.");

    draw_footer("A: OK (Reboot Console)");
    ui_end_frame();
}

void ui_draw_pki_prompt(const PandoSystemInfo *info) {
    ui_begin_frame();
    draw_header("Client-PKI Fallback Recommended");

    fill_rect(120, 160, 1040, 360, COL_CARD);
    stroke_rect(120, 160, 1040, 360, 2, COL_WARN);

    draw_text(160, 195, 24, COL_WARN, true, "Pando Mode Active with Blanked Serial");
    draw_text(160, 245, 18, COL_TEXT, false, "Pando Mode is active and your serial is blanked, but Client-PKI Fallback is OFF.");
    draw_text(160, 279, 18, COL_MUTED, false, "Enabling it requires a reboot so network_mitm loads at Atmosphère startup.");
    draw_text(160, 318, 17, COL_INDIGO_LT, true, pando_pki_required_ams_hint(info));
    draw_text(160, 378, 19, COL_OK, true, "Press A: Enable Client-PKI Fallback and Reboot Now");
    draw_text(160, 418, 18, COL_MUTED, false, "Press B: Skip for now (continue to Main Menu)");

    draw_footer("A: Enable & Reboot   |   B: Skip");
    ui_end_frame();
}

void ui_draw_modal(const char *title, const char *line1, const char *line2) {
    ui_begin_frame();
    draw_header("Roots Launcher");
    fill_rect(200, 220, 880, 240, COL_CARD);
    stroke_rect(200, 220, 880, 240, 2, COL_INDIGO);
    draw_text(240, 260, 24, COL_INDIGO_LT, true, title);
    if (line1) draw_text(240, 316, 18, COL_TEXT, false, line1);
    if (line2) draw_text(240, 356, 16, COL_MUTED, false, line2);
    draw_footer("Please wait...");
    ui_end_frame();
}

void ui_draw_progress(const char *title, int step, int total, const char *detail) {
    ui_begin_frame();
    draw_header("Roots Launcher — Add-ons");
    fill_rect(180, 200, 920, 280, COL_CARD);
    stroke_rect(180, 200, 920, 280, 2, COL_INDIGO);
    draw_text(220, 236, 24, COL_INDIGO_LT, true, title);

    char step_str[64];
    snprintf(step_str, sizeof(step_str), "Step %d of %d", step, total);
    draw_text(220, 282, 18, COL_TEXT, true, step_str);
    if (detail) draw_text(220, 316, 16, COL_MUTED, false, detail);

    // Progress bar
    int bx = 220, by = 374, bw = 840, bh = 22;
    fill_rect(bx, by, bw, bh, COL_BG);
    stroke_rect(bx, by, bw, bh, 1, COL_BORDER);
    int fill_w = (total > 0) ? (bw * step) / total : 0;
    if (fill_w > bw) fill_w = bw;
    if (fill_w > 0) fill_rect(bx + 2, by + 2, fill_w - 4 > 0 ? fill_w - 4 : fill_w, bh - 4, COL_INDIGO);

    draw_footer("Downloading from official GitHub releases... Please do not turn off the console.");
    ui_end_frame();
}
