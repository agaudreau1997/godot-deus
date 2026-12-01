extends SceneTree

# Which math functions round differently on two machines (RS-1239).
#
# A replay recorded on Windows and watched on Linux parts at a rounding edge
# (RS-1237: the player's pos at tick 2160), and the suspect was the C runtime
# the engine's math comes from: MSVC's UCRT on Windows, glibc on Linux. This
# runs every transcendental the game leans on, over the same fixed inputs on
# both machines, and writes one hash per function per block of inputs:
#
#   godot --headless --path . -s tools/probes/libm_fingerprint.gd
#       -> user://libm_fingerprint.<os>.txt
#
# Run it on each machine, put the two files side by side and diff them
# (`diff a.txt b.txt`, or `fc` on Windows): a line that differs names the
# function and the block of inputs it parts on. Then
#
#   ... -s tools/probes/libm_fingerprint.gd --raw <function> <block>
#
# writes that block's inputs and results in hex to
# user://libm_fingerprint.<os>.<function>.<block>.txt, which diffs to the
# input and the last bit.
#
# Two kinds of row. GDScript's own sin() / atan2() / pow() are DOUBLE calls
# into the C runtime (`d_*`). The engine's types compute in real_t, FLOAT, so
# a Basis built from an angle calls sinf / cosf (`f_*`): rotated, from_euler,
# get_euler, the quaternion slerp, the vector angles. On the desktop (RTX
# 4080 SUPER, Windows, 4.7.0) the float sin / cos path agreed with the
# correctly rounded value on 200 000 random yaws in a row, so it is the
# double calls and the less common float ones this is for.
#
# The inputs come from a seeded RandomNumberGenerator (PCG, integer, the same
# numbers everywhere) and are stored as float32 where the engine stores
# them as float32, so both machines feed every function the same bits.

const N_BLOCKS: int = 64
const BLOCK: int = 1024
const SEED: int = 1239

var _rows: PackedStringArray = PackedStringArray()

func _initialize() -> void:
  var raw_name: String = ""
  var raw_block: int = -1
  var args: PackedStringArray = OS.get_cmdline_user_args() + OS.get_cmdline_args()
  var i: int = args.find("--raw")
  if i != -1 and i + 2 < args.size():
    raw_name = args[i + 1]
    raw_block = args[i + 2].to_int()
  var os_name: String = OS.get_name().to_lower()
  var funcs: Dictionary = _functions()
  if raw_name != "":
    if not funcs.has(raw_name):
      push_error("[libm] no function %s (have: %s)" % [raw_name, ", ".join(PackedStringArray(funcs.keys()))])
      quit(1)
      return
    var path: String = "user://libm_fingerprint.%s.%s.%d.txt" % [os_name, raw_name, raw_block]
    _write(path, _raw_block(funcs[raw_name] as Callable, raw_name, raw_block))
    quit()
    return
  _rows.append("# libm fingerprint: %s, %s, Godot %s, %d blocks of %d" % [OS.get_name(), OS.get_processor_name(), Engine.get_version_info().string, N_BLOCKS, BLOCK])
  var names: Array = funcs.keys()
  names.sort()
  for fname: String in names:
    var all := PackedByteArray()
    var block_rows := PackedStringArray()
    for b in N_BLOCKS:
      var bytes: PackedByteArray = (funcs[fname] as Callable).call(_inputs(fname, b))
      all.append_array(bytes)
      block_rows.append("%s %d %08x" % [fname, b, hash(bytes)])
    _rows.append("%s all %08x" % [fname, hash(all)])
    _rows.append_array(block_rows)
  var out: String = "user://libm_fingerprint.%s.txt" % os_name
  _write(out, _rows)
  quit()

func _write(path: String, lines: PackedStringArray) -> void:
  var f := FileAccess.open(path, FileAccess.WRITE)
  if f == null:
    push_error("[libm] cannot write %s" % path)
    return
  f.store_string("\n".join(lines) + "\n")
  f.close()
  print("[libm] wrote %s" % ProjectSettings.globalize_path(path))

# Block b's inputs: three columns of float32 per row (an angle, a second angle,
# a weight), the ranges each function is used over in the game.
func _inputs(fname: String, b: int) -> PackedFloat32Array:
  var rng := RandomNumberGenerator.new()
  rng.seed = SEED + b * 7919 + fname.hash() % 1000
  var out := PackedFloat32Array()
  out.resize(BLOCK * 3)
  for k in BLOCK:
    out[k * 3] = rng.randf_range(-TAU, TAU)
    out[k * 3 + 1] = rng.randf_range(-PI, PI)
    out[k * 3 + 2] = rng.randf()
  return out

func _raw_block(fn: Callable, fname: String, b: int) -> PackedStringArray:
  var ins: PackedFloat32Array = _inputs(fname, b)
  var outs: PackedByteArray = fn.call(ins)
  @warning_ignore("integer_division")
  var per: int = outs.size() / BLOCK
  var lines := PackedStringArray()
  for k in BLOCK:
    var in_hex: String = ins.slice(k * 3, k * 3 + 3).to_byte_array().hex_encode()
    lines.append("%d %s %s" % [k, in_hex, outs.slice(k * per, (k + 1) * per).hex_encode()])
  return lines

func _functions() -> Dictionary:
  return {
    # GDScript: doubles, the C runtime's sin / cos / ...
    "d_sin": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, _w: float) -> Array: return [sin(a)]),
    "d_cos": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, _w: float) -> Array: return [cos(a)]),
    "d_tan": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, _w: float) -> Array: return [tan(a * 0.2)]),
    "d_asin_acos": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(_a: float, _b: float, w: float) -> Array: return [asin(w * 2.0 - 1.0), acos(w * 2.0 - 1.0)]),
    "d_atan": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, _w: float) -> Array: return [atan(a)]),
    "d_atan2": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, b: float, _w: float) -> Array: return [atan2(a, b)]),
    "d_exp_log": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, w: float) -> Array: return [exp(a), log(w + 0.001)]),
    "d_pow": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, w: float) -> Array: return [pow(w, a), pow(w + 0.5, 0.5 * a)]),
    "d_hyperbolic": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, _b: float, _w: float) -> Array: return [sinh(a * 0.5), cosh(a * 0.5), tanh(a)]),
    "d_sqrt_control": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(_a: float, _b: float, w: float) -> Array: return [sqrt(w), fmod(w * 17.0, 3.0)]),
    "d_lerp_angle": func(x: PackedFloat32Array) -> PackedByteArray: return _d(x, func(a: float, b: float, w: float) -> Array: return [lerp_angle(a, b, w), angle_difference(a, b)]),
    # The engine's types: float, so sinf / cosf / atan2f / acosf ...
    "f_basis_rotated": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, _b: float, _w: float) -> Array:
      var m := Basis().rotated(Vector3.UP, a)
      return [m.x, m.z]),
    "f_basis_axis_angle": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, _w: float) -> Array:
      var m := Basis(Vector3(cos(b), 0.6, sin(b)).normalized(), a)
      return [m.x, m.y, m.z]),
    "f_from_euler": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, w: float) -> Array:
      var m := Basis.from_euler(Vector3(b * 0.5, a, w - 0.5))
      return [m.x, m.y, m.z]),
    "f_get_euler": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, w: float) -> Array:
      var m := Basis.from_euler(Vector3(b * 0.5, a, w - 0.5))
      return [m.get_euler()]),
    "f_quaternion": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, w: float) -> Array:
      var q := Quaternion.from_euler(Vector3(b * 0.5, a, 0.0))
      var r := Quaternion(Vector3.UP, b)
      var s := q.slerp(r, w)
      return [Vector3(s.x, s.y, s.z), Vector3(s.w, 0.0, 0.0), Basis(s).x]),
    "f_vector_angles": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, w: float) -> Array:
      var u := Vector3(cos(a), w - 0.5, sin(a))
      var v := Vector3(cos(b), 0.25, sin(b))
      return [Vector3(u.angle_to(v), Vector2(u.x, u.z).angle(), u.signed_angle_to(v, Vector3.UP)), Vector2.from_angle(a).rotated(b).normalized().slerp(Vector2.RIGHT, w).angle() * Vector3.ONE]),
    "f_node_rotation": func(x: PackedFloat32Array) -> PackedByteArray: return _f(x, func(a: float, b: float, _w: float) -> Array:
      # What a Node3D does with rotation.y = a then reading global_transform.
      var t := Transform3D(Basis.from_euler(Vector3(b * 0.4, a, 0.0)), Vector3(3.0, 1.0, -7.0))
      var r := t.rotated_local(Vector3.UP, b)
      return [r.basis.x, r.basis.z, r.origin, t.looking_at(Vector3(a, 0.5, b) * 3.0 + Vector3(0.1, 0, 0)).basis.z]),
  }

static func _d(x: PackedFloat32Array, fn: Callable) -> PackedByteArray:
  var out := PackedFloat64Array()
  @warning_ignore("integer_division")
  for k in x.size() / 3:
    for v: float in fn.call(x[k * 3], x[k * 3 + 1], x[k * 3 + 2]) as Array:
      out.append(v)
  return out.to_byte_array()

static func _f(x: PackedFloat32Array, fn: Callable) -> PackedByteArray:
  var out := PackedVector3Array()
  @warning_ignore("integer_division")
  for k in x.size() / 3:
    for v: Vector3 in fn.call(x[k * 3], x[k * 3 + 1], x[k * 3 + 2]) as Array:
      out.append(v)
  return out.to_byte_array()
