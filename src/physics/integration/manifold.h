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
} solverContact;

#endif
