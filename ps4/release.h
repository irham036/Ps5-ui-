// Reading GitHub's "latest release" answer. No console headers: it also builds on a PC.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string>

static void addUtf8(std::string &out, uint32_t c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) out += (char)(0xc0 | c >> 6), out += (char)(0x80 | (c & 63));
    else if (c < 0x10000) out += (char)(0xe0 | c >> 12), out += (char)(0x80 | (c >> 6 & 63)), out += (char)(0x80 | (c & 63));
    else out += (char)(0xf0 | c >> 18), out += (char)(0x80 | (c >> 12 & 63)), out += (char)(0x80 | (c >> 6 & 63)), out += (char)(0x80 | (c & 63));
}
// the string after "key": found at or after "from", unescaped; empty for null or missing
static std::string jsonString(const std::string &json, const char *key, size_t from = 0, size_t *at = 0) {
    const std::string mark = std::string("\"") + key + "\"";
    size_t p = json.find(mark, from);
    if (at) *at = p;
    if (p == std::string::npos) return "";
    p = json.find_first_not_of(" \t\r\n:", p + mark.size());
    if (p == std::string::npos || json[p] != '"') return "";
    auto hex = [&](size_t i) { return i + 4 <= json.size() ? (uint32_t)strtoul(json.substr(i, 4).c_str(), 0, 16) : 0u; };
    std::string out;
    for (p++; p < json.size() && json[p] != '"'; p++) {
        if (json[p] != '\\' || p + 1 >= json.size()) { out += json[p]; continue; }
        char e = json[++p];
        if (e == 'n') out += '\n';
        else if (e == 't') out += ' ';
        else if (e == 'u') {
            uint32_t c = hex(p + 1);
            p += 4;
            if (c >= 0xd800 && c < 0xdc00 && p + 2 < json.size() && json[p + 1] == '\\' && json[p + 2] == 'u')
                c = 0x10000 + ((c - 0xd800) << 10) + (hex(p + 3) - 0xdc00), p += 6;
            if (c) addUtf8(out, c);
        } else if (e != 'r' && e != 'b' && e != 'f') out += e;
    }
    return out;
}
// the .pkg attached to the release and the SHA-256 GitHub reports for it
static bool pkgAsset(const std::string &json, std::string &url, std::string &sha) {
    size_t from = 0, at = 0;
    for (;;) {
        std::string link = jsonString(json, "browser_download_url", from, &at);
        if (at == std::string::npos) return false;
        if (link.size() > 4 && !link.compare(link.size() - 4, 4, ".pkg") && !link.compare(0, 8, "https://")) {
            url = link, sha = "";
            size_t d = json.rfind("\"digest\"", at); // this asset's digest stands before its link
            if (d != std::string::npos && d >= from) {
                std::string v = jsonString(json, "digest", d);
                if (v.size() == 71 && !v.compare(0, 7, "sha256:")) sha = v.substr(7);
            }
            return true;
        }
        from = at + 1;
    }
}
// Markdown of the release text as plain text: the screen has one font and no formatting
static std::string plainNotes(const std::string &s) {
    std::string out;
    bool start = true; // at the beginning of a line
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (start) {
            size_t j = i;
            while (j < s.size() && s[j] == ' ') j++;
            if (j < s.size() && s[j] == '#') {
                while (j < s.size() && (s[j] == '#' || s[j] == ' ')) j++;
                i = j - 1, start = false;
                continue;
            }
            if (j + 1 < s.size() && (s[j] == '-' || s[j] == '*' || s[j] == '+') && s[j + 1] == ' ') {
                out += "\xe2\x80\xa2 ", i = j + 1, start = false;
                continue;
            }
        }
        start = c == '\n';
        if (c == '`' || (c == '*' && i + 1 < s.size() && s[i + 1] == '*')) { i += c == '*'; continue; }
        if (c == '<' && !s.compare(i, 4, "<!--")) { // hidden comments
            size_t end = s.find("-->", i);
            i = end == std::string::npos ? s.size() : end + 2;
            continue;
        }
        if (c == '[' || (c == '!' && i + 1 < s.size() && s[i + 1] == '[')) { // [text](link) -> text
            size_t open = c == '!' ? i + 1 : i, mid = s.find("](", open), end = mid == std::string::npos ? mid : s.find(')', mid);
            if (end != std::string::npos && s.find('\n', open) > end) {
                out += s.substr(open + 1, mid - open - 1), i = end;
                continue;
            }
        }
        if ((unsigned char)c >= 0xf0) { i += 3; continue; } // emoji are not in the font
        out += c;
    }
    return out;
}
