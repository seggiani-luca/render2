#include "integration.h"
#include "../physics.h"
#include <math.h>

// -- scene

void applyGravity(physicsEntity* ent) {
	// only for dynamics
	if(!ent->rigidbody) return;

	// Newton says gravity pulls down
	ent->rigidbody->accumulatedForce.y -=
		ent->rigidbody->mass * GRAVITY;
}

void doVelocityIntegration(physicsEntity* ent) {
	// only for dynamics
	if(!ent->rigidbody) return;

	// compute acceleration
	float3 acceleration = vecDiv3(
		ent->rigidbody->accumulatedForce,
		ent->rigidbody->mass
	);
	
	// integrate acceleration
	float3 newVelocity = vecAdd3(
		ent->rigidbody->velocity,
		vecMul3(acceleration, PHYSICS_DELTA)
	);

	// consume forces
	ent->rigidbody->accumulatedForce = (float3){0};

	// write back
	ent->rigidbody->velocity = newVelocity;
}

void doResolveCollisions(collisionEventBuffer* buf) {
	for(size_t i = 0; i < buf->top; i++) {
		collisionEvent* ev = &buf->buf[i];
		if(!ev->a->rigidbody && !ev->b->rigidbody) continue;

		// get velocities
		float3 velocityA = ev->a->rigidbody ? ev->a->rigidbody->velocity : (float3){0};
		float3 velocityB = ev->b->rigidbody ? ev->b->rigidbody->velocity : (float3){0};
		
		// get inverted masses
		float invMassA = ev->a->rigidbody ? 1.0f / ev->a->rigidbody->mass : 0.0f;
		float invMassB = ev->b->rigidbody ? 1.0f / ev->b->rigidbody->mass : 0.0f; 

		// get velocity along normal
		float3 relativeVelocity = vecSub3(velocityA, velocityB);
		float velocityAlongNormal = vecDot3(relativeVelocity, ev->hit.normal);

		if(velocityAlongNormal < 0.0f) continue; // already separating

		// compute impulse
		float reactionModule =
			(1 + PHYSICS_RESTITUTION) * velocityAlongNormal /
			(invMassA + invMassB);
		float3 reactionImpulse = vecMul3(ev->hit.normal, reactionModule);

		// apply to linear velocities
		if(ev->a->rigidbody) ev->a->rigidbody->velocity = vecSub3(
			velocityA,
			vecMul3(reactionImpulse, invMassA)
		);

		if(ev->b->rigidbody) ev->b->rigidbody->velocity = vecAdd3(
			velocityB,
			vecMul3(reactionImpulse, invMassB)
		);

		// compute correction
		float correctionModule =
			POSITION_CORRECTION * fmaxf(ev->hit.penetration - POSITION_SLOP, 0.0f) /
			(invMassA + invMassB);
		float3 correction = vecMul3(ev->hit.normal, correctionModule);
		
		// apply to linear positions 
		if(ev->a->rigidbody) ev->a->rigidbody->position = vecSub3(
			ev->a->rigidbody->position,
			vecMul3(correction, invMassA)
		);

		if(ev->b->rigidbody) ev->b->rigidbody->position = vecAdd3(
			ev->b->rigidbody->position,
			vecMul3(correction, invMassB)
		);
		
		// get velocities (again)
		velocityA = ev->a->rigidbody ? ev->a->rigidbody->velocity : (float3){0};
		velocityB = ev->b->rigidbody ? ev->b->rigidbody->velocity : (float3){0};

		// compute tangent vector
		float3 tangent = vecSub3(
		    relativeVelocity,
		    vecMul3(ev->hit.normal, vecDot3(relativeVelocity, ev->hit.normal))
		);
		tangent = vecNormalized3(tangent);

		// compute friction
		float frictionModule =
			vecDot3(relativeVelocity, tangent) /
			(invMassA + invMassB);
		float maxFriction = PHYSICS_FRICTION * reactionModule;
		frictionModule = fmaxf(-maxFriction, fminf(frictionModule, maxFriction));
		float3 frictionImpulse = vecMul3(tangent, frictionModule);

		// apply to linear velocities
		if(ev->a->rigidbody) ev->a->rigidbody->velocity = vecSub3(
			velocityA,
			vecMul3(frictionImpulse, invMassA)
		);

		if(ev->b->rigidbody) ev->b->rigidbody->velocity = vecAdd3(
			velocityB,
			vecMul3(frictionImpulse, invMassB)
		);
	}
}

void doPositionIntegration(physicsEntity* ent) {
	// only for dynamics
	if(!ent->rigidbody) return;

	// integrate velocity
	float3 newPosition = vecAdd3(
		ent->rigidbody->position,
		vecMul3(ent->rigidbody->velocity, PHYSICS_DELTA)
	);

	// write back
	ent->rigidbody->position = newPosition;
}

// treshold of transform delta to notice
#define PHS_DRAG_THRESHOLD 1.0f

// helper for rigid body key comparison
static int rigidBodyKeyEqual(rigidBodyKey a, rigidBodyKey b) {
    return a.submesh == b.submesh &&
	       a.mass == b.mass;
}

void precomputeEntityIntegration(physicsEntity* pent, meshSubmesh* sm) {
	// statics have little information 
	if(!pent->rigidbody) return; 

	// allow for editor dragging up to a delta, force if uninitialized
	int uninitialized = pent->rigidbody->orientation.w == 0;
	if(uninitialized || vecNorm3(vecSub3(
		pent->transformField->position,
		pent->rigidbody->position)) > PHS_DRAG_THRESHOLD
	) {
		// synchronize position and orientation
		pent->rigidbody->position = pent->transformField->position;
		pent->rigidbody->orientation = pent->transformField->rotation;
	}

	// consult cache, on miss recompute
	rigidBodyKey newKey = (rigidBodyKey){
		.submesh = sm,
		.mass = pent->rigidbody->mass
	};
	if(rigidBodyKeyEqual(pent->rigidbody->key, newKey)) return;
	pent->rigidbody->key = newKey;

	// setup inertia tensor
	mat3 inertiaTensor;

	// TODO calculate inertia tensor

	pent->rigidbody->inertiaTensor = inertiaTensor;
	pent->rigidbody->inverseInertiaTensor = matInv3(inertiaTensor);
}

