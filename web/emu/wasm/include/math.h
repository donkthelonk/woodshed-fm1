/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#define M_PI 3.14159265358979323846
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
double sin(double); double cos(double); double exp(double); double log(double); double pow(double, double);
double log10(double); double tanh(double); double atan2(double, double); double fmod(double, double);
float sinf(float); float cosf(float); float expf(float); float logf(float); float powf(float, float);
float log10f(float); float tanhf(float); float atan2f(float, float); float fmodf(float, float);
#define sqrt(x) __builtin_sqrt(x)
#define sqrtf(x) __builtin_sqrtf(x)
#define fabs(x) __builtin_fabs(x)
#define fabsf(x) __builtin_fabsf(x)
#define floor(x) __builtin_floor(x)
#define floorf(x) __builtin_floorf(x)
#define ceil(x) __builtin_ceil(x)
#define ceilf(x) __builtin_ceilf(x)
#define round(x) __builtin_round(x)
#define roundf(x) __builtin_roundf(x)
#define lrintf(x) ((long)__builtin_rintf(x))
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
