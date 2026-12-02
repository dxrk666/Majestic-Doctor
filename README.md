<p align="center">
  <img src="docs/assets/icon_preview.png" alt="Majestic Doctor Icon" width="144" />
</p>

<h1 align="center">Majestic Doctor</h1>

<p align="center">
  Автономная Read-Only утилита диагностики вылетов, конфликтов модов, настроек GTA V Legacy и установки ReShade / <b>Majestic Upscaler</b> для игроков <b>Majestic RP</b>.
</p>

<p align="center">
  <a href="https://github.com/dxrk666/Majestic-Doctor/actions/workflows/build.yml"><img src="https://github.com/dxrk666/Majestic-Doctor/actions/workflows/build.yml/badge.svg" alt="CI Build" /></a>
  <a href="https://github.com/dxrk666/Majestic-Doctor/releases/latest"><img src="https://img.shields.io/badge/release-v1.0.0-E81C5A" alt="Release v1.0.0" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6" alt="Windows x64" />
  <a href="SECURITY.md"><img src="https://img.shields.io/badge/mode-Strict%20Read--Only-10B981" alt="Strict Read-Only" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT License" /></a>
</p>

<p align="center">
  <a href="README_EN.md">English Documentation</a> &bull;
  <a href="https://github.com/dxrk666/Majestic-Doctor/releases/latest">Скачать v1.0.0</a> &bull;
  <a href="https://youtu.be/O-oFSL_-00E">YouTube Демо</a> &bull;
  <a href="SECURITY.md">Безопасность (Read-Only)</a> &bull;
  <a href="https://github.com/dxrk666/Majestic-Upscaler">Majestic Upscaler</a>
</p>

> **Строго Read-Only:** утилита **никогда** не изменяет, не удаляет и не переименовывает файлы GTA V, ReShade, alt:V или Majestic Launcher, работает без прав администратора (`asInvoker`), не подключает сетевые библиотеки и не вызывает `OpenProcess` / `ReadProcessMemory`.

---

## Демонстрация (YouTube)

<p align="center">
  <a href="https://youtu.be/O-oFSL_-00E" target="_blank" rel="noopener noreferrer">
    <img src="https://img.youtube.com/vi/O-oFSL_-00E/maxresdefault.jpg" alt="Majestic Doctor v1.0.0 — YouTube Демо" width="880" />
  </a>
</p>

<p align="center">
  <sub>Нажмите на превью, чтобы посмотреть короткую демонстрацию (1080p 60 fps): <a href="https://youtu.be/O-oFSL_-00E">https://youtu.be/O-oFSL_-00E</a></sub>
</p>

---

## Интерфейс

<p align="center">
  <img src="docs/assets/ui_ru.png" alt="Majestic Doctor UI (RU)" width="880" />
</p>

<p align="center">
  <img src="docs/assets/ui_en.png" alt="Majestic Doctor UI (EN)" width="880" />
</p>

---

## Быстрый старт

1. Скачайте самодостаточный `Majestic_Doctor.exe` со страницы [GitHub Releases](https://github.com/dxrk666/Majestic-Doctor/releases/latest) (внешние DLL и установщик не требуются).
2. *(Опционально)* Сверьте контрольную сумму `SHA-256` с файлом `SHA256SUMS.txt` из релиза:
   ```powershell
   Get-FileHash .\Majestic_Doctor.exe -Algorithm SHA256
   ```
3. Запустите `Majestic_Doctor.exe` и нажмите **«Запустить диагностику»**.
4. Для отправки в техподдержку нажмите **«Скопировать отчёт (для поддержки)»** или **«Сохранить .txt»** — все пути профиля, имя пользователя Windows, IP-адреса и токены автоматически анонимизируются.

---

## Возможности диагностики

1. **Пути и целостность**
   - Автопоиск GTA V Legacy через реестр (Steam / Epic Games / Rockstar Games Launcher) + резервное извлечение `Game path:` из свежего `client_*.log`.
   - Динамическое определение `%AppData%\majestic-launcher\Multiplayer\` и `%USERPROFILE%\Documents\Rockstar Games\GTA V\settings.xml` через `SHGetKnownFolderPath` (плюс ручной выбор через «Обзор...», если кэш перенесён на другой диск).
   - Проверка `GTA5.exe` и выявление несовместимой `GTA5_Enhanced.exe`.
   - Валидация синтаксиса `majestic.json` и проверка ключевых флагов (`cefUseHardwareAcceleration`).
   - Предупреждение о кириллице и проблемных спецсимволах в путях.

2. **Конфликты DLL, модов и [Majestic Upscaler](https://github.com/dxrk666/Majestic-Upscaler) (в обоих путях)**
   - Проверяются **оба пути**: `Multiplayer\mods\graphics\` и корень `Grand Theft Auto V`.
   - Одновременное наличие `dxgi.dll` + `d3d11.dll` и дублирование прокси-DLL в двух папках.
   - Конфликт ENB (`enbseries.ini`, `enblocal.ini`, `enbseries\`, ENB `d3d11.dll`) + ReShade.
   - Хвосты одиночной GTA V: `ScriptHookV.dll`, `dinput8.dll`, `*.asi`.
   - Список всех установленных `*.addon64` и проверка комплектности `Majestic_Upscaler.addon64`: наличие `DLSS\nvngx_dlss.dll` (на NVIDIA RTX), `FSR\amd_fidelityfx_dx12.dll` и читаемость `Majestic_Upscaler.ini`.

3. **Анализ `settings.xml`**
   - `DX_Version` (ошибка, если не `2` / DirectX 11).
   - `MSAA` (предупреждение при `> 0`, критическая ошибка при `> 0` вместе с `Majestic_Upscaler.addon64`).
   - `FrameScalingMode` с расчётом реального коэффициента масштабирования и внутреннего разрешения рендера.
   - `PostFX`, `ScreenWidth`/`ScreenHeight`, `Windowed`, `TextureQuality` (с учётом объёма VRAM), `GrassQuality`.

4. **Анализ логов и крашдампов**
   - `ReShade.log` из обоих путей: версия ReShade (`64-bit`, `with full add-on support`), блокировка аддонов (сборка без Full Add-on Support), ошибки загрузки `.addon64`, сообщения про `postfx.fxc`, `MSAA`, `DLSS`, `FSR`.
   - `Multiplayer\logs\`: `latest_crashdump.log` (различает чистый UUID краш-репорта и реальный стек ошибки), `majestic-patcher.log`, `cef.log` (фильтрует шум расширений Chrome и выделяет реальные ошибки CEF/GPU), самые свежие `client_*.log` и `service_*.log`.
   - Поиск сигнатур: `ERR_GFX_D3D_INIT`, `ERR_MEM_EMBEDDEDALLOC_ALLOC`, `0xc0000005`, `DXGI_ERROR_DEVICE_REMOVED` / `DEVICE_HUNG`, `MAJESTIC: Failed to inject DLL`, `Rpf version ... differs`, ошибки `_g9ec` (без ложных срабатываний на `Skipping game DLC`), `Invalid vehicle wheel drawable index`, ошибки CEF GPU.
   - `Multiplayer\crashdumps\`: подсчёт `.dmp` (без чтения бинарного содержимого `.dmp` и `.zip`) и разбор имени `majestic_<branch>_<ver>_<platform>_<0xAddr>_<timestamp>.dmp`.

5. **Система, диски и оверлеи**
   - Видеокарта и локальная VRAM (DXGI), ОЗУ, сборка Windows, свободное место на системном диске `C:` и диске с GTA V (`< 15 ГБ` — предупреждение, `< 5 ГБ` — ошибка).
   - Обнаружение активных оверлеев (`RTSS.exe`, `MSIAfterburner.exe`, `Overwolf.exe`, `Medal.exe`, `SpecialK*`, `Discord.exe`) исключительно по именам процессов через `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)`.

6. **Анонимизатор отчёта (`ReportSanitizer`)**
   - Автоматически заменяет путь профиля и имя пользователя Windows на `<USER>`, маскирует IPv4-адреса и длинные hex/base64/JWT-токены, **сохраняя** короткие коды ошибок (`0xc0000005`), адреса крашдампов (`0x3016508`) и UUID краш-репортов.

---

## Сопутствующий проект

- **[Majestic Upscaler](https://github.com/dxrk666/Majestic-Upscaler)** — DLSS / FSR апскейлер для GTA V Legacy и Majestic RP (ReShade 6 Add-on). **Majestic Doctor** автоматически проверяет корректность его установки, наличие библиотек `DLSS`/`FSR`, конфига `Majestic_Upscaler.ini` и несовместимых настроек вроде MSAA.

---

## Сборка из исходников (Windows x64, MSVC)

Требования: Windows 10/11 (x64), Visual Studio 2022/2026 (MSVC x64, C++20), CMake >= 3.20.

```powershell
git clone https://github.com/dxrk666/Majestic-Doctor.git
cd Majestic-Doctor
cmake -S . -B build -A x64 -DMAJESTIC_DOCTOR_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Готовый автономный файл (статический CRT `/MT`, без внешних DLL-зависимостей): `build\Release\Majestic_Doctor.exe`.

Запуск статического анализа MSVC `/analyze`:

```powershell
cmake -S . -B build-analyze -A x64 -DMAJESTIC_DOCTOR_ENABLE_ANALYZE=ON
cmake --build build-analyze --config Release --parallel
```

---

## Архитектура

- `src/core/` — чистая C++20-логика диагностики, парсеры JSON/XML, автопоиск путей, `ReportSanitizer` и форматирование отчётов (без зависимостей от ImGui и D3D11).
- `src/app/` — интерфейс на Dear ImGui + Win32 + D3D11 с тёмной темой в стиле Majestic Studio, PerMonitorV2 DPI и переключателем языка `RU / EN` (по умолчанию `RU`).
- `tests/test_doctor_core.cpp` — модульные и регрессионные тесты `CTest`.
- `scripts/generate_icon.py` — скрипт генерации многоразмерной иконки [assets/majestic_doctor.ico](assets/majestic_doctor.ico).

## Дисклеймер

> **Дисклеймер:** **Majestic Doctor** — независимый некоммерческий проект от сообщества. Утилита **не является официальным продуктом** и никак не аффилирована с **Majestic RP**, **Rockstar Games**, **Take-Two Interactive**, **alt:V**, **ReShade (crosire)**, **NVIDIA** или **AMD**. Все упомянутые названия и товарные знаки принадлежат их законным правообладателям.
>
> Программа работает исключительно в режиме **Read-Only** (не модифицирует файлы игры, не вмешивается в память процесса и не даёт игровых преимуществ) и предоставляется «как есть» (**AS IS**) под лицензией MIT без каких-либо гарантий. Все ручные действия с файлами и настройками игры по рекомендациям из отчёта пользователь выполняет самостоятельно и на свой риск.

## Безопасность и лицензия

- Подробности контракта Read-Only, PE Hardening и независимой проверки через `dumpbin` описаны в [SECURITY.md](SECURITY.md).
- Распространяется под лицензией [MIT](LICENSE).
