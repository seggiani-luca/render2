#include "integration.h"
#include "../physics.h"

// -- scene

// integrates forces into velocities
void doVelocityIntegration(physicsEntity* ent) {

}

// resolves collisions on bodies
void doResolveCollisions(collisionEventBuffer* buf) {

}

// integrates velocities into positions 
void doPositionIntegration(physicsEntity* ent) {
	// TODO just a test
	if(!ent->rigidbody) return;
	ent->rigidbody->position = vecAdd3(ent->rigidbody->position, (float3){0.001f, 0.0f ,0.0f});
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

