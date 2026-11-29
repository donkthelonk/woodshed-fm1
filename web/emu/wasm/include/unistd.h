/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stddef.h>
typedef int pid_t;
typedef long ssize_t;
pid_t fork(void);
int pipe(int[2]);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
int close(int);
void _exit(int);
int usleep(unsigned);
