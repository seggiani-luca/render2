#include "integration.h"
#include "../physics.h"
#include "manifold.h"
#include <math.h>

// -- solver helpers

// gets velocity of contact point
static float3 getContactVelocity(
	physicsEntity* ent, 
	float3 point, 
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
	collisionEvent* ev,
	solverContact* contact
) {
    float3 velocityA = getContactVelocity(ev->a, ev->hit.point, contact->radiusA);
    float3 velocityB = getContactVelocity(ev->b, ev->hit.point, contact->radiusB);

    return vecSub3(velocityA, velocityB);
}

// computes effective linear mass for impulses
static float computeEffectiveMass(
    solverContact* contact,
    float3 radiusA,
    float3 radiusB,
    float3 direction
) {
    // compute angular lever arms
    float3 ra = vecCross3(radiusA, direction);
    float3 rb = vecCross3(radiusB, direction);

    // compute angular contributions
    float3 angularA = matVec3(contact->invInertiaA, ra);
    float3 angularB = matVec3(contact->invInertiaB, rb);

    // compute effective inverse mass
    return contact->invMassA + contact->invMassB
        + vecDot3(ra, angularA)
        + vecDot3(rb, angularB);
}

// -- normal impulse

// applies normal impulse to rigidbody velocity
static void applyLinearNormalImpulse(
    collisionEvent* ev,
    solverContact* contact,
    float impulse
) {
	// compute impulse
    float3 j = vecMul3(ev->hit.normal, impulse);

	// apply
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
	// compute impulse
    float3 j = vecMul3(ev->hit.normal, impulse);

	// apply
    if(ev->a->rigidbody) {
		// resulting angular velocity delta
        float3 angularImpulse = matVec3(
			contact->invInertiaA,
			vecCross3(contact->radiusA, vecNeg3(j))
		);

		ev->a->rigidbody->angularVelocity = vecAdd3(
			ev->a->rigidbody->angularVelocity,
			angularImpulse
		);
	} 
    if(ev->b->rigidbody) {
		// resulting angular velocity delta
        float3 angularImpulse = matVec3(
			contact->invInertiaB,
			vecCross3(contact->radiusB, j)
		);

		ev->b->rigidbody->angularVelocity = vecAdd3(
			ev->b->rigidbody->angularVelocity,
			angularImpulse
		);
	} 
}

// solves normal impulse at contact point
static void solveNormalImpulse(
    collisionEvent* ev,
    solverContact* contact
) {
	// get relative velocity along normal
    float3 relativeVelocity = getRelativeContactVelocity(ev, contact);
    float velocityAlongNormal = vecDot3(
        relativeVelocity,
        ev->hit.normal
    );

	// inverse mass sum, only if non zero
	float effectiveMass = computeEffectiveMass(
	    contact,
		contact->radiusA,
	    contact->radiusB,
	    ev->hit.normal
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
	// apply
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
	// apply
    if(ev->a->rigidbody) {
		// resulting angular velocity delta
        float3 angularImpulse = matVec3(
			contact->invInertiaA,
			vecCross3(contact->radiusA, vecNeg3(impulse))
		);

		ev->a->rigidbody->angularVelocity = vecAdd3(
			ev->a->rigidbody->angularVelocity,
			angularImpulse
		);
	} 
    if(ev->b->rigidbody) {
		// resulting angular velocity delta
        float3 angularImpulse = matVec3(
			contact->invInertiaB,
			vecCross3(contact->radiusB, impulse)
		);

		ev->b->rigidbody->angularVelocity = vecAdd3(
			ev->b->rigidbody->angularVelocity,
			angularImpulse
		);
	} 
}

// solves tangential impulse at contact point
static void solveTangentImpulse(
    collisionEvent* ev,
    solverContact* contact
) {
	// get relative velocity
    float3 relativeVelocity = getRelativeContactVelocity(ev, contact);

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
	
	// normalize tangent
    tangent = vecDiv3(tangent, tangentLength);

	// inverse mass sum, only if non zero
	float effectiveMass = computeEffectiveMass(
	    contact,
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

	// get inverted inertia tensors in world space
	contact->invInertiaA = ev->a->rigidbody
		? inertiaTensorToWorld(
			ev->a->rigidbody->inverseInertiaTensor,
			ev->a->rigidbody->orientation
		)
		: (mat3){0};
	contact->invInertiaB = ev->b->rigidbody
		? inertiaTensorToWorld(
			ev->b->rigidbody->inverseInertiaTensor,
			ev->b->rigidbody->orientation
		)
		: (mat3){0};

	// get radii
	contact->radiusA = ev->a->rigidbody
		? vecSub3(ev->hit.point, ev->a->rigidbody->position)
		: (float3){0};

	contact->radiusB = ev->b->rigidbody
		? vecSub3(ev->hit.point, ev->b->rigidbody->position)
		: (float3){0};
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
