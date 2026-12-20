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

// typedef for solver contacts
typedef struct {
	float normalImpulse;   // normal impulse module
	float3 tangentImpulse; // tangent impulse vector

	// inverse masses
	float invMassA;
	float invMassB;
} solverContact;

void doResolveCollisions(collisionEventBuffer* buf) {
	// initialize accumulated impulses
	solverContact solverContacts[buf->top];

	// precompute inverse masses
	for(size_t i = 0; i < buf->top; i++) {
		// get event
		collisionEvent* ev = &buf->buf[i];
		if(!ev->a->rigidbody && !ev->b->rigidbody) continue;
			
		// get contact
		solverContact* contact = &solverContacts[i];
		*contact = (solverContact){0};

		// get inverted masses
		contact->invMassA = ev->a->rigidbody ? 1.0f / ev->a->rigidbody->mass : 0.0f;
		contact->invMassB = ev->b->rigidbody ? 1.0f / ev->b->rigidbody->mass : 0.0f; 
	}
	
	// go through solver iterations 
	for(int i = 0; i < SOLVER_MAX_ITERS; i++) {
		for(size_t i = 0; i < buf->top; i++) {
			// get event
			collisionEvent* ev = &buf->buf[i];
			if(!ev->a->rigidbody && !ev->b->rigidbody) continue;

			// get contact
			solverContact* contact = &solverContacts[i];
			
			// get velocities
			float3 velocityA = ev->a->rigidbody ? ev->a->rigidbody->velocity : (float3){0};
			float3 velocityB = ev->b->rigidbody ? ev->b->rigidbody->velocity : (float3){0};
			
			// get velocity along normal
			float3 relativeVelocity = vecSub3(velocityA, velocityB);
			float velocityAlongNormal = vecDot3(relativeVelocity, ev->hit.normal);

			// compute impulse
			float deltaNormalImpulse =
				(1 + PHYSICS_RESTITUTION) * velocityAlongNormal /
				(contact->invMassA + contact->invMassB);

			// accumulate linear impulses 
			float newNormalImpulse = fmaxf(
			    contact->normalImpulse + deltaNormalImpulse,
			    0.0f
			);
			float appliedImpulse = newNormalImpulse - contact->normalImpulse;
			contact->normalImpulse = newNormalImpulse;
	
			// compute tangent vector
			float3 tangent = vecSub3(
				relativeVelocity,
				vecMul3(ev->hit.normal, vecDot3(relativeVelocity, ev->hit.normal))
			);

			// only if non zero
			float3 appliedTangentImpulse = {0};
			float tangentLength = vecNorm3(tangent);
			if(tangentLength > EPSILON) {
				tangent = vecDiv3(tangent, tangentLength);

				// compute friction
				float deltaTangentModule =
					vecDot3(relativeVelocity, tangent) /
					(contact->invMassA + contact->invMassB);
				float3 deltaTangentImpulse = vecMul3(tangent, deltaTangentModule);
			
				// accumulate tangent impulses
				float3 newTangentImpulse = vecAdd3(
					contact->tangentImpulse,
					deltaTangentImpulse
				);
		
				// clamp tangent impulses to Coulomb friction limit
				float maxFriction = PHYSICS_FRICTION * contact->normalImpulse;
				deltaTangentModule = vecNorm3(newTangentImpulse);
				if(deltaTangentModule > maxFriction) {
					newTangentImpulse = vecMul3(
						vecNormalized3(newTangentImpulse),
						maxFriction
					);
				}

				appliedTangentImpulse = vecSub3(
					newTangentImpulse,
					contact->tangentImpulse 
				);
				contact->tangentImpulse = newTangentImpulse;
			}

			// apply impulses so far
			float3 impulse = vecAdd3(
				vecMul3(ev->hit.normal, appliedImpulse),
				appliedTangentImpulse
			);
			
			if(ev->a->rigidbody) ev->a->rigidbody->velocity = vecSub3(
				velocityA,
				vecMul3(impulse, contact->invMassA)
			);
			
			if(ev->b->rigidbody) ev->b->rigidbody->velocity = vecAdd3(
				velocityB,
				vecMul3(impulse, contact->invMassB)
			);
		}
	}
	
	// go through one last time, applying positional correction 
	for(size_t i = 0; i < buf->top; i++) {
		// get event
		collisionEvent* ev = &buf->buf[i];
		if(!ev->a->rigidbody && !ev->b->rigidbody) continue;
			
		// get contact
		solverContact* contact = &solverContacts[i];
		
		// compute correction
		float correctionModule =
			POSITION_CORRECTION * fmaxf(ev->hit.penetration - POSITION_SLOP, 0.0f) /
			(contact->invMassA + contact->invMassB);
		float3 correction = vecMul3(ev->hit.normal, correctionModule);
		
		// apply to linear positions 
		if(ev->a->rigidbody) ev->a->rigidbody->position = vecSub3(
			ev->a->rigidbody->position,
			vecMul3(correction, contact->invMassA)
		);

		if(ev->b->rigidbody) ev->b->rigidbody->position = vecAdd3(
			ev->b->rigidbody->position,
			vecMul3(correction, contact->invMassB)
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

