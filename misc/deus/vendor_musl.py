# Copies the libm sources the engine needs out of a musl tree into
# thirdparty/musl_libm/, rewriting `#include <features.h>` to the local libm.h.
import os, re, shutil, sys
src, dst = sys.argv[1], sys.argv[2]
math = os.path.join(src, "src", "math")
names = """sin cos tan __sin __cos __tan __rem_pio2 __rem_pio2_large sinh cosh tanh __expo2 expm1
asin acos atan atan2 asinh acosh atanh exp exp_data log log_data log2 log2_data log10 log1p pow pow_data
scalbn __math_oflow __math_uflow __math_xflow __math_invalid __math_divzero
sinf cosf tanf __sindf __cosdf __tandf __rem_pio2f sinhf coshf tanhf __expo2f expm1f
asinf acosf atanf atan2f asinhf acoshf atanhf expf exp2f_data logf logf_data log2f log2f_data log10f log1pf
powf powf_data scalbnf __math_oflowf __math_uflowf __math_xflowf __math_invalidf __math_divzerof""".split()
headers = "exp_data log_data log2_data pow_data exp2f_data logf_data log2f_data powf_data".split()
os.makedirs(os.path.join(dst, "src"), exist_ok=True)
def fix(text):
  return text.replace("#include <features.h>", '#include "libm.h"')
for n in names:
  with open(os.path.join(math, n + ".c"), encoding="utf-8") as f:
    t = fix(f.read())
  if '#include "libm.h"' not in t and not n.endswith("_data"):
    # log10, scalbn...: musl includes only <math.h> here, so the renames
    # would never reach them. libm.h goes first.
    t = '#include "libm.h"' + chr(10) + t
  with open(os.path.join(dst, "src", n + ".c"), "w", encoding="utf-8", newline="\n") as f:
    f.write(t)
for n in headers:
  with open(os.path.join(math, n + ".h"), encoding="utf-8") as f:
    t = fix(f.read())
  with open(os.path.join(dst, "src", n + ".h"), "w", encoding="utf-8", newline="\n") as f:
    f.write(t)
shutil.copy(os.path.join(src, "COPYRIGHT"), os.path.join(dst, "COPYRIGHT"))
print(len(names), "sources,", len(headers), "headers")
