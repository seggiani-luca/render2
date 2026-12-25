#include "math/math.h"                   // float3, mat4, quat, transform
#include "physics/collision/collision.h" // collider, GJK/EPA, collision events
#include "physics/geometry/manifold.h"   // contact, manifold
#include "physics/physics.h"             // physicsEntity, physicsScene, physics
#include "physics/solver/solver.h"       // collision constraint solver
#include <math.h>                        // fabsf, sqrtf, sinf, cosf, tanf
#include <stddef.h>                      // size_t, NULL, offsetof

// -- solver helpers

// gets velocity of contact point
static float3 getContactVelocity(
    physicsEntity* ent, 
    float3 radius
) {
    // only for dynamics
    if(!ent->rigidbody) return (float3){0};

    // add tangential velocity 
    return vecAdd3(
        ent->rigidbody->velocity,
        vecCross3(ent->rigidbody->angularVelocity, radius)
    );
}

// gets relative velocity of contact points
static float3 getRelativeContactVelocity(
    collision* coll,
    contact* contact
) {
    float3 velocityA = getContactVelocity(coll->a, contact->radiusA);
    float3 velocityB = getContactVelocity(coll->b, contact->radiusB);

    return vecSub3(velocityA, velocityB);
}

// computes effective linear mass for angular impulses
static float computeEffectiveMass(
    collision* coll,
    float3 radiusA,
    float3 radiusB,
    float3 direction
) {
    // compute angular lever arms
    float3 ra = vecCross3(radiusA, direction);
    float3 rb = vecCross3(radiusB, direction);

    // compute angular contributions
    float3 angularA = matVec3(coll->invInertiaA, ra);
    float3 angularB = matVec3(coll->invInertiaB, rb);

    // compute effective inverse mass
    return coll->invMassA + coll->invMassB
        + vecDot3(ra, angularA)
        + vecDot3(rb, angularB);
}

// -- normal impulse

// applies normal impulse to rigidbody velocity
static void applyLinearNormalImpulse(
    collision* coll,
    contact* contact,
    float impulse
) {
    // compute impulse
    float3 j = vecMul3(contact->normal, impulse);

    // apply
    if(coll->a->rigidbody) coll->a->rigidbody->velocity = vecSub3(
        coll->a->rigidbody->velocity,
        vecMul3(j, coll->invMassA)
    );
    if(coll->b->rigidbody) coll->b->rigidbody->velocity = vecAdd3(
        coll->b->rigidbody->velocity,
        vecMul3(j, coll->invMassB)
    );
}

// applies angular normal impulse to rigidbody angular velocity
static void applyAngularNormalImpulse(
    collision* coll,
    contact* contact,
    float impulse
) {
    // compute impulse
    float3 j = vecMul3(contact->normal, impulse);

    // apply
    if(coll->a->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaA,
            vecCross3(contact->radiusA, vecNeg3(j))
        );

        coll->a->rigidbody->angularVelocity = vecAdd3(
            coll->a->rigidbody->angularVelocity,
            angularImpulse
        );
    } 
    if(coll->b->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaB,
            vecCross3(contact->radiusB, j)
        );

        coll->b->rigidbody->angularVelocity = vecAdd3(
            coll->b->rigidbody->angularVelocity,
            angularImpulse
        );
    } 
}

// solves normal impulse at contact point
static void solveNormalImpulse(
    collision* coll,
    contact* contact
) {
    // get relative velocity along normal
    float3 relativeVelocity = getRelativeContactVelocity(coll, contact);
    float velocityAlongNormal = vecDot3(
        relativeVelocity,
        contact->normal
    );

    // inverse mass sum, only if non zero
    float effectiveMass = computeEffectiveMass(
        coll,
        contact->radiusA,
        contact->radiusB,
        contact->normal
    );  
    if(effectiveMass <= EPSILON) return;

    // compute normal reaction with restitution
    float deltaNormalImpulse =
        (1 + PHYSICS_RESTITUTION) * velocityAlongNormal /
        effectiveMass;

    // accumulate normal impulse
    float newNormalImpulse = fmaxf(
        contact->normalImpulse + deltaNormalImpulse,
        0.0f
    );
    float appliedImpulse = newNormalImpulse - contact->normalImpulse;
    contact->normalImpulse = newNormalImpulse;

    // apply normal and angular normal impulse
    applyLinearNormalImpulse(coll, contact, appliedImpulse);
    applyAngularNormalImpulse(coll, contact, appliedImpulse);
}

// -- tangent impulse

// applies tangent impulse to rigidbody velocity
static void applyLinearTangentImpulse(
    collision* coll,
    float3 impulse
) {
    // apply
    if(coll->a->rigidbody) coll->a->rigidbody->velocity = vecSub3(
        coll->a->rigidbody->velocity,
        vecMul3(impulse, coll->invMassA)
    );
    if(coll->b->rigidbody) coll->b->rigidbody->velocity = vecAdd3(
        coll->b->rigidbody->velocity,
        vecMul3(impulse, coll->invMassB)
    );
}

// applies angular tangent impulse to rigidbody angular velocity
static void applyAngularTangentImpulse(
    collision* coll,
    contact* contact,
    float3 impulse
) {
    // apply
    if(coll->a->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaA,
            vecCross3(contact->radiusA, vecNeg3(impulse))
        );

        coll->a->rigidbody->angularVelocity = vecAdd3(
            coll->a->rigidbody->angularVelocity,
            angularImpulse
        );
    } 
    if(coll->b->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaB,
            vecCross3(contact->radiusB, impulse)
        );

        coll->b->rigidbody->angularVelocity = vecAdd3(
            coll->b->rigidbody->angularVelocity,
            angularImpulse
        );
    } 
}

// solves tangential impulse at contact point
static void solveTangentImpulse(
    collision* coll, 
    contact* contact
) {
    // get relative velocity
    float3 relativeVelocity = getRelativeContactVelocity(coll, contact);

    // compute tangent vector
    float3 tangent = vecSub3(
        relativeVelocity,
        vecMul3(
            contact->normal,
            vecDot3(relativeVelocity, contact->normal)
        )
    );

    // tangent length, only if non zero
    float tangentLength = vecNorm3(tangent);
    if(tangentLength <= EPSILON) return;
    
    // normalize tangent
    tangent = vecDiv3(tangent, tangentLength);

    // inverse mass sum, only if non zero
    float effectiveMass = computeEffectiveMass(
        coll,
        contact->radiusA,
        contact->radiusB,
        tangent 
    );  
    if(effectiveMass <= EPSILON) return;

    // compute friction
    float deltaTangentModule =
        vecDot3(relativeVelocity, tangent) /
        effectiveMass;
    float3 deltaTangentImpulse = vecMul3(
        tangent,
        deltaTangentModule
    );

    // accumulate tangent impulses
    float3 newTangentImpulse = vecAdd3(
        contact->tangentImpulse,
        deltaTangentImpulse
    );

    // clamp tangent impulses to Coulomb friction limit
    float maxFriction = PHYSICS_FRICTION * contact->normalImpulse;
    float newTangentLength = vecNorm3(newTangentImpulse);
    if(newTangentLength > maxFriction) {
        newTangentImpulse = vecMul3(
            newTangentImpulse,
            maxFriction / newTangentLength
        );
    }

    // continue accumulation
    float3 appliedTangentImpulse = vecSub3(
        newTangentImpulse,
        contact->tangentImpulse
    );

    contact->tangentImpulse = newTangentImpulse;

    // apply normal and angular tangent impulse
    applyLinearTangentImpulse(coll, appliedTangentImpulse);
    applyAngularTangentImpulse(coll, contact, appliedTangentImpulse);
}

// -- position correction 

// applies linear position correction with slop
static void applyLinearPositionCorrection(
    collision* coll, 
    contact* contact,
    float3 correction
) {
    if(coll->a->rigidbody) coll->a->rigidbody->position = vecSub3(
        coll->a->rigidbody->position,
        vecMul3(correction, coll->invMassA)
    );

    if(coll->b->rigidbody) coll->b->rigidbody->position = vecAdd3(
        coll->b->rigidbody->position,
        vecMul3(correction, coll->invMassB)
    );
}

// applies angular position correction with slop
static void applyAngularPositionCorrection(
    collision* coll, 
    contact* contact,
    float3 correction
) {
    (void)coll;
    (void)contact;
    (void)correction;

    // so far, the solver doesn't seem to struggle with this; cheers!
}

// solves position correction
static void solvePositionCorrection(
    collision* coll, 
    contact* contact
) {
    // inverse mass, only if non zero
    float inverseMassSum = coll->invMassA + coll->invMassB;
    if(inverseMassSum <= EPSILON) return;

    // compute correction
    float correctionModule =
        POSITION_CORRECTION *
        fmaxf(contact->penetration - POSITION_SLOP, 0.0f) /
        inverseMassSum;
    float3 correction = vecMul3(contact->normal, correctionModule);

    // apply linear and angular position 
    applyLinearPositionCorrection(coll, contact, correction);
    applyAngularPositionCorrection(coll, contact, correction);
}

// solves impulse part of collision
void solveCollisionImpulse(collision* coll) {
    for(size_t i = 0; i < coll->manifold.count; i++) {
        solveNormalImpulse(coll, &coll->manifold.contacts[i]);
        solveTangentImpulse(coll, &coll->manifold.contacts[i]);
    }
}

// solves positional correction part of collision
void solveCollisionPosition(collision* coll) {
    for(size_t i = 0; i < coll->manifold.count; i++) {
        solvePositionCorrection(coll, &coll->manifold.contacts[i]);
    }
}

// -- solver

void collisionsResolve(collisionMap* map) {
    if(!map) return;
    
    // iterator
    size_t idx = 0;
    collision* coll = NULL;

    // go through solver iterations
    for(int iteration = 0; iteration < SOLVER_MAX_ITERS; iteration++) {
        while((coll = collisionMapPoll(map, &idx))) {
            if(!coll->a->rigidbody && !coll->b->rigidbody) continue;

            // solve manifold impulses
            solveCollisionImpulse(coll);
        }
    }

    // reset
    idx = 0;

    // go through one last time, applying positional correction
    while((coll = collisionMapPoll(map, &idx))) {
        if(!coll->a->rigidbody && !coll->b->rigidbody) continue;

        // solve manifold positions 
        solveCollisionPosition(coll);
    }
}
