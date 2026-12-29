// The shape on the stock PS4 menu: the icon files of installed titles are rewritten there.
// Every original is copied to ICON_BACKUP first and "restore" puts it back. A rewritten file
// carries a mark, so it is never mistaken for an original (and never backed up over one).
// Included by games.h, after stb_image.h and spawn().
#pragma once
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <atomic>
#include "shapes.h"
#ifndef ICON_BACKUP
#define ICON_BACKUP "/user/data/orbita/icons"
#define ICON_META "/user/appmeta/"
#endif

namespace iconfiles {
typedef std::vector<uint8_t> Bytes;

static std::string backupDir(const std::string &meta) { // one folder per title, external ones apart
    const std::string id = meta.substr(meta.find_last_of('/') + 1);
    return std::string(ICON_BACKUP "/") + (meta.find("/external/") != std::string::npos ? "ext-" : "") + id;
}
static Bytes readFile(const std::string &path) {
    Bytes out;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return out;
    uint8_t chunk[16384];
    for (size_t n; out.size() < (16u << 20) && (n = fread(chunk, 1, sizeof(chunk), f)) > 0;) out.insert(out.end(), chunk, chunk + n);
    if (ferror(f)) out.clear();
    fclose(f);
    return out;
}
static bool writeFile(const std::string &path, const Bytes &data) { // aside, then replace
    const std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    ok = fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
    return ok;
}
static bool isDds(const std::string &name) { return name.size() > 4 && !name.compare(name.size() - 4, 4, ".dds"); }
static bool marked(const std::string &path) { // was this file written by us?
    uint8_t head[64] = {0};
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    const size_t n = fread(head, 1, sizeof(head), f);
    fclose(f);
    if (n < 64) return false;
    return !memcmp(head, "DDS ", 4) ? !memcmp(head + 32, "orBt", 4) : !memcmp(head + 37, "orBt", 4);
}
// where the untouched icon of a title is; Orbita draws its own shapes over that one
static std::string original(const std::string &meta) {
    const std::string now = meta + "/icon0.png";
    if (!marked(now)) return now;
    const std::string kept = backupDir(meta) + "/icon0.png";
    return access(kept.c_str(), F_OK) == 0 ? kept : now;
}
// icon0.png, icon0_08.png, icon0.dds ...
static std::vector<std::string> iconNames(const std::string &dir) {
    std::vector<std::string> out;
    DIR *d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.compare(0, 5, "icon0") || name.size() < 9) continue;
        if (isDds(name) || !name.compare(name.size() - 4, 4, ".png")) out.push_back(name);
    }
    closedir(d);
    return out;
}

// ---- pictures ----
struct Picture { int w = 0, h = 0; Bytes rgba; };
static Picture load(const std::string &path) {
    Picture p;
    int c = 0;
    unsigned char *s = stbi_load(path.c_str(), &p.w, &p.h, &c, 4);
    if (s) p.rgba.assign(s, s + (size_t)p.w * p.h * 4);
    else p.w = p.h = 0;
    stbi_image_free(s);
    return p;
}
static Picture shaped(const Picture &src, const shapes::Stamp &s) {
    Picture out;
    out.w = out.h = s.n, out.rgba.assign((size_t)s.n * s.n * 4, 0);
    for (int j = 0; j < s.n; j++)
        for (int i = 0; i < s.n; i++) {
            const size_t at = (size_t)j * s.n + i;
            if (!s.cover[at]) continue;
            float u = (i + .5f - s.x) / s.side * src.w - .5f, v = (j + .5f - s.y) / s.side * src.h - .5f;
            u = u < 0 ? 0 : u > src.w - 1 ? src.w - 1 : u, v = v < 0 ? 0 : v > src.h - 1 ? src.h - 1 : v;
            const int x = (int)u, y = (int)v, x1 = x + 1 < src.w ? x + 1 : x, y1 = y + 1 < src.h ? y + 1 : y;
            const float fx = u - x, fy = v - y;
            float c[4];
            for (int k = 0; k < 4; k++)
                c[k] = (src.rgba[((size_t)y * src.w + x) * 4 + k] * (1 - fx) + src.rgba[((size_t)y * src.w + x1) * 4 + k] * fx) * (1 - fy) +
                       (src.rgba[((size_t)y1 * src.w + x) * 4 + k] * (1 - fx) + src.rgba[((size_t)y1 * src.w + x1) * 4 + k] * fx) * fy;
            const uint32_t picture = shapes::blend(0x1c2c55, (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | (uint32_t)c[2], c[3] / 255);
            const uint32_t rgb = shapes::blend(s.frame[at], picture, s.art[at] / 255.f);
            uint8_t *o = &out.rgba[at * 4];
            o[0] = rgb >> 16, o[1] = rgb >> 8, o[2] = rgb, o[3] = s.cover[at];
        }
    return out;
}
static Picture halved(const Picture &p) { // the next smaller mip level
    Picture out;
    out.w = p.w > 1 ? p.w / 2 : 1, out.h = p.h > 1 ? p.h / 2 : 1;
    out.rgba.assign((size_t)out.w * out.h * 4, 0);
    for (int j = 0; j < out.h; j++)
        for (int i = 0; i < out.w; i++) {
            int sum[3] = {0}, alpha = 0;
            for (int k = 0; k < 4; k++) {
                const int x = std::min(i * 2 + (k & 1), p.w - 1), y = std::min(j * 2 + (k >> 1), p.h - 1);
                const uint8_t *s = &p.rgba[((size_t)y * p.w + x) * 4];
                for (int c = 0; c < 3; c++) sum[c] += s[c] * s[3];
                alpha += s[3];
            }
            uint8_t *o = &out.rgba[((size_t)j * out.w + i) * 4];
            for (int c = 0; c < 3; c++) o[c] = alpha ? sum[c] / alpha : 0;
            o[3] = alpha / 4;
        }
    return out;
}

// ---- PNG: RGBA with the mark, stored without compression ----
static uint32_t crc(const uint8_t *p, size_t n) {
    uint32_t c = ~0u;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & -(c & 1));
    }
    return ~c;
}
static void be32(Bytes &out, uint32_t v) {
    for (int k = 24; k >= 0; k -= 8) out.push_back(v >> k);
}
static void chunk(Bytes &out, const char *type, const Bytes &data) {
    be32(out, data.size());
    const size_t from = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, crc(&out[from], out.size() - from));
}
static Bytes png(const Picture &p) {
    Bytes out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'}, head, raw, z = {0x78, 0x01};
    be32(head, p.w), be32(head, p.h);
    const uint8_t rest[5] = {8, 6, 0, 0, 0};
    head.insert(head.end(), rest, rest + 5);
    chunk(out, "IHDR", head);
    chunk(out, "orBt", Bytes(1, 1));
    for (int j = 0; j < p.h; j++) {
        raw.push_back(0);
        raw.insert(raw.end(), p.rgba.begin() + (size_t)j * p.w * 4, p.rgba.begin() + (size_t)(j + 1) * p.w * 4);
    }
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) a = (a + v) % 65521, b = (b + a) % 65521;
    for (size_t at = 0; at < raw.size(); at += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        const uint8_t block[5] = {(uint8_t)(at + n == raw.size()), (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)~n, (uint8_t)(~n >> 8)};
        z.insert(z.end(), block, block + 5);
        z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    }
    be32(z, b << 16 | a);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", Bytes());
    return out;
}

// ---- DDS: DXT1 (one bit of transparency) and DXT5, the header of the original is kept ----
static int to565(const int *c) { return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3; }
static void from565(int v, int *c) {
    c[0] = (v >> 11) * 255 / 31, c[1] = (v >> 5 & 63) * 255 / 63, c[2] = (v & 31) * 255 / 31;
}
static void colourBlock(Bytes &out, const uint8_t px[16][4], bool cut) { // cut: transparent pixels allowed
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, holes = 0;
    for (int i = 0; i < 16; i++) {
        if (cut && px[i][3] < 128) { holes++; continue; }
        for (int c = 0; c < 3; c++) lo[c] = std::min(lo[c], (int)px[i][c]), hi[c] = std::max(hi[c], (int)px[i][c]);
    }
    if (holes == 16) lo[0] = lo[1] = lo[2] = 0;
    // which diagonal of the colour box fits: red and blue may fall while green rises
    for (int c = 0; c < 3; c += 2) {
        int together = 0;
        for (int i = 0; i < 16; i++)
            if (!cut || px[i][3] >= 128) together += (px[i][c] * 2 - lo[c] - hi[c]) * (px[i][1] * 2 - lo[1] - hi[1]) / 16;
        if (together < 0) std::swap(lo[c], hi[c]);
    }
    int c0 = to565(hi), c1 = to565(lo);
    if (holes ? c0 > c1 : c0 < c1) std::swap(c0, c1); // the order selects the mode
    int palette[4][3], colours = 4;
    from565(c0, palette[0]), from565(c1, palette[1]);
    if (cut && c0 <= c1) {
        colours = 3;
        for (int c = 0; c < 3; c++) palette[2][c] = (palette[0][c] + palette[1][c]) / 2;
    } else
        for (int c = 0; c < 3; c++)
            palette[2][c] = (2 * palette[0][c] + palette[1][c]) / 3, palette[3][c] = (palette[0][c] + 2 * palette[1][c]) / 3;
    uint32_t bits = 0;
    for (int i = 0; i < 16; i++) {
        int best = 0, least = 1 << 30;
        for (int k = 0; k < colours; k++) {
            int e = 0;
            for (int c = 0; c < 3; c++) e += (px[i][c] - palette[k][c]) * (px[i][c] - palette[k][c]);
            if (e < least) least = e, best = k;
        }
        if (cut && px[i][3] < 128) best = 3;
        bits |= (uint32_t)best << (i * 2);
    }
    out.push_back(c0), out.push_back(c0 >> 8), out.push_back(c1), out.push_back(c1 >> 8);
    for (int k = 0; k < 4; k++) out.push_back(bits >> (k * 8));
}
static void alphaBlock(Bytes &out, const uint8_t px[16][4]) {
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; i++) lo = std::min(lo, (int)px[i][3]), hi = std::max(hi, (int)px[i][3]);
    uint64_t bits = 0;
    for (int i = 0; i < 16 && hi > lo; i++) {
        const int step = ((hi - px[i][3]) * 7 + (hi - lo) / 2) / (hi - lo); // 0 is hi, 7 is lo
        bits |= (uint64_t)(step == 0 ? 0 : step == 7 ? 1 : step + 1) << (i * 3);
    }
    out.push_back(hi), out.push_back(lo);
    for (int k = 0; k < 6; k++) out.push_back(bits >> (k * 8));
}
struct DdsInfo { int w = 0, h = 0, mips = 0, header = 0, format = 0; }; // format 1 or 5
static DdsInfo ddsInfo(const Bytes &d) {
    DdsInfo info;
    if (d.size() < 128 || memcmp(d.data(), "DDS ", 4)) return info;
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= d.size()) memcpy(&v, &d[o], 4); return v; };
    info.h = u32(12), info.w = u32(16), info.mips = u32(28) ? u32(28) : 1, info.header = 128;
    if (!memcmp(&d[84], "DXT1", 4)) info.format = 1;
    else if (!memcmp(&d[84], "DXT5", 4)) info.format = 5;
    else if (!memcmp(&d[84], "DX10", 4)) {
        const uint32_t dxgi = u32(128);
        info.header = 148, info.format = dxgi == 71 || dxgi == 72 ? 1 : dxgi == 77 || dxgi == 78 ? 5 : 0;
    }
    if (info.w < 4 || info.h < 4 || info.w > 2048 || info.h > 2048 || info.mips > 12) info.format = 0;
    return info;
}
static Bytes dds(Picture p, const Bytes &like, const DdsInfo &info) {
    Bytes out(like.begin(), like.begin() + info.header);
    memcpy(&out[32], "orBt", 4);
    for (int level = 0; level < info.mips; level++) {
        for (int y = 0; y < p.h; y += 4)
            for (int x = 0; x < p.w; x += 4) {
                uint8_t px[16][4];
                for (int i = 0; i < 16; i++)
                    memcpy(px[i], &p.rgba[((size_t)std::min(y + i / 4, p.h - 1) * p.w + std::min(x + i % 4, p.w - 1)) * 4], 4);
                if (info.format == 5) alphaBlock(out, px);
                colourBlock(out, px, info.format == 1);
            }
        p = halved(p);
    }
    return out;
}

// ---- one title ----
typedef std::vector<shapes::Stamp> Stamps; // of one shape, one per size
static const shapes::Stamp &stampOf(Stamps &cache, int shape, int n) {
    for (auto &s : cache)
        if (s.n == n) return s;
    cache.push_back(shapes::stamp(shape, n));
    return cache.back();
}
// a whole picture, not a file that is cut short, empty or unreadable
static bool sound(const Bytes &d) {
    if (d.size() >= 128 && !memcmp(d.data(), "DDS ", 4)) return true;
    if (d.size() < 45 || memcmp(d.data(), "\x89PNG", 4)) return false;
    static const char END[] = "IEND";
    return std::search(d.begin() + 33, d.end(), END, END + 4) != d.end();
}
// makes sure an original of meta/name is kept; "" when that is not possible
static std::string keep(const std::string &meta, const std::string &name) {
    const std::string now = meta + "/" + name, dir = backupDir(meta), kept = dir + "/" + name;
    if (marked(now)) return access(kept.c_str(), F_OK) == 0 ? kept : "";
    // an original: the first time, or the game was updated and brought a new one
    mkdir("/user/data/orbita", 0777), mkdir(ICON_BACKUP, 0777), mkdir(dir.c_str(), 0777);
    const Bytes data = readFile(now);
    return sound(data) && writeFile(kept, data) ? kept : ""; // a damaged file never replaces a copy
}
static bool apply(const std::string &meta, int shape, Stamps &cache) {
    const std::vector<std::string> names = iconNames(meta);
    bool ok = !names.empty();
    for (int pass = 0; pass < 2; pass++) // PNG first: a DDS is made from the PNG original
        for (auto &name : names) {
            if (isDds(name) != (pass == 1)) continue;
            const std::string kept = keep(meta, name);
            if (kept.empty()) { ok = false; continue; }
            std::string from = kept;
            Bytes like;
            DdsInfo info;
            if (pass) {
                like = readFile(kept), info = ddsInfo(like);
                if (!info.format || info.w != info.h) { ok = false; continue; } // unknown kind: left alone
                const std::string dir = backupDir(meta) + "/";
                from = dir + name.substr(0, name.size() - 4) + ".png";
                if (access(from.c_str(), F_OK) != 0) from = dir + "icon0.png";
            }
            const Picture src = load(from);
            if (!src.w || (!pass && (src.w != src.h || src.w > 2048))) { ok = false; continue; }
            const Picture out = shaped(src, stampOf(cache, shape, pass ? info.w : src.w));
            ok = writeFile(meta + "/" + name, pass ? dds(out, like, info) : png(out)) && ok;
        }
    return ok;
}
static bool restore(const std::string &meta) {
    const std::string dir = backupDir(meta);
    bool ok = true;
    for (auto &name : iconNames(dir)) {
        const std::string kept = dir + "/" + name, now = meta + "/" + name;
        if (access(now.c_str(), F_OK) != 0) continue; // not there now: keep the copy
        if (marked(now)) {                            // otherwise the system has put a new original there
            const Bytes data = readFile(kept);
            if (data.empty() || !writeFile(now, data)) { ok = false; continue; }
        } else if (!sound(readFile(now))) { // cannot tell what is there: the copy stays
            ok = false;
            continue;
        }
        unlink(kept.c_str());
    }
    rmdir(dir.c_str()); // only when empty
    return ok;
}
// every title that has a kept original, also ones that are no longer listed
static std::vector<std::string> keptTitles() {
    std::vector<std::string> out;
    DIR *d = opendir(ICON_BACKUP);
    if (!d) return out;
    while (dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.size() == 9) out.push_back(ICON_META + name);
        else if (name.size() == 13 && !name.compare(0, 4, "ext-")) out.push_back(ICON_META "external/" + name.substr(4));
    }
    closedir(d);
    return out;
}
// rewriting or restoring takes a while, so it runs beside the screen
struct Job {
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 done
    std::atomic<int> done{0};
    int total = 0, failed = 0, shape = -1; // shape -1: put the originals back
    std::vector<std::string> metas;
    static void *work(void *arg) {
        Job *j = (Job *)arg;
        Stamps cache;
        for (auto &meta : j->metas) {
            if (!(j->shape < 0 ? restore(meta) : apply(meta, j->shape, cache))) j->failed++;
            j->done++;
        }
        j->state = 2;
        return 0;
    }
    void start(int which, const std::vector<std::string> &titles) {
        shape = which, metas = which < 0 ? keptTitles() : titles;
        total = metas.size(), failed = 0, done = 0, state = 1;
        if (!spawn(work, this)) work(this);
    }
};
} // namespace iconfiles
