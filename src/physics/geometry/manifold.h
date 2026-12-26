#ifndef MANIFOLD_H
#define MANIFOLD_H

#include "math/math.h" // float3, mat4, quat, transform
#include <stddef.h>    // size_t, NULL, offsetof

// typedef for a solver contact
typedef struct {
    // point of contact
    float3 point;

    // normal of contact, A to B
    float3 normal;

    // penetration amount of contact
    float penetration;

    // impulse modules
    float normalImpulse;   // normal impulse module
    float3 tangentImpulse; // tangent impulse vector

    // contact radii
    float3 radiusA;
    float3 radiusB;

	// local anchors of contact
	float3 localAnchorA;
	float3 localAnchorB;
} contact;

// max numbers of contacts in contact manifold
#define MAX_CONTACT_POINTS 4

// typedef for a solver contact manifold
struct manifold {
    // contacts
    contact contacts[MAX_CONTACT_POINTS + 1];
    
    // number of contacts
    size_t count;
};
typedef struct manifold manifold;

// proximity ignore threshold for contacts
#define MIN_CONTACT_PROXIMITY 0.1f 

// updates manifold with new contact
void manifoldAdd(manifold* mfold, contact* cont);

// normal ignore threshold for contacts
#define MAX_CONTACT_NORMAL_DELTA 0.5f

// tangent ignore threshold for contacts
#define MAX_CONTACT_TANGENT_DELTA 0.2f

// remove invalid points from manifold
void manifoldClean(
	manifold* mfold,
	float3 newPosA, quat newOrientA,
	float3 newPosB, quat newOrientB
);

#endif
