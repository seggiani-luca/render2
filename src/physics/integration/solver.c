#include "integration.h"
#include "../physics.h"
#include "manifold.h"
#include <math.h>

// -- solver helpers

// gets velocity of contact point
static float3 getContactVelocity(physicsEntity* ent, float3 point) {
    // only for dynamics
	if(!ent->rigidbody) return (float3){0};

    rigidBody* rb = ent->rigidbody;
    float3 radius = vecSub3(point, rb->position);

	// take radius and angular velocity into account
    return vecAdd3(
        rb->velocity,
        vecCross3(rb->angularVelocity, radius)
    );
}

// gets relative velocity of contact points
static float3 getRelativeContactVelocity(collisionEvent* ev) {
    float3 velocityA = getContactVelocity(ev->a, ev->hit.point);
    float3 velocityB = getContactVelocity(ev->b, ev->hit.point);

    return vecSub3(velocityA, velocityB);
}

// -- normal impulse

// applies normal impulse to rigidbody velocity
static void applyLinearNormalImpulse(
    collisionEvent* ev,
    solverContact* contact,
    float impulse
) {
    float3 j = vecMul3(ev->hit.normal, impulse);

    if(ev->a->rigidbody) ev->a->rigidbody->velocity = vecSub3(
		ev->a->rigidbody->velocity,
		vecMul3(j, contact->invMassA)
	);

    if(ev->b->rigidbody) ev->b->rigidbody->velocity = vecAdd3(
		ev->b->rigidbody->velocity,
		vecMul3(j, contact->invMassB)
	);
}

// applies angular normal impulse to rigidbody angular velocity
static void applyAngularNormalImpulse(
    collisionEvent* ev,
    solverContact* contact,
    float impulse
) {
    // TODO angular impulse application
}

// solves normal impulse at contact point
static void solveNormalImpulse(
    collisionEvent* ev,
    solverContact* contact
) {
	// get relative velocity along normal
    float3 relativeVelocity = getRelativeContactVelocity(ev);
    float velocityAlongNormal = vecDot3(
        relativeVelocity,
        ev->hit.normal
    );

	// inverse mass sum, only if non zero
    float inverseMassSum = contact->invMassA + contact->invMassB;
    if(inverseMassSum <= EPSILON) return;

	// compute normal reaction with restitution
    float deltaNormalImpulse =
        (1 + PHYSICS_RESTITUTION) * velocityAlongNormal /
		inverseMassSum;

	// accumulate normal impulse
    float newNormalImpulse = fmaxf(
        contact->normalImpulse + deltaNormalImpulse,
        0.0f
    );
    float appliedImpulse = newNormalImpulse - contact->normalImpulse;
    contact->normalImpulse = newNormalImpulse;

	// apply normal and angular normal impulse
    applyLinearNormalImpulse(ev, contact, appliedImpulse);
    applyAngularNormalImpulse(ev, contact, appliedImpulse);
}

// -- tangent impulse

// applies tangent impulse to rigidbody velocity
static void applyLinearTangentImpulse(
    collisionEvent* ev,
    solverContact* contact,
    float3 impulse
) {
    if(ev->a->rigidbody) ev->a->rigidbody->velocity = vecSub3(
		ev->a->rigidbody->velocity,
		vecMul3(impulse, contact->invMassA)
	);

    if(ev->b->rigidbody) ev->b->rigidbody->velocity = vecAdd3(
		ev->b->rigidbody->velocity,
		vecMul3(impulse, contact->invMassB)
	);
}

// applies angular tangent impulse to rigidbody angular velocity
static void applyAngularTangentImpulse(
    collisionEvent* ev,
    solverContact* contact,
    float3 impulse
) {
    // TODO angular impulse application
}

// solves tangential impulse at contact point
static void solveTangentImpulse(
    collisionEvent* ev,
    solverContact* contact
) {
	// get relative velocity
    float3 relativeVelocity = getRelativeContactVelocity(ev);

    // compute tangent vector
    float3 tangent = vecSub3(
        relativeVelocity,
        vecMul3(
            ev->hit.normal,
            vecDot3(relativeVelocity, ev->hit.normal)
        )
    );

    // tangent length, only if non zero
    float tangentLength = vecNorm3(tangent);
    if(tangentLength <= EPSILON) return;

	// inverse mass sum, only if non zero
    float inverseMassSum = contact->invMassA + contact->invMassB;
    if(inverseMassSum <= EPSILON) return;

	// normalize tangent
    tangent = vecDiv3(tangent, tangentLength);

    // compute friction
    float deltaTangentModule =
        vecDot3(relativeVelocity, tangent) /
		inverseMassSum;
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
    applyLinearTangentImpulse(ev, contact, appliedTangentImpulse);
    applyAngularTangentImpulse(ev, contact, appliedTangentImpulse);
}

// -- position relaxation

// applies linear position correction with slop
static void applyLinearPositionCorrection(
    collisionEvent* ev,
    solverContact* contact,
    float3 correction
) {
    if(ev->a->rigidbody) ev->a->rigidbody->position = vecSub3(
		ev->a->rigidbody->position,
		vecMul3(correction, contact->invMassA)
	);

    if(ev->b->rigidbody) ev->b->rigidbody->position = vecAdd3(
		ev->b->rigidbody->position,
		vecMul3(correction, contact->invMassB)
	);
}

// applies angular position correction with slop
static void applyAngularPositionCorrection(
    collisionEvent* ev,
    solverContact* contact,
    float3 correction
) {
    // TODO angular position correction
}

// solves position correction
static void solvePositionCorrection(
    collisionEvent* ev,
    solverContact* contact
) {
	// inverse mass, only if non zero
    float inverseMassSum = contact->invMassA + contact->invMassB;
    if(inverseMassSum <= EPSILON) return;

    // compute correction
    float correctionModule =
        POSITION_CORRECTION *
        fmaxf(ev->hit.penetration - POSITION_SLOP, 0.0f) /
        inverseMassSum;
    float3 correction = vecMul3(ev->hit.normal, correctionModule);

    // apply linear and angular position 
    applyLinearPositionCorrection(ev, contact, correction);
    applyAngularPositionCorrection(ev, contact, correction);
}

// -- initialization

// initializes new solver contact on manifold
static void initializeSolverContact(
    collisionEvent* ev,
    solverContact* contact
) {
    *contact = (solverContact){0};

    // get inverted masses
    contact->invMassA = ev->a->rigidbody
        ? 1.0f / ev->a->rigidbody->mass
        : 0.0f;
    contact->invMassB = ev->b->rigidbody
        ? 1.0f / ev->b->rigidbody->mass
        : 0.0f;
}

// -- solver

void doResolveCollisions(collisionEventBuffer* buf) {
    if(!buf || buf->top == 0) return;

    // initialize accumulated impulses
    solverContact solverContacts[buf->top];

    // precompute contact points 
    for(size_t i = 0; i < buf->top; i++) {
        // get event
        collisionEvent* ev = &buf->buf[i];
        if(!ev->a->rigidbody && !ev->b->rigidbody) continue;

        // get contact
        solverContact* contact = &solverContacts[i];

		// initialize contact
        initializeSolverContact(ev, contact);
    }

    // go through solver iterations
    for(int iteration = 0; iteration < SOLVER_MAX_ITERS; iteration++) {
        for(size_t i = 0; i < buf->top; i++) {
            // get event
            collisionEvent* ev = &buf->buf[i];
            if(!ev->a->rigidbody && !ev->b->rigidbody) continue;

            // get contact
            solverContact* contact = &solverContacts[i];

			// solve normal and tangential impulse
            solveNormalImpulse(ev, contact);
            solveTangentImpulse(ev, contact);
        }
    }

    // go through one last time, applying positional correction
    for(size_t i = 0; i < buf->top; i++) {
        // get event
        collisionEvent* ev = &buf->buf[i];

        if(!ev->a->rigidbody && !ev->b->rigidbody) continue;

        // get contact
        solverContact* contact = &solverContacts[i];

		// solve position correction
        solvePositionCorrection(ev, contact);
    }
}
