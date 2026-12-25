#ifndef SCENE_ENTITY_H
#define SCENE_ENTITY_H

#include "arena/arena.h"                     // arena
#include "data/data.h"                       // dataRef
#include "data/material/material.h"          // material
#include "math/math.h"                       // mat4, float3, float2
#include "physics/collision/collision.h"     // collider
#include "physics/integration/integration.h" // rigidBody
#include "render/render.h"                   // atmosphere, camera
#include "script/lisp/lisp.h"                // value
#include "serial/serial.h"                   // entity, jsonElement, scene
#include <limits.h>                          // PATH_MAX
#include <stddef.h>                          // size_t
#include <stdint.h>                          // uint32_t, uint16_t

// -- fields

// size of entity and field names
#define ENT_NAME_SIZ PATH_MAX

// size of string fields
#define ENT_STR_SIZ PATH_MAX

// forward declarations for fieldVtable
typedef struct field field;
typedef struct guiContext guiContext;

// vtable of methods for field access operations
typedef struct {
    // read method
    void (*read)(const field* f, void* dst);

    // write method
    void (*write)(field* f, const void* src);

    // debug print method
    void (*print)(const field* f);

    // GUI rendering method (pushes quads to a GUI queue)
    int (*gui)(const field* f, guiContext* ctx);

    // freeing method
    void (*free)(field* f);

    // serialization method
    jsonElement* (*serialize)(const field* f);
    
    // deserialization method
    void (*deserialize)(field* f, const jsonElement* elem);

    // get value
    value* (*get)(arena* a, const field* f);

    // set value
    void (*set)(field* f, const value* val);
} fieldVtable;

// macro for vtable declaration 
#define VTABLE_DECL(type) \
    extern const fieldVtable type##FieldVtable;

// basic field data
struct field {
    // name of field
    char name[ENT_NAME_SIZ];

    // vtable of methods for access operations on this field
    const fieldVtable* vtable;

    // next field in field list
    field* next;
};

// typedef for field constructors
typedef field* (*fieldCtor)(const char* name);

// field tag - vtable map element
typedef struct  {
    // string tag of field
    char tag[32];

    // field vtable
    const fieldVtable* vtable;

    // field constructor
    fieldCtor ctor;
} ctorTableElement;

// field tag - vtable map
#define FIELD_CTOR_TABLE_SIZ 20
extern ctorTableElement fieldCtorTable[FIELD_CTOR_TABLE_SIZ];

// shortcut for field reading via own method
void fieldRead(const field* f, void* dst);

// shortcut for field writing via own method
void fieldWrite(field* f, const void* src);

// shortcut for field debug printing via own method
void fieldPrint(const field* f);

// shortcut for field gui rendering via own method
int fieldGui(const field* f, guiContext* ctx);

// shortcut for field getting via own method
value* fieldValueGet(arena* a, const field* f);

// shortcut for field setting via own method
void fieldValueSet(field* f, const value* val);

// -- integer field

VTABLE_DECL(int)

// integer field data
typedef struct {
    field base;

    // integer data
    int val;
} intField;

// creates a new integer field
field* intNew(const char* name);

// -- float field

VTABLE_DECL(float)

// float field data
typedef struct {
    field base;

    // float data
    float val;
} floatField;

// creates a new float field
field* floatNew(const char* name);

// -- string field

VTABLE_DECL(string)

// string field data
typedef struct {
    field base;

    // string data
    char str[ENT_STR_SIZ];
} stringField;

// creates a new string field
field* stringNew(const char* name);

// -- vector fields 

VTABLE_DECL(float2)
VTABLE_DECL(float3)
VTABLE_DECL(float4)

// generic vector field data
#define VEC_FIELD_DECL(n)                   \
    typedef struct {                        \
        field base;                         \
        float##n val;                       \
    } float##n##Field;                      \
                                            \
    field* float##n##New(const char* name);

// 2D vector field
VEC_FIELD_DECL(2)

// 3D vector field
VEC_FIELD_DECL(3)

// 4D vector field
VEC_FIELD_DECL(4)

// -- matrix fields 

VTABLE_DECL(mat2)
VTABLE_DECL(mat3)
VTABLE_DECL(mat4)

// generic matrix field data
#define MAT_FIELD_DECL(n)                 \
    typedef struct {                      \
        field base;                       \
        mat##n val;                       \
    } mat##n##Field;                      \
                                          \
    field* mat##n##New(const char* name);

// 2x2 matrix field
MAT_FIELD_DECL(2)

// 3x3 matrix field
MAT_FIELD_DECL(3)

// 4x4 matrix field
MAT_FIELD_DECL(4)

// -- quaternion field

VTABLE_DECL(quat)

typedef struct {
    field base;

    // quaternion data
    quat val;
} quatField;

// creates a new quaternion field
field* quatNew(const char* name);

// -- transform field

VTABLE_DECL(transform)

// transform field data
typedef struct {
    field base;

    // transform data
    transform val;

    // editor state
    float3 mat[3];
} transformField;

// creates a new transform field
field* transformNew(const char* name);

// -- camera field

VTABLE_DECL(camera)

// camera field data
typedef struct {
    field base;

    camera val;
} cameraField;

// creates a new camera field 
field* cameraNew(const char* name);

// -- atmosphere field

VTABLE_DECL(atmosphere)

// atmosphere field data
typedef struct {
    field base;

    atmosphere val;
} atmosphereField;

// creates a new atmosphere field 
field* atmosphereNew(const char* name);

// -- texture field

VTABLE_DECL(texture)

// texture field data
typedef struct {
    field base;

    // texture pointer
    dataRef* ref;
} textureField;

// creates a new texture field
field* textureNew(const char* name);

// -- mesh field

VTABLE_DECL(mesh)

// mesh field data
typedef struct {
    field base;

    // mesh pointer
    dataRef* ref;

    // submesh index
    int submesh;
} meshField;

// creates a new mesh field
field* meshNew(const char* name);

// -- material field

VTABLE_DECL(material)

// a material block is just an ordered list of materials
struct materialBlock {
    // pointer to material array 
    dataRef** refs;

    // number of materials
    size_t count;
};
typedef struct materialBlock materialBlock;

// gets a material from a material block
material* materialBlockGet(materialBlock* block, int idx);

// sets a material in a material block
void materialBlockSet(materialBlock* block, int idx, dataRef* ref);

// add empty slot to material block
void materialBlockAdd(materialBlock* block);

// remove trailing slot of material block
void materialBlockRemove(materialBlock* block);

// material field data
typedef struct {
    field base;

    // material block
    materialBlock block;
} materialField;

// creates a new material field
field* materialNew(const char* name);

// -- script field

VTABLE_DECL(script)

// script field data
 struct scriptField{
    field base;

    // script pointer
    dataRef* ref;
};
typedef struct scriptField scriptField;

// creates a new script field
field* scriptNew(const char* name);

// -- shader field

VTABLE_DECL(shader)

// shader field data
typedef struct {
    field base;

    // shader pointer
    dataRef* ref;
} shaderField;

// creates a new shader field
field* shaderNew(const char* name);

// -- rigid body field

VTABLE_DECL(rigidBody)

// rigid body field data
typedef struct {
    field base;

    // rigid body data
    rigidBody val;
} rigidBodyField;

// creates a new rigid body field
field* rigidBodyNew(const char* name);

// -- collider field

VTABLE_DECL(collider)

// collider field data
typedef struct {
    field base;

    // collider data
    collider val;
} colliderField;

// creates a new collider field
field* colliderNew(const char* name);

// -- entities

// entity map entry
typedef struct {
    entity* ent;
    uint16_t generation;
} mapEntry;

// get entity from id
entity* entityFromId(uint32_t id);

// entity data
struct entity {
    // ID of entity
    uint32_t id;

    // name of entity
    char name[ENT_NAME_SIZ];

    // root of field list
    field* root;

    // number of fields
    int fieldCount;

    // parent of this entity (NULL for root)
    struct entity* parent;

    // direct children of this entity
    struct entity* child;

    // next peer of this entity
    struct entity* peer;

    // number of children
    int childCount;

    // transform cache (ugly but fast)
    struct {
        mat4 transform;
        int valid;
    } cache;
};
typedef struct entity entity;

// debug prints an entity
void entityPrint(const entity* e);

// -- lifetime

// creates a new entity
entity* entityNew(const char* name);

// creates a new renderable and physical entity with default fields
entity* generalEntityNew(const char* name);

// creates a new renderable entity with default fields
entity* renderableEntityNew(const char* name);

// creates a new physical entity with default fields
entity* physicalEntityNew(const char* name);

// creates a new sun entity with default fields
entity* sunEntityNew(const char* name);

// creates a new camera entity with default fields
entity* cameraEntityNew(const char* name);

// imports an OBJ file as a decomposed entity hierarchy
entity* objEntityImport(const char* path);

// frees an entity
void entityFree(entity* e);

// frees an entity's children
void entityChildrenFree(entity* e);

// -- fields

// appends a field to an entity
void fieldAppend(entity* e, void* f);

// removes first field from an entity, by name
void fieldRemove(entity* e, const char* name);

// gets first field in an entity, by name
field* fieldGet(const entity* e, const char* name);

// -- hierarchy

// appends a child to an entity
void childAppend(entity* e, entity* child);

// removes a child from an entity
void childRemove(entity* e, entity* child);

// moves a child from an entity to another
void childMove(entity* e, entity* child);

// gets an entity's scene
scene* ownerScene(entity* e);

// gets world position of entity
// takes a flag to force recalculation, otherwise gets cached result
mat4 worldPosition(entity* ent, int force);

#endif
