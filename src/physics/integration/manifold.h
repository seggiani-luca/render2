#ifndef MANIFOLD_H
#define MANIFOLD_H

#include "../../math/math.h"

// typedef for a solver contact
typedef struct {
    float normalImpulse;   // normal impulse module
    float3 tangentImpulse; // tangent impulse vector

    // inverse masses
    float invMassA;
    float invMassB;

	// inverse inertia tensors (world)
	mat3 invInertiaA;
	mat3 invInertiaB;

	// contact radii
	float3 radiusA;
	float3 radiusB;
} solverContact;

#endif
