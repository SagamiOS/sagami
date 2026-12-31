#pragma once
// Win32 runtime: x64 structured exception handling.
//
// This is a real table-driven dispatcher, not a stub: the PE
// loader registers the image exception directory (.pdata), and
// RaiseException / _CxxThrowException capture the caller's
// register context, walk frames with RUNTIME_FUNCTION /
// UNWIND_INFO (RtlVirtualUnwind semantics), and call each
// frame's language handler with a DISPATCHER_CONTEXT, exactly
// the contract Windows uses. __CxxFrameHandler3 interprets the
// MSVC FuncInfo tables (unwind map, try-block map, handler map,
// IP-to-state map), runs destructor funclets during the unwind
// pass, copies the exception object into the catch slot, calls
// the catch funclet and resumes at its continuation.
// __C_specific_handler interprets __try/__except/__finally scope
// tables the same way.
//
// Honest limits:
//  - Only the loaded PE image has unwind tables. Frames in this
//    runtime itself (between two PE frames, e.g. a cooperative
//    thread callback) end the search, so a handler in an older
//    PE frame below runtime code is not found.
//  - Hardware faults are not delivered as exceptions; the
//    kernel still stops the program. Only software-raised
//    exceptions (RaiseException, C++ throw) dispatch.
//  - __CxxFrameHandler4 interprets the compressed FuncInfo4
//    format; GS cookie verification stays with the image's own
//    __GSHandlerCheck wrappers, which delegate here.
//  - Vectored handlers are stored but only the unhandled
//    filter runs at the end of an unsuccessful search.

#define W32_EXCEPTION_NONCONTINUABLE 0x1u
#define W32_EXCEPTION_UNWINDING 0x2u
#define W32_EXCEPTION_EXIT_UNWIND 0x4u
#define W32_EXCEPTION_STACK_INVALID 0x8u
#define W32_EXCEPTION_NESTED_CALL 0x10u
#define W32_EXCEPTION_TARGET_UNWIND 0x20u
#define W32_EXCEPTION_COLLIDED_UNWIND 0x40u
#define W32_CXX_EXCEPTION_CODE 0xE06D7363u
#define W32_CXX_EXCEPTION_MAGIC 0x19930520u

// CONTEXT (x64) field offsets used here. The full record is
// 1232 bytes; only the integer/XMM register area is modelled.
#define W32_CTX_SIZE 1232
#define W32_CTX_RAX 0x78
#define W32_CTX_RCX 0x80
#define W32_CTX_RDX 0x88
#define W32_CTX_RBX 0x90
#define W32_CTX_RSP 0x98
#define W32_CTX_RBP 0xA0
#define W32_CTX_RSI 0xA8
#define W32_CTX_RDI 0xB0
#define W32_CTX_R8 0xB8
#define W32_CTX_R9 0xC0
#define W32_CTX_R10 0xC8
#define W32_CTX_R11 0xD0
#define W32_CTX_R12 0xD8
#define W32_CTX_R13 0xE0
#define W32_CTX_R14 0xE8
#define W32_CTX_R15 0xF0
#define W32_CTX_RIP 0xF8
#define W32_CTX_XMM0 0x1A0

struct W32ExceptionRecord {
    w32_u32 code;
    w32_u32 flags;
    struct W32ExceptionRecord* record;
    void* address;
    w32_u32 parameter_count;
    w32_u32 reserved;
    w32_u64 parameters[15];
};
struct W32DispatcherContext {
    w32_u64 control_pc;
    w32_u64 image_base;
    void* function_entry;
    w32_u64 establisher_frame;
    w32_u64 target_ip;
    void* context_record;
    void* language_handler;
    void* handler_data;
    void* history_table;
    w32_u32 scope_index;
    w32_u32 fill0;
};
struct W32RuntimeFunction {
    w32_u32 begin;
    w32_u32 end;
    w32_u32 unwind;
};

static unsigned char* w32_seh_image;
static w32_u32 w32_seh_image_size;
static w32_u32 w32_seh_pdata_rva;
static w32_u32 w32_seh_pdata_size;
static void* w32_seh_unhandled_filter;
static int w32_seh_trace_count;
// The exception currently being handled, for rethrow and
// std::current_exception. Set when a catch is entered.
static void* w32_seh_current_object;
static void* w32_seh_current_throw_info;

static void w32_seh_reset(void) {
    w32_seh_image = (unsigned char*)0;
    w32_seh_image_size = 0;
    w32_seh_pdata_rva = 0;
    w32_seh_pdata_size = 0;
    w32_seh_unhandled_filter = (void*)0;
    w32_seh_trace_count = 0;
    w32_seh_current_object = (void*)0;
    w32_seh_current_throw_info = (void*)0;
}
static void w32_seh_register_image(void* image, w32_u32 image_size,
                                   w32_u32 pdata_rva,
                                   w32_u32 pdata_size) {
    w32_seh_image = (unsigned char*)image;
    w32_seh_image_size = image_size;
    w32_seh_pdata_rva = pdata_rva;
    w32_seh_pdata_size = pdata_size;
}

static w32_u64 w32_ctx_get(const unsigned char* ctx, int offset) {
    w32_u64 value = 0;
    for (int i = 0; i < 8; ++i)
        value |= (w32_u64)ctx[offset + i] << (i * 8);
    return value;
}
static void w32_ctx_set(unsigned char* ctx, int offset, w32_u64 value) {
    for (int i = 0; i < 8; ++i)
        ctx[offset + i] = (unsigned char)(value >> (i * 8));
}
static int w32_ctx_reg_offset(int reg) {
    static const int offsets[16] = {
        W32_CTX_RAX, W32_CTX_RCX, W32_CTX_RDX, W32_CTX_RBX,
        W32_CTX_RSP, W32_CTX_RBP, W32_CTX_RSI, W32_CTX_RDI,
        W32_CTX_R8,  W32_CTX_R9,  W32_CTX_R10, W32_CTX_R11,
        W32_CTX_R12, W32_CTX_R13, W32_CTX_R14, W32_CTX_R15,
    };
    return offsets[reg & 15];
}
static void w32_seh_zero(void* ptr, int size) {
    unsigned char* p = (unsigned char*)ptr;
    for (int i = 0; i < size; ++i) p[i] = 0;
}
static void w32_seh_copy(void* dst, const void* src, int size) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (int i = 0; i < size; ++i) d[i] = s[i];
}
static int w32_seh_in_image(w32_u64 pc) {
    if (!w32_seh_image) return 0;
    w32_u64 base = (w32_u64)(unsigned long)w32_seh_image;
    return pc >= base && pc < base + w32_seh_image_size;
}
static w32_u32 w32_seh_read_u32(w32_u32 rva) {
    const unsigned char* p = w32_seh_image + rva;
    return (w32_u32)p[0] | ((w32_u32)p[1] << 8) |
           ((w32_u32)p[2] << 16) | ((w32_u32)p[3] << 24);
}
static int w32_seh_read_i32(w32_u32 rva) {
    return (int)w32_seh_read_u32(rva);
}

// RtlLookupFunctionEntry: binary search the sorted .pdata table.
static struct W32RuntimeFunction* w32_seh_lookup(w32_u64 pc) {
    if (!w32_seh_in_image(pc) || !w32_seh_pdata_rva) return (void*)0;
    w32_u32 rva = (w32_u32)(pc - (w32_u64)(unsigned long)w32_seh_image);
    int count = (int)(w32_seh_pdata_size / 12);
    int lo = 0, hi = count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        struct W32RuntimeFunction* fn =
            (struct W32RuntimeFunction*)(w32_seh_image +
                                        w32_seh_pdata_rva + mid * 12);
        if (rva < fn->begin) {
            hi = mid - 1;
        } else if (rva >= fn->end) {
            lo = mid + 1;
        } else {
            return fn;
        }
    }
    return (void*)0;
}
static W32_API void* w32_RtlLookupFunctionEntry(w32_u64 pc,
                                                w32_u64* base,
                                                void* history) {
    (void)history;
    if (base) *base = (w32_u64)(unsigned long)w32_seh_image;
    return w32_seh_lookup(pc);
}

// Virtual unwind one frame. `context` is the frame's register
// state (Rip inside the function, Rsp its body stack pointer);
// on return it holds the caller's state. Returns the language
// handler address when the frame has one of the requested type.
static void* w32_seh_virtual_unwind(
    w32_u32 handler_type, struct W32RuntimeFunction* function,
    unsigned char* context, void** handler_data,
    w32_u64* establisher_frame) {
    if (handler_data) *handler_data = (void*)0;
    if (establisher_frame) *establisher_frame = 0;
    w32_u64 rsp = w32_ctx_get(context, W32_CTX_RSP);
    if (!function) {
        // Leaf function: return address is on top of the stack.
        if (establisher_frame) *establisher_frame = rsp;
        w32_ctx_set(context, W32_CTX_RIP, *(w32_u64*)(unsigned long)rsp);
        w32_ctx_set(context, W32_CTX_RSP, rsp + 8);
        return (void*)0;
    }
    w32_u64 pc = w32_ctx_get(context, W32_CTX_RIP);
    w32_u32 pc_rva = w32_seh_in_image(pc)
                         ? (w32_u32)(pc - (w32_u64)(unsigned long)
                                               w32_seh_image)
                         : function->begin;
    const unsigned char* info = w32_seh_image + function->unwind;
    int version = info[0] & 7;
    int flags = info[0] >> 3;
    int prolog_size = info[1];
    int code_count = info[2];
    int frame_reg = info[3] & 15;
    int frame_offset = info[3] >> 4;
    (void)version;
    w32_u64 establisher = rsp;
    if (frame_reg != 0) {
        establisher =
            w32_ctx_get(context, w32_ctx_reg_offset(frame_reg)) -
            (w32_u64)frame_offset * 16;
    }
    if (establisher_frame) *establisher_frame = establisher;

    void* handler = (void*)0;
    const unsigned char* codes = info + 4;
    int code_slots = (code_count + 1) & ~1;
    if ((flags & 3) && (flags & (int)handler_type)) {
        w32_u32 handler_rva = w32_seh_read_u32(
            function->unwind + 4 + (w32_u32)code_slots * 2);
        handler = w32_seh_image + handler_rva;
        if (handler_data) {
            *handler_data =
                w32_seh_image + function->unwind + 4 +
                (w32_u32)code_slots * 2 + 4;
        }
    }
    if (flags & 4) {
        // Chained unwind info: the handler data slot holds the
        // primary function's RUNTIME_FUNCTION. Unwind through the
        // primary first, then apply this segment's codes is not
        // correct in general; Windows treats the chain as one
        // prologue. The primary entry describes the real
        // prologue, so delegate to it and keep this frame's
        // handler (a chained segment rarely carries its own).
        w32_u32 primary_rva = function->unwind + 4 +
                              (w32_u32)code_slots * 2;
        struct W32RuntimeFunction* primary =
            (struct W32RuntimeFunction*)(w32_seh_image + primary_rva);
        void* primary_data = (void*)0;
        w32_u64 primary_establisher = 0;
        void* primary_handler = w32_seh_virtual_unwind(
            handler_type, primary, context, &primary_data,
            &primary_establisher);
        if (establisher_frame) *establisher_frame = primary_establisher;
        if (handler) return handler;
        if (handler_data) *handler_data = primary_data;
        return primary_handler;
    }

    int in_prolog = pc_rva < function->begin + (w32_u32)prolog_size;
    int machframe = 0;
    for (int i = 0; i < code_count;) {
        int code_offset = codes[i * 2];
        int op = codes[i * 2 + 1] & 15;
        int op_info = codes[i * 2 + 1] >> 4;
        int slots = 1;
        if (op == 1) slots = op_info == 0 ? 2 : 3;
        else if (op == 4 || op == 6) slots = 2;
        else if (op == 5 || op == 7) slots = 3;
        // Codes describe prologue steps; only the steps already
        // executed at this PC are undone. In the body (the usual
        // exception case) that is all of them.
        if (!in_prolog ||
            pc_rva >= function->begin + (w32_u32)code_offset) {
            switch (op) {
            case 0: // UWOP_PUSH_NONVOL
                w32_ctx_set(context, w32_ctx_reg_offset(op_info),
                            *(w32_u64*)(unsigned long)rsp);
                rsp += 8;
                break;
            case 1: // UWOP_ALLOC_LARGE
                if (op_info == 0) {
                    rsp += (w32_u64)(codes[(i + 1) * 2] |
                                     (codes[(i + 1) * 2 + 1] << 8)) *
                           8;
                } else {
                    rsp += w32_seh_read_u32(function->unwind + 4 +
                                            (w32_u32)(i + 1) * 2);
                }
                break;
            case 2: // UWOP_ALLOC_SMALL
                rsp += (w32_u64)(op_info + 1) * 8;
                break;
            case 3: // UWOP_SET_FPREG
                rsp = w32_ctx_get(context,
                                  w32_ctx_reg_offset(frame_reg)) -
                      (w32_u64)frame_offset * 16;
                break;
            case 4: { // UWOP_SAVE_NONVOL
                w32_u64 offset =
                    (w32_u64)(codes[(i + 1) * 2] |
                              (codes[(i + 1) * 2 + 1] << 8)) *
                    8;
                w32_ctx_set(
                    context, w32_ctx_reg_offset(op_info),
                    *(w32_u64*)(unsigned long)(establisher + offset));
                break;
            }
            case 5: { // UWOP_SAVE_NONVOL_FAR
                w32_u64 offset = w32_seh_read_u32(
                    function->unwind + 4 + (w32_u32)(i + 1) * 2);
                w32_ctx_set(
                    context, w32_ctx_reg_offset(op_info),
                    *(w32_u64*)(unsigned long)(establisher + offset));
                break;
            }
            case 6:   // UWOP_SAVE_XMM128
            case 7: { // UWOP_SAVE_XMM128_FAR
                w32_u64 offset;
                if (op == 6) {
                    offset = (w32_u64)(codes[(i + 1) * 2] |
                                       (codes[(i + 1) * 2 + 1] << 8)) *
                             16;
                } else {
                    offset = w32_seh_read_u32(
                        function->unwind + 4 + (w32_u32)(i + 1) * 2);
                }
                const unsigned char* src =
                    (const unsigned char*)(unsigned long)(establisher +
                                                          offset);
                unsigned char* dst =
                    context + W32_CTX_XMM0 + op_info * 16;
                for (int b = 0; b < 16; ++b) dst[b] = src[b];
                break;
            }
            case 8: // UWOP_PUSH_MACHFRAME
                machframe = 1;
                if (op_info) rsp += 8; // error code present
                w32_ctx_set(context, W32_CTX_RIP,
                            *(w32_u64*)(unsigned long)rsp);
                rsp += 8;  // Rip
                rsp += 8;  // SegCs
                rsp += 8;  // EFlags
                w32_u64 new_rsp =
                    *(w32_u64*)(unsigned long)rsp;
                rsp = new_rsp;
                break;
            default:
                // UWOP_EPILOG and newer codes: nothing to undo
                // for register restoration here.
                break;
            }
        }
        i += slots;
    }
    if (!machframe) {
        w32_ctx_set(context, W32_CTX_RIP,
                    *(w32_u64*)(unsigned long)rsp);
        rsp += 8;
    }
    w32_ctx_set(context, W32_CTX_RSP, rsp);
    return handler;
}
static W32_API void* w32_RtlVirtualUnwind(
    w32_u32 type, w32_u64 base, w32_u64 pc, void* function,
    void* context, void** handler, w32_u64* establisher,
    void* pointers) {
    (void)base;
    (void)pointers;
    if (!context) {
        if (handler) *handler = (void*)0;
        if (establisher) *establisher = 0;
        return (void*)0;
    }
    unsigned char* ctx = (unsigned char*)context;
    if (w32_ctx_get(ctx, W32_CTX_RIP) == 0)
        w32_ctx_set(ctx, W32_CTX_RIP, pc);
    void* data = (void*)0;
    void* found = w32_seh_virtual_unwind(
        type, (struct W32RuntimeFunction*)function, ctx, &data,
        establisher);
    if (handler) *handler = found;
    return found;
}

// Resume execution with a captured context. Loads the
// non-volatile registers, stack pointer and instruction
// pointer and jumps; the dispatcher frames are abandoned,
// which is exactly what unwinding to a catch handler means.
__attribute__((used)) unsigned char w32_seh_resume_context[W32_CTX_SIZE]
    __attribute__((aligned(16)));
__asm__(
    ".globl w32_seh_resume\n"
    "w32_seh_resume:\n"
    "lea w32_seh_resume_context(%rip), %rax\n"
    "movaps 0x200(%rax), %xmm6\n"
    "movaps 0x210(%rax), %xmm7\n"
    "movaps 0x220(%rax), %xmm8\n"
    "movaps 0x230(%rax), %xmm9\n"
    "movaps 0x240(%rax), %xmm10\n"
    "movaps 0x250(%rax), %xmm11\n"
    "movaps 0x260(%rax), %xmm12\n"
    "movaps 0x270(%rax), %xmm13\n"
    "movaps 0x280(%rax), %xmm14\n"
    "movaps 0x290(%rax), %xmm15\n"
    "mov 0x90(%rax), %rbx\n"
    "mov 0xa0(%rax), %rbp\n"
    "mov 0xa8(%rax), %rsi\n"
    "mov 0xb0(%rax), %rdi\n"
    "mov 0xd8(%rax), %r12\n"
    "mov 0xe0(%rax), %r13\n"
    "mov 0xe8(%rax), %r14\n"
    "mov 0xf0(%rax), %r15\n"
    "mov 0x78(%rax), %rcx\n"
    "mov %rcx, w32_seh_resume_rax(%rip)\n"
    "mov 0xf8(%rax), %rcx\n"
    "mov 0x98(%rax), %rsp\n"
    "mov w32_seh_resume_rax(%rip), %rax\n"
    "jmp *%rcx\n");
extern void w32_seh_resume(void) __attribute__((noreturn));
__attribute__((used)) w32_u64 w32_seh_resume_rax;

static void w32_seh_resume_with(const unsigned char* context,
                                w32_u64 rip, w32_u64 rsp,
                                w32_u64 rax) {
    w32_seh_copy(w32_seh_resume_context, context, W32_CTX_SIZE);
    w32_ctx_set(w32_seh_resume_context, W32_CTX_RIP, rip);
    w32_ctx_set(w32_seh_resume_context, W32_CTX_RSP, rsp);
    w32_ctx_set(w32_seh_resume_context, W32_CTX_RAX, rax);
    w32_seh_resume();
}

// One frame of an in-progress dispatch. The search pass fills
// this in; the C++ handler's unwind pass reads it to run
// destructor funclets in the frames between throw and catch.
#define W32_SEH_MAX_FRAMES 128
struct W32SehFrame {
    unsigned char context[W32_CTX_SIZE];
    struct W32RuntimeFunction* function;
    w32_u64 establisher;
    void* handler;
    void* handler_data;
};
static struct W32SehFrame w32_seh_frames[W32_SEH_MAX_FRAMES];
static int w32_seh_frame_count;
static struct W32ExceptionRecord* w32_seh_active_record;
static int w32_seh_dispatch_depth;

typedef int (*W32LanguageHandler)(struct W32ExceptionRecord*,
                                  w32_u64, void*,
                                  struct W32DispatcherContext*)
    __attribute__((ms_abi));

// Call a frame's language handler for the unwind pass.
static void w32_seh_call_unwind_handler(int index, w32_u32 flags) {
    struct W32SehFrame* frame = &w32_seh_frames[index];
    if (!frame->handler) return;
    struct W32ExceptionRecord record = *w32_seh_active_record;
    record.flags |= flags;
    struct W32DispatcherContext dispatcher;
    w32_seh_zero(&dispatcher, (int)sizeof(dispatcher));
    dispatcher.control_pc =
        w32_ctx_get(frame->context, W32_CTX_RIP);
    dispatcher.image_base = (w32_u64)(unsigned long)w32_seh_image;
    dispatcher.function_entry = frame->function;
    dispatcher.establisher_frame = frame->establisher;
    dispatcher.context_record = frame->context;
    dispatcher.language_handler = frame->handler;
    dispatcher.handler_data = frame->handler_data;
    ((W32LanguageHandler)frame->handler)(&record,
                                         frame->establisher,
                                         frame->context,
                                         &dispatcher);
}

// Unwind pass: run unwind handlers for frames [0, target), then
// the target frame's handler with TARGET_UNWIND. The target
// frame index is the frame whose handler found the catch.
static void w32_seh_unwind_to(int target_index) {
    for (int i = 0; i < target_index; ++i)
        w32_seh_call_unwind_handler(i, W32_EXCEPTION_UNWINDING);
    if (target_index >= 0 && target_index < w32_seh_frame_count)
        w32_seh_call_unwind_handler(
            target_index,
            W32_EXCEPTION_UNWINDING | W32_EXCEPTION_TARGET_UNWIND);
}
static int w32_seh_current_frame_index(w32_u64 establisher) {
    for (int i = 0; i < w32_seh_frame_count; ++i)
        if (w32_seh_frames[i].establisher == establisher) return i;
    return -1;
}

// Dispatch an exception from a captured context. Returns only
// when a handler asks to continue execution (the context is
// then the resumed state) or when no handler is found.
static int w32_seh_dispatch(struct W32ExceptionRecord* record,
                            unsigned char* context) {
    if (w32_seh_dispatch_depth >= 4) return 0;
    ++w32_seh_dispatch_depth;
    struct W32ExceptionRecord* saved_record = w32_seh_active_record;
    int saved_count = w32_seh_frame_count;
    w32_seh_active_record = record;
    w32_seh_frame_count = 0;

    unsigned char current[W32_CTX_SIZE];
    w32_seh_copy(current, context, W32_CTX_SIZE);
    int handled = 0;
    for (int depth = 0; depth < W32_SEH_MAX_FRAMES; ++depth) {
        w32_u64 rip = w32_ctx_get(current, W32_CTX_RIP);
        w32_u64 rsp = w32_ctx_get(current, W32_CTX_RSP);
        if (!rip || !rsp) break;
        if (!w32_seh_in_image(rip)) {
            if (w32_seh_trace_count < 40) {
                ++w32_seh_trace_count;
                print("win32 seh: search reached non-image frame, "
                      "stopping\n");
            }
            break;
        }
        struct W32RuntimeFunction* function = w32_seh_lookup(rip);
        int index = w32_seh_frame_count;
        if (index >= W32_SEH_MAX_FRAMES) break;
        struct W32SehFrame* frame = &w32_seh_frames[index];
        w32_seh_copy(frame->context, current, W32_CTX_SIZE);
        frame->function = function;
        unsigned char next[W32_CTX_SIZE];
        w32_seh_copy(next, current, W32_CTX_SIZE);
        frame->handler = w32_seh_virtual_unwind(
            1 /* UNW_FLAG_EHANDLER */, function, next,
            &frame->handler_data, &frame->establisher);
        ++w32_seh_frame_count;
        if (frame->handler) {
            struct W32DispatcherContext dispatcher;
            w32_seh_zero(&dispatcher, (int)sizeof(dispatcher));
            dispatcher.control_pc = rip;
            dispatcher.image_base =
                (w32_u64)(unsigned long)w32_seh_image;
            dispatcher.function_entry = function;
            dispatcher.establisher_frame = frame->establisher;
            dispatcher.context_record = frame->context;
            dispatcher.language_handler = frame->handler;
            dispatcher.handler_data = frame->handler_data;
            int disposition = ((W32LanguageHandler)frame->handler)(
                record, frame->establisher, frame->context,
                &dispatcher);
            if (disposition == 0) {
                // ExceptionContinueExecution.
                w32_seh_copy(context, frame->context, W32_CTX_SIZE);
                handled = 1;
                break;
            }
            // ContinueSearch / Nested / Collided: keep walking.
            // A handler that found a catch (the C++ handler)
            // unwinds and resumes itself and never returns here.
        }
        w32_u64 next_rsp = w32_ctx_get(next, W32_CTX_RSP);
        if (next_rsp <= rsp) break; // stack must grow upward
        w32_seh_copy(current, next, W32_CTX_SIZE);
    }
    w32_seh_active_record = saved_record;
    w32_seh_frame_count = saved_count;
    --w32_seh_dispatch_depth;
    return handled;
}

// RtlUnwindEx: unwind to a target frame and resume at target_ip
// (or at the target frame's return address when target_ip is 0).
static W32_API void w32_RtlUnwindEx(w32_u64 target_frame,
                                    w32_u64 target_ip,
                                    struct W32ExceptionRecord* record,
                                    void* return_value,
                                    void* context, void* history) {
    (void)history;
    struct W32ExceptionRecord local;
    if (!record) {
        w32_seh_zero(&local, (int)sizeof(local));
        local.code = 0xC0000027u; // STATUS_UNWIND
        record = &local;
    }
    unsigned char ctx[W32_CTX_SIZE];
    if (context) {
        w32_seh_copy(ctx, context, W32_CTX_SIZE);
    } else {
        w32_seh_zero(ctx, W32_CTX_SIZE);
    }
    // Walk from the supplied context, running unwind handlers,
    // until the target frame is reached.
    struct W32ExceptionRecord* saved = w32_seh_active_record;
    int saved_count = w32_seh_frame_count;
    w32_seh_active_record = record;
    w32_seh_frame_count = 0;
    for (int depth = 0; depth < W32_SEH_MAX_FRAMES; ++depth) {
        w32_u64 rip = w32_ctx_get(ctx, W32_CTX_RIP);
        if (!w32_seh_in_image(rip)) break;
        struct W32RuntimeFunction* function = w32_seh_lookup(rip);
        int index = w32_seh_frame_count;
        if (index >= W32_SEH_MAX_FRAMES) break;
        struct W32SehFrame* frame = &w32_seh_frames[index];
        w32_seh_copy(frame->context, ctx, W32_CTX_SIZE);
        frame->function = function;
        unsigned char next[W32_CTX_SIZE];
        w32_seh_copy(next, ctx, W32_CTX_SIZE);
        frame->handler = w32_seh_virtual_unwind(
            2 /* UNW_FLAG_UHANDLER */, function, next,
            &frame->handler_data, &frame->establisher);
        ++w32_seh_frame_count;
        if (frame->establisher == target_frame) {
            w32_seh_unwind_to(index);
            w32_u64 resume_rip =
                target_ip ? target_ip
                          : w32_ctx_get(next, W32_CTX_RIP);
            w32_u64 resume_rsp = w32_ctx_get(frame->context,
                                             W32_CTX_RSP);
            w32_seh_active_record = saved;
            w32_seh_frame_count = saved_count;
            w32_seh_resume_with(frame->context, resume_rip,
                                resume_rsp,
                                (w32_u64)(unsigned long)return_value);
        }
        w32_seh_copy(ctx, next, W32_CTX_SIZE);
    }
    w32_seh_active_record = saved;
    w32_seh_frame_count = saved_count;
    print("win32 seh: RtlUnwindEx target frame not found\n");
    w32_ExitProcess(3);
}
static W32_API void w32_RtlUnwind(void* target_frame, void* target_ip,
                                  struct W32ExceptionRecord* record,
                                  void* return_value) {
    // The classic RtlUnwind has no context argument; the caller
    // frame is the target in the common usage. Without a
    // captured context there is nothing truthful to resume, so
    // this path is reported rather than faked.
    (void)target_frame;
    (void)target_ip;
    (void)record;
    (void)return_value;
    print("win32 seh: RtlUnwind without context is not "
          "supported\n");
    w32_ExitProcess(3);
}

// ---- MSVC C++ exception handling (__CxxFrameHandler3) --------
// FuncInfo (x64, RVA based), 40 bytes:
//   magic, maxState, unwindMap, nTryBlocks, tryBlockMap,
//   nIPMapEntries, ipToStateMap, dispUnwindHelp, esTypeList,
//   ehFlags
// UnwindMapEntry { int toState; int actionRVA; }
// TryBlockMapEntry { int tryLow, tryHigh, catchHigh, nCatches;
//                    int handlerArrayRVA; }
// HandlerType { int adjectives; int typeRVA; int dispCatchObj;
//               int handlerRVA; int dispFrame; }
// IPToStateMapEntry { int ipRVA; int state; }

static int w32_cxx_state_for_ip(const unsigned char* func_info,
                                w32_u64 control_pc) {
    int count = w32_seh_read_i32(
        (w32_u32)((func_info + 20) - w32_seh_image));
    w32_u32 map_rva = w32_seh_read_u32(
        (w32_u32)((func_info + 24) - w32_seh_image));
    if (!count || !map_rva) return -1;
    w32_u32 ip = (w32_u32)(control_pc -
                           (w32_u64)(unsigned long)w32_seh_image);
    if (ip > 0) --ip; // control PC is a return address
    int state = -1;
    for (int i = 0; i < count; ++i) {
        w32_u32 entry_ip = w32_seh_read_u32(map_rva + (w32_u32)i * 8);
        if (entry_ip > ip) break;
        state = w32_seh_read_i32(map_rva + (w32_u32)i * 8 + 4);
    }
    return state;
}
// Run destructor funclets from `state` down to `target_state`.
static void w32_cxx_unwind_state(const unsigned char* func_info,
                                 w32_u64 establisher, int state,
                                 int target_state) {
    w32_u32 map_rva = w32_seh_read_u32(
        (w32_u32)((func_info + 8) - w32_seh_image));
    int max_state = w32_seh_read_i32(
        (w32_u32)((func_info + 4) - w32_seh_image));
    int guard = 0;
    while (state > target_state && state >= 0 &&
           state < max_state && guard++ < 1024) {
        int to_state =
            w32_seh_read_i32(map_rva + (w32_u32)state * 8);
        w32_u32 action_rva =
            w32_seh_read_u32(map_rva + (w32_u32)state * 8 + 4);
        if (action_rva) {
            typedef void (*Funclet)(void*, void*)
                __attribute__((ms_abi));
            Funclet fn = (Funclet)(w32_seh_image + action_rva);
            fn((void*)(w32_seh_image + action_rva),
               (void*)(unsigned long)establisher);
        }
        if (to_state == state) break;
        state = to_state;
    }
}
// Does a catch handler accept this thrown object? Compares the
// handler's type descriptor name against the catchable types in
// ThrowInfo; ellipsis (adjectives & 0x40) accepts everything.
static int w32_cxx_handler_matches(int adjectives, w32_u32 type_rva,
                                   void* throw_info,
                                   void** matched_object,
                                   int* matched_size,
                                   void** copy_function) {
    *matched_object = (void*)0;
    *matched_size = 0;
    *copy_function = (void*)0;
    if (adjectives & 0x40) return 1; // catch (...)
    if (!type_rva || !throw_info) return 0;
    const char* wanted =
        (const char*)(w32_seh_image + type_rva + 16);
    const unsigned char* info = (const unsigned char*)throw_info;
    w32_u32 array_rva = w32_seh_read_u32(
        (w32_u32)((info + 12) - w32_seh_image));
    if (!array_rva) return 0;
    int count = w32_seh_read_i32(array_rva);
    for (int i = 0; i < count && i < 64; ++i) {
        w32_u32 catchable_rva =
            w32_seh_read_u32(array_rva + 4 + (w32_u32)i * 4);
        if (!catchable_rva) continue;
        int properties = w32_seh_read_i32(catchable_rva);
        w32_u32 this_type = w32_seh_read_u32(catchable_rva + 4);
        if (!this_type) continue;
        const char* name =
            (const char*)(w32_seh_image + this_type + 16);
        int equal = 1;
        for (int c = 0;; ++c) {
            if (wanted[c] != name[c]) {
                equal = 0;
                break;
            }
            if (!wanted[c]) break;
        }
        if (!equal) continue;
        int mdisp = w32_seh_read_i32(catchable_rva + 8);
        int pdisp = w32_seh_read_i32(catchable_rva + 12);
        int vdisp = w32_seh_read_i32(catchable_rva + 16);
        (void)properties;
        (void)pdisp;
        (void)vdisp;
        *matched_object =
            (void*)((unsigned char*)w32_seh_current_object + mdisp);
        *matched_size = w32_seh_read_i32(catchable_rva + 20);
        w32_u32 copy_rva = w32_seh_read_u32(catchable_rva + 24);
        if (copy_rva) *copy_function = w32_seh_image + copy_rva;
        return 1;
    }
    return 0;
}

static W32_API int w32_crt__CxxFrameHandler3(
    struct W32ExceptionRecord* record, w32_u64 establisher,
    void* context, struct W32DispatcherContext* dispatcher) {
    if (!record || !dispatcher || !dispatcher->handler_data)
        return 1; // ExceptionContinueSearch
    // Language-specific data for the C++ handlers is the RVA of
    // the FuncInfo record, not the record itself.
    w32_u32 func_info_rva = w32_seh_read_u32(
        (w32_u32)((const unsigned char*)dispatcher->handler_data -
                  w32_seh_image));
    if (!func_info_rva) return 1;
    const unsigned char* func_info = w32_seh_image + func_info_rva;
    w32_u32 magic = w32_seh_read_u32(func_info_rva);
    if (magic != 0x19930520u && magic != 0x19930521u &&
        magic != 0x19930522u) {
        return 1;
    }
    int state = w32_cxx_state_for_ip(func_info,
                                     dispatcher->control_pc);
    if (record->flags & W32_EXCEPTION_UNWINDING) {
        // Unwind pass for this frame: run destructors for the
        // states being left. On TARGET_UNWIND the catch handler
        // in the search pass already chose the target state via
        // w32_seh_unwind_to ordering; here we unwind to -1 for
        // frames being destroyed, and the search-pass code runs
        // the target frame's own partial unwind itself, so skip
        // when this is the target.
        if (!(record->flags & W32_EXCEPTION_TARGET_UNWIND))
            w32_cxx_unwind_state(func_info, establisher, state, -1);
        return 1;
    }
    if (record->code != W32_CXX_EXCEPTION_CODE ||
        record->parameter_count < 3 ||
        record->parameters[0] != W32_CXX_EXCEPTION_MAGIC) {
        return 1;
    }
    void* object = (void*)(unsigned long)record->parameters[1];
    void* throw_info = (void*)(unsigned long)record->parameters[2];
    w32_seh_current_object = object;
    w32_seh_current_throw_info = throw_info;

    int try_count = w32_seh_read_i32(
        (w32_u32)((func_info + 12) - w32_seh_image));
    w32_u32 try_map_rva = w32_seh_read_u32(
        (w32_u32)((func_info + 16) - w32_seh_image));
    for (int t = 0; t < try_count; ++t) {
        w32_u32 entry = try_map_rva + (w32_u32)t * 20;
        int try_low = w32_seh_read_i32(entry);
        int try_high = w32_seh_read_i32(entry + 4);
        int catch_high = w32_seh_read_i32(entry + 8);
        int catch_count = w32_seh_read_i32(entry + 12);
        w32_u32 handlers_rva = w32_seh_read_u32(entry + 16);
        if (state < try_low || state > try_high) continue;
        for (int c = 0; c < catch_count; ++c) {
            w32_u32 handler_entry = handlers_rva + (w32_u32)c * 20;
            int adjectives = w32_seh_read_i32(handler_entry);
            w32_u32 type_rva = w32_seh_read_u32(handler_entry + 4);
            int disp_catch_obj =
                w32_seh_read_i32(handler_entry + 8);
            w32_u32 handler_rva =
                w32_seh_read_u32(handler_entry + 12);
            void* matched = (void*)0;
            int matched_size = 0;
            void* copy_function = (void*)0;
            if (!w32_cxx_handler_matches(adjectives, type_rva,
                                         throw_info, &matched,
                                         &matched_size,
                                         &copy_function))
                continue;
            // Found the catch. Unwind intermediate frames, then
            // this frame's states above the catch, copy the
            // object, call the catch funclet and resume at its
            // continuation. This never returns.
            int frame_index =
                w32_seh_current_frame_index(establisher);
            if (frame_index > 0) w32_seh_unwind_to(frame_index);
            w32_cxx_unwind_state(func_info, establisher, state,
                                 catch_high);
            if (disp_catch_obj != 0) {
                void* slot =
                    (void*)(unsigned long)(establisher +
                                          (w32_u64)(w32_i64)
                                              disp_catch_obj);
                if (adjectives & 0x08) {
                    // Reference catch: slot holds the pointer.
                    *(void**)slot = matched ? matched : object;
                } else if (copy_function) {
                    typedef void* (*CopyFn)(void*, void*, int)
                        __attribute__((ms_abi));
                    ((CopyFn)copy_function)(slot, matched, 1);
                } else if (matched && matched_size > 0) {
                    w32_seh_copy(slot, matched, matched_size);
                }
            }
            typedef void* (*CatchFunclet)(void*, void*)
                __attribute__((ms_abi));
            CatchFunclet funclet =
                (CatchFunclet)(w32_seh_image + handler_rva);
            void* continuation = funclet(
                (void*)(w32_seh_image + handler_rva),
                (void*)(unsigned long)establisher);
            unsigned char* frame_context =
                (unsigned char*)context;
            w32_u64 resume_rsp =
                w32_ctx_get(frame_context, W32_CTX_RSP);
            if (w32_seh_trace_count < 40) {
                ++w32_seh_trace_count;
                print("win32 seh: C++ exception caught, resuming\n");
            }
            w32_seh_resume_with(
                frame_context,
                (w32_u64)(unsigned long)continuation, resume_rsp,
                0);
        }
    }
    return 1; // ExceptionContinueSearch
}

// __C_specific_handler: __try/__except/__finally scope tables.
// Handler data: { u32 count; entries { u32 begin, end, handler,
// target } } with RVAs; handler is a filter funclet RVA, 1 for
// EXCEPTION_EXECUTE_HANDLER, or 0 with target 0 for __finally
// (handler is then the finally funclet).
static W32_API int w32_crt__C_specific_handler(
    struct W32ExceptionRecord* record, w32_u64 establisher,
    void* context, struct W32DispatcherContext* dispatcher) {
    if (!record || !dispatcher || !dispatcher->handler_data)
        return 1;
    const unsigned char* table =
        (const unsigned char*)dispatcher->handler_data;
    w32_u32 table_rva = (w32_u32)(table - w32_seh_image);
    w32_u32 count = w32_seh_read_u32(table_rva);
    w32_u32 pc_rva = (w32_u32)(dispatcher->control_pc -
                               (w32_u64)(unsigned long)w32_seh_image);
    if (pc_rva > 0) --pc_rva;
    for (w32_u32 i = 0; i < count && i < 256; ++i) {
        w32_u32 entry = table_rva + 4 + i * 16;
        w32_u32 begin = w32_seh_read_u32(entry);
        w32_u32 end = w32_seh_read_u32(entry + 4);
        w32_u32 handler_rva = w32_seh_read_u32(entry + 8);
        w32_u32 target_rva = w32_seh_read_u32(entry + 12);
        if (pc_rva < begin || pc_rva >= end) continue;
        if (record->flags & W32_EXCEPTION_UNWINDING) {
            if (target_rva == 0 && handler_rva > 1) {
                typedef void (*FinallyFunclet)(int, w32_u64)
                    __attribute__((ms_abi));
                ((FinallyFunclet)(w32_seh_image + handler_rva))(
                    1, establisher);
            }
            continue;
        }
        int execute = 0;
        if (handler_rva == 1) {
            execute = 1;
        } else if (handler_rva > 1 && target_rva != 0) {
            // Filter funclet: returns EXCEPTION_EXECUTE_HANDLER
            // (1), EXCEPTION_CONTINUE_SEARCH (0) or
            // EXCEPTION_CONTINUE_EXECUTION (-1).
            struct {
                struct W32ExceptionRecord* record;
                void* context;
            } pointers;
            pointers.record = record;
            pointers.context = context;
            typedef int (*FilterFunclet)(void*, w32_u64)
                __attribute__((ms_abi));
            int result = ((FilterFunclet)(w32_seh_image +
                                          handler_rva))(
                &pointers, establisher);
            if (result < 0) return 0; // continue execution
            execute = result > 0;
        }
        if (execute && target_rva) {
            int frame_index =
                w32_seh_current_frame_index(establisher);
            if (frame_index > 0) w32_seh_unwind_to(frame_index);
            unsigned char* frame_context = (unsigned char*)context;
            w32_seh_resume_with(
                frame_context,
                (w32_u64)(unsigned long)(w32_seh_image + target_rva),
                w32_ctx_get(frame_context, W32_CTX_RSP), 0);
        }
    }
    return 1;
}


// ---- MSVC C++ exception handling (__CxxFrameHandler4) --------
// FuncInfo4 is the compressed EH format Visual Studio 2019+
// emits: a flag byte, optional BBT flags, RVA fields for the
// unwind / try-block / IP-to-state maps, and compressed
// unsigned integers whose low bits tag the length. The layout
// below follows the publicly documented format (Microsoft
// SizeBench's EH parser and the LLVM WinEH documentation);
// no third-party runtime code is copied.
struct W32FuncInfo4 {
    int flags;
    w32_u32 unwind_map_rva;
    w32_u32 try_map_rva;
    w32_u32 ip_map_rva;
};
static w32_u32 w32_fh4_read_compressed(const unsigned char** cursor) {
    const unsigned char* p = *cursor;
    w32_u32 b0 = p[0];
    if ((b0 & 1) == 0) {
        *cursor = p + 1;
        return b0 >> 1;
    }
    if ((b0 & 3) == 1) {
        *cursor = p + 2;
        return (b0 >> 2) | ((w32_u32)p[1] << 6);
    }
    if ((b0 & 7) == 3) {
        *cursor = p + 3;
        return (b0 >> 3) | ((w32_u32)p[1] << 5) |
               ((w32_u32)p[2] << 13);
    }
    if ((b0 & 15) == 7) {
        *cursor = p + 4;
        return (b0 >> 4) | ((w32_u32)p[1] << 4) |
               ((w32_u32)p[2] << 12) | ((w32_u32)p[3] << 20);
    }
    *cursor = p + 5;
    return (w32_u32)p[1] | ((w32_u32)p[2] << 8) |
           ((w32_u32)p[3] << 16) | ((w32_u32)p[4] << 24);
}
static int w32_fh4_parse(w32_u32 rva, struct W32FuncInfo4* out) {
    if (!rva) return 0;
    const unsigned char* p = w32_seh_image + rva;
    out->flags = p[0];
    ++p;
    if (out->flags & 0x04) (void)w32_fh4_read_compressed(&p);
    out->unwind_map_rva = 0;
    out->try_map_rva = 0;
    if (out->flags & 0x08) {
        out->unwind_map_rva =
            w32_seh_read_u32((w32_u32)(p - w32_seh_image));
        p += 4;
    }
    if (out->flags & 0x10) {
        out->try_map_rva =
            w32_seh_read_u32((w32_u32)(p - w32_seh_image));
        p += 4;
    }
    out->ip_map_rva = w32_seh_read_u32((w32_u32)(p - w32_seh_image));
    return 1;
}
static int w32_fh4_state_for_ip(const struct W32FuncInfo4* info,
                                w32_u32 function_begin,
                                w32_u64 control_pc) {
    if (!info->ip_map_rva) return -1;
    w32_u32 ip_map_rva = info->ip_map_rva;
    w32_u32 base_rva = function_begin;
    if (info->flags & 0x02) {
        // Separated code: a segment table maps each code
        // fragment's start RVA to its own IP-to-state map.
        const unsigned char* p = w32_seh_image + ip_map_rva;
        w32_u32 segments = w32_fh4_read_compressed(&p);
        int found = 0;
        for (w32_u32 i = 0; i < segments && i < 256; ++i) {
            w32_u32 start =
                w32_seh_read_u32((w32_u32)(p - w32_seh_image));
            w32_u32 map =
                w32_seh_read_u32((w32_u32)(p + 4 - w32_seh_image));
            p += 8;
            if (start == function_begin) {
                base_rva = start;
                ip_map_rva = map;
                found = 1;
                break;
            }
        }
        if (!found) return -1;
    }
    const unsigned char* p = w32_seh_image + ip_map_rva;
    w32_u32 count = w32_fh4_read_compressed(&p);
    w32_u32 ip = (w32_u32)(control_pc -
                           (w32_u64)(unsigned long)w32_seh_image);
    if (ip > 0) --ip; // control PC is a return address
    w32_u32 current = base_rva;
    int state = -1;
    for (w32_u32 i = 0; i < count && i < 65536; ++i) {
        current += w32_fh4_read_compressed(&p);
        int entry_state = (int)w32_fh4_read_compressed(&p) - 1;
        if (current > ip) break;
        state = entry_state;
    }
    return state;
}
// Run FH4 unwind actions from `state` down to `target_state`.
// Entry types: 0 none, 1 destructor on object at frame+offset,
// 2 destructor on pointer at frame+offset, 3 unwind funclet.
static void w32_fh4_unwind_state(const struct W32FuncInfo4* info,
                                 w32_u64 establisher, int state,
                                 int target_state) {
    if (!info->unwind_map_rva || state < 0) return;
    const unsigned char* map = w32_seh_image + info->unwind_map_rva;
    const unsigned char* p = map;
    w32_u32 count = w32_fh4_read_compressed(&p);
    if (count > 4096) count = 4096;
    // Record each entry's offset so the byte-distance chain can
    // be resolved back to state numbers.
    static w32_u32 offsets[4096];
    const unsigned char* scan = p;
    for (w32_u32 i = 0; i < count; ++i) {
        offsets[i] = (w32_u32)(scan - map);
        w32_u32 offset_and_type = w32_fh4_read_compressed(&scan);
        int type = (int)(offset_and_type & 3);
        if (type == 1 || type == 2) {
            scan += 4;
            (void)w32_fh4_read_compressed(&scan);
        } else if (type == 3) {
            scan += 4;
        }
    }
    int guard = 0;
    while (state > target_state && state >= 0 &&
           (w32_u32)state < count && guard++ < 4096) {
        const unsigned char* entry = map + offsets[state];
        const unsigned char* cursor = entry;
        w32_u32 offset_and_type = w32_fh4_read_compressed(&cursor);
        int type = (int)(offset_and_type & 3);
        w32_u32 next_offset = offset_and_type >> 2;
        if (type == 1 || type == 2) {
            w32_u32 action_rva =
                w32_seh_read_u32((w32_u32)(cursor - w32_seh_image));
            cursor += 4;
            w32_u32 object_offset = w32_fh4_read_compressed(&cursor);
            if (action_rva) {
                typedef void (*Destructor)(void*)
                    __attribute__((ms_abi));
                void* object =
                    (void*)(unsigned long)(establisher +
                                          object_offset);
                if (type == 2) object = *(void**)object;
                if (object)
                    ((Destructor)(w32_seh_image + action_rva))(
                        object);
            }
        } else if (type == 3) {
            w32_u32 action_rva =
                w32_seh_read_u32((w32_u32)(cursor - w32_seh_image));
            if (action_rva) {
                typedef void (*Funclet)(void*, void*)
                    __attribute__((ms_abi));
                void* funclet = w32_seh_image + action_rva;
                ((Funclet)funclet)(
                    funclet, (void*)(unsigned long)establisher);
            }
        }
        if (!next_offset) break;
        w32_u32 target_offset = offsets[state] - next_offset;
        int next_state = -1;
        for (w32_u32 i = 0; i < count; ++i) {
            if (offsets[i] == target_offset) {
                next_state = (int)i;
                break;
            }
        }
        if (next_state < 0 || next_state >= state) break;
        state = next_state;
    }
}

static W32_API int w32_crt_CxxFrameHandler4(
    struct W32ExceptionRecord* record, w32_u64 establisher,
    void* context, struct W32DispatcherContext* dispatcher) {
    if (!record || !dispatcher || !dispatcher->handler_data)
        return 1;
    w32_u32 func_info_rva = w32_seh_read_u32(
        (w32_u32)((const unsigned char*)dispatcher->handler_data -
                  w32_seh_image));
    struct W32FuncInfo4 info;
    if (!w32_fh4_parse(func_info_rva, &info)) return 1;
    w32_u32 function_begin = 0;
    if (dispatcher->function_entry) {
        function_begin =
            ((struct W32RuntimeFunction*)dispatcher->function_entry)
                ->begin;
    }
    int state = w32_fh4_state_for_ip(&info, function_begin,
                                     dispatcher->control_pc);
    if (record->flags & W32_EXCEPTION_UNWINDING) {
        if (!(record->flags & W32_EXCEPTION_TARGET_UNWIND))
            w32_fh4_unwind_state(&info, establisher, state, -1);
        return 1;
    }
    if (record->code != W32_CXX_EXCEPTION_CODE ||
        record->parameter_count < 3 ||
        record->parameters[0] != W32_CXX_EXCEPTION_MAGIC) {
        return 1;
    }
    void* object = (void*)(unsigned long)record->parameters[1];
    void* throw_info = (void*)(unsigned long)record->parameters[2];
    w32_seh_current_object = object;
    w32_seh_current_throw_info = throw_info;
    if (!info.try_map_rva) return 1;

    // Find the innermost try block covering this state with a
    // handler that accepts the exception. Try blocks are stored
    // pre-order (outer first), so the largest tryLow wins.
    const unsigned char* p = w32_seh_image + info.try_map_rva;
    w32_u32 try_count = w32_fh4_read_compressed(&p);
    int best_try_low = -1;
    int best_catch_high = -1;
    int best_adjectives = 0;
    w32_u32 best_type_rva = 0;
    int best_has_catch_obj = 0;
    w32_u32 best_disp_catch_obj = 0;
    w32_u32 best_handler_rva = 0;
    int best_continuation_count = 0;
    w32_u32 best_continuations[2] = {0, 0};
    int best_continuation_is_rva = 0;
    void* best_matched = (void*)0;
    int best_matched_size = 0;
    void* best_copy = (void*)0;
    for (w32_u32 t = 0; t < try_count && t < 1024; ++t) {
        int try_low = (int)w32_fh4_read_compressed(&p);
        int try_high = (int)w32_fh4_read_compressed(&p);
        int catch_high = (int)w32_fh4_read_compressed(&p);
        w32_u32 handler_map_rva =
            w32_seh_read_u32((w32_u32)(p - w32_seh_image));
        p += 4;
        if (state < try_low || state > try_high) continue;
        if (try_low < best_try_low) continue;
        const unsigned char* h = w32_seh_image + handler_map_rva;
        w32_u32 handler_count = w32_fh4_read_compressed(&h);
        for (w32_u32 c = 0; c < handler_count && c < 256; ++c) {
            int header = h[0];
            ++h;
            int adjectives = 0;
            w32_u32 type_rva = 0;
            int has_catch_obj = 0;
            w32_u32 disp_catch_obj = 0;
            if (header & 0x01)
                adjectives = (int)w32_fh4_read_compressed(&h);
            if (header & 0x02) {
                type_rva =
                    w32_seh_read_u32((w32_u32)(h - w32_seh_image));
                h += 4;
            }
            if (header & 0x04) {
                has_catch_obj = 1;
                disp_catch_obj = w32_fh4_read_compressed(&h);
            }
            w32_u32 handler_rva =
                w32_seh_read_u32((w32_u32)(h - w32_seh_image));
            h += 4;
            int continuation_count = (header >> 4) & 3;
            if (continuation_count > 2) continuation_count = 2;
            w32_u32 continuations[2] = {0, 0};
            for (int k = 0; k < continuation_count; ++k) {
                if (header & 0x08) {
                    continuations[k] = w32_seh_read_u32(
                        (w32_u32)(h - w32_seh_image));
                    h += 4;
                } else {
                    continuations[k] =
                        function_begin +
                        w32_fh4_read_compressed(&h);
                }
            }
            if (try_low == best_try_low && best_handler_rva)
                continue; // first matching handler in the try
            void* matched = (void*)0;
            int matched_size = 0;
            void* copy_function = (void*)0;
            if (!w32_cxx_handler_matches(adjectives, type_rva,
                                         throw_info, &matched,
                                         &matched_size,
                                         &copy_function))
                continue;
            best_try_low = try_low;
            best_catch_high = catch_high;
            best_adjectives = adjectives;
            best_type_rva = type_rva;
            best_has_catch_obj = has_catch_obj;
            best_disp_catch_obj = disp_catch_obj;
            best_handler_rva = handler_rva;
            best_continuation_count = continuation_count;
            best_continuations[0] = continuations[0];
            best_continuations[1] = continuations[1];
            best_continuation_is_rva = (header & 0x08) != 0;
            best_matched = matched;
            best_matched_size = matched_size;
            best_copy = copy_function;
        }
    }
    (void)best_catch_high;
    (void)best_type_rva;
    (void)best_continuation_is_rva;
    if (!best_handler_rva) return 1;

    int frame_index = w32_seh_current_frame_index(establisher);
    if (frame_index > 0) w32_seh_unwind_to(frame_index);
    w32_fh4_unwind_state(&info, establisher, state,
                         best_try_low - 1);
    if (best_has_catch_obj) {
        void* slot = (void*)(unsigned long)(establisher +
                                            best_disp_catch_obj);
        if (best_adjectives & 0x08) {
            *(void**)slot = best_matched ? best_matched : object;
        } else if (best_copy) {
            typedef void* (*CopyFn)(void*, void*, int)
                __attribute__((ms_abi));
            ((CopyFn)best_copy)(slot, best_matched, 1);
        } else if (best_matched && best_matched_size > 0) {
            w32_seh_copy(slot, best_matched, best_matched_size);
        }
    }
    typedef void* (*CatchFunclet)(void*, void*)
        __attribute__((ms_abi));
    void* funclet = w32_seh_image + best_handler_rva;
    void* result = ((CatchFunclet)funclet)(
        funclet, (void*)(unsigned long)establisher);
    w32_u64 continuation;
    if (best_continuation_count > 0 &&
        (w32_u64)(unsigned long)result <= 1) {
        int index = (int)(unsigned long)result;
        if (index >= best_continuation_count) index = 0;
        continuation = (w32_u64)(unsigned long)(
            w32_seh_image + best_continuations[index]);
    } else {
        continuation = (w32_u64)(unsigned long)result;
    }
    unsigned char* frame_context = (unsigned char*)context;
    if (w32_seh_trace_count < 40) {
        ++w32_seh_trace_count;
        print("win32 seh: C++ exception caught (FH4), resuming\n");
    }
    w32_seh_resume_with(frame_context, continuation,
                        w32_ctx_get(frame_context, W32_CTX_RSP), 0);
    return 1; // unreachable
}

// Capture the caller's context and dispatch. The asm entry
// points below fill w32_seh_capture_context with the caller's
// non-volatile registers, return address and body stack
// pointer, then jump here with the original arguments intact.
__attribute__((used)) unsigned char
    w32_seh_capture_context[W32_CTX_SIZE] __attribute__((aligned(16)));
__asm__(
    ".globl w32_seh_capture_caller\n"
    "w32_seh_capture_caller:\n"
    "lea w32_seh_capture_context(%rip), %r10\n"
    "mov %rbx, 0x90(%r10)\n"
    "mov %rbp, 0xa0(%r10)\n"
    "mov %rsi, 0xa8(%r10)\n"
    "mov %rdi, 0xb0(%r10)\n"
    "mov %r12, 0xd8(%r10)\n"
    "mov %r13, 0xe0(%r10)\n"
    "mov %r14, 0xe8(%r10)\n"
    "mov %r15, 0xf0(%r10)\n"
    "movaps %xmm6, 0x200(%r10)\n"
    "movaps %xmm7, 0x210(%r10)\n"
    "movaps %xmm8, 0x220(%r10)\n"
    "movaps %xmm9, 0x230(%r10)\n"
    "movaps %xmm10, 0x240(%r10)\n"
    "movaps %xmm11, 0x250(%r10)\n"
    "movaps %xmm12, 0x260(%r10)\n"
    "movaps %xmm13, 0x270(%r10)\n"
    "movaps %xmm14, 0x280(%r10)\n"
    "movaps %xmm15, 0x290(%r10)\n"
    // The stub reached us with `call`, so the PE caller's return
    // address is at 8(%rsp) and its body stack pointer is
    // 16(%rsp) (return address popped).
    "mov 8(%rsp), %r11\n"
    "mov %r11, 0xf8(%r10)\n"
    "lea 16(%rsp), %r11\n"
    "mov %r11, 0x98(%r10)\n"
    "ret\n");
extern void w32_seh_capture_caller(void);

static void w32_seh_unhandled(struct W32ExceptionRecord* record,
                              unsigned char* context) {
    if (w32_seh_unhandled_filter) {
        struct {
            struct W32ExceptionRecord* record;
            void* context;
        } pointers;
        pointers.record = record;
        pointers.context = context;
        typedef long (*Filter)(void*) __attribute__((ms_abi));
        long result =
            ((Filter)w32_seh_unhandled_filter)(&pointers);
        if (result == -1) {
            // EXCEPTION_CONTINUE_EXECUTION: resume the caller.
            w32_seh_resume_with(
                context, w32_ctx_get(context, W32_CTX_RIP),
                w32_ctx_get(context, W32_CTX_RSP),
                w32_ctx_get(context, W32_CTX_RAX));
        }
    }
    print("win32 seh: unhandled exception code=");
    print_uint(record->code);
    print(", ending the program\n");
    w32_ExitProcess(record->code == W32_CXX_EXCEPTION_CODE
                        ? 3
                        : (w32_u32)record->code);
}

__attribute__((used)) static W32_API void w32_seh_throw_cxx(
    void* object, void* throw_info) {
    if (!object && !throw_info) {
        // Rethrow of the current exception.
        object = w32_seh_current_object;
        throw_info = w32_seh_current_throw_info;
    }
    struct W32ExceptionRecord record;
    w32_seh_zero(&record, (int)sizeof(record));
    record.code = W32_CXX_EXCEPTION_CODE;
    record.flags = W32_EXCEPTION_NONCONTINUABLE;
    record.address =
        (void*)(unsigned long)w32_ctx_get(w32_seh_capture_context,
                                         W32_CTX_RIP);
    record.parameter_count = 4;
    record.parameters[0] = W32_CXX_EXCEPTION_MAGIC;
    record.parameters[1] = (w32_u64)(unsigned long)object;
    record.parameters[2] = (w32_u64)(unsigned long)throw_info;
    record.parameters[3] = (w32_u64)(unsigned long)w32_seh_image;
    unsigned char context[W32_CTX_SIZE];
    w32_seh_copy(context, w32_seh_capture_context, W32_CTX_SIZE);
    if (w32_seh_dispatch(&record, context)) {
        w32_seh_resume_with(context,
                            w32_ctx_get(context, W32_CTX_RIP),
                            w32_ctx_get(context, W32_CTX_RSP), 0);
    }
    w32_seh_unhandled(&record, context);
}
__asm__(
    ".globl w32_crt__CxxThrowException\n"
    "w32_crt__CxxThrowException:\n"
    "call w32_seh_capture_caller\n"
    "jmp w32_seh_throw_cxx\n");
extern void w32_crt__CxxThrowException(void* object, void* info)
    __attribute__((ms_abi, noreturn));

__attribute__((used)) static W32_API void w32_seh_raise(
    w32_u32 code, w32_u32 flags, w32_u32 count, w32_u64* parameters) {
    struct W32ExceptionRecord record;
    w32_seh_zero(&record, (int)sizeof(record));
    record.code = code;
    record.flags = flags;
    record.address =
        (void*)(unsigned long)w32_ctx_get(w32_seh_capture_context,
                                         W32_CTX_RIP);
    if (count > 15) count = 15;
    record.parameter_count = count;
    for (w32_u32 i = 0; i < count; ++i)
        record.parameters[i] = parameters ? parameters[i] : 0;
    unsigned char context[W32_CTX_SIZE];
    w32_seh_copy(context, w32_seh_capture_context, W32_CTX_SIZE);
    if (w32_seh_dispatch(&record, context)) {
        w32_seh_resume_with(context,
                            w32_ctx_get(context, W32_CTX_RIP),
                            w32_ctx_get(context, W32_CTX_RSP), 0);
    }
    if (flags & W32_EXCEPTION_NONCONTINUABLE)
        w32_seh_unhandled(&record, context);
    // Continuable and unhandled: Windows still terminates via
    // the unhandled filter; there is no caller state to resume
    // that would make progress.
    w32_seh_unhandled(&record, context);
}
__asm__(
    ".globl w32_RaiseException\n"
    "w32_RaiseException:\n"
    "call w32_seh_capture_caller\n"
    "jmp w32_seh_raise\n");
extern void w32_RaiseException(w32_u32 code, w32_u32 flags,
                               w32_u32 count, w32_u64* parameters)
    __attribute__((ms_abi));

static W32_API void w32_RtlCaptureContext(void* context) {
    if (!context) return;
    w32_seh_zero(context, W32_CTX_SIZE);
    // Approximate capture: the return address and frame of the
    // caller. Non-volatile registers are read live where the
    // compiler lets us; this is enough for stack walkers that
    // start from Rip/Rsp.
    unsigned char* ctx = (unsigned char*)context;
    w32_ctx_set(ctx, W32_CTX_RIP,
                (w32_u64)(unsigned long)__builtin_return_address(0));
    w32_ctx_set(ctx, W32_CTX_RSP,
                (w32_u64)(unsigned long)__builtin_frame_address(0) +
                    16);
    w32_ctx_set(ctx, W32_CTX_RBP,
                *(w32_u64*)(unsigned long)__builtin_frame_address(0));
}
static W32_API void* w32_SetUnhandledExceptionFilter(void* filter) {
    void* previous = w32_seh_unhandled_filter;
    w32_seh_unhandled_filter = filter;
    return previous;
}
static W32_API long w32_UnhandledExceptionFilter(void* pointers) {
    (void)pointers;
    print("win32 seh: unhandled exception filter reached\n");
    return 0; // EXCEPTION_CONTINUE_SEARCH
}
