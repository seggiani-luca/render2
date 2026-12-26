#include "manifold.h"                        // manifold, contact
#include "physics/integration/integration.h" // rigidBody
#include "math/math.h"                       // mat3, float3
#include <math.h>                            // INFINITY
#include <stdlib.h>

// remove contact from manifold
void removeContact(manifold* mfold, size_t removal) {
	for(size_t i = removal; i < mfold->count - 1; i++) {
		mfold->contacts[i] = mfold->contacts[i + 1];
	}
	mfold->count--;
}

// computes planar projection matrix for overfull manifold
mat3 computeManifoldNormal(manifold* mfold) {
	// calculate plane normal
	float3 n = {0};
	for(size_t i = 0; i < mfold->count; i++) {
		n = vecAdd3(n, mfold->contacts[i].normal);
	}
	n = vecNormalized3(n);

	// choose first orthonormal axis
	float3 v;
	if (fabsf(n.x) <= fabsf(n.y) && fabsf(n.x) <= fabsf(n.z)) v = (float3){1, 0, 0};
	else if (fabsf(n.y) <= fabsf(n.z))                        v = (float3){0, 1, 0};
	else                                                      v = (float3){0, 0, 1};

	// project
	v = vecNormalized3(vecSub3(v, vecMul3(n, vecDot3(n, v))));
	
	// choose scond orthonormal axis
	float3 u = vecCross3(n, v);

	// make matrix and invert
	mat3 mat = (mat3){ .col = { v, u, n } };
	return matInv3(mat);
}

// cross product of the vectors a -> b and a -> c,
// positive if c is on the left of a -> b, negative if on the right
float hullCross(float2 a, float2 b, float2 c) {
	return (b.x - a.x) * (c.y - a.y) -
	       (b.y - a.y) * (c.x - a.x);
}

// computes area of overfull manifold ignoring one contact
float computeManifoldArea(manifold* mfold, size_t ignore, mat3 planar) {	
	// project points
	float2 points[MAX_CONTACT_POINTS];
	size_t curPoint = 0;
	for(size_t i = 0; i < mfold->count; i++) {
		if(i == ignore) continue;

		points[curPoint++]
			= float3ToFloat2(matVec3(planar, mfold->contacts[i].point));
	}

	// sort points by x first, y second (courtesy of libc)
	qsort(points, curPoint, sizeof(float2), vecCompare2);

	// find convex hull (monotone chain)
	float2 hull[2 * curPoint];
	size_t curHull = 0;
    
	// build the lower hull from left to right
    for(size_t i = 0; i < curPoint; i++) {
        // remove the last point while it does not make a strict left turn
        while(
			curHull >= 2 &&
            hullCross(hull[curHull - 2], hull[curHull - 1], points[i]) <= 0.0f
		) {
			curHull--;
		}

		hull[curHull++] = points[i];
    }

    // points of the lower hull must not be removed in the upper pass
    size_t lowerSize = curHull + 1;

    // build the upper hull from right to left
    for(size_t i = curPoint - 2; ; i--) {
        while(
			curHull >= lowerSize &&
            hullCross(hull[curHull - 2], hull[curHull - 1], points[i]) <= 0
		) {
			curHull--;
		}

		hull[curHull++] = points[i];

		if(i == 0) break;
    }

    // the last point is the starting point again, so remove it
	curHull--;

    // fewer than 3 corners means all the points are collinear
    if(curHull < 3) return 0.0f;

	// get area of convex hull (shoelace)
	float sum1 = hull[curHull - 1].x * hull[0].y;
	float sum2 = hull[0].x * hull[curHull - 1].y;

	// do the sums
	for(size_t i = 0; i < curHull - 1; i++) {
		sum1 += hull[i].x * hull[i + 1].y;
		sum2 += hull[i].y * hull[i + 1].x;
	}

	// return area
	return fabsf(sum1 - sum2) / 2.0f;
}

void manifoldAdd(
	manifold* mfold, contact* cont,
	rigidBody* a, rigidBody* b
) {
	// might be needed to refresh
	(void)a;
	(void)b;

	// don't add points close to existing ones
	for(size_t i = 0; i < mfold->count; i++) {
		if(vecNormSqr3(
				vecSub3(cont->point, mfold->contacts[i].point)
		  ) < MIN_CONTACT_PROXIMITY * MIN_CONTACT_PROXIMITY) {
			contact* olCont = &mfold->contacts[i];

			float normalImpulse = olCont->normalImpulse;
			float3 tangentImpulse = olCont->tangentImpulse;

			// refresh contact information
			*olCont = *cont;

			// warm start
			olCont->normalImpulse = normalImpulse;
			olCont->tangentImpulse = vecSub3(
				tangentImpulse,
				vecMul3(cont->normal, vecDot3(tangentImpulse, cont->normal))
			);

			return;
		}
	}

	// add the point
	mfold->contacts[mfold->count++] = *cont;

	// if overfull, try to maximize area with the new point
	if(mfold->count > MAX_CONTACT_POINTS) {
		// get planar projection matrix 
		mat3 planar = computeManifoldNormal(mfold);

		// get contact to remove
		float maxArea = -INFINITY;
		size_t removal;
		for(size_t i = 0; i < MAX_CONTACT_POINTS + 1; i++) {
			float area = computeManifoldArea(mfold, i, planar);
			if(area > maxArea) {
				maxArea = area;
				removal = i;
			}
		}

		// remove contact
		removeContact(mfold, removal);
	}
}

void manifoldClean(
	manifold* mfold,
	rigidBody* a, rigidBody* b
) {
	float3 newPosA = a ? a->position : (float3){0};
	quat newOrientA = a ? a->orientation : (quat){1, 0, 0, 0};
	float3 newPosB = b ? b->position : (float3){0};
	quat newOrientB = b ? b->orientation : (quat){1, 0, 0, 0};

	// check all existing points
	for(size_t i = 0; i < mfold->count;) {
		contact* cont = &mfold->contacts[i];
		
		// get new contact points
		float3 newPointA = a ? vecAdd3(
			newPosA,
			quatRotate(newOrientA, cont->localAnchorA)
		) : cont->point;
		float3 newPointB = b ? vecAdd3(
			newPosB,
			quatRotate(newOrientB, cont->localAnchorB)
		) : cont->point;

		// get normal and tangent deltas
		float3 delta = vecSub3(newPointB, newPointA);
		float normalDelta = vecDot3(cont->normal, delta);
		float3 tangentDelta = vecSub3(
			delta,
			vecMul3(cont->normal, normalDelta)
		);

		// prune
		if(normalDelta >= MAX_CONTACT_NORMAL_DELTA
		|| vecNormSqr3(tangentDelta) > MAX_CONTACT_TANGENT_DELTA * MAX_CONTACT_TANGENT_DELTA
		) {
			removeContact(mfold, i);
			continue;
		}

		// update contact data
		cont->point = vecMul3(vecAdd3(newPointA, newPointB), 0.5f);
		cont->radiusA = a ? vecSub3(newPointA, newPosA) : cont->radiusA;
		cont->radiusB = b ? vecSub3(newPointB, newPosB) : cont->radiusB;
		cont->penetration = fmaxf(-normalDelta, 0.0f);

		// manual advance
		i++;
	}
}
