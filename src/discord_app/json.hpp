// Lightweight, zero-dependency RFC-8259 JSON parser & serializer for native C++ Discord client.
#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

namespace discord {

class Json {
public:
    using Object = std::map<std::string, Json>;
    using Array = std::vector<Json>;

    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    Json() : type_(Type::Null) {}
    Json(std::nullptr_t) : type_(Type::Null) {}
    Json(bool b) : type_(Type::Bool), b_(b) {}
    Json(int v) : type_(Type::Int), i_(v) {}
    Json(int64_t v) : type_(Type::Int), i_(v) {}
    Json(double v) : type_(Type::Double), d_(v) {}
    Json(const char* s) : type_(Type::String), s_(s ? s : "") {}
    Json(std::string s) : type_(Type::String), s_(std::move(s)) {}
    Json(Array a) : type_(Type::Array), a_(std::move(a)) {}
    Json(Object o) : type_(Type::Object), o_(std::move(o)) {}

    static Json MakeObject() { return Json(Object{}); }
    static Json MakeArray() { return Json(Array{}); }

    Type GetType() const { return type_; }
    bool IsNull() const { return type_ == Type::Null; }
    bool IsBool() const { return type_ == Type::Bool; }
    bool IsInt() const { return type_ == Type::Int; }
    bool IsNumber() const { return type_ == Type::Int || type_ == Type::Double; }
    bool IsString() const { return type_ == Type::String; }
    bool IsArray() const { return type_ == Type::Array; }
    bool IsObject() const { return type_ == Type::Object; }

    bool AsBool(bool def = false) const { return type_ == Type::Bool ? b_ : def; }
    int64_t AsInt(int64_t def = 0) const {
        if (type_ == Type::Int) return i_;
        if (type_ == Type::Double) return static_cast<int64_t>(d_);
        return def;
    }
    double AsDouble(double def = 0.0) const {
        if (type_ == Type::Double) return d_;
        if (type_ == Type::Int) return static_cast<double>(i_);
        return def;
    }
    const std::string& AsString() const {
        static const std::string empty;
        return type_ == Type::String ? s_ : empty;
    }
    std::string AsStringOr(const std::string& def) const {
        return type_ == Type::String ? s_ : def;
    }
    const Array& AsArray() const {
        static const Array empty;
        return type_ == Type::Array ? a_ : empty;
    }
    Array& AsArrayMut() {
        if (type_ != Type::Array) { type_ = Type::Array; a_.clear(); }
        return a_;
    }
    const Object& AsObject() const {
        static const Object empty;
        return type_ == Type::Object ? o_ : empty;
    }
    Object& AsObjectMut() {
        if (type_ != Type::Object) { type_ = Type::Object; o_.clear(); }
        return o_;
    }

    bool Has(const std::string& key) const {
        return type_ == Type::Object && o_.find(key) != o_.end();
    }

    const Json& operator[](const std::string& key) const {
        static const Json null_val;
        if (type_ != Type::Object) return null_val;
        auto it = o_.find(key);
        return it != o_.end() ? it->second : null_val;
    }

    Json& operator[](const std::string& key) {
        if (type_ != Type::Object) { type_ = Type::Object; o_.clear(); }
        return o_[key];
    }

    void Push(Json v) {
        AsArrayMut().push_back(std::move(v));
    }

    std::string Dump() const {
        std::string out;
        DumpTo(out);
        return out;
    }

    static bool Parse(const std::string& text, Json& out) {
        size_t pos = 0;
        SkipWs(text, pos);
        if (!ParseValue(text, pos, out, 0)) return false;
        SkipWs(text, pos);
        return true;
    }

    static Json ParseOrNull(const std::string& text) {
        Json j;
        if (Parse(text, j)) return j;
        return Json{};
    }

private:
    Type type_ = Type::Null;
    bool b_ = false;
    int64_t i_ = 0;
    double d_ = 0.0;
    std::string s_;
    Array a_;
    Object o_;

    static void EscapeString(const std::string& s, std::string& out) {
        out.push_back('"');
        for (unsigned char c : s) {
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
            }
        }
        out.push_back('"');
    }

    void DumpTo(std::string& out) const {
        switch (type_) {
            case Type::Null: out += "null"; break;
            case Type::Bool: out += (b_ ? "true" : "false"); break;
            case Type::Int: out += std::to_string(i_); break;
            case Type::Double: {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.15g", d_);
                out += buf;
                break;
            }
            case Type::String: EscapeString(s_, out); break;
            case Type::Array:
                out.push_back('[');
                for (size_t i = 0; i < a_.size(); ++i) {
                    if (i > 0) out.push_back(',');
                    a_[i].DumpTo(out);
                }
                out.push_back(']');
                break;
            case Type::Object: {
                out.push_back('{');
                bool first = true;
                for (const auto& kv : o_) {
                    if (!first) out.push_back(',');
                    first = false;
                    EscapeString(kv.first, out);
                    out.push_back(':');
                    kv.second.DumpTo(out);
                }
                out.push_back('}');
                break;
            }
        }
    }

    static void SkipWs(const std::string& s, size_t& pos) {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
            ++pos;
        }
    }

    static void AppendUtf8(uint32_t cp, std::string& out) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    static bool ParseHex4(const std::string& s, size_t& pos, uint32_t& val) {
        if (pos + 4 > s.size()) return false;
        val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[pos++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= (c - '0');
            else if (c >= 'a' && c <= 'f') val |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= (c - 'A' + 10);
            else return false;
        }
        return true;
    }

    static bool ParseString(const std::string& s, size_t& pos, std::string& out) {
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos >= s.size()) return false;
                char e = s[pos++];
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
                        uint32_t cp = 0;
                        if (!ParseHex4(s, pos, cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                            pos += 2;
                            uint32_t lo = 0;
                            if (ParseHex4(s, pos, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                            }
                        }
                        AppendUtf8(cp, out);
                        break;
                    }
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    static bool ParseValue(const std::string& s, size_t& pos, Json& out, int depth) {
        if (depth > 64) return false;
        SkipWs(s, pos);
        if (pos >= s.size()) return false;
        char c = s[pos];
        if (c == 'n' && s.compare(pos, 4, "null") == 0) {
            pos += 4; out = Json(nullptr); return true;
        }
        if (c == 't' && s.compare(pos, 4, "true") == 0) {
            pos += 4; out = Json(true); return true;
        }
        if (c == 'f' && s.compare(pos, 5, "false") == 0) {
            pos += 5; out = Json(false); return true;
        }
        if (c == '"') {
            std::string str;
            if (!ParseString(s, pos, str)) return false;
            out = Json(std::move(str));
            return true;
        }
        if (c == '[') {
            ++pos;
            Array arr;
            SkipWs(s, pos);
            if (pos < s.size() && s[pos] == ']') { ++pos; out = Json(std::move(arr)); return true; }
            while (pos < s.size()) {
                Json elem;
                if (!ParseValue(s, pos, elem, depth + 1)) return false;
                arr.push_back(std::move(elem));
                SkipWs(s, pos);
                if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                if (pos < s.size() && s[pos] == ']') { ++pos; out = Json(std::move(arr)); return true; }
                return false;
            }
            return false;
        }
        if (c == '{') {
            ++pos;
            Object obj;
            SkipWs(s, pos);
            if (pos < s.size() && s[pos] == '}') { ++pos; out = Json(std::move(obj)); return true; }
            while (pos < s.size()) {
                SkipWs(s, pos);
                std::string key;
                if (!ParseString(s, pos, key)) return false;
                SkipWs(s, pos);
                if (pos >= s.size() || s[pos] != ':') return false;
                ++pos;
                Json val;
                if (!ParseValue(s, pos, val, depth + 1)) return false;
                obj.emplace(std::move(key), std::move(val));
                SkipWs(s, pos);
                if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                if (pos < s.size() && s[pos] == '}') { ++pos; out = Json(std::move(obj)); return true; }
                return false;
            }
            return false;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            size_t start = pos;
            if (s[pos] == '-') ++pos;
            bool is_float = false;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
            if (pos < s.size() && s[pos] == '.') {
                is_float = true;
                ++pos;
                while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
            }
            if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
                is_float = true;
                ++pos;
                if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
                while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
            }
            std::string num_str = s.substr(start, pos - start);
            if (is_float) {
                out = Json(std::strtod(num_str.c_str(), nullptr));
            } else {
                out = Json(static_cast<int64_t>(std::strtoll(num_str.c_str(), nullptr, 10)));
            }
            return true;
        }
        return false;
    }
};

} // namespace discord
