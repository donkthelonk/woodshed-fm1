/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <unistd.h>
pid_t waitpid(pid_t, int *, int);
#define WIFEXITED(s) 1
#define WEXITSTATUS(s) ((s) & 255)
