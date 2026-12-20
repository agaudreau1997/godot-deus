extends "res://tests/game/game_test_base.gd"

# The game's guard for JoltHitOrder (see README.md beside this file). It is a
# GUT test of the game (godot-shooter), kept here until the game pins an engine
# release with the change: copy it to the game's tests/game/ as
# test_physics_query_order.gd in the commit that moves DEUS_ENGINE, since on
# any build before this change it fails (measured: red 2 of 2, green 3 of 3
# after).
#
# A physics query answers in the same order however the scene's load went
# (RS-1326). Jolt hands a query its hits in the order it walks its broad phase
# tree, and the tree is the space's history: a section's bodies join it in
# batches at the next physics step or query, so how a load fell across frames
# shapes it. On the engine before the change one shape query over the lobby
# listed its 29 hits in three orders over six loads of the lobby. Order is more
# than cosmetic: move_and_slide's depenetration walks its hits one after
# another, each measured after the ones before moved the body, and kept the
# first 32 to arrive. The fork's query collectors keep and hand back hits in
# one canonical order (modules/jolt_physics/spaces/jolt_query_collectors.h,
# JoltHitOrder), and this holds every load of the lobby to the same list.
#
# The first load in a process is the one that differed most (the boot's), so
# the comparison starts there. Needs the fork: a stock engine (or the fork
# before the fix) walks the tree as it finds it.

const EngineBuild := preload("res://scripts/engine_build.gd")

const LOADS := 4
# The whole of the lobby's middle, every layer, bodies only: the same set of
# 29 or so colliders on every load, so only their order can differ.
const QUERY_SIZE := Vector3(60.0, 30.0, 60.0)
const QUERY_AT := Vector3(-10.0, 0.0, -52.0)
const MAX_RESULTS := 512

func test_1_a_query_lists_its_hits_in_one_order_on_every_load() -> void:
  if not EngineBuild.is_portable():
    pending("a stock engine walks Jolt's broad phase as it finds it; the canonical order is the fork's")
    return
  var orders: Array[PackedStringArray] = []
  for i in LOADS:
    game_root.return_to_lobby()
    assert_true(await wait_for_section("Lobby"), "load %d of the lobby came up" % i)
    await wait_seconds(1.0)
    orders.append(_hits_in_order())
  var first: PackedStringArray = orders[0]
  assert_gt(first.size(), 10, "the query meets the lobby's colliders (%d)" % first.size())
  for i in range(1, orders.size()):
    assert_eq(orders[i].size(), first.size(), "load %d meets as many colliders as the first" % i)
    var apart := _first_apart(first, orders[i])
    assert_eq(apart, -1, "load %d lists the hits in the first load's order (they part at hit %d: %s against %s)"
        % [i, apart, first[apart] if apart >= 0 and apart < first.size() else "-",
        orders[i][apart] if apart >= 0 and apart < orders[i].size() else "-"])

# The hits of one shape query, in the order the physics server handed them over:
# each collider by its path under GameRoot (stable across loads: the section's
# nodes have authored names) and the shape index.
func _hits_in_order() -> PackedStringArray:
  var space := player.get_world_3d().direct_space_state
  var box := BoxShape3D.new()
  box.size = QUERY_SIZE
  var query := PhysicsShapeQueryParameters3D.new()
  query.shape = box
  query.transform = Transform3D(Basis(), QUERY_AT)
  query.collision_mask = 0xFFFFFFFF
  query.collide_with_areas = false
  var out := PackedStringArray()
  for hit in space.intersect_shape(query, MAX_RESULTS):
    var collider: Object = hit["collider"]
    var where := "?"
    if collider is Node:
      var node := collider as Node
      where = String(game_root.get_path_to(node)) if game_root.is_ancestor_of(node) else String(node.name)
    out.append("%s#%d" % [where, int(hit["shape"])])
  return out

func _first_apart(a: PackedStringArray, b: PackedStringArray) -> int:
  for i in mini(a.size(), b.size()):
    if a[i] != b[i]:
      return i
  return -1 if a.size() == b.size() else mini(a.size(), b.size())
