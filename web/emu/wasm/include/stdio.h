/* SPDX-License-Identifier: GPL-3.0-only */
/* web/emu/wasm: just enough libc to compile web/emu/felucca_web.c for wasm32 with plain clang (no Emscripten).
 * The host-test code that felucca_web.c pulls in (tests/hostsim.c) declares these; the page never calls them, and
 * the linker drops them (web/emu/build_clang.sh checks the module imports nothing). */
#pragma once
#include <stddef.h>
#include <stdarg.h>
typedef struct _FILE FILE;
extern FILE *stdout, *stderr;
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define EOF (-1)
int printf(const char *, ...);
int fprintf(FILE *, const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int sprintf(char *, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);
FILE *fopen(const char *, const char *);
int fclose(FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
size_t fread(void *, size_t, size_t, FILE *);
int fflush(FILE *);
int fseek(FILE *, long, int);
long ftell(FILE *);
int remove(const char *);
int puts(const char *);
int putchar(int);
