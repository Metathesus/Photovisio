#include "UpdateCheck.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace UpdateCheck {

namespace {

/// Just enough JSON for GitHub's answer: objects, arrays, strings, numbers, true/false/null.
struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool boolean = false;
    std::string text;  // String, and Number as written
    std::vector<Value> items;
    std::map<std::string, Value> fields;

    const Value* field(const char* name) const {
        if (type != Object) return nullptr;
        auto it = fields.find(name);
        return it == fields.end() ? nullptr : &it->second;
    }
    std::string string(const char* name) const {
        const Value* v = field(name);
        return v && v->type == String ? v->text : std::string();
    }
};

class Parser {
public:
    explicit Parser(const std::string& text) : s_(text) {}

    bool parse(Value& out) {
        if (!value(out, 0)) return false;
        space();
        return i_ == s_.size();
    }

private:
    const std::string& s_;
    size_t i_ = 0;

    void space() {
        while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    bool literal(const char* word) {
        size_t n = std::char_traits<char>::length(word);
        if (s_.compare(i_, n, word) != 0) return false;
        i_ += n;
        return true;
    }
    static void utf8(std::string& out, unsigned code) {
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    bool string(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        ++i_;
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return true;
            if (c != '\x5c') {
                out += c;
                continue;
            }
            if (i_ >= s_.size()) return false;
            char e = s_[i_++];
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                if (i_ + 4 > s_.size()) return false;
                unsigned code = static_cast<unsigned>(std::strtoul(s_.substr(i_, 4).c_str(), nullptr, 16));
                i_ += 4;
                utf8(out, code);  // surrogate pairs come out as two marks: fine for names and messages
                break;
            }
            default: out += e; break;  // \" \\ \/
            }
        }
        return false;
    }
    bool value(Value& out, int depth) {
        if (depth > 64) return false;
        space();
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '{') {
            ++i_;
            out.type = Value::Object;
            space();
            if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
            while (true) {
                space();
                std::string name;
                if (!string(name)) return false;
                space();
                if (i_ >= s_.size() || s_[i_++] != ':') return false;
                Value item;
                if (!value(item, depth + 1)) return false;
                out.fields[name] = std::move(item);
                space();
                if (i_ >= s_.size()) return false;
                if (s_[i_] == ',') { ++i_; continue; }
                if (s_[i_] == '}') { ++i_; return true; }
                return false;
            }
        }
        if (c == '[') {
            ++i_;
            out.type = Value::Array;
            space();
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
            while (true) {
                Value item;
                if (!value(item, depth + 1)) return false;
                out.items.push_back(std::move(item));
                space();
                if (i_ >= s_.size()) return false;
                if (s_[i_] == ',') { ++i_; continue; }
                if (s_[i_] == ']') { ++i_; return true; }
                return false;
            }
        }
        if (c == '"') {
            out.type = Value::String;
            return string(out.text);
        }
        if (literal("true")) { out.type = Value::Bool; out.boolean = true; return true; }
        if (literal("false")) { out.type = Value::Bool; return true; }
        if (literal("null")) { out.type = Value::Null; return true; }
        size_t start = i_;
        while (i_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[i_])) || std::strchr("+-.eE", s_[i_]))) ++i_;
        if (start == i_) return false;
        out.type = Value::Number;
        out.text = s_.substr(start, i_ - start);
        return true;
    }
};

bool isHex64(const std::string& text) {
    if (text.size() != 64) return false;
    for (char c : text) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

}  // namespace

std::optional<std::array<int, 3>> parseVersion(const std::string& tag) {
    size_t i = !tag.empty() && (tag[0] == 'v' || tag[0] == 'V') ? 1 : 0;
    std::array<int, 3> parts{};
    for (int part = 0; part < 3; ++part) {
        if (i >= tag.size() || !std::isdigit(static_cast<unsigned char>(tag[i]))) return std::nullopt;
        long value = 0;
        while (i < tag.size() && std::isdigit(static_cast<unsigned char>(tag[i]))) {
            value = value * 10 + (tag[i++] - '0');
            if (value > 1000000) return std::nullopt;
        }
        parts[part] = static_cast<int>(value);
        if (part < 2) {
            if (i >= tag.size() || tag[i] != '.') return std::nullopt;
            ++i;
        }
    }
    if (i != tag.size()) return std::nullopt;
    return parts;
}

std::string windowsAsset(const std::string& tag) { return "Glance-win-" + tag + ".zip"; }

Result pick(const std::string& json, const std::string& current, std::string (*assetFor)(const std::string&)) {
    Result result;
    Value root;
    if (!Parser(json).parse(root)) {
        result.message = "GitHub's answer couldn't be read.";
        return result;
    }
    if (root.type == Value::Object) {
        const std::string message = root.string("message");
        result.message = "GitHub said: " + (message.empty() ? std::string("(no message)") : message);
        return result;
    }
    if (root.type != Value::Array) {
        result.message = "GitHub's answer couldn't be read.";
        return result;
    }
    const auto running = parseVersion(current);
    if (!running) {
        result.message = "This build's version (" + current + ") isn't one Glance can compare.";
        return result;
    }
    std::optional<std::array<int, 3>> best;
    for (const Value& release : root.items) {
        if (release.type != Value::Object) continue;
        if (const Value* draft = release.field("draft"); draft && draft->type == Value::Bool && draft->boolean) continue;
        const std::string tag = release.string("tag_name");
        const auto version = parseVersion(tag);
        if (!version || *version <= *running || (best && *version <= *best)) continue;
        const Value* assets = release.field("assets");
        if (!assets || assets->type != Value::Array) continue;
        const std::string wanted = assetFor(tag);
        for (const Value& asset : assets->items) {
            if (asset.string("name") != wanted) continue;
            std::string digest = asset.string("digest");
            const std::string url = asset.string("browser_download_url");
            if (digest.rfind("sha256:", 0) != 0 || url.empty()) break;  // no digest: never installed
            digest = digest.substr(7);
            for (char& c : digest) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!isHex64(digest)) break;
            best = version;
            result.kind = Result::Available;
            result.tag = tag;
            result.url = url;
            result.sha256 = digest;
            break;
        }
    }
    if (!best) {
        result.kind = Result::Newest;
        result.tag = "v" + current.substr(current[0] == 'v' ? 1 : 0);
    }
    return result;
}

}  // namespace UpdateCheck
