/**************************************************************************/
/*  jolt_query_collectors.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/math/vector3.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/QuickSort.h>
#include <Jolt/Core/STLLocalAllocator.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Physics/Collision/InternalEdgeRemovingCollector.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

#include <cfloat>
#include <cmath>

// Deus fork: a canonical order on query hits.
//
// Jolt hands a collector its hits in the order it walks its broad phase tree,
// and the tree's layout is the history of the space: which bodies were added
// in which batch (JoltSpace3D::flush_pending_objects runs at the next step or
// query, so a scene's batches follow how its load fell across frames) and
// every rebuild since. Two loads of one scene walk it differently (the game's
// lobby: one shape query listed its 29 hits in three orders over six loads).
// A query that kept the first N hits to arrive, broke a tie by arrival, or
// depenetrated hit after hit (_body_motion_recover: each hit's depth is
// measured after the recovery the earlier ones applied) then answered
// differently, an ulp at first, and a replay parted from its recording on a
// character's move_and_slide with every input the same (the game's
// test_tas_replay_frame_rates, RS-1326). Every collector below keeps and hands
// back its hits in this order instead: by body, then sub-shapes, then the
// hit's own numbers, which is a function of the query and of the bodies' IDs
// (their creation order in the space, which the game keeps deterministic, as
// it must for the contact order already: JoltContactListener3D::_flush_contacts).
struct JoltHitOrder {
	static bool less(JPH::Vec3Arg p_a, JPH::Vec3Arg p_b) {
		if (p_a.GetX() != p_b.GetX()) {
			return p_a.GetX() < p_b.GetX();
		}
		if (p_a.GetY() != p_b.GetY()) {
			return p_a.GetY() < p_b.GetY();
		}
		return p_a.GetZ() < p_b.GetZ();
	}

	static bool less(const JPH::BodyID &p_a, const JPH::BodyID &p_b) {
		return p_a < p_b;
	}

	static bool less(const JPH::CollideShapeResult &p_a, const JPH::CollideShapeResult &p_b) {
		if (p_a.mBodyID2 != p_b.mBodyID2) {
			return p_a.mBodyID2 < p_b.mBodyID2;
		}
		if (p_a.mSubShapeID2.GetValue() != p_b.mSubShapeID2.GetValue()) {
			return p_a.mSubShapeID2.GetValue() < p_b.mSubShapeID2.GetValue();
		}
		if (p_a.mSubShapeID1.GetValue() != p_b.mSubShapeID1.GetValue()) {
			return p_a.mSubShapeID1.GetValue() < p_b.mSubShapeID1.GetValue();
		}
		if (p_a.mPenetrationDepth != p_b.mPenetrationDepth) {
			return p_a.mPenetrationDepth < p_b.mPenetrationDepth;
		}
		if (p_a.mPenetrationAxis != p_b.mPenetrationAxis) {
			return less(p_a.mPenetrationAxis, p_b.mPenetrationAxis);
		}
		if (p_a.mContactPointOn1 != p_b.mContactPointOn1) {
			return less(p_a.mContactPointOn1, p_b.mContactPointOn1);
		}
		return less(p_a.mContactPointOn2, p_b.mContactPointOn2);
	}

	static bool less(const JPH::RayCastResult &p_a, const JPH::RayCastResult &p_b) {
		if (p_a.mBodyID != p_b.mBodyID) {
			return p_a.mBodyID < p_b.mBodyID;
		}
		if (p_a.mSubShapeID2.GetValue() != p_b.mSubShapeID2.GetValue()) {
			return p_a.mSubShapeID2.GetValue() < p_b.mSubShapeID2.GetValue();
		}
		return p_a.mFraction < p_b.mFraction;
	}

	static bool less(const JPH::CollidePointResult &p_a, const JPH::CollidePointResult &p_b) {
		if (p_a.mBodyID != p_b.mBodyID) {
			return p_a.mBodyID < p_b.mBodyID;
		}
		return p_a.mSubShapeID2.GetValue() < p_b.mSubShapeID2.GetValue();
	}

	static bool less(const JPH::TransformedShape &p_a, const JPH::TransformedShape &p_b) {
		if (p_a.mBodyID != p_b.mBodyID) {
			return p_a.mBodyID < p_b.mBodyID;
		}
		return p_a.mSubShapeIDCreator.GetID().GetValue() < p_b.mSubShapeIDCreator.GetID().GetValue();
	}

	template <typename THit>
	struct Less {
		bool operator()(const THit &p_a, const THit &p_b) const {
			return JoltHitOrder::less(p_a, p_b);
		}
	};
};

template <typename TBase, int TDefaultCapacity>
class JoltQueryCollectorAll : public TBase {
public:
	typedef typename TBase::ResultType Hit;
	typedef JPH::Array<Hit, JPH::STLLocalAllocator<Hit, TDefaultCapacity>> HitArray;

private:
	// Sorted into JoltHitOrder on the first read after a hit came in.
	mutable HitArray hits;
	mutable bool sorted = true;

	void _sort() const {
		if (!sorted) {
			JPH::QuickSort(hits.begin(), hits.end(), JoltHitOrder::Less<Hit>());
			sorted = true;
		}
	}

public:
	JoltQueryCollectorAll() {
		hits.reserve(TDefaultCapacity);
	}

	bool had_hit() const {
		return !hits.is_empty();
	}

	int get_hit_count() const {
		return hits.size();
	}

	const Hit &get_hit(int p_index) const {
		_sort();
		return hits[p_index];
	}

	void reset() { Reset(); }

	virtual void Reset() override {
		TBase::Reset();
		hits.clear();
		sorted = true;
	}

	virtual void AddHit(const Hit &p_hit) override {
		hits.push_back(p_hit);
		sorted = false;
	}
};

template <typename TBase>
class JoltQueryCollectorAny : public TBase {
public:
	typedef typename TBase::ResultType Hit;

private:
	Hit hit;
	bool valid = false;

public:
	bool had_hit() const { return valid; }

	const Hit &get_hit() const { return hit; }

	void reset() {
		Reset();
	}

	virtual void Reset() override {
		TBase::Reset();
		valid = false;
	}

	virtual void AddHit(const Hit &p_hit) override {
		hit = p_hit;
		valid = true;

		TBase::ForceEarlyOut();
	}
};

// Up to max_hits hits. Deus fork: the max_hits first in JoltHitOrder, handed
// back in that order, where it was the first max_hits to arrive, after which
// it stopped the query. So it no longer stops early: which hits are kept must
// not follow the order they arrive in (see JoltHitOrder).
template <typename TBase, int TDefaultCapacity>
class JoltQueryCollectorAnyMulti : public TBase {
public:
	typedef typename TBase::ResultType Hit;
	typedef JPH::Array<Hit, JPH::STLLocalAllocator<Hit, TDefaultCapacity>> HitArray;

private:
	// Sorted into JoltHitOrder on the first read after a hit came in.
	mutable HitArray hits;
	mutable bool sorted = true;
	int max_hits = 0;

	void _sort() const {
		if (!sorted) {
			JPH::QuickSort(hits.begin(), hits.end(), JoltHitOrder::Less<Hit>());
			sorted = true;
		}
	}

public:
	explicit JoltQueryCollectorAnyMulti(int p_max_hits = TDefaultCapacity) :
			max_hits(p_max_hits) {
		hits.reserve(TDefaultCapacity);
	}

	bool had_hit() const {
		return hits.size() > 0;
	}

	int get_hit_count() const {
		return hits.size();
	}

	const Hit &get_hit(int p_index) const {
		_sort();
		return hits[p_index];
	}

	void reset() {
		Reset();
	}

	virtual void Reset() override {
		TBase::Reset();
		hits.clear();
		sorted = true;
	}

	virtual void AddHit(const Hit &p_hit) override {
		if (max_hits <= 0) {
			return;
		}

		if ((int)hits.size() < max_hits) {
			hits.push_back(p_hit);
			sorted = false;
			return;
		}

		// Full: the new hit takes the place of the last one in JoltHitOrder if it
		// comes before it.
		int last = 0;
		for (int i = 1; i < (int)hits.size(); i++) {
			if (JoltHitOrder::less(hits[last], hits[i])) {
				last = i;
			}
		}

		if (JoltHitOrder::less(p_hit, hits[last])) {
			hits[last] = p_hit;
			sorted = false;
		}
	}
};

template <typename TBase>
class JoltQueryCollectorClosest : public TBase {
public:
	typedef typename TBase::ResultType Hit;

private:
	Hit hit;
	bool valid = false;

public:
	bool had_hit() const { return valid; }

	const Hit &get_hit() const { return hit; }

	void reset() {
		Reset();
	}

	virtual void Reset() override {
		TBase::Reset();
		valid = false;
	}

	virtual void AddHit(const Hit &p_hit) override {
		const float early_out = p_hit.GetEarlyOutFraction();

		// Deus fork: a tie goes to the first in JoltHitOrder, not to the first to
		// arrive, and the early-out fraction is set a float past this hit's, since
		// Jolt drops a hit that does not beat it and a tied hit would never reach
		// us (see JoltHitOrder).
		if (!valid || early_out < hit.GetEarlyOutFraction() || (early_out == hit.GetEarlyOutFraction() && JoltHitOrder::less(p_hit, hit))) {
			TBase::UpdateEarlyOutFraction(std::nextafter(early_out, FLT_MAX));

			hit = p_hit;
			valid = true;
		}
	}
};

template <typename TBase, int TDefaultCapacity>
class JoltQueryCollectorClosestMulti : public TBase {
public:
	typedef typename TBase::ResultType Hit;
	typedef JPH::Array<Hit, JPH::STLLocalAllocator<Hit, TDefaultCapacity + 1>> HitArray;

private:
	HitArray hits;
	int max_hits = 0;

public:
	explicit JoltQueryCollectorClosestMulti(int p_max_hits = TDefaultCapacity) :
			max_hits(p_max_hits) {
		hits.reserve(TDefaultCapacity + 1);
	}

	bool had_hit() const {
		return hits.size() > 0;
	}

	int get_hit_count() const {
		return hits.size();
	}

	const Hit &get_hit(int p_index) const {
		return hits[p_index];
	}

	void reset() {
		Reset();
	}

	virtual void Reset() override {
		TBase::Reset();
		hits.clear();
	}

	virtual void AddHit(const Hit &p_hit) override {
		// Deus fork: hits of one fraction are kept in JoltHitOrder, not in the
		// order they arrived in (see JoltHitOrder).
		const float fraction = p_hit.GetEarlyOutFraction();
		typename HitArray::const_iterator E = hits.cbegin();
		for (; E != hits.cend(); ++E) {
			const float other = E->GetEarlyOutFraction();
			if (fraction < other || (fraction == other && JoltHitOrder::less(p_hit, *E))) {
				break;
			}
		}

		hits.insert(E, p_hit);

		if ((int)hits.size() > max_hits) {
			hits.resize(max_hits);
		}
	}
};

template <typename TCollector, int TDefaultCapacity>
class JoltQueryCollectorMotion : public JoltQueryCollectorClosestMulti<TCollector, TDefaultCapacity> {
public:
	typedef JoltQueryCollectorClosestMulti<TCollector, TDefaultCapacity> Base;
	typedef typename Base::Hit Hit;

private:
	Vector3 direction;
	float distance_sq = 0.0f;
	float margin = 0.0f;

public:
	JoltQueryCollectorMotion(const Vector3 &p_motion, float p_margin, int p_max_hits = TDefaultCapacity) :
			Base(p_max_hits),
			direction(p_motion.normalized()),
			distance_sq(p_motion.length_squared()),
			margin(p_margin) {}

	virtual void AddHit(const Hit &p_hit) override {
		// Ignore hits that are outside of the margin.
		const float penetration_depth = p_hit.mPenetrationDepth + margin;
		if (penetration_depth <= 0.0f) {
			return;
		}

		// Ignore hits that don't oppose the motion direction.
		//
		// This is a deliberate divergence from the Godot Physics reference implementation (which
		// does not do this type of filtering) and is known to cause issues. However, not having
		// this results in a problematic amount of ghost collisions with `move_and_slide`, for
		// reasons that are still unclear as of writing this.
		if (distance_sq > 0) {
			const Vector3 normal = to_godot(-p_hit.mPenetrationAxis.Normalized());
			if (direction.dot(normal) >= -CMP_EPSILON) {
				return;
			}
		}

		Base::AddHit(p_hit);
	}
};
