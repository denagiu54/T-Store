#pragma once
/* Portable input and streaming policies shared by firmware and host tests. */
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <string>

namespace tstore {
constexpr uint32_t BufferBytes = 16384;
constexpr uint64_t MaxFileBytes = 0x7fffffffULL;
constexpr uint32_t MaxTreeBytes = 16 * 1024 * 1024;
constexpr const char* Root = "/apps_data/tstore-bruce/native";

inline bool hexId(const std::string& value, size_t count = 40) {
    if(value.size() != count) return false;
    for(unsigned char c : value) if(!std::isxdigit(c)) return false;
    return true;
}
inline bool path(const std::string& value, bool absolute = false) {
    if(value.empty() || value.size() > 512 || (value.front() == '/') != absolute) return false;
    size_t start = absolute ? 1 : 0;
    while(start < value.size()) {
        size_t end = value.find('/', start);
        if(end == std::string::npos) end = value.size();
        if(end == start || end - start > 100 || value[start] == '.' || value[start] == ' ' ||
           value[end - 1] == '.' || value[end - 1] == ' ') return false;
        for(size_t i = start; i < end; i++) {
            unsigned char c = value[i];
            if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || std::string(" ._-()").find(c) != std::string::npos)) return false;
        }
        start = end + 1;
    }
    return value.back() != '/' && value != "/";
}
inline bool repo(const std::string& value) {
    if(!path(value) || value.size() > 150 || std::count(value.begin(), value.end(), '/') != 1) return false;
    for(unsigned char c : value) if(!std::isalnum(c) && std::string("/._-").find(c) == std::string::npos) return false;
    return true;
}
inline bool destination(const std::string& value) {
    const std::string reserved = "/apps_data/tstore-bruce";
    std::string normalized=value;
    for(char& c:normalized)c=std::tolower(static_cast<unsigned char>(c));
    return path(value, true) && normalized != reserved && normalized.compare(0, reserved.size() + 1, reserved + "/") != 0;
}
inline std::string encode(const std::string& value, bool slash = false) {
    const char* hex = "0123456789ABCDEF";
    std::string out;
    for(unsigned char c : value) {
        if(std::isalnum(c) || std::string("-._~").find(c) != std::string::npos || (slash && c == '/')) out += c;
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

inline bool number(const std::string& text, size_t& pos, uint64_t& out) {
    size_t start = pos; out = 0;
    while(pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        uint64_t digit = text[pos++] - '0';
        if(out > (std::numeric_limits<uint64_t>::max() - digit) / 10) return false;
        out = out * 10 + digit;
    }
    return pos > start;
}
struct Range { uint64_t start = 0, end = 0, total = 0; };
inline bool parseRange(const std::string& text, Range& out) {
    if(text.compare(0, 6, "bytes ")) return false;
    size_t pos = 6;
    if(!number(text, pos, out.start) || pos == text.size() || text[pos++] != '-') return false;
    if(!number(text, pos, out.end) || pos == text.size() || text[pos++] != '/') return false;
    return number(text, pos, out.total) && pos == text.size() && out.start <= out.end && out.end < out.total;
}
inline bool responseRange(int status, uint64_t offset, uint64_t size, int64_t length,
                          const std::string& header, bool& restart) {
    restart = false;
    if(!offset && status == 200) return length < 0 || uint64_t(length) == size;
    if(offset && status == 200) { restart = true; return length < 0 || uint64_t(length) == size; }
    if(status != 206 || !offset) return false;
    Range range;
    return parseRange(header, range) && range.start == offset && range.total == size && range.end == size - 1 &&
           (length < 0 || uint64_t(length) == size - offset);
}
struct Counter {
    uint64_t size, written;
    bool accept(size_t bytes) { if(written > size || bytes > size - written) return false; written += bytes; return true; }
    bool complete() const { return written == size; }
};

class Reader {
public:
    virtual ~Reader() = default;
    virtual int peek() = 0;
    virtual int take() = 0;
};

class Transport {
public:
    virtual ~Transport() = default;
    // Positive: bytes read; zero: orderly EOF; negative: timeout/cancellation/error.
    virtual int read(uint8_t* output, size_t capacity) = 0;
};
inline bool bodyLine(Transport& input, std::string& line, size_t limit = 256) {
    line.clear(); uint8_t c;
    while(line.size() < limit) {
        if(input.read(&c,1)!=1) return false;
        if(c=='\r') {return input.read(&c,1)==1 && c=='\n';}
        if(c<32 || c>126) return false;
        line+=char(c);
    }
    return false;
}
// Decode standard HTTP framing without retaining the response in memory.
// The transport owns its idle deadline and cancellation; the writer owns SD/hash checks.
inline bool copyBody(Transport& input, const std::function<bool(const uint8_t*,size_t)>& write,
                     uint8_t* buffer, size_t capacity, int64_t length, bool chunked, uint64_t limit) {
    uint64_t copied=0;
    auto block=[&](uint64_t bytes) {
        if(bytes>limit-copied) return false;
        while(bytes) {
            size_t wanted=size_t(std::min<uint64_t>(bytes,capacity));
            int n=input.read(buffer,wanted);
            if(n<=0 || size_t(n)>wanted || !write(buffer,size_t(n))) return false;
            bytes-=n;copied+=n;
        }
        return true;
    };
    if(!capacity) return false;
    if(!chunked) {
        if(length>=0) return block(uint64_t(length));
        while(true) {
            int n=input.read(buffer,capacity);
            if(n==0) return true;
            if(n<0 || size_t(n)>capacity || uint64_t(n)>limit-copied || !write(buffer,size_t(n)))return false;
            copied+=n;
        }
    }
    while(true) {
        std::string line;if(!bodyLine(input,line,128))return false;
        size_t end=line.find(';');if(end==std::string::npos)end=line.size();
        if(!end)return false;
        uint64_t bytes=0;
        for(size_t i=0;i<end;i++) {
            unsigned char c=line[i];unsigned digit;
            if(c>='0' && c<='9')digit=c-'0';else if(c>='a' && c<='f')digit=c-'a'+10;
            else if(c>='A' && c<='F')digit=c-'A'+10;else return false;
            if(bytes>(std::numeric_limits<uint64_t>::max()-digit)/16)return false;
            bytes=bytes*16+digit;
        }
        if(!bytes) {
            for(unsigned fields=0;fields<32;fields++) {
                if(!bodyLine(input,line))return false;
                if(line.empty())return true;
                if(line.find(':')==std::string::npos)return false;
            }
            return false;
        }
        if(!block(bytes) || !bodyLine(input,line,2) || !line.empty())return false;
    }
}

/* A bounded streaming JSON reader; retains at most one tree node (8 KiB). */
class TreeReader {
    Reader& in;
    bool ok = true;
    static constexpr size_t ObjectLimit = 8192;
    void white() { while(in.peek() >= 0 && std::isspace(static_cast<unsigned char>(in.peek()))) in.take(); }
    bool expect(char c) { white(); return in.take() == c; }
    bool append(std::string* out, int c, size_t limit) {
        if(c < 0) return false;
        if(out) { if(out->size() == limit) return false; *out += char(c); }
        return true;
    }
    bool string(std::string* out, size_t limit) {
        if(!append(out, in.take(), limit)) return false;
        while(true) {
            int c = in.take();
            if(c < 32 || !append(out, c, limit)) return false;
            if(c == '"') return true;
            if(c == '\\') {
                c = in.take();
                if(c < 0 || std::string("\"\\/bfnrtu").find(char(c)) == std::string::npos || !append(out, c, limit)) return false;
                if(c == 'u') for(int i = 0; i < 4; i++) {
                    c = in.take(); if(c < 0 || !std::isxdigit(c) || !append(out, c, limit)) return false;
                }
            }
        }
    }
    bool value(std::string* out, size_t limit, unsigned depth) {
        if(depth > 16) return false;
        white(); int c = in.peek();
        if(c == '"') return string(out, limit);
        if(c == '[' || c == '{') {
            bool object = c == '{';
            if(!append(out, in.take(), limit)) return false;
            white();
            int close = object ? '}' : ']';
            if(in.peek() == close) return append(out, in.take(), limit);
            while(true) {
                white();
                if(object) {
                    if(in.peek() != '"' || !string(out, limit)) return false;
                    white(); if(in.peek() != ':' || !append(out, in.take(), limit)) return false;
                }
                if(!value(out, limit, depth + 1)) return false;
                white(); c = in.take();
                if(!append(out, c, limit)) return false;
                if(c == close) return true;
                if(c != ',') return false;
            }
        }
        std::string token;
        while((c = in.peek()) >= 0 && c != ',' && c != '}' && c != ']' && !std::isspace(c)) {
            if(token.size() >= 64) return false;
            token += char(in.take());
        }
        if(token.empty()) return false;
        if(token != "true" && token != "false" && token != "null") {
            char* end = nullptr;
            std::strtod(token.c_str(), &end);
            if(!end || *end) return false;
        }
        if(out) { if(out->size() + token.size() > limit) return false; *out += token; }
        return true;
    }
public:
    explicit TreeReader(Reader& reader) : in(reader) {}
    bool parse(const std::function<bool(const std::string&)>& node) {
        bool seen = false, truncated = false;
        if(!expect('{')) return false;
        while(ok) {
            white(); if(in.peek() == '}') { in.take(); break; }
            if(in.peek() != '"') return false;
            std::string key;
            if(!string(&key, 128) || !expect(':')) return false;
            if(key == "\"tree\"") {
                if(seen || !expect('[')) return false;
                seen = true; white();
                if(in.peek() == ']') in.take();
                else while(true) {
                    white(); if(in.peek() != '{') return false;
                    std::string object;
                    if(!value(&object, ObjectLimit, 0) || !node(object)) return false;
                    white(); int c = in.take(); if(c == ']') break; if(c != ',') return false;
                }
            } else if(key == "\"truncated\"") {
                std::string flag;
                if(!value(&flag, 8, 0) || (flag != "true" && flag != "false")) return false;
                truncated = flag == "true";
            } else if(!value(nullptr, 0, 0)) return false;
            white(); int c = in.take(); if(c == '}') break; if(c != ',') return false;
            white(); if(in.peek() == '}') return false;
        }
        white(); return seen && !truncated && in.peek() < 0;
    }
};
} // namespace tstore
