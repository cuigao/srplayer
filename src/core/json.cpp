#include "core/json.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace sr::json {
namespace {

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7f) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

void escapeString(std::string& out, const std::string& value) {
    out.push_back('"');
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buffer[7];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

void dumpValue(const Value& value, std::string& out, int indent, int depth) {
    const auto newline = [&](int d) {
        out.push_back('\n');
        out.append(static_cast<std::size_t>(indent * d), ' ');
    };

    switch (value.type) {
    case Value::Type::Null:
        out += "null";
        break;
    case Value::Type::Bool:
        out += value.boolean ? "true" : "false";
        break;
    case Value::Type::Number: {
        if (std::isfinite(value.number) &&
            std::floor(value.number) == value.number &&
            std::fabs(value.number) < 1e15) {
            out += std::to_string(static_cast<long long>(value.number));
        } else {
            std::ostringstream number;
            number << std::setprecision(15) << value.number;
            out += number.str();
        }
        break;
    }
    case Value::Type::String:
        escapeString(out, value.string);
        break;
    case Value::Type::Array:
        out.push_back('[');
        if (!value.array.empty()) {
            for (std::size_t i = 0; i < value.array.size(); ++i) {
                if (i != 0) {
                    out.push_back(',');
                }
                if (indent > 0) {
                    newline(depth + 1);
                }
                dumpValue(value.array[i], out, indent, depth + 1);
            }
            if (indent > 0) {
                newline(depth);
            }
        }
        out.push_back(']');
        break;
    case Value::Type::Object:
        out.push_back('{');
        if (!value.object.empty()) {
            bool first = true;
            for (const auto& [key, child] : value.object) {
                if (!first) {
                    out.push_back(',');
                }
                first = false;
                if (indent > 0) {
                    newline(depth + 1);
                }
                escapeString(out, key);
                out += ": ";
                dumpValue(child, out, indent, depth + 1);
            }
            if (indent > 0) {
                newline(depth);
            }
        }
        out.push_back('}');
        break;
    }
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Value parse() {
        skipSpace();
        Value value = parseValue();
        skipSpace();
        if (pos_ != text_.size()) {
            fail("trailing data");
        }
        return value;
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error("JSON: " + message + " at byte " + std::to_string(pos_));
    }

    void skipSpace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= text_.size()) {
            fail("unexpected end");
        }
        return text_[pos_];
    }

    char take() {
        const char c = peek();
        ++pos_;
        return c;
    }

    void expect(char c) {
        if (take() != c) {
            fail(std::string("expected '") + c + "'");
        }
    }

    Value parseValue() {
        skipSpace();
        const char c = peek();
        if (c == '{') {
            return parseObject();
        }
        if (c == '[') {
            return parseArray();
        }
        if (c == '"') {
            return Value::makeString(parseString());
        }
        if (c == 't') {
            expectWord("true");
            return Value::makeBool(true);
        }
        if (c == 'f') {
            expectWord("false");
            return Value::makeBool(false);
        }
        if (c == 'n') {
            expectWord("null");
            return Value::makeNull();
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return Value::makeNumber(parseNumber());
        }
        fail("unexpected character");
    }

    void expectWord(std::string_view word) {
        if (text_.substr(pos_, word.size()) != word) {
            fail("invalid literal");
        }
        pos_ += word.size();
    }

    Value parseObject() {
        expect('{');
        Value result = Value::makeObject();
        skipSpace();
        if (peek() == '}') {
            ++pos_;
            return result;
        }
        while (true) {
            skipSpace();
            if (peek() != '"') {
                fail("object key must be a string");
            }
            std::string key = parseString();
            skipSpace();
            expect(':');
            skipSpace();
            result.object.emplace(std::move(key), parseValue());
            skipSpace();
            const char c = take();
            if (c == '}') {
                break;
            }
            if (c != ',') {
                fail("expected ',' or '}'");
            }
        }
        return result;
    }

    Value parseArray() {
        expect('[');
        Value result = Value::makeArray();
        skipSpace();
        if (peek() == ']') {
            ++pos_;
            return result;
        }
        while (true) {
            result.array.push_back(parseValue());
            skipSpace();
            const char c = take();
            if (c == ']') {
                break;
            }
            if (c != ',') {
                fail("expected ',' or ']'");
            }
        }
        return result;
    }

    std::string parseString() {
        expect('"');
        std::string out;
        while (true) {
            const char c = take();
            if (c == '"') {
                break;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                fail("control character in string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char esc = take();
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
                std::uint32_t cp = parseHex4();
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (text_.substr(pos_, 2) != "\\u") {
                        fail("missing low surrogate");
                    }
                    pos_ += 2;
                    const std::uint32_t low = parseHex4();
                    if (low < 0xdc00 || low > 0xdfff) {
                        fail("invalid low surrogate");
                    }
                    cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                }
                appendUtf8(out, cp);
                break;
            }
            default:
                fail("invalid escape");
            }
        }
        return out;
    }

    std::uint32_t parseHex4() {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = take();
            value <<= 4;
            if (c >= '0' && c <= '9') {
                value |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<std::uint32_t>(c - 'A' + 10);
            } else {
                fail("invalid hex digit");
            }
        }
        return value;
    }

    double parseNumber() {
        const std::size_t begin = pos_;
        if (pos_ < text_.size() && text_[pos_] == '-') {
            ++pos_;
        }
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            ++pos_;
        }
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) {
                ++pos_;
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        }
        const std::string token(text_.substr(begin, pos_ - begin));
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (end == nullptr || *end != '\0') {
            fail("invalid number");
        }
        return value;
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

} // namespace

Value Value::makeNull() {
    return Value{};
}

Value Value::makeBool(bool value) {
    Value result;
    result.type = Type::Bool;
    result.boolean = value;
    return result;
}

Value Value::makeNumber(double value) {
    Value result;
    result.type = Type::Number;
    result.number = value;
    return result;
}

Value Value::makeString(std::string value) {
    Value result;
    result.type = Type::String;
    result.string = std::move(value);
    return result;
}

Value Value::makeArray() {
    Value result;
    result.type = Type::Array;
    return result;
}

Value Value::makeObject() {
    Value result;
    result.type = Type::Object;
    return result;
}

const Value* Value::find(const std::string& key) const {
    if (type != Type::Object) {
        return nullptr;
    }
    const auto it = object.find(key);
    return it == object.end() ? nullptr : &it->second;
}

Value& Value::operator[](const std::string& key) {
    if (type != Type::Object) {
        *this = makeObject();
    }
    return object[key];
}

std::string Value::dump(int indent) const {
    std::string out;
    dumpValue(*this, out, indent, 0);
    return out;
}

Value Value::parse(std::string_view text) {
    return Parser(text).parse();
}

} // namespace sr::json
