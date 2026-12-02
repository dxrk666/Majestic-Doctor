# Majestic Doctor v1.0.0 — YouTube Showcase Guide

## Файлы демонстрации

- **Опубликованное видео на YouTube:** https://youtu.be/O-oFSL_-00E
- **Локальный видеоролик:** `out/demo/Majestic_Doctor_Showcase.mp4` (`1920×1080`, `60 fps`, `H.264 High Profile (yuv420p, +faststart)` + `AAC 192 kbps, 48 kHz Stereo`, длительность `41.0 сек`, громкость `-17 LUFS / -2.0 dBTP`)
- **Аудиодорожка:** тёплый dark-tech ambient саундтрек (`Am9 → Fmaj7 → Dm9 → Em7 → Am9`, LFO low-pass `1400–2150 Hz`, мягкий sub-pad `55–110 Hz`, деликатный электронный пульс, плавные fade-in `1.5 сек` и fade-out `2.5 сек`, 2-pass `loudnorm -17 LUFS / -2.0 dBTP`). При наличии файла `out/demo/custom_bgm.mp3` (или `custom_bgm.wav`) он подхватывается автоматически.
- **Ключевые кадры (1080p PNG):** `out/demo/keyframes/`
- **Скрипты сборки (локально):**
  - `scripts/render_demo_video.py` — рендер 5 сцен 1080p 60fps с плавными кроссфейдами (`0.55 сек`), нижними стилизованными субтитрами (`#0E1015` + полоса `#FF1E56`), дисклеймером в финальной сцене, синтезом dark-ambient дорожки и 2-pass мастерингом в `ffmpeg`;
  - `scripts/build_demo_video.ps1` — повторная сборка в один клик.

*(Папка `out/` добавлена в `.gitignore` — видеофайлы, аудио и временные кадры не попадают в git-историю; исходники `src/` не изменяются.)*

### Команды повторной сборки и подстановка своей музыки

```powershell
# Стандартная пересборка со встроенным dark-ambient саундтреком (-17 LUFS / -2.0 dBTP)
.\scripts\build_demo_video.ps1

# Использование собственной фоновой музыки:
# 1) Просто положите файл out\demo\custom_bgm.mp3 (или custom_bgm.wav) и запустите:
.\scripts\build_demo_video.ps1

# 2) Или укажите путь к треку явно:
.\scripts\build_demo_video.ps1 -BgmPath "C:\Music\my_ambient.mp3"

# Быстрая проверка визуала (только 7 ключевых кадров PNG в out\demo\keyframes\)
.\scripts\build_demo_video.ps1 -KeyframesOnly
```

---

## Точные таймкоды и субтитры (`41.0 сек`)

| Таймкод | Сцена | Длительность | Нижние субтитры |
| :--- | :--- | :--- | :--- |
| **0:00** | Интро — щит с пульсом и лого | `7.0s` (`0:00–0:07`) | `Вылетает Majestic RP или не запускается ReShade?` → `Majestic Doctor — быстрая диагностика GTA V Legacy` |
| **0:07** | Безопасность и Read-Only архитектура | `8.0s` (`0:07–0:15`) | `Строго Read-Only — не меняет и не удаляет файлы игры` → `0 сетевых DLL • 0 OpenProcess • без прав администратора` |
| **0:15** | Интерфейс и автопоиск путей (`ui_ru.png`) | `9.0s` (`0:15–0:24`) | `Автопоиск GTA V Legacy, settings.xml и логов Multiplayer` → `Проверка конфликтов DLL, ReShade 6 и Majestic Upscaler` |
| **0:24** | Решения и два языка (`ui_ru.png` → `ui_en.png`) | `9.0s` (`0:24–0:33`) | `Понятные карточки проблем с пошаговым решением` → `Мгновенное переключение интерфейса: RU / EN` |
| **0:33** | Анонимный отчёт и финал | `8.0s` (`0:33–0:41`) | `Отчёт для техподдержки в один клик — пути и имя скрыты` → `Бесплатно и с открытым кодом • github.com/dxrk666/Majestic-Doctor` |

---

## Готовое описание для YouTube (RU)

```text
Majestic Doctor v1.0.0 — автономная бесплатная Read-Only утилита диагностики вылетов, конфликтов модов, настроек GTA V Legacy и установки ReShade 6 / Majestic Upscaler для игроков Majestic RP.

Скачать релиз v1.0.0 (Windows x64):
https://github.com/dxrk666/Majestic-Doctor/releases/latest

Исходный код (MIT):
https://github.com/dxrk666/Majestic-Doctor

Сопутствующий проект — Majestic Upscaler (DLSS / FSR для GTA V Legacy и Majestic RP):
https://github.com/dxrk666/Majestic-Upscaler

Что проверяет Majestic Doctor:
• Автопоиск GTA V Legacy (Steam / Epic / Rockstar + fallback из client_*.log), settings.xml и Multiplayer\
• Конфликты DLL (dxgi.dll + d3d11.dll), ENB + ReShade, хвосты одиночных модов (ScriptHookV / dinput8.dll / *.asi) в обоих путях
• Комплектность Majestic Upscaler (DLSS / FSR библиотеки, Majestic_Upscaler.ini, совместимость с MSAA)
• Настройки графики settings.xml (DX_Version, MSAA, FrameScalingMode, PostFX, текстуры и трава)
• Логи ReShade.log, client / service / cef / patcher и метаданные крашдампов (.dmp) без чтения бинарных дампов
• Автоанонимизация отчёта для техподдержки (<USER>, <IP>, токены) с сохранением кодов ошибок и UUID

Безопасность:
• Строго Read-Only — никогда не изменяет и не удаляет файлы игры и лаунчера
• 0 сетевых DLL (без wininet / winhttp / ws2_32) и 0 вызовов OpenProcess / ReadProcessMemory
• Статический CRT (/MT, ~1.18 МБ), PE Hardening (CFG, CET, ASLR, HighEntropyVA, NX, /Brepro, /DEPENDENTLOADFLAG:0x800), 0 дефектов MSVC /analyze

Проверка SHA-256 в PowerShell:
Get-FileHash .\Majestic_Doctor.exe -Algorithm SHA256

Таймкоды:
0:00 — Интро (Majestic Doctor v1.0.0)
0:07 — Безопасность (Read-Only, 0 сетевых DLL, PE Hardening)
0:15 — Интерфейс и автопоиск путей (GTA V Legacy, settings.xml, ReShade 6)
0:24 — Пошаговые решения и мгновенное переключение RU / EN
0:33 — Анонимизированный отчёт для техподдержки и GitHub

Дисклеймер:
Majestic Doctor — независимый некоммерческий проект от сообщества. Утилита не является официальным продуктом и никак не аффилирована с Majestic RP, Rockstar Games, Take-Two Interactive, alt:V, ReShade (crosire), NVIDIA или AMD. Все упомянутые названия и товарные знаки принадлежат их законным правообладателям. Программа работает строго в режиме Read-Only и предоставляется «как есть» (AS IS) под лицензией MIT без каких-либо гарантий. Все ручные изменения файлов и настроек игры пользователь выполняет самостоятельно и на свой риск.

#MajesticRP #GTAV #ReShade #MajesticUpscaler #MajesticDoctor #OpenSource
```

---

## Ready-to-Paste YouTube Description (EN)

```text
Majestic Doctor v1.0.0 — a standalone, open-source, strictly read-only Windows x64 diagnostic utility for GTA V Legacy, ReShade 6, Majestic Upscaler, and Majestic RP.

Download v1.0.0 (Windows x64):
https://github.com/dxrk666/Majestic-Doctor/releases/latest

Source Code (MIT License):
https://github.com/dxrk666/Majestic-Doctor

Companion Project — Majestic Upscaler (DLSS / FSR for GTA V Legacy & Majestic RP):
https://github.com/dxrk666/Majestic-Upscaler

Key Features:
• Auto-discovers GTA V Legacy (Steam / Epic / Rockstar + client_*.log fallback), settings.xml, and Majestic Multiplayer
• Detects DLL conflicts (dxgi.dll + d3d11.dll), ENB + ReShade clashes, and single-player leftovers (ScriptHookV / dinput8.dll / *.asi) across both graphics paths
• Verifies Majestic Upscaler add-on setup (DLSS/FSR libraries, Majestic_Upscaler.ini, MSAA compatibility)
• Analyzes settings.xml (DX_Version, MSAA, FrameScalingMode, PostFX, VRAM vs textures, grass)
• Parses ReShade.log, Majestic client/service/CEF/patcher logs, and crashdump (.dmp) metadata without reading binary dumps
• Automatic privacy sanitization (<USER>, <IP>, tokens) while preserving crash codes (0xc0000005) and report UUIDs

Security Guarantees:
• Strictly Read-Only — never modifies, renames, or deletes game or launcher files
• Zero networking DLLs and zero OpenProcess / ReadProcessMemory imports
• Single static-CRT (/MT) binary (~1.18 MB), full PE Hardening (CFG, CET, ASLR, HighEntropyVA, NX, /Brepro), 0 MSVC /analyze defects

Verify SHA-256 in PowerShell:
Get-FileHash .\Majestic_Doctor.exe -Algorithm SHA256

Chapters:
0:00 — Intro (Majestic Doctor v1.0.0)
0:07 — Security & Read-Only Architecture
0:15 — Auto-Discovery & Deep Inspection
0:24 — Actionable Fixes & Live RU / EN Switching
0:33 — Anonymized Support Report & GitHub Links

Disclaimer:
Majestic Doctor is an independent, non-commercial community project. It is not an official product and is not affiliated with, endorsed by, or associated with Majestic RP, Rockstar Games, Take-Two Interactive, alt:V, ReShade (crosire), NVIDIA, or AMD. All product names, logos, and trademarks are property of their respective owners. The utility operates strictly in Read-Only mode and is provided "AS IS" under the MIT License without warranties of any kind. Any manual changes made to game files or settings are performed at the user's own discretion and risk.

#MajesticRP #GTAV #ReShade #MajesticUpscaler #MajesticDoctor #Cpp20 #ImGui
```
