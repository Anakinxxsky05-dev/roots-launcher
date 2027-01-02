# Quick Start Guide — Signing In to Pando Project / Guía Rápida de Inicio de Sesión

> **Beta Notice:** Roots Launcher is currently in active Beta. Always keep a backup of your SD card and use `emuMMC` whenever possible.

---

## English — Quick Start (First-Time Setup)

### Before You Begin
Make sure your Nintendo Switch is running a supported **Atmosphère** version if you plan to use **Client-PKI Fallback** (for consoles with blanked `PRODINFO` / serial number `XAW00000000000`):

| Horizon OS (HOS) | Required Atmosphère (for Client-PKI Fallback) |
| :--- | :--- |
| **22.5.0** | **Atmosphère 1.11.2** |
| **23.5.0** | **Atmosphère 1.12.3** |
| **23.6.0** | **Experimental** — enabled for testing (report issues on the Pando Network Discord) |
| **23.7.0+** | Client-PKI Fallback is currently disabled as a safety guard |

### Step 1: Create Your Pando Account
1. On your phone or PC, visit **[https://pandoproject.net](https://pandoproject.net)** and register a free Pando Project account.
2. Remember your **email/username** and **password** — you will enter them on your Switch in Step 4.

### Step 2: Enable Pando Mode in Roots Launcher
1. Open the **Homebrew Menu** on your Switch and launch **Roots Launcher**.
2. Select **Enable Pando Mode** and press **`A`**.
   - Roots Launcher writes the Pando DNS-MITM hosts file for your active NAND (`emummc.txt` or `sysmmc.txt`), installs the Pando Root CA certificate, enables DNS-MITM in `system_settings.ini`, and installs the required network patches.
   - *(It never touches Nintendo's official servers once Pando Mode is active.)*

### Step 3: Optional — Enable Client-PKI Fallback (Only if Your Serial Is Blanked)
If your `exosphere.ini` has `blank_prodinfo_emummc=1` (your serial appears as `XAW00000000000` in System Settings):
1. Before rebooting, select **Client-PKI Fallback** in Roots Launcher and press **`A`** to install it.
2. Roots Launcher automatically selects the matching `network_mitm` binary for your firmware (`22.x` or `23.5.x`), configures `[network_mitm]` in `system_settings.ini`, and **leaves your `exosphere.ini` untouched** so your serial stays blanked.
3. *(If your serial is NOT blanked, you do not need Client-PKI Fallback.)*

### Step 4: Reboot & Sign In on Your Switch
1. Press **`+`** (or follow the prompt) to **reboot your Switch** so Atmosphère loads the new DNS-MITM rules, Root CA, and patches.
2. After booting back into Atmosphère, open **System Settings → Users → [Your Profile] → Link a Nintendo Account** (or open a supported online game).
3. Select **Sign in using an e-mail address or sign-in ID**.
4. The **Pando Project** login page will appear — sign in with the account you created in Step 1!
5. Once linked, your profile is connected to **Pando Network** (friends, online play in supported games like Mario Kart 8 Deluxe, BCAT news/data, and more).

### Returning to Stock / Nintendo Mode
- Open **Roots Launcher**, select **Return to Stock / Nintendo Mode**, and confirm.
- In `emuMMC`, press **`A`** (recommended) to keep `blank_prodinfo_emummc=1` and block official Nintendo DNS servers automatically, then reboot.

---

## Español — Guía Rápida (Primera Vez)

### Requisitos Previos
Si tu consola tiene el serial blanqueado (`XAW00000000000` / `blank_prodinfo_emummc=1`) y vas a activar el **Client-PKI Fallback**, verifica tu versión de **Atmosphère**:

| Firmware (HOS) | Atmosphère requerido (para Client-PKI Fallback) |
| :--- | :--- |
| **22.5.0** | **Atmosphère 1.11.2** |
| **23.5.0** | **Atmosphère 1.12.3** |
| **23.6.0** | **Experimental** — habilitado para pruebas (reportar fallas en el Discord de Pando Network) |
| **23.7.0+** | Client-PKI Fallback deshabilitado temporalmente por seguridad |

### Paso 1: Crea tu cuenta en Pando Project
1. Desde tu teléfono o PC, entra a **[https://pandoproject.net](https://pandoproject.net)** y crea tu cuenta gratuita.
2. Guarda tu **correo/usuario** y **contraseña** para usarlos en la Switch en el Paso 4.

### Paso 2: Activa el Modo Pando en Roots Launcher
1. Abre el **Homebrew Menu** en tu Switch e inicia **Roots Launcher**.
2. Selecciona **Enable Pando Mode** y presiona **`A`**.
   - Roots Launcher configurará el archivo `hosts` de DNS-MITM solo para tu NAND actual (`emummc.txt` o `sysmmc.txt`), instalará el certificado Root CA de Pando Project y los parches de red necesarios.

### Paso 3: Opcional — Activa Client-PKI Fallback (solo si tienes el serial en blanco)
Si en `exosphere.ini` tienes `blank_prodinfo_emummc=1` (tu número de serie sale como `XAW00000000000`):
1. Antes de reiniciar, selecciona **Client-PKI Fallback** en Roots Launcher y presiona **`A`** para instalarlo.
2. Roots Launcher elige automáticamente el módulo `network_mitm` compatible con tu firmware (`22.x` o `23.5.x`) y **no modifica tu `exosphere.ini`**, manteniendo tu serial protegido.
3. *(Si NO tienes el serial blanqueado, puedes omitir este paso).*

### Paso 4: Reinicia e inicia sesión en tu Switch
1. **Reinicia la consola** para que Atmosphère cargue los nuevos archivos de DNS-MITM, el certificado Root CA y los parches.
2. Al iniciar de nuevo en Atmosphère, ve a **Configuración de la consola → Usuarios → [Tu usuario] → Vincular una cuenta Nintendo**.
3. Elige **Iniciar sesión con dirección de correo o ID de inicio de sesión**.
4. Se abrirá la pantalla de inicio de sesión de **Pando Project** — ingresa los datos de la cuenta que creaste en el Paso 1.
5. ¡Listo! Tu perfil quedará conectado a **Pando Network** para jugar en línea y usar los servicios comunitarios.

### Cómo volver a Modo Stock / Nintendo
- Abre **Roots Launcher**, elige **Return to Stock / Nintendo Mode** y confirma.
- En `emuMMC`, presiona **`A`** (recomendado) para mantener `blank_prodinfo_emummc=1` y bloquear los servidores oficiales de Nintendo antes de reiniciar.
