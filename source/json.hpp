#pragma once

// Minimal JSON value, parser and serializer for the local backend API (MCP
// responses, shop catalog, game servers). Keeps object key order and accepts
// the usual JSON escaping (\" \\ \/ \b \f \n \r \t \uXXXX).

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace alkuone {

class Json {
  public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool value) : type_(Type::Bool), bool_(value) {}
    Json(double value) : type_(Type::Number), number_(value) {}
    Json(int value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(long value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(const char* value) : type_(Type::String), string_(value ? value : "") {}
    Json(std::string value) : type_(Type::String), string_(std::move(value)) {}

    static Json array() {
        Json j;
        j.type_ = Type::Array;
        return j;
    }
    static Json object() {
        Json j;
        j.type_ = Type::Object;
        return j;
    }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool boolean(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double number(double fallback = 0.0) const { return type_ == Type::Number ? number_ : fallback; }
    int integer(int fallback = 0) const {
        return type_ == Type::Number ? static_cast<int>(number_) : fallback;
    }
    const std::string& str() const {
        static const std::string empty;
        return type_ == Type::String ? string_ : empty;
    }
    std::string str(const std::string& fallback) const { return type_ == Type::String ? string_ : fallback; }

    const std::vector<Json>& items() const {
        static const std::vector<Json> empty;
        return type_ == Type::Array ? array_ : empty;
    }
    std::vector<Json>& items() { return array_; }
    const std::vector<std::pair<std::string, Json>>& members() const {
        static const std::vector<std::pair<std::string, Json>> empty;
        return type_ == Type::Object ? object_ : empty;
    }

    bool contains(const std::string& key) const {
        if (type_ != Type::Object) {
            return false;
        }
        for (const auto& kv : object_) {
            if (kv.first == key) {
                return true;
            }
        }
        return false;
    }

    const Json& operator[](const std::string& key) const {
        static const Json nullValue;
        if (type_ == Type::Object) {
            for (const auto& kv : object_) {
                if (kv.first == key) {
                    return kv.second;
                }
            }
        }
        return nullValue;
    }

    Json& operator[](const std::string& key) {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            object_.clear();
        }
        for (auto& kv : object_) {
            if (kv.first == key) {
                return kv.second;
            }
        }
        object_.emplace_back(key, Json());
        return object_.back().second;
    }

    void push(Json value) {
        if (type_ != Type::Array) {
            type_ = Type::Array;
            array_.clear();
        }
        array_.push_back(std::move(value));
    }

    // First member among the candidate keys that exists (for tolerant field names).
    const Json& any(const std::vector<std::string>& keys) const {
        static const Json nullValue;
        for (const auto& k : keys) {
            if (contains(k)) {
                return (*this)[k];
            }
        }
        return nullValue;
    }

    std::string dump() const {
        std::string out;
        dumpTo(out);
        return out;
    }

    static bool parse(const std::string& text, Json& out, std::string* error = nullptr) {
        Parser p{ text };
        p.skipWs();
        if (!p.parseValue(out)) {
            if (error != nullptr) {
                *error = p.error.empty() ? "invalid JSON" : p.error;
            }
            return false;
        }
        p.skipWs();
        if (p.pos != p.text.size()) {
            if (error != nullptr) {
                *error = "trailing characters after JSON";
            }
            return false;
        }
        return true;
    }

  private:
    void dumpTo(std::string& out) const {
        switch (type_) {
            case Type::Null:
                out += "null";
                break;
            case Type::Bool:
                out += bool_ ? "true" : "false";
                break;
            case Type::Number: {
                char buf[40];
                if (std::isfinite(number_) && std::floor(number_) == number_ && std::fabs(number_) < 1e15) {
                    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number_));
                } else {
                    std::snprintf(buf, sizeof(buf), "%.6g", number_);
                }
                out += buf;
                break;
            }
            case Type::String:
                dumpString(out, string_);
                break;
            case Type::Array: {
                out += '[';
                for (size_t i = 0; i < array_.size(); ++i) {
                    if (i > 0) {
                        out += ',';
                    }
                    array_[i].dumpTo(out);
                }
                out += ']';
                break;
            }
            case Type::Object: {
                out += '{';
                for (size_t i = 0; i < object_.size(); ++i) {
                    if (i > 0) {
                        out += ',';
                    }
                    dumpString(out, object_[i].first);
                    out += ':';
                    object_[i].second.dumpTo(out);
                }
                out += '}';
                break;
            }
        }
    }

    static void dumpString(std::string& out, const std::string& s) {
        out += '"';
        for (char ch : s) {
            unsigned char c = static_cast<unsigned char>(ch);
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
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out += ch;
                    }
                    break;
            }
        }
        out += '"';
    }

    struct Parser {
        // Nesting limit: a crafted or corrupt JSON document cannot exhaust the
        // stack through the recursive descent parser.
        static constexpr int kMaxDepth = 64;
        const std::string& text;
        size_t pos = 0;
        std::string error;
        int depth = 0;

        void skipWs() {
            while (pos < text.size()) {
                char c = text[pos];
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                    ++pos;
                } else {
                    break;
                }
            }
        }

        bool fail(const char* msg) {
            if (error.empty()) {
                error = std::string(msg) + " at offset " + std::to_string(pos);
            }
            return false;
        }

        bool parseValue(Json& out) {
            skipWs();
            if (pos >= text.size()) {
                return fail("unexpected end of JSON");
            }
            char c = text[pos];
            if (c == '{' || c == '[') {
                if (depth >= kMaxDepth) {
                    return fail("JSON nested too deeply");
                }
                ++depth;
                const bool ok = c == '{' ? parseObject(out) : parseArray(out);
                --depth;
                return ok;
            }
            if (c == '"') {
                std::string s;
                if (!parseString(s)) {
                    return false;
                }
                out = Json(std::move(s));
                return true;
            }
            if (c == 't') {
                return literal("true", Json(true), out);
            }
            if (c == 'f') {
                return literal("false", Json(false), out);
            }
            if (c == 'n') {
                return literal("null", Json(), out);
            }
            if (c == '-' || (c >= '0' && c <= '9')) {
                return parseNumber(out);
            }
            return fail("unexpected character");
        }

        bool literal(const char* word, Json value, Json& out) {
            size_t len = std::char_traits<char>::length(word);
            if (text.compare(pos, len, word) != 0) {
                return fail("invalid literal");
            }
            pos += len;
            out = std::move(value);
            return true;
        }

        bool parseNumber(Json& out) {
            size_t start = pos;
            if (pos < text.size() && text[pos] == '-') {
                ++pos;
            }
            while (pos < text.size() && ((text[pos] >= '0' && text[pos] <= '9') || text[pos] == '.' ||
                                         text[pos] == 'e' || text[pos] == 'E' || text[pos] == '+' ||
                                         text[pos] == '-')) {
                ++pos;
            }
            std::string token = text.substr(start, pos - start);
            if (token.empty() || token == "-") {
                return fail("invalid number");
            }
            char* end = nullptr;
            double v = std::strtod(token.c_str(), &end);
            if (end == nullptr || *end != '\0') {
                return fail("invalid number");
            }
            out = Json(v);
            return true;
        }

        static void appendUtf8(std::string& out, unsigned int cp) {
            if (cp <= 0x7F) {
                out += static_cast<char>(cp);
            } else if (cp <= 0x7FF) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else if (cp <= 0xFFFF) {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | (cp >> 18));
                out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }

        bool parseString(std::string& out) {
            if (pos >= text.size() || text[pos] != '"') {
                return fail("expected string");
            }
            ++pos;
            out.clear();
            while (pos < text.size()) {
                char c = text[pos++];
                if (c == '"') {
                    return true;
                }
                if (c != '\\') {
                    out += c;
                    continue;
                }
                if (pos >= text.size()) {
                    return fail("bad escape");
                }
                char e = text[pos++];
                switch (e) {
                    case '"':
                        out += '"';
                        break;
                    case '\\':
                        out += '\\';
                        break;
                    case '/':
                        out += '/';
                        break;
                    case 'b':
                        out += '\b';
                        break;
                    case 'f':
                        out += '\f';
                        break;
                    case 'n':
                        out += '\n';
                        break;
                    case 'r':
                        out += '\r';
                        break;
                    case 't':
                        out += '\t';
                        break;
                    case 'u': {
                        if (pos + 4 > text.size()) {
                            return fail("bad unicode escape");
                        }
                        unsigned int cp = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = text[pos++];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') {
                                cp |= static_cast<unsigned int>(h - '0');
                            } else if (h >= 'a' && h <= 'f') {
                                cp |= static_cast<unsigned int>(h - 'a' + 10);
                            } else if (h >= 'A' && h <= 'F') {
                                cp |= static_cast<unsigned int>(h - 'A' + 10);
                            } else {
                                return fail("bad unicode escape");
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        return fail("bad escape");
                }
            }
            return fail("unterminated string");
        }

        bool parseArray(Json& out) {
            ++pos; // [
            out = Json::array();
            skipWs();
            if (pos < text.size() && text[pos] == ']') {
                ++pos;
                return true;
            }
            while (true) {
                Json item;
                if (!parseValue(item)) {
                    return false;
                }
                out.push(std::move(item));
                skipWs();
                if (pos >= text.size()) {
                    return fail("unterminated array");
                }
                char c = text[pos++];
                if (c == ']') {
                    return true;
                }
                if (c != ',') {
                    return fail("expected , or ]");
                }
            }
        }

        bool parseObject(Json& out) {
            ++pos; // {
            out = Json::object();
            skipWs();
            if (pos < text.size() && text[pos] == '}') {
                ++pos;
                return true;
            }
            while (true) {
                skipWs();
                std::string key;
                if (!parseString(key)) {
                    return false;
                }
                skipWs();
                if (pos >= text.size() || text[pos] != ':') {
                    return fail("expected :");
                }
                ++pos;
                Json value;
                if (!parseValue(value)) {
                    return false;
                }
                out[key] = std::move(value);
                skipWs();
                if (pos >= text.size()) {
                    return fail("unterminated object");
                }
                char c = text[pos++];
                if (c == '}') {
                    return true;
                }
                if (c != ',') {
                    return fail("expected , or }");
                }
            }
        }
    };

    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Json> array_;
    std::vector<std::pair<std::string, Json>> object_;
};

} // namespace alkuone
