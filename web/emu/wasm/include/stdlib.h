/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stddef.h>
void *malloc(size_t);
void *calloc(size_t, size_t);
void free(void *);
char *getenv(const char *);
int atoi(const char *);
long strtol(const char *, char **, int);
double atof(const char *);
void exit(int);
void abort(void);
int rand(void);
void srand(unsigned);
int abs(int);
