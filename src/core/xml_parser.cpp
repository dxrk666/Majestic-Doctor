#include "core/xml_parser.hpp"
#include "core/text_utils.hpp"

#include <charconv>

namespace md {

std::optional<std::string> SettingsXmlMap::get_string(std::string_view tag) const {
    const auto it = values.find(to_lower_ascii(tag));
    if (it == values.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<int> SettingsXmlMap::get_int(std::string_view tag) const {
    const auto str = get_string(tag);
    if (!str.has_value()) {
        return std::nullopt;
    }
    const std::string trimmed = trim_ascii(*str);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    int v = 0;
    const auto fc = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), v);
    if (fc.ec == std::errc{} && fc.ptr == trimmed.data() + trimmed.size()) {
        return v;
    }
    return std::nullopt;
}

std::optional<double> SettingsXmlMap::get_double(std::string_view tag) const {
    const auto str = get_string(tag);
    if (!str.has_value()) {
        return std::nullopt;
    }
    const std::string trimmed = trim_ascii(*str);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    double v = 0.0;
    const auto fc = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), v);
    if (fc.ec == std::errc{} && fc.ptr == trimmed.data() + trimmed.size()) {
        return v;
    }
    return std::nullopt;
}

SettingsXmlMap parse_settings_xml(std::string_view xml_text) {
    SettingsXmlMap out;
    if (trim_ascii(xml_text).empty()) {
        out.error = "Empty XML content";
        return out;
    }

    std::size_t pos = 0;
    bool saw_root = false;
    const std::size_t n = xml_text.size();

    while (pos < n) {
        const std::size_t lt = xml_text.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        pos = lt;

        // Skip XML comment <!-- ... -->
        if (pos + 4 <= n && xml_text.substr(pos, 4) == "<!--") {
            const std::size_t end_comment = xml_text.find("-->", pos + 4);
            if (end_comment == std::string_view::npos) {
                out.error = "Unterminated XML comment";
                return out;
            }
            pos = end_comment + 3;
            continue;
        }

        // Skip processing instruction <? ... ?> or <!DOCTYPE ...>
        if (pos + 2 <= n && (xml_text[pos + 1] == '?' || xml_text[pos + 1] == '!')) {
            const std::size_t end_pi = xml_text.find('>', pos + 2);
            if (end_pi == std::string_view::npos) {
                out.error = "Unterminated XML declaration";
                return out;
            }
            pos = end_pi + 1;
            continue;
        }

        // Skip closing tag </...>
        if (pos + 2 <= n && xml_text[pos + 1] == '/') {
            const std::size_t end_close = xml_text.find('>', pos + 2);
            if (end_close == std::string_view::npos) {
                out.error = "Unterminated closing XML tag";
                return out;
            }
            pos = end_close + 1;
            continue;
        }

        // Parse opening/self-closing tag
        const std::size_t gt = xml_text.find('>', pos + 1);
        if (gt == std::string_view::npos) {
            out.error = "Unterminated XML tag";
            return out;
        }

        std::string_view inside = xml_text.substr(pos + 1, gt - (pos + 1));
        bool self_closing = false;
        while (!inside.empty() &&
               (inside.back() == ' ' || inside.back() == '\t' ||
                inside.back() == '\r' || inside.back() == '\n')) {
            inside.remove_suffix(1);
        }
        if (!inside.empty() && inside.back() == '/') {
            self_closing = true;
            inside.remove_suffix(1);
        }

        // Extract tag name
        std::size_t name_end = 0;
        while (name_end < inside.size() &&
               inside[name_end] != ' ' && inside[name_end] != '\t' &&
               inside[name_end] != '\r' && inside[name_end] != '\n') {
            ++name_end;
        }
        const std::string tag_name = to_lower_ascii(inside.substr(0, name_end));
        if (!tag_name.empty()) {
            saw_root = true;
        }

        // Look for value="..." attribute
        std::string_view attrs = inside.substr(name_end);
        std::optional<std::string> attr_value;
        std::size_t ap = 0;
        while (ap < attrs.size()) {
            while (ap < attrs.size() &&
                   (attrs[ap] == ' ' || attrs[ap] == '\t' ||
                    attrs[ap] == '\r' || attrs[ap] == '\n')) {
                ++ap;
            }
            if (ap >= attrs.size()) {
                break;
            }
            const std::size_t key_start = ap;
            while (ap < attrs.size() && attrs[ap] != '=' &&
                   attrs[ap] != ' ' && attrs[ap] != '\t') {
                ++ap;
            }
            const std::string attr_key = to_lower_ascii(attrs.substr(key_start, ap - key_start));
            while (ap < attrs.size() && (attrs[ap] == ' ' || attrs[ap] == '\t')) {
                ++ap;
            }
            if (ap >= attrs.size() || attrs[ap] != '=') {
                continue;
            }
            ++ap;
            while (ap < attrs.size() && (attrs[ap] == ' ' || attrs[ap] == '\t')) {
                ++ap;
            }
            if (ap >= attrs.size()) {
                break;
            }
            const char quote = attrs[ap];
            if (quote == '"' || quote == '\'') {
                ++ap;
                const std::size_t val_start = ap;
                while (ap < attrs.size() && attrs[ap] != quote) {
                    ++ap;
                }
                if (attr_key == "value") {
                    attr_value = std::string(attrs.substr(val_start, ap - val_start));
                }
                if (ap < attrs.size()) {
                    ++ap;
                }
            } else {
                const std::size_t val_start = ap;
                while (ap < attrs.size() && attrs[ap] != ' ' && attrs[ap] != '\t') {
                    ++ap;
                }
                if (attr_key == "value") {
                    attr_value = std::string(attrs.substr(val_start, ap - val_start));
                }
            }
        }

        pos = gt + 1;

        if (attr_value.has_value() && !tag_name.empty()) {
            out.values[tag_name] = *attr_value;
        } else if (!self_closing && !tag_name.empty()) {
            // Check simple text body <Tag>text</Tag>
            const std::size_t next_lt = xml_text.find('<', pos);
            if (next_lt != std::string_view::npos && next_lt + 2 < n &&
                xml_text[next_lt + 1] == '/') {
                const std::string body = trim_ascii(xml_text.substr(pos, next_lt - pos));
                if (!body.empty()) {
                    out.values[tag_name] = body;
                }
            }
        }
    }

    if (!saw_root || out.values.empty()) {
        out.error = "No recognizable GTA V XML elements found";
        return out;
    }

    out.valid = true;
    return out;
}

} // namespace md
