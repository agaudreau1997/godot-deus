/* The portable libm (musl 1.2.5) the engine's Math:: calls go through. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

double gdpm_sin(double);
float gdpm_sinf(float);
double gdpm_cos(double);
float gdpm_cosf(float);
double gdpm_tan(double);
float gdpm_tanf(float);
double gdpm_sinh(double);
float gdpm_sinhf(float);
double gdpm_cosh(double);
float gdpm_coshf(float);
double gdpm_tanh(double);
float gdpm_tanhf(float);
double gdpm_asin(double);
float gdpm_asinf(float);
double gdpm_acos(double);
float gdpm_acosf(float);
double gdpm_atan(double);
float gdpm_atanf(float);
double gdpm_atan2(double, double);
float gdpm_atan2f(float, float);
double gdpm_asinh(double);
float gdpm_asinhf(float);
double gdpm_acosh(double);
float gdpm_acoshf(float);
double gdpm_atanh(double);
float gdpm_atanhf(float);
double gdpm_exp(double);
float gdpm_expf(float);
double gdpm_expm1(double);
float gdpm_expm1f(float);
double gdpm_log(double);
float gdpm_logf(float);
double gdpm_log2(double);
float gdpm_log2f(float);
double gdpm_log10(double);
float gdpm_log10f(float);
double gdpm_log1p(double);
float gdpm_log1pf(float);
double gdpm_pow(double, double);
float gdpm_powf(float, float);
double gdpm_scalbn(double, int);
float gdpm_scalbnf(float, int);

#ifdef __cplusplus
}
#endif
