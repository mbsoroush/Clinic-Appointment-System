#include "json_line.hpp"

#include <algorithm>
#include <charconv>

namespace clinic::detail {

namespace {

void append_escaped(std::string& out, std::string_view text) {
    constexpr std::string_view kHex = "0123456789abcdef";
    out.push_back('"');
    for (const char ch : text) {
        const auto code = static_cast<unsigned char>(ch);
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (code < 0x20) {
                    out += "\\u00";
                    out.push_back(kHex[code >> 4]);
                    out.push_back(kHex[code & 0x0F]);
                } else {
                    out.push_back(ch);  // includes UTF-8 bytes, kept as they are
                }
        }
    }
    out.push_back('"');
}

void append_utf8(std::string& out, unsigned code_point) {
    if (code_point < 0x80) {
        out.push_back(static_cast<char>(code_point));
    } else if (code_point < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
        out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Result<JsonObject> parse_object() {
        skip_whitespace();
        if (!consume('{')) {
            return fail("expected '{'");
        }
        JsonObject object;
        skip_whitespace();
        if (!consume('}')) {
            while (true) {
                skip_whitespace();
                if (auto member = parse_member(object); !member) {
                    return member.error();
                }
                skip_whitespace();
                if (consume(',')) {
                    continue;
                }
                if (consume('}')) {
                    break;
                }
                return fail("expected ',' or '}'");
            }
        }
        skip_whitespace();
        if (pos_ != text_.size()) {
            return fail("unexpected characters after the object");
        }
        return object;
    }

private:
    // Parses `"key": value` and adds it to the object.
    Result<void> parse_member(JsonObject& object) {
        auto key = parse_string();
        if (!key) {
            return key.error();
        }
        skip_whitespace();
        if (!consume(':')) {
            return fail("expected ':'");
        }
        skip_whitespace();
        if (object.contains(key.value())) {
            return fail("duplicate key '" + key.value() + "'");
        }
        if (peek() == '"') {
            auto value = parse_string();
            if (!value) {
                return value.error();
            }
            object.add_string(std::move(key).value(), std::move(value).value());
        } else {
            auto value = parse_integer();
            if (!value) {
                return value.error();
            }
            object.add_int(std::move(key).value(), value.value());
        }
        return {};
    }

    [[nodiscard]] char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

    bool consume(char expected) {
        if (pos_ < text_.size() && text_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    void skip_whitespace() {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t' ||
                                       text_[pos_] == '\r' || text_[pos_] == '\n')) {
            ++pos_;
        }
    }

    [[nodiscard]] Error fail(const std::string& what) const {
        return Error{ErrorCode::ParseError, "column " + std::to_string(pos_ + 1) + ": " + what};
    }

    Result<std::string> parse_string() {
        if (!consume('"')) {
            return fail("expected a string");
        }
        std::string out;
        while (pos_ < text_.size()) {
            const char ch = text_[pos_++];
            if (ch == '"') {
                return out;
            }
            if (static_cast<unsigned char>(ch) < 0x20) {
                return fail("raw control character in string");
            }
            if (ch != '\\') {
                out.push_back(ch);
                continue;
            }
            if (pos_ >= text_.size()) {
                break;
            }
            const char escape = text_[pos_++];
            switch (escape) {
                case '"':
                case '\\':
                case '/':
                    out.push_back(escape);
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    if (pos_ + 4 > text_.size()) {
                        return fail("truncated \\u escape");
                    }
                    unsigned code_point = 0;
                    const char* first = text_.data() + pos_;
                    const auto parsed = std::from_chars(first, first + 4, code_point, 16);
                    if (parsed.ec != std::errc{} || parsed.ptr != first + 4) {
                        return fail("invalid \\u escape");
                    }
                    if (code_point >= 0xD800 && code_point <= 0xDFFF) {
                        return fail("surrogate pairs are not supported");
                    }
                    pos_ += 4;
                    append_utf8(out, code_point);
                    break;
                }
                default:
                    return fail("invalid escape sequence");
            }
        }
        return fail("unterminated string");
    }

    Result<std::int64_t> parse_integer() {
        const std::size_t start = pos_;
        while (pos_ < text_.size() &&
               std::string_view{"+-0123456789.eE"}.find(text_[pos_]) != std::string_view::npos) {
            ++pos_;
        }
        const std::string_view token = text_.substr(start, pos_ - start);
        std::int64_t value = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
        if (token.empty() || parsed.ec != std::errc{} ||
            parsed.ptr != token.data() + token.size()) {
            pos_ = start;
            return fail("expected a string or an integer");
        }
        return value;
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

}  // namespace

void JsonObject::add_string(std::string key, std::string value) {
    fields_.emplace_back(std::move(key), JsonValue{std::move(value)});
}

void JsonObject::add_int(std::string key, std::int64_t value) {
    fields_.emplace_back(std::move(key), JsonValue{value});
}

std::string JsonObject::to_line() const {
    std::string out = "{";
    bool first = true;
    for (const auto& [key, value] : fields_) {
        if (!first) {
            out.push_back(',');
        }
        first = false;
        append_escaped(out, key);
        out.push_back(':');
        if (const auto* text = std::get_if<std::string>(&value)) {
            append_escaped(out, *text);
        } else {
            out += std::to_string(std::get<std::int64_t>(value));
        }
    }
    out.push_back('}');
    return out;
}

Result<JsonObject> JsonObject::parse(std::string_view line) { return Parser{line}.parse_object(); }

const JsonValue* JsonObject::find(std::string_view key) const noexcept {
    const auto it = std::ranges::find(fields_, key, &std::pair<std::string, JsonValue>::first);
    return it == fields_.end() ? nullptr : &it->second;
}

Result<std::string> JsonObject::get_string(std::string_view key) const {
    const JsonValue* value = find(key);
    if (value == nullptr) {
        return Error{ErrorCode::ParseError, "missing field '" + std::string{key} + "'"};
    }
    if (const auto* text = std::get_if<std::string>(value)) {
        return *text;
    }
    return Error{ErrorCode::ParseError, "field '" + std::string{key} + "' must be a string"};
}

Result<std::int64_t> JsonObject::get_int(std::string_view key) const {
    const JsonValue* value = find(key);
    if (value == nullptr) {
        return Error{ErrorCode::ParseError, "missing field '" + std::string{key} + "'"};
    }
    if (const auto* number = std::get_if<std::int64_t>(value)) {
        return *number;
    }
    return Error{ErrorCode::ParseError, "field '" + std::string{key} + "' must be an integer"};
}

}  // namespace clinic::detail
