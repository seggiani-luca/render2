#ifndef GIZMO_H
#define GIZMO_H

#include "math/math.h" // float3, mat4, quat, transform

// paths for gizmo shaders
#define GIZMO_VERT_PATH "dat/shader/internal/gizmo_vert.glsl"
#define GIZMO_FRAG_PATH "dat/shader/internal/gizmo_frag.glsl"

// available gizmos
#define GIZMO_LIST(X)     \
	X(BVH_OPAQUE)         \
	X(BVH_TRANSPARENT)    \
	X(BVH_PHYSICS)        \
	X(BVH_SCRIPTS)        \
	X(CONTACT_MANIFOLDS)  \

// string containing all gizmo names
#define GIZMO_STRING(name) #name " "
#define GIZMO_DESCRIPTION GIZMO_LIST(GIZMO_STRING)

// draws scene gizmos
void gizmosDraw(mat4 view, mat4 proj);

// frees scene gizmos
void gizmoFree();

#endif
