#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace JsonMini
{
    enum class Type
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    struct Value
    {
        Type type = Type::Null;
        bool boolVal = false;
        double numVal = 0.0;
        int64_t intVal = 0;
        std::string strVal;
        std::vector<Value> arrVal;
        std::map<std::string, Value> objVal;

        static Value Null() { return Value{}; }
        static Value Bool(bool b) { Value v; v.type = Type::Bool; v.boolVal = b; return v; }
        static Value Int(int64_t i) { Value v; v.type = Type::Number; v.intVal = i; v.numVal = static_cast<double>(i); return v; }
        static Value Num(double d) { Value v; v.type = Type::Number; v.numVal = d; v.intVal = static_cast<int64_t>(d); return v; }
        static Value Str(std::string s) { Value v; v.type = Type::String; v.strVal = std::move(s); return v; }
        static Value Array(std::vector<Value> a = {}) { Value v; v.type = Type::Array; v.arrVal = std::move(a); return v; }
        static Value Object(std::map<std::string, Value> o = {}) { Value v; v.type = Type::Object; v.objVal = std::move(o); return v; }

        bool IsNull() const { return type == Type::Null; }
        bool IsBool() const { return type == Type::Bool; }
        bool IsNumber() const { return type == Type::Number; }
        bool IsString() const { return type == Type::String; }
        bool IsArray() const { return type == Type::Array; }
        bool IsObject() const { return type == Type::Object; }

        bool Has(const std::string& key) const
        {
            return type == Type::Object && objVal.find(key) != objVal.end();
        }

        const Value& Get(const std::string& key) const
        {
            static const Value kNull;
            if (type != Type::Object)
                return kNull;
            auto it = objVal.find(key);
            return it != objVal.end() ? it->second : kNull;
        }

        std::string AsString(const std::string& def = "") const
        {
            if (type == Type::String)
                return strVal;
            if (type == Type::Number)
                return std::to_string(intVal);
            if (type == Type::Bool)
                return boolVal ? "true" : "false";
            return def;
        }

        int64_t AsInt(int64_t def = 0) const
        {
            if (type == Type::Number)
                return intVal;
            if (type == Type::String)
                return std::strtoll(strVal.c_str(), nullptr, 10);
            if (type == Type::Bool)
                return boolVal ? 1 : 0;
            return def;
        }

        double AsDouble(double def = 0.0) const
        {
            if (type == Type::Number)
                return numVal;
            if (type == Type::String)
                return std::strtod(strVal.c_str(), nullptr);
            return def;
        }
    };

    inline std::string EscapeString(const std::string& s)
    {
        std::string out;
        out.reserve(s.size() + 2);
        out.push_back('"');
        for (unsigned char c : s)
        {
            switch (c)
            {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                }
                else
                {
                    out.push_back(static_cast<char>(c));
                }
            }
        }
        out.push_back('"');
        return out;
    }

    inline std::string Dump(const Value& v)
    {
        switch (v.type)
        {
        case Type::Null: return "null";
        case Type::Bool: return v.boolVal ? "true" : "false";
        case Type::Number:
            if (static_cast<double>(v.intVal) == v.numVal)
                return std::to_string(v.intVal);
            else
            {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.15g", v.numVal);
                return buf;
            }
        case Type::String: return EscapeString(v.strVal);
        case Type::Array:
        {
            std::string out = "[";
            for (size_t i = 0; i < v.arrVal.size(); ++i)
            {
                if (i > 0) out.push_back(',');
                out += Dump(v.arrVal[i]);
            }
            out.push_back(']');
            return out;
        }
        case Type::Object:
        {
            std::string out = "{";
            bool first = true;
            for (const auto& [k, val] : v.objVal)
            {
                if (!first) out.push_back(',');
                first = false;
                out += EscapeString(k);
                out.push_back(':');
                out += Dump(val);
            }
            out.push_back('}');
            return out;
        }
        }
        return "null";
    }

    class Parser
    {
    public:
        explicit Parser(const std::string& input) : src_(input), pos_(0) {}

        bool Parse(Value& out)
        {
            SkipWs();
            if (!ParseValue(out))
                return false;
            SkipWs();
            return true;
        }

    private:
        const std::string& src_;
        size_t pos_;

        void SkipWs()
        {
            while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_])))
                ++pos_;
        }

        bool ParseValue(Value& out)
        {
            SkipWs();
            if (pos_ >= src_.size())
                return false;
            char c = src_[pos_];
            if (c == '{') return ParseObject(out);
            if (c == '[') return ParseArray(out);
            if (c == '"') { out.type = Type::String; return ParseString(out.strVal); }
            if (c == 't' && src_.compare(pos_, 4, "true") == 0) { pos_ += 4; out = Value::Bool(true); return true; }
            if (c == 'f' && src_.compare(pos_, 5, "false") == 0) { pos_ += 5; out = Value::Bool(false); return true; }
            if (c == 'n' && src_.compare(pos_, 4, "null") == 0) { pos_ += 4; out = Value::Null(); return true; }
            if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return ParseNumber(out);
            return false;
        }

        bool ParseString(std::string& out)
        {
            out.clear();
            if (pos_ >= src_.size() || src_[pos_] != '"')
                return false;
            ++pos_;
            while (pos_ < src_.size())
            {
                char c = src_[pos_++];
                if (c == '"')
                    return true;
                if (c == '\\')
                {
                    if (pos_ >= src_.size()) return false;
                    char e = src_[pos_++];
                    switch (e)
                    {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u':
                    {
                        if (pos_ + 4 > src_.size()) return false;
                        unsigned int cp = static_cast<unsigned int>(std::strtoul(src_.substr(pos_, 4).c_str(), nullptr, 16));
                        pos_ += 4;
                        if (cp < 0x80)
                        {
                            out.push_back(static_cast<char>(cp));
                        }
                        else if (cp < 0x800)
                        {
                            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        else
                        {
                            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default: out.push_back(e); break;
                    }
                }
                else
                {
                    out.push_back(c);
                }
            }
            return false;
        }

        bool ParseNumber(Value& out)
        {
            size_t start = pos_;
            if (src_[pos_] == '-') ++pos_;
            bool isFloat = false;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
            if (pos_ < src_.size() && src_[pos_] == '.')
            {
                isFloat = true;
                ++pos_;
                while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
            }
            if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E'))
            {
                isFloat = true;
                ++pos_;
                if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
                while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
            }
            std::string tok = src_.substr(start, pos_ - start);
            out.type = Type::Number;
            if (isFloat)
            {
                out.numVal = std::strtod(tok.c_str(), nullptr);
                out.intVal = static_cast<int64_t>(out.numVal);
            }
            else
            {
                out.intVal = std::strtoll(tok.c_str(), nullptr, 10);
                out.numVal = static_cast<double>(out.intVal);
            }
            return true;
        }

        bool ParseArray(Value& out)
        {
            out = Value::Array();
            ++pos_; // '['
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ']')
            {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size())
            {
                Value elem;
                if (!ParseValue(elem)) return false;
                out.arrVal.push_back(std::move(elem));
                SkipWs();
                if (pos_ >= src_.size()) return false;
                if (src_[pos_] == ']') { ++pos_; return true; }
                if (src_[pos_] != ',') return false;
                ++pos_;
            }
            return false;
        }

        bool ParseObject(Value& out)
        {
            out = Value::Object();
            ++pos_; // '{'
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == '}')
            {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size())
            {
                SkipWs();
                std::string key;
                if (!ParseString(key)) return false;
                SkipWs();
                if (pos_ >= src_.size() || src_[pos_] != ':') return false;
                ++pos_;
                Value val;
                if (!ParseValue(val)) return false;
                out.objVal[std::move(key)] = std::move(val);
                SkipWs();
                if (pos_ >= src_.size()) return false;
                if (src_[pos_] == '}') { ++pos_; return true; }
                if (src_[pos_] != ',') return false;
                ++pos_;
            }
            return false;
        }
    };

    inline bool Parse(const std::string& input, Value& out)
    {
        Parser p(input);
        return p.Parse(out);
    }
}
