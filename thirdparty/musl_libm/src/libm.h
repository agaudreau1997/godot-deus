/* musl's src/internal/libm.h, cut down for Godot (see ../README.md):
 * - the system's <math.h> is included first, then every symbol defined here
 *   is renamed to gdpm_* (rename.h), so these never collide with, nor are
 *   replaced by, the C runtime's own functions;
 * - <features.h> and fp_arch.h are gone (`hidden` is empty, the generic
 *   barriers are used);
 * - the long double parts are gone (no long double function is vendored);
 * - asuint() and friends are memcpy functions, not compound literals;
 * - __FP_FAST_FMA is undefined, so log/log2/pow take the same non-FMA path
 *   whatever the target CPU, and every machine computes the same bits. */

#ifndef _LIBM_H
#define _LIBM_H

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "rename.h"

#ifdef __FP_FAST_FMA
#undef __FP_FAST_FMA
#endif

#define hidden

#if defined(_MSC_VER) && !defined(__clang__)
#define GDPM_INLINE static __inline
#else
#define GDPM_INLINE static inline
#endif

/* Support non-nearest rounding mode.  */
#define WANT_ROUNDING 1
/* Support signaling NaNs.  */
#define WANT_SNAN 0

#define issignalingf_inline(x) 0
#define issignaling_inline(x) 0

#ifndef TOINT_INTRINSICS
#define TOINT_INTRINSICS 0
#endif

/* Helps static branch prediction so hot path can be better optimized.  */
#ifdef __GNUC__
#define predict_true(x) __builtin_expect(!!(x), 1)
#define predict_false(x) __builtin_expect(x, 0)
#else
#define predict_true(x) (x)
#define predict_false(x) (x)
#endif

/* Evaluate an expression as the specified type. With standard excess
   precision handling a type cast or assignment is enough (with
   -ffloat-store an assignment is required, in old compilers argument
   passing and return statement may not drop excess precision).  */

GDPM_INLINE float eval_as_float(float x) {
	float y = x;
	return y;
}

GDPM_INLINE double eval_as_double(double x) {
	double y = x;
	return y;
}

/* fp_barrier returns its input, but limits code transformations
   as if it had a side-effect (e.g. observable io) and returned
   an arbitrary value.  */

GDPM_INLINE float fp_barrierf(float x) {
	volatile float y = x;
	return y;
}

GDPM_INLINE double fp_barrier(double x) {
	volatile double y = x;
	return y;
}

/* fp_force_eval ensures that the input value is computed when that's
   otherwise unused.  */

GDPM_INLINE void fp_force_evalf(float x) {
	volatile float y;
	y = x;
	(void)y;
}

GDPM_INLINE void fp_force_eval(double x) {
	volatile double y;
	y = x;
	(void)y;
}

#define FORCE_EVAL(x)                       \
	do {                                    \
		if (sizeof(x) == sizeof(float)) {   \
			fp_force_evalf((float)(x));     \
		} else {                            \
			fp_force_eval((double)(x));     \
		}                                   \
	} while (0)

GDPM_INLINE uint32_t asuint(float f) {
	uint32_t i;
	memcpy(&i, &f, sizeof(i));
	return i;
}

GDPM_INLINE float asfloat(uint32_t i) {
	float f;
	memcpy(&f, &i, sizeof(f));
	return f;
}

GDPM_INLINE uint64_t asuint64(double f) {
	uint64_t i;
	memcpy(&i, &f, sizeof(i));
	return i;
}

GDPM_INLINE double asdouble(uint64_t i) {
	double f;
	memcpy(&f, &i, sizeof(f));
	return f;
}

#define EXTRACT_WORDS(hi, lo, d)    \
	do {                            \
		uint64_t __u = asuint64(d); \
		(hi) = __u >> 32;           \
		(lo) = (uint32_t)__u;       \
	} while (0)

#define GET_HIGH_WORD(hi, d)       \
	do {                           \
		(hi) = asuint64(d) >> 32;  \
	} while (0)

#define GET_LOW_WORD(lo, d)             \
	do {                                \
		(lo) = (uint32_t)asuint64(d);   \
	} while (0)

#define INSERT_WORDS(d, hi, lo)                                     \
	do {                                                            \
		(d) = asdouble(((uint64_t)(hi) << 32) | (uint32_t)(lo));    \
	} while (0)

#define SET_HIGH_WORD(d, hi) \
	INSERT_WORDS(d, hi, (uint32_t)asuint64(d))

#define SET_LOW_WORD(d, lo) \
	INSERT_WORDS(d, asuint64(d) >> 32, lo)

#define GET_FLOAT_WORD(w, d) \
	do {                     \
		(w) = asuint(d);     \
	} while (0)

#define SET_FLOAT_WORD(d, w) \
	do {                     \
		(d) = asfloat(w);    \
	} while (0)

int __rem_pio2_large(double *, double *, int, int, int);

int __rem_pio2(double, double *);
double __sin(double, double, int);
double __cos(double, double);
double __tan(double, double, int);
double __expo2(double, double);

int __rem_pio2f(float, double *);
float __sindf(double);
float __cosdf(double);
float __tandf(double, int);
float __expo2f(float, float);

/* error handling functions */
float __math_xflowf(uint32_t, float);
float __math_uflowf(uint32_t);
float __math_oflowf(uint32_t);
float __math_divzerof(uint32_t);
float __math_invalidf(float);
double __math_xflow(uint32_t, double);
double __math_uflow(uint32_t);
double __math_oflow(uint32_t);
double __math_divzero(uint32_t);
double __math_invalid(double);

/* The public functions, declared under their new names. */
double sin(double);
double cos(double);
double tan(double);
double sinh(double);
double cosh(double);
double tanh(double);
double asin(double);
double acos(double);
double atan(double);
double atan2(double, double);
double asinh(double);
double acosh(double);
double atanh(double);
double exp(double);
double expm1(double);
double log(double);
double log2(double);
double log10(double);
double log1p(double);
double pow(double, double);
double scalbn(double, int);
float sinf(float);
float cosf(float);
float tanf(float);
float sinhf(float);
float coshf(float);
float tanhf(float);
float asinf(float);
float acosf(float);
float atanf(float);
float atan2f(float, float);
float asinhf(float);
float acoshf(float);
float atanhf(float);
float expf(float);
float expm1f(float);
float logf(float);
float log2f(float);
float log10f(float);
float log1pf(float);
float powf(float, float);
float scalbnf(float, int);

#endif
