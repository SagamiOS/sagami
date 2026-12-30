// Recursive-descent parser producing an arena-allocated AST.
#pragma once

enum PyNodeKind {
    PY_NODE_BLOCK = 0,
    PY_NODE_EXPR,
    PY_NODE_LIT,
    PY_NODE_NAME,
    PY_NODE_LIST,
    PY_NODE_TUPLE,
    PY_NODE_SET,
    PY_NODE_DICT,
    PY_NODE_BINOP,
    PY_NODE_BOOLOP,
    PY_NODE_UNARY,
    PY_NODE_COMPARE,
    PY_NODE_IFEXP,
    PY_NODE_CALL,
    PY_NODE_INDEX,
    PY_NODE_SLICE,
    PY_NODE_ATTR,
    PY_NODE_COMP,     // list comprehension
    PY_NODE_DICTCOMP,
    PY_NODE_FORMAT,   // f-string field
    PY_NODE_ASSIGN,
    PY_NODE_AUGASSIGN,
    PY_NODE_IF,
    PY_NODE_WHILE,
    PY_NODE_FOR,
    PY_NODE_FUNCDEF,
    PY_NODE_LAMBDA,
    PY_NODE_RETURN,
    PY_NODE_BREAK,
    PY_NODE_CONTINUE,
    PY_NODE_PASS,
    PY_NODE_IMPORT,
    PY_NODE_GLOBAL,
    PY_NODE_DEL,
    PY_NODE_TRY,
    PY_NODE_WITH,
    PY_NODE_ASSERT,
    PY_NODE_RAISE,
    PY_NODE_WALRUS,
    PY_NODE_CLASSDEF // names[0]=name, children[0]=body, aux=bases,
                     // children[1..]=decorators
};

struct PyName {
    const char* text;
    int length;
};

struct PyNode {
    int kind;
    int line;
    char op[8];
    PyValue literal;
    struct PyNode** children;
    int child_count;
    int child_capacity;
    struct PyName* names;
    int name_count;
    int name_capacity;
    struct PyNode** aux; // defaults / target node, may contain PY_NONE
    int aux_count;
    int aux_capacity;
    char (*op_list)[8]; // comparison operators
    int op_count;
    int extra;  // *args parameter index or -1
    int extra2; // **kwargs parameter index or -1
};

static struct PyNode* py_node_new(int kind, int line) {
    struct PyNode* node = (struct PyNode*)py_alloc((int)sizeof(struct PyNode));
    node->kind = kind;
    node->line = line;
    node->literal = py_none();
    node->extra = -1;
    node->extra2 = -1;
    return node;
}

static void py_node_add(struct PyNode* node, struct PyNode* child) {
    if (node->child_count >= node->child_capacity) {
        int cap = node->child_capacity > 0 ? node->child_capacity * 2 : 2;
        struct PyNode** children =
            (struct PyNode**)py_alloc((int)sizeof(struct PyNode*) * cap);
        for (int i = 0; i < node->child_count; ++i) children[i] = node->children[i];
        node->children = children;
        node->child_capacity = cap;
    }
    node->children[node->child_count++] = child;
}

static void py_node_add_aux(struct PyNode* node, struct PyNode* child) {
    if (node->aux_count >= node->aux_capacity) {
        int cap = node->aux_capacity > 0 ? node->aux_capacity * 2 : 2;
        struct PyNode** aux = (struct PyNode**)py_alloc((int)sizeof(struct PyNode*) * cap);
        for (int i = 0; i < node->aux_count; ++i) aux[i] = node->aux[i];
        node->aux = aux;
        node->aux_capacity = cap;
    }
    node->aux[node->aux_count++] = child;
}

static void py_node_add_name(struct PyNode* node, const char* text, int length) {
    if (node->name_count >= node->name_capacity) {
        int cap = node->name_capacity > 0 ? node->name_capacity * 2 : 2;
        struct PyName* names = (struct PyName*)py_alloc((int)sizeof(struct PyName) * cap);
        for (int i = 0; i < node->name_count; ++i) names[i] = node->names[i];
        node->names = names;
        node->name_capacity = cap;
    }
    node->names[node->name_count].text = text;
    node->names[node->name_count].length = length;
    node->name_count++;
}

static void py_node_set_op(struct PyNode* node, const char* op, int length) {
    int i = 0;
    while (i < length && i < 7) {
        node->op[i] = op[i];
        ++i;
    }
    node->op[i] = '\0';
}

struct PyParser {
    struct PyToken* tokens;
    int count;
    int pos;
};

static struct PyToken* py_peek(struct PyParser* p) {
    return &p->tokens[p->pos < p->count ? p->pos : p->count - 1];
}
static struct PyToken* py_peek_at(struct PyParser* p, int offset) {
    int index = p->pos + offset;
    if (index >= p->count) index = p->count - 1;
    return &p->tokens[index];
}
static struct PyToken* py_advance(struct PyParser* p) {
    struct PyToken* token = py_peek(p);
    if (p->pos < p->count - 1) p->pos++;
    return token;
}
static int py_at_op(struct PyParser* p, const char* op) {
    struct PyToken* t = py_peek(p);
    return t->kind == PY_TOK_OP && py_slice_eq(t->text, t->length, op);
}
static int py_accept_op(struct PyParser* p, const char* op) {
    if (!py_at_op(p, op)) return 0;
    py_advance(p);
    return 1;
}
static int py_at_name(struct PyParser* p, const char* name) {
    struct PyToken* t = py_peek(p);
    return t->kind == PY_TOK_NAME && py_slice_eq(t->text, t->length, name);
}
static int py_accept_name(struct PyParser* p, const char* name) {
    if (!py_at_name(p, name)) return 0;
    py_advance(p);
    return 1;
}
static void py_syntax_error(struct PyParser* p, const char* msg) {
    py_set_error("SyntaxError", msg, py_peek(p)->line);
}
static int py_expect_op(struct PyParser* p, const char* op) {
    if (py_accept_op(p, op)) return 1;
    char buffer[96];
    int pos = 0;
    const char* prefix = "expected '";
    for (int i = 0; prefix[i] != '\0'; ++i) buffer[pos++] = prefix[i];
    for (int i = 0; op[i] != '\0' && pos < 80; ++i) buffer[pos++] = op[i];
    buffer[pos++] = '\'';
    buffer[pos] = '\0';
    py_syntax_error(p, buffer);
    return 0;
}

static struct PyNode* py_parse_expression(struct PyParser* p);
static struct PyNode* py_parse_or(struct PyParser* p);
static struct PyNode* py_parse_statement(struct PyParser* p);
static struct PyNode* py_parse_suite(struct PyParser* p);

// Parse an f-string body into a concatenation expression.
static struct PyNode* py_parse_fstring(struct PyParser* outer, struct PyToken* token) {
    const char* body = token->string_value;
    int length = token->string_length;
    struct PyNode* result = PY_NONE;
    int i = 0;
    int literal_start = 0;
    while (i <= length) {
        int at_field = i < length && body[i] == '{' &&
                       !(i + 1 < length && body[i + 1] == '{');
        if (i == length || at_field) {
            if (i > literal_start) {
                // Collapse {{ and }} escapes in the literal run.
                char* text = (char*)py_alloc(i - literal_start + 1);
                int n = 0;
                for (int k = literal_start; k < i; ++k) {
                    if ((body[k] == '{' || body[k] == '}') && k + 1 < i &&
                        body[k + 1] == body[k]) {
                        text[n++] = body[k];
                        ++k;
                    } else {
                        text[n++] = body[k];
                    }
                }
                text[n] = '\0';
                struct PyNode* lit = py_node_new(PY_NODE_LIT, token->line);
                lit->literal = py_strn(text, n);
                if (result == PY_NONE) {
                    result = lit;
                } else {
                    struct PyNode* add = py_node_new(PY_NODE_BINOP, token->line);
                    py_node_set_op(add, "+", 1);
                    py_node_add(add, result);
                    py_node_add(add, lit);
                    result = add;
                }
            }
            if (i == length) break;
            // Find the matching close brace (no nested f-strings).
            int depth = 1;
            int j = i + 1;
            while (j < length && depth > 0) {
                if (body[j] == '{') ++depth;
                else if (body[j] == '}') --depth;
                if (depth > 0) ++j;
            }
            if (depth != 0) {
                py_set_error("SyntaxError", "f-string: expecting '}'", token->line);
                return PY_NONE;
            }
            // Split off a format spec after a top-level ':'.
            int spec_start = -1;
            int inner_depth = 0;
            for (int k = i + 1; k < j; ++k) {
                if (body[k] == '(' || body[k] == '[' || body[k] == '{') ++inner_depth;
                else if (body[k] == ')' || body[k] == ']' || body[k] == '}') --inner_depth;
                else if (body[k] == ':' && inner_depth == 0) { spec_start = k; break; }
                else if (body[k] == '!' && inner_depth == 0 && k + 1 < j &&
                         (body[k + 1] == 'r' || body[k + 1] == 's')) {
                    spec_start = k; // conversion marker, treated like a spec
                    break;
                }
            }
            int expr_end = spec_start >= 0 ? spec_start : j;
            char* expr_source = py_strndup(body + i + 1, expr_end - (i + 1));
            struct PyLexer lx;
            if (!py_lex(expr_source, &lx)) return PY_NONE;
            struct PyParser sub;
            sub.tokens = lx.tokens;
            sub.count = lx.count;
            sub.pos = 0;
            struct PyNode* expr = py_parse_expression(&sub);
            if (expr == PY_NONE || py_error) return PY_NONE;
            struct PyNode* format = py_node_new(PY_NODE_FORMAT, token->line);
            py_node_add(format, expr);
            if (spec_start >= 0) {
                py_node_add_name(format, body + spec_start + 1, j - spec_start - 1);
                format->extra = body[spec_start] == '!' ? 1 : 0;
            }
            if (result == PY_NONE) {
                result = format;
            } else {
                struct PyNode* add = py_node_new(PY_NODE_BINOP, token->line);
                py_node_set_op(add, "+", 1);
                py_node_add(add, result);
                py_node_add(add, format);
                result = add;
            }
            i = j + 1;
            literal_start = i;
            continue;
        }
        ++i;
    }
    if (result == PY_NONE) {
        result = py_node_new(PY_NODE_LIT, token->line);
        result->literal = py_str("");
    }
    (void)outer;
    return result;
}

// Target of a for/comprehension: a name or a tuple of names.
static struct PyNode* py_parse_target(struct PyParser* p) {
    struct PyNode* first = PY_NONE;
    int count = 0;
    while (1) {
        struct PyToken* t = py_peek(p);
        struct PyNode* item = PY_NONE;
        if (t->kind == PY_TOK_NAME) {
            py_advance(p);
            item = py_node_new(PY_NODE_NAME, t->line);
            py_node_add_name(item, t->text, t->length);
        } else if (py_accept_op(p, "(")) {
            item = py_parse_target(p);
            if (!py_expect_op(p, ")")) return PY_NONE;
        } else {
            py_syntax_error(p, "invalid assignment target");
            return PY_NONE;
        }
        ++count;
        if (count == 1) {
            first = item;
        } else if (count == 2) {
            struct PyNode* tuple = py_node_new(PY_NODE_TUPLE, item->line);
            py_node_add(tuple, first);
            py_node_add(tuple, item);
            first = tuple;
        } else {
            py_node_add(first, item);
        }
        if (!py_accept_op(p, ",")) break;
        if (py_at_name(p, "in")) break;
    }
    return first;
}

// Comprehension tail after the element: `for x in it if cond ...`
static int py_parse_comp_tail(struct PyParser* p, struct PyNode* node) {
    if (!py_accept_name(p, "for")) {
        py_syntax_error(p, "expected 'for' in comprehension");
        return 0;
    }
    struct PyNode* target = py_parse_target(p);
    if (target == PY_NONE) return 0;
    py_node_add_aux(node, target);
    if (!py_accept_name(p, "in")) {
        py_syntax_error(p, "expected 'in' in comprehension");
        return 0;
    }
    struct PyNode* iter = py_parse_or(p);
    if (iter == PY_NONE) return 0;
    py_node_add(node, iter);
    while (py_accept_name(p, "if")) {
        struct PyNode* cond = py_parse_or(p);
        if (cond == PY_NONE) return 0;
        py_node_add(node, cond);
    }
    if (py_at_name(p, "for")) {
        py_syntax_error(p, "nested comprehension clauses are not supported");
        return 0;
    }
    return 1;
}

static struct PyNode* py_parse_primary(struct PyParser* p) {
    struct PyToken* t = py_peek(p);
    if (t->kind == PY_TOK_INT || t->kind == PY_TOK_FLOAT) {
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_LIT, t->line);
        node->literal = t->kind == PY_TOK_INT ? py_int(t->int_value)
                                              : py_float(t->float_value);
        return node;
    }
    if (t->kind == PY_TOK_STRING || t->kind == PY_TOK_FSTRING) {
        struct PyNode* result = PY_NONE;
        while (py_peek(p)->kind == PY_TOK_STRING ||
               py_peek(p)->kind == PY_TOK_FSTRING) {
            struct PyToken* part = py_advance(p);
            struct PyNode* node;
            if (part->kind == PY_TOK_FSTRING) {
                node = py_parse_fstring(p, part);
                if (node == PY_NONE) return PY_NONE;
            } else {
                node = py_node_new(PY_NODE_LIT, part->line);
                node->literal = py_strn(part->string_value, part->string_length);
            }
            if (result == PY_NONE) {
                result = node;
            } else {
                struct PyNode* add = py_node_new(PY_NODE_BINOP, part->line);
                py_node_set_op(add, "+", 1);
                py_node_add(add, result);
                py_node_add(add, node);
                result = add;
            }
        }
        return result;
    }
    if (t->kind == PY_TOK_NAME) {
        if (py_slice_eq(t->text, t->length, "True") ||
            py_slice_eq(t->text, t->length, "False") ||
            py_slice_eq(t->text, t->length, "None")) {
            py_advance(p);
            struct PyNode* node = py_node_new(PY_NODE_LIT, t->line);
            node->literal = py_slice_eq(t->text, t->length, "None")
                                ? py_none()
                                : py_bool(py_slice_eq(t->text, t->length, "True"));
            return node;
        }
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_NAME, t->line);
        py_node_add_name(node, t->text, t->length);
        return node;
    }
    if (py_accept_op(p, "(")) {
        if (py_accept_op(p, ")")) {
            return py_node_new(PY_NODE_TUPLE, t->line);
        }
        struct PyNode* first = py_parse_expression(p);
        if (first == PY_NONE) return PY_NONE;
        if (py_at_name(p, "for")) {
            struct PyNode* comp = py_node_new(PY_NODE_COMP, t->line);
            py_node_add(comp, first);
            if (!py_parse_comp_tail(p, comp)) return PY_NONE;
            if (!py_expect_op(p, ")")) return PY_NONE;
            return comp;
        }
        if (py_accept_op(p, ",")) {
            struct PyNode* tuple = py_node_new(PY_NODE_TUPLE, t->line);
            py_node_add(tuple, first);
            while (!py_at_op(p, ")")) {
                struct PyNode* item = py_parse_expression(p);
                if (item == PY_NONE) return PY_NONE;
                py_node_add(tuple, item);
                if (!py_accept_op(p, ",")) break;
            }
            if (!py_expect_op(p, ")")) return PY_NONE;
            return tuple;
        }
        if (!py_expect_op(p, ")")) return PY_NONE;
        return first;
    }
    if (py_accept_op(p, "[")) {
        if (py_accept_op(p, "]")) {
            return py_node_new(PY_NODE_LIST, t->line);
        }
        int starred = py_accept_op(p, "*");
        struct PyNode* first = py_parse_expression(p);
        if (first == PY_NONE) return PY_NONE;
        if (starred) {
            struct PyNode* star = py_node_new(PY_NODE_UNARY, t->line);
            py_node_set_op(star, "*", 1);
            py_node_add(star, first);
            first = star;
        }
        if (py_at_name(p, "for")) {
            struct PyNode* comp = py_node_new(PY_NODE_COMP, t->line);
            py_node_add(comp, first);
            if (!py_parse_comp_tail(p, comp)) return PY_NONE;
            if (!py_expect_op(p, "]")) return PY_NONE;
            return comp;
        }
        struct PyNode* list = py_node_new(PY_NODE_LIST, t->line);
        py_node_add(list, first);
        while (py_accept_op(p, ",")) {
            if (py_at_op(p, "]")) break;
            int star = py_accept_op(p, "*");
            struct PyNode* item = py_parse_expression(p);
            if (item == PY_NONE) return PY_NONE;
            if (star) {
                struct PyNode* node = py_node_new(PY_NODE_UNARY, item->line);
                py_node_set_op(node, "*", 1);
                py_node_add(node, item);
                item = node;
            }
            py_node_add(list, item);
        }
        if (!py_expect_op(p, "]")) return PY_NONE;
        return list;
    }
    if (py_accept_op(p, "{")) {
        if (py_accept_op(p, "}")) {
            return py_node_new(PY_NODE_DICT, t->line);
        }
        if (py_accept_op(p, "**")) {
            struct PyNode* dict = py_node_new(PY_NODE_DICT, t->line);
            struct PyNode* value = py_parse_expression(p);
            if (value == PY_NONE) return PY_NONE;
            py_node_add(dict, PY_NONE);
            py_node_add(dict, value);
            while (py_accept_op(p, ",")) {
                if (py_at_op(p, "}")) break;
                if (py_accept_op(p, "**")) {
                    py_node_add(dict, PY_NONE);
                    struct PyNode* v = py_parse_expression(p);
                    if (v == PY_NONE) return PY_NONE;
                    py_node_add(dict, v);
                } else {
                    struct PyNode* k = py_parse_expression(p);
                    if (k == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
                    struct PyNode* v = py_parse_expression(p);
                    if (v == PY_NONE) return PY_NONE;
                    py_node_add(dict, k);
                    py_node_add(dict, v);
                }
            }
            if (!py_expect_op(p, "}")) return PY_NONE;
            return dict;
        }
        struct PyNode* first = py_parse_expression(p);
        if (first == PY_NONE) return PY_NONE;
        if (py_accept_op(p, ":")) {
            struct PyNode* value = py_parse_expression(p);
            if (value == PY_NONE) return PY_NONE;
            if (py_at_name(p, "for")) {
                struct PyNode* comp = py_node_new(PY_NODE_DICTCOMP, t->line);
                py_node_add(comp, first);
                py_node_add(comp, value);
                if (!py_parse_comp_tail(p, comp)) return PY_NONE;
                if (!py_expect_op(p, "}")) return PY_NONE;
                return comp;
            }
            struct PyNode* dict = py_node_new(PY_NODE_DICT, t->line);
            py_node_add(dict, first);
            py_node_add(dict, value);
            while (py_accept_op(p, ",")) {
                if (py_at_op(p, "}")) break;
                if (py_accept_op(p, "**")) {
                    py_node_add(dict, PY_NONE);
                    struct PyNode* v = py_parse_expression(p);
                    if (v == PY_NONE) return PY_NONE;
                    py_node_add(dict, v);
                    continue;
                }
                struct PyNode* k = py_parse_expression(p);
                if (k == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
                struct PyNode* v = py_parse_expression(p);
                if (v == PY_NONE) return PY_NONE;
                py_node_add(dict, k);
                py_node_add(dict, v);
            }
            if (!py_expect_op(p, "}")) return PY_NONE;
            return dict;
        }
        if (py_at_name(p, "for")) {
            struct PyNode* comp = py_node_new(PY_NODE_COMP, t->line);
            comp->extra = 1; // set comprehension
            py_node_add(comp, first);
            if (!py_parse_comp_tail(p, comp)) return PY_NONE;
            if (!py_expect_op(p, "}")) return PY_NONE;
            return comp;
        }
        struct PyNode* set = py_node_new(PY_NODE_SET, t->line);
        py_node_add(set, first);
        while (py_accept_op(p, ",")) {
            if (py_at_op(p, "}")) break;
            struct PyNode* item = py_parse_expression(p);
            if (item == PY_NONE) return PY_NONE;
            py_node_add(set, item);
        }
        if (!py_expect_op(p, "}")) return PY_NONE;
        return set;
    }
    py_syntax_error(p, "invalid syntax");
    return PY_NONE;
}

static struct PyNode* py_parse_call_args(struct PyParser* p, struct PyNode* func) {
    struct PyNode* call = py_node_new(PY_NODE_CALL, func->line);
    py_node_add(call, func);
    py_expect_op(p, "(");
    while (!py_at_op(p, ")")) {
        if (py_accept_op(p, "**")) {
            struct PyNode* arg = py_parse_expression(p);
            if (arg == PY_NONE) return PY_NONE;
            struct PyNode* star = py_node_new(PY_NODE_UNARY, arg->line);
            py_node_set_op(star, "**", 2);
            py_node_add(star, arg);
            py_node_add(call, star);
            py_node_add_name(call, "", 0);
        } else if (py_accept_op(p, "*")) {
            struct PyNode* arg = py_parse_expression(p);
            if (arg == PY_NONE) return PY_NONE;
            struct PyNode* star = py_node_new(PY_NODE_UNARY, arg->line);
            py_node_set_op(star, "*", 1);
            py_node_add(star, arg);
            py_node_add(call, star);
            py_node_add_name(call, "", 0);
        } else if (py_peek(p)->kind == PY_TOK_NAME &&
                   py_peek_at(p, 1)->kind == PY_TOK_OP &&
                   py_slice_eq(py_peek_at(p, 1)->text, py_peek_at(p, 1)->length, "=")) {
            struct PyToken* name = py_advance(p);
            py_advance(p); // =
            struct PyNode* arg = py_parse_expression(p);
            if (arg == PY_NONE) return PY_NONE;
            py_node_add(call, arg);
            py_node_add_name(call, name->text, name->length);
        } else {
            struct PyNode* arg = py_parse_expression(p);
            if (arg == PY_NONE) return PY_NONE;
            if (py_at_name(p, "for")) {
                // Generator expression as sole argument: f(x for x in y)
                struct PyNode* comp = py_node_new(PY_NODE_COMP, arg->line);
                py_node_add(comp, arg);
                if (!py_parse_comp_tail(p, comp)) return PY_NONE;
                arg = comp;
            }
            py_node_add(call, arg);
            py_node_add_name(call, "", 0);
        }
        if (!py_accept_op(p, ",")) break;
    }
    if (!py_expect_op(p, ")")) return PY_NONE;
    return call;
}

static struct PyNode* py_parse_postfix(struct PyParser* p) {
    struct PyNode* node = py_parse_primary(p);
    if (node == PY_NONE) return PY_NONE;
    while (1) {
        if (py_at_op(p, "(")) {
            node = py_parse_call_args(p, node);
            if (node == PY_NONE) return PY_NONE;
        } else if (py_accept_op(p, "[")) {
            struct PyNode* lo = PY_NONE;
            struct PyNode* hi = PY_NONE;
            struct PyNode* step = PY_NONE;
            int is_slice = 0;
            if (!py_at_op(p, ":") && !py_at_op(p, "]")) {
                lo = py_parse_expression(p);
                if (lo == PY_NONE) return PY_NONE;
                if (py_accept_op(p, ",")) {
                    struct PyNode* tuple = py_node_new(PY_NODE_TUPLE, lo->line);
                    py_node_add(tuple, lo);
                    while (!py_at_op(p, "]")) {
                        struct PyNode* item = py_parse_expression(p);
                        if (item == PY_NONE) return PY_NONE;
                        py_node_add(tuple, item);
                        if (!py_accept_op(p, ",")) break;
                    }
                    lo = tuple;
                }
            }
            if (py_accept_op(p, ":")) {
                is_slice = 1;
                if (!py_at_op(p, ":") && !py_at_op(p, "]")) {
                    hi = py_parse_expression(p);
                    if (hi == PY_NONE) return PY_NONE;
                }
                if (py_accept_op(p, ":")) {
                    if (!py_at_op(p, "]")) {
                        step = py_parse_expression(p);
                        if (step == PY_NONE) return PY_NONE;
                    }
                }
            }
            if (!py_expect_op(p, "]")) return PY_NONE;
            if (is_slice) {
                struct PyNode* slice = py_node_new(PY_NODE_SLICE, node->line);
                py_node_add(slice, node);
                py_node_add(slice, lo);
                py_node_add(slice, hi);
                py_node_add(slice, step);
                node = slice;
            } else {
                struct PyNode* index = py_node_new(PY_NODE_INDEX, node->line);
                py_node_add(index, node);
                py_node_add(index, lo);
                node = index;
            }
        } else if (py_accept_op(p, ".")) {
            struct PyToken* name = py_peek(p);
            if (name->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected attribute name");
                return PY_NONE;
            }
            py_advance(p);
            struct PyNode* attr = py_node_new(PY_NODE_ATTR, node->line);
            py_node_add(attr, node);
            py_node_add_name(attr, name->text, name->length);
            node = attr;
        } else {
            break;
        }
    }
    return node;
}

static struct PyNode* py_parse_power(struct PyParser* p);
static struct PyNode* py_parse_unary(struct PyParser* p) {
    struct PyToken* t = py_peek(p);
    if (py_at_op(p, "-") || py_at_op(p, "+") || py_at_op(p, "~")) {
        py_advance(p);
        struct PyNode* operand = py_parse_unary(p);
        if (operand == PY_NONE) return PY_NONE;
        // -2**2 == -(2**2): power binds tighter on the left.
        struct PyNode* node = py_node_new(PY_NODE_UNARY, t->line);
        py_node_set_op(node, t->text, t->length);
        py_node_add(node, operand);
        return node;
    }
    return py_parse_power(p);
}

static struct PyNode* py_parse_power(struct PyParser* p) {
    struct PyNode* base = py_parse_postfix(p);
    if (base == PY_NONE) return PY_NONE;
    if (py_accept_op(p, "**")) {
        struct PyNode* exponent = py_parse_unary(p);
        if (exponent == PY_NONE) return PY_NONE;
        struct PyNode* node = py_node_new(PY_NODE_BINOP, base->line);
        py_node_set_op(node, "**", 2);
        py_node_add(node, base);
        py_node_add(node, exponent);
        return node;
    }
    return base;
}

static struct PyNode* py_parse_binary_level(struct PyParser* p,
                                            struct PyNode* (*next)(struct PyParser*),
                                            const char* const* ops, int op_count) {
    struct PyNode* left = next(p);
    if (left == PY_NONE) return PY_NONE;
    while (1) {
        const char* matched = PY_NONE;
        for (int i = 0; i < op_count; ++i) {
            if (py_at_op(p, ops[i])) matched = ops[i];
        }
        if (matched == PY_NONE) break;
        py_advance(p);
        struct PyNode* right = next(p);
        if (right == PY_NONE) return PY_NONE;
        struct PyNode* node = py_node_new(PY_NODE_BINOP, left->line);
        py_node_set_op(node, matched, py_str_len(matched));
        py_node_add(node, left);
        py_node_add(node, right);
        left = node;
    }
    return left;
}

static struct PyNode* py_parse_mul(struct PyParser* p) {
    static const char* const ops[] = {"*", "/", "//", "%", "@"};
    return py_parse_binary_level(p, py_parse_unary, ops, 5);
}
static struct PyNode* py_parse_add(struct PyParser* p) {
    static const char* const ops[] = {"+", "-"};
    return py_parse_binary_level(p, py_parse_mul, ops, 2);
}
static struct PyNode* py_parse_shift(struct PyParser* p) {
    static const char* const ops[] = {"<<", ">>"};
    return py_parse_binary_level(p, py_parse_add, ops, 2);
}
static struct PyNode* py_parse_bitand(struct PyParser* p) {
    static const char* const ops[] = {"&"};
    return py_parse_binary_level(p, py_parse_shift, ops, 1);
}
static struct PyNode* py_parse_bitxor(struct PyParser* p) {
    static const char* const ops[] = {"^"};
    return py_parse_binary_level(p, py_parse_bitand, ops, 1);
}
static struct PyNode* py_parse_bitor(struct PyParser* p) {
    static const char* const ops[] = {"|"};
    return py_parse_binary_level(p, py_parse_bitxor, ops, 1);
}

static int py_at_comparison(struct PyParser* p, char* op_out) {
    static const char* const ops[] = {"==", "!=", "<=", ">=", "<", ">"};
    for (int i = 0; i < 6; ++i) {
        if (py_at_op(p, ops[i])) {
            py_copy(op_out, ops[i], 8);
            return 1;
        }
    }
    if (py_at_name(p, "in")) {
        py_copy(op_out, "in", 8);
        return 1;
    }
    if (py_at_name(p, "is")) {
        if (py_peek_at(p, 1)->kind == PY_TOK_NAME &&
            py_slice_eq(py_peek_at(p, 1)->text, py_peek_at(p, 1)->length, "not")) {
            py_copy(op_out, "is not", 8);
        } else {
            py_copy(op_out, "is", 8);
        }
        return 1;
    }
    if (py_at_name(p, "not") && py_peek_at(p, 1)->kind == PY_TOK_NAME &&
        py_slice_eq(py_peek_at(p, 1)->text, py_peek_at(p, 1)->length, "in")) {
        py_copy(op_out, "not in", 8);
        return 1;
    }
    return 0;
}

static struct PyNode* py_parse_comparison(struct PyParser* p) {
    struct PyNode* left = py_parse_bitor(p);
    if (left == PY_NONE) return PY_NONE;
    char op[8];
    if (!py_at_comparison(p, op)) return left;
    struct PyNode* node = py_node_new(PY_NODE_COMPARE, left->line);
    py_node_add(node, left);
    while (py_at_comparison(p, op)) {
        // Consume the operator token(s).
        if (py_streq(op, "is not") || py_streq(op, "not in")) {
            py_advance(p);
            py_advance(p);
        } else {
            py_advance(p);
        }
        if (node->op_count >= 8) {
            py_syntax_error(p, "too many chained comparisons");
            return PY_NONE;
        }
        if (node->op_list == PY_NONE) {
            node->op_list = (char (*)[8])py_alloc(8 * 8);
        }
        py_copy(node->op_list[node->op_count++], op, 8);
        struct PyNode* right = py_parse_bitor(p);
        if (right == PY_NONE) return PY_NONE;
        py_node_add(node, right);
    }
    return node;
}

static struct PyNode* py_parse_not(struct PyParser* p) {
    if (py_at_name(p, "not")) {
        struct PyToken* t = py_advance(p);
        struct PyNode* operand = py_parse_not(p);
        if (operand == PY_NONE) return PY_NONE;
        struct PyNode* node = py_node_new(PY_NODE_UNARY, t->line);
        py_node_set_op(node, "not", 3);
        py_node_add(node, operand);
        return node;
    }
    return py_parse_comparison(p);
}

static struct PyNode* py_parse_and(struct PyParser* p) {
    struct PyNode* left = py_parse_not(p);
    if (left == PY_NONE || !py_at_name(p, "and")) return left;
    struct PyNode* node = py_node_new(PY_NODE_BOOLOP, left->line);
    py_node_set_op(node, "and", 3);
    py_node_add(node, left);
    while (py_accept_name(p, "and")) {
        struct PyNode* right = py_parse_not(p);
        if (right == PY_NONE) return PY_NONE;
        py_node_add(node, right);
    }
    return node;
}

static struct PyNode* py_parse_or(struct PyParser* p) {
    struct PyNode* left = py_parse_and(p);
    if (left == PY_NONE || !py_at_name(p, "or")) return left;
    struct PyNode* node = py_node_new(PY_NODE_BOOLOP, left->line);
    py_node_set_op(node, "or", 2);
    py_node_add(node, left);
    while (py_accept_name(p, "or")) {
        struct PyNode* right = py_parse_and(p);
        if (right == PY_NONE) return PY_NONE;
        py_node_add(node, right);
    }
    return node;
}

// Parameter list shared by def and lambda. Names/defaults go on `node`;
// for def, names[0] is the function name and parameters follow.
static int py_parse_params(struct PyParser* p, struct PyNode* node, int parenthesized) {
    if (parenthesized && !py_expect_op(p, "(")) return 0;
    while (1) {
        if (parenthesized && py_at_op(p, ")")) break;
        if (!parenthesized && py_at_op(p, ":")) break;
        int param_index = node->name_count;
        if (py_accept_op(p, "**")) {
            struct PyToken* name = py_peek(p);
            if (name->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected parameter name");
                return 0;
            }
            py_advance(p);
            py_node_add_name(node, name->text, name->length);
            py_node_add_aux(node, PY_NONE);
            node->extra2 = param_index;
        } else if (py_accept_op(p, "*")) {
            struct PyToken* name = py_peek(p);
            if (name->kind == PY_TOK_NAME) {
                py_advance(p);
                py_node_add_name(node, name->text, name->length);
                py_node_add_aux(node, PY_NONE);
                node->extra = param_index;
            }
            // bare * marks keyword-only parameters; accepted and ignored
        } else if (py_accept_op(p, "/")) {
            // positional-only marker; accepted and ignored
        } else {
            struct PyToken* name = py_peek(p);
            if (name->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected parameter name");
                return 0;
            }
            py_advance(p);
            py_node_add_name(node, name->text, name->length);
            struct PyNode* deflt = PY_NONE;
            if (py_accept_op(p, "=")) {
                deflt = py_parse_expression(p);
                if (deflt == PY_NONE) return 0;
            }
            if (parenthesized && py_accept_op(p, ":")) {
                // Annotation: parse and discard.
                if (py_parse_expression(p) == PY_NONE) return 0;
                if (deflt == PY_NONE && py_accept_op(p, "=")) {
                    deflt = py_parse_expression(p);
                    if (deflt == PY_NONE) return 0;
                }
            }
            py_node_add_aux(node, deflt);
        }
        if (!py_accept_op(p, ",")) break;
    }
    if (parenthesized && !py_expect_op(p, ")")) return 0;
    return 1;
}

static struct PyNode* py_parse_expression(struct PyParser* p) {
    if (py_at_name(p, "lambda")) {
        struct PyToken* t = py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_LAMBDA, t->line);
        if (!py_at_op(p, ":")) {
            if (!py_parse_params(p, node, 0)) return PY_NONE;
        }
        if (!py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_expression(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, body);
        return node;
    }
    if (py_peek(p)->kind == PY_TOK_NAME && py_at_op(p, ":=") == 0 &&
        py_peek_at(p, 1)->kind == PY_TOK_OP &&
        py_slice_eq(py_peek_at(p, 1)->text, py_peek_at(p, 1)->length, ":=")) {
        struct PyToken* name = py_advance(p);
        py_advance(p);
        struct PyNode* value = py_parse_expression(p);
        if (value == PY_NONE) return PY_NONE;
        struct PyNode* node = py_node_new(PY_NODE_WALRUS, name->line);
        py_node_add_name(node, name->text, name->length);
        py_node_add(node, value);
        return node;
    }
    struct PyNode* body = py_parse_or(p);
    if (body == PY_NONE) return PY_NONE;
    if (py_accept_name(p, "if")) {
        struct PyNode* cond = py_parse_or(p);
        if (cond == PY_NONE) return PY_NONE;
        if (!py_accept_name(p, "else")) {
            py_syntax_error(p, "expected 'else' in conditional expression");
            return PY_NONE;
        }
        struct PyNode* orelse = py_parse_expression(p);
        if (orelse == PY_NONE) return PY_NONE;
        struct PyNode* node = py_node_new(PY_NODE_IFEXP, body->line);
        py_node_add(node, body);
        py_node_add(node, cond);
        py_node_add(node, orelse);
        return node;
    }
    return body;
}

// Expression possibly forming a tuple: a, b, c
static struct PyNode* py_parse_expr_list(struct PyParser* p) {
    struct PyNode* first = py_parse_expression(p);
    if (first == PY_NONE) return PY_NONE;
    if (!py_at_op(p, ",")) return first;
    struct PyNode* tuple = py_node_new(PY_NODE_TUPLE, first->line);
    py_node_add(tuple, first);
    while (py_accept_op(p, ",")) {
        struct PyToken* t = py_peek(p);
        if (t->kind == PY_TOK_NEWLINE || t->kind == PY_TOK_EOF ||
            t->kind == PY_TOK_DEDENT || py_at_op(p, "=") || py_at_op(p, ")") ||
            py_at_op(p, "]") || py_at_name(p, "in")) {
            break;
        }
        struct PyNode* item = py_parse_expression(p);
        if (item == PY_NONE) return PY_NONE;
        py_node_add(tuple, item);
    }
    return tuple;
}

static const char* const py_aug_ops[] = {
    "+=", "-=", "*=", "/=", "//=", "%=", "**=", "&=", "|=", "^=", "<<=", ">>="
};

static struct PyNode* py_parse_small_statement(struct PyParser* p) {
    struct PyToken* t = py_peek(p);
    if (py_accept_name(p, "pass")) return py_node_new(PY_NODE_PASS, t->line);
    if (py_accept_name(p, "break")) return py_node_new(PY_NODE_BREAK, t->line);
    if (py_accept_name(p, "continue")) return py_node_new(PY_NODE_CONTINUE, t->line);
    if (py_accept_name(p, "return")) {
        struct PyNode* node = py_node_new(PY_NODE_RETURN, t->line);
        struct PyToken* next = py_peek(p);
        if (next->kind != PY_TOK_NEWLINE && next->kind != PY_TOK_EOF &&
            next->kind != PY_TOK_DEDENT) {
            struct PyNode* value = py_parse_expr_list(p);
            if (value == PY_NONE) return PY_NONE;
            py_node_add(node, value);
        }
        return node;
    }
    if (py_at_name(p, "global") || py_at_name(p, "nonlocal")) {
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_GLOBAL, t->line);
        if (py_slice_eq(t->text, t->length, "nonlocal")) node->extra = 1;
        while (1) {
            struct PyToken* name = py_peek(p);
            if (name->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected name after global");
                return PY_NONE;
            }
            py_advance(p);
            py_node_add_name(node, name->text, name->length);
            if (!py_accept_op(p, ",")) break;
        }
        return node;
    }
    if (py_accept_name(p, "del")) {
        struct PyNode* node = py_node_new(PY_NODE_DEL, t->line);
        struct PyNode* target = py_parse_expr_list(p);
        if (target == PY_NONE) return PY_NONE;
        py_node_add(node, target);
        return node;
    }
    if (py_accept_name(p, "assert")) {
        struct PyNode* node = py_node_new(PY_NODE_ASSERT, t->line);
        struct PyNode* cond = py_parse_expression(p);
        if (cond == PY_NONE) return PY_NONE;
        py_node_add(node, cond);
        if (py_accept_op(p, ",")) {
            struct PyNode* msg = py_parse_expression(p);
            if (msg == PY_NONE) return PY_NONE;
            py_node_add(node, msg);
        }
        return node;
    }
    if (py_accept_name(p, "raise")) {
        struct PyNode* node = py_node_new(PY_NODE_RAISE, t->line);
        struct PyToken* next = py_peek(p);
        if (next->kind != PY_TOK_NEWLINE && next->kind != PY_TOK_EOF &&
            next->kind != PY_TOK_DEDENT) {
            struct PyNode* value = py_parse_expression(p);
            if (value == PY_NONE) return PY_NONE;
            py_node_add(node, value);
        }
        return node;
    }
    if (py_at_name(p, "import") || py_at_name(p, "from")) {
        struct PyNode* node = py_node_new(PY_NODE_IMPORT, t->line);
        if (py_accept_name(p, "from")) {
            node->extra = 1;
            // Module name, possibly dotted; keep the full name
            // (the source slice spans the dots).
            struct PyToken* module = py_peek(p);
            if (module->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected module name");
                return PY_NONE;
            }
            py_advance(p);
            int module_length = module->length;
            while (py_accept_op(p, ".")) {
                if (py_peek(p)->kind == PY_TOK_NAME) {
                    struct PyToken* part = py_peek(p);
                    module_length = (int)(part->text + part->length -
                                          module->text);
                    py_advance(p);
                }
            }
            py_node_add_name(node, module->text, module_length);
            if (!py_accept_name(p, "import")) {
                py_syntax_error(p, "expected 'import'");
                return PY_NONE;
            }
            int paren = py_accept_op(p, "(");
            while (1) {
                if (py_accept_op(p, "*")) {
                    py_node_add_name(node, "*", 1);
                    py_node_add_name(node, "*", 1);
                } else {
                    struct PyToken* name = py_peek(p);
                    if (name->kind != PY_TOK_NAME) {
                        py_syntax_error(p, "expected imported name");
                        return PY_NONE;
                    }
                    py_advance(p);
                    py_node_add_name(node, name->text, name->length);
                    if (py_accept_name(p, "as")) {
                        struct PyToken* alias = py_peek(p);
                        if (alias->kind != PY_TOK_NAME) {
                            py_syntax_error(p, "expected alias");
                            return PY_NONE;
                        }
                        py_advance(p);
                        py_node_add_name(node, alias->text, alias->length);
                    } else {
                        py_node_add_name(node, name->text, name->length);
                    }
                }
                if (!py_accept_op(p, ",")) break;
                if (paren && py_at_op(p, ")")) break;
            }
            if (paren && !py_expect_op(p, ")")) return PY_NONE;
            return node;
        }
        py_advance(p); // import
        while (1) {
            struct PyToken* module = py_peek(p);
            if (module->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected module name");
                return PY_NONE;
            }
            py_advance(p);
            int module_length = module->length;
            const char* alias_text = module->text;
            int alias_length = module->length;
            while (py_accept_op(p, ".")) {
                if (py_peek(p)->kind == PY_TOK_NAME) {
                    struct PyToken* part = py_peek(p);
                    module_length = (int)(part->text + part->length -
                                          module->text);
                    py_advance(p);
                }
            }
            py_node_add_name(node, module->text, module_length);
            if (py_accept_name(p, "as")) {
                struct PyToken* alias = py_peek(p);
                if (alias->kind != PY_TOK_NAME) {
                    py_syntax_error(p, "expected alias");
                    return PY_NONE;
                }
                py_advance(p);
                alias_text = alias->text;
                alias_length = alias->length;
            }
            py_node_add_name(node, alias_text, alias_length);
            if (!py_accept_op(p, ",")) break;
        }
        return node;
    }
    if (py_at_name(p, "async") || py_at_name(p, "await") ||
        py_at_name(p, "yield")) {
        py_syntax_error(p, "async/yield are not supported in this Python subset");
        return PY_NONE;
    }

    struct PyNode* first = py_parse_expr_list(p);
    if (first == PY_NONE) return PY_NONE;

    for (int i = 0; i < (int)(sizeof(py_aug_ops) / sizeof(py_aug_ops[0])); ++i) {
        if (py_at_op(p, py_aug_ops[i])) {
            py_advance(p);
            struct PyNode* value = py_parse_expr_list(p);
            if (value == PY_NONE) return PY_NONE;
            struct PyNode* node = py_node_new(PY_NODE_AUGASSIGN, first->line);
            // Strip the trailing '=' to get the binary operator.
            py_node_set_op(node, py_aug_ops[i], py_str_len(py_aug_ops[i]) - 1);
            py_node_add(node, first);
            py_node_add(node, value);
            return node;
        }
    }
    if (py_at_op(p, "=")) {
        struct PyNode* node = py_node_new(PY_NODE_ASSIGN, first->line);
        py_node_add(node, first);
        while (py_accept_op(p, "=")) {
            struct PyNode* next = py_parse_expr_list(p);
            if (next == PY_NONE) return PY_NONE;
            py_node_add(node, next);
        }
        return node;
    }
    if (py_accept_op(p, ":")) {
        // Annotated assignment: x: int = 1 (annotation discarded).
        if (py_parse_expression(p) == PY_NONE) return PY_NONE;
        if (py_accept_op(p, "=")) {
            struct PyNode* value = py_parse_expr_list(p);
            if (value == PY_NONE) return PY_NONE;
            struct PyNode* node = py_node_new(PY_NODE_ASSIGN, first->line);
            py_node_add(node, first);
            py_node_add(node, value);
            return node;
        }
        return py_node_new(PY_NODE_PASS, first->line);
    }
    struct PyNode* node = py_node_new(PY_NODE_EXPR, first->line);
    py_node_add(node, first);
    return node;
}

// Suite after ':': indented block or one-line simple statement.
static struct PyNode* py_parse_suite(struct PyParser* p) {
    if (py_peek(p)->kind == PY_TOK_NEWLINE) {
        py_advance(p);
        if (py_peek(p)->kind != PY_TOK_INDENT) {
            py_syntax_error(p, "expected an indented block");
            return PY_NONE;
        }
        py_advance(p);
        struct PyNode* block = py_node_new(PY_NODE_BLOCK, py_peek(p)->line);
        while (py_peek(p)->kind != PY_TOK_DEDENT &&
               py_peek(p)->kind != PY_TOK_EOF) {
            if (py_peek(p)->kind == PY_TOK_NEWLINE ||
                py_accept_op(p, ";")) {
                if (py_peek(p)->kind == PY_TOK_NEWLINE) py_advance(p);
                continue;
            }
            struct PyNode* stmt = py_parse_statement(p);
            if (stmt == PY_NONE) return PY_NONE;
            py_node_add(block, stmt);
        }
        if (py_peek(p)->kind == PY_TOK_DEDENT) py_advance(p);
        return block;
    }
    struct PyNode* block = py_node_new(PY_NODE_BLOCK, py_peek(p)->line);
    for (;;) {
        struct PyNode* stmt = py_parse_statement(p);
        if (stmt == PY_NONE) return PY_NONE;
        py_node_add(block, stmt);
        if (!py_accept_op(p, ";")) break;
        if (py_peek(p)->kind == PY_TOK_NEWLINE) break;
    }
    return block;
}

static struct PyNode* py_parse_statement(struct PyParser* p) {
    struct PyToken* t = py_peek(p);

    // Decorators: @expr lines before def.
    if (py_at_op(p, "@")) {
        struct PyNode* decorators[8];
        int count = 0;
        while (py_accept_op(p, "@")) {
            struct PyNode* decorator = py_parse_expression(p);
            if (decorator == PY_NONE) return PY_NONE;
            if (count < 8) decorators[count++] = decorator;
            if (py_peek(p)->kind == PY_TOK_NEWLINE) py_advance(p);
        }
        struct PyNode* def = py_parse_statement(p);
        if (def == PY_NONE) return PY_NONE;
        if (def->kind != PY_NODE_FUNCDEF && def->kind != PY_NODE_CLASSDEF) {
            py_syntax_error(p, "decorators are only supported on def and class");
            return PY_NONE;
        }
        for (int i = 0; i < count; ++i) py_node_add(def, decorators[i]);
        return def;
    }

    if (py_accept_name(p, "if")) {
        struct PyNode* node = py_node_new(PY_NODE_IF, t->line);
        struct PyNode* cond = py_parse_expression(p);
        if (cond == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, cond);
        py_node_add(node, body);
        if (py_at_name(p, "elif")) {
            // Rewrite elif as a nested if in the else branch.
            struct PyNode* nested = py_parse_statement(p);
            if (nested == PY_NONE) return PY_NONE;
            struct PyNode* block = py_node_new(PY_NODE_BLOCK, nested->line);
            py_node_add(block, nested);
            py_node_add(node, block);
        } else if (py_accept_name(p, "else")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            struct PyNode* orelse = py_parse_suite(p);
            if (orelse == PY_NONE) return PY_NONE;
            py_node_add(node, orelse);
        }
        return node;
    }
    if (py_at_name(p, "elif")) {
        // Only reached through the if-handler above; treat as if.
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_IF, t->line);
        struct PyNode* cond = py_parse_expression(p);
        if (cond == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, cond);
        py_node_add(node, body);
        if (py_at_name(p, "elif")) {
            struct PyNode* nested = py_parse_statement(p);
            if (nested == PY_NONE) return PY_NONE;
            struct PyNode* block = py_node_new(PY_NODE_BLOCK, nested->line);
            py_node_add(block, nested);
            py_node_add(node, block);
        } else if (py_accept_name(p, "else")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            struct PyNode* orelse = py_parse_suite(p);
            if (orelse == PY_NONE) return PY_NONE;
            py_node_add(node, orelse);
        }
        return node;
    }
    if (py_accept_name(p, "while")) {
        struct PyNode* node = py_node_new(PY_NODE_WHILE, t->line);
        struct PyNode* cond = py_parse_expression(p);
        if (cond == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, cond);
        py_node_add(node, body);
        if (py_accept_name(p, "else")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            struct PyNode* orelse = py_parse_suite(p);
            if (orelse == PY_NONE) return PY_NONE;
            py_node_add(node, orelse);
        }
        return node;
    }
    if (py_accept_name(p, "for")) {
        struct PyNode* node = py_node_new(PY_NODE_FOR, t->line);
        struct PyNode* target = py_parse_target(p);
        if (target == PY_NONE) return PY_NONE;
        py_node_add_aux(node, target);
        if (!py_accept_name(p, "in")) {
            py_syntax_error(p, "expected 'in' after for target");
            return PY_NONE;
        }
        struct PyNode* iter = py_parse_expr_list(p);
        if (iter == PY_NONE || !py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, iter);
        py_node_add(node, body);
        if (py_accept_name(p, "else")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            struct PyNode* orelse = py_parse_suite(p);
            if (orelse == PY_NONE) return PY_NONE;
            py_node_add(node, orelse);
        }
        return node;
    }
    if (py_accept_name(p, "def")) {
        struct PyToken* name = py_peek(p);
        if (name->kind != PY_TOK_NAME) {
            py_syntax_error(p, "expected function name");
            return PY_NONE;
        }
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_FUNCDEF, t->line);
        py_node_add_name(node, name->text, name->length);
        py_node_add_aux(node, PY_NONE); // aligns aux with names[0]
        if (!py_parse_params(p, node, 1)) return PY_NONE;
        if (py_accept_op(p, "->")) {
            if (py_parse_expression(p) == PY_NONE) return PY_NONE;
        }
        if (!py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, body);
        return node;
    }
    if (py_accept_name(p, "try")) {
        struct PyNode* node = py_node_new(PY_NODE_TRY, t->line);
        if (!py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, body);
        struct PyNode* handler = PY_NONE;
        struct PyNode* final = PY_NONE;
        if (py_accept_name(p, "except")) {
            if (!py_at_op(p, ":")) {
                struct PyToken* exc = py_peek(p);
                if (exc->kind == PY_TOK_NAME) {
                    py_advance(p);
                    py_node_add_name(node, exc->text, exc->length);
                    while (py_accept_op(p, ".")) {
                        if (py_peek(p)->kind == PY_TOK_NAME) py_advance(p);
                    }
                } else if (py_accept_op(p, "(")) {
                    // except (A, B): keep the first name only.
                    struct PyToken* first = py_peek(p);
                    if (first->kind == PY_TOK_NAME) {
                        py_node_add_name(node, first->text, first->length);
                    }
                    while (!py_at_op(p, ")") && py_peek(p)->kind != PY_TOK_EOF) {
                        py_advance(p);
                    }
                    if (!py_expect_op(p, ")")) return PY_NONE;
                }
                if (py_accept_name(p, "as")) {
                    struct PyToken* alias = py_peek(p);
                    if (alias->kind != PY_TOK_NAME) {
                        py_syntax_error(p, "expected exception alias");
                        return PY_NONE;
                    }
                    py_advance(p);
                    while (node->name_count < 1) py_node_add_name(node, "", 0);
                    py_node_add_name(node, alias->text, alias->length);
                }
            }
            if (!py_expect_op(p, ":")) return PY_NONE;
            handler = py_parse_suite(p);
            if (handler == PY_NONE) return PY_NONE;
            // Additional except clauses are parsed but only the first
            // handler runs; this subset matches by name loosely.
            while (py_at_name(p, "except")) {
                py_advance(p);
                while (!py_at_op(p, ":") && py_peek(p)->kind != PY_TOK_EOF &&
                       py_peek(p)->kind != PY_TOK_NEWLINE) {
                    py_advance(p);
                }
                if (!py_expect_op(p, ":")) return PY_NONE;
                if (py_parse_suite(p) == PY_NONE) return PY_NONE;
            }
        }
        if (py_accept_name(p, "else")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            struct PyNode* orelse = py_parse_suite(p);
            if (orelse == PY_NONE) return PY_NONE;
            node->aux_count = 0;
            py_node_add_aux(node, orelse);
        }
        if (py_accept_name(p, "finally")) {
            if (!py_expect_op(p, ":")) return PY_NONE;
            final = py_parse_suite(p);
            if (final == PY_NONE) return PY_NONE;
        }
        py_node_add(node, handler);
        py_node_add(node, final);
        return node;
    }
    if (py_accept_name(p, "with")) {
        struct PyNode* node = py_node_new(PY_NODE_WITH, t->line);
        struct PyNode* expr = py_parse_expression(p);
        if (expr == PY_NONE) return PY_NONE;
        py_node_add(node, expr);
        if (py_accept_name(p, "as")) {
            struct PyToken* name = py_peek(p);
            if (name->kind != PY_TOK_NAME) {
                py_syntax_error(p, "expected name after as");
                return PY_NONE;
            }
            py_advance(p);
            py_node_add_name(node, name->text, name->length);
        }
        if (!py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, body);
        return node;
    }
    if (py_accept_name(p, "class")) {
        struct PyToken* name = py_peek(p);
        if (name->kind != PY_TOK_NAME) {
            py_syntax_error(p, "expected class name");
            return PY_NONE;
        }
        py_advance(p);
        struct PyNode* node = py_node_new(PY_NODE_CLASSDEF, t->line);
        py_node_add_name(node, name->text, name->length);
        if (py_accept_op(p, "(")) {
            while (!py_at_op(p, ")")) {
                if (py_peek(p)->kind == PY_TOK_NAME &&
                    py_peek_at(p, 1)->kind == PY_TOK_OP &&
                    py_slice_eq(py_peek_at(p, 1)->text,
                                py_peek_at(p, 1)->length, "=")) {
                    // Class keyword (metaclass=...): parsed, ignored.
                    py_advance(p);
                    py_advance(p);
                    if (py_parse_expression(p) == PY_NONE) return PY_NONE;
                } else if (py_accept_op(p, "*")) {
                    struct PyNode* bases = py_parse_expression(p);
                    if (bases == PY_NONE) return PY_NONE;
                    struct PyNode* star = py_node_new(PY_NODE_UNARY, t->line);
                    py_node_set_op(star, "*", 1);
                    py_node_add(star, bases);
                    py_node_add_aux(node, star);
                } else {
                    struct PyNode* base = py_parse_expression(p);
                    if (base == PY_NONE) return PY_NONE;
                    py_node_add_aux(node, base);
                }
                if (!py_accept_op(p, ",")) break;
            }
            if (!py_expect_op(p, ")")) return PY_NONE;
        }
        if (!py_expect_op(p, ":")) return PY_NONE;
        struct PyNode* body = py_parse_suite(p);
        if (body == PY_NONE) return PY_NONE;
        py_node_add(node, body);
        return node;
    }

    struct PyNode* stmt = py_parse_small_statement(p);
    if (stmt == PY_NONE) return PY_NONE;
    if (py_peek(p)->kind == PY_TOK_NEWLINE) {
        py_advance(p);
    } else if (py_peek(p)->kind != PY_TOK_EOF &&
               py_peek(p)->kind != PY_TOK_DEDENT &&
               !py_at_op(p, ";")) {
        py_syntax_error(p, "invalid syntax");
        return PY_NONE;
    }
    return stmt;
}

// Parse a whole module. Returns a BLOCK node or PY_NONE on error.
static struct PyNode* py_parse_module(const char* source) {
    struct PyLexer lx;
    if (!py_lex(source, &lx)) return PY_NONE;
    struct PyParser parser;
    parser.tokens = lx.tokens;
    parser.count = lx.count;
    parser.pos = 0;
    struct PyNode* block = py_node_new(PY_NODE_BLOCK, 1);
    while (py_peek(&parser)->kind != PY_TOK_EOF) {
        if (py_peek(&parser)->kind == PY_TOK_NEWLINE ||
            py_accept_op(&parser, ";")) {
            if (py_peek(&parser)->kind == PY_TOK_NEWLINE) {
                py_advance(&parser);
            }
            continue;
        }
        struct PyNode* stmt = py_parse_statement(&parser);
        if (stmt == PY_NONE) return PY_NONE;
        py_node_add(block, stmt);
    }
    return block;
}
