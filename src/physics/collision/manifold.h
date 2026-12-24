#ifndef MANIFOLD_H
#define MANIFOLD_H

#include "../../math/math.h"
#include <stddef.h>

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
} contact;

// max numbers of contacts in contact manifold
#define MAX_CONTACT_POINTS 4

// typedef for a solver contact manifold
struct manifold {
	// contacts
	contact contacts[MAX_CONTACT_POINTS];

	// number of contacts
	size_t count;
};
typedef struct manifold manifold;

#endif
