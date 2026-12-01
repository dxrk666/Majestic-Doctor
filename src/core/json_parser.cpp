#include "core/json_parser.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace md {

namespace {

constexpr int kMaxJsonDepth = 64;

class JsonParserImpl {
public:
    explicit JsonParserImpl(std::string_view input) : input_(input) {}

    JsonParseResult parse() {
        JsonParseResult res;
        skip_ws();
        if (eof()) {
            return fail("Empty JSON input");
        }
        if (!parse_value(res.root, 0)) {
            return make_error();
        }
        skip_ws();
        if (!eof()) {
            return fail("Unexpected trailing characters after JSON value");
        }
        res.ok = true;
        return res;
    }

private:
    std::string_view input_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
    std::size_t col_ = 1;
    std::string err_;

    [[nodiscard]] bool eof() const noexcept { return pos_ >= input_.size(); }
    [[nodiscard]] char peek() const noexcept { return eof() ? '\0' : input_[pos_]; }

    char advance() noexcept {
        if (eof()) {
            return '\0';
        }
        const char c = input_[pos_++];
        if (c == '\n') {
            ++line_;
            col_ = 1;
        } else {
            ++col_;
        }
        return c;
    }

    void skip_ws() noexcept {
        while (!eof()) {
            const char c = peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    JsonParseResult fail(std::string msg) {
        err_ = std::move(msg);
        return make_error();
    }

    JsonParseResult make_error() const {
        JsonParseResult res;
        res.ok = false;
        res.error = err_;
        res.line = line_;
        res.column = col_;
        return res;
    }

    bool set_err(std::string msg) {
        if (err_.empty()) {
            err_ = std::move(msg);
        }
        return false;
    }

    bool parse_value(JsonValue& out, int depth) {
        if (depth > kMaxJsonDepth) {
            return set_err("Maximum JSON nesting depth exceeded");
        }
        skip_ws();
        if (eof()) {
            return set_err("Unexpected end of JSON input");
        }
        const char c = peek();
        if (c == '{') {
            return parse_object(out, depth + 1);
        }
        if (c == '[') {
            return parse_array(out, depth + 1);
        }
        if (c == '"') {
            std::string s;
            if (!parse_string(s)) {
                return false;
            }
            out.data = std::move(s);
            return true;
        }
        if (c == 't') {
            if (!consume_literal("true")) {
                return set_err("Invalid token (expected 'true')");
            }
            out.data = true;
            return true;
        }
        if (c == 'f') {
            if (!consume_literal("false")) {
                return set_err("Invalid token (expected 'false')");
            }
            out.data = false;
            return true;
        }
        if (c == 'n') {
            if (!consume_literal("null")) {
                return set_err("Invalid token (expected 'null')");
            }
            out.data = nullptr;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number(out);
        }
        return set_err("Unexpected character in JSON value");
    }

    bool consume_literal(std::string_view lit) {
        if (input_.size() - pos_ < lit.size()) {
            return false;
        }
        if (input_.substr(pos_, lit.size()) != lit) {
            return false;
        }
        for (std::size_t i = 0; i < lit.size(); ++i) {
            advance();
        }
        return true;
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6u) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12u) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | ((cp >> 18u) & 0x07u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool parse_hex4(std::uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (eof()) {
                return set_err("Incomplete unicode escape sequence");
            }
            const char c = advance();
            std::uint32_t digit = 0;
            if (c >= '0' && c <= '9') {
                digit = static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = static_cast<std::uint32_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                digit = static_cast<std::uint32_t>(10 + (c - 'A'));
            } else {
                return set_err("Invalid hex digit in unicode escape");
            }
            out = (out << 4u) | digit;
        }
        return true;
    }

    bool parse_string(std::string& out) {
        if (advance() != '"') {
            return set_err("Expected '\"'");
        }
        out.clear();
        while (!eof()) {
            const char c = advance();
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                return set_err("Unescaped control character in JSON string");
            }
            if (c == '\\') {
                if (eof()) {
                    return set_err("Unterminated escape sequence in JSON string");
                }
                const char esc = advance();
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        std::uint32_t cp = 0;
                        if (!parse_hex4(cp)) {
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu) {
                            if (input_.size() - pos_ >= 6 &&
                                input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
                                advance();
                                advance();
                                std::uint32_t low = 0;
                                if (!parse_hex4(low)) {
                                    return false;
                                }
                                if (low >= 0xDC00u && low <= 0xDFFFu) {
                                    cp = 0x10000u + (((cp - 0xD800u) << 10u) | (low - 0xDC00u));
                                }
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        return set_err("Invalid escape sequence in JSON string");
                }
            } else {
                out.push_back(c);
            }
        }
        return set_err("Unterminated JSON string");
    }

    bool parse_number(JsonValue& out) {
        const std::size_t start = pos_;
        if (peek() == '-') {
            advance();
        }
        if (eof()) {
            return set_err("Invalid JSON number");
        }
        if (peek() == '0') {
            advance();
        } else if (peek() >= '1' && peek() <= '9') {
            while (!eof() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        } else {
            return set_err("Invalid JSON number");
        }
        if (!eof() && peek() == '.') {
            advance();
            if (eof() || peek() < '0' || peek() > '9') {
                return set_err("Invalid fractional part in JSON number");
            }
            while (!eof() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        }
        if (!eof() && (peek() == 'e' || peek() == 'E')) {
            advance();
            if (!eof() && (peek() == '+' || peek() == '-')) {
                advance();
            }
            if (eof() || peek() < '0' || peek() > '9') {
                return set_err("Invalid exponent in JSON number");
            }
            while (!eof() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        }

        const std::string_view token = input_.substr(start, pos_ - start);
        double val = 0.0;
        const auto fc = std::from_chars(token.data(), token.data() + token.size(), val);
        if (fc.ec != std::errc{} || !std::isfinite(val)) {
            return set_err("Numeric value out of range");
        }
        out.data = val;
        return true;
    }

    bool parse_array(JsonValue& out, int depth) {
        advance(); // '['
        JsonValue::Array arr;
        skip_ws();
        if (!eof() && peek() == ']') {
            advance();
            out.data = std::move(arr);
            return true;
        }
        while (true) {
            JsonValue elem;
            if (!parse_value(elem, depth)) {
                return false;
            }
            arr.push_back(std::move(elem));
            skip_ws();
            if (eof()) {
                return set_err("Unterminated JSON array");
            }
            if (peek() == ']') {
                advance();
                out.data = std::move(arr);
                return true;
            }
            if (peek() != ',') {
                return set_err("Expected ',' or ']' in JSON array");
            }
            advance();
        }
    }

    bool parse_object(JsonValue& out, int depth) {
        advance(); // '{'
        JsonValue::Object obj;
        skip_ws();
        if (!eof() && peek() == '}') {
            advance();
            out.data = std::move(obj);
            return true;
        }
        while (true) {
            skip_ws();
            if (eof() || peek() != '"') {
                return set_err("Expected string key in JSON object");
            }
            std::string key;
            if (!parse_string(key)) {
                return false;
            }
            skip_ws();
            if (eof() || peek() != ':') {
                return set_err("Expected ':' after key in JSON object");
            }
            advance();
            JsonValue val;
            if (!parse_value(val, depth)) {
                return false;
            }
            obj.insert_or_assign(std::move(key), std::move(val));
            skip_ws();
            if (eof()) {
                return set_err("Unterminated JSON object");
            }
            if (peek() == '}') {
                advance();
                out.data = std::move(obj);
                return true;
            }
            if (peek() != ',') {
                return set_err("Expected ',' or '}' in JSON object");
            }
            advance();
        }
    }
};

} // namespace

JsonParseResult parse_json(std::string_view input) {
    JsonParserImpl parser(input);
    return parser.parse();
}

} // namespace md
