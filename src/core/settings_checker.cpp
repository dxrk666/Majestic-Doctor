#include "core/settings_checker.hpp"
#include "core/text_utils.hpp"
#include "core/xml_parser.hpp"

#include <array>
#include <cmath>
#include <cstdio>

namespace md {

namespace {

struct FrameScalingInfo {
    double factor = 1.0;
    std::string label_ru;
    std::string label_en;
};

FrameScalingInfo decode_frame_scaling_mode(int mode) {
    switch (mode) {
        case 0: return {1.000, "Выкл (1.000x, нативное)", "Off (1.000x, native)"};
        case 1: return {0.500, "1/2 (0.500x)", "1/2 (0.500x)"};
        case 2: return {0.667, "2/3 (0.667x)", "2/3 (0.667x)"};
        case 3: return {0.750, "3/4 (0.750x)", "3/4 (0.750x)"};
        case 4: return {0.833, "5/6 (0.833x)", "5/6 (0.833x)"};
        case 5: return {1.250, "5/4 (1.250x)", "5/4 (1.250x)"};
        case 6: return {1.500, "3/2 (1.500x)", "3/2 (1.500x)"};
        case 7: return {1.750, "7/4 (1.750x)", "7/4 (1.750x)"};
        case 8: return {2.000, "2/1 (2.000x)", "2/1 (2.000x)"};
        case 9: return {2.500, "5/2 (2.500x)", "5/2 (2.500x)"};
        default: {
            const std::string s = "Нестандартное значение (" + std::to_string(mode) + ")";
            const std::string e = "Custom value (" + std::to_string(mode) + ")";
            return {1.000, s, e};
        }
    }
}

std::string quality_label_ru(int q) {
    switch (q) {
        case 0: return "Стандарт (0)";
        case 1: return "Высокое (1)";
        case 2: return "Очень высокое (2)";
        case 3: return "Ультра (3)";
        default: return std::to_string(q);
    }
}

std::string quality_label_en(int q) {
    switch (q) {
        case 0: return "Normal (0)";
        case 1: return "High (1)";
        case 2: return "Very High (2)";
        case 3: return "Ultra (3)";
        default: return std::to_string(q);
    }
}

std::string windowed_label_ru(int w) {
    switch (w) {
        case 0: return "Полноэкранный (0)";
        case 1: return "Оконный (1)";
        case 2: return "Оконный без рамки (2)";
        default: return std::to_string(w);
    }
}

std::string windowed_label_en(int w) {
    switch (w) {
        case 0: return "Fullscreen (0)";
        case 1: return "Windowed (1)";
        case 2: return "Windowed Borderless (2)";
        default: return std::to_string(w);
    }
}

} // namespace

SettingsCheckResult run_settings_checks(
    const std::filesystem::path& settings_xml_path,
    bool has_majestic_upscaler,
    const GpuInfo& gpu_info) {
    SettingsCheckResult out;
    if (settings_xml_path.empty()) {
        return out;
    }

    const auto read_res = read_text_file_bounded(settings_xml_path, 1024u * 1024u, false);
    if (!read_res.ok) {
        return out;
    }

    const auto xml = parse_settings_xml(read_res.content);
    if (!xml.valid) {
        out.findings.push_back(Finding{
            "SETTINGS_XML_CORRUPT",
            Category::Settings,
            Severity::Error,
            {"Файл settings.xml повреждён или не читается", "settings.xml is corrupted or invalid"},
            {"Не удалось разобрать settings.xml: " + xml.error,
             "Failed to parse settings.xml: " + xml.error},
            {"1. Сделайте резервную копию settings.xml и удалите повреждённый файл.\n"
             "2. Запустите GTA V Legacy, чтобы игра создала чистый settings.xml.",
             "1. Back up settings.xml and delete the corrupted file.\n"
             "2. Launch GTA V Legacy so the game regenerates a clean settings.xml."}
        });
        return out;
    }

    out.summary.loaded = true;
    out.summary.dx_version = xml.get_int("DX_Version");
    out.summary.msaa = xml.get_int("MSAA");
    out.summary.post_fx = xml.get_int("PostFX");
    out.summary.screen_width = xml.get_int("ScreenWidth");
    out.summary.screen_height = xml.get_int("ScreenHeight");
    out.summary.windowed = xml.get_int("Windowed");
    out.summary.texture_quality = xml.get_int("TextureQuality");
    out.summary.grass_quality = xml.get_int("GrassQuality");

    // FrameScalingMode (also check GTA V Legacy's <SamplingMode> fallback if <FrameScalingMode> is absent)
    out.summary.frame_scaling_mode = xml.get_int("FrameScalingMode");
    if (!out.summary.frame_scaling_mode.has_value()) {
        out.summary.frame_scaling_mode = xml.get_int("SamplingMode");
    }

    // 1. DX_Version check (must be 2 = DirectX 11)
    if (out.summary.dx_version.has_value()) {
        const int dx = *out.summary.dx_version;
        if (dx != 2) {
            const std::string dx_name = (dx == 0) ? "DirectX 10 (0)"
                                      : (dx == 1) ? "DirectX 10.1 (1)"
                                                  : ("value=" + std::to_string(dx));
            out.findings.push_back(Finding{
                "SETTINGS_DX_VERSION_INVALID",
                Category::Settings,
                Severity::Error,
                {"Неверная версия DirectX в settings.xml (DX_Version = " + std::to_string(dx) + ")",
                 "Unsupported DirectX version in settings.xml (DX_Version = " + std::to_string(dx) + ")"},
                {"В settings.xml установлен режим " + dx_name + ". Для Majestic RP, ReShade и Majestic Upscaler требуется DirectX 11 (DX_Version = 2).",
                 "settings.xml is configured for " + dx_name + ". Majestic RP, ReShade, and Majestic Upscaler require DirectX 11 (DX_Version = 2)."},
                {"1. Откройте настройки графики GTA V и переключите «Версия DirectX» на DirectX 11.\n"
                 "2. Либо вручную измените в settings.xml строку на <DX_Version value=\"2\" /> и перезапустите игру.",
                 "1. Open GTA V Graphics Settings and switch 'DirectX Version' to DirectX 11.\n"
                 "2. Or manually set <DX_Version value=\"2\" /> in settings.xml and restart the game."}
            });
        } else {
            out.findings.push_back(Finding{
                "SETTINGS_DX_VERSION_OK",
                Category::Settings,
                Severity::Ok,
                {"Версия DirectX корректна (DirectX 11)", "DirectX version is valid (DirectX 11)"},
                {"DX_Version = 2 (DirectX 11).", "DX_Version = 2 (DirectX 11)."},
                {"Действий не требуется.", "No action required."}
            });
        }
    }

    // 2. MSAA check (Warning if > 0; Error if > 0 AND Majestic_Upscaler.addon64 is present)
    if (out.summary.msaa.has_value()) {
        const int msaa = *out.summary.msaa;
        if (msaa > 0 && has_majestic_upscaler) {
            out.findings.push_back(Finding{
                "SETTINGS_MSAA_WITH_UPSCALER",
                Category::Settings,
                Severity::Error,
                {"Включён MSAA (" + std::to_string(msaa) + "x) при установленном Majestic Upscaler",
                 "MSAA (" + std::to_string(msaa) + "x) enabled alongside Majestic Upscaler"},
                {"В settings.xml установлено MSAA = " + std::to_string(msaa) +
                     ", и одновременно обнаружен Majestic_Upscaler.addon64. DLSS/FSR несовместимы с аппаратным MSAA и вызывают артефакты или вылеты.",
                 "settings.xml has MSAA = " + std::to_string(msaa) +
                     " while Majestic_Upscaler.addon64 is installed. DLSS/FSR are incompatible with hardware MSAA and cause broken rendering or crashes."},
                {"1. Откройте настройки графики GTA V и выключите MSAA (установите «Выкл»).\n"
                 "2. Либо задайте <MSAA value=\"0\" /> в settings.xml.",
                 "1. Open GTA V Graphics Settings and turn MSAA Off.\n"
                 "2. Or set <MSAA value=\"0\" /> in settings.xml."}
            });
        } else if (msaa > 0) {
            out.findings.push_back(Finding{
                "SETTINGS_MSAA_ENABLED",
                Category::Settings,
                Severity::Warning,
                {"Включено сглаживание MSAA (" + std::to_string(msaa) + "x)",
                 "MSAA anti-aliasing is enabled (" + std::to_string(msaa) + "x)"},
                {"MSAA = " + std::to_string(msaa) + " сильно нагружает GPU/VRAM и мешает работе буфера глубины ReShade и апскейлеров.",
                 "MSAA = " + std::to_string(msaa) + " heavily impacts GPU/VRAM and interferes with ReShade depth buffers and upscalers."},
                {"При низком FPS, вылетах или использовании ReShade/Majestic Upscaler отключите MSAA (<MSAA value=\"0\" />).",
                 "If experiencing low FPS, crashes, or using ReShade/Majestic Upscaler, disable MSAA (<MSAA value=\"0\" />)."}
            });
        } else {
            out.findings.push_back(Finding{
                "SETTINGS_MSAA_OK",
                Category::Settings,
                Severity::Ok,
                {"MSAA отключён (рекомендуется)", "MSAA is disabled (recommended)"},
                {"MSAA = 0.", "MSAA = 0."},
                {"Действий не требуется.", "No action required."}
            });
        }
    }

    // 3. FrameScalingMode with real scaling multiplier & internal render resolution
    if (out.summary.frame_scaling_mode.has_value()) {
        const int fsm = *out.summary.frame_scaling_mode;
        const auto info = decode_frame_scaling_mode(fsm);
        out.summary.frame_scaling_factor = info.factor;
        out.summary.frame_scaling_label = info.label_en;

        std::string res_note_ru;
        std::string res_note_en;
        if (out.summary.screen_width.has_value() && out.summary.screen_height.has_value() &&
            *out.summary.screen_width > 0 && *out.summary.screen_height > 0) {
            const int eff_w = static_cast<int>(std::lround(static_cast<double>(*out.summary.screen_width) * info.factor));
            const int eff_h = static_cast<int>(std::lround(static_cast<double>(*out.summary.screen_height) * info.factor));
            res_note_ru = " Внутреннее разрешение рендера: " + std::to_string(eff_w) + "x" + std::to_string(eff_h) +
                          " (при экране " + std::to_string(*out.summary.screen_width) + "x" + std::to_string(*out.summary.screen_height) + ").";
            res_note_en = " Effective internal render resolution: " + std::to_string(eff_w) + "x" + std::to_string(eff_h) +
                          " (display " + std::to_string(*out.summary.screen_width) + "x" + std::to_string(*out.summary.screen_height) + ").";
        }

        if (info.factor > 1.001) {
            out.findings.push_back(Finding{
                "SETTINGS_FRAME_SCALING_SUPER",
                Category::Settings,
                Severity::Warning,
                {"Включено повышенное масштабирование кадра: " + info.label_ru,
                 "Supersampling Frame Scaling enabled: " + info.label_en},
                {"FrameScalingMode = " + std::to_string(fsm) + " -> коэффициент " + info.label_ru + "." + res_note_ru +
                     " Рендер выше нативного разрешения резко увеличивает нагрузку на GPU и VRAM.",
                 "FrameScalingMode = " + std::to_string(fsm) + " -> factor " + info.label_en + "." + res_note_en +
                     " Rendering above native resolution dramatically increases GPU and VRAM load."},
                {"В разделе «Дополнительные настройки изображения» сбросьте «Режим масштабирования изображения» на «Выкл» (значение 0).",
                 "In GTA V Advanced Graphics, reset 'Frame Scaling Mode' to Off (value 0)."}
            });
        } else {
            out.findings.push_back(Finding{
                "SETTINGS_FRAME_SCALING_INFO",
                Category::Settings,
                Severity::Info,
                {"Масштабирование кадра (FrameScalingMode): " + info.label_ru,
                 "Frame Scaling Mode: " + info.label_en},
                {"FrameScalingMode = " + std::to_string(fsm) + " -> реальный коэффициент: " + info.label_ru + "." + res_note_ru,
                 "FrameScalingMode = " + std::to_string(fsm) + " -> actual scaling factor: " + info.label_en + "." + res_note_en},
                {"Для чёткой картинки без апскейлера держите значение 0 (1.000x). Для Majestic Upscaler коэффициент настраивается в соответствии с пресетом DLSS/FSR.",
                 "Keep value 0 (1.000x) for crisp native rendering, or configure per your Majestic Upscaler DLSS/FSR preset."}
            });
        }
    }

    // 4. PostFX check
    if (out.summary.post_fx.has_value()) {
        const int pfx = *out.summary.post_fx;
        if (pfx >= 3) {
            out.findings.push_back(Finding{
                "SETTINGS_POSTFX_ULTRA",
                Category::Settings,
                Severity::Warning,
                {"PostFX установлен на Ультра (3)", "PostFX is set to Ultra (3)"},
                {"Высокий уровень PostFX (Ультра) сильно снижает FPS ночью и в городе, особенно в связке с ReShade.",
                 "Ultra PostFX significantly impacts FPS at night and in dense city areas, especially with ReShade."},
                {"Рекомендуется снизить «Эффекты (PostFX)» до «Высокое» (1) или «Очень высокое» (2).",
                 "Consider lowering PostFX to High (1) or Very High (2)."}
            });
        }
    }

    // 5. TextureQuality vs GPU VRAM check
    if (out.summary.texture_quality.has_value() && *out.summary.texture_quality >= 2 &&
        gpu_info.detected && gpu_info.dedicated_vram_bytes > 0) {
        constexpr std::uint64_t kLowVramThreshold = 4500ull * 1024ull * 1024ull; // ~4.4 GB
        if (gpu_info.dedicated_vram_bytes < kLowVramThreshold) {
            out.findings.push_back(Finding{
                "SETTINGS_TEXTURES_LOW_VRAM",
                Category::Settings,
                Severity::Warning,
                {"Высокое качество текстур при малом объёме VRAM",
                 "Very High textures with limited GPU VRAM"},
                {"TextureQuality = " + quality_label_ru(*out.summary.texture_quality) +
                     ", а у видеокарты " + gpu_info.name + " всего " + format_bytes_gb(gpu_info.dedicated_vram_bytes) +
                     " VRAM. В Majestic RP с кастомным транспортом это вызывает пропадание текстур и вылеты по памяти.",
                 "TextureQuality = " + quality_label_en(*out.summary.texture_quality) +
                     ", while " + gpu_info.name + " has " + format_bytes_gb(gpu_info.dedicated_vram_bytes) +
                     " VRAM. With custom Majestic RP assets this causes missing textures and out-of-memory crashes."},
                {"Снизьте «Качество текстур» до «Стандарт» (0) или «Высокое» (1) в настройках графики GTA V.",
                 "Lower 'Texture Quality' to Normal (0) or High (1) in GTA V Graphics Settings."}
            });
        }
    }

    // 6. GrassQuality check
    if (out.summary.grass_quality.has_value() && *out.summary.grass_quality >= 2) {
        out.findings.push_back(Finding{
            "SETTINGS_GRASS_HIGH",
            Category::Settings,
            Severity::Warning,
            {"Высокое качество травы: " + quality_label_ru(*out.summary.grass_quality),
             "High Grass Quality: " + quality_label_en(*out.summary.grass_quality)},
            {"GrassQuality = " + quality_label_ru(*out.summary.grass_quality) +
                 " создаёт сильные просадки FPS за городом и в лесистых районах.",
             "GrassQuality = " + quality_label_en(*out.summary.grass_quality) +
                 " causes major FPS drops outside the city and in rural areas."},
            {"Рекомендуется установить «Качество травы» на «Стандарт» (0) или «Высокое» (1).",
             "Set 'Grass Quality' to Normal (0) or High (1) for stable framerates."}
        });
    }

    // 7. Consolidated graphics profile info card
    std::string sum_ru;
    std::string sum_en;
    if (out.summary.screen_width.has_value() && out.summary.screen_height.has_value()) {
        sum_ru += "Разрешение: " + std::to_string(*out.summary.screen_width) + "x" + std::to_string(*out.summary.screen_height);
        sum_en += "Resolution: " + std::to_string(*out.summary.screen_width) + "x" + std::to_string(*out.summary.screen_height);
    }
    if (out.summary.windowed.has_value()) {
        if (!sum_ru.empty()) { sum_ru += " | "; sum_en += " | "; }
        sum_ru += "Режим окна: " + windowed_label_ru(*out.summary.windowed);
        sum_en += "Display mode: " + windowed_label_en(*out.summary.windowed);
    }
    if (out.summary.post_fx.has_value()) {
        if (!sum_ru.empty()) { sum_ru += " | "; sum_en += " | "; }
        sum_ru += "PostFX: " + quality_label_ru(*out.summary.post_fx);
        sum_en += "PostFX: " + quality_label_en(*out.summary.post_fx);
    }
    if (out.summary.texture_quality.has_value()) {
        if (!sum_ru.empty()) { sum_ru += " | "; sum_en += " | "; }
        sum_ru += "Текстуры: " + quality_label_ru(*out.summary.texture_quality);
        sum_en += "Textures: " + quality_label_en(*out.summary.texture_quality);
    }
    if (out.summary.grass_quality.has_value()) {
        if (!sum_ru.empty()) { sum_ru += " | "; sum_en += " | "; }
        sum_ru += "Трава: " + quality_label_ru(*out.summary.grass_quality);
        sum_en += "Grass: " + quality_label_en(*out.summary.grass_quality);
    }

    if (!sum_ru.empty()) {
        out.findings.push_back(Finding{
            "SETTINGS_PROFILE_SUMMARY",
            Category::Settings,
            Severity::Info,
            {"Параметры графики из settings.xml", "Graphics profile from settings.xml"},
            {sum_ru, sum_en},
            {"Рекомендуемый стабильный режим для Majestic RP: DirectX 11, MSAA Выкл, Оконный без рамки (или Полноэкранный), Трава Стандарт/Высокое.",
             "Recommended stable baseline for Majestic RP: DirectX 11, MSAA Off, Windowed Borderless (or Fullscreen), Grass Normal/High."}
        });
    }

    return out;
}

} // namespace md
