#pragma once
// Native MSStyles theme engine for the Win32 runtime.
//
// This is the freestanding counterpart of tools/msstyles/: the
// same PE-resource, PNG/BMP, 9-slice and .theme INI logic,
// adapted to the runtime's bump heap and canvas so the actual
// window frame, built-in controls, UxTheme callers (Explorer's
// taskbar / start menu included) draw with the loaded theme
// instead of a preview.
//
// Format notes, verified against a real Windows 7 aero.msstyles
// supplied for local testing (never bundled or redistributed):
//   * Resources: IMAGE #<id> (PNG), CMAP (UTF-16 class-name
//     table; the index is the class id), VARIANT NORMAL (the
//     property records), VMAP/RMAP/BCMAP (not needed to draw).
//   * A VARIANT record is a 32-byte header of little-endian
//     words {property, type, class, part, state, value_or_id,
//     reserved, value_size} followed by the value padded to an
//     8-byte boundary, except filename/font records (types 206
//     and 210) whose value is the header's fifth word (for
//     TMT_IMAGEFILE/TMT_GLYPHIMAGEFILE that word is the IMAGE
//     resource id). Walking 5,140 records this way lands
//     exactly on EOF, and the decoded mapping matches known
//     parts (Button part 1 -> a 6-frame push-button image,
//     TaskBand2 part 6 -> the taskbar button face, Window
//     parts 1/7/8/9/15/17/18 -> caption/frame/buttons).
//   * State frames stack vertically in the part image;
//     TMT_IMAGECOUNT says how many. DrawTheme state N selects
//     frame N-1 (state 0 records define the part).
//   * TMT_SIZINGMARGINS values are {left, right, top, bottom},
//     the MARGINS struct order.
//
// Anything the records do not define falls back to the
// runtime's standard flat/Aero drawing; nothing here invents a
// part the theme does not contain.

static void* w32_alloc(int size, int zero);

#define W32_MS_MAX_CLASSES 512
#define W32_MS_MAX_IMAGE_ID 4096
#define W32_MS_MAX_FILE (16 * 1024 * 1024)

struct W32MsMargins {
    int left, right, top, bottom;
};
struct W32MsImage {
    int width, height;
    w32_u32* pixels; // straight-alpha ARGB, heap allocated
    int failed;
};

static int w32_ms_loaded;
static unsigned char* w32_ms_data; // whole .msstyles, heap copy
static int w32_ms_data_size;
static const unsigned char* w32_ms_variant;
static int w32_ms_variant_size;
static int w32_ms_record_count;
static char* w32_ms_class_names; // NUL-separated, heap copy
static int w32_ms_class_offsets[W32_MS_MAX_CLASSES];
static int w32_ms_class_count;
static int w32_ms_image_offsets[W32_MS_MAX_IMAGE_ID];
static int w32_ms_image_sizes[W32_MS_MAX_IMAGE_ID];
static int w32_ms_image_count;
static struct W32MsImage w32_ms_decoded[W32_MS_MAX_IMAGE_ID];

// Selected theme (set by the `theme` shell command, applied on
// the next Win32 program run because the heap resets per run).
static char w32_ms_pending_theme[160];    // .theme path or ""
static char w32_ms_pending_msstyles[160]; // resolved .msstyles
static char w32_ms_theme_path[160];
static char w32_ms_msstyles_path[160];
static char w32_ms_display_name[96];
static char w32_ms_color_style[64];
static char w32_ms_size_name[64];
static char w32_ms_wallpaper[192];
static char w32_ms_font_name[64];
static w32_u32 w32_ms_colorization; // ARGB, 0 = not set
static int w32_ms_transparency = 1;
static int w32_ms_wallpaper_style = 10;
static struct W32MsImage w32_ms_wallpaper_image;
static int w32_ms_wallpaper_tried;
static int w32_ms_theme_changed_pending;

static w32_u32 w32_ms_rd32(const unsigned char* p) {
    return (w32_u32)p[0] | ((w32_u32)p[1] << 8) |
           ((w32_u32)p[2] << 16) | ((w32_u32)p[3] << 24);
}
static int w32_ms_rd16(const unsigned char* p) {
    return p[0] | (p[1] << 8);
}

// ---- image decoding (ported from tools/msstyles) --------------------

struct W32MsBitReader {
    const unsigned char* p;
    int size, pos;
    w32_u32 bitbuf;
    int bitcnt;
};
static int w32_ms_bits(struct W32MsBitReader* br, int n) {
    while (br->bitcnt < n) {
        if (br->pos >= br->size) return -1;
        br->bitbuf |= (w32_u32)br->p[br->pos++] << br->bitcnt;
        br->bitcnt += 8;
    }
    int v = (int)(br->bitbuf & ((1u << n) - 1));
    br->bitbuf >>= n;
    br->bitcnt -= n;
    return v;
}
struct W32MsHuffman {
    unsigned short counts[16];
    unsigned short symbols[288];
};
static int w32_ms_huff_build(struct W32MsHuffman* h,
                             const unsigned char* lengths, int n) {
    unsigned short offs[16];
    for (int i = 0; i < 16; ++i) h->counts[i] = offs[i] = 0;
    for (int i = 0; i < n; ++i) {
        if (lengths[i] > 15) return 0;
        h->counts[lengths[i]]++;
    }
    h->counts[0] = 0;
    for (int i = 1; i < 16; ++i)
        offs[i] = (unsigned short)(offs[i - 1] + h->counts[i - 1]);
    for (int i = 0; i < n; ++i)
        if (lengths[i]) h->symbols[offs[lengths[i]]++] =
            (unsigned short)i;
    return 1;
}
static int w32_ms_huff_decode(struct W32MsHuffman* h,
                              struct W32MsBitReader* br) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
        int bit = w32_ms_bits(br, 1);
        if (bit < 0) return -1;
        code |= bit;
        int count = h->counts[len];
        if (code - first < count)
            return h->symbols[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}
// DEFLATE into a caller-sized buffer; returns bytes or -1.
static int w32_ms_inflate(const unsigned char* p, int size,
                          unsigned char* out, int capacity) {
    static const int len_base[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
        31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227,
        258};
    static const int len_ext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
                                    1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                    4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int dist_base[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
        6145, 8193, 12289, 16385, 24577};
    static const int dist_ext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3,
                                     4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
                                     9, 9, 10, 10, 11, 11, 12, 12,
                                     13, 13};
    struct W32MsBitReader br;
    br.p = p; br.size = size; br.pos = 0;
    br.bitbuf = 0; br.bitcnt = 0;
    int written = 0;
    for (;;) {
        int final_block = w32_ms_bits(&br, 1);
        int type = w32_ms_bits(&br, 2);
        if (final_block < 0 || type < 0 || type == 3) return -1;
        if (type == 0) {
            br.bitcnt = 0;
            br.bitbuf = 0;
            if (br.pos + 4 > size) return -1;
            int len = p[br.pos] | (p[br.pos + 1] << 8);
            br.pos += 4;
            if (br.pos + len > size || written + len > capacity)
                return -1;
            for (int i = 0; i < len; ++i)
                out[written++] = p[br.pos++];
        } else {
            struct W32MsHuffman lit, dist;
            if (type == 1) {
                unsigned char ll[288], dd[32];
                for (int i = 0; i < 288; ++i)
                    ll[i] = (unsigned char)(i < 144 ? 8
                                            : i < 256 ? 9
                                            : i < 280 ? 7 : 8);
                for (int i = 0; i < 32; ++i) dd[i] = 5;
                if (!w32_ms_huff_build(&lit, ll, 288) ||
                    !w32_ms_huff_build(&dist, dd, 32))
                    return -1;
            } else {
                int hlit = w32_ms_bits(&br, 5);
                int hdist = w32_ms_bits(&br, 5);
                int hclen = w32_ms_bits(&br, 4);
                if (hlit < 0 || hdist < 0 || hclen < 0) return -1;
                hlit += 257; hdist += 1; hclen += 4;
                if (hlit > 288 || hdist > 32) return -1;
                static const int order[19] = {
                    16, 17, 18, 0, 8, 7, 9, 6, 10, 5,
                    11, 4, 12, 3, 13, 2, 14, 1, 15};
                unsigned char cl[19];
                for (int i = 0; i < 19; ++i) cl[i] = 0;
                for (int i = 0; i < hclen; ++i) {
                    int v = w32_ms_bits(&br, 3);
                    if (v < 0) return -1;
                    cl[order[i]] = (unsigned char)v;
                }
                struct W32MsHuffman ch;
                if (!w32_ms_huff_build(&ch, cl, 19)) return -1;
                unsigned char lengths[320];
                int count = 0;
                while (count < hlit + hdist) {
                    int sym = w32_ms_huff_decode(&ch, &br);
                    if (sym < 0) return -1;
                    if (sym < 16) {
                        lengths[count++] = (unsigned char)sym;
                    } else if (sym == 16) {
                        if (!count) return -1;
                        int rep = 3 + w32_ms_bits(&br, 2);
                        if (rep < 3 || count + rep > hlit + hdist)
                            return -1;
                        while (rep--) {
                            lengths[count] = lengths[count - 1];
                            ++count;
                        }
                    } else if (sym == 17) {
                        int rep = 3 + w32_ms_bits(&br, 3);
                        if (rep < 3 || count + rep > hlit + hdist)
                            return -1;
                        while (rep--) lengths[count++] = 0;
                    } else {
                        int rep = 11 + w32_ms_bits(&br, 7);
                        if (rep < 11 || count + rep > hlit + hdist)
                            return -1;
                        while (rep--) lengths[count++] = 0;
                    }
                }
                if (!w32_ms_huff_build(&lit, lengths, hlit) ||
                    !w32_ms_huff_build(&dist, lengths + hlit, hdist))
                    return -1;
            }
            for (;;) {
                int sym = w32_ms_huff_decode(&lit, &br);
                if (sym < 0) return -1;
                if (sym < 256) {
                    if (written >= capacity) return -1;
                    out[written++] = (unsigned char)sym;
                    continue;
                }
                if (sym == 256) break;
                sym -= 257;
                if (sym >= 29) return -1;
                int len = len_base[sym];
                if (len_ext[sym]) {
                    int e = w32_ms_bits(&br, len_ext[sym]);
                    if (e < 0) return -1;
                    len += e;
                }
                int dsym = w32_ms_huff_decode(&dist, &br);
                if (dsym < 0 || dsym >= 30) return -1;
                int d = dist_base[dsym];
                if (dist_ext[dsym]) {
                    int e = w32_ms_bits(&br, dist_ext[dsym]);
                    if (e < 0) return -1;
                    d += e;
                }
                if (d > written || written + len > capacity)
                    return -1;
                for (int i = 0; i < len; ++i) {
                    out[written] = out[written - d];
                    ++written;
                }
            }
        }
        if (final_block) return written;
    }
}

static int w32_ms_decode_png(const unsigned char* d, int size,
                             struct W32MsImage* img) {
    static const unsigned char sig[8] = {137, 80, 78, 71,
                                         13, 10, 26, 10};
    if (size < 8) return 0;
    for (int i = 0; i < 8; ++i)
        if (d[i] != sig[i]) return 0;
    int w = 0, h = 0, depth = 0, color = 0, interlace = 0;
    const unsigned char* palette = (const unsigned char*)0;
    int palette_size = 0;
    const unsigned char* trns = (const unsigned char*)0;
    int trns_size = 0;
    // IDAT chunks are gathered into one heap buffer (zlib stream).
    unsigned char* idat = (unsigned char*)0;
    int idat_size = 0, idat_capacity = 0;
    int pos = 8;
    while (pos + 12 <= size) {
        int len = (d[pos] << 24) | (d[pos + 1] << 16) |
                  (d[pos + 2] << 8) | d[pos + 3];
        if (len < 0 || pos + 12 + len > size) return 0;
        const unsigned char* data = d + pos + 8;
        char t0 = (char)d[pos + 4], t1 = (char)d[pos + 5];
        char t2 = (char)d[pos + 6], t3 = (char)d[pos + 7];
        if (t0 == 'I' && t1 == 'H' && t2 == 'D' && t3 == 'R' &&
            len >= 13) {
            w = (data[0] << 24) | (data[1] << 16) |
                (data[2] << 8) | data[3];
            h = (data[4] << 24) | (data[5] << 16) |
                (data[6] << 8) | data[7];
            depth = data[8];
            color = data[9];
            interlace = data[12];
        } else if (t0 == 'P' && t1 == 'L' && t2 == 'T' && t3 == 'E') {
            palette = data;
            palette_size = len;
        } else if (t0 == 't' && t1 == 'R' && t2 == 'N' && t3 == 'S') {
            trns = data;
            trns_size = len;
        } else if (t0 == 'I' && t1 == 'D' && t2 == 'A' && t3 == 'T') {
            if (idat_size + len > idat_capacity) {
                int cap = (idat_size + len) * 2 + 1024;
                unsigned char* next =
                    (unsigned char*)w32_alloc(cap, 0);
                if (!next) return 0;
                for (int i = 0; i < idat_size; ++i) next[i] = idat[i];
                idat = next;
                idat_capacity = cap;
            }
            for (int i = 0; i < len; ++i) idat[idat_size++] = data[i];
        } else if (t0 == 'I' && t1 == 'E' && t2 == 'N' && t3 == 'D') {
            break;
        }
        pos += 12 + len;
    }
    // Aero part images are non-interlaced 8-bit; other forms are
    // reported unsupported instead of decoded wrongly.
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || depth != 8 ||
        interlace != 0 || idat_size < 2)
        return 0;
    int channels = color == 6 ? 4 : color == 2 ? 3 : color == 4 ? 2
                                                              : 1;
    if (color != 6 && color != 2 && color != 4 && color != 0 &&
        color != 3)
        return 0;
    int stride = w * channels;
    int raw_capacity = (stride + 1) * h;
    unsigned char* raw =
        (unsigned char*)w32_alloc(raw_capacity, 0);
    if (!raw) return 0;
    int raw_size = w32_ms_inflate(idat + 2, idat_size - 2, raw,
                                  raw_capacity);
    if (raw_size < raw_capacity) return 0;
    unsigned char* rows = (unsigned char*)w32_alloc(stride * h, 0);
    w32_u32* pixels =
        (w32_u32*)w32_alloc(w * h * (int)sizeof(w32_u32), 0);
    if (!rows || !pixels) return 0;
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = raw + (stride + 1) * y + 1;
        unsigned char* dst = rows + stride * y;
        int filter = raw[(stride + 1) * y];
        for (int x = 0; x < stride; ++x) {
            int a = x >= channels ? dst[x - channels] : 0;
            int b = y ? rows[stride * (y - 1) + x] : 0;
            int c = (x >= channels && y)
                        ? rows[stride * (y - 1) + x - channels]
                        : 0;
            int pred = 0;
            if (filter == 1) pred = a;
            else if (filter == 2) pred = b;
            else if (filter == 3) pred = (a + b) / 2;
            else if (filter == 4) {
                int p = a + b - c;
                int pa = p > a ? p - a : a - p;
                int pb = p > b ? p - b : b - p;
                int pc = p > c ? p - c : c - p;
                pred = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            } else if (filter != 0) return 0;
            dst[x] = (unsigned char)(src[x] + pred);
        }
    }
    for (int i = 0; i < w * h; ++i) {
        const unsigned char* s = rows + i * channels;
        int r = 0, g = 0, b = 0, a = 255;
        if (color == 6) {
            r = s[0]; g = s[1]; b = s[2]; a = s[3];
        } else if (color == 2) {
            r = s[0]; g = s[1]; b = s[2];
        } else if (color == 4) {
            r = g = b = s[0]; a = s[1];
        } else if (color == 0) {
            r = g = b = s[0];
        } else {
            int idx = s[0] * 3;
            if (palette && idx + 2 < palette_size) {
                r = palette[idx]; g = palette[idx + 1];
                b = palette[idx + 2];
            }
            if (trns && s[0] < trns_size) a = trns[s[0]];
        }
        pixels[i] = w32_rgba(r, g, b, a);
    }
    img->width = w;
    img->height = h;
    img->pixels = pixels;
    return 1;
}

static int w32_ms_decode_bmp(const unsigned char* d, int size,
                             struct W32MsImage* img) {
    int base = 0;
    if (size >= 14 && d[0] == 'B' && d[1] == 'M') base = 14;
    if (base + 40 > size) return 0;
    w32_u32 header = w32_ms_rd32(d + base);
    if (header < 40) return 0;
    int w = (int)w32_ms_rd32(d + base + 4);
    int h = (int)w32_ms_rd32(d + base + 8);
    int bpp = w32_ms_rd16(d + base + 14);
    w32_u32 compression = w32_ms_rd32(d + base + 16);
    if (w <= 0 || h == 0 || w > 4096 || h > 4096 || h < -4096 ||
        (bpp != 24 && bpp != 32) || compression != 0)
        return 0;
    int top_down = h < 0;
    if (h < 0) h = -h;
    int pixels_off = base + (int)header;
    if (base == 14) pixels_off = (int)w32_ms_rd32(d + 10);
    int stride = (w * bpp + 31) / 32 * 4;
    if (pixels_off < 0 || pixels_off + stride * h > size) return 0;
    w32_u32* pixels =
        (w32_u32*)w32_alloc(w * h * (int)sizeof(w32_u32), 0);
    if (!pixels) return 0;
    for (int y = 0; y < h; ++y) {
        int sy = top_down ? y : h - 1 - y;
        for (int x = 0; x < w; ++x) {
            const unsigned char* s =
                d + pixels_off + stride * sy + x * (bpp / 8);
            int a = bpp == 32 ? s[3] : 255;
            pixels[y * w + x] = w32_rgba(s[2], s[1], s[0], a);
        }
    }
    img->width = w;
    img->height = h;
    img->pixels = pixels;
    return 1;
}

static int w32_ms_decode_image(const unsigned char* d, int size,
                               struct W32MsImage* img) {
    img->width = img->height = 0;
    img->pixels = (w32_u32*)0;
    img->failed = 0;
    if (w32_ms_decode_png(d, size, img)) return 1;
    if (w32_ms_decode_bmp(d, size, img)) return 1;
    img->failed = 1;
    return 0;
}

// ---- PE resource walk -------------------------------------------------

struct W32MsPe {
    const unsigned char* data;
    int size;
    int rsrc_base; // file offset of the resource section
    int sections;  // file offset of the section table
    int section_count;
};
static int w32_ms_rva_to_off(struct W32MsPe* pe, w32_u32 rva) {
    for (int i = 0; i < pe->section_count; ++i) {
        const unsigned char* s = pe->data + pe->sections + i * 40;
        w32_u32 vsize = w32_ms_rd32(s + 8);
        w32_u32 vaddr = w32_ms_rd32(s + 12);
        w32_u32 raw_size = w32_ms_rd32(s + 16);
        w32_u32 raw_ptr = w32_ms_rd32(s + 20);
        w32_u32 span = vsize > raw_size ? vsize : raw_size;
        if (rva >= vaddr && rva < vaddr + span) {
            int off = (int)(raw_ptr + (rva - vaddr));
            if (off >= 0 && off < pe->size) return off;
        }
    }
    if (rva < (w32_u32)pe->size) return (int)rva;
    return -1;
}
// Resource name into a small buffer: "#<id>" or the UTF-16 name
// narrowed to ASCII ('?' outside it). Returns the numeric id or
// -1 for a named entry.
static int w32_ms_resource_name(struct W32MsPe* pe, w32_u32 field,
                                char* out, int cap) {
    if (!(field & 0x80000000u)) {
        int id = (int)(field & 0xFFFF);
        int n = 0;
        if (n + 1 < cap) out[n++] = '#';
        char digits[8];
        int d = 0, v = id;
        if (!v) digits[d++] = '0';
        while (v > 0) {
            digits[d++] = (char)('0' + v % 10);
            v /= 10;
        }
        while (d > 0 && n + 1 < cap) out[n++] = digits[--d];
        out[n] = '\0';
        return id;
    }
    int off = pe->rsrc_base + (int)(field & 0x7FFFFFFF);
    if (off < 0 || off + 2 > pe->size) {
        out[0] = '\0';
        return -1;
    }
    int len = w32_ms_rd16(pe->data + off);
    int n = 0;
    for (int i = 0; i < len && off + 2 + i * 2 + 1 < pe->size; ++i) {
        int c = w32_ms_rd16(pe->data + off + 2 + i * 2);
        if (n + 1 < cap)
            out[n++] = c < 0x80 ? (char)c : '?';
    }
    out[n] = '\0';
    return -1;
}

static const unsigned char* w32_ms_cmap;
static int w32_ms_cmap_size;
static const unsigned char* w32_ms_variant_any;
static int w32_ms_variant_any_size;

static void w32_ms_walk_resources(struct W32MsPe* pe, int dir_off,
                                  int depth, const char* type,
                                  const char* name) {
    if (depth > 3 || dir_off < 0 || dir_off + 16 > pe->size)
        return;
    int count = w32_ms_rd16(pe->data + dir_off + 12) +
                w32_ms_rd16(pe->data + dir_off + 14);
    for (int i = 0; i < count; ++i) {
        int e = dir_off + 16 + i * 8;
        if (e + 8 > pe->size) return;
        w32_u32 name_field = w32_ms_rd32(pe->data + e);
        w32_u32 target = w32_ms_rd32(pe->data + e + 4);
        char label[48];
        int id = w32_ms_resource_name(pe, name_field, label,
                                      sizeof(label));
        if (target & 0x80000000u) {
            int sub = pe->rsrc_base + (int)(target & 0x7FFFFFFF);
            if (depth == 0)
                w32_ms_walk_resources(pe, sub, 1, label, name);
            else if (depth == 1)
                w32_ms_walk_resources(pe, sub, 2, type, label);
            else
                w32_ms_walk_resources(pe, sub, depth + 1, type,
                                      name);
            continue;
        }
        int de = pe->rsrc_base + (int)target;
        if (de < 0 || de + 16 > pe->size) continue;
        w32_u32 rva = w32_ms_rd32(pe->data + de);
        int size = (int)w32_ms_rd32(pe->data + de + 4);
        int off = w32_ms_rva_to_off(pe, rva);
        if (off < 0 || size < 0 || off + size > pe->size) continue;
        (void)id;
        if (w32_streq_ci(type, "IMAGE")) {
            // The name level holds the numeric id ("#516").
            int image_id = 0;
            if (name[0] == '#') {
                for (int k = 1; name[k] >= '0' && name[k] <= '9';
                     ++k)
                    image_id = image_id * 10 + (name[k] - '0');
            }
            if (image_id > 0 && image_id < W32_MS_MAX_IMAGE_ID &&
                !w32_ms_image_offsets[image_id]) {
                w32_ms_image_offsets[image_id] = off;
                w32_ms_image_sizes[image_id] = size;
                ++w32_ms_image_count;
            }
        } else if (w32_streq_ci(type, "CMAP")) {
            w32_ms_cmap = pe->data + off;
            w32_ms_cmap_size = size;
        } else if (w32_streq_ci(type, "VARIANT")) {
            if (!w32_ms_variant_any) {
                w32_ms_variant_any = pe->data + off;
                w32_ms_variant_any_size = size;
            }
            if (w32_streq_ci(name, "NORMAL")) {
                w32_ms_variant = pe->data + off;
                w32_ms_variant_size = size;
            }
        }
    }
}

static int w32_ms_parse_classes(void) {
    w32_ms_class_count = 0;
    if (!w32_ms_cmap || w32_ms_cmap_size < 2) return 0;
    // Narrow the UTF-16 table into NUL-separated ASCII names.
    char* names = (char*)w32_alloc(w32_ms_cmap_size / 2 + 2, 1);
    if (!names) return 0;
    int out = 0;
    int start = 0;
    for (int i = 0; i + 1 < w32_ms_cmap_size; i += 2) {
        int c = w32_ms_rd16(w32_ms_cmap + i);
        if (c == 0) {
            if (out > start &&
                w32_ms_class_count < W32_MS_MAX_CLASSES) {
                names[out++] = '\0';
                w32_ms_class_offsets[w32_ms_class_count++] = start;
                start = out;
            } else {
                start = out;
            }
        } else {
            names[out++] = c < 0x80 ? (char)c : '?';
        }
    }
    w32_ms_class_names = names;
    return w32_ms_class_count > 0;
}

static int w32_ms_validate_variant(void) {
    if (!w32_ms_variant) {
        w32_ms_variant = w32_ms_variant_any;
        w32_ms_variant_size = w32_ms_variant_any_size;
    }
    if (!w32_ms_variant || w32_ms_variant_size < 32) return 0;
    int pos = 0, records = 0;
    while (pos + 32 <= w32_ms_variant_size) {
        const unsigned char* r = w32_ms_variant + pos;
        w32_u32 type = w32_ms_rd32(r + 4);
        w32_u32 value_size = w32_ms_rd32(r + 28);
        int extra = 0;
        if (type != 206 && type != 210) {
            if (value_size > 65536) return 0;
            extra = (int)((value_size + 7) & ~7u);
        }
        pos += 32 + extra;
        ++records;
        if (records > 65536) return 0;
    }
    if (pos != w32_ms_variant_size) return 0;
    w32_ms_record_count = records;
    return 1;
}

static int w32_ms_parse_msstyles(unsigned char* data, int size) {
    if (size < 64 || data[0] != 'M' || data[1] != 'Z') return 0;
    int nt = (int)w32_ms_rd32(data + 0x3C);
    if (nt < 0 || nt + 24 > size ||
        data[nt] != 'P' || data[nt + 1] != 'E')
        return 0;
    int section_count = w32_ms_rd16(data + nt + 6);
    int opt_size = w32_ms_rd16(data + nt + 20);
    int opt = nt + 24;
    if (opt + opt_size > size || opt_size < 96) return 0;
    int magic = w32_ms_rd16(data + opt);
    int is64 = magic == 0x20B;
    if (!is64 && magic != 0x10B) return 0;
    int dirs = opt + (is64 ? 112 : 96);
    int rsrc_dir = dirs + 2 * 8;
    if (rsrc_dir + 8 > size) return 0;
    w32_u32 rsrc_rva = w32_ms_rd32(data + rsrc_dir);
    if (!rsrc_rva) return 0;
    struct W32MsPe pe;
    pe.data = data;
    pe.size = size;
    pe.sections = opt + opt_size;
    pe.section_count = section_count;
    pe.rsrc_base = w32_ms_rva_to_off(&pe, rsrc_rva);
    if (pe.rsrc_base < 0) return 0;
    for (int i = 0; i < W32_MS_MAX_IMAGE_ID; ++i) {
        w32_ms_image_offsets[i] = 0;
        w32_ms_image_sizes[i] = 0;
        w32_ms_decoded[i].width = 0;
        w32_ms_decoded[i].height = 0;
        w32_ms_decoded[i].pixels = (w32_u32*)0;
        w32_ms_decoded[i].failed = 0;
    }
    w32_ms_image_count = 0;
    w32_ms_cmap = (const unsigned char*)0;
    w32_ms_cmap_size = 0;
    w32_ms_variant = (const unsigned char*)0;
    w32_ms_variant_size = 0;
    w32_ms_variant_any = (const unsigned char*)0;
    w32_ms_variant_any_size = 0;
    w32_ms_walk_resources(&pe, pe.rsrc_base, 0, "", "");
    if (!w32_ms_image_count) return 0;
    if (!w32_ms_parse_classes()) return 0;
    if (!w32_ms_validate_variant()) return 0;
    w32_ms_data = data;
    w32_ms_data_size = size;
    w32_ms_loaded = 1;
    return 1;
}

// ---- property lookup ----------------------------------------------------

static const char* w32_ms_class_name(int class_id) {
    if (class_id < 0 || class_id >= w32_ms_class_count)
        return "";
    return w32_ms_class_names + w32_ms_class_offsets[class_id];
}
// Class list is ';'-separated fallbacks; exact CMAP names win,
// then the suffix after "::", then any class ending in
// "::<token>" (Explorer asks for both forms).
static int w32_ms_class_id(const char* class_list) {
    if (!w32_ms_loaded || !class_list || !class_list[0]) return -1;
    char token[64];
    const char* p = class_list;
    while (*p) {
        int n = 0;
        while (*p && *p != ';' && n + 1 < (int)sizeof(token))
            token[n++] = *p++;
        token[n] = '\0';
        while (*p && *p != ';') ++p;
        if (*p == ';') ++p;
        if (!token[0]) continue;
        for (int i = 0; i < w32_ms_class_count; ++i)
            if (w32_streq_ci(w32_ms_class_name(i), token)) return i;
        const char* suffix = token;
        for (int i = 0; token[i]; ++i)
            if (token[i] == ':' && token[i + 1] == ':')
                suffix = token + i + 2;
        if (suffix != token)
            for (int i = 0; i < w32_ms_class_count; ++i)
                if (w32_streq_ci(w32_ms_class_name(i), suffix))
                    return i;
        for (int i = 0; i < w32_ms_class_count; ++i) {
            const char* name = w32_ms_class_name(i);
            int len = w32_strlen(name), tlen = w32_strlen(token);
            if (len > tlen + 2 && name[len - tlen - 2] == ':' &&
                name[len - tlen - 1] == ':' &&
                w32_streq_ci(name + len - tlen, token))
                return i;
        }
    }
    return -1;
}

// One record header, or NULL. State falls back to the part's
// state-0 definition, which is how the file stores image,
// margins and counts (per-state records override colours).
static const unsigned char* w32_ms_record(int class_id, int part,
                                          int state, int property) {
    if (!w32_ms_loaded || class_id < 0) return (const unsigned char*)0;
    const unsigned char* fallback = (const unsigned char*)0;
    int pos = 0;
    while (pos + 32 <= w32_ms_variant_size) {
        const unsigned char* r = w32_ms_variant + pos;
        w32_u32 type = w32_ms_rd32(r + 4);
        w32_u32 value_size = w32_ms_rd32(r + 28);
        int extra = (type == 206 || type == 210)
                        ? 0
                        : (int)((value_size + 7) & ~7u);
        if ((int)w32_ms_rd32(r) == property &&
            (int)w32_ms_rd32(r + 8) == class_id &&
            (int)w32_ms_rd32(r + 12) == part) {
            int rec_state = (int)w32_ms_rd32(r + 16);
            if (rec_state == state) return r;
            if (rec_state == 0) fallback = r;
        }
        pos += 32 + extra;
    }
    return fallback;
}
static int w32_ms_record_value(const unsigned char* r, int index) {
    // Filename/font records carry the value in the header;
    // everything else in the padded value area.
    w32_u32 type = w32_ms_rd32(r + 4);
    if (type == 206 || type == 210)
        return index == 0 ? (int)w32_ms_rd32(r + 20) : 0;
    return (int)w32_ms_rd32(r + 32 + index * 4);
}
static int w32_ms_get_property(int class_id, int part, int state,
                               int property, int* value) {
    const unsigned char* r =
        w32_ms_record(class_id, part, state, property);
    if (!r) return 0;
    *value = w32_ms_record_value(r, 0);
    return 1;
}
static int w32_ms_get_margins(int class_id, int part, int state,
                              int property,
                              struct W32MsMargins* margins) {
    const unsigned char* r =
        w32_ms_record(class_id, part, state, property);
    if (!r) return 0;
    margins->left = w32_ms_record_value(r, 0);
    margins->right = w32_ms_record_value(r, 1);
    margins->top = w32_ms_record_value(r, 2);
    margins->bottom = w32_ms_record_value(r, 3);
    return 1;
}
static int w32_ms_part_defined(int class_id, int part, int state) {
    if (!w32_ms_loaded || class_id < 0) return 0;
    int pos = 0;
    while (pos + 32 <= w32_ms_variant_size) {
        const unsigned char* r = w32_ms_variant + pos;
        w32_u32 type = w32_ms_rd32(r + 4);
        w32_u32 value_size = w32_ms_rd32(r + 28);
        int extra = (type == 206 || type == 210)
                        ? 0
                        : (int)((value_size + 7) & ~7u);
        if ((int)w32_ms_rd32(r + 8) == class_id &&
            (int)w32_ms_rd32(r + 12) == part &&
            ((int)w32_ms_rd32(r + 16) == state ||
             (int)w32_ms_rd32(r + 16) == 0))
            return 1;
        pos += 32 + extra;
    }
    return 0;
}

// ---- part drawing -------------------------------------------------------

static struct W32MsImage* w32_ms_image(int image_id) {
    if (image_id <= 0 || image_id >= W32_MS_MAX_IMAGE_ID ||
        !w32_ms_image_offsets[image_id])
        return (struct W32MsImage*)0;
    struct W32MsImage* img = &w32_ms_decoded[image_id];
    if (img->pixels) return img;
    if (img->failed) return (struct W32MsImage*)0;
    if (!w32_ms_decode_image(
            w32_ms_data + w32_ms_image_offsets[image_id],
            w32_ms_image_sizes[image_id], img))
        return (struct W32MsImage*)0;
    return img;
}
// Frame size of a part image (state strip divided by image
// count; vertical unless only the width divides).
static int w32_ms_frame_size(struct W32MsImage* img, int count,
                             int* frame_w, int* frame_h,
                             int* vertical) {
    if (count < 1) count = 1;
    *vertical = 1;
    *frame_w = img->width;
    *frame_h = img->height / count;
    if (img->height % count != 0 && img->width % count == 0) {
        *vertical = 0;
        *frame_w = img->width / count;
        *frame_h = img->height;
    }
    if (*frame_w <= 0) *frame_w = img->width;
    if (*frame_h <= 0) *frame_h = img->height;
    return count;
}
static int w32_ms_map_axis(int pos, int dst_len, int src_len,
                           int lo, int hi) {
    int dlo = lo < dst_len ? lo : dst_len;
    int rest = dst_len - dlo;
    int dhi = hi < rest ? hi : rest;
    if (pos < dlo) return pos;
    if (pos >= dst_len - dhi) return src_len - (dst_len - pos);
    int dmid = dst_len - dlo - dhi;
    int smid = src_len - lo - hi;
    if (dmid <= 0 || smid <= 0) return lo;
    return lo + (pos - dlo) * smid / dmid;
}
// Draw one theme part (property 3001 image, or 3002 glyph when
// glyph is set) into the canvas rect. Returns 0 when the theme
// does not define the part, so callers fall back to the
// standard drawing.
static int w32_ms_draw_part(struct W32Canvas* c, int class_id,
                            int part, int state, int x, int y,
                            int w, int h, int glyph) {
    if (!w32_ms_loaded || class_id < 0 || w <= 0 || h <= 0)
        return 0;
    int image_id = 0;
    if (!w32_ms_get_property(class_id, part, state,
                             glyph ? 3002 : 3001, &image_id))
        return 0;
    struct W32MsImage* img = w32_ms_image(image_id);
    if (!img) return 0;
    int count = 1;
    w32_ms_get_property(class_id, part, state, 2401, &count);
    int frame_w, frame_h, vertical;
    count = w32_ms_frame_size(img, count, &frame_w, &frame_h,
                              &vertical);
    int frame = state > 0 ? state - 1 : 0;
    if (frame >= count) frame = count - 1;
    int bg_type = 0;
    w32_ms_get_property(class_id, part, state, 4001, &bg_type);
    if (bg_type == 2) return 1; // BT_NONE: defined, draws nothing
    int sizing = 1;             // ST_STRETCH
    w32_ms_get_property(class_id, part, state, 4004, &sizing);
    struct W32MsMargins m;
    m.left = m.right = m.top = m.bottom = 0;
    w32_ms_get_margins(class_id, part, state, 3601, &m);
    if (m.left < 0) m.left = 0;
    if (m.right < 0) m.right = 0;
    if (m.top < 0) m.top = 0;
    if (m.bottom < 0) m.bottom = 0;
    if (m.left > frame_w) m.left = frame_w;
    if (m.right > frame_w - m.left) m.right = frame_w - m.left;
    if (m.top > frame_h) m.top = frame_h;
    if (m.bottom > frame_h - m.top) m.bottom = frame_h - m.top;
    int src_x0 = vertical ? 0 : frame * frame_w;
    int src_y0 = vertical ? frame * frame_h : 0;
    for (int j = 0; j < h; ++j) {
        int sy;
        if (sizing == 0) { // ST_TRUESIZE: centred, clipped
            sy = j - (h - frame_h) / 2;
            if (sy < 0 || sy >= frame_h) continue;
        } else if (sizing == 2 || sizing == 4) { // tile (vert)
            sy = j % frame_h;
        } else {
            sy = w32_ms_map_axis(j, h, frame_h, m.top, m.bottom);
        }
        for (int i = 0; i < w; ++i) {
            int sx;
            if (sizing == 0) {
                sx = i - (w - frame_w) / 2;
                if (sx < 0 || sx >= frame_w) continue;
            } else if (sizing == 2 || sizing == 3) { // tile
                sx = i % frame_w;
            } else {
                sx = w32_ms_map_axis(i, w, frame_w, m.left,
                                     m.right);
            }
            w32_u32 px = img->pixels[(src_y0 + sy) * img->width +
                                     src_x0 + sx];
            if (px >> 24) w32_canvas_put(c, x + i, y + j, px);
        }
    }
    // Glyph image over the background, centred at true size.
    if (!glyph) {
        int glyph_id = 0;
        if (w32_ms_get_property(class_id, part, state, 3002,
                                &glyph_id) &&
            glyph_id != image_id) {
            struct W32MsImage* g = w32_ms_image(glyph_id);
            if (g) {
                int gw, gh, gvert;
                int gcount = w32_ms_frame_size(g, count, &gw, &gh,
                                               &gvert);
                int gframe = frame < gcount ? frame : gcount - 1;
                int gx0 = gvert ? 0 : gframe * gw;
                int gy0 = gvert ? gframe * gh : 0;
                int dx = x + (w - gw) / 2;
                int dy = y + (h - gh) / 2;
                for (int j = 0; j < gh; ++j)
                    for (int i = 0; i < gw; ++i) {
                        w32_u32 px =
                            g->pixels[(gy0 + j) * g->width + gx0 + i];
                        if (px >> 24)
                            w32_canvas_put(c, dx + i, dy + j, px);
                    }
            }
        }
    }
    return 1;
}
static int w32_ms_draw_class(struct W32Canvas* c,
                             const char* class_name, int part,
                             int state, int x, int y, int w, int h) {
    return w32_ms_draw_part(c, w32_ms_class_id(class_name), part,
                            state, x, y, w, h, 0);
}
// True size of one frame of a part, for GetThemePartSize.
static int w32_ms_part_size(int class_id, int part, int state,
                            int* w, int* h) {
    int image_id = 0;
    if (!w32_ms_get_property(class_id, part, state, 3001,
                             &image_id))
        return 0;
    struct W32MsImage* img = w32_ms_image(image_id);
    if (!img) return 0;
    int count = 1;
    w32_ms_get_property(class_id, part, state, 2401, &count);
    int vertical;
    w32_ms_frame_size(img, count, w, h, &vertical);
    return 1;
}
static int w32_ms_part_transparent(int class_id, int part,
                                   int state) {
    int image_id = 0;
    if (!w32_ms_get_property(class_id, part, state, 3001,
                             &image_id))
        return 0;
    struct W32MsImage* img = w32_ms_image(image_id);
    if (!img) return 0;
    int count = 1;
    w32_ms_get_property(class_id, part, state, 2401, &count);
    int fw, fh, vertical;
    count = w32_ms_frame_size(img, count, &fw, &fh, &vertical);
    int frame = state > 0 ? state - 1 : 0;
    if (frame >= count) frame = count - 1;
    int x0 = vertical ? 0 : frame * fw;
    int y0 = vertical ? frame * fh : 0;
    for (int j = 0; j < fh; ++j)
        for (int i = 0; i < fw; ++i)
            if ((img->pixels[(y0 + j) * img->width + x0 + i] >>
                 24) != 255)
                return 1;
    return 0;
}

// ---- .theme file ----------------------------------------------------------

__attribute__((unused)) static int w32_ms_ends_with_ci(
    const char* text, const char* suffix) {
    int len = w32_strlen(text), slen = w32_strlen(suffix);
    if (len < slen) return 0;
    return w32_streq_ci(text + len - slen, suffix);
}
static void w32_ms_trim(char* text) {
    int start = 0;
    while (text[start] == ' ' || text[start] == '\t') ++start;
    int len = w32_strlen(text);
    while (len > start &&
           (text[len - 1] == ' ' || text[len - 1] == '\t' ||
            text[len - 1] == '\r' || text[len - 1] == '\n'))
        text[--len] = '\0';
    if (start) {
        int i = 0;
        while (text[start + i]) {
            text[i] = text[start + i];
            ++i;
        }
        text[i] = '\0';
    }
    // Strip one pair of surrounding quotes.
    len = w32_strlen(text);
    if (len >= 2 && text[0] == '"' && text[len - 1] == '"') {
        for (int i = 1; i < len - 1; ++i) text[i - 1] = text[i];
        text[len - 2] = '\0';
    }
}
static w32_u32 w32_ms_parse_hex(const char* text) {
    w32_u32 value = 0;
    int any = 0;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;
    for (; *text; ++text) {
        int digit;
        if (*text >= '0' && *text <= '9') digit = *text - '0';
        else if (*text >= 'a' && *text <= 'f')
            digit = *text - 'a' + 10;
        else if (*text >= 'A' && *text <= 'F')
            digit = *text - 'A' + 10;
        else break;
        value = value * 16 + (w32_u32)digit;
        any = 1;
    }
    return any ? value : 0;
}
static int w32_ms_parse_int(const char* text, int fallback) {
    int sign = 1, value = 0, any = 0;
    while (*text == ' ') ++text;
    if (*text == '-') {
        sign = -1;
        ++text;
    }
    for (; *text >= '0' && *text <= '9'; ++text) {
        value = value * 10 + (*text - '0');
        any = 1;
    }
    return any ? sign * value : fallback;
}
// Parse .theme INI text into the settings globals. The raw
// VisualStyles path is returned through msstyles_value.
static void w32_ms_parse_theme_text(char* text, int size,
                                    char* msstyles_value, int cap) {
    char section[96];
    section[0] = '\0';
    msstyles_value[0] = '\0';
    int pos = 0;
    while (pos < size) {
        int end = pos;
        while (end < size && text[end] != '\n') ++end;
        char line[256];
        int len = end - pos;
        if (len >= (int)sizeof(line)) len = sizeof(line) - 1;
        for (int i = 0; i < len; ++i) line[i] = text[pos + i];
        line[len] = '\0';
        pos = end + 1;
        w32_ms_trim(line);
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            int n = 0;
            for (int i = 1; line[i] && line[i] != ']' &&
                            n + 1 < (int)sizeof(section);
                 ++i)
                section[n++] = line[i];
            section[n] = '\0';
            continue;
        }
        char* eq = (char*)0;
        for (int i = 0; line[i]; ++i)
            if (line[i] == '=') {
                eq = line + i;
                break;
            }
        if (!eq) continue;
        *eq = '\0';
        char* key = line;
        char* value = eq + 1;
        w32_ms_trim(key);
        w32_ms_trim(value);
        if (w32_streq_ci(section, "Theme") &&
            w32_streq_ci(key, "DisplayName")) {
            w32_copy_str(w32_ms_display_name,
                         sizeof(w32_ms_display_name), value);
        } else if (w32_streq_ci(section, "VisualStyles")) {
            if (w32_streq_ci(key, "Path"))
                w32_copy_str(msstyles_value, cap, value);
            else if (w32_streq_ci(key, "ColorStyle"))
                w32_copy_str(w32_ms_color_style,
                             sizeof(w32_ms_color_style), value);
            else if (w32_streq_ci(key, "Size"))
                w32_copy_str(w32_ms_size_name,
                             sizeof(w32_ms_size_name), value);
            else if (w32_streq_ci(key, "ColorizationColor"))
                w32_ms_colorization = w32_ms_parse_hex(value);
            else if (w32_streq_ci(key, "Transparency"))
                w32_ms_transparency =
                    w32_ms_parse_int(value, 1) != 0;
        } else if (w32_streq_ci(section, "Control Panel\\Desktop")) {
            if (w32_streq_ci(key, "Wallpaper"))
                w32_copy_str(w32_ms_wallpaper,
                             sizeof(w32_ms_wallpaper), value);
            else if (w32_streq_ci(key, "WallpaperStyle"))
                w32_ms_wallpaper_style =
                    w32_ms_parse_int(value, 10);
        } else if (w32_streq_ci(key, "Font") ||
                   w32_streq_ci(key, "FontName")) {
            w32_copy_str(w32_ms_font_name,
                         sizeof(w32_ms_font_name), value);
        }
    }
}

// Read a whole VFS file into the heap (bounded). Returns size
// or -1. Used at program-run start, after the heap reset.
static int w32_ms_read_file(const char* path,
                            unsigned char** out) {
    struct sagami_stat st;
    if (sagami_stat(path, &st) < 0 || st.size <= 0 ||
        st.size > W32_MS_MAX_FILE)
        return -1;
    unsigned char* buffer =
        (unsigned char*)w32_alloc((int)st.size + 1, 0);
    if (!buffer) return -1;
    int fd = sagami_open(path, 0);
    if (fd < 0) return -1;
    int total = 0;
    while (total < (int)st.size) {
        // The read syscall caps one call at 16 KiB.
        int want = (int)st.size - total;
        if (want > 16384) want = 16384;
        int count = sagami_read(fd, (char*)buffer + total, want);
        if (count <= 0) break;
        total += count;
    }
    sagami_close(fd);
    buffer[total] = '\0';
    *out = buffer;
    return total;
}
// Resolve a Windows path from a .theme file against the .theme
// file's own directory: %ResourceDir%\Themes\Aero\Aero.msstyles
// next to /disk/themes/aero.theme becomes
// /disk/themes/aero/aero.msstyles (the Themes\ level is the
// .theme directory itself), with plain relative and basename
// candidates tried in order. Existence is checked, never
// assumed.
static int w32_ms_resolve_sibling(const char* theme_path,
                                  const char* windows_path,
                                  char* out, int cap) {
    char dir[160];
    w32_copy_str(dir, sizeof(dir), theme_path);
    int slash = -1;
    for (int i = 0; dir[i]; ++i)
        if (dir[i] == '/') slash = i;
    if (slash >= 0) dir[slash] = '\0';
    else dir[0] = '\0';
    // Split the Windows path into components.
    char parts[8][64];
    int part_count = 0;
    const char* p = windows_path;
    while (*p && part_count < 8) {
        int n = 0;
        while (*p && *p != '\\' && *p != '/' &&
               n + 1 < (int)sizeof(parts[0]))
            parts[part_count][n++] = *p++;
        parts[part_count][n] = '\0';
        if (n) ++part_count;
        while (*p == '\\' || *p == '/') ++p;
    }
    if (!part_count) return 0;
    // Candidate start offsets: drop leading %VAR% and a leading
    // Themes component (the .theme already lives there), then
    // progressively shorter suffixes.
    for (int start = 0; start < part_count; ++start) {
        if (parts[start][0] == '%') continue;
        char candidate[192];
        int n = 0;
        candidate[0] = '\0';
        const char* pieces[10];
        int piece_count = 0;
        if (dir[0]) pieces[piece_count++] = dir;
        for (int i = start; i < part_count; ++i)
            pieces[piece_count++] = parts[i];
        for (int i = 0; i < piece_count; ++i) {
            if (n && n + 1 < (int)sizeof(candidate))
                candidate[n++] = '/';
            for (int k = 0; pieces[i][k] &&
                            n + 1 < (int)sizeof(candidate);
                 ++k) {
                char ch = pieces[i][k];
                if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                candidate[n++] = ch;
            }
        }
        candidate[n] = '\0';
        struct sagami_stat st;
        if (sagami_stat(candidate, &st) >= 0 && st.size > 0) {
            w32_copy_str(out, cap, candidate);
            return 1;
        }
    }
    return 0;
}

// Apply the pending theme selection at program-run start.
// Prints what was loaded (or why not) on the terminal; a failed
// load leaves the standard drawing in place.
static void w32_ms_load_for_run(void) {
    w32_ms_loaded = 0;
    w32_ms_data = (unsigned char*)0;
    w32_ms_wallpaper_image.width = 0;
    w32_ms_wallpaper_image.height = 0;
    w32_ms_wallpaper_image.pixels = (w32_u32*)0;
    w32_ms_wallpaper_tried = 0;
    if (!w32_ms_pending_msstyles[0] && !w32_ms_pending_theme[0])
        return;
    w32_copy_str(w32_ms_theme_path, sizeof(w32_ms_theme_path),
                 w32_ms_pending_theme);
    w32_copy_str(w32_ms_msstyles_path,
                 sizeof(w32_ms_msstyles_path),
                 w32_ms_pending_msstyles);
    if (w32_ms_theme_path[0]) {
        unsigned char* text = (unsigned char*)0;
        int size = w32_ms_read_file(w32_ms_theme_path, &text);
        if (size > 0) {
            char msstyles_value[192];
            w32_ms_parse_theme_text((char*)text, size,
                                    msstyles_value,
                                    sizeof(msstyles_value));
            if (!w32_ms_msstyles_path[0] && msstyles_value[0])
                w32_ms_resolve_sibling(w32_ms_theme_path,
                                       msstyles_value,
                                       w32_ms_msstyles_path,
                                       sizeof(w32_ms_msstyles_path));
        }
    }
    if (!w32_ms_msstyles_path[0]) {
        print("win32 theme: no .msstyles resolved; standard "
              "drawing kept\n");
        return;
    }
    unsigned char* data = (unsigned char*)0;
    int size = w32_ms_read_file(w32_ms_msstyles_path, &data);
    if (size <= 0 || !w32_ms_parse_msstyles(data, size)) {
        print("win32 theme: could not parse ");
        print(w32_ms_msstyles_path);
        print(" (");
        print_uint(size > 0 ? (unsigned int)size : 0);
        print(" bytes read); standard drawing kept\n");
        w32_ms_loaded = 0;
        return;
    }
    w32_ms_theme_changed_pending = 1;
    print("win32 theme: loaded ");
    print(w32_ms_msstyles_path);
    print(" classes=");
    print_uint((unsigned int)w32_ms_class_count);
    print(" images=");
    print_uint((unsigned int)w32_ms_image_count);
    print(" records=");
    print_uint((unsigned int)w32_ms_record_count);
    print("\n");
    // Wallpaper: decode when it resolves to a local BMP/PNG.
    // A JPEG wallpaper (the stock img0.jpg) is reported, not
    // faked; the desktop then uses the colorization colour.
    if (w32_ms_wallpaper[0] && !w32_ms_wallpaper_tried) {
        w32_ms_wallpaper_tried = 1;
        char resolved[192];
        const char* base = w32_ms_theme_path[0]
                               ? w32_ms_theme_path
                               : w32_ms_msstyles_path;
        if (w32_ms_resolve_sibling(base, w32_ms_wallpaper,
                                   resolved, sizeof(resolved))) {
            unsigned char* wp = (unsigned char*)0;
            int wp_size = w32_ms_read_file(resolved, &wp);
            if (wp_size > 0 &&
                w32_ms_decode_image(wp, wp_size,
                                    &w32_ms_wallpaper_image)) {
                print("win32 theme: wallpaper ");
                print(resolved);
                print("\n");
            } else {
                print("win32 theme: wallpaper not decodable "
                      "(BMP/PNG only): ");
                print(resolved);
                print("\n");
            }
        }
    }
}

// Win32 desktop background behind the windows: the .theme
// wallpaper when it decoded, otherwise a deep shade of the
// colorization colour. Only drawn when a theme is loaded;
// without one the frame stays transparent over the native
// desktop, as before.
static void w32_ms_draw_desktop(struct W32Canvas* c) {
    if (!w32_ms_loaded) return;
    if (w32_ms_wallpaper_image.pixels) {
        struct W32MsImage* img = &w32_ms_wallpaper_image;
        for (int y = 0; y < c->height; ++y) {
            int sy = w32_ms_wallpaper_style == 0
                         ? y - (c->height - img->height) / 2
                         : y * img->height / c->height;
            if (sy < 0 || sy >= img->height) continue;
            for (int x = 0; x < c->width; ++x) {
                int sx = w32_ms_wallpaper_style == 0
                             ? x - (c->width - img->width) / 2
                             : x * img->width / c->width;
                if (sx < 0 || sx >= img->width) continue;
                w32_u32 px = img->pixels[sy * img->width + sx];
                w32_canvas_put(c, x, y,
                               px | 0xFF000000u);
            }
        }
        return;
    }
    int r = 32, g = 64, b = 96;
    if (w32_ms_colorization) {
        r = (int)((w32_ms_colorization >> 16) & 0xFF) * 55 / 100;
        g = (int)((w32_ms_colorization >> 8) & 0xFF) * 55 / 100;
        b = (int)(w32_ms_colorization & 0xFF) * 55 / 100;
    }
    w32_gradient_v(c, 0, 0, c->width, c->height,
                   w32_rgb(r + 24, g + 24, b + 24),
                   w32_rgb(r, g, b));
}

// Clear .theme-derived settings (selection itself is kept in
// the pending paths by the shell command).
static void w32_ms_reset_settings(void) {
    w32_ms_display_name[0] = '\0';
    w32_ms_color_style[0] = '\0';
    w32_ms_size_name[0] = '\0';
    w32_ms_wallpaper[0] = '\0';
    w32_ms_font_name[0] = '\0';
    w32_ms_colorization = 0;
    w32_ms_transparency = 1;
    w32_ms_wallpaper_style = 10;
}
