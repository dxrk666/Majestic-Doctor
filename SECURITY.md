# Security Policy & Read-Only Contract

## Strict Read-Only Guarantee

`Majestic Doctor` is designed from the ground up as a transparent, verifiable, **read-only** diagnostic tool for GTA V Legacy and Majestic RP:

1. **Zero game/launcher file mutations:** The application **never** writes, modifies, renames, or deletes any files inside GTA V, ReShade, alt:V, or Majestic Launcher directories.
2. **Zero background disk writes:** Dear ImGui `.ini` and log persistence are explicitly disabled (`io.IniFilename = nullptr`, `io.LogFilename = nullptr`). The **only** file write in the entire codebase is saving a user-requested diagnostic report via the standard Windows `IFileSaveDialog`.
3. **Zero network capabilities:** No networking libraries (`wininet.dll`, `winhttp.dll`, `ws2_32.dll`, `wsock32.dll`, `urlmon.dll`, `dnsapi.dll`, `iphlpapi.dll`) are linked or dynamically loaded.
4. **Zero process memory inspection:** The application never calls `OpenProcess` or `ReadProcessMemory`. Active overlay process detection reads process image names exclusively via `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)`.
5. **Least privilege:** Embedded application manifest requests `asInvoker` — no Administrator / UAC elevation is ever requested or needed.
6. **Crashdump safety:** Binary `.dmp` and `.zip` files in `Multiplayer\crashdumps\` are never opened or read — only directory filenames and timestamps are inspected.
7. **Automatic Privacy Sanitization:** All exported and clipboard reports pass through `ReportSanitizer`, which masks Windows profile paths and usernames (`<USER>`), IPv4 addresses (`<IP>`), and long hex/base64/JWT tokens (`<REDACTED_TOKEN>`), while preserving diagnostic error codes (`0xc0000005`) and crashdump hex offsets (`0x3016508`).

## Binary & Compiler Hardening

Release x64 builds are compiled with MSVC static CRT (`/MT`) and hardened PE mitigations:

- **Compiler:** `/W4 /GS /sdl /guard:cf`
- **Linker:** `/GUARD:CF /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /CETCOMPAT /Brepro /DEPENDENTLOADFLAG:0x800`
- **DLL Search Hardening:** `/DEPENDENTLOADFLAG:0x800` (`LOAD_LIBRARY_SEARCH_SYSTEM32`) prevents DLL search-order hijacking from the working or executable directory.

## Independent Verification

Anyone can verify the compiled binary locally or inspect CI logs:

```powershell
dumpbin /imports Majestic_Doctor.exe
dumpbin /headers /loadconfig Majestic_Doctor.exe
```

Verify that:
- None of `wininet.dll`, `winhttp.dll`, `ws2_32.dll`, `OpenProcess`, or `ReadProcessMemory` appear in `/imports`.
- No dynamic CRT DLLs (`vcruntime140*.dll`, `msvcp140*.dll`) are imported.
- `/headers` confirms `High entropy VA`, `Dynamic base`, `NX compatible`, `Guard`, `CET compatible`, and Dependent Load Flag `0x800`.

## Reporting Security Issues

If you discover a security concern, parsing bug, or sanitizer bypass, please open a private security advisory or issue in this repository with a minimal anonymized reproduction case.
