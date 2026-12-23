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

- `thirdparty/musl_libm/`: musl 1.2.6's libm sources for the functions above,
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
- `methods.py` / `version.py`: the build name is `deus_pm` (`4.8-stable
  (deus_pm)`, or `(<BUILD_NAME>.deus_pm)`) and the module config `.deus_pm`, so
  `Engine.get_version_info()` says so and export templates live in their own
  folder (`4.8.stable.deus_pm`).
- `modules/jolt_physics/spaces/jolt_contact_listener_3d.cpp` (from 4.8 on):
  4.8 made the contact listener lockless (GH-118236), each worker thread
  collecting its own contacts and area enters / exits, flushed in thread order.
  So the order bodies got their contacts and areas their `body_entered`
  followed thread scheduling, and a replay parted on a loaded machine (the
  game's `test_tas_replay_frame_rates`: 3 runs in about 14 under load, none
  with one worker thread). The flush now sorts by `JPH::SubShapeIDPair`, and a
  pair reported twice keeps the same manifold whoever saw it first.
- `modules/jolt_physics/spaces/jolt_query_collectors.h`: every query's
  collector keeps and hands back its hits in one canonical order
  (`JoltHitOrder`: body ID, sub-shape IDs, then the hit's own numbers), not
  the order Jolt's broad phase walk met them in. That walk follows the tree's
  layout, which is the space's history: a scene's bodies reach the broad phase
  in batches at the next step or query (`flush_pending_objects`), so how a
  load fell across frames shaped it, and one shape query in the game's lobby
  listed its 29 hits in three orders over six loads. The motion queries under
  `move_and_slide` care: `_body_motion_recover` depenetrates hit by hit, each
  measured after the recovery the earlier ones applied, and kept the first 32
  to arrive; `_body_motion_collide` broke depth ties by arrival; and a capped
  `intersect_shape` returned whichever hits it met first. The capped collector
  (`AnyMulti`) keeps the first N in the canonical order and so no longer stops
  a query early; the closest-hit collectors break ties by it and set their
  early-out a float past the best hit, since Jolt drops a hit that only ties
  it. Body IDs follow creation order in the space, which the game keeps
  deterministic (it needs that for the contact order above as well), and with
  this change the lobby's query lists its hits in one order on every load
  (`game_query_order_test.gd` beside this file, a game-tier GUT test: red on
  the build before, green after). Found while chasing RS-1326, where three
  replays of the game's `test_tas_replay_frame_rates` first parted in an
  enemy's `move_and_slide` against the player with every input the same; the
  test still parts at about the same rate with it (3 of 54 loaded round trips
  against 3 of 36), now first in the player's airborne `move_and_collide`, so
  that was not the whole cause. It changes a query's answer wherever its hits
  used to arrive in another order, so a recording from the build before may
  part on this one: pin it with a minor version bump of the game.
- `platform/{windows,linuxbsd/x11,linuxbsd/wayland,macos}/display_server_*`: the
  box shown when no Vulkan (or Direct3D 12) driver starts no longer suggests
  `--rendering-driver opengl3`. The game's enemies are compute shaders, so on
  OpenGL it would boot into stages with none.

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
fingerprints differ. When they match it publishes a GitHub release tagged
`<templates version>-<sha10>` (`4.8.stable.deus_pm-1f5152504f`) holding
`godot-linux-editor.x86_64`, `godot-windows-editor.zip` (the editor and its
`.console.exe`) and `export_templates.tpz` (Linux and Windows, debug and
release, installed to `export_templates/4.8.stable.deus_pm/`). The game
(godot-shooter) pins that tag as `DEUS_ENGINE` in its workflows and
`.github/scripts/setup_deus_godot.sh` installs it; moving the game to a new
engine build is changing that one line in both workflows.

To carry this to a new engine version: make a branch `deus/<version>-portable-math`
from the new tag, cherry-pick this branch's commits onto it (the patch is
small: `thirdparty/musl_libm/`, `core/math/math_funcs.h`, `core/math/basis.cpp`,
`core/string/ustring.cpp`, `core/SCsub`, `methods.py`, `version.py`, this
folder and the workflow), re-run the vendor script if musl moved, and re-grep
for direct calls that skip `Math::` (`std::sin(`, `std::atan2(`, `::sinf(`, ...)
in `core/`, `scene/`, `servers/` and `modules/jolt_physics`. Push it: the
workflow builds, compares the fingerprints and publishes the release to pin.
