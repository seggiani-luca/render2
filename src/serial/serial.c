#include "arena/arena.h"            // arenaFree, arena, arenaNew, ...
#include "data/data.h"              // dataRef, DAT_PATH_SIZ
#include "data/material/material.h" // materialImport
#include "data/mesh/mesh.h"         // mesh, meshImport, meshSubmesh
#include "data/script/script.h"     // scriptImport
#include "data/shader/shader.h"     // shaderImport, shaderPathSplit
#include "data/texture/texture.h"   // textureImport
#include "exception/exception.h"    // xmalloc, eventLog, WARN, ...
#include "parse/parse.h"            // bufferSlurp
#include "scene/entity/entity.h"    // field, atmosphereField, cameraField
#include "scene/scene.h"            // scene, sceneReset
#include "spatial/spatial.h"
#include "serial/serial.h"          // JSON scene & entity serialization
#include "json/json.h"              // jsonElement, addJsonAtKey, getJs...
#include <stdio.h>                  // NULL, size_t, FILE, ...
#include <stdlib.h>                 // free
#include <string.h>                 // strcat, strncpy, strcmp
#include <sys/stat.h>               // mkdir
#include <errno.h>                  // errno

// helper to get parent directory from path
void getParent(const char* path, char* parent) {
    const char* last = strrchr(path, '/');

    if(!last) {
        *parent = '\0';
        return;
    }

    size_t len = last - path;
    memcpy(parent, path, len);
    parent[len] = '\0';
}

// -- allocation

// current deserialization arena
static arena* deserialArena = NULL;

// JSON allocator adapter
static void* deserialAllocator(size_t size) {
    if(!deserialArena) return NULL;
    return arenaAlloc(deserialArena, size);
}

// -- fields

jsonElement* intFieldSerialize(const field* f) {
    jsonElement* elem = newJsonNumber(xmalloc, ((intField*)f)->val);
    return elem;
}

void intFieldDeserialize(field* f, const jsonElement* elem) {
    ((intField*)f)->val = getJsonNumber(elem); 
}

jsonElement* floatFieldSerialize(const field* f) {
    jsonElement* elem = newJsonNumber(xmalloc, ((floatField*)f)->val);
    return elem;
}

void floatFieldDeserialize(field* f, const jsonElement* elem) {
    ((floatField*)f)->val = getJsonNumber(elem); 
}

jsonElement* stringFieldSerialize(const field* f) {
    jsonElement* elem = newJsonString(xmalloc, ((stringField*)f)->str);
    return elem;
}

void stringFieldDeserialize(field* f, const jsonElement* elem) {
    // get original string
    const char* src = getJsonString(elem);
    if(!src) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't deserialize string field, defaulting to \"nil\"");
        src = "nil";
    }

    // copy over
    stringField* sf = (stringField*)f;
    strncpy(sf->str, src, ENT_STR_SIZ);
    sf->str[ENT_STR_SIZ - 1] = '\0';
}

// serializes a vector
jsonElement* vectorSerialize(void* val, int n) {
    jsonElement* elem = newJsonArray(xmalloc);

    // add each component
    float* values = val;
    for(int i = 0; i < n; i++) {
        addJsonAtTail(elem, newJsonNumber(xmalloc, values[i]));
    }

    return elem;
}

// deserializes a vector
void vectorDeserialize(void* val, int n, const jsonElement* elem) {
    // get each component
    jsonElement* cur = getJsonHead(elem);
    float* values = val;
    for(int i = 0; i < n; i++) {
        values[i] = getJsonNumber(cur);
        
        cur = getJsonNext(cur);
    }
}

// macro for vector field serialization / deserialization
#define VEC_SERIAL_IMPL(n)                                               \
    jsonElement* float##n##FieldSerialize(const field* f) {              \
        return vectorSerialize(&((float##n##Field*)f)->val, n);          \
    }                                                                    \
    void float##n##FieldDeserialize(field* f, const jsonElement* elem) { \
        vectorDeserialize(&((float##n##Field*)f)->val, n, elem);         \
    }

// 2D vector field serialization / deserialization
VEC_SERIAL_IMPL(2)

// 3D vector field serialization / deserialization
VEC_SERIAL_IMPL(3)

// 4D vector field serialization / deserialization
VEC_SERIAL_IMPL(4)

// serializes a matrix
jsonElement* matrixSerialize(void* val, int n) {
    jsonElement* elem = newJsonArray(xmalloc);
    float* values = val;

    // add each row
    for(int r = 0; r < n; r++) {
        jsonElement* row = newJsonArray(xmalloc);

        for(int c = 0; c < n; c++) {
            addJsonAtTail(row, newJsonNumber(
                xmalloc, values[r + c * n]
            ));
        }

        addJsonAtTail(elem, row);
    }

    return elem;
}

// deserializes a matrix
void matrixDeserialize(void* val, int n, const jsonElement* elem) {
    float* values = val;

    // get each entry
    const jsonElement* cur = getJsonHead(elem);

    for(int r = 0; r < n; r++) {
        const jsonElement* ent = getJsonHead(cur);

        for(int c = 0; c < n; c++) {
            values[r + c * n] = getJsonNumber(ent);
            ent = getJsonNext(ent);
        }

        cur = getJsonNext(cur);
    }
}

// macro for matrix field serialization / deserialization
#define MAT_SERIAL_IMPL(n)                                              \
    jsonElement* mat##n##FieldSerialize(const field* f) {               \
        return matrixSerialize(&((mat##n##Field*)f)->val, n);           \
    }                                                                   \
    void mat##n##FieldDeserialize(field* f, const jsonElement* elem) { \
        matrixDeserialize(&((mat##n##Field*)f)->val, n, elem);          \
    }

// 2D matrix field serialization / deserialization
MAT_SERIAL_IMPL(2)

// 3D matrix field serialization / deserialization
MAT_SERIAL_IMPL(3)

// 4D matrix field serialization / deserialization
MAT_SERIAL_IMPL(4)

jsonElement* quatFieldSerialize(const field* f) {
    return float4FieldSerialize(f);
}

void quatFieldDeserialize(field* f, const jsonElement* elem) {
    float4FieldDeserialize(f, elem);
}

jsonElement* transformFieldSerialize(const field* f) {
    transformField* tf = (transformField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add position
    addJsonAtKey(elem, vectorSerialize(
        &tf->val.position, 3
    ), "position");
    
    // add rotation
    addJsonAtKey(elem, vectorSerialize(
        &tf->val.rotation, 4
    ), "rotation");

    // add scale 
    addJsonAtKey(elem, vectorSerialize(
        &tf->val.scale, 3
    ), "scale");

    return elem;
}

void transformFieldDeserialize(field* f, const jsonElement* elem) {
    transformField* tf = (transformField*)f;

    // get position
    vectorDeserialize(&tf->val.position, 3, getJsonAtKey(
        elem, "position")
    );

    // get rotation 
    vectorDeserialize(&tf->val.rotation, 4, getJsonAtKey(
        elem, "rotation")
    );
    
    // get scale 
    vectorDeserialize(&tf->val.scale, 3, getJsonAtKey(
        elem, "scale")
    );
}

jsonElement* cameraFieldSerialize(const field* f) {
    const cameraField* cf = (const cameraField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add properties
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.focalLength
    ), "focalLength");

    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.iso
    ), "iso");

    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.shutterSpeed
    ), "shutterSpeed");

    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.aperture
    ), "aperture");

    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.nearPlane
    ), "nearPlane");

    addJsonAtKey(elem, newJsonNumber(
        xmalloc, cf->val.farPlane
    ), "farPlane");

    return elem;
}

void cameraFieldDeserialize(field* f, const jsonElement* elem) {
    cameraField* cf = (cameraField*)f;

    // get properties
    cf->val.focalLength = getJsonNumber(getJsonAtKey(
        elem, "focalLength")
    );

    cf->val.iso = getJsonNumber(getJsonAtKey(
        elem, "iso")
    );

    cf->val.shutterSpeed = getJsonNumber(getJsonAtKey(
        elem, "shutterSpeed")
    );

    cf->val.aperture = getJsonNumber(getJsonAtKey(
        elem, "aperture")
    );

    cf->val.nearPlane = getJsonNumber(getJsonAtKey(
        elem, "nearPlane")
    );

    cf->val.farPlane = getJsonNumber(getJsonAtKey(
        elem, "farPlane")
    );
}

jsonElement* atmosphereFieldSerialize(const field* f) {
    atmosphereField* af = (atmosphereField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add properties
    addJsonAtKey(elem, vectorSerialize(
        &af->val.ambient, 3
    ), "ambient");
    addJsonAtKey(elem, vectorSerialize(
        &af->val.sun, 3
    ), "sun");
    addJsonAtKey(elem, vectorSerialize(
        &af->val.background, 3
    ), "background");
    addJsonAtKey(elem, vectorSerialize(
        &af->val.fogColor, 3
    ), "fogColor");
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, af->val.fogDensity
    ), "fogDensity");

    // add cubemap
    dataRef* cubemapRef = af->val.ambientMap;
    if(cubemapRef) addJsonAtKey(elem, newJsonString(
        xmalloc, af->val.ambientMap->path   
    ), "cubemap");

    // add skybox 
    dataRef* skyboxRef = af->val.backgroundMap;
    if(skyboxRef) addJsonAtKey(elem, newJsonString(
        xmalloc, af->val.backgroundMap->path    
    ), "skybox");

    return elem;
}

void atmosphereFieldDeserialize(field* f, const jsonElement* elem) {
    atmosphereField* af = (atmosphereField*)f;

    // get properties 
    vectorDeserialize(&af->val.ambient, 3, getJsonAtKey(
        elem, "ambient")
    );

    // cubemap 
    const char* cubemapPath = getJsonString(getJsonAtKey(elem, "cubemap"));
    if(!cubemapPath) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get cubemap path");
    } else {
        af->val.ambientMap = textureImport(cubemapPath);
        if(!af->val.ambientMap) eventLog(WARN, IO, "Couldn't load cubemap");
    }

    // more properties
    vectorDeserialize(&af->val.sun, 3, getJsonAtKey(
        elem, "sun")
    );
    vectorDeserialize(&af->val.background, 3, getJsonAtKey(
        elem, "background")
    );
    vectorDeserialize(&af->val.fogColor, 3, getJsonAtKey(
        elem, "fogColor")
    );

    af->val.fogDensity = getJsonNumber(getJsonAtKey(
        elem, "fogDensity")
    );

    // skybox
    const char* skyboxPath = getJsonString(getJsonAtKey(elem, "skybox"));
    if(!skyboxPath) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get skybox path");
    } else {
        af->val.backgroundMap = textureImport(skyboxPath);
        if(!af->val.backgroundMap) eventLog(WARN, IO, "Couldn't load skybox");
    }
}

jsonElement* textureFieldSerialize(const field* f) {
    textureField* tf = (textureField*)f;

    // add path
    dataRef* ref = tf->ref;
    if(ref) return newJsonString(xmalloc, ref->path);
    else return newJsonNull(xmalloc);
}

void textureFieldDeserialize(field* f, const jsonElement* elem) {
    textureField* tf = (textureField*)f;

    // import data
    const char* path = getJsonString(elem);
    if(!path) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get texture path");
    } else {
        tf->ref = textureImport(path);
        if(!tf->ref) eventLog(WARN, IO, "Couldn't load texture");
    }
}

jsonElement* meshFieldSerialize(const field* f) {
    meshField* mf = (meshField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add path
    dataRef* ref = mf->ref;
    addJsonAtKey(elem, ref ? newJsonString(xmalloc, ref->path)
            : newJsonNull(xmalloc), "mesh");

    // submesh index
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, mf->submesh
    ), "submesh");

    // additional useful info: slugs to point to needed materials
    mesh* msh = ((mesh*)mf->ref->data);
    if(!msh) return NULL;

    meshSubmesh* smsh = meshSubmeshGet(msh, mf->submesh);
    if(!smsh) return NULL;

    jsonElement* mats = newJsonArray(xmalloc);
    for(size_t i = 0; i < smsh->surfaceCount; i++) {
        addJsonAtTail(mats, newJsonString(xmalloc, 
            smsh->surfaces[i].name
        ));
    }
    addJsonAtKey(elem, mats, "slugs");

    return elem;
}

void meshFieldDeserialize(field* f, const jsonElement* elem) {
    meshField* mf = (meshField*)f;

    // import data 
    jsonElement* pathElem = getJsonAtKey(elem, "mesh");
    const char* path = getJsonString(pathElem);
    if(!path) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get mesh path");
    } else {
        mf->ref = meshImport(path);
        if(!mf->ref) eventLog(WARN, IO, "Couldn't load mesh");
    }

    mf->submesh = getJsonNumber(
        getJsonAtKey(elem, "submesh")
    );
}

jsonElement* materialFieldSerialize(const field* f) {
    materialField* mf = (materialField*)f;
    jsonElement* elem = newJsonArray(xmalloc);
    
    // get block
    materialBlock* block = &mf->block;

    // serialize block
    for(size_t i = 0; i < block->count; i++) {
        dataRef* ref = block->refs[i];

        addJsonAtTail(elem, ref ? newJsonString(xmalloc, block->refs[i]->path)
                : newJsonNull(xmalloc)
        );
    }

    return elem;
}

void materialFieldDeserialize(field* f, const  jsonElement* elem) {
    materialField* mf = (materialField*)f;
    
    // get block
    materialBlock* block = &mf->block;

    // deserialize block
    jsonElement* curRef = getJsonHead(elem);
    size_t count = 0;
    while(curRef) {
        const char* path = getJsonString(curRef);
        dataRef* ref = materialImport(path);
        if(!ref) {
            eventLog(WARN, IO, "Couldn't load material at index %lu", count);
        } else {
            materialBlockSet(block, count, ref);
        }

        curRef = getJsonNext(curRef);
        count++;
    }
}

jsonElement* scriptFieldSerialize(const field* f) {
    scriptField* sf = (scriptField*)f;

    // add path
    dataRef* ref = sf->ref;
    if(ref) return newJsonString(xmalloc, ref->path);
    else return newJsonNull(xmalloc);
}

void scriptFieldDeserialize(field* f, const  jsonElement* elem) {
    scriptField* sf = (scriptField*)f;

    // import data 
    const char* path = getJsonString(elem);
    if(!path) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get script path");
    } else {
        sf->ref = scriptImport(path);
        if(!sf->ref) eventLog(WARN, IO, "Couldn't load script");
    }
}

jsonElement* shaderFieldSerialize(const field* f) {
    shaderField* sf = (shaderField*)f;

    // add path
    dataRef* ref = sf->ref;
    if(ref) return newJsonString(xmalloc, ref->path);
    else return newJsonNull(xmalloc);
}

void shaderFieldDeserialize(field* f, const  jsonElement* elem) {
    shaderField* sf = (shaderField*)f;

    // get path
    const char* jsonPath = getJsonString(elem);
    if(!jsonPath) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Couldn't get shader path");

        return;
    }
    
    // use temporary buffer
    char path[DAT_PATH_SIZ];
    strncpy(path, jsonPath, DAT_PATH_SIZ);
    path[DAT_PATH_SIZ - 1] = '\0';
    
    // split path
    char* vert;
    char* frag;
    shaderPathSplit(path, &vert, &frag);

    // import shader 
    sf->ref = shaderImport(vert, frag);
    if(!sf->ref) eventLog(WARN, IO, "Couldn't load shader");
}

jsonElement* rigidBodyFieldSerialize(const field* f) {
    const rigidBodyField* rbf = (const rigidBodyField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add properties
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, rbf->val.mass
    ), "mass");
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, rbf->val.class
    ), "class");

    return elem;
}

void rigidBodyFieldDeserialize(field* f, const jsonElement* elem) {
    rigidBodyField* rbf = (rigidBodyField*)f;

    // get properties
    rbf->val.mass = getJsonNumber(getJsonAtKey(
        elem, "mass")
    );
    rbf->val.class = getJsonNumber(getJsonAtKey(
        elem, "class")
    );
}

jsonElement* colliderFieldSerialize(const field* f) {
    const colliderField* colf = (const colliderField*)f;
    jsonElement* elem = newJsonObject(xmalloc);

    // add properties
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, colf->val.shape
    ), "shape");
    
    addJsonAtKey(elem, newJsonNumber(
        xmalloc, colf->val.skin
    ), "skin");

    return elem;
}

void colliderFieldDeserialize(field* f, const jsonElement* elem) {
    colliderField* colf = (colliderField*)f;

    // get properties
    colf->val.shape = getJsonNumber(getJsonAtKey(
        elem, "shape")
    );
    
    colf->val.skin = getJsonNumber(getJsonAtKey(
        elem, "skin")
    );
}

// maps a field to its tag
const char* getFieldTag(const field* fld) {
    // go through table
    for(size_t i = 0; i < FIELD_CTOR_TABLE_SIZ; i++) {
        ctorTableElement* cur = &fieldCtorTable[i];
        if(cur->vtable == fld->vtable) return cur->tag;
    }

    return NULL;
}

// maps a field tag to its vtable, returning the constructor
const fieldVtable* getFieldVtable(const char* tag, fieldCtor* ctor) {
    // go through table
    for(size_t i = 0; i < FIELD_CTOR_TABLE_SIZ; i++) {
        ctorTableElement* cur = &fieldCtorTable[i];
        if(strcmp(cur->tag, tag) == 0) {
            *ctor = cur->ctor;
            return cur->vtable;
        }
    }

    return NULL;
}

// serializes a field into a JSON element 
jsonElement* serializeField(const field* fld) {
    // build field object
    jsonElement* obj = newJsonObject(xmalloc);
    addJsonAtKey(obj, newJsonString(
        xmalloc, fld->name  
    ), "name");
    addJsonAtKey(obj, newJsonString(
        xmalloc, getFieldTag(fld)
    ), "type");

    // serialize field payload
    addJsonAtKey(obj, fld->vtable->serialize(
        fld 
    ), "value");

    // return JSON
    return obj;
}

// deserializes a field from a JSON element 
field* deserializeField(jsonElement* elem) {
    // get type
    const char* type = getJsonString(getJsonAtKey(elem, "type"));
    if(!type) {
        eventLog(WARN, JSON, jsonError());
        eventLog(ERROR, SERIAL, "Unknown field type");
        return NULL;
    }

    // get constructor and vtable
    fieldCtor ctor = NULL;
    getFieldVtable(type, &ctor);
    if(!ctor) {
        eventLog(ERROR, SERIAL, "Unknown field type \"%s\"", type);
        return NULL;
    }

    // parse field object
    const char* name = getJsonString(getJsonAtKey(elem, "name"));
    if(!name) {
        eventLog(WARN, JSON, jsonError());
        eventLog(ERROR, SERIAL, "Unknown field name");
        return NULL;
    }
    
    // construct field
    field* fld = ctor(name);
    if(!fld) {
        eventLog(ERROR, SERIAL, "Couldn't construct field \"%s\"", name);
        return NULL;
    }

    // deserialize field payload
    fld->vtable->deserialize(fld, getJsonAtKey(elem, "value"));

    // return field
    return fld;
}

// -- entities

// serializes an entity into a JSON element
jsonElement* serializeEntity(const entity* ent) {
    // build entity object
    jsonElement* obj = newJsonObject(xmalloc);
    addJsonAtKey(obj, newJsonString(
        xmalloc, ent->name  
    ), "name");

    // serialize each field
    jsonElement* fields = newJsonArray(xmalloc);
    addJsonAtKey(obj, fields, "fields");
    field* curField = ent->root;
    while(curField) {
        addJsonAtTail(fields, serializeField(
            curField
        ));

        curField = curField->next;
    }
    
    // serialize each child
    jsonElement* children = newJsonArray(xmalloc);
    addJsonAtKey(obj, children, "children");
    entity* curChild = ent->child;
    while(curChild) {
        addJsonAtTail(children, serializeEntity(
            curChild        
        ));

        curChild = curChild->peer;
    }

    // return JSON 
    return obj;
}

// deserializes an entity from a JSON element 
entity* deserializeEntity(jsonElement* elem) {
    // parse entity object
    const char* name = getJsonString(getJsonAtKey(elem, "name"));
    if(!name) {
        eventLog(WARN, JSON, jsonError());
        eventLog(WARN, SERIAL, "Unknown entity name, defaulting to \"Entity\"");
        name = "Entity";
    }
    entity* ent = entityNew(name);

    // call deserializeField for each field
    jsonElement* curField = getJsonHead(getJsonAtKey(elem, "fields"));
    while(curField) {
        field* fld = deserializeField(curField);
        if(fld) fieldAppend(ent, fld);

        curField = getJsonNext(curField);
    }
    
    // call deserializeEntity for each child
    jsonElement* curChild = getJsonHead(getJsonAtKey(elem, "children"));
    while(curChild) {
        entity* child = deserializeEntity(curChild);
        if(child) childAppend(ent, child);

        curChild = getJsonNext(curChild);
    }
    
    // return entity
    return ent;
}

void entityFileSerialize(const entity* ent, const char* path) { 
    // serialize entity to JSON
    jsonElement* obj = serializeEntity(ent);

	// create parent
	char parent[DAT_PATH_SIZ];
	getParent(path, parent);
	if(mkdir(parent, 0755) != 0 && errno != EEXIST) {
        eventLog(ERROR, IO, "Couldn't create parent directory at \"%s\"", parent);
        freeJsonObject(free, obj);
		return;
	}
    
	// open file
    FILE* file = fopen(path, "wb");
    if(!file) {
        eventLog(ERROR, IO, "Couldn't open entity file at \"%s\"", path);
        freeJsonObject(free, obj);
        return;
    }

    // write JSON to file
    serializeJsonObject(file, obj);

    // cleanup
    fclose(file);
    freeJsonObject(free, obj);
}

entity* entityFileDeserialize(const char* path) {
    INIT_JUMPS;

    // open file
    FILE *f = fopen(path, "rb");
    if(!f) {
        eventLog(ERROR, IO, "Couldn't open entity file at \"%s\"", path);
        return NULL;
    }
    
    // get file buffer
    char* buf = bufferSlurp(f);
    fclose(f);
    
    // initialize arena
    arena a = arenaNew();
    deserialArena = &a;

    // parse JSON from file
    char* ptr = buf;
    jsonElement* obj = NULL;
    
    obj = deserializeJsonObject(deserialAllocator, &ptr);
    
    // clear allocator context
    deserialArena = NULL;
    
    if(!obj) {
        eventLog(WARN, JSON, jsonError());
        eventLog(ERROR, JSON, "Couldn't parse JSON for entity at \"%s\"", path);
        arenaFree(&a);
        free(buf);

        return NULL;
    }

    // deserialize entity from JSON
    entity* ent = deserializeEntity(obj);

    // cleanup
    arenaFree(&a);
    free(buf);

    return ent;
}

// -- scenes

// serializes a scene into a JSON element
jsonElement* serializeScene(const scene* scn) {
    // build scene object
    jsonElement* obj = newJsonObject(xmalloc);
    addJsonAtKey(obj, newJsonString(
        xmalloc, scn->name
    ), "name");
    
    // add all root entities
    jsonElement* root = newJsonArray(xmalloc);
    entity* cur = scn->root.child;
    while(cur) {
        addJsonAtTail(root, serializeEntity(cur));

        cur = cur->peer;
    }
    addJsonAtKey(obj, root, "root");

    return obj;
}

// deserializes a scene from a JSON element 
void deserializeScene(scene* scn, const jsonElement* elem) {
    // rewind render scene and set as dirty
    sceneReset(scn);

    // synchronously remove all existing entities
    entityChildrenFree(&scn->root);

    // parse scene object
    const char* name = getJsonString(getJsonAtKey(elem, "name"));
    if(!name) {
        eventLog(WARN, SERIAL, "Unknown scene name, defaulting to \"Scene\"");
        name = "Scene";
    }

    // copy over
    strncpy(scn->name, name, ENT_NAME_SIZ);
    scn->name[ENT_NAME_SIZ - 1] = '\0';

    // rebuild root
    jsonElement* cur = getJsonHead(getJsonAtKey(elem, "root"));
    while(cur) {
        childAppend(&scn->root, deserializeEntity(cur));

        cur = getJsonNext(cur);
    }
}

void sceneFileSerialize(const scene* scn, const char* path) {
    // serialize scene to JSON
    jsonElement* obj = serializeScene(scn);

	// create parent
	char parent[DAT_PATH_SIZ];
	getParent(path, parent);
	if(mkdir(parent, 0755) != 0 && errno != EEXIST) {
        eventLog(ERROR, IO, "Couldn't create parent directory at \"%s\"", parent);
        freeJsonObject(free, obj);
		return;
	}
    
	// open file
    FILE* file = fopen(path, "wb");
    if(!file) {
        eventLog(ERROR, IO, "Couldn't open scene file at \"%s\"", path);
        freeJsonObject(free, obj);
        return;
    }

    // write JSON to file
    serializeJsonObject(file, obj);

    // cleanup
    fclose(file);
    freeJsonObject(free, obj);
}

void sceneFileDeserialize(scene* scn, const char* path) {
    INIT_JUMPS;

    // open file
    FILE *f = fopen(path, "rb");
    if(!f) {
        eventLog(ERROR, IO, "Couldn't open scene file at \"%s\"", path);
        return;
    } 
    
    // get file buffer
    char* buf = bufferSlurp(f);
    fclose(f);

    // initialize arena
    arena a = arenaNew();
    deserialArena = &a;

    // parse JSON from file
    char* ptr = buf;
    jsonElement* obj = NULL;
        
    obj = deserializeJsonObject(deserialAllocator, &ptr);
    
    // clear allocator context
    deserialArena = NULL;
    
    if(!obj) {
        eventLog(WARN, JSON, jsonError());
        eventLog(ERROR, JSON, "Couldn't parse JSON for scene at \"%s\"", path);
        arenaFree(&a);
        free(buf);

        return;
    }

    if(!obj) return;

    // deserialize scene from JSON
    deserializeScene(scn, obj);

    // cleanup
    arenaFree(&a);
    free(buf);

}

const char* entityPathGet(const char* name) {
    // static path string
    static char path[DAT_PATH_SIZ];
    path[0] = '\0';

    // build path name
    strcat(path, ENTITY_DIR);
    strcat(path, "/");
    strcat(path, name);
    strcat(path, "/");
    strcat(path, name);
    strcat(path, ENTITY_EXT);

    // remove silly spaces
    for(int i = 0; i < DAT_PATH_SIZ; i++) {
        if(path[i] == ' ') path[i] = '_';
    }

    return path;
}

const char* scenePathGet(const char* name) {
    // static path string
    static char path[DAT_PATH_SIZ];
    path[0] = '\0';

    // build path name
    strcat(path, SCENE_DIR);
    strcat(path, "/");
    strcat(path, name);
    strcat(path, "/");
    strcat(path, name);
    strcat(path, SCENE_EXT);

    // remove silly spaces
    for(int i = 0; i < DAT_PATH_SIZ; i++) {
        if(path[i] == ' ') path[i] = '_';
    }

    return path;
}
