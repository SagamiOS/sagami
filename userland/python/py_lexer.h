// Tokenizer with Python-style INDENT/DEDENT/NEWLINE generation.
#pragma once

enum PyTokenKind {
    PY_TOK_EOF = 0,
    PY_TOK_NEWLINE,
    PY_TOK_INDENT,
    PY_TOK_DEDENT,
    PY_TOK_NAME,
    PY_TOK_INT,
    PY_TOK_FLOAT,
    PY_TOK_STRING,
    PY_TOK_FSTRING,
    PY_TOK_OP
};

struct PyToken {
    int kind;
    const char* text; // slice into source (name / operator / string body)
    int length;
    int line;
    py_i64 int_value;
    double float_value;
    char* string_value; // decoded string (STRING) / raw body (FSTRING)
    int string_length;
};

struct PyLexer {
    struct PyToken* tokens;
    int count;
    int capacity;
};

static void py_lex_push(struct PyLexer* lx, struct PyToken token) {
    if (lx->count >= lx->capacity) {
        int cap = lx->capacity > 0 ? lx->capacity * 2 : 256;
        struct PyToken* tokens =
            (struct PyToken*)py_alloc((int)sizeof(struct PyToken) * cap);
        for (int i = 0; i < lx->count; ++i) tokens[i] = lx->tokens[i];
        lx->tokens = tokens;
        lx->capacity = cap;
    }
    lx->tokens[lx->count++] = token;
}

static struct PyToken py_token(int kind, const char* text, int length, int line) {
    struct PyToken t;
    t.kind = kind;
    t.text = text;
    t.length = length;
    t.line = line;
    t.int_value = 0;
    t.float_value = 0;
    t.string_value = PY_NONE;
    t.string_length = 0;
    return t;
}

static int py_is_name_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
           (unsigned char)c >= 0x80;
}
static int py_is_name_char(char c) {
    return py_is_name_start(c) || (c >= '0' && c <= '9');
}
static int py_is_digit(char c) { return c >= '0' && c <= '9'; }

// Decode a quoted string body starting at src[pos] == quote.
// Returns the position just past the closing quote, or -1 on error.
static int py_lex_string(const char* src, int length, int pos, int* line,
                         char** out, int* out_length, int raw) {
    char quote = src[pos];
    int triple = pos + 2 < length && src[pos + 1] == quote && src[pos + 2] == quote;
    int i = pos + (triple ? 3 : 1);
    // Size the decode buffer by this string alone. Allocating the
    // whole remaining source per literal made parsing a large module
    // (the PyQt shim) exhaust the arena quadratically.
    int scan = i;
    while (scan < length) {
        char c = src[scan];
        if (triple) {
            if (c == quote && scan + 2 < length &&
                src[scan + 1] == quote && src[scan + 2] == quote) break;
        } else {
            if (c == quote || c == '\n') break;
        }
        if (c == '\\' && !raw && scan + 1 < length) scan += 2;
        else ++scan;
    }
    char* buffer = (char*)py_alloc(scan - i + 2);
    int n = 0;
    while (i < length) {
        char c = src[i];
        if (triple) {
            if (c == quote && i + 2 < length && src[i + 1] == quote && src[i + 2] == quote) {
                buffer[n] = '\0';
                *out = buffer;
                *out_length = n;
                return i + 3;
            }
        } else {
            if (c == quote) {
                buffer[n] = '\0';
                *out = buffer;
                *out_length = n;
                return i + 1;
            }
            if (c == '\n') break;
        }
        if (c == '\\' && !raw && i + 1 < length) {
            char esc = src[i + 1];
            i += 2;
            switch (esc) {
                case 'n': buffer[n++] = '\n'; break;
                case 't': buffer[n++] = '\t'; break;
                case 'r': buffer[n++] = '\r'; break;
                case '0': buffer[n++] = '\0'; break;
                case '\\': buffer[n++] = '\\'; break;
                case '\'': buffer[n++] = '\''; break;
                case '"': buffer[n++] = '"'; break;
                case '\n': (*line)++; break;
                case 'x': {
                    int value = 0;
                    int digits = 0;
                    while (digits < 2 && i < length) {
                        char h = src[i];
                        int d = -1;
                        if (h >= '0' && h <= '9') d = h - '0';
                        else if (h >= 'a' && h <= 'f') d = h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') d = h - 'A' + 10;
                        if (d < 0) break;
                        value = value * 16 + d;
                        ++i;
                        ++digits;
                    }
                    buffer[n++] = (char)value;
                    break;
                }
                default:
                    buffer[n++] = '\\';
                    buffer[n++] = esc;
                    break;
            }
            continue;
        }
        if (c == '\n') (*line)++;
        buffer[n++] = c;
        ++i;
    }
    py_set_error("SyntaxError", "unterminated string literal", *line);
    return -1;
}

static int py_lex_number(const char* src, int length, int pos, struct PyToken* token) {
    int i = pos;
    int is_float = 0;
    if (src[i] == '0' && i + 1 < length &&
        (src[i + 1] == 'x' || src[i + 1] == 'X' || src[i + 1] == 'o' ||
         src[i + 1] == 'O' || src[i + 1] == 'b' || src[i + 1] == 'B')) {
        int base = (src[i + 1] == 'x' || src[i + 1] == 'X') ? 16
                   : (src[i + 1] == 'o' || src[i + 1] == 'O') ? 8 : 2;
        i += 2;
        py_i64 value = 0;
        while (i < length) {
            char c = src[i];
            int d = -1;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else if (c == '_') { ++i; continue; }
            if (d < 0 || d >= base) break;
            value = value * base + d;
            ++i;
        }
        token->kind = PY_TOK_INT;
        token->int_value = value;
        token->text = src + pos;
        token->length = i - pos;
        return i;
    }
    double value = 0;
    while (i < length && (py_is_digit(src[i]) || src[i] == '_')) {
        if (src[i] != '_') value = value * 10 + (src[i] - '0');
        ++i;
    }
    if (i < length && src[i] == '.' &&
        !(i + 1 < length && src[i + 1] == '.')) {
        // Only a float when the dot is not an attribute access on an int
        // literal like `1 .bit_length()`; Python treats `1.` as float.
        is_float = 1;
        ++i;
        double scale = 0.1;
        while (i < length && (py_is_digit(src[i]) || src[i] == '_')) {
            if (src[i] != '_') {
                value += (src[i] - '0') * scale;
                scale /= 10.0;
            }
            ++i;
        }
    }
    if (i < length && (src[i] == 'e' || src[i] == 'E')) {
        int j = i + 1;
        int sign = 1;
        if (j < length && (src[j] == '+' || src[j] == '-')) {
            if (src[j] == '-') sign = -1;
            ++j;
        }
        if (j < length && py_is_digit(src[j])) {
            is_float = 1;
            int exponent = 0;
            while (j < length && py_is_digit(src[j])) {
                exponent = exponent * 10 + (src[j] - '0');
                ++j;
            }
            double factor = 1.0;
            for (int k = 0; k < exponent; ++k) factor *= 10.0;
            value = sign > 0 ? value * factor : value / factor;
            i = j;
        }
    }
    token->text = src + pos;
    token->length = i - pos;
    if (is_float) {
        token->kind = PY_TOK_FLOAT;
        token->float_value = value;
    } else {
        token->kind = PY_TOK_INT;
        token->int_value = (py_i64)value;
        // Re-read as integer to avoid double rounding for big literals.
        py_i64 int_value = 0;
        for (int k = pos; k < i; ++k) {
            if (src[k] != '_') int_value = int_value * 10 + (src[k] - '0');
        }
        token->int_value = int_value;
    }
    return i;
}

static const char* const py_operators[] = {
    "**=", "//=", "<<=", ">>=", ":=", "==", "!=", "<=", ">=", "**", "//",
    "<<", ">>", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "->",
    "+", "-", "*", "/", "%", "(", ")", "[", "]", "{", "}", ",", ":",
    ";", ".", "=", "<", ">", "&", "|", "^", "~", "@"
};

// Tokenize `source`. On success returns 1; tokens end with EOF.
static int py_lex(const char* source, struct PyLexer* lx) {
    int length = py_str_len(source);
    // Pre-size the token array: bump-arena doubling would otherwise
    // waste roughly one final array worth of arena on every parse.
    lx->capacity = length / 6 + 64;
    lx->tokens = (struct PyToken*)py_alloc(
        (int)sizeof(struct PyToken) * lx->capacity);
    lx->count = 0;
    int pos = 0;
    int line = 1;
    int indent_stack[32];
    int indent_depth = 0;
    indent_stack[0] = 0;
    int bracket_depth = 0;
    int at_line_start = 1;
    int line_has_tokens = 0;

    while (pos < length) {
        if (at_line_start && bracket_depth == 0) {
            int indent = 0;
            int scan = pos;
            while (scan < length && (source[scan] == ' ' || source[scan] == '\t')) {
                indent += source[scan] == '\t' ? 8 - (indent % 8) : 1;
                ++scan;
            }
            if (scan >= length || source[scan] == '\n' || source[scan] == '\r' ||
                source[scan] == '#') {
                // Blank / comment-only line: skip it entirely.
                while (scan < length && source[scan] != '\n') ++scan;
                if (scan < length) {
                    ++scan;
                    ++line;
                }
                pos = scan;
                continue;
            }
            if (indent > indent_stack[indent_depth]) {
                if (indent_depth >= 31) {
                    py_set_error("IndentationError", "too many indentation levels", line);
                    return 0;
                }
                indent_stack[++indent_depth] = indent;
                py_lex_push(lx, py_token(PY_TOK_INDENT, source + pos, 0, line));
            } else {
                while (indent_depth > 0 && indent < indent_stack[indent_depth]) {
                    --indent_depth;
                    py_lex_push(lx, py_token(PY_TOK_DEDENT, source + pos, 0, line));
                }
                if (indent != indent_stack[indent_depth]) {
                    py_set_error("IndentationError",
                                 "unindent does not match any outer indentation level",
                                 line);
                    return 0;
                }
            }
            pos = scan;
            at_line_start = 0;
            continue;
        }

        char c = source[pos];
        if (c == ' ' || c == '\t' || c == '\r') {
            ++pos;
            continue;
        }
        if (c == '#') {
            while (pos < length && source[pos] != '\n') ++pos;
            continue;
        }
        if (c == '\\' && pos + 1 < length && source[pos + 1] == '\n') {
            pos += 2;
            ++line;
            continue;
        }
        if (c == '\n') {
            ++pos;
            ++line;
            if (bracket_depth == 0) {
                if (line_has_tokens) {
                    py_lex_push(lx, py_token(PY_TOK_NEWLINE, source + pos, 0, line - 1));
                }
                line_has_tokens = 0;
                at_line_start = 1;
            }
            continue;
        }

        line_has_tokens = 1;

        // String prefixes: r, b (treated as str), f, and combinations.
        int prefix_f = 0;
        int prefix_r = 0;
        int prefix_len = 0;
        if ((c == 'f' || c == 'F' || c == 'r' || c == 'R' || c == 'b' || c == 'B') &&
            pos + 1 < length &&
            (source[pos + 1] == '"' || source[pos + 1] == '\'' ||
             ((source[pos + 1] == 'f' || source[pos + 1] == 'F' ||
               source[pos + 1] == 'r' || source[pos + 1] == 'R') &&
              pos + 2 < length &&
              (source[pos + 2] == '"' || source[pos + 2] == '\'')))) {
            for (int k = 0; k < 2 && pos + k < length; ++k) {
                char p = source[pos + k];
                if (p == 'f' || p == 'F') { prefix_f = 1; prefix_len = k + 1; }
                else if (p == 'r' || p == 'R') { prefix_r = 1; prefix_len = k + 1; }
                else if (p == 'b' || p == 'B') { prefix_len = k + 1; }
                else break;
            }
        }
        if (source[pos + prefix_len] == '"' || source[pos + prefix_len] == '\'') {
            char* decoded = PY_NONE;
            int decoded_length = 0;
            int start_line = line;
            int next = py_lex_string(source, length, pos + prefix_len, &line,
                                     &decoded, &decoded_length, prefix_r);
            if (next < 0) return 0;
            struct PyToken token = py_token(prefix_f ? PY_TOK_FSTRING : PY_TOK_STRING,
                                            source + pos, next - pos, start_line);
            token.string_value = decoded;
            token.string_length = decoded_length;
            py_lex_push(lx, token);
            pos = next;
            continue;
        }

        if (py_is_name_start(c)) {
            int start = pos;
            while (pos < length && py_is_name_char(source[pos])) ++pos;
            py_lex_push(lx, py_token(PY_TOK_NAME, source + start, pos - start, line));
            continue;
        }
        if (py_is_digit(c) ||
            (c == '.' && pos + 1 < length && py_is_digit(source[pos + 1]))) {
            struct PyToken token = py_token(PY_TOK_INT, source + pos, 0, line);
            if (c == '.') {
                // .5 style float: reuse number lexer from a synthetic 0.
                int i = pos + 1;
                double value = 0;
                double scale = 0.1;
                while (i < length && py_is_digit(source[i])) {
                    value += (source[i] - '0') * scale;
                    scale /= 10.0;
                    ++i;
                }
                token.kind = PY_TOK_FLOAT;
                token.float_value = value;
                token.length = i - pos;
                py_lex_push(lx, token);
                pos = i;
            } else {
                pos = py_lex_number(source, length, pos, &token);
                py_lex_push(lx, token);
            }
            continue;
        }

        int matched = 0;
        for (int k = 0; k < (int)(sizeof(py_operators) / sizeof(py_operators[0])); ++k) {
            const char* op = py_operators[k];
            int op_len = py_str_len(op);
            int equal = 1;
            for (int j = 0; j < op_len; ++j) {
                if (pos + j >= length || source[pos + j] != op[j]) equal = 0;
            }
            if (equal) {
                if (op_len == 1) {
                    if (op[0] == '(' || op[0] == '[' || op[0] == '{') ++bracket_depth;
                    if (op[0] == ')' || op[0] == ']' || op[0] == '}') --bracket_depth;
                    if (op[0] == ';' && bracket_depth == 0) {
                        py_lex_push(lx, py_token(PY_TOK_NEWLINE, source + pos, 1, line));
                        pos += 1;
                        matched = 1;
                        break;
                    }
                }
                py_lex_push(lx, py_token(PY_TOK_OP, source + pos, op_len, line));
                pos += op_len;
                matched = 1;
                break;
            }
        }
        if (!matched) {
            py_set_error("SyntaxError", "unexpected character", line);
            return 0;
        }
    }

    if (line_has_tokens) {
        py_lex_push(lx, py_token(PY_TOK_NEWLINE, source + length, 0, line));
    }
    while (indent_depth > 0) {
        --indent_depth;
        py_lex_push(lx, py_token(PY_TOK_DEDENT, source + length, 0, line));
    }
    py_lex_push(lx, py_token(PY_TOK_EOF, source + length, 0, line));
    return 1;
}
