#include "data/data.h"           // dataRef, dataTable, dataImport
#include "argument/argument.h"   // command line arguments 
#include "data/shader/shader.h"  // shader, uniformSend, shaderTable
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "gizmo/gizmo.h"         // gizmosDraw, gizmoFree
#include "math/math.h"           // float3, mat4, quat, transform
#include "physics/collision/collision.h"
#include "render/render.h"       // renderScene, camera, atmosphere
#include "scene/scene.h"         // scene, sceneIter, sceneBirth
#include "spatial/spatial.h"     // aabb, spatialBvh, spatialIndex, dirt
#include "glad/glad.h"           // OpenGL loader & GL types
#include <stdlib.h>              // malloc, calloc, realloc, free, exit

// gizmo configuration
typedef struct {
	const char* name;
	int visible;
} gizmoConfig;

// gizmo array
#define GIZMO_ENTRY(name) { #name, 0 },
gizmoConfig gizmos[] = {
    GIZMO_LIST(GIZMO_ENTRY)
};
#undef GIZMO_ENTRY

// number of gizmos 
#define NUM_GIZMOS (sizeof(gizmos) / sizeof(gizmoConfig))

// context for gizmo rendering 
typedef struct {
    // substruct for OpenGL specific context
    struct {
        // VAO for cube gizmo 
        GLuint cubeVAO;

        // VBO for cube gizmo 
        GLuint cubeVBO;

        // EBO for cube gizmo
        GLuint cubeEBO;

        // gizmo shader 
        shader* shader;
    } gl;
} gizmoContext;

// global gizmo context
gizmoContext gizmoCtx = {0};

// parse gizmo configuration 
void gizmoConfigParse(void) {
	// get configuration argument
    if(!globalArgPresent("gizmo")) return;
    const char* config = globalArgString("gizmo");
    if(!config) return;

	// tokenize
    char* copy = strdup(config);
    if(!copy) return;
    char* token = strtok(copy, ",");

	// go through tokens
    while(token) {
        for(size_t i = 0; i < NUM_GIZMOS; i++) {
            if(strcmp(gizmos[i].name, token) == 0) {
				// enable gizmo
                gizmos[i].visible = 1;
                break;
            }
        }

        token = strtok(NULL, ",");
    }

    free(copy);
}

// initializes gizmo OpenGL data
static void gizmoNew() {
    static const float cubeVerts[] = {
        -1, -1, -1,
         1, -1, -1,
         1,  1, -1,
        -1,  1, -1,
        -1, -1,  1,
         1, -1,  1,
         1,  1,  1,
        -1,  1,  1
    };

    static const GLuint cubeEdges[] = {
        0, 1,  1, 2,  2, 3,  3, 0,
        4, 5,  5, 6,  6, 7,  7, 4,
        0, 4,  1, 5,  2, 6,  3, 7
    };

    // initialize basic cube VAO
    glGenVertexArrays(1, &gizmoCtx.gl.cubeVAO);
    GL_ERR("gizmo cube VAO generation");
    glBindVertexArray(gizmoCtx.gl.cubeVAO);
    GL_ERR("gizmo cube VAO binding");

    // initialize basic cube VBO
    glGenBuffers(1, &gizmoCtx.gl.cubeVBO);
    GL_ERR("gizmo cube VBO generation");
    glBindBuffer(GL_ARRAY_BUFFER, gizmoCtx.gl.cubeVBO);
    GL_ERR("gizmo cube VBO binding");
    glBufferData(
        GL_ARRAY_BUFFER,
        sizeof(cubeVerts),
        cubeVerts,
        GL_STATIC_DRAW
    );
    GL_ERR("gizmo cube VBO data");

    // initialize cube EBO
    glGenBuffers(1, &gizmoCtx.gl.cubeEBO);
    GL_ERR("gizmo cube EBO generation");
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gizmoCtx.gl.cubeEBO);
    GL_ERR("gizmo cube EBO binding");
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        sizeof(cubeEdges),
        cubeEdges,
        GL_STATIC_DRAW
    );
    GL_ERR("gizmo cube EBO data");

    // cube vertex attribute
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    GL_ERR("gizmo cube vertex attrib");
    glEnableVertexAttribArray(0);
    GL_ERR("gizmo cube vertex attrib enable");

    // import gizmo shader
    dataRef* shd = shaderImport(GIZMO_VERT_PATH, GIZMO_FRAG_PATH);
    if(!shd) {
        eventLog(FATAL, IO, "Couldn't load default gizmo shader");
        exit(1);
    }
    gizmoCtx.gl.shader = shd->data;

	// parse gizmos
	gizmoConfigParse();
}

// frees a gizmo context
void gizmoFree() {
    if(gizmoCtx.gl.shader) {
        // free VBOs, VAOs and EBOs
        glDeleteBuffers(1, &gizmoCtx.gl.cubeVBO);
        glDeleteBuffers(1, &gizmoCtx.gl.cubeEBO);
        glDeleteVertexArrays(1, &gizmoCtx.gl.cubeVAO);

        // free shader
        shaderFree(gizmoCtx.gl.shader);
    }
}

// draws a cube gizmo
void gizmoCube(
    mat4 view,
    mat4 proj,
    color col,
    float3 center,
    float3 extent
) {
    // get shader
    shader* shd = gizmoCtx.gl.shader;
    
    // setup program
    glUseProgram(shd->program);
    GL_ERR("gizmo program selection");

    // send transform matrices
    uniformSend(shd, VIEW,       &view.a);
    uniformSend(shd, PROJECTION, &proj.a);
    
    // send color 
    uniformSend(shd, ALBEDO_COLOR, &col.r);

    // create model matrix
    transform transform;
    transform.position = center;
    transform.rotation = quatIdent();
    transform.scale = extent;

    mat4 model = transformToMat4(transform);

    // send model matrix
    uniformSend(shd, MODEL, &model.a);

    // draw a test gizmo
    glBindVertexArray(gizmoCtx.gl.cubeVAO);
    GL_ERR("cube gizmo draw call VAO binding");
    glDrawElements(GL_LINES, 24, GL_UNSIGNED_INT, 0);
    GL_ERR("cube gixmo draw call issue");
}

// draws a manifold gizmo
void gizmoManifold(
	mat4 view,
	mat4 proj,
	color col,
	manifold* mfold	
) {
    // get shader
    shader* shd = gizmoCtx.gl.shader;
    
    // setup program
    glUseProgram(shd->program);
    GL_ERR("gizmo program selection");

    // send transform matrices
    uniformSend(shd, VIEW,       &view.a);
    uniformSend(shd, PROJECTION, &proj.a);
    
    // send color 
    uniformSend(shd, ALBEDO_COLOR, &col.r);

	// go through points
	for(size_t i = 0; i < mfold->count; i++) {
		// create model matrix
		transform transform;
		transform.position = mfold->contacts[i].point;
		transform.rotation = quatIdent();
		transform.scale = (float3){ 0.01f, 0.01f, 0.01f };

		mat4 model = transformToMat4(transform);

		// send model matrix
		uniformSend(shd, MODEL, &model.a);

		// draw a test gizmo
		glBindVertexArray(gizmoCtx.gl.cubeVAO);
		GL_ERR("cube gizmo draw call VAO binding");
		glDrawElements(GL_LINES, 24, GL_UNSIGNED_INT, 0);
		GL_ERR("cube gixmo draw call issue");

	}
}

// hook into main scene
extern scene* mainScene;

// gizmo a BVH
void gizmoBVH(
    mat4 view,
    mat4 proj,
    bvhNode* root,
    color internalCol,
    color leafCol
) {
    if(root) {
        // compute center / extent representation
        float3 center = aabbCenter(root->bounds);
        float3 extent = aabbExtent(root->bounds); 

        // color leaves differently
        color col = (root->left || root->right) ? internalCol : leafCol;

        // gizmo it
        gizmoCube(view, proj, col, center, extent);

        // descend
        gizmoBVH(view, proj, root->left, internalCol, leafCol);
        gizmoBVH(view, proj, root->right, internalCol, leafCol);
    }
}

// generated enum for gizmo indices
#define GIZMO_ENUM(name) GIZMO_##name,
typedef enum {
    GIZMO_LIST(GIZMO_ENUM)
} gizmoType;
#undef GIZMO_ENUM

void gizmosDraw(mat4 view, mat4 proj) {
    // create OpenGL objects if needed
    if(!gizmoCtx.gl.shader) gizmoNew();

    // draw debug gizmos
    if(gizmos[GIZMO_BVH_PHYSICS].visible)
        gizmoBVH(view, proj, mainScene->physics.index.bvh->root,
            COLOR_ORANGE, COLOR_LIME);

    if(gizmos[GIZMO_BVH_OPAQUE].visible)
        gizmoBVH(view, proj, mainScene->render.opaque.bvh->root,
            COLOR_TEAL, COLOR_RED);

    if(gizmos[GIZMO_BVH_TRANSPARENT].visible)
        gizmoBVH(view, proj, mainScene->render.transparent.bvh->root,
            COLOR_TEAL, COLOR_RED);

    if(gizmos[GIZMO_BVH_SCRIPTS].visible)
        gizmoBVH(view, proj, mainScene->script.index.bvh->root,
            COLOR_BROWN, COLOR_PINK);

    if(gizmos[GIZMO_CONTACT_MANIFOLDS].visible) {
        size_t i = 0;
        collisionState* coll = NULL;

        while((coll = collisionMapPoll(mainScene->physics.collisionMap, &i)))
            gizmoManifold(view, proj, COLOR_BLUE, &coll->manifold);
    }
}
