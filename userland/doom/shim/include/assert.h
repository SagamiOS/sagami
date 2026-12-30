#pragma once

#ifdef NDEBUG
#define assert(condition) ((void)0)
#else
#ifdef __cplusplus
extern "C" {
#endif
void sagami_assert_fail(const char* condition, const char* file, int line);
#ifdef __cplusplus
}
#endif
#define assert(condition)                                                     \
    do {                                                                      \
        if (!(condition)) {                                                   \
            sagami_assert_fail(#condition, __FILE__, __LINE__);               \
        }                                                                     \
    } while (0)
#endif
