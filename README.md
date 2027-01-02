# Roots Launcher (Beta)

> **Status: Beta (`v0.1.2-beta`)** — Open-source Nintendo Switch homebrew launcher for **Pando Project** ([pandoproject.net](https://pandoproject.net)), licensed under **GNU AGPL-3.0-only**.

Roots Launcher configures Atmosphère's **DNS-MITM**, installs the **Pando Project Root CA**, optionally manages the open-source **Client-PKI Fallback** (`network_mitm`) for consoles with blanked serials, includes a built-in **Quick Start Login Guide**, and provides a **Diagnostics** screen — all 100% reversible back to Stock/Nintendo mode.

> **No Piracy:** Pando Project is a hobbyist community replacement network for online play, friends, and social features. Roots Launcher does not enable or facilitate software piracy.

---

## Quick Start (First-Time Users)

See the full bilingual step-by-step guide in **[QUICKSTART.md](QUICKSTART.md)** (also accessible directly inside the app!).

1. Create a free account at **[https://pandoproject.net](https://pandoproject.net)**.
2. Launch **Roots Launcher** from the Homebrew Menu and select **Enable Pando Mode**.
3. *(Optional, only if your serial is blanked `XAW00000000000`)* Enable **Client-PKI Fallback**:
   - **HOS 22.5.0:** requires **Atmosphère 1.11.2**
   - **HOS 23.5.0:** requires **Atmosphère 1.12.3**
   - **HOS 23.6.0 (Experimental):** SSL CA patch + Client-PKI Fallback enabled for testing; report any issues on the **Pando Network Discord**
   - **HOS 23.7.0+:** Client-PKI Fallback is safely disabled until verified
4. Reboot your Switch, then go to **System Settings → Users → [Your Profile] → Link a Nintendo Account → Sign in using an e-mail address** and log in with your Pando Project account.

---

## Transparency: Files Modified on SD Card

All changes are scoped to your active NAND (`emuMMC` or `sysNAND`) and can be fully reverted by selecting **Return to Stock / Nintendo Mode**:

- `sdmc:/atmosphere/hosts/emummc.txt` (or `sysmmc.txt`) — Pando DNS-MITM routing rules (`default.txt` is never overwritten)
- `sdmc:/atmosphere/config/system_settings.ini` — `[atmosphere] dns_mitm` and (when Client-PKI Fallback is installed) `[network_mitm]` program IDs
- `sdmc:/exosphere.ini` — Only `blank_prodinfo_emummc` in `emuMMC`; **left untouched in Pando Mode when Client-PKI Fallback is installed**, and defaults to `blank_prodinfo_emummc=1` when returning to Stock Mode
- `sdmc:/rootCA.pem` and `sdmc:/atmosphere/contents/0100000000000803/romfs/{,0/}browser/RootCa*.pem` — Pando Project Root CA
- `sdmc:/atmosphere/exefs_patches/` and `sdmc:/atmosphere/nro_patches/` — Pando TLS/BCAT compatibility patches
- `sdmc:/atmosphere/contents/4200000000000666/` — Optional open-source `network_mitm` sysmodule ([Anakinxxsky05-dev/network_mitm](https://github.com/Anakinxxsky05-dev/network_mitm)) when Client-PKI Fallback is enabled

---

## Building from Source

Requires **devkitPro** (`devkitA64`, `libnx`, `switch-freetype`, `switch-curl`, `switch-mbedtls`, `switch-zlib`):

```bash
make -j4
```

Output: `roots-launcher.nro`

---

## License

Copyright (C) 2026 Pando Project  
Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0-only)** — see [LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md).
