#pragma once
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
float floorf(float); float ceilf(float); float sqrtf(float); float nearbyintf(float); float fabsf(float); float truncf(float); float fmodf(float,float); float rintf(float); float roundf(float);
double floor(double); double ceil(double); double sqrt(double); double fmod(double,double); double fabs(double); double nearbyint(double); double rint(double); double trunc(double);
