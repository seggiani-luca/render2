#ifndef EDITOR_INSPECTOR_H
#define EDITOR_INSPECTOR_H

#include "scene/entity/entity.h" // entity, field, fieldVtable, hierarchy
#include "window/window.h"       // window, winRenderCallback, winUpdate

// -- constants 

// inspector size
#define INSPECTOR_WIDTH  320
#define INSPECTOR_HEIGHT 700

// add field window size
#define ADD_FIELD_WIDTH 400
#define ADD_FIELD_HEIGHT 160

// offset for new field button
#define NEW_OFF 50.0f

// -- field primitives

// renders an int field to GUI
int intFieldGui(const field* f, guiContext* ctx);

// renders a float field to GUI
int floatFieldGui(const field* f, guiContext* ctx);

// renders a string field to GUI
int stringFieldGui(const field* f, guiContext* ctx);

// renders a 2D vector field to GUI
int float2FieldGui(const field* f, guiContext* ctx);

// renders a 3D vector field to GUI
int float3FieldGui(const field* f, guiContext* ctx);

// renders a 4D vector field to GUI
int float4FieldGui(const field* f, guiContext* ctx);

// renders a 2x2 matrix field to GUI
int mat2FieldGui(const field* f, guiContext* ctx);

// renders a 3x3 matrix field to GUI
int mat3FieldGui(const field* f, guiContext* ctx);

// renders a 4x4 matrix field to GUI
int mat4FieldGui(const field* f, guiContext* ctx);

// renders a quaternion field to GUI
int quatFieldGui(const field* f, guiContext* ctx);

// renders a transform field to GUI
int transformFieldGui(const field* f, guiContext* ctx);

// renders a camera field to GUI
int cameraFieldGui(const field* f, guiContext* ctx);

// renders an atmosphere field to GUI
int atmosphereFieldGui(const field* f, guiContext* ctx);

// renders a texture field to GUI
int textureFieldGui(const field* f, guiContext* ctx);

// renders a transform field to GUI
int meshFieldGui(const field* f, guiContext* ctx);

// renders a material field to GUI
int materialFieldGui(const field* f, guiContext* ctx);

// renders a script field to GUI
int scriptFieldGui(const field* f, guiContext* ctx);

// renders a shader field to GUI
int shaderFieldGui(const field* f, guiContext* ctx);

// renders a rigid body field to GUI
int rigidBodyFieldGui(const field* f, guiContext* ctx);

// renders a rigid body field to GUI
int rigidBodyFieldGui(const field* f, guiContext* ctx);

// renders a script field to GUI
int scriptFieldGui(const field* f, guiContext* ctx);

// renders a collider field to GUI
int colliderFieldGui(const field* f, guiContext* ctx);

// -- entities

// gets a callback object for an entity inspector
winRenderCallback entityCallbackMake(entity* ent);

// changes entity callback
void entityCallbackChange(window* win, entity* ent);

// gets entity of entity callback
entity* entityCallbackGet(window* win);

#endif
