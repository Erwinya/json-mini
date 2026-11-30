#include "json_mini.hpp"

#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace jsonmini {
namespace {

void append_utf8(std::string &out, unsigned codepoint) {
    if (codepoint <= 0x7F) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((codepoint >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((codepoint >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | ((codepoint >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(const std::string &text) : text_(text) {}

    Value parse_value() {
        skip_ws();
        if (pos_ >= text_.size()) {
            throw error("unexpected end of input");
        }
        char c = text_[pos_];
        if (c == 'n') return parse_null();
        if (c == 't' || c == 'f') return parse_bool();
        if (c == '"') return parse_string_value();
        if (c == '[') return parse_array();
        if (c == '{') return parse_object();
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parse_number();
        throw error(std::string("unexpected character '") + c + "'");
    }

    void expect_end() {
        skip_ws();
        if (pos_ != text_.size()) {
            throw error("trailing characters after JSON value");
        }
    }

private:
    const std::string &text_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
    std::size_t column_ = 1;

    ParseError error(const std::string &message) const {
        return ParseError(message, line_, column_);
    }

    void advance() {
        if (pos_ < text_.size() && text_[pos_] == '\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
        ++pos_;
    }

    void skip_ws() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                advance();
                continue;
            }
            break;
        }
    }

    unsigned parse_hex4() {
        unsigned value = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos_ >= text_.size()) throw error("invalid unicode escape");
            char c = text_[pos_];
            advance();
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
            else throw error("invalid unicode escape");
        }
        return value;
    }

    void expect(char ch) {
        skip_ws();
        if (pos_ >= text_.size() || text_[pos_] != ch) {
            throw error(std::string("expected '") + ch + "'");
        }
        advance();
    }

    Value parse_null() {
        if (text_.compare(pos_, 4, "null") != 0) throw error("invalid null");
        for (int i = 0; i < 4; ++i) advance();
        return Value(nullptr);
    }

    Value parse_bool() {
        if (text_.compare(pos_, 4, "true") == 0) {
            for (int i = 0; i < 4; ++i) advance();
            return Value(true);
        }
        if (text_.compare(pos_, 5, "false") == 0) {
            for (int i = 0; i < 5; ++i) advance();
            return Value(false);
        }
        throw error("invalid boolean");
    }

    std::string parse_string() {
        expect('"');
        std::string out;
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == '"') {
                advance();
                return out;
            }
            if (c == '\\') {
                advance();
                if (pos_ >= text_.size()) throw error("unterminated escape");
                char e = text_[pos_];
                advance();
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned cu = parse_hex4();
                        if (cu >= 0xD800 && cu <= 0xDBFF) {
                            if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
                                throw error("invalid unicode surrogate pair");
                            }
                            advance();
                            advance();
                            unsigned cu2 = parse_hex4();
                            if (cu2 < 0xDC00 || cu2 > 0xDFFF) {
                                throw error("invalid unicode surrogate pair");
                            }
                            unsigned codepoint = 0x10000 + ((cu - 0xD800) << 10) + (cu2 - 0xDC00);
                            append_utf8(out, codepoint);
                        } else if (cu >= 0xDC00 && cu <= 0xDFFF) {
                            throw error("invalid unicode surrogate pair");
                        } else {
                            append_utf8(out, cu);
                        }
                        break;
                    }
                    default: throw error("invalid escape sequence");
                }
                continue;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                throw error("unescaped control character in string");
            }
            const unsigned char lead = static_cast<unsigned char>(c);
            if (lead >= 0x80) {
                std::size_t length = 0;
                if (lead >= 0xC2 && lead <= 0xDF) {
                    length = 2;
                } else if (lead >= 0xE0 && lead <= 0xEF) {
                    length = 3;
                } else if (lead >= 0xF0 && lead <= 0xF4) {
                    length = 4;
                } else {
                    throw error("invalid UTF-8 in string");
                }

                if (pos_ + length > text_.size()) {
                    throw error("invalid UTF-8 in string");
                }
                const unsigned char second =
                    static_cast<unsigned char>(text_[pos_ + 1]);
                if ((second & 0xC0) != 0x80 ||
                    (lead == 0xE0 && second < 0xA0) ||
                    (lead == 0xED && second > 0x9F) ||
                    (lead == 0xF0 && second < 0x90) ||
                    (lead == 0xF4 && second > 0x8F)) {
                    throw error("invalid UTF-8 in string");
                }
                for (std::size_t i = 2; i < length; ++i) {
                    if ((static_cast<unsigned char>(text_[pos_ + i]) & 0xC0) != 0x80) {
                        throw error("invalid UTF-8 in string");
                    }
                }
                out.append(text_, pos_, length);
                for (std::size_t i = 0; i < length; ++i) advance();
                continue;
            }
            out.push_back(c);
            advance();
        }
        throw error("unterminated string");
    }

    Value parse_string_value() { return Value(parse_string()); }

    Value parse_number() {
        std::size_t start = pos_;
        if (text_[pos_] == '-') advance();
        if (pos_ >= text_.size()) throw error("invalid number");
        if (text_[pos_] == '0') {
            advance();
        } else if (std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
            while (pos_ < text_.size() &&
                   std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
                advance();
            }
        } else {
            throw error("invalid number");
        }
        if (pos_ < text_.size() && text_[pos_] == '.') {
            advance();
            if (pos_ >= text_.size() ||
                !std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
                throw error("invalid number fraction");
            }
            while (pos_ < text_.size() &&
                   std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
                advance();
            }
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            advance();
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) {
                advance();
            }
            if (pos_ >= text_.size() ||
                !std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
                throw error("invalid number exponent");
            }
            while (pos_ < text_.size() &&
                   std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
                advance();
            }
        }
        try {
            return Value(std::stod(text_.substr(start, pos_ - start)));
        } catch (...) {
            throw error("number out of range");
        }
    }

    Value parse_array() {
        expect('[');
        Value arr = Value::array();
        skip_ws();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            advance();
            return arr;
        }
        while (true) {
            arr.as_array().push_back(parse_value());
            skip_ws();
            if (pos_ < text_.size() && text_[pos_] == ']') {
                advance();
                break;
            }
            expect(',');
        }
        return arr;
    }

    Value parse_object() {
        expect('{');
        Value obj = Value::object();
        skip_ws();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            advance();
            return obj;
        }
        while (true) {
            skip_ws();
            if (pos_ >= text_.size() || text_[pos_] != '"') {
                throw error("expected object key string");
            }
            std::string key = parse_string();
            expect(':');
            Value value = parse_value();
            auto &object = obj.as_object();
            if (object.find(key) != object.end()) {
                throw error("duplicate object key");
            }
            object.emplace(std::move(key), std::move(value));
            skip_ws();
            if (pos_ < text_.size() && text_[pos_] == '}') {
                advance();
                break;
            }
            expect(',');
        }
        return obj;
    }
};

std::string escape_string(const std::string &s) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 0x20) {
                    out << "\\u00" << "0123456789abcdef"[c >> 4]
                        << "0123456789abcdef"[c & 0xF];
                } else {
                    out << static_cast<char>(c);
                }
        }
    }
    out << '"';
    return out.str();
}

bool decode_pointer_token(const std::string &pointer, std::size_t begin,
                          std::size_t end, std::string &token) {
    token.clear();
    for (std::size_t i = begin; i < end; ++i) {
        if (pointer[i] != '~') {
            token.push_back(pointer[i]);
            continue;
        }
        if (++i >= end) return false;
        if (pointer[i] == '0') token.push_back('~');
        else if (pointer[i] == '1') token.push_back('/');
        else return false;
    }
    return true;
}

bool parse_array_index(const std::string &token, std::size_t &index) {
    if (token.empty() || (token.size() > 1 && token[0] == '0')) return false;
    index = 0;
    for (char c : token) {
        if (c < '0' || c > '9') return false;
        const std::size_t digit = static_cast<std::size_t>(c - '0');
        if (index > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
            return false;
        }
        index = index * 10 + digit;
    }
    return true;
}

}  // namespace

Value::Value() : type_(Type::Null) {}
Value::Value(std::nullptr_t) : type_(Type::Null) {}
Value::Value(bool b) : type_(Type::Bool), bool_(b) {}
Value::Value(double n) : type_(Type::Number), number_(n) {}
Value::Value(std::string s) : type_(Type::String), string_(std::move(s)) {}

Value Value::array() {
    Value v;
    v.type_ = Type::Array;
    return v;
}

Value Value::object() {
    Value v;
    v.type_ = Type::Object;
    return v;
}

bool Value::as_bool() const {
    if (type_ != Type::Bool) throw std::logic_error("not a bool");
    return bool_;
}

double Value::as_number() const {
    if (type_ != Type::Number) throw std::logic_error("not a number");
    return number_;
}

const std::string &Value::as_string() const {
    if (type_ != Type::String) throw std::logic_error("not a string");
    return string_;
}

const std::vector<Value> &Value::as_array() const {
    if (type_ != Type::Array) throw std::logic_error("not an array");
    return array_;
}

std::vector<Value> &Value::as_array() {
    if (type_ != Type::Array) throw std::logic_error("not an array");
    return array_;
}

const std::map<std::string, Value> &Value::as_object() const {
    if (type_ != Type::Object) throw std::logic_error("not an object");
    return object_;
}

std::map<std::string, Value> &Value::as_object() {
    if (type_ != Type::Object) throw std::logic_error("not an object");
    return object_;
}

const Value *Value::find_pointer(const std::string &pointer) const {
    if (pointer.empty()) return this;
    if (pointer[0] != '/') return nullptr;

    const Value *current = this;
    std::size_t begin = 1;
    while (true) {
        const std::size_t end = pointer.find('/', begin);
        std::string token;
        if (!decode_pointer_token(pointer, begin,
                                  end == std::string::npos ? pointer.size() : end,
                                  token)) {
            return nullptr;
        }

        if (current->type_ == Type::Object) {
            const auto it = current->object_.find(token);
            if (it == current->object_.end()) return nullptr;
            current = &it->second;
        } else if (current->type_ == Type::Array) {
            std::size_t index = 0;
            if (!parse_array_index(token, index) || index >= current->array_.size()) {
                return nullptr;
            }
            current = &current->array_[index];
        } else {
            return nullptr;
        }

        if (end == std::string::npos) return current;
        begin = end + 1;
    }
}

Value *Value::find_pointer(const std::string &pointer) {
    return const_cast<Value *>(
        static_cast<const Value *>(this)->find_pointer(pointer));
}

std::string Value::stringify(bool pretty, int indent) const {
    switch (type_) {
        case Type::Null:
            return "null";
        case Type::Bool:
            return bool_ ? "true" : "false";
        case Type::Number: {
            if (!std::isfinite(number_)) {
                throw std::runtime_error("cannot serialize non-finite number");
            }
            std::ostringstream out;
            out.setf(std::ios::fmtflags(0), std::ios::floatfield);
            out << std::setprecision(std::numeric_limits<double>::max_digits10) << number_;
            return out.str();
        }
        case Type::String:
            return escape_string(string_);
        case Type::Array: {
            if (array_.empty()) return "[]";
            std::ostringstream out;
            out << '[';
            if (pretty) out << '\n';
            for (std::size_t i = 0; i < array_.size(); ++i) {
                if (pretty) out << std::string(static_cast<std::size_t>(indent + 2), ' ');
                out << array_[i].stringify(pretty, indent + 2);
                if (i + 1 < array_.size()) out << ',';
                if (pretty) out << '\n';
            }
            if (pretty) out << std::string(static_cast<std::size_t>(indent), ' ');
            out << ']';
            return out.str();
        }
        case Type::Object: {
            if (object_.empty()) return "{}";
            std::ostringstream out;
            out << '{';
            if (pretty) out << '\n';
            std::size_t i = 0;
            for (const auto &kv : object_) {
                if (pretty) out << std::string(static_cast<std::size_t>(indent + 2), ' ');
                out << escape_string(kv.first) << (pretty ? ": " : ":")
                    << kv.second.stringify(pretty, indent + 2);
                if (i + 1 < object_.size()) out << ',';
                if (pretty) out << '\n';
                ++i;
            }
            if (pretty) out << std::string(static_cast<std::size_t>(indent), ' ');
            out << '}';
            return out.str();
        }
    }
    return "null";
}

ParseError::ParseError(const std::string &message, std::size_t line, std::size_t column)
    : std::runtime_error("JSON parse error at " + std::to_string(line) + ":" +
                         std::to_string(column) + ": " + message),
      line_(line),
      column_(column) {}

Value parse(const std::string &text) {
    Parser parser(text);
    Value value = parser.parse_value();
    parser.expect_end();
    return value;
}

}  // namespace jsonmini
