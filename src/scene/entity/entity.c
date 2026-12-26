#include "arena/arena.h"                     // arena
#include "data/data.h"                       // dataRef, DAT_PATH_SIZ
#include "data/material/material.h"          // material, materialFree
#include "data/mesh/mesh.h"                  // mesh, meshImport, meshFree
#include "data/script/script.h"              // scriptFree
#include "data/shader/shader.h"              // shaderFree
#include "data/texture/texture.h"            // textureFree
#include "editor/inspector/inspector.h"      // atmosphereFieldGui, cam...
#include "exception/exception.h"             // eventLog, SCENE, xmalloc
#include "math/math.h"                       // mat4, float3, float2
#include "physics/collision/collision.h"     // collider, COLLIDER_BOX
#include "physics/integration/integration.h" // rigidBody
#include "physics/physics.h"                 // PHS_COLLIDER_NAME, PHS_...
#include "render/render.h"                   // REN_TRANSFORM_NAME, atm...
#include "scene/entity/entity.h"             // entity, field, fieldVtable, hierarchy
#include "scene/scene.h"                     // scene, ROOT_NAME, DEF_M...
#include "script/field/field.h"              // field, atmosphereFieldGet
#include "script/lisp/lisp.h"                // value
#include <stdint.h>                          // uint16_t, uint32_t
#include <stdio.h>                           // printf, snprintf
#include <stdlib.h>                          // free
#include <string.h>                          // strcmp, strncpy, strrchr

// -- fields

ctorTableElement fieldCtorTable[FIELD_CTOR_TABLE_SIZ] = {
    "int",        &intFieldVtable,        intNew,
    "float",      &floatFieldVtable,      floatNew,
    "string",     &stringFieldVtable,     stringNew,
    "float2",     &float2FieldVtable,     float2New,
    "float3",     &float3FieldVtable,     float3New,
    "float4",     &float4FieldVtable,     float4New,
    "mat2",       &mat2FieldVtable,       mat2New,
    "mat3",       &mat3FieldVtable,       mat3New,
    "mat4",       &mat4FieldVtable,       mat4New,
    "quat",       &quatFieldVtable,       quatNew,
    "transform",  &transformFieldVtable,  transformNew,
    "camera",     &cameraFieldVtable,     cameraNew,
    "atmosphere", &atmosphereFieldVtable, atmosphereNew,
    "texture",    &textureFieldVtable,    textureNew,
    "mesh",       &meshFieldVtable,       meshNew,
    "material",   &materialFieldVtable,   materialNew,
    "script",     &scriptFieldVtable,     scriptNew,
    "shader",     &shaderFieldVtable,     shaderNew,
    "rigidbody",  &rigidBodyFieldVtable,  rigidBodyNew,
    "collider",   &colliderFieldVtable,   colliderNew
};

// helper for field creation
field newField(const char* name, const fieldVtable* vtable) {
    // create field on stack
    field f;

    // init name and vtable
    strncpy(f.name, name, ENT_NAME_SIZ);
    f.name[ENT_NAME_SIZ - 1] = '\0';
    f.vtable = vtable;

    // copy back
    return f;
}

void fieldRead(const field* f, void* dst) { f->vtable->read(f, dst); }
void fieldWrite(field* f, const void* src) { f->vtable->write(f, src); }
void fieldPrint(const field* f) { f->vtable->print(f); }
int fieldGui(const field* f, guiContext* ctx) { return f->vtable->gui(f, ctx);}
value* fieldValueGet(arena* a, const field* f) { return f->vtable->get(a, f); }
void fieldValueSet(field* f, const value* val) { f->vtable->set(f, val); }

// macro for vtable definition 
#define VTABLE(type)                               \
    const fieldVtable type##FieldVtable = {        \
        .read        = type##FieldRead,            \
        .write       = type##FieldWrite,           \
        .print       = type##FieldPrint,           \
        .gui         = type##FieldGui,             \
        .free        = NULL,                       \
        .serialize   = type##FieldSerialize,       \
        .deserialize = type##FieldDeserialize,     \
        .get         = type##FieldGet,             \
        .set         = type##FieldSet              \
    };

// macro for vtable definition, with free 
#define VTABLE_FREE(type)                          \
    const fieldVtable type##FieldVtable = {        \
        .read        = type##FieldRead,            \
        .write       = type##FieldWrite,           \
        .print       = type##FieldPrint,           \
        .gui         = type##FieldGui,             \
        .free        = type##FieldFree,            \
        .serialize   = type##FieldSerialize,       \
        .deserialize = type##FieldDeserialize,     \
        .get         = type##FieldGet,             \
        .set         = type##FieldSet              \
    };

// macro for field allocation
#define ALLOC_FIELD(type)                                             \
    if(*name == '\0') {                                               \
        eventLog(ERROR, SCENE, "Can't create field with empty name"); \
        return NULL;                                                  \
    }                                                                 \
    type##Field* f = xmalloc(sizeof(type##Field));                    \
    f->base = newField(name, &type##FieldVtable);

// -- integer field

// reads an integer field
void intFieldRead(const field* f, void* dst) {
    *(int*)dst = ((intField*)f)->val;
}

// writes an integer field
void intFieldWrite(field* f, const void* src) {
    ((intField*)f)->val = *(int*)src;
}

// debug prints an integer field
void intFieldPrint(const field* f) {
    printf("%s (Integer): %d", f->name, ((intField*)f)->val);
}

VTABLE(int)

field* intNew(const char* name) {
    ALLOC_FIELD(int)
    f->val = 0;

    return (field*)f;
}

// -- float field

// reads a float field
void floatFieldRead(const field* f, void* dst) {
    *(float*)dst = ((floatField*)f)->val;
}

// writes a float field
void floatFieldWrite(field* f, const void* src) {
    ((floatField*)f)->val = *(float*)src;
}

// debug prints a float field
void floatFieldPrint(const field* f) {
    printf("%s (Float): %f", f->name, ((floatField*)f)->val);
}

VTABLE(float)

field* floatNew(const char* name) {
    ALLOC_FIELD(float)
    f->val = 0.0f;

    return (field*)f;
}

// -- string field

// reads a string field
void stringFieldRead(const field* f, void* dst) {
    *(char**)dst = ((stringField*)f)->str;
}

// writes a string field
void stringFieldWrite(field* f, const void* src) {
    stringField* sf = (stringField*)f;
    strncpy(sf->str, (char*)src, ENT_STR_SIZ);
    sf->str[ENT_STR_SIZ - 1] = '\0';
}

// debug prints a string field
void stringFieldPrint(const field* f) {
    printf("%s (String): %s", f->name, ((stringField*)f)->str);
}

VTABLE(string)

field* stringNew(const char* name) {
    ALLOC_FIELD(string)
    *f->str = '\0';

    return (field*)f;
}

// -- vector fields

#define VEC_FIELD_IMPL(n)                             \
    void float##n##FieldRead(const field* f, void* dst) {  \
        *(float##n*)dst = ((float##n##Field*)f)->val; \
    }                                                 \
                                                      \
    void float##n##FieldWrite(field* f, const void* src) { \
        ((float##n##Field*)f)->val = *(float##n*)src; \
    }                                                 \
                                                      \
    void float##n##FieldPrint(const field* f) {       \
        float##n* vec = &((float##n##Field*)f)->val;  \
        printf("%s (Vector): ", f->name);             \
        vecPrint##n(*vec);                            \
    }                                                 \
                                                      \
    VTABLE(float##n)                                  \
                                                      \
    field* float##n##New(const char* name) {          \
        ALLOC_FIELD(float##n)                         \
        f->val = (float##n){0};                       \
                                                      \
        return (field*)f;                             \
    }

// 2D vector field
VEC_FIELD_IMPL(2)

// 3D vector field
VEC_FIELD_IMPL(3)

// 4D vector field
VEC_FIELD_IMPL(4)

// -- matrix fields

#define MAT_FIELD_IMPL(n)                             \
    void mat##n##FieldRead(const field* f, void* dst) {    \
        *(mat##n*)dst = ((mat##n##Field*)f)->val;     \
    }                                                 \
                                                      \
    void mat##n##FieldWrite(field* f, const void* src) {   \
        ((mat##n##Field*)f)->val = *(mat##n*)src;     \
    }                                                 \
                                                      \
    void mat##n##FieldPrint(const field* f) {         \
        mat##n* mat = &((mat##n##Field*)f)->val;      \
        printf("%s (Matrix): ", f->name);             \
        matPrint##n(*mat);                            \
    }                                                 \
                                                      \
    VTABLE(mat##n)                                    \
                                                      \
    field* mat##n##New(const char* name) {            \
        ALLOC_FIELD(mat##n)                           \
        f->val = (mat##n){0};                         \
                                                      \
        return (field*)f;                             \
    }

// 2x2 matrix field
MAT_FIELD_IMPL(2)

// 3x3 matrix field
MAT_FIELD_IMPL(3)

// 4x4 matrix field
MAT_FIELD_IMPL(4)

// -- quaternion field

// reads a quaternion field
void quatFieldRead(const field* f, void* dst) {
    *(quat*)dst = ((quatField*)f)->val;
}

// writes a quaternion field
void quatFieldWrite(field* f, const void* src) {
    ((quatField*)f)->val = *(quat*)src;
}

// debug prints a quaternion field
void quatFieldPrint(const field* f) {
    printf("%s (Quaternion): ", f->name);
    quatPrint(((quatField*)f)->val);
}

VTABLE(quat)

field* quatNew(const char* name) {
    ALLOC_FIELD(quat)
    f->val = (quat){0};

    return (field*)f;
}

// -- transform field

// reads a transform field
void transformFieldRead(const field* f, void* dst) {
    *(transform*)dst = ((transformField*)f)->val;
}

// writes a transform field
void transformFieldWrite(field* f, const void* src) {
    ((transformField*)f)->val = *(transform*)src;
}

// debug prints a transform field
void transformFieldPrint(const field* f) {
    transform t = ((transformField*)f)->val;
    printf("%s (Transform): ", f->name);
    transformPrint(t);
}

VTABLE(transform)

field* transformNew(const char* name) {
    ALLOC_FIELD(transform)
    f->val = transformIdent();

    return (field*)f;
}

// -- camera field

// reads a camera field
void cameraFieldRead(const field* f, void* dst) {
    *(camera*)dst = ((cameraField*)f)->val;
}

// writes a camera field
void cameraFieldWrite(field* f, const void* src) {
    ((cameraField*)f)->val = *(camera*)src;
}

// debug prints a camera field
void cameraFieldPrint(const field* f) {
    camera* c = &((cameraField*)f)->val;
    printf("%s (Camera): Focal length: %f, ISO: %f, Shutter Speed: %f, Aperture: %f, Near: %f, Far: %f",
        f->name, c->focalLength, c->iso, c->shutterSpeed, c->aperture, c->nearPlane, c->farPlane);
}

VTABLE(camera)

field* cameraNew(const char* name) {
    ALLOC_FIELD(camera)
    f->val = (camera){0};
    f->val.focalLength = 20.0f;
    f->val.iso = 400.0f;
    f->val.shutterSpeed = 10.0f;
    f->val.aperture = 4.6f;
    f->val.nearPlane = 0.02f;
    f->val.farPlane = 3000.0f;

    return (field*)f;
}

// -- atmosphere field

// reads a camera field
void atmosphereFieldRead(const field* f, void* dst) {
    *(atmosphere*)dst = ((atmosphereField*)f)->val;
}

// writes a atmosphere field
void atmosphereFieldWrite(field* f, const void* src) {
    ((atmosphereField*)f)->val = *(atmosphere*)src;
}

// debug prints an atmosphere field
void atmosphereFieldPrint(const field* f) {
    atmosphere* a = &((atmosphereField*)f)->val;
    printf("%s (Atmosphere): Ambient: %f, %f, %f",
        f->name, a->ambient.r, a->ambient.g, a->ambient.b);
}

// frees an atmosphere field
void atmosphereFieldFree(field* f) {
    atmosphereField* af = (atmosphereField*)f;
    if(af->val.ambientMap)    textureFree(af->val.ambientMap->data);
    if(af->val.backgroundMap) textureFree(af->val.backgroundMap->data);
}

VTABLE(atmosphere)

field* atmosphereNew(const char* name) {
    ALLOC_FIELD(atmosphere)
    f->val = (atmosphere){0};

    return (field*)f;
}

// -- texture field

// reads a texture field
void textureFieldRead(const field* f, void* dst) {
    *(dataRef**)dst = ((textureField*)f)->ref;
}

// writes a transform field
void textureFieldWrite(field* f, const void* src) {
    ((textureField*)f)->ref = *(dataRef**)src;
}

// debug prints a texture field
void textureFieldPrint(const field* f) {
    dataRef* ref = ((textureField*)f)->ref;
    printf("%s (Texture): %s (%d refs)", f->name, ref->path, ref->refCount);
}

// frees a texture field
void textureFieldFree(field* f) {
    textureField* tf = (textureField*)f;
    if(tf->ref) textureFree(tf->ref->data);
}

VTABLE_FREE(texture);

field* textureNew(const char* name) {
    ALLOC_FIELD(texture)
    f->ref = NULL;

    return (field*)f;
}

// -- mesh field

// reads a mesh field
void meshFieldRead(const field* f, void* dst) {
    *(dataRef**)dst = ((meshField*)f)->ref;
}

// writes a transform field
void meshFieldWrite(field* f, const void* src) {
    ((meshField*)f)->ref = *(dataRef**)src;
}

// debug prints a mesh field
void meshFieldPrint(const field* f) {
    meshField* mf = (meshField*)f;
    dataRef* ref = mf->ref;
    printf("%s (Mesh): %s at submesh %d (%d refs)", f->name, ref->path, mf->submesh, ref->refCount);
}

// frees a mesh field
void meshFieldFree(field* f) {
    meshField* mf = (meshField*)f;
    if(mf->ref) meshFree(mf->ref->data);
}

VTABLE_FREE(mesh);

field* meshNew(const char* name) {
    ALLOC_FIELD(mesh)
    f->ref = NULL;

    return (field*)f;
}

// -- material field

material* materialBlockGet(materialBlock* block, int idx) {
    if(!block) return NULL;
    if(block->count == 0) return NULL;
    if(idx < 0) idx = 0;
    if((size_t)idx >= block->count) idx = block->count - 1;

    if(block->refs[idx])
        return (material*)block->refs[idx]->data;
    return NULL;
}

void materialBlockSet(materialBlock* block, int idx, dataRef* ref) {
    // allocate if empty
    if(block->refs == NULL) {
        block->refs = xmalloc(sizeof(dataRef*) * (idx + 1));
        block->count = idx + 1;
    }

    // reallocate if out of bounds 
    if((size_t)idx >= block->count) {
        block->refs = xrealloc(block->refs,
            sizeof(dataRef*) * (idx + 1)
        );
        block->count = idx + 1;
    }

    // set
    block->refs[idx] = ref;
}

void materialBlockAdd(materialBlock* block) {
    materialBlockSet(block, block->count, NULL);
}

void materialBlockRemove(materialBlock* block) {
    // not empty blocks
    if(block->count == 0) return;

    block->count--;
    
    // free last material
    if(block->refs[block->count])
        materialFree(block->refs[block->count]->data);

    // if free, free all
    if(block->count == 0) {
        free(block->refs);
        block->refs = NULL;
        return;
    }

    // otherwise reallocate
    block->refs = xrealloc(
        block->refs,
        block->count * sizeof(dataRef*)
    );
}

// reads a material field
void materialFieldRead(const field* f, void* dst) {
    *(materialBlock*)dst = ((materialField*)f)->block;
}

// writes a transform field
void materialFieldWrite(field* f, const void* src) {
    ((materialField*)f)->block = *(materialBlock*)src;
}

// debug prints a material field
void materialFieldPrint(const field* f) {
    materialBlock* block = &((materialField*)f)->block;
    printf("%s (Material): (%lu materials)", f->name, block->count);
}

// frees a material field
void materialFieldFree(field* f) {
    materialField* mf = (materialField*)f;
    materialBlock* block = &mf->block;
    
    for(size_t i = 0; i < block->count; i++) {
        if(block->refs[i]) materialFree(block->refs[i]->data);
    }

    free(block->refs);
}

VTABLE_FREE(material);

field* materialNew(const char* name) {
    ALLOC_FIELD(material)
    f->block.count = 0;

    return (field*)f;
}

// -- script field

// reads a script field
void scriptFieldRead(const field* f, void* dst) {
    *(dataRef**)dst = ((scriptField*)f)->ref;
}

// writes a shadewr field
void scriptFieldWrite(field* f, const void* src) {
    ((scriptField*)f)->ref = *(dataRef**)src;
}

// debug prints a script field
void scriptFieldPrint(const field* f) {
    dataRef* ref = ((scriptField*)f)->ref;
    printf("%s (Script): %s (%d refs)", f->name, ref->path, ref->refCount);
}

// frees a script field
void scriptFieldFree(field* f) {
    scriptField* sf = (scriptField*)f;
    if(sf->ref) scriptFree(sf->ref->data);
}

VTABLE_FREE(script);

field* scriptNew(const char* name) {
    ALLOC_FIELD(script)
    f->ref = NULL;

    return (field*)f;
}

// -- shader field

// reads a shader field
void shaderFieldRead(const field* f, void* dst) {
    *(dataRef**)dst = ((shaderField*)f)->ref;
}

// writes a shader field
void shaderFieldWrite(field* f, const void* src) {
    ((shaderField*)f)->ref = *(dataRef**)src;
}

// debug prints a shader field
void shaderFieldPrint(const field* f) {
    dataRef* ref = ((shaderField*)f)->ref;
    printf("%s (Shader): %s (%d refs)", f->name, ref->path, ref->refCount);
}

// frees a shader field
void shaderFieldFree(field* f) {
    shaderField* sf = (shaderField*)f;
    if(sf->ref) shaderFree(sf->ref->data);
}

VTABLE_FREE(shader);

field* shaderNew(const char* name) {
    ALLOC_FIELD(shader)
    f->ref = NULL;

    return (field*)f;
}

// -- rigid body field

// reads a rigid body field
void rigidBodyFieldRead(const field* f, void* dst) {
    *(rigidBody*)dst = ((rigidBodyField*)f)->val;
}

// writes a rigid body field
void rigidBodyFieldWrite(field* f, const void* src) {
    ((rigidBodyField*)f)->val = *(rigidBody*)src;
}

// debug prints a rigid body field
void rigidBodyFieldPrint(const field* f) {
    printf("%s (Rigid Body): mass: %f", f->name, ((rigidBodyField*)f)->val.mass);
}

VTABLE(rigidBody)

field* rigidBodyNew(const char* name) {
    ALLOC_FIELD(rigidBody)
    f->val = (rigidBody){0};
    f->val.mass = 10;
    
    return (field*)f;
}

// -- collider field

// reads a collider field
void colliderFieldRead(const field* f, void* dst) {
    *(collider*)dst = ((colliderField*)f)->val;
}

// writes a collider field
void colliderFieldWrite(field* f, const void* src) {
    ((colliderField*)f)->val = *(collider*)src;
}

// debug prints a collider field
void colliderFieldPrint(const field* f) {
    printf("%s (Collider): skin: %f", f->name, ((colliderField*)f)->val.skin);
}

VTABLE(collider)

field* colliderNew(const char* name) {
    ALLOC_FIELD(collider)
    f->val = (collider){0};
    f->val.skin = 0.01f;
    f->val.shape = COLLIDER_BOX;

    return (field*)f;
}

// -- entities

// entity map
mapEntry entityMap[0x1 << 16] = {0};

entity* entityFromId(uint32_t id) {
    uint16_t index = id & 0xFFFF;
    uint16_t generation = (id >> 16) & 0xFFFF;

    mapEntry entry = entityMap[index];
    if(entry.generation != generation) return NULL;
    if(!entry.ent) return NULL;

    return entry.ent;
}

void entityPrint(const entity* e) {
    printf("%s (Entity):\n", e->name);
    field* cur = e->root;
    while(cur) {
        printf("\t");
        fieldPrint(cur);
        printf("\n");

        cur = cur->next;
    }
}

// -- lifetime

entity* entityNew(const char* name) {
    if(*name == '\0') {
        eventLog(WARN, SCENE, "Can't create entity with no name");
        return NULL;
    }

    // allocate entity
    entity* e = xmalloc(sizeof(entity));

    // copy name
    strncpy(e->name, name, ENT_NAME_SIZ);
    e->name[ENT_NAME_SIZ - 1] = '\0';

    // setup fields
    e->root = NULL;
    e->fieldCount = 0;

    // setup hierarchy
    e->parent = e->child = e->peer = NULL;
    e->childCount = 0;

    // setup cache
    e->cache.valid = 0;

    // assign ID
    for(int i = 0; i < (0x1 << 16); i++) {
        if(entityMap[i].ent) continue;

        uint16_t generation = ++entityMap[i].generation;
        entityMap[i].ent = e;

        e->id = ((generation & 0xFFFF) << 16) | (i & 0xFFFF);
        break;
    }

    return e;
}

entity* generalEntityNew(const char* name) {
    entity* e = entityNew(name);
    if(!e) return NULL;

    // default fields
    fieldAppend(e, transformNew(REN_TRANSFORM_NAME));
    fieldAppend(e, meshNew(REN_MESH_NAME));
    fieldAppend(e, materialNew(REN_MATERIAL_NAME));
    fieldAppend(e, rigidBodyNew(PHS_RIGID_BODY_NAME));
    fieldAppend(e, colliderNew(PHS_COLLIDER_NAME));

    return e;
}

entity* renderableEntityNew(const char* name) {
    entity* e = entityNew(name);
    if(!e) return NULL;

    // default fields
    fieldAppend(e, transformNew(REN_TRANSFORM_NAME));
    fieldAppend(e, meshNew(REN_MESH_NAME));
    fieldAppend(e, materialNew(REN_MATERIAL_NAME));

    return e;
}

entity* physicalEntityNew(const char* name) {
    entity* e = entityNew(name);
    if(!e) return NULL;

    // default fields
    fieldAppend(e, transformNew(REN_TRANSFORM_NAME));
    fieldAppend(e, rigidBodyNew(PHS_RIGID_BODY_NAME));
    fieldAppend(e, colliderNew(PHS_COLLIDER_NAME));

    return e;
}

entity* sunEntityNew(const char* name) {
    entity* e = entityNew(name);
    if(!e) return NULL;

    // default transform 
    transformField* trans = (transformField*)transformNew(REN_TRANSFORM_NAME);
    trans->val.rotation = eulerToQuat((float3){-65.0f, 50.0f, 0.0f});
    fieldAppend(e, trans);

    // default atmosphere 
    atmosphereField* atmos = (atmosphereField*)atmosphereNew(REN_ATMOSPHERE_NAME);
    atmos->val.sun = (color){2.0f, 2.0f, 2.0f};
    atmos->val.ambient = (color){0.1f, 0.2f, 0.3f};
    atmos->val.background = (color){0.3f, 0.7f, 0.9f};
    fieldAppend(e, atmos);

    return e;
}

entity* cameraEntityNew(const char* name) {
    entity* e = entityNew(name);
    if(!e) return NULL;

    // default transform 
    transformField* trans = (transformField*)transformNew(REN_TRANSFORM_NAME);
    trans->val.position = (float3){0.0f, 0.0f, 2.0f};
    fieldAppend(e, trans);

    // default camera
    fieldAppend(e, cameraNew(REN_CAMERA_NAME));

    return e;
}

// helper to get material path from model
int materialPath(
    char *dst,
    size_t dstSize,
    const char *modelPath,
    const char *materialName
) {
    const char *prefix = "dat/model/";
    const char *relative = modelPath;

    if(strncmp(modelPath, prefix, strlen(prefix)) == 0)
        relative += strlen(prefix);

    int written = snprintf(
        dst,
        dstSize,
        "dat/material/%.*s/%s.mtl",
        (int)(strrchr(relative, '/') ? strrchr(relative, '/') - relative : 0),
        relative,
        materialName
    );

    return written >= 0 && (size_t)written < dstSize;
}

entity* objEntityImport(const char* path) {
    // import mesh
    dataRef* meshRef = meshImport(path);
    if(!meshRef) return NULL;

    mesh* msh = (mesh*)meshRef->data;

    // derive parent name from filename, get basename
    const char* name = strrchr(path, '/');
    name = name ? name + 1 : path;

    // copy into entity name 
    char parentName[ENT_NAME_SIZ];
    strncpy(parentName, name, sizeof(parentName));
    parentName[sizeof(parentName) - 1] = '\0';

    // remove extension
    char* ext = strrchr(parentName, '.');
    if(ext) *ext = '\0';

    // create parent
    entity* parent = entityNew(parentName);
    if(!parent) return NULL;

    // create an entity for every submesh
    for(size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        // create child
        entity* child = renderableEntityNew(
            *sm->name ? sm->name : "Submesh"
        );
        if(!child) {
            entityFree(parent);
            return NULL;
        }

        // assign mesh
        meshField* mf = (meshField*)fieldGet(child, REN_MESH_NAME);
        mf->ref = meshImport(path);
        mf->submesh = (int)i;

        // get material field 
        materialField* mat = (materialField*)fieldGet(
            child, REN_MATERIAL_NAME
        );

        // try to lookup material, otherwise use default
        for(size_t j = 0; j < sm->surfaceCount; j++) {
            // estimate material path
            meshSurface* srf = &sm->surfaces[j];
            char material_path[DAT_PATH_SIZ];

            int conv = materialPath(
                material_path, sizeof(material_path),
                path,
                srf->name
            );
            if(conv) eventLog(INFO, IO,
                "Trying to load material at %s", material_path); 

            // try to lookup material
            dataRef* ref = NULL;
            if(conv) ref = materialImport(material_path);
            if(!ref) ref = materialImport(DEF_MATERIAL);
            if(!ref) {
                entityFree(child);
                entityFree(parent);
                return NULL;
            }

            materialBlockSet(&mat->block, (int)j, ref);
        }

        // append child
        childAppend(parent, child);
    }

    return parent;
}

void entityChildrenFree(entity* e) {
    // get child
    entity* child = e->child;

    // go through children, clearing
    while(child) {
        entity* next = child->peer;
        entityFree(child);
        child = next;
    }

    // clear pointer
    e->child = 0;
}

void entityFree(entity* e) {
    if(!e) return;

    // free ID
    uint16_t index = e->id & 0xFFFF;
    entityMap[index].ent = NULL;

    // free children
    entityChildrenFree(e);

    // go through all fields, freeing
    field* cur = e->root;
    while(cur) {
        field* tmp = cur;
        cur = cur->next;

        // free entity
        if(tmp->vtable->free) tmp->vtable->free(tmp);
        free(tmp);
    }

    free(e);
}

// -- fields

void fieldAppend(entity* e, void* f) {
    if(!f) return;

    // free yourself if not valid
    if(fieldGet(e, ((field*)f)->name)) {
        eventLog(WARN, SCENE, "Field with same name already exists");
        free(f);
        return;
    }

    // get to last field
    field** cur = &e->root;
    while(*cur) cur = &(*cur)->next;

    // append
    ((field*)f)->next = NULL;
    *cur = f;
    e->fieldCount++;
}

void fieldRemove(entity* e, const char* name) {
    // go through all fields
    field** cur = &e->root;
    while(*cur) {
        // remove by name
        if(strcmp((*cur)->name, name) == 0) {
            field* tmp = *cur;
            *cur = (*cur)->next;

            // free field
            if(tmp->vtable->free) tmp->vtable->free(tmp);
            free(tmp);
            e->fieldCount--;

            return;
        }

        cur = &(*cur)->next;
    }
}

field* fieldGet(const entity* e, const char* name) {
    // go through all fields
    field* cur = e->root;
    while(cur) {
        // return by name
        if(strcmp(cur->name, name) == 0) return cur;

        cur = cur->next;
    }

    return NULL;
}

// -- hierarchy

// helper for child count propagation
void updateChildCount(entity* e, int delta) {
    while(e) {
        e->childCount += delta;
        e = e->parent;
    }
}

// appends a child to an entity
void childAppend(entity* e, entity* child) {
    if(!child) return;

    child->parent = e;
    child->peer = NULL;

    // update count
    updateChildCount(e, 1 + child->childCount);

    // simple on first child
    if(!e->child) {
        e->child = child;

        return;
    }

    // walk all children
    entity* temp = e->child;
    while(temp->peer) temp = temp->peer;

    // append child
    temp->peer = child;
}

// removes a child from an entity
void childRemove(entity* e, entity* child) {
    if(!child) return;

    // simple on first child
    if(e->child == child) {
        e->child = child->peer;
        child->parent = NULL;
        child->peer = NULL;

        // update count
        updateChildCount(e, -1 - child->childCount);

        return;
    }

    // walk all children
    entity* temp = e->child;
    while(temp->peer && temp->peer != child) temp = temp->peer;

    // remove only if found
    if(!temp || temp->peer != child) {
        eventLog(WARN, SCENE, "Can't remove child \"%s\" from entity \"%s\"",
            child->name,
            e->name
        );
        return;
    } 

    // actually remove
    temp->peer = child->peer;
    child->parent = NULL;
    child->peer = NULL;

    // update count
    updateChildCount(e, -1 - child->childCount);
}

// checks if node is descendant of (supposed) parent
int isDescendant(entity* e, entity* parent) {
    // walk up
    while(e) {
        if(parent == e) return 1;
        e = e->parent;
    }

    return 0;
}

void childMove(entity* e, entity* child) {
    if(e == child) return;

    // don't make cycles 
    if(isDescendant(e, child)) {
        eventLog(WARN, SCENE, "Moving child \"%s\" to entity \"%s\" would result in cycle",
            child->name,
            e->name
        );
        return;
    } 

    childRemove(child->parent, child);
    childAppend(e, child);
}

scene* ownerScene(entity* e) {
    if(!e) return NULL;

    // walk up
    while(e->parent) {
        e = e->parent;
    }

    // check for root
    if(strcmp(e->name, ROOT_NAME) != 0) return NULL;

    // is root
    return container_of(e, scene, root);            
}

mat4 worldPosition(entity* ent, int force) {
    if(!ent) return matEye4();
    
    // get transform
    field* transformF = fieldGet(ent, REN_TRANSFORM_NAME);
    if(!transformF) return matEye4();
    transform transform = ((transformField*)transformF)->val;

    // root is base case
    if(strcmp(ent->name, ROOT_NAME) == 0) {
        return matEye4();
    }

    // should recompute?
    if(force || !ent->cache.valid) {
        // get own and parent transform
        mat4 local = transformToMat4(transform);
        mat4 global = worldPosition(ent->parent, 0);

        // compose and cache
        ent->cache.transform = matMul4(global, local);
        ent->cache.valid = 1;
    }
    
    // return cache
    return ent->cache.transform;
}
