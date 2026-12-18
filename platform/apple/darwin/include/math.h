#ifndef SOA_DARWIN_MATH_H
#define SOA_DARWIN_MATH_H
#define HUGE_VAL __builtin_huge_val()
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define M_PI 3.14159265358979323846
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
double floor(double); double ceil(double); double fabs(double); double sqrt(double);
double pow(double, double); double exp(double); double exp2(double); double log(double);
double log10(double); double log2(double); double sin(double); double cos(double);
double tan(double); double atan(double); double atan2(double, double); double fmod(double, double);
double frexp(double, int *); double ldexp(double, int); double modf(double, double *);
double round(double); double trunc(double); double nearbyint(double); double rint(double);
long lround(double); float floorf(float); float sqrtf(float); float fabsf(float);
float sinf(float); float cosf(float); float powf(float, float); float roundf(float);
double fmin(double, double); double fmax(double, double);
#endif
