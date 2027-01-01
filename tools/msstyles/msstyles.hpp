// msstyles.hpp - Windows visual style (.msstyles) and .theme
// parser/renderer, dependency-free C++17.
//
// What is documented / stable:
//   * .msstyles is a PE image; theme data lives in its resource
//     directory under named resource types (IMAGE, STREAM, TEXT,
//     COLOR, SIZE, MARGINS, ...). This parser walks the standard
//     PE resource tree (type -> name/id -> language) exactly as
//     specified for PE files.
//   * .theme is an INI-style text file ([section] key=value).
//   * IMAGE resources in Aero-era styles are usually PNG (older
//     styles use BMP/DIB). Both are decoded here.
//   * 9-slice drawing uses SIZINGMARGINS semantics: corners are
//     copied 1:1, edges stretch along one axis, centre stretches
//     along both.
//
// What is NOT documented and is therefore NOT guessed here:
//   * The exact binary layout of STREAM property records and the
//     class/part/state -> property mapping tables inside a real
//     aero.msstyles. Microsoft does not publish this format.
//     STREAM/COLOR/SIZE/MARGINS payloads are therefore exposed
//     structurally (size, int32 words, printable strings, hex
//     preview) and marked "semantics unknown" instead of being
//     decoded into invented fields. When a TEXT resource holds
//     INI-like definitions they are parsed as text, because that
//     is observable from the bytes themselves.
//   * No Microsoft theme assets are bundled or redistributed;
//     callers supply their own .msstyles/.theme files.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace msstyles {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba; // premultiplied? no: straight alpha
    bool valid() const {
        return width > 0 && height > 0 &&
               rgba.size() == (size_t)width * height * 4;
    }
    uint8_t* px(int x, int y) { return &rgba[((size_t)y * width + x) * 4]; }
    const uint8_t* px(int x, int y) const {
        return &rgba[((size_t)y * width + x) * 4];
    }
};

struct Resource {
    std::string type;       // named type or "#<id>"
    std::string name;       // named entry or "#<id>"
    uint32_t language = 0;
    uint32_t rva = 0;
    std::vector<uint8_t> data;
    std::string detected;   // png / bmp / dib / text-utf16 / text / binary
};

struct ThemeFile {
    // section -> key -> value (order preserved by vector of pairs)
    std::vector<std::pair<std::string,
        std::vector<std::pair<std::string, std::string>>>> sections;
    std::optional<std::string> get(const std::string& section,
                                   const std::string& key) const {
        for (auto& s : sections) if (s.first == section)
            for (auto& kv : s.second) if (kv.first == key) return kv.second;
        return std::nullopt;
    }
};

inline uint16_t rd16(const std::vector<uint8_t>& b, size_t o) {
    return (uint16_t)(b[o] | (b[o + 1] << 8));
}
inline uint32_t rd32(const std::vector<uint8_t>& b, size_t o) {
    return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) |
           ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
}
inline bool range_ok(const std::vector<uint8_t>& b, size_t o, size_t n) {
    return o <= b.size() && n <= b.size() - o;
}
inline std::string utf16_to_utf8(const uint8_t* p, size_t bytes) {
    std::string out;
    for (size_t i = 0; i + 1 < bytes; i += 2) {
        uint32_t c = p[i] | (p[i + 1] << 8);
        if (c >= 0xD800 && c <= 0xDBFF && i + 3 < bytes) {
            uint32_t lo = p[i + 2] | (p[i + 3] << 8);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        if (c >= 0xD800 && c <= 0xDFFF) c = 0xFFFD; // lone surrogate
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 63));
        } else if (c < 0x10000) {
            out += (char)(0xE0 | (c >> 12));
            out += (char)(0x80 | ((c >> 6) & 63));
            out += (char)(0x80 | (c & 63));
        } else {
            out += (char)(0xF0 | (c >> 18));
            out += (char)(0x80 | ((c >> 12) & 63));
            out += (char)(0x80 | ((c >> 6) & 63));
            out += (char)(0x80 | (c & 63));
        }
    }
    return out;
}

// ---- PE resource directory -------------------------------------------
struct PeInfo {
    bool is64 = false;
    uint16_t machine = 0;
    std::vector<Resource> resources;
    std::string error;
};

inline std::string detect_format(const std::vector<uint8_t>& d) {
    static const uint8_t png[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (d.size() >= 8 && !std::memcmp(d.data(), png, 8)) return "png";
    if (d.size() >= 2 && d[0] == 'B' && d[1] == 'M') return "bmp";
    if (d.size() >= 4 && rd32(d, 0) >= 40 && rd32(d, 0) <= 124 &&
        d.size() >= rd32(d, 0)) return "dib";
    if (d.size() >= 4) {
        size_t printable = 0, total = 0;
        for (size_t i = 0; i + 1 < d.size() && i < 4096; i += 2) {
            uint16_t c = d[i] | (d[i + 1] << 8);
            if (!c) break;
            ++total;
            if (c == '\n' || c == '\r' || c == '\t' ||
                (c >= 0x20 && c < 0xFFFE)) ++printable;
        }
        if (total > 8 && printable == total) return "text-utf16";
    }
    if (!d.empty()) {
        size_t printable = 0;
        for (size_t i = 0; i < d.size() && i < 4096; ++i) {
            uint8_t c = d[i];
            if (!c) break;
            if (c == '\n' || c == '\r' || c == '\t' || c >= 0x20) ++printable;
            else return "binary";
        }
        if (printable > 8) return "text";
    }
    return "binary";
}

inline PeInfo parse_pe(const std::vector<uint8_t>& b) {
    PeInfo info;
    if (!range_ok(b, 0, 64) || b[0] != 'M' || b[1] != 'Z') {
        info.error = "not a PE file (missing MZ)"; return info;
    }
    size_t nt = rd32(b, 0x3C);
    if (!range_ok(b, nt, 24) || std::memcmp(&b[nt], "PE\0\0", 4)) {
        info.error = "missing PE signature"; return info;
    }
    info.machine = rd16(b, nt + 4);
    uint16_t sections = rd16(b, nt + 6);
    uint16_t opt_size = rd16(b, nt + 20);
    size_t opt = nt + 24;
    if (!range_ok(b, opt, opt_size) || opt_size < 96) {
        info.error = "truncated optional header"; return info;
    }
    uint16_t magic = rd16(b, opt);
    info.is64 = magic == 0x20B;
    if (!info.is64 && magic != 0x10B) {
        info.error = "unknown optional header magic"; return info;
    }
    size_t dirs = opt + (info.is64 ? 112 : 96);
    size_t rsrc_dir = dirs + 2 * 8; // IMAGE_DIRECTORY_ENTRY_RESOURCE
    if (!range_ok(b, rsrc_dir, 8)) {
        info.error = "no data directories"; return info;
    }
    uint32_t rsrc_rva = rd32(b, rsrc_dir);
    uint32_t rsrc_size = rd32(b, rsrc_dir + 4);
    if (!rsrc_rva || !rsrc_size) {
        info.error = "no resource directory"; return info;
    }
    struct Section { uint32_t vsize, vaddr, raw_size, raw_ptr; };
    std::vector<Section> secs;
    size_t sec_off = opt + opt_size;
    for (uint16_t i = 0; i < sections; ++i) {
        size_t o = sec_off + (size_t)i * 40;
        if (!range_ok(b, o, 40)) break;
        secs.push_back({rd32(b, o + 8), rd32(b, o + 12),
                        rd32(b, o + 16), rd32(b, o + 20)});
    }
    auto rva_to_off = [&](uint32_t rva) -> std::optional<size_t> {
        for (auto& s : secs) {
            uint32_t span = std::max(s.vsize, s.raw_size);
            if (rva >= s.vaddr && rva < s.vaddr + span) {
                size_t off = s.raw_ptr + (rva - s.vaddr);
                if (off < b.size()) return off;
            }
        }
        if (rva < b.size()) return (size_t)rva; // header-mapped
        return std::nullopt;
    };
    auto rsrc_base = rva_to_off(rsrc_rva);
    if (!rsrc_base) { info.error = "resource RVA unmapped"; return info; }
    auto read_name = [&](uint32_t name_field) -> std::string {
        if (!(name_field & 0x80000000u))
            return "#" + std::to_string(name_field & 0xFFFF);
        size_t off = *rsrc_base + (name_field & 0x7FFFFFFF);
        if (!range_ok(b, off, 2)) return "?";
        uint16_t len = rd16(b, off);
        if (!range_ok(b, off + 2, (size_t)len * 2)) return "?";
        return utf16_to_utf8(&b[off + 2], (size_t)len * 2);
    };
    // Recursive walk, depth-capped; offsets are relative to the
    // resource section start per the PE specification.
    std::function<void(size_t, int, std::string, std::string)> walk =
        [&](size_t dir_off, int depth, std::string type, std::string name) {
        if (depth > 3 || !range_ok(b, dir_off, 16)) return;
        uint16_t named = rd16(b, dir_off + 12);
        uint16_t ids = rd16(b, dir_off + 14);
        size_t entries = dir_off + 16;
        for (uint32_t i = 0; i < (uint32_t)named + ids; ++i) {
            size_t e = entries + (size_t)i * 8;
            if (!range_ok(b, e, 8)) return;
            uint32_t name_field = rd32(b, e);
            uint32_t target = rd32(b, e + 4);
            std::string label = read_name(name_field);
            if (target & 0x80000000u) {
                size_t sub = *rsrc_base + (target & 0x7FFFFFFF);
                if (depth == 0) walk(sub, 1, label, name);
                else if (depth == 1) walk(sub, 2, type, label);
                else walk(sub, depth + 1, type, name);
            } else {
                size_t de = *rsrc_base + target;
                if (!range_ok(b, de, 16)) continue;
                Resource r;
                r.type = type; r.name = name;
                r.language = name_field & 0xFFFF;
                r.rva = rd32(b, de);
                uint32_t size = rd32(b, de + 4);
                auto off = rva_to_off(r.rva);
                if (off && range_ok(b, *off, size))
                    r.data.assign(b.begin() + *off,
                                  b.begin() + *off + size);
                r.detected = detect_format(r.data);
                info.resources.push_back(std::move(r));
            }
        }
    };
    walk(*rsrc_base, 0, "", "");
    return info;
}

// ---- .theme / INI text ------------------------------------------------
inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t z = s.find_last_not_of(" \t\r\n");
    return s.substr(a, z - a + 1);
}
inline ThemeFile parse_ini(const std::string& text) {
    ThemeFile out;
    std::string section;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = trim(text.substr(
            pos, nl == std::string::npos ? std::string::npos : nl - pos));
        pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            out.sections.push_back({section, {}});
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        if (out.sections.empty()) out.sections.push_back({section, {}});
        out.sections.back().second.push_back(
            {trim(line.substr(0, eq)), trim(line.substr(eq + 1))});
    }
    return out;
}
inline std::string resource_text(const Resource& r) {
    if (r.detected == "text-utf16")
        return utf16_to_utf8(r.data.data(), r.data.size());
    if (r.detected == "text")
        return std::string(r.data.begin(), r.data.end());
    return "";
}
// Printable UTF-16LE / ASCII strings inside an opaque payload.
// Used for STREAM records: observable strings only, no invented
// field decoding.
inline std::vector<std::string> extract_strings(
        const std::vector<uint8_t>& d, size_t min_len = 4) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i + 1 < d.size(); i += 2) {
        uint16_t c = d[i] | (d[i + 1] << 8);
        if (c >= 0x20 && c < 0xFFFE) cur += utf16_to_utf8(&d[i], 2);
        else {
            if (cur.size() >= min_len) out.push_back(cur);
            cur.clear();
        }
    }
    if (cur.size() >= min_len) out.push_back(cur);
    return out;
}

// ---- image decoding (BMP/DIB + PNG) -----------------------------------
// Minimal DEFLATE (RFC 1951) decoder for PNG IDAT. No zlib.
struct BitReader {
    const uint8_t* p; size_t size, pos = 0; uint32_t bitbuf = 0; int bitcnt = 0;
    int bits(int n) {
        while (bitcnt < n) {
            if (pos >= size) return -1;
            bitbuf |= (uint32_t)p[pos++] << bitcnt; bitcnt += 8;
        }
        int v = (int)(bitbuf & ((1u << n) - 1));
        bitbuf >>= n; bitcnt -= n; return v;
    }
};
struct Huffman {
    // canonical codes, max 15 bits; counts + sorted symbols
    uint16_t counts[16] = {}; std::vector<uint16_t> symbols;
    bool build(const std::vector<uint8_t>& lengths) {
        for (uint8_t l : lengths) { if (l > 15) return false; counts[l]++; }
        counts[0] = 0;
        std::vector<uint16_t> offs(16, 0);
        for (int i = 1; i < 16; ++i) offs[i] = offs[i - 1] + counts[i - 1];
        symbols.assign(lengths.size(), 0);
        for (size_t i = 0; i < lengths.size(); ++i)
            if (lengths[i]) symbols[offs[lengths[i]]++] = (uint16_t)i;
        return true;
    }
    int decode(BitReader& br) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            int bit = br.bits(1); if (bit < 0) return -1;
            code |= bit;
            int count = counts[len];
            if (code - first < count) return symbols[index + code - first];
            index += count; first = (first + count) << 1; code <<= 1;
        }
        return -1;
    }
};
inline bool inflate(const uint8_t* p, size_t size,
                    std::vector<uint8_t>& out) {
    static const int len_base[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,
        27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int len_ext[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,
        3,3,4,4,4,4,5,5,5,5,0};
    static const int dist_base[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,
        129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,
        12289,16385,24577};
    static const int dist_ext[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,
        7,8,8,9,9,10,10,11,11,12,12,13,13};
    BitReader br{p, size};
    for (;;) {
        int final_block = br.bits(1);
        int type = br.bits(2);
        if (final_block < 0 || type < 0 || type == 3) return false;
        if (type == 0) {
            br.bitcnt = 0; br.bitbuf = 0;
            if (br.pos + 4 > size) return false;
            uint32_t len = p[br.pos] | (p[br.pos + 1] << 8);
            br.pos += 4;
            if (br.pos + len > size) return false;
            out.insert(out.end(), p + br.pos, p + br.pos + len);
            br.pos += len;
        } else {
            Huffman lit, dist;
            if (type == 1) {
                std::vector<uint8_t> ll(288), dd(32, 5);
                for (int i = 0; i < 144; ++i) ll[i] = 8;
                for (int i = 144; i < 256; ++i) ll[i] = 9;
                for (int i = 256; i < 280; ++i) ll[i] = 7;
                for (int i = 280; i < 288; ++i) ll[i] = 8;
                if (!lit.build(ll) || !dist.build(dd)) return false;
            } else {
                int hlit = br.bits(5), hdist = br.bits(5), hclen = br.bits(4);
                if (hlit < 0 || hdist < 0 || hclen < 0) return false;
                hlit += 257; hdist += 1; hclen += 4;
                static const int order[19] = {16,17,18,0,8,7,9,6,10,5,11,
                    4,12,3,13,2,14,1,15};
                std::vector<uint8_t> cl(19, 0);
                for (int i = 0; i < hclen; ++i) {
                    int v = br.bits(3); if (v < 0) return false;
                    cl[order[i]] = (uint8_t)v;
                }
                Huffman ch; if (!ch.build(cl)) return false;
                std::vector<uint8_t> lengths;
                while ((int)lengths.size() < hlit + hdist) {
                    int sym = ch.decode(br);
                    if (sym < 0) return false;
                    if (sym < 16) lengths.push_back((uint8_t)sym);
                    else if (sym == 16) {
                        if (lengths.empty()) return false;
                        int rep = 3 + br.bits(2); if (rep < 3) return false;
                        while (rep--) lengths.push_back(lengths.back());
                    } else if (sym == 17) {
                        int rep = 3 + br.bits(3); if (rep < 3) return false;
                        while (rep--) lengths.push_back(0);
                    } else {
                        int rep = 11 + br.bits(7); if (rep < 11) return false;
                        while (rep--) lengths.push_back(0);
                    }
                }
                if ((int)lengths.size() != hlit + hdist) return false;
                if (!lit.build(std::vector<uint8_t>(
                        lengths.begin(), lengths.begin() + hlit)) ||
                    !dist.build(std::vector<uint8_t>(
                        lengths.begin() + hlit, lengths.end())))
                    return false;
            }
            for (;;) {
                int sym = lit.decode(br);
                if (sym < 0) return false;
                if (sym < 256) { out.push_back((uint8_t)sym); continue; }
                if (sym == 256) break;
                sym -= 257;
                if (sym >= 29) return false;
                int len = len_base[sym];
                if (len_ext[sym]) {
                    int e = br.bits(len_ext[sym]); if (e < 0) return false;
                    len += e;
                }
                int dsym = dist.decode(br);
                if (dsym < 0 || dsym >= 30) return false;
                int d = dist_base[dsym];
                if (dist_ext[dsym]) {
                    int e = br.bits(dist_ext[dsym]); if (e < 0) return false;
                    d += e;
                }
                if ((size_t)d > out.size()) return false;
                for (int i = 0; i < len; ++i)
                    out.push_back(out[out.size() - d]);
            }
        }
        if (final_block) return true;
    }
}
inline std::optional<Image> decode_png(const std::vector<uint8_t>& d) {
    if (detect_format(d) != "png") return std::nullopt;
    size_t pos = 8;
    int w = 0, h = 0, depth = 0, color = 0, interlace = 0;
    std::vector<uint8_t> idat, palette, trns;
    while (pos + 12 <= d.size()) {
        uint32_t len = (d[pos] << 24) | (d[pos + 1] << 16) |
                       (d[pos + 2] << 8) | d[pos + 3];
        std::string type((const char*)&d[pos + 4], 4);
        if (pos + 12 + len > d.size()) return std::nullopt;
        const uint8_t* data = &d[pos + 8];
        if (type == "IHDR" && len >= 13) {
            w = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
            h = (data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7];
            depth = data[8]; color = data[9]; interlace = data[12];
        } else if (type == "PLTE") palette.assign(data, data + len);
        else if (type == "tRNS") trns.assign(data, data + len);
        else if (type == "IDAT") idat.insert(idat.end(), data, data + len);
        else if (type == "IEND") break;
        pos += 12 + len;
    }
    // Aero part images are non-interlaced 8-bit; other forms are
    // reported as unsupported instead of being decoded wrongly.
    if (w <= 0 || h <= 0 || depth != 8 || interlace != 0 ||
        idat.size() < 2) return std::nullopt;
    int channels = color == 6 ? 4 : color == 2 ? 3 : color == 4 ? 2 : 1;
    if (color != 6 && color != 2 && color != 4 && color != 0 && color != 3)
        return std::nullopt;
    std::vector<uint8_t> raw;
    if (!inflate(idat.data() + 2, idat.size() - 2, raw))
        return std::nullopt; // skip zlib header; adler not verified
    size_t stride = (size_t)w * channels;
    if (raw.size() < (stride + 1) * (size_t)h) return std::nullopt;
    std::vector<uint8_t> rows(stride * h);
    for (int y = 0; y < h; ++y) {
        const uint8_t* src = &raw[(stride + 1) * y + 1];
        uint8_t* dst = &rows[stride * y];
        int filter = raw[(stride + 1) * y];
        for (size_t x = 0; x < stride; ++x) {
            int a = x >= (size_t)channels ? dst[x - channels] : 0;
            int b = y ? rows[stride * (y - 1) + x] : 0;
            int c = (x >= (size_t)channels && y)
                        ? rows[stride * (y - 1) + x - channels] : 0;
            int pred = 0;
            if (filter == 1) pred = a;
            else if (filter == 2) pred = b;
            else if (filter == 3) pred = (a + b) / 2;
            else if (filter == 4) {
                int p = a + b - c, pa = std::abs(p - a),
                    pb = std::abs(p - b), pc = std::abs(p - c);
                pred = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            } else if (filter != 0) return std::nullopt;
            dst[x] = (uint8_t)(src[x] + pred);
        }
    }
    Image img; img.width = w; img.height = h;
    img.rgba.assign((size_t)w * h * 4, 255);
    for (int i = 0; i < w * h; ++i) {
        const uint8_t* s = &rows[(size_t)i * channels];
        uint8_t* t = &img.rgba[(size_t)i * 4];
        if (color == 6) std::memcpy(t, s, 4);
        else if (color == 2) { std::memcpy(t, s, 3); }
        else if (color == 4) { t[0] = t[1] = t[2] = s[0]; t[3] = s[1]; }
        else if (color == 0) { t[0] = t[1] = t[2] = s[0]; }
        else { // palette
            size_t idx = (size_t)s[0] * 3;
            if (idx + 2 < palette.size()) std::memcpy(t, &palette[idx], 3);
            if (s[0] < trns.size()) t[3] = trns[s[0]];
        }
    }
    return img;
}
inline std::optional<Image> decode_bmp_dib(const std::vector<uint8_t>& d) {
    size_t base = 0;
    if (d.size() >= 14 && d[0] == 'B' && d[1] == 'M') base = 14;
    if (!range_ok(d, base, 40)) return std::nullopt;
    uint32_t header = rd32(d, base);
    if (header < 40) return std::nullopt;
    int w = (int32_t)rd32(d, base + 4);
    int h = (int32_t)rd32(d, base + 8);
    uint16_t bpp = rd16(d, base + 14);
    uint32_t compression = rd32(d, base + 16);
    if (w <= 0 || h == 0 || (bpp != 24 && bpp != 32) || compression != 0)
        return std::nullopt;
    bool top_down = h < 0; h = std::abs(h);
    size_t pixels = base + header;
    if (base == 14) pixels = rd32(d, 10);
    size_t stride = ((size_t)w * bpp + 31) / 32 * 4;
    if (!range_ok(d, pixels, stride * h)) return std::nullopt;
    Image img; img.width = w; img.height = h;
    img.rgba.assign((size_t)w * h * 4, 255);
    for (int y = 0; y < h; ++y) {
        int sy = top_down ? y : h - 1 - y;
        for (int x = 0; x < w; ++x) {
            const uint8_t* s = &d[pixels + stride * sy + x * (bpp / 8)];
            uint8_t* t = img.px(x, y);
            t[0] = s[2]; t[1] = s[1]; t[2] = s[0];
            if (bpp == 32) t[3] = s[3];
        }
    }
    return img;
}
inline std::optional<Image> decode_image(const Resource& r) {
    if (r.detected == "png") return decode_png(r.data);
    if (r.detected == "bmp" || r.detected == "dib")
        return decode_bmp_dib(r.data);
    return std::nullopt;
}

// ---- renderer: 9-slice, alpha composite, blur -------------------------
struct Margins { int left = 0, top = 0, right = 0, bottom = 0; };
// State strip: Aero part images stack states vertically
// (Normal/Hot/Pressed/Disabled...) or horizontally; the caller
// selects the frame explicitly because the frame count/order is
// part metadata, not something to guess from pixels alone.
inline Image slice_frame(const Image& img, int frames, int frame,
                         bool vertical = true) {
    if (frames <= 1) return img;
    Image out;
    if (vertical) {
        out.width = img.width; out.height = img.height / frames;
        out.rgba.assign(img.rgba.begin() +
                            (size_t)frame * out.height * img.width * 4,
                        img.rgba.begin() +
                            (size_t)(frame + 1) * out.height * img.width * 4);
    } else {
        out.width = img.width / frames; out.height = img.height;
        out.rgba.resize((size_t)out.width * out.height * 4);
        for (int y = 0; y < out.height; ++y)
            std::memcpy(out.px(0, y), img.px(frame * out.width, y),
                        (size_t)out.width * 4);
    }
    return out;
}
inline void draw_9slice(Image& dst, const Image& src, int dx, int dy,
                        int dw, int dh, Margins m, int opacity = 255) {
    if (!dst.valid() || !src.valid() || dw <= 0 || dh <= 0) return;
    m.left = std::clamp(m.left, 0, src.width);
    m.right = std::clamp(m.right, 0, src.width - m.left);
    m.top = std::clamp(m.top, 0, src.height);
    m.bottom = std::clamp(m.bottom, 0, src.height - m.top);
    auto map_axis = [](int pos, int dst_len, int src_len, int lo, int hi) {
        int dlo = std::min(lo, dst_len), dhi = std::min(hi, dst_len - dlo);
        if (pos < dlo) return pos;
        if (pos >= dst_len - dhi) return src_len - (dst_len - pos);
        int dmid = dst_len - dlo - dhi, smid = src_len - lo - hi;
        if (dmid <= 0 || smid <= 0) return lo;
        return lo + (pos - dlo) * smid / dmid;
    };
    for (int y = 0; y < dh; ++y) {
        int ty = dy + y; if (ty < 0 || ty >= dst.height) continue;
        int sy = map_axis(y, dh, src.height, m.top, m.bottom);
        for (int x = 0; x < dw; ++x) {
            int tx = dx + x; if (tx < 0 || tx >= dst.width) continue;
            int sx = map_axis(x, dw, src.width, m.left, m.right);
            const uint8_t* s = src.px(sx, sy);
            uint8_t* t = dst.px(tx, ty);
            int a = s[3] * opacity / 255;
            for (int c = 0; c < 3; ++c)
                t[c] = (uint8_t)((s[c] * a + t[c] * (255 - a) + 127) / 255);
            t[3] = (uint8_t)std::min(255, t[3] + a);
        }
    }
}
// Separable box blur, 3 passes ~= Gaussian. Applied to a copy of
// the backdrop before glass compositing (Aero blur-behind).
inline Image blur(const Image& src, int radius) {
    if (!src.valid() || radius <= 0) return src;
    Image cur = src, tmp = src;
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < cur.height; ++y)
            for (int x = 0; x < cur.width; ++x) {
                int sum[4] = {}, n = 0;
                for (int k = -radius; k <= radius; ++k) {
                    int sx = std::clamp(x + k, 0, cur.width - 1);
                    const uint8_t* s = cur.px(sx, y);
                    for (int c = 0; c < 4; ++c) sum[c] += s[c];
                    ++n;
                }
                uint8_t* t = tmp.px(x, y);
                for (int c = 0; c < 4; ++c) t[c] = (uint8_t)(sum[c] / n);
            }
        for (int y = 0; y < cur.height; ++y)
            for (int x = 0; x < cur.width; ++x) {
                int sum[4] = {}, n = 0;
                for (int k = -radius; k <= radius; ++k) {
                    int sy = std::clamp(y + k, 0, tmp.height - 1);
                    const uint8_t* s = tmp.px(x, sy);
                    for (int c = 0; c < 4; ++c) sum[c] += s[c];
                    ++n;
                }
                uint8_t* t = cur.px(x, y);
                for (int c = 0; c < 4; ++c) t[c] = (uint8_t)(sum[c] / n);
            }
    }
    return cur;
}
// Aero glass: blurred backdrop + translucent tint + top highlight.
inline void draw_glass(Image& dst, int dx, int dy, int dw, int dh,
                       int blur_radius, uint8_t tint_r, uint8_t tint_g,
                       uint8_t tint_b, int tint_alpha) {
    Image backdrop = blur(dst, blur_radius);
    for (int y = 0; y < dh; ++y) {
        int ty = dy + y; if (ty < 0 || ty >= dst.height) continue;
        for (int x = 0; x < dw; ++x) {
            int tx = dx + x; if (tx < 0 || tx >= dst.width) continue;
            const uint8_t* b = backdrop.px(tx, ty);
            uint8_t* t = dst.px(tx, ty);
            int highlight = y < dh / 2 ? (dh / 2 - y) * 24 / std::max(1, dh / 2) : 0;
            const int tint[3] = {tint_r, tint_g, tint_b};
            for (int c = 0; c < 3; ++c) {
                int v = (tint[c] * tint_alpha +
                         b[c] * (255 - tint_alpha)) / 255 + highlight;
                t[c] = (uint8_t)std::clamp(v, 0, 255);
            }
            t[3] = 255;
        }
    }
}
} // namespace msstyles
