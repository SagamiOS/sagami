// tkinter PhotoImage / BitmapImage loading.
//
// PhotoImage reads PPM/PGM (and PBM) images from data= (raw or
// base64, as Tk accepts) or file= through the platform file hooks.
// BitmapImage reads XBM from data=/file=, accepts the classic Tk
// built-in bitmap names, and also accepts the Netpbm formats above.
// Pixels end up packed in the image object (see py_tkinter.h).
// Included from py_tk_api.h after widget construction helpers.
#pragma once

#define PY_TK_IMAGE_MAX_PIXELS 131072
#define PY_TK_IMAGE_MAX_BYTES (512 * 1024)

static int py_tk_image_alloc(struct PyObj* image, int width, int height,
                             int line) {
    if (width < 0 || height < 0 || width > 2048 || height > 2048 ||
        width * height > PY_TK_IMAGE_MAX_PIXELS) {
        py_set_error("TclError", "image is too large", line);
        return 0;
    }
    int bytes = width * height * 4;
    image->text = (char*)py_alloc(bytes > 0 ? bytes : 1);
    image->length = bytes;
    py_tk_opt_set(image, "_img_w", py_int(width));
    py_tk_opt_set(image, "_img_h", py_int(height));
    return 1;
}

// Read a whole file through the platform hooks into the arena.
static int py_tk_read_file(const char* path, const unsigned char** out_data,
                           int* out_length, int line) {
    if (py_platform == PY_NONE || py_platform->file_open == PY_NONE ||
        py_platform->file_read == PY_NONE) {
        py_set_error("TclError", "no file access available", line);
        return 0;
    }
    int handle = py_platform->file_open(py_platform->ctx, path, 0);
    if (handle < 0) {
        py_name_error("TclError", "couldn't open \"", path,
                      py_str_len(path), "\": no such file", line);
        return 0;
    }
    // Read in chunks so a small file does not reserve the maximum
    // image size from the arena, then join into one buffer.
    struct PyTkFileChunk {
        char data[2048];
        int length;
        struct PyTkFileChunk* next;
    };
    struct PyTkFileChunk* head = PY_NONE;
    struct PyTkFileChunk** tail = &head;
    int length = 0;
    while (length < PY_TK_IMAGE_MAX_BYTES) {
        struct PyTkFileChunk* chunk =
            (struct PyTkFileChunk*)py_alloc((int)sizeof(*chunk));
        int want = PY_TK_IMAGE_MAX_BYTES - length;
        if (want > 2048) want = 2048;
        int got = py_platform->file_read(py_platform->ctx, handle,
                                         chunk->data, want);
        if (got <= 0) break;
        chunk->length = got;
        chunk->next = PY_NONE;
        *tail = chunk;
        tail = &chunk->next;
        length += got;
        if (got < want) break;
    }
    if (py_platform->file_close != PY_NONE) {
        py_platform->file_close(py_platform->ctx, handle);
    }
    char* buffer = (char*)py_alloc(length + 1);
    int pos = 0;
    for (struct PyTkFileChunk* chunk = head; chunk != PY_NONE;
         chunk = chunk->next) {
        for (int i = 0; i < chunk->length; ++i) {
            buffer[pos++] = chunk->data[i];
        }
    }
    buffer[length] = '\0';
    *out_data = (const unsigned char*)buffer;
    *out_length = length;
    return 1;
}

static int py_tk_base64_value(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// Decode base64 (whitespace ignored). Returns 0 when the input is not
// plausible base64, so callers can fall back to treating it as raw.
static int py_tk_base64_decode(const unsigned char* data, int length,
                               const unsigned char** out_data,
                               int* out_length) {
    int significant = 0;
    for (int i = 0; i < length; ++i) {
        int c = data[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        if (py_tk_base64_value(c) < 0 && c != '=') return 0;
        ++significant;
    }
    if (significant < 4) return 0;
    char* buffer = (char*)py_alloc(significant * 3 / 4 + 4);
    int out = 0;
    int accumulator = 0;
    int bits = 0;
    for (int i = 0; i < length; ++i) {
        int c = data[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '=') {
            continue;
        }
        int value = py_tk_base64_value(c);
        if (value < 0) return 0;
        accumulator = (accumulator << 6) | value;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            buffer[out++] = (char)((accumulator >> bits) & 0xFF);
        }
    }
    *out_data = (const unsigned char*)buffer;
    *out_length = out;
    return 1;
}

struct PyTkImageCursor {
    const unsigned char* data;
    int length;
    int pos;
};

static void py_tk_image_skip_space(struct PyTkImageCursor* cursor) {
    while (cursor->pos < cursor->length) {
        int c = cursor->data[cursor->pos];
        if (c == '#') {
            while (cursor->pos < cursor->length &&
                   cursor->data[cursor->pos] != '\n') {
                ++cursor->pos;
            }
        } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            ++cursor->pos;
        } else {
            break;
        }
    }
}

static int py_tk_image_read_int(struct PyTkImageCursor* cursor, int* value) {
    py_tk_image_skip_space(cursor);
    if (cursor->pos >= cursor->length ||
        cursor->data[cursor->pos] < '0' ||
        cursor->data[cursor->pos] > '9') {
        return 0;
    }
    int result = 0;
    while (cursor->pos < cursor->length &&
           cursor->data[cursor->pos] >= '0' &&
           cursor->data[cursor->pos] <= '9') {
        result = result * 10 + (cursor->data[cursor->pos] - '0');
        ++cursor->pos;
    }
    *value = result;
    return 1;
}

// Parse P1..P6 Netpbm data into the image. foreground/background are
// used for bitmap (1-bit) sources; background alpha 0 stays clear.
static int py_tk_parse_netpbm(struct PyObj* image,
                              const unsigned char* data, int length,
                              unsigned int foreground,
                              unsigned int background, int line) {
    if (length < 2 || data[0] != 'P' || data[1] < '1' || data[1] > '6') {
        return 0;
    }
    int format = data[1] - '0';
    struct PyTkImageCursor cursor;
    cursor.data = data;
    cursor.length = length;
    cursor.pos = 2;
    int width = 0;
    int height = 0;
    int maxval = 1;
    if (!py_tk_image_read_int(&cursor, &width) ||
        !py_tk_image_read_int(&cursor, &height)) {
        py_set_error("TclError", "bad image header", line);
        return -1;
    }
    if (format != 1 && format != 4) {
        if (!py_tk_image_read_int(&cursor, &maxval) || maxval < 1 ||
            maxval > 65535) {
            py_set_error("TclError", "bad image maxval", line);
            return -1;
        }
    }
    if (!py_tk_image_alloc(image, width, height, line)) return -1;
    int binary = format >= 4;
    if (binary) {
        // One whitespace byte separates header from raster.
        if (cursor.pos < cursor.length) ++cursor.pos;
    }
    int channels = format == 3 || format == 6 ? 3 : 1;
    int bytes_per_sample = maxval > 255 ? 2 : 1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned int argb;
            if (format == 1 || format == 4) {
                int bit;
                if (format == 1) {
                    int value = 0;
                    if (!py_tk_image_read_int(&cursor, &value)) value = 0;
                    bit = value != 0;
                } else {
                    int byte_index = y * ((width + 7) / 8) + x / 8;
                    int offset = cursor.pos + byte_index;
                    bit = offset < cursor.length &&
                          (cursor.data[offset] & (0x80 >> (x % 8))) != 0;
                }
                argb = bit ? foreground : background;
            } else {
                int sample[3] = {0, 0, 0};
                for (int c = 0; c < channels; ++c) {
                    if (binary) {
                        int value = 0;
                        for (int b = 0; b < bytes_per_sample; ++b) {
                            value = value * 256 +
                                    (cursor.pos < cursor.length
                                         ? cursor.data[cursor.pos++]
                                         : 0);
                        }
                        sample[c] = value;
                    } else {
                        int value = 0;
                        if (!py_tk_image_read_int(&cursor, &value)) {
                            value = 0;
                        }
                        sample[c] = value;
                    }
                    sample[c] = sample[c] * 255 / maxval;
                    if (sample[c] > 255) sample[c] = 255;
                }
                if (channels == 1) sample[1] = sample[2] = sample[0];
                argb = 0xFF000000u | ((unsigned int)sample[0] << 16) |
                       ((unsigned int)sample[1] << 8) |
                       (unsigned int)sample[2];
            }
            py_tk_image_set_pixel(image, x, y, argb);
        }
    }
    return 1;
}

// Parse XBM text ("#define name_width 16" ... "static unsigned char
// name_bits[] = { 0x.., };"). Bits are LSB-first per byte.
static int py_tk_parse_xbm(struct PyObj* image, const unsigned char* data,
                           int length, unsigned int foreground,
                           unsigned int background, int line) {
    // Find _width / _height numbers and the bits array.
    int width = 0;
    int height = 0;
    int bits_start = -1;
    for (int i = 0; i + 6 < length; ++i) {
        if (data[i] == '_' && data[i + 1] == 'w' && data[i + 2] == 'i' &&
            data[i + 3] == 'd' && data[i + 4] == 't' &&
            data[i + 5] == 'h') {
            struct PyTkImageCursor cursor = {data, length, i + 6};
            py_tk_image_read_int(&cursor, &width);
        }
        if (data[i] == '_' && data[i + 1] == 'h' && data[i + 2] == 'e' &&
            data[i + 3] == 'i' && data[i + 4] == 'g' &&
            data[i + 5] == 'h' && i + 6 < length && data[i + 6] == 't') {
            struct PyTkImageCursor cursor = {data, length, i + 7};
            py_tk_image_read_int(&cursor, &height);
        }
        if (data[i] == '{' && bits_start < 0) bits_start = i + 1;
    }
    if (width <= 0 || height <= 0 || bits_start < 0) return 0;
    if (!py_tk_image_alloc(image, width, height, line)) return -1;
    int bytes_per_row = (width + 7) / 8;
    int byte_index = 0;
    int i = bits_start;
    while (i < length && byte_index < bytes_per_row * height) {
        // Skip to a hex or decimal number.
        while (i < length &&
               !((data[i] >= '0' && data[i] <= '9'))) {
            if (data[i] == '}') break;
            ++i;
        }
        if (i >= length || data[i] == '}') break;
        int value = 0;
        if (data[i] == '0' && i + 1 < length &&
            (data[i + 1] == 'x' || data[i + 1] == 'X')) {
            i += 2;
            while (i < length) {
                int c = data[i];
                int digit;
                if (c >= '0' && c <= '9') digit = c - '0';
                else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
                else break;
                value = value * 16 + digit;
                ++i;
            }
        } else {
            while (i < length && data[i] >= '0' && data[i] <= '9') {
                value = value * 10 + (data[i] - '0');
                ++i;
            }
        }
        int row = byte_index / bytes_per_row;
        int col_byte = byte_index % bytes_per_row;
        for (int bit = 0; bit < 8; ++bit) {
            int x = col_byte * 8 + bit;
            if (x < width) {
                py_tk_image_set_pixel(
                    image, x, row,
                    (value & (1 << bit)) ? foreground : background);
            }
        }
        ++byte_index;
    }
    return 1;
}

// Classic Tk built-in bitmaps, drawn as simple real patterns/icons.
static int py_tk_builtin_bitmap(struct PyObj* image, const char* name,
                                unsigned int foreground,
                                unsigned int background, int line) {
    int size = 32;
    int kind = -1; // 0..3 gray levels, 4 error, 5 info, 6 question,
                   // 7 warning, 8 hourglass
    if (py_streq(name, "gray75")) kind = 0;
    else if (py_streq(name, "gray50")) kind = 1;
    else if (py_streq(name, "gray25")) kind = 2;
    else if (py_streq(name, "gray12")) kind = 3;
    else if (py_streq(name, "error")) kind = 4;
    else if (py_streq(name, "info")) kind = 5;
    else if (py_streq(name, "question") || py_streq(name, "questhead")) {
        kind = 6;
    } else if (py_streq(name, "warning")) kind = 7;
    else if (py_streq(name, "hourglass")) kind = 8;
    if (kind < 0) return 0;
    if (kind <= 3) size = 16;
    if (!py_tk_image_alloc(image, size, size, line)) return -1;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int on = 0;
            if (kind <= 3) {
                int step = kind == 0 ? 1 : kind == 1 ? 2 : kind == 2 ? 2 : 3;
                on = ((x + y * (kind == 2 ? 1 : 0)) % (step + 1)) != 0;
                if (kind == 1) on = (x + y) % 2 == 0;
                if (kind == 3) on = x % 3 == 0 && y % 3 == 0;
            } else {
                int cx = x - size / 2;
                int cy = y - size / 2;
                int dist2 = cx * cx + cy * cy;
                if (kind == 7) {
                    // Triangle outline with a stem.
                    on = (y > 4 && y < size - 4 &&
                          (x == size / 2 - (y - 4) / 2 ||
                           x == size / 2 + (y - 4) / 2 ||
                           y == size - 5)) ||
                         (x >= size / 2 - 1 && x <= size / 2 + 1 &&
                          ((y >= 13 && y <= 21) || y == 25));
                } else if (kind == 8) {
                    on = y == 3 || y == size - 4 ||
                         (y > 3 && y < size - 4 &&
                          (x == 6 + (y - 3) / 2 ||
                           x == size - 7 - (y - 3) / 2));
                } else {
                    // Circle outline plus a glyph-ish mark.
                    on = dist2 > 13 * 13 && dist2 <= 15 * 15;
                    if (kind == 4) {
                        on = on || (x >= size / 2 - 2 && x <= size / 2 + 2 &&
                                    ((y - x > -3 && y - x < 3) ||
                                     (x + y > size - 3 && x + y < size + 3)));
                    } else if (kind == 5) {
                        on = on || (x >= size / 2 - 1 && x <= size / 2 + 1 &&
                                    (y == 9 || (y >= 13 && y <= 23)));
                    } else {
                        on = on || (y >= 8 && y <= 15 && x >= 12 &&
                                    x <= 20 && (y == 8 || x == 20 ||
                                                y == 15)) ||
                             (x >= size / 2 - 1 && x <= size / 2 + 1 &&
                              (y == 19 || y == 24));
                    }
                }
            }
            py_tk_image_set_pixel(image, x, y, on ? foreground : background);
        }
    }
    return 1;
}

static PyValue py_tk_new_image(int is_bitmap, PyValue* args, int argc,
                               struct PyName* kw_names, PyValue* kw_values,
                               int kw_count, int line) {
    PyValue value = py_tk_new_widget(PY_TK_IMAGE, args, argc, kw_names,
                                     kw_values, kw_count, line);
    if (py_error) return py_none();
    struct PyObj* image = value.o;
    py_tk_opt_set(image, "_image_kind", py_str(is_bitmap ? "bitmap"
                                                         : "photo"));
    unsigned int foreground = py_tk_color(
        py_tk_opt_get(image, "foreground"), 0xFF000000u);
    PyValue bg_value = py_tk_opt_get(image, "background");
    unsigned int background =
        bg_value.type == PY_T_NONE ? 0u : py_tk_color(bg_value, 0u);
    py_tk_opt_set(image, "_bitmap_fg", py_int((py_i64)foreground));
    py_tk_opt_set(image, "_bitmap_bg", py_int((py_i64)background));

    PyValue data_value = py_none();
    PyValue file_value = py_none();
    int has_data = py_kw_find(kw_names, kw_values, kw_count, "data",
                              &data_value) &&
                   data_value.type == PY_T_STR && data_value.o->length > 0;
    int has_file = py_kw_find(kw_names, kw_values, kw_count, "file",
                              &file_value) &&
                   file_value.type == PY_T_STR && file_value.o->length > 0;
    const unsigned char* data = PY_NONE;
    int length = 0;
    if (has_file) {
        if (!py_tk_read_file(file_value.o->text, &data, &length, line)) {
            return py_none();
        }
    } else if (has_data) {
        data = (const unsigned char*)data_value.o->text;
        length = data_value.o->length;
    }
    if (data != PY_NONE) {
        int parsed = py_tk_parse_netpbm(image, data, length, foreground,
                                        background, line);
        if (parsed < 0) return py_none();
        if (!parsed && is_bitmap) {
            parsed = py_tk_parse_xbm(image, data, length, foreground,
                                     background, line);
            if (parsed < 0) return py_none();
        }
        if (!parsed) {
            // Tk data= is commonly base64.
            const unsigned char* decoded = PY_NONE;
            int decoded_length = 0;
            if (py_tk_base64_decode(data, length, &decoded,
                                    &decoded_length)) {
                parsed = py_tk_parse_netpbm(image, decoded, decoded_length,
                                            foreground, background, line);
                if (parsed < 0) return py_none();
                if (!parsed && is_bitmap) {
                    parsed = py_tk_parse_xbm(image, decoded, decoded_length,
                                             foreground, background, line);
                    if (parsed < 0) return py_none();
                }
            }
        }
        if (!parsed && is_bitmap && has_data) {
            parsed = py_tk_builtin_bitmap(image, data_value.o->text,
                                          foreground, background, line);
            if (parsed < 0) return py_none();
        }
        if (!parsed) {
            py_set_error("TclError",
                         is_bitmap
                             ? "couldn't recognize bitmap data (XBM/PBM)"
                             : "couldn't recognize image data (PPM/PGM)",
                         line);
            return py_none();
        }
        return value;
    }
    // Named built-in bitmap via bitmap=/name= style options is handled
    // by Label/Button; an empty image honours width=/height=.
    int width = py_tk_opt_int(image, "width", 0);
    int height = py_tk_opt_int(image, "height", 0);
    if (!py_tk_image_alloc(image, width, height, line)) return py_none();
    return value;
}

// subsample/zoom/copy: build a new image sampling this one.
static PyValue py_tk_image_transform(struct PyObj* source, int zoom_x,
                                     int zoom_y, int sub_x, int sub_y,
                                     int line) {
    if (zoom_x < 1) zoom_x = 1;
    if (zoom_y < 1) zoom_y = 1;
    if (sub_x < 1) sub_x = 1;
    if (sub_y < 1) sub_y = 1;
    int source_w = py_tk_image_w(source);
    int source_h = py_tk_image_h(source);
    int width = (source_w + sub_x - 1) / sub_x * zoom_x;
    int height = (source_h + sub_y - 1) / sub_y * zoom_y;
    PyValue value = py_tk_new_widget(PY_TK_IMAGE, PY_NONE, 0, PY_NONE,
                                     PY_NONE, 0, line);
    if (py_error) return py_none();
    struct PyObj* image = value.o;
    py_tk_opt_set(image, "_image_kind",
                  py_str(py_tk_opt_str(source, "_image_kind", "photo")));
    py_tk_opt_set(image, "_bitmap_fg",
                  py_tk_opt_get(source, "_bitmap_fg"));
    py_tk_opt_set(image, "_bitmap_bg",
                  py_tk_opt_get(source, "_bitmap_bg"));
    if (!py_tk_image_alloc(image, width, height, line)) return py_none();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sx = (x / zoom_x) * sub_x;
            int sy = (y / zoom_y) * sub_y;
            py_tk_image_set_pixel(image, x, y,
                                  py_tk_image_pixel(source, sx, sy));
        }
    }
    return value;
}
