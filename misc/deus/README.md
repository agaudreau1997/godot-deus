# Deus fork: portable math

This branch is Godot with one change of substance: the engine's curved math
(`sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, the hyperbolics, `exp`,
`log`, `log2`, `log10`, `log1p`, `pow`, float and double) no longer calls the
platform's C runtime. MSVC's UCRT and glibc round those differently (one ulp,
here and there), so a game that replays a recording tick for tick on another
OS parts at the first mouse turn. Every such call now goes to a copy of musl's
libm compiled into the engine (`thirdparty/musl_libm/`), so every platform
computes the same bits.

What changed:

- `thirdparty/musl_libm/`: musl 1.2.5's libm sources for the functions above,
  every symbol renamed `gdpm_*` (`src/rename.h`) so nothing can collide with,
  or be swapped for, the C runtime's own. `src/libm.h` is musl's internal
  header cut down (see its top comment); `__FP_FAST_FMA` is forced off so
  `log` / `log2` / `pow` never take their fused path.
  Re-vendor with `misc/deus/vendor_musl.py <musl tree> thirdparty/musl_libm`.
- `core/math/math_funcs.h`: `Math::sin` & co. call `gdpm_*`; `Math::log10` is new.
- `core/math/basis.cpp` (`get_euler`) and `core/string/ustring.cpp` (float to
  string) called `std::` directly; they go through `Math::` now.
- `core/SCsub`: builds the musl sources (MSVC: `/fp:precise` for them, since
  `/fp:strict` refuses to fold their tables' constant initialisers).
- `methods.py` / `version.py`: the build name is `deus_pm` (`4.7.2-stable
  (deus_pm)`, or `(<BUILD_NAME>.deus_pm)`) and the module config `.deus_pm`, so
  `Engine.get_version_info()` says so and export templates live in their own
  folder (`4.7.2.stable.deus_pm`).

Build flags (unchanged, checked): GCC/Clang build with `-ffp-contract=off` on
every platform, MSVC with `/fp:strict`, x86_64 targets SSE4.2 (no FMA), and
nothing sets fast-math. Jolt computes its trig itself and calls only `sqrt`,
which IEEE 754 rounds exactly everywhere; so do `floor`, `fmod` and `sqrt`,
the only C runtime math the musl sources still call.

Build Windows with MinGW GCC (`use_mingw=yes`), as the official builds are,
not MSVC: MSVC's `__FUNCTION__` is qualified (`VariantUtilityFunctions::push_warning`),
which is the name the engine hands a `Logger`, and the game's test runner (GUT)
tells a `push_warning` from an engine error by that name, so under an MSVC build
every warning fails a test. Locally: a WinLibs GCC (UCRT, posix-seh) on `PATH`
and `MINGW_PREFIX` pointing at its `mingw64` folder.

`.github/workflows/deus_builds.yml` builds Linux and Windows editors and
templates and runs `misc/deus/libm_probe` on both, failing when the two
fingerprints differ.

To carry this to a new engine version: rebase this branch onto the new tag,
re-run the vendor script if musl moved, and re-grep for direct calls that skip
`Math::` (`std::sin(`, `std::atan2(`, ...) in `core/`, `scene/` and
`modules/jolt_physics`.
