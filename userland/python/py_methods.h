// Method implementations for str / list / tuple / dict / set / file.
#pragma once

static int py_char_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0b' ||
           c == '\x0c';
}
static char py_char_upper(char c) {
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}
static char py_char_lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static PyValue py_str_method(PyValue self, const char* name, PyValue* args, int argc,
                             struct PyName* kw_names, PyValue* kw_values, int kw_count,
                             int line) {
    const char* text = self.o->text;
    int length = self.o->length;
    if (py_streq(name, "upper") || py_streq(name, "lower") ||
        py_streq(name, "capitalize") || py_streq(name, "title") ||
        py_streq(name, "swapcase")) {
        char* out = (char*)py_alloc(length + 1);
        int word_start = 1;
        for (int i = 0; i < length; ++i) {
            char c = text[i];
            if (py_streq(name, "upper")) out[i] = py_char_upper(c);
            else if (py_streq(name, "lower")) out[i] = py_char_lower(c);
            else if (py_streq(name, "capitalize")) {
                out[i] = i == 0 ? py_char_upper(c) : py_char_lower(c);
            } else if (py_streq(name, "title")) {
                int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
                out[i] = alpha ? (word_start ? py_char_upper(c) : py_char_lower(c)) : c;
                word_start = !alpha;
            } else {
                out[i] = c >= 'a' && c <= 'z' ? py_char_upper(c) : py_char_lower(c);
            }
        }
        out[length] = '\0';
        return py_strn(out, length);
    }
    if (py_streq(name, "strip") || py_streq(name, "lstrip") ||
        py_streq(name, "rstrip")) {
        const char* chars = PY_NONE;
        int chars_len = 0;
        if (argc > 0 && args[0].type == PY_T_STR) {
            chars = args[0].o->text;
            chars_len = args[0].o->length;
        }
        int start = 0;
        int end = length;
        if (!py_streq(name, "rstrip")) {
            while (start < end) {
                char c = text[start];
                int strip = chars == PY_NONE ? py_char_is_space(c) : 0;
                for (int k = 0; k < chars_len; ++k) if (chars[k] == c) strip = 1;
                if (!strip) break;
                ++start;
            }
        }
        if (!py_streq(name, "lstrip")) {
            while (end > start) {
                char c = text[end - 1];
                int strip = chars == PY_NONE ? py_char_is_space(c) : 0;
                for (int k = 0; k < chars_len; ++k) if (chars[k] == c) strip = 1;
                if (!strip) break;
                --end;
            }
        }
        return py_strn(text + start, end - start);
    }
    if (py_streq(name, "split") || py_streq(name, "rsplit")) {
        PyValue out = py_new_seq(PY_T_LIST, 8);
        int maxsplit = -1;
        if (argc > 1 && py_is_number(args[1])) maxsplit = (int)args[1].i;
        PyValue kw;
        if (py_kw_find(kw_names, kw_values, kw_count, "maxsplit", &kw) &&
            py_is_number(kw)) {
            maxsplit = (int)kw.i;
        }
        if (argc == 0 || args[0].type == PY_T_NONE) {
            int i = 0;
            int splits = 0;
            while (i < length) {
                while (i < length && py_char_is_space(text[i])) ++i;
                if (i >= length) break;
                if (maxsplit >= 0 && splits >= maxsplit) {
                    py_seq_push(out, py_strn(text + i, length - i));
                    break;
                }
                int start = i;
                while (i < length && !py_char_is_space(text[i])) ++i;
                py_seq_push(out, py_strn(text + start, i - start));
                ++splits;
            }
            return out;
        }
        if (args[0].type != PY_T_STR || args[0].o->length == 0) {
            py_set_error("ValueError", "empty separator", line);
            return py_none();
        }
        const char* sep = args[0].o->text;
        int sep_len = args[0].o->length;
        if (py_streq(name, "rsplit") && maxsplit >= 0) {
            // Collect split points from the right.
            int* points = (int*)py_alloc(sizeof(int) * 256);
            int point_count = 0;
            int i = length - sep_len;
            while (i >= 0 && point_count < maxsplit && point_count < 256) {
                int equal = 1;
                for (int k = 0; k < sep_len; ++k) {
                    if (text[i + k] != sep[k]) equal = 0;
                }
                if (equal) {
                    points[point_count++] = i;
                    i -= sep_len;
                } else {
                    --i;
                }
            }
            int start = 0;
            for (int p = point_count - 1; p >= 0; --p) {
                py_seq_push(out, py_strn(text + start, points[p] - start));
                start = points[p] + sep_len;
            }
            py_seq_push(out, py_strn(text + start, length - start));
            return out;
        }
        int start = 0;
        int splits = 0;
        int i = 0;
        while (i + sep_len <= length) {
            int equal = 1;
            for (int k = 0; k < sep_len; ++k) {
                if (text[i + k] != sep[k]) equal = 0;
            }
            if (equal && (maxsplit < 0 || splits < maxsplit)) {
                py_seq_push(out, py_strn(text + start, i - start));
                i += sep_len;
                start = i;
                ++splits;
            } else {
                ++i;
            }
        }
        py_seq_push(out, py_strn(text + start, length - start));
        return out;
    }
    if (py_streq(name, "splitlines")) {
        PyValue out = py_new_seq(PY_T_LIST, 8);
        int start = 0;
        for (int i = 0; i < length; ++i) {
            if (text[i] == '\n') {
                int end = i;
                if (end > start && text[end - 1] == '\r') --end;
                py_seq_push(out, py_strn(text + start, end - start));
                start = i + 1;
            }
        }
        if (start < length) py_seq_push(out, py_strn(text + start, length - start));
        return out;
    }
    if (py_streq(name, "join")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue items = py_iterate(args[0], line);
        if (py_error) return py_none();
        int total = 0;
        for (int i = 0; i < items.o->count; ++i) {
            if (items.o->items[i].type != PY_T_STR) {
                py_set_error("TypeError", "sequence item: expected str instance", line);
                return py_none();
            }
            total += items.o->items[i].o->length + length;
        }
        char* out = (char*)py_alloc(total + 1);
        int pos = 0;
        for (int i = 0; i < items.o->count; ++i) {
            if (i > 0) {
                for (int k = 0; k < length; ++k) out[pos++] = text[k];
            }
            for (int k = 0; k < items.o->items[i].o->length; ++k) {
                out[pos++] = items.o->items[i].o->text[k];
            }
        }
        out[pos] = '\0';
        return py_strn(out, pos);
    }
    if (py_streq(name, "replace")) {
        if (!py_check_argc(name, argc, 2, 3, line)) return py_none();
        if (args[0].type != PY_T_STR || args[1].type != PY_T_STR) {
            py_set_error("TypeError", "replace() arguments must be strings", line);
            return py_none();
        }
        int limit = argc > 2 && py_is_number(args[2]) ? (int)args[2].i : -1;
        const char* old = args[0].o->text;
        int old_len = args[0].o->length;
        const char* replacement = args[1].o->text;
        int repl_len = args[1].o->length;
        if (old_len == 0) return self;
        char* out = (char*)py_alloc(length * (repl_len + 1) + 1024);
        int pos = 0;
        int i = 0;
        int done = 0;
        while (i < length) {
            int equal = i + old_len <= length && (limit < 0 || done < limit);
            for (int k = 0; equal && k < old_len; ++k) {
                if (text[i + k] != old[k]) equal = 0;
            }
            if (equal) {
                for (int k = 0; k < repl_len; ++k) out[pos++] = replacement[k];
                i += old_len;
                ++done;
            } else {
                out[pos++] = text[i++];
            }
        }
        out[pos] = '\0';
        return py_strn(out, pos);
    }
    if (py_streq(name, "startswith") || py_streq(name, "endswith")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue prefixes = args[0].type == PY_T_TUPLE ? args[0] : py_new_seq(PY_T_TUPLE, 1);
        if (args[0].type != PY_T_TUPLE) py_seq_push(prefixes, args[0]);
        for (int p = 0; p < prefixes.o->count; ++p) {
            PyValue prefix = prefixes.o->items[p];
            if (prefix.type != PY_T_STR) continue;
            if (prefix.o->length > length) continue;
            int offset = py_streq(name, "startswith") ? 0 : length - prefix.o->length;
            int equal = 1;
            for (int k = 0; k < prefix.o->length; ++k) {
                if (text[offset + k] != prefix.o->text[k]) equal = 0;
            }
            if (equal) return py_bool(1);
        }
        return py_bool(0);
    }
    if (py_streq(name, "find") || py_streq(name, "rfind") ||
        py_streq(name, "index") || py_streq(name, "count")) {
        if (!py_check_argc(name, argc, 1, 3, line)) return py_none();
        if (args[0].type != PY_T_STR) {
            py_set_error("TypeError", "argument must be a string", line);
            return py_none();
        }
        const char* sub = args[0].o->text;
        int sub_len = args[0].o->length;
        int start = argc > 1 && py_is_number(args[1]) ? (int)args[1].i : 0;
        int end = argc > 2 && py_is_number(args[2]) ? (int)args[2].i : length;
        if (start < 0) start += length;
        if (end < 0) end += length;
        if (start < 0) start = 0;
        if (end > length) end = length;
        int found = -1;
        int count = 0;
        for (int i = start; i + sub_len <= end; ++i) {
            int equal = 1;
            for (int k = 0; k < sub_len; ++k) {
                if (text[i + k] != sub[k]) equal = 0;
            }
            if (equal) {
                if (found < 0 || py_streq(name, "rfind")) found = i;
                ++count;
                if (sub_len > 0 && py_streq(name, "count")) i += sub_len - 1;
            }
        }
        if (py_streq(name, "count")) return py_int(count);
        if (found < 0 && py_streq(name, "index")) {
            py_set_error("ValueError", "substring not found", line);
            return py_none();
        }
        return py_int(found);
    }
    if (py_streq(name, "format")) {
        // {} {0} {name} with optional :spec handled for .Nf / width.
        char* out = (char*)py_alloc(8192);
        int pos = 0;
        int auto_index = 0;
        for (int i = 0; i < length; ++i) {
            if (text[i] == '{' && i + 1 < length && text[i + 1] == '{') {
                if (pos < 8190) out[pos++] = '{';
                ++i;
                continue;
            }
            if (text[i] == '}' && i + 1 < length && text[i + 1] == '}') {
                if (pos < 8190) out[pos++] = '}';
                ++i;
                continue;
            }
            if (text[i] != '{') {
                if (pos < 8190) out[pos++] = text[i];
                continue;
            }
            int j = i + 1;
            while (j < length && text[j] != '}') ++j;
            if (j >= length) {
                py_set_error("ValueError", "single '{' encountered in format string",
                             line);
                return py_none();
            }
            // Split field name and spec.
            int colon = -1;
            for (int k = i + 1; k < j; ++k) {
                if (text[k] == ':') { colon = k; break; }
            }
            int field_end = colon >= 0 ? colon : j;
            PyValue value;
            int have = 0;
            if (field_end == i + 1) {
                if (auto_index < argc) {
                    value = args[auto_index++];
                    have = 1;
                }
            } else {
                int all_digits = 1;
                int index = 0;
                for (int k = i + 1; k < field_end; ++k) {
                    if (!py_is_digit(text[k])) all_digits = 0;
                    else index = index * 10 + (text[k] - '0');
                }
                if (all_digits) {
                    if (index < argc) {
                        value = args[index];
                        have = 1;
                    }
                } else if (py_kw_find(kw_names, kw_values, kw_count, "", &value)) {
                    have = 0;
                } else {
                    for (int k = 0; k < kw_count; ++k) {
                        if (kw_names[k].length == field_end - (i + 1)) {
                            int equal = 1;
                            for (int c = 0; c < kw_names[k].length; ++c) {
                                if (kw_names[k].text[c] != text[i + 1 + c]) equal = 0;
                            }
                            if (equal) {
                                value = kw_values[k];
                                have = 1;
                            }
                        }
                    }
                }
            }
            if (!have) {
                py_set_error("IndexError", "replacement index out of range", line);
                return py_none();
            }
            PyValue piece;
            if (colon >= 0 && colon + 1 < j) {
                struct PyNode* format_node = py_node_new(PY_NODE_FORMAT, line);
                py_node_add_name(format_node, text + colon + 1, j - colon - 1);
                // Reuse the f-string spec logic by evaluating a literal.
                struct PyNode* lit = py_node_new(PY_NODE_LIT, line);
                lit->literal = value;
                py_node_add(format_node, lit);
                piece = py_eval(format_node, py_current_env);
                if (py_error) return py_none();
            } else {
                piece = py_to_str(value);
            }
            for (int k = 0; k < piece.o->length && pos < 8190; ++k) {
                out[pos++] = piece.o->text[k];
            }
            i = j;
        }
        out[pos] = '\0';
        return py_strn(out, pos);
    }
    if (py_streq(name, "zfill") || py_streq(name, "center") ||
        py_streq(name, "ljust") || py_streq(name, "rjust")) {
        if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
        int width = py_is_number(args[0]) ? (int)args[0].i : 0;
        char fill = py_streq(name, "zfill") ? '0' : ' ';
        if (argc > 1 && args[1].type == PY_T_STR && args[1].o->length > 0) {
            fill = args[1].o->text[0];
        }
        if (width <= length) return self;
        char* out = (char*)py_alloc(width + 1);
        int pad = width - length;
        int left_pad = 0;
        if (py_streq(name, "rjust") || py_streq(name, "zfill")) left_pad = pad;
        else if (py_streq(name, "center")) left_pad = pad / 2;
        int pos = 0;
        int start = 0;
        if (py_streq(name, "zfill") && length > 0 &&
            (text[0] == '-' || text[0] == '+')) {
            out[pos++] = text[0];
            start = 1;
        }
        for (int k = 0; k < left_pad; ++k) out[pos++] = fill;
        for (int k = start; k < length; ++k) out[pos++] = text[k];
        while (pos < width) out[pos++] = fill;
        out[pos] = '\0';
        return py_strn(out, pos);
    }
    if (py_streq(name, "isdigit") || py_streq(name, "isalpha") ||
        py_streq(name, "isalnum") || py_streq(name, "isspace") ||
        py_streq(name, "isupper") || py_streq(name, "islower")) {
        if (length == 0) return py_bool(0);
        int has_alpha = 0;
        for (int i = 0; i < length; ++i) {
            char c = text[i];
            int digit = py_is_digit(c);
            int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            if (alpha) has_alpha = 1;
            if (py_streq(name, "isdigit") && !digit) return py_bool(0);
            if (py_streq(name, "isalpha") && !alpha) return py_bool(0);
            if (py_streq(name, "isalnum") && !digit && !alpha) return py_bool(0);
            if (py_streq(name, "isspace") && !py_char_is_space(c)) return py_bool(0);
            if (py_streq(name, "isupper") && c >= 'a' && c <= 'z') return py_bool(0);
            if (py_streq(name, "islower") && c >= 'A' && c <= 'Z') return py_bool(0);
        }
        if ((py_streq(name, "isupper") || py_streq(name, "islower")) && !has_alpha) {
            return py_bool(0);
        }
        return py_bool(1);
    }
    if (py_streq(name, "partition")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue out = py_new_seq(PY_T_TUPLE, 3);
        if (args[0].type != PY_T_STR || args[0].o->length == 0) {
            py_set_error("ValueError", "empty separator", line);
            return py_none();
        }
        int sep_len = args[0].o->length;
        for (int i = 0; i + sep_len <= length; ++i) {
            int equal = 1;
            for (int k = 0; k < sep_len; ++k) {
                if (text[i + k] != args[0].o->text[k]) equal = 0;
            }
            if (equal) {
                py_seq_push(out, py_strn(text, i));
                py_seq_push(out, args[0]);
                py_seq_push(out, py_strn(text + i + sep_len, length - i - sep_len));
                return out;
            }
        }
        py_seq_push(out, self);
        py_seq_push(out, py_str(""));
        py_seq_push(out, py_str(""));
        return out;
    }
    if (py_streq(name, "removeprefix") || py_streq(name, "removesuffix")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        if (args[0].type != PY_T_STR) return self;
        int n = args[0].o->length;
        if (n > length) return self;
        int offset = py_streq(name, "removeprefix") ? 0 : length - n;
        int equal = 1;
        for (int k = 0; k < n; ++k) {
            if (text[offset + k] != args[0].o->text[k]) equal = 0;
        }
        if (!equal) return self;
        if (py_streq(name, "removeprefix")) return py_strn(text + n, length - n);
        return py_strn(text, length - n);
    }
    py_set_error("AttributeError", "unknown string method", line);
    return py_none();
}

static PyValue py_seq_method(PyValue self, const char* name, PyValue* args, int argc,
                             struct PyName* kw_names, PyValue* kw_values,
                             int kw_count, int line) {
    int is_list = self.type == PY_T_LIST;
    if (py_streq(name, "append")) {
        if (!is_list || !py_check_argc(name, argc, 1, 1, line)) return py_none();
        py_seq_push(self, args[0]);
        return py_none();
    }
    if (py_streq(name, "extend")) {
        if (!is_list || !py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue items = py_iterate(args[0], line);
        if (py_error) return py_none();
        int count = items.o->count;
        for (int i = 0; i < count; ++i) py_seq_push(self, items.o->items[i]);
        return py_none();
    }
    if (py_streq(name, "insert")) {
        if (!is_list || !py_check_argc(name, argc, 2, 2, line)) return py_none();
        py_i64 index = py_is_number(args[0]) ? args[0].i : 0;
        if (index < 0) index += self.o->count;
        if (index < 0) index = 0;
        if (index > self.o->count) index = self.o->count;
        py_seq_reserve(self.o, self.o->count + 1);
        for (py_i64 i = self.o->count; i > index; --i) {
            self.o->items[i] = self.o->items[i - 1];
        }
        self.o->items[index] = args[1];
        self.o->count++;
        return py_none();
    }
    if (py_streq(name, "pop")) {
        if (!is_list) return py_none();
        if (self.o->count == 0) {
            py_set_error("IndexError", "pop from empty list", line);
            return py_none();
        }
        py_i64 index = argc > 0 && py_is_number(args[0]) ? args[0].i
                                                          : self.o->count - 1;
        if (index < 0) index += self.o->count;
        if (index < 0 || index >= self.o->count) {
            py_set_error("IndexError", "pop index out of range", line);
            return py_none();
        }
        PyValue value = self.o->items[index];
        for (py_i64 i = index; i + 1 < self.o->count; ++i) {
            self.o->items[i] = self.o->items[i + 1];
        }
        self.o->count--;
        return value;
    }
    if (py_streq(name, "remove")) {
        if (!is_list || !py_check_argc(name, argc, 1, 1, line)) return py_none();
        for (int i = 0; i < self.o->count; ++i) {
            if (py_values_equal(self.o->items[i], args[0], 0)) {
                for (int k = i; k + 1 < self.o->count; ++k) {
                    self.o->items[k] = self.o->items[k + 1];
                }
                self.o->count--;
                return py_none();
            }
        }
        py_set_error("ValueError", "list.remove(x): x not in list", line);
        return py_none();
    }
    if (py_streq(name, "index")) {
        if (!py_check_argc(name, argc, 1, 3, line)) return py_none();
        int start = argc > 1 && py_is_number(args[1]) ? (int)args[1].i : 0;
        int end = argc > 2 && py_is_number(args[2]) ? (int)args[2].i : self.o->count;
        if (start < 0) start += self.o->count;
        if (end < 0) end += self.o->count;
        if (start < 0) start = 0;
        if (end > self.o->count) end = self.o->count;
        for (int i = start; i < end; ++i) {
            if (py_values_equal(self.o->items[i], args[0], 0)) return py_int(i);
        }
        py_set_error("ValueError", "value is not in list", line);
        return py_none();
    }
    if (py_streq(name, "count")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        int count = 0;
        for (int i = 0; i < self.o->count; ++i) {
            if (py_values_equal(self.o->items[i], args[0], 0)) ++count;
        }
        return py_int(count);
    }
    if (py_streq(name, "sort")) {
        if (!is_list) return py_none();
        PyValue key = py_none();
        PyValue reverse = py_none();
        py_kw_find(kw_names, kw_values, kw_count, "key", &key);
        py_kw_find(kw_names, kw_values, kw_count, "reverse", &reverse);
        py_sort_list(self, key, py_truthy(reverse), line);
        return py_none();
    }
    if (py_streq(name, "reverse")) {
        if (!is_list) return py_none();
        for (int i = 0; i < self.o->count / 2; ++i) {
            PyValue tmp = self.o->items[i];
            self.o->items[i] = self.o->items[self.o->count - 1 - i];
            self.o->items[self.o->count - 1 - i] = tmp;
        }
        return py_none();
    }
    if (py_streq(name, "copy")) {
        PyValue out = py_new_seq(self.type, self.o->count);
        for (int i = 0; i < self.o->count; ++i) py_seq_push(out, self.o->items[i]);
        return out;
    }
    if (py_streq(name, "clear")) {
        if (is_list) self.o->count = 0;
        return py_none();
    }
    py_set_error("AttributeError", "unknown sequence method", line);
    return py_none();
}

static PyValue py_dict_method(PyValue self, const char* name, PyValue* args, int argc,
                              struct PyName* kw_names, PyValue* kw_values,
                              int kw_count, int line) {
    (void)kw_names; (void)kw_values; (void)kw_count;
    if (py_streq(name, "get")) {
        if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
        int index = py_dict_find(self, args[0]);
        if (index >= 0) return self.o->dict_vals[index];
        return argc > 1 ? args[1] : py_none();
    }
    if (py_streq(name, "keys") || py_streq(name, "values") ||
        py_streq(name, "items")) {
        PyValue out = py_new_seq(PY_T_LIST, self.o->count);
        for (int i = 0; i < self.o->count; ++i) {
            if (py_streq(name, "keys")) {
                py_seq_push(out, self.o->items[i]);
            } else if (py_streq(name, "values")) {
                py_seq_push(out, self.o->dict_vals[i]);
            } else {
                PyValue pair = py_new_seq(PY_T_TUPLE, 2);
                py_seq_push(pair, self.o->items[i]);
                py_seq_push(pair, self.o->dict_vals[i]);
                py_seq_push(out, pair);
            }
        }
        return out;
    }
    if (py_streq(name, "pop")) {
        if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
        int index = py_dict_find(self, args[0]);
        if (index < 0) {
            if (argc > 1) return args[1];
            py_set_error("KeyError", "key not found", line);
            return py_none();
        }
        PyValue value = self.o->dict_vals[index];
        for (int i = index; i + 1 < self.o->count; ++i) {
            self.o->items[i] = self.o->items[i + 1];
            self.o->dict_vals[i] = self.o->dict_vals[i + 1];
        }
        self.o->count--;
        return value;
    }
    if (py_streq(name, "setdefault")) {
        if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
        int index = py_dict_find(self, args[0]);
        if (index >= 0) return self.o->dict_vals[index];
        PyValue value = argc > 1 ? args[1] : py_none();
        py_dict_set(self, args[0], value);
        return value;
    }
    if (py_streq(name, "update")) {
        if (argc > 0) {
            if (args[0].type == PY_T_DICT) {
                for (int i = 0; i < args[0].o->count; ++i) {
                    py_dict_set(self, args[0].o->items[i], args[0].o->dict_vals[i]);
                }
            } else {
                PyValue items = py_iterate(args[0], line);
                if (py_error) return py_none();
                for (int i = 0; i < items.o->count; ++i) {
                    PyValue pair = py_iterate(items.o->items[i], line);
                    if (py_error || pair.o->count != 2) {
                        if (!py_error) {
                            py_set_error("ValueError",
                                         "dictionary update sequence element has wrong length",
                                         line);
                        }
                        return py_none();
                    }
                    py_dict_set(self, pair.o->items[0], pair.o->items[1]);
                }
            }
        }
        for (int i = 0; i < kw_count; ++i) {
            py_dict_set(self, py_strn(kw_names[i].text, kw_names[i].length),
                        kw_values[i]);
        }
        return py_none();
    }
    if (py_streq(name, "copy")) {
        PyValue out = py_new_dict();
        for (int i = 0; i < self.o->count; ++i) {
            py_dict_set(out, self.o->items[i], self.o->dict_vals[i]);
        }
        return out;
    }
    if (py_streq(name, "clear")) {
        self.o->count = 0;
        return py_none();
    }
    py_set_error("AttributeError", "unknown dict method", line);
    return py_none();
}

static PyValue py_set_method(PyValue self, const char* name, PyValue* args, int argc,
                             int line) {
    if (py_streq(name, "add")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        int exists = 0;
        for (int i = 0; i < self.o->count; ++i) {
            if (py_values_equal(self.o->items[i], args[0], 0)) exists = 1;
        }
        if (!exists) py_seq_push(self, args[0]);
        return py_none();
    }
    if (py_streq(name, "discard") || py_streq(name, "remove")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        for (int i = 0; i < self.o->count; ++i) {
            if (py_values_equal(self.o->items[i], args[0], 0)) {
                for (int k = i; k + 1 < self.o->count; ++k) {
                    self.o->items[k] = self.o->items[k + 1];
                }
                self.o->count--;
                return py_none();
            }
        }
        if (py_streq(name, "remove")) {
            py_set_error("KeyError", "element not in set", line);
        }
        return py_none();
    }
    if (py_streq(name, "union") || py_streq(name, "intersection") ||
        py_streq(name, "difference")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue other = args[0].type == PY_T_SET ? args[0] : py_new_seq(PY_T_SET, 4);
        if (args[0].type != PY_T_SET) {
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            for (int i = 0; i < items.o->count; ++i) py_seq_push(other, items.o->items[i]);
        }
        const char* op = py_streq(name, "union") ? "|"
                         : py_streq(name, "intersection") ? "&" : "-";
        return py_binary(op, self, other, line);
    }
    if (py_streq(name, "issubset") || py_streq(name, "issuperset")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        PyValue other = py_iterate(args[0], line);
        if (py_error) return py_none();
        PyValue small = py_streq(name, "issubset") ? self : other;
        PyValue big = py_streq(name, "issubset") ? other : self;
        int small_count = small.type == PY_T_SET || small.type == PY_T_LIST
                              ? small.o->count : 0;
        int big_count = big.o->count;
        for (int i = 0; i < small_count; ++i) {
            int found = 0;
            for (int j = 0; j < big_count; ++j) {
                if (py_values_equal(small.o->items[i], big.o->items[j], 0)) found = 1;
            }
            if (!found) return py_bool(0);
        }
        return py_bool(1);
    }
    if (py_streq(name, "copy")) {
        PyValue out = py_new_seq(PY_T_SET, self.o->count);
        for (int i = 0; i < self.o->count; ++i) py_seq_push(out, self.o->items[i]);
        return out;
    }
    if (py_streq(name, "clear")) {
        self.o->count = 0;
        return py_none();
    }
    py_set_error("AttributeError", "unknown set method", line);
    return py_none();
}

static PyValue py_file_method(PyValue self, const char* name, PyValue* args, int argc,
                              int line) {
    if (py_streq(name, "close")) {
        if (!self.o->file_closed && py_platform != PY_NONE &&
            py_platform->file_close != PY_NONE) {
            py_platform->file_close(py_platform->ctx, self.o->file_handle);
        }
        self.o->file_closed = 1;
        return py_none();
    }
    if (py_streq(name, "flush")) return py_none();
    if (self.o->file_closed) {
        py_set_error("ValueError", "I/O operation on closed file", line);
        return py_none();
    }
    if (py_streq(name, "write")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        if (!self.o->file_writable) {
            py_set_error("OSError", "file is not open for writing", line);
            return py_none();
        }
        PyValue text = py_to_str(args[0]);
        if (py_platform == PY_NONE || py_platform->file_write == PY_NONE) {
            py_set_error("OSError", "file writing is not available", line);
            return py_none();
        }
        int written = py_platform->file_write(py_platform->ctx, self.o->file_handle,
                                              text.o->text, text.o->length);
        if (written < 0) {
            py_set_error("OSError", "write failed", line);
            return py_none();
        }
        return py_int(text.o->length);
    }
    if (py_streq(name, "read") || py_streq(name, "readline") ||
        py_streq(name, "readlines")) {
        if (py_platform == PY_NONE || py_platform->file_read == PY_NONE) {
            py_set_error("OSError", "file reading is not available", line);
            return py_none();
        }
        int limit = 65535;
        if (argc > 0 && py_is_number(args[0]) && args[0].i >= 0) {
            limit = (int)args[0].i;
            if (limit > 65535) limit = 65535;
        }
        char* buffer = (char*)py_alloc(65536);
        int total = 0;
        if (py_streq(name, "readline")) {
            while (total < limit) {
                char c;
                int n = py_platform->file_read(py_platform->ctx, self.o->file_handle,
                                               &c, 1);
                if (n <= 0) break;
                buffer[total++] = c;
                if (c == '\n') break;
            }
            return py_strn(buffer, total);
        }
        while (total < limit) {
            int n = py_platform->file_read(py_platform->ctx, self.o->file_handle,
                                           buffer + total, limit - total);
            if (n <= 0) break;
            total += n;
        }
        if (py_streq(name, "read")) return py_strn(buffer, total);
        PyValue out = py_new_seq(PY_T_LIST, 16);
        int start = 0;
        for (int i = 0; i < total; ++i) {
            if (buffer[i] == '\n') {
                py_seq_push(out, py_strn(buffer + start, i - start + 1));
                start = i + 1;
            }
        }
        if (start < total) py_seq_push(out, py_strn(buffer + start, total - start));
        return out;
    }
    py_set_error("AttributeError", "unknown file method", line);
    return py_none();
}

static PyValue py_tk_call_method(PyValue self, const char* name, PyValue* args,
                                 int argc, struct PyName* kw_names,
                                 PyValue* kw_values, int kw_count, int line);

static PyValue py_call_method(PyValue self, const char* name, PyValue* args, int argc,
                              struct PyName* kw_names, PyValue* kw_values,
                              int kw_count, int line) {
    switch (self.type) {
        case PY_T_STR:
            return py_str_method(self, name, args, argc, kw_names, kw_values,
                                 kw_count, line);
        case PY_T_LIST:
        case PY_T_TUPLE:
            return py_seq_method(self, name, args, argc, kw_names, kw_values,
                                 kw_count, line);
        case PY_T_DICT:
            return py_dict_method(self, name, args, argc, kw_names, kw_values,
                                  kw_count, line);
        case PY_T_SET:
            return py_set_method(self, name, args, argc, line);
        case PY_T_FILE:
            return py_file_method(self, name, args, argc, line);
        case PY_T_WIDGET:
            // Widget subclass instances passed as arguments (a parent
            // for pack(in_=...), a variable for config(...), ...)
            // resolve to their real widget.
            for (int i = 0; i < argc; ++i) {
                args[i] = py_resolve_widget(args[i]);
            }
            for (int i = 0; i < kw_count; ++i) {
                kw_values[i] = py_resolve_widget(kw_values[i]);
            }
            return py_tk_call_method(self, name, args, argc, kw_names,
                                     kw_values, kw_count, line);
        case PY_T_INSTANCE:
        case PY_T_CLASS:
        case PY_T_SUPER: {
            PyValue method;
            if (!py_get_attr(self, name, py_str_len(name), line, &method)) {
                return py_none();
            }
            return py_call_value(method, args, argc, kw_names, kw_values,
                                 kw_count, line);
        }
        default:
            py_set_error("AttributeError", "object has no methods", line);
            return py_none();
    }
}
