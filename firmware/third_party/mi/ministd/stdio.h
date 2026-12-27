#ifndef MI_MINISTD_STDIO_H
#define MI_MINISTD_STDIO_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int printf(const char *format, ...);
int snprintf(char *buffer, size_t size, const char *format, ...);
int sprintf(char *buffer, const char *format, ...);

#ifdef __cplusplus
}
#endif

#endif
