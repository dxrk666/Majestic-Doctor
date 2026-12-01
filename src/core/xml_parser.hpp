#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace md {

// Lightweight, safe parser for GTA V settings.xml.
// Extracts self-closing <Tag value="..." /> and text <Tag>...</Tag> entries
// while skipping XML comments and processing instructions.
struct SettingsXmlMap {
    bool valid = false;
    std::string error;
    std::map<std::string, std::string> values; // lowercase tag name -> value string

    [[nodiscard]] std::optional<std::string> get_string(std::string_view tag) const;
    [[nodiscard]] std::optional<int> get_int(std::string_view tag) const;
    [[nodiscard]] std::optional<double> get_double(std::string_view tag) const;
};

[[nodiscard]] SettingsXmlMap parse_settings_xml(std::string_view xml_text);

} // namespace md
