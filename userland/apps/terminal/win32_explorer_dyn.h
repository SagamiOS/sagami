#pragma once
// Win32 runtime: entry points Explorer resolves dynamically through
// GetProcAddress during startup (condition variables and a few ntdll
// helpers). Single-thread model: a condition-variable wait returns
// immediately, which the API contract allows as a spurious wakeup;
// callers must re-check their predicate, as on Windows.

static void w32_explorer_dyn_reset(void) {}

static W32_API __attribute__((used)) void
w32_InitializeConditionVariable(void* variable) {
    if (variable) *(void**)variable = (void*)0;
}
static W32_API __attribute__((used)) void
w32_WakeConditionVariable(void* variable) {
    (void)variable; // no other thread can be waiting
}
static W32_API __attribute__((used)) void
w32_WakeAllConditionVariable(void* variable) {
    (void)variable;
}
static W32_API __attribute__((used)) int w32_SleepConditionVariableCS(
    void* variable, void* critical_section, w32_u32 milliseconds) {
    { static int n; if (n++ < 20) {
        print("win32 trace: SleepConditionVariableCS ms=");
        print_uint(milliseconds); print("\n"); } }
    (void)variable;
    (void)critical_section;
    (void)milliseconds;
    return 1; // spurious wakeup; predicate must be re-checked
}
static W32_API __attribute__((used)) int w32_SleepConditionVariableSRW(
    void* variable, void* lock, w32_u32 milliseconds, w32_u32 flags) {
    { static int n; if (n++ < 20) {
        print("win32 trace: SleepConditionVariableSRW ms=");
        print_uint(milliseconds); print("\n"); } }
    (void)variable;
    (void)lock;
    (void)milliseconds;
    (void)flags;
    return 1;
}
// Feature-configuration (staging) notifications are not supported;
// report that honestly instead of pretending a subscription exists.
static W32_API __attribute__((used)) int
w32_RtlRegisterFeatureConfigurationChangeNotification(
    void* callback, void* context, void* subscription) {
    (void)callback;
    (void)context;
    if (subscription) *(void**)subscription = (void*)0;
    return (int)0xC00000BB; // STATUS_NOT_SUPPORTED
}
static W32_API __attribute__((used)) int
w32_RtlQueryFeatureConfiguration(void* a, void* b, void* c, void* d) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    return (int)0xC00000BB;
}
static W32_API __attribute__((used)) int
w32_RtlDllShutdownInProgress(void) {
    return 0; // the process is not shutting down
}
static W32_API __attribute__((used)) int
w32_RtlDisownModuleHeapAllocation(void* allocation) {
    (void)allocation;
    return 1;
}
