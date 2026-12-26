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
    contact* contact,
    physicsEntity* a, physicsEntity* b
) {
    float3 velocityA = getContactVelocity(a, contact->radiusA);
    float3 velocityB = getContactVelocity(b, contact->radiusB);

    return vecSub3(velocityA, velocityB);
}

// computes effective linear mass for angular impulses
static float computeEffectiveMass(
    collisionState* coll,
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
    collisionState* coll,
    contact* contact,
    float impulse,
    physicsEntity* a, physicsEntity* b
) {
    // compute impulse
    float3 j = vecMul3(contact->normal, impulse);

    // apply
    if(a->rigidbody) a->rigidbody->velocity = vecSub3(
        a->rigidbody->velocity,
        vecMul3(j, coll->invMassA)
    );

    if(b->rigidbody) b->rigidbody->velocity = vecAdd3(
        b->rigidbody->velocity,
        vecMul3(j, coll->invMassB)
    );
}

// applies angular normal impulse to rigidbody angular velocity
static void applyAngularNormalImpulse(
    collisionState* coll,
    contact* contact,
    float impulse,
    physicsEntity* a, physicsEntity* b
) {
    // compute impulse
    float3 j = vecMul3(contact->normal, impulse);

    // apply
    if(a->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaA,
            vecCross3(contact->radiusA, vecNeg3(j))
        );

        a->rigidbody->angularVelocity = vecAdd3(
            a->rigidbody->angularVelocity,
            angularImpulse
        );
    }

    if(b->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaB,
            vecCross3(contact->radiusB, j)
        );

        b->rigidbody->angularVelocity = vecAdd3(
            b->rigidbody->angularVelocity,
            angularImpulse
        );
    }
}

// solves normal impulse at contact point
static void solveNormalImpulse(
    collisionState* coll,
    contact* contact,
    physicsEntity* a, physicsEntity* b
) {
    // get relative velocity along normal
    float3 relativeVelocity = getRelativeContactVelocity(contact, a, b);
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

    // compute normal reaction with precomputed restitution bias
    float deltaNormalImpulse =
        (velocityAlongNormal + contact->bias) /
        effectiveMass;

    // accumulate normal impulse
    float newNormalImpulse = fmaxf(
        contact->normalImpulse + deltaNormalImpulse,
        0.0f
    );

    float appliedImpulse = newNormalImpulse - contact->normalImpulse;
    contact->normalImpulse = newNormalImpulse;

    // apply normal and angular normal impulse
    applyLinearNormalImpulse(coll, contact, appliedImpulse, a, b);
    applyAngularNormalImpulse(coll, contact, appliedImpulse, a, b);
}

// -- tangent impulse

// applies tangent impulse to rigidbody velocity
static void applyLinearTangentImpulse(
    collisionState* coll,
    float3 impulse,
    physicsEntity* a, physicsEntity* b
) {
    // apply
    if(a->rigidbody) a->rigidbody->velocity = vecSub3(
        a->rigidbody->velocity,
        vecMul3(impulse, coll->invMassA)
    );

    if(b->rigidbody) b->rigidbody->velocity = vecAdd3(
        b->rigidbody->velocity,
        vecMul3(impulse, coll->invMassB)
    );
}

// applies angular tangent impulse to rigidbody angular velocity
static void applyAngularTangentImpulse(
    collisionState* coll,
    contact* contact,
    float3 impulse,
    physicsEntity* a, physicsEntity* b
) {
    // apply
    if(a->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaA,
            vecCross3(contact->radiusA, vecNeg3(impulse))
        );

        a->rigidbody->angularVelocity = vecAdd3(
            a->rigidbody->angularVelocity,
            angularImpulse
        );
    }

    if(b->rigidbody) {
        // resulting angular velocity delta
        float3 angularImpulse = matVec3(
            coll->invInertiaB,
            vecCross3(contact->radiusB, impulse)
        );

        b->rigidbody->angularVelocity = vecAdd3(
            b->rigidbody->angularVelocity,
            angularImpulse
        );
    }
}

// solves tangential impulse at contact point
static void solveTangentImpulse(
    collisionState* coll,
    contact* contact,
    physicsEntity* a, physicsEntity* b
) {
    // get relative velocity
    float3 relativeVelocity = getRelativeContactVelocity(contact, a, b);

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
    applyLinearTangentImpulse(coll, appliedTangentImpulse, a, b);
    applyAngularTangentImpulse(coll, contact, appliedTangentImpulse, a, b);
}

// -- position correction

// applies linear position correction with slop
static void applyLinearPositionCorrection(
    collisionState* coll,
    float3 correction,
    physicsEntity* a, physicsEntity* b
) {
    if(a->rigidbody) a->rigidbody->position = vecSub3(
        a->rigidbody->position,
        vecMul3(correction, coll->invMassA)
    );

    if(b->rigidbody) b->rigidbody->position = vecAdd3(
        b->rigidbody->position,
        vecMul3(correction, coll->invMassB)
    );
}

// applies angular position correction with slop
static void applyAngularPositionCorrection(
    collisionState* coll,
    contact* contact,
    float3 correction,
    physicsEntity* a, physicsEntity* b
) {
    (void)coll;
    (void)contact;
    (void)correction;
    (void)a;
    (void)b;

    // so far, the solver doesn't seem to struggle with this; cheers!
}

// solves position correction
static void solvePositionCorrection(
    collisionState* coll,
    contact* contact,
    physicsEntity* a, physicsEntity* b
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
    applyLinearPositionCorrection(coll, correction, a, b);
    applyAngularPositionCorrection(coll, contact, correction, a, b);
}

// prepares contacts for solving (restitution bias + warm start)
static void prepareCollisionSolver(
    collisionState* coll,
    physicsEntity* a, physicsEntity* b
) {
    for(size_t i = 0; i < coll->manifold.count; i++) {
        contact* contact = &coll->manifold.contacts[i];

        // compute restitution bias from pre-solve relative velocity
        float3 relativeVelocity = getRelativeContactVelocity(contact, a, b);
        float velocityAlongNormal = vecDot3(relativeVelocity, contact->normal);
        contact->bias = velocityAlongNormal > RESTITUTION_THRESHOLD
            ? PHYSICS_RESTITUTION * velocityAlongNormal
            : 0.0f;

        // warm start normal and tangent impulses
        applyLinearNormalImpulse(coll, contact, contact->normalImpulse, a, b);
        applyAngularNormalImpulse(coll, contact, contact->normalImpulse, a, b);
        applyLinearTangentImpulse(coll, contact->tangentImpulse, a, b);
        applyAngularTangentImpulse(coll, contact, contact->tangentImpulse, a, b);
    }
}

// solves impulse part of collision
void solveCollisionImpulse(
    collisionState* coll,
    physicsEntity* a, physicsEntity* b
) {
    for(size_t i = 0; i < coll->manifold.count; i++) {
        contact* contact = &coll->manifold.contacts[i];

        solveNormalImpulse(coll, contact, a, b);
        solveTangentImpulse(coll, contact, a, b);
    }
}

// solves positional correction part of collision
void solveCollisionPosition(
    collisionState* coll,
    physicsEntity* a, physicsEntity* b
) {
    for(size_t i = 0; i < coll->manifold.count; i++) {
        solvePositionCorrection(coll, &coll->manifold.contacts[i], a, b);
    }
}

// -- solver

void collisionsResolve(collisionMap* map, spatialIndex* idx) {
    if(!map) return;

    // iterator
    size_t cursor = 0;
    collisionState* coll = NULL;

    // precompute restitution bias and apply warm-started impulses
    while((coll = collisionMapPoll(map, &cursor))) {
        physicsEntity* a = (physicsEntity*)spatialQueryId(idx, coll->a);
        physicsEntity* b = (physicsEntity*)spatialQueryId(idx, coll->b);

        if(!a || !b) continue;
        if(!a->rigidbody && !b->rigidbody) continue;

        prepareCollisionSolver(coll, a, b);
    }

    // go through solver iterations
    for(int iteration = 0; iteration < SOLVER_MAX_ITERS; iteration++) {
        cursor = 0;

        while((coll = collisionMapPoll(map, &cursor))) {
            // get entities
            physicsEntity* a = (physicsEntity*)spatialQueryId(idx, coll->a);
            physicsEntity* b = (physicsEntity*)spatialQueryId(idx, coll->b);
            
			if(!a || !b) continue;
            if(!a->rigidbody && !b->rigidbody) continue;

            // solve manifold impulses
            solveCollisionImpulse(coll, a, b);
        }
    }

    // reset
    cursor = 0;

    // go through one last time, applying positional correction
    while((coll = collisionMapPoll(map, &cursor))) {
        // get entities
        physicsEntity* a = (physicsEntity*)spatialQueryId(idx, coll->a);
        physicsEntity* b = (physicsEntity*)spatialQueryId(idx, coll->b);

        if(!a || !b) continue;
        if(!a->rigidbody && !b->rigidbody) continue;

        // solve manifold positions
        solveCollisionPosition(coll, a, b);
    }
}
