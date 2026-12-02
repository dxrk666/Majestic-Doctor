<p align="center">
  <img src="docs/assets/icon_preview.png" alt="Majestic Doctor Icon" width="144" />
</p>

<h1 align="center">Majestic Doctor</h1>

<p align="center">
  Standalone, read-only Windows x64 diagnostic utility for GTA V Legacy, ReShade 6, <b>Majestic Upscaler</b>, and <b>Majestic RP</b> crash &amp; mod conflict analysis.
</p>

<p align="center">
  <a href="https://github.com/dxrk666/Majestic-Doctor/actions/workflows/build.yml"><img src="https://github.com/dxrk666/Majestic-Doctor/actions/workflows/build.yml/badge.svg" alt="CI Build" /></a>
  <a href="https://github.com/dxrk666/Majestic-Doctor/releases/latest"><img src="https://img.shields.io/badge/release-v1.0.0-E81C5A" alt="Release v1.0.0" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6" alt="Windows x64" />
  <a href="SECURITY.md"><img src="https://img.shields.io/badge/mode-Strict%20Read--Only-10B981" alt="Strict Read-Only" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT License" /></a>
</p>

<p align="center">
  <a href="README.md">Русская документация</a> &bull;
  <a href="https://github.com/dxrk666/Majestic-Doctor/releases/latest">Download v1.0.0</a> &bull;
  <a href="https://youtu.be/O-oFSL_-00E">YouTube Showcase</a> &bull;
  <a href="SECURITY.md">Security Policy</a> &bull;
  <a href="https://github.com/dxrk666/Majestic-Upscaler">Majestic Upscaler</a>
</p>

> **Strict Read-Only Contract:** Majestic Doctor **never** modifies, deletes, or renames files belonging to GTA V, ReShade, alt:V, or Majestic Launcher, runs unprivileged (`asInvoker`), links **zero** networking libraries, and never calls `OpenProcess` or `ReadProcessMemory`.

---

## Video Showcase

<p align="center">
  <a href="https://youtu.be/O-oFSL_-00E" target="_blank" rel="noopener noreferrer">
    <img src="https://img.youtube.com/vi/O-oFSL_-00E/maxresdefault.jpg" alt="Majestic Doctor v1.0.0 — YouTube Showcase" width="880" />
  </a>
</p>

<p align="center">
  <sub>Click the preview to watch the 1080p 60 fps showcase on YouTube: <a href="https://youtu.be/O-oFSL_-00E">https://youtu.be/O-oFSL_-00E</a></sub>
</p>

---

## Interface

<p align="center">
  <img src="docs/assets/ui_en.png" alt="Majestic Doctor UI (EN)" width="880" />
</p>

<p align="center">
  <img src="docs/assets/ui_ru.png" alt="Majestic Doctor UI (RU)" width="880" />
</p>

---

## Quick Start

1. Download the single self-contained `Majestic_Doctor.exe` from [GitHub Releases](https://github.com/dxrk666/Majestic-Doctor/releases/latest) (static CRT `/MT`, no installer or external DLLs required).
2. *(Optional)* Verify the `SHA-256` checksum against `SHA256SUMS.txt` from the release:
   ```powershell
   Get-FileHash .\Majestic_Doctor.exe -Algorithm SHA256
   ```
3. Launch `Majestic_Doctor.exe` and click **Run Diagnostics**.
4. Click **Copy Report (for Support)** or **Save .txt** to export a privacy-sanitized Markdown report (Windows profile paths, usernames, IPv4 addresses, and long tokens are automatically masked).

---

## Diagnostic Coverage

1. **Paths & Integrity**
   - Automatic discovery of GTA V Legacy via Windows Registry (Steam / Epic Games / Rockstar Games Launcher) with fallback extraction of `Game path:` from the newest `client_*.log`.
   - Dynamic resolution of `%AppData%\majestic-launcher\Multiplayer\` and `%USERPROFILE%\Documents\Rockstar Games\GTA V\settings.xml` via `SHGetKnownFolderPath` (plus manual "Browse..." overrides for relocated caches).
   - Verifies `GTA5.exe` and detects `GTA5_Enhanced.exe` mismatches.
   - Validates `majestic.json` syntax and inspects key flags such as `cefUseHardwareAcceleration`.
   - Warns about Cyrillic / non-ASCII or problematic special characters in paths.

2. **DLL Conflicts, Mods & [Majestic Upscaler](https://github.com/dxrk666/Majestic-Upscaler) (Both Paths)**
   - Scans **both** `Multiplayer\mods\graphics\` and the `Grand Theft Auto V` root folder.
   - Flags simultaneous `dxgi.dll` + `d3d11.dll` hooks and duplicate proxy DLLs across both directories.
   - Detects ENB (`enbseries.ini`, `enblocal.ini`, `enbseries\`, ENB `d3d11.dll`) + ReShade conflicts.
   - Detects single-player GTA V leftovers (`ScriptHookV.dll`, `dinput8.dll`, `*.asi`).
   - Lists all `*.addon64` add-ons and validates `Majestic_Upscaler.addon64` companions (`DLSS\nvngx_dlss.dll` on NVIDIA RTX, `FSR\amd_fidelityfx_dx12.dll`, and readability of `Majestic_Upscaler.ini`).

3. **`settings.xml` Graphics Analysis**
   - `DX_Version` (Error unless `2` / DirectX 11).
   - `MSAA` (Warning if `> 0`, Error if `> 0` when `Majestic_Upscaler.addon64` is present).
   - `FrameScalingMode` with decoded scaling ratio and effective internal render resolution.
   - `PostFX`, `ScreenWidth`/`ScreenHeight`, `Windowed`, `TextureQuality` (checked against GPU VRAM), and `GrassQuality`.

4. **Log & Crashdump Analysis**
   - `ReShade.log` from both paths: ReShade version (`64-bit`, `with full add-on support`), blocked/disabled add-ons (missing Full Add-on Support), `.addon64` load errors, `postfx.fxc`, `MSAA`, `DLSS`, and `FSR` diagnostics.
   - `Multiplayer\logs\`: `latest_crashdump.log` (distinguishes pure crash report UUIDs from full crash stacks), `majestic-patcher.log`, `cef.log` (filters benign Chrome Extensions registry noise and flags real CEF/GPU errors), newest `client_*.log`, and newest `service_*.log`.
   - Crash signature matching: `ERR_GFX_D3D_INIT`, `ERR_MEM_EMBEDDEDALLOC_ALLOC`, `0xc0000005`, `DXGI_ERROR_DEVICE_REMOVED` / `DEVICE_HUNG`, `MAJESTIC: Failed to inject DLL`, `Rpf version ... differs`, `_g9ec` load errors (ignoring benign `Skipping game DLC` lines), `Invalid vehicle wheel drawable index`, and CEF GPU errors.
   - `Multiplayer\crashdumps\`: counts `.dmp` files without reading binary `.dmp` / `.zip` bytes and parses `majestic_<branch>_<ver>_<platform>_<0xAddr>_<timestamp>.dmp` filenames.

5. **System, Storage & Overlays**
   - GPU model & dedicated VRAM (DXGI), total RAM, Windows build, and free disk space on system drive `C:` and the GTA V drive (`< 15 GB` Warning, `< 5 GB` Error).
   - Active overlay detection (`RTSS.exe`, `MSIAfterburner.exe`, `Overwolf.exe`, `Medal.exe`, `SpecialK*`, `Discord.exe`) strictly by process image name via `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)`.

6. **Automatic Anonymization (`ReportSanitizer`)**
   - Replaces Windows profile paths and usernames with `<USER>`, masks IPv4 addresses and long hex/base64/JWT tokens, while preserving short error codes (`0xc0000005`), crashdump hex addresses (`0x3016508`), and crash report UUIDs.

---

## Companion Project

- **[Majestic Upscaler](https://github.com/dxrk666/Majestic-Upscaler)** — DLSS / FSR upscaler add-on for GTA V Legacy & Majestic RP (ReShade 6). **Majestic Doctor** automatically verifies its add-on placement, `DLSS`/`FSR` libraries, `Majestic_Upscaler.ini`, and incompatible settings such as MSAA.

---

## Building from Source (Windows x64, MSVC)

Prerequisites: Windows 10/11 (x64), Visual Studio 2022/2026 (MSVC x64, C++20), CMake >= 3.20.

```powershell
git clone https://github.com/dxrk666/Majestic-Doctor.git
cd Majestic-Doctor
cmake -S . -B build -A x64 -DMAJESTIC_DOCTOR_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The single self-contained static-CRT (`/MT`) executable is generated at `build\Release\Majestic_Doctor.exe`.

## Disclaimer

> **Disclaimer:** **Majestic Doctor** is an independent, non-commercial community project. It is **not an official product** and is not affiliated with, endorsed by, or associated with **Majestic RP**, **Rockstar Games**, **Take-Two Interactive**, **alt:V**, **ReShade (crosire)**, **NVIDIA**, or **AMD**. All product names, logos, and trademarks are property of their respective owners.
>
> The utility operates strictly in **Read-Only** mode (it does not modify game files, access process memory, or provide any gameplay advantage) and is provided **"AS IS"** under the MIT License without warranties of any kind. Any manual changes made to game files or settings based on diagnostic recommendations are performed at the user's own discretion and risk.

## Security & License

- Read-only guarantees, PE hardening flags, and independent `dumpbin` verification steps are documented in [SECURITY.md](SECURITY.md).
- Licensed under the [MIT License](LICENSE).
