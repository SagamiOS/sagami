// SagamiOS Python subset interpreter: public entry points.
//
// Include this single header from one translation unit (the terminal
// shell, or the host test). The implementation is split across the
// py_*.h files in this directory and is original code written for
// SagamiOS; it implements a practical subset of Python 3 syntax and
// semantics (see README.md in this directory for the exact range).
#pragma once

#include "py_value.h"
#include "py_lexer.h"
#include "py_parser.h"
#include "py_eval.h"
#include "py_builtins.h"
#include "py_class.h"
#include "py_methods.h"
#include "py_tkinter.h"
#include "py_tk_render.h"
#include "py_tk_api.h"
#include "py_tk_events.h"
#include "py_call.h"
#include "py_pyqt.h"
#include "py_shims.h"

#define SAGAMI_PYTHON_VERSION "3.11.0 (SagamiOS Python subset)"

// Start a session: reset the arena and the global namespace.
// argv[0] is the script name (or "" for the REPL / -c).
__attribute__((unused)) static void py_session_begin(struct PyPlatform* platform, const char* argv0,
                             const char* const* extra_argv, int extra_argc) {
    py_arena_used = 0;
    py_class_reset();
    py_repr_depth = 0;
    py_tk_reset();
    py_qt_reset();
    py_shims_reset();
    py_platform = platform;
    py_clear_error();
    py_depth = 0;
    py_flow = 0;
    py_interrupt_counter = 0;
    py_current_file = argv0 != PY_NONE && argv0[0] != '\0' ? argv0 : "<stdin>";
    py_global_env = py_env_new(PY_NONE, 0);
    py_current_env = py_global_env;
    py_argv_value = py_new_seq(PY_T_LIST, extra_argc + 1);
    py_seq_push(py_argv_value, py_str(argv0 != PY_NONE ? argv0 : ""));
    for (int i = 0; i < extra_argc; ++i) {
        py_seq_push(py_argv_value, py_str(extra_argv[i]));
    }
    py_env_set_local(py_global_env, "__name__", 8,
                     py_str(argv0 != PY_NONE && argv0[0] != '\0' ? "__main__"
                                                                 : "__main__"));
    py_env_set_local(py_global_env, "__builtins__", 12, py_none());
}

// Print the pending error in Python style and clear it. Returns 1 when
// the error was SystemExit (normal termination), else 0.
__attribute__((unused)) static int py_report_error(void) {
    if (!py_error) return 0;
    int is_exit = py_streq(py_error_kind, "SystemExit");
    if (is_exit) {
        if (py_error_msg[0] != '\0') {
            py_puts(py_error_msg);
            py_puts("\n");
        }
        py_clear_error();
        return 1;
    }
    if (py_error_line > 0) {
        py_puts("  File \"");
        py_puts(py_current_file != PY_NONE ? py_current_file : "<stdin>");
        py_puts("\", line ");
        char buffer[16];
        py_format_int(py_error_line, buffer, (int)sizeof(buffer));
        py_puts(buffer);
        py_puts("\n");
    }
    py_puts(py_error_kind);
    if (py_error_msg[0] != '\0') {
        py_puts(": ");
        py_puts(py_error_msg);
    }
    py_puts("\n");
    py_clear_error();
    return 0;
}

// Run source text in the current session. When echo_expressions is set
// (REPL), top-level expression statements print their repr like CPython.
// Returns 0 on success, 1 on error (already reported), 2 on SystemExit.
__attribute__((unused)) static int py_run_source(const char* source, int echo_expressions) {
    struct PyNode* module = py_parse_module(source);
    if (module == PY_NONE) {
        return py_report_error() ? 2 : 1;
    }
    py_flow = 0;
    for (int i = 0; i < module->child_count; ++i) {
        struct PyNode* stmt = module->children[i];
        if (echo_expressions && stmt->kind == PY_NODE_EXPR) {
            PyValue value = py_eval(stmt->children[0], py_global_env);
            if (py_error) break;
            if (value.type != PY_T_NONE) {
                PyValue text = py_to_repr(value);
                py_write(text.o->text, text.o->length);
                py_puts("\n");
            }
        } else {
            py_exec_stmt(stmt, py_global_env);
        }
        if (py_error) break;
        if (py_flow == 3) {
            py_flow = 0;
            break;
        }
        py_flow = 0;
    }
    if (py_error) {
        return py_report_error() ? 2 : 1;
    }
    return 0;
}

// Does this REPL buffer need more input? True when brackets are open,
// the last line ends with ':' or a backslash, or an indented block is
// in progress and the latest line is not blank.
__attribute__((unused)) static int py_repl_needs_more(const char* source) {
    int depth = 0;
    int in_string = 0;
    char quote = 0;
    int length = py_str_len(source);
    int last_newline = -1;
    for (int i = 0; i < length; ++i) {
        char c = source[i];
        if (in_string) {
            if (c == '\\') ++i;
            else if (c == quote) in_string = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_string = 1;
            quote = c;
        } else if (c == '#') {
            while (i < length && source[i] != '\n') ++i;
            if (i < length) last_newline = i;
        } else if (c == '(' || c == '[' || c == '{') {
            ++depth;
        } else if (c == ')' || c == ']' || c == '}') {
            --depth;
        } else if (c == '\n') {
            last_newline = i;
        }
    }
    if (depth > 0 || in_string) return 1;
    // A blank line just entered ends an indented block.
    if (length >= 2 && source[length - 1] == '\n' &&
        source[length - 2] == '\n') {
        return 0;
    }
    // Examine the last complete line (the buffer ends with '\n').
    int end = length;
    if (end > 0 && source[end - 1] == '\n') --end;
    int start = end;
    while (start > 0 && source[start - 1] != '\n') --start;
    (void)last_newline;
    while (end > start && (source[end - 1] == ' ' || source[end - 1] == '\t' ||
                           source[end - 1] == '\r')) {
        --end;
    }
    if (end == start) return 0; // blank line ends a block
    if (source[end - 1] == ':' || source[end - 1] == '\\') return 1;
    // Indented continuation of a block.
    if (source[start] == ' ' || source[start] == '\t') return 1;
    return 0;
}

// Interactive loop. read_line comes from the platform; prompts are
// written through write_text. Returns when the user exits (exit(),
// quit(), Ctrl-D / EOF).
__attribute__((unused)) static void py_run_repl(struct PyPlatform* platform) {
    py_puts("Python " SAGAMI_PYTHON_VERSION "\n");
    py_puts("Type \"help\" for built-ins, exit() to return to the shell.\n");
    static char buffer[8192];
    static char line[1024];
    while (1) {
        int length = 0;
        buffer[0] = '\0';
        while (1) {
            py_puts(length == 0 ? ">>> " : "... ");
            if (platform->read_line == PY_NONE) return;
            int n = platform->read_line(platform->ctx, line, (int)sizeof(line));
            if (n < 0) {
                py_puts("\n");
                return;
            }
            if (length + n + 2 >= (int)sizeof(buffer)) {
                py_puts("MemoryError: input too long\n");
                length = 0;
                buffer[0] = '\0';
                break;
            }
            for (int i = 0; i < n; ++i) buffer[length++] = line[i];
            buffer[length++] = '\n';
            buffer[length] = '\0';
            if (!py_repl_needs_more(buffer)) break;
        }
        if (length == 0) continue;
        // Skip blank input quietly.
        int blank = 1;
        for (int i = 0; i < length; ++i) {
            if (buffer[i] != ' ' && buffer[i] != '\t' && buffer[i] != '\n' &&
                buffer[i] != '\r') {
                blank = 0;
            }
        }
        if (blank) continue;
        // The AST keeps slices into the source, so copy it to the arena.
        char* source = py_strndup(buffer, length);
        int result = py_run_source(source, 1);
        if (result == 2) return;
    }
}
