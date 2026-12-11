#include "render.h"
#include "../scene/scene.h"
#include "../time/time.h"
#include "../exception/exception.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// -- rendering

// context for scene rendering 
typedef struct {
	// scene
	scene* scn;

	// substruct for OpenGL specific context
	struct {
		// VAO for sky cube 
		GLuint skyVAO;

		// VBO for basic cube 
		GLuint skyVBO;

		// skybox shader 
		shader* skyShader;

		// shadow map
		GLuint shadowMap;

		// shadow FBO
		GLuint shadowFBO;
		
		// shadow shader 
		shader* shadowShader;
	} gl;
} renderingContext;

// initializes render OpenGL data
static void newRender(renderingContext* ctx) {
	static const float cubeTris[] = {
		// back
		-1.0f,  1.0f, -1.0f,
		-1.0f, -1.0f, -1.0f,
		 1.0f, -1.0f, -1.0f,
		 1.0f, -1.0f, -1.0f,
		 1.0f,  1.0f, -1.0f,
		-1.0f,  1.0f, -1.0f,

		// front
		-1.0f, -1.0f,  1.0f,
		-1.0f,  1.0f,  1.0f,
		 1.0f,  1.0f,  1.0f,
		 1.0f,  1.0f,  1.0f,
		 1.0f, -1.0f,  1.0f,
		-1.0f, -1.0f,  1.0f,

		// left
		-1.0f,  1.0f,  1.0f,
		-1.0f,  1.0f, -1.0f,
		-1.0f, -1.0f, -1.0f,
		-1.0f, -1.0f, -1.0f,
		-1.0f, -1.0f,  1.0f,
		-1.0f,  1.0f,  1.0f,

		// right
		 1.0f,  1.0f, -1.0f,
		 1.0f,  1.0f,  1.0f,
		 1.0f, -1.0f,  1.0f,
		 1.0f, -1.0f,  1.0f,
		 1.0f, -1.0f, -1.0f,
		 1.0f,  1.0f, -1.0f,

		// bottom
		-1.0f, -1.0f, -1.0f,
		 1.0f, -1.0f, -1.0f,
		 1.0f, -1.0f,  1.0f,
		 1.0f, -1.0f,  1.0f,
		-1.0f, -1.0f,  1.0f,
		-1.0f, -1.0f, -1.0f,

		// top
		-1.0f,  1.0f,  1.0f,
		 1.0f,  1.0f,  1.0f,
		 1.0f,  1.0f, -1.0f,
		 1.0f,  1.0f, -1.0f,
		-1.0f,  1.0f, -1.0f,
		-1.0f,  1.0f,  1.0f
	};

	// initialize basic cube VAO
	glGenVertexArrays(1, &ctx->gl.skyVAO);
	GL_ERR("skybox VAO generation");
	glBindVertexArray(ctx->gl.skyVAO);
	GL_ERR("skybox VAO binding");

	// initialize basic cube VBO
	glGenBuffers(1, &ctx->gl.skyVBO);
	GL_ERR("skybox VBO generation");
	glBindBuffer(GL_ARRAY_BUFFER, ctx->gl.skyVBO);
	GL_ERR("skybox VBO binding");

	glBufferData(GL_ARRAY_BUFFER, sizeof(cubeTris), cubeTris, GL_STATIC_DRAW);
	GL_ERR("skybox VBO data");

	// cube vertex attribute
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
	GL_ERR("skybox vertex attrib");
	glEnableVertexAttribArray(0);
	GL_ERR("skybox vertex attrib enable");

	// import skybox shader
	dataRef* shd = shaderImport(SKY_VERT_PATH, SKY_FRAG_PATH);
	if(!shd) {
		logEvent(FATAL, IO, "Couldn't load default sky shader");
		exit(1);
	}
	ctx->gl.skyShader = shd->data;

	// initialize shadow map
	glGenTextures(1, &ctx->gl.shadowMap);
	GL_ERR("shadow map generation");
	glBindTexture(GL_TEXTURE_2D, ctx->gl.shadowMap);
	GL_ERR("shadow map binding");

	glTexImage2D(
		GL_TEXTURE_2D,
		0,
		GL_DEPTH_COMPONENT24,
		SHADOW_MAP_RESOLUTION,
		SHADOW_MAP_RESOLUTION,
		0,
		GL_DEPTH_COMPONENT,
		GL_FLOAT,
		NULL
	);
	GL_ERR("shadow map generation");

	// use hardware PCF sampling
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    GL_ERR("shadow map filter");

	float border[] = { 1.0f, 1.0f, 1.0f, 1.0f };
	glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    GL_ERR("shadow map border");

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    GL_ERR("shadow map comparison");

	// initialize shadow FBO
	glGenFramebuffers(1, &ctx->gl.shadowFBO);
	GL_ERR("shadow FBO generation");
	glBindFramebuffer(GL_FRAMEBUFFER, ctx->gl.shadowFBO);
	GL_ERR("shadow FBO binding")

	glFramebufferTexture2D(
		GL_FRAMEBUFFER,
		GL_DEPTH_ATTACHMENT,
		GL_TEXTURE_2D,
		ctx->gl.shadowMap,
		0
	);
	GL_ERR("shadow FBO generation");

	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	GL_ERR("shadow FBO attachment")

	// unbind
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	// import shadow shader
	shd = shaderImport(SHADOW_VERT_PATH, SHADOW_FRAG_PATH);
	if(!shd) {
		logEvent(FATAL, IO, "Couldn't load default shadow shader");
		exit(1);
	}
	ctx->gl.shadowShader = shd->data;
}

// renders the skybox
static void doRenderSkybox(
	renderingContext* ctx,
	atmosphere* atmInfo,
	mat4 view,
	mat4 proj,
	float exposure
) {
	// get shader
	shader* shd = ctx->gl.skyShader;

	// extract translation from view matrix
	view.d = 0.0f;
	view.h = 0.0f;
	view.l = 0.0f;

	// setup program
	glUseProgram(shd->program);
	GL_ERR("sky program selection");

	// reset texture unit allocator for this draw
	resetTexUnit();

	// send transform matrices
	sendUniform(shd, VIEW,       &view.a);
	sendUniform(shd, PROJECTION, &proj.a);
	
	// send exposure
	sendUniform(shd, EXPOSURE, &exposure);

	// send cubemap
	sendUniform(shd, AMBIENT_COLOR, &atmInfo->background.r);
	sendUniform(shd, AMBIENT_MAP,   atmInfo->backgroundMap ? atmInfo->backgroundMap->data : NULL);

	// setup VAO
	glBindVertexArray(ctx->gl.skyVAO);
	GL_ERR("sky draw call VAO binding");

	// issue draw call
	glDisable(GL_CULL_FACE);
	glDrawArrays(GL_TRIANGLES, 0, 36);
	glEnable(GL_CULL_FACE);
	GL_ERR("sky draw call issue");
}

// renders the shadow mapper 
static void doRenderShadows(
	renderScene* rnd,
	renderingContext* ctx,
	mat4 light
) {
	// only the opaque queue for now
	renderEntity* cur = rnd->opaque;
	while(cur) {
		// get shader
		shader* shd = ctx->gl.shadowShader;

		// setup program
		glUseProgram(shd->program);
		GL_ERR("shadow program selection");

		// send transform matrices
		sendUniform(shd, MODEL, &cur->transform);
		sendUniform(shd, LIGHT, &light);
	
		// send albedo (for alpha clipping)
		sendUniform(shd, ALBEDO_MAP, cur->material->albedoMap);

		// setup VAO
		glBindVertexArray(cur->mesh->vao);
		GL_ERR("shadow draw call VAO binding");
		
		// issue draw call
		glDrawArrays(GL_TRIANGLES, 0, cur->mesh->vertCount);
		GL_ERR("shadow draw call issue");

		cur = cur->next;
	}
}

// actually renders a surface using the given material
static void doRenderSurface(
	meshSurface* surface,
	material* mat,
	mat4 model,
	mat4 camTrans,
	atmosphere* atmInfo,
	mat4 atmTrans,
	mat4 view,
	mat4 proj,
	float exposure,
	mat4 light,
	GLuint shadowMap
) {
	// get shader
	shader* shd = mat->shader;
	
	// setup program
	glUseProgram(shd->program);
	GL_ERR("program selection");
	
	// reset texture unit allocator for this draw
	resetTexUnit();
	
	// send transform matrices
	sendUniform(shd, MODEL,      &model.a);
	sendUniform(shd, VIEW,       &view.a);
	sendUniform(shd, PROJECTION, &proj.a);
	sendUniform(shd, LIGHT, &light);

	// send shadow map
	sendUniform(shd, SHADOW, &shadowMap);

	// send exposure
	sendUniform(shd, EXPOSURE, &exposure);

	// send fog
	sendUniform(shd, FOG_COLOR, &atmInfo->fogColor);
	sendUniform(shd, FOG_DENSITY, &atmInfo->fogDensity);

	// send camera
	sendUniform(shd, CAMERA_POSITION, mat4ExPosition(&camTrans));
	
	// send sun
	sendUniform(shd, SUN_DIRECTION, mat4ExForward(&atmTrans));
	sendUniform(shd, SUN_COLOR,     &atmInfo->sun.r);
	
	// send ambient
	sendUniform(shd, AMBIENT_COLOR, &atmInfo->ambient.r);
	sendUniform(shd, AMBIENT_MAP,
		atmInfo->ambientMap ? atmInfo->ambientMap->data : NULL);

	// send time
	float time = absTime();
	sendUniform(shd, TIME, &time);
	
	// send opacity
	sendUniform(shd, OPACITY, &mat->opacity);
	
	// send albedo 
	sendUniform(shd, ALBEDO_COLOR, &mat->albedoCol.r);
	sendUniform(shd, ALBEDO_MAP, mat->albedoMap);
	
	// send emission 
	sendUniform(shd, EMISSION, &mat->emission);
	sendUniform(shd, EMISSION_MAP, mat->emissionMap);
	
	// send metallic
	sendUniform(shd, METALLIC, &mat->metallic);
	sendUniform(shd, METALLIC_MAP, mat->metallicMap);
	
	// send roughness
	sendUniform(shd, ROUGHNESS, &mat->roughness);
	sendUniform(shd, ROUGHNESS_MAP, mat->roughnessMap);
	
	// send subsurface
	sendUniform(shd, SUBSURFACE_COLOR, &mat->subsurfCol.r);

	// send to 2004
	sendUniform(shd, OCCLUSION_MAP, mat->occlusionMap);
	sendUniform(shd, NORMAL_MAP, mat->normalMap);
	
	// setup VAO
	glBindVertexArray(surface->vao);
	GL_ERR("draw call VAO binding");
	
	// issue draw call
	glDrawArrays(GL_TRIANGLES, 0, surface->vertCount);
	GL_ERR("draw call issue");
}

// actually renders a scene
static void render(window* win) {
	if(!win || !win->cbak.ctx) return;

	// get context
	renderingContext* ctx = (renderingContext*)win->cbak.ctx;
	scene* scn = ctx->scn;
	if(!scn) return;

	renderScene* rnd = &scn->render;

	// create OpenGL objects if needed
	if(!ctx->gl.skyShader) newRender(ctx);

	// update render scene if modified
	if(scn->renderDirty) updateRenderScene(scn);

	// get scene data
	camera* camInfo = rnd->camera.info;
	mat4 camTrans = rnd->camera.transform;
	atmosphere* atmInfo = rnd->atmosphere.info;
	mat4 atmTrans = rnd->atmosphere.transform;

	// only if valid
	if(!camInfo || !atmInfo) return;

	// clear buffer
	glClearColor(
		atmInfo->background.r,
		atmInfo->background.g,
		atmInfo->background.b,
		1.0f
	);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	// get view and projection matrices
	mat4 view = matInv4(camTrans);
	float aspect = win->fbHeight > 0
		? (float)win->fbWidth / win->fbHeight
		: 1.0f;

	mat4 proj = matPersp(
		getCameraFov(camInfo),
		camInfo->nearPlane,
		camInfo->farPlane,
		aspect
	);

	// get exposure
	float exposure = getCameraExposure(camInfo);

	// render skybox
	glDepthFunc(GL_LEQUAL);
	glDepthMask(GL_FALSE);
	doRenderSkybox(ctx, atmInfo, view, proj, exposure);

	// setup depth state for shadows
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);

	// render shadow map
	glViewport(0, 0, SHADOW_MAP_RESOLUTION, SHADOW_MAP_RESOLUTION);
	glBindFramebuffer(GL_FRAMEBUFFER, ctx->gl.shadowFBO);
	glClear(GL_DEPTH_BUFFER_BIT);

	// compute light transform and projection matrix
	mat4 light = mat4LightProjection(&atmTrans); 
	
	// render each entities shadows
	doRenderShadows(rnd, ctx, light);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, win->fbWidth, win->fbHeight);

	// setup depth test for objects 
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	
	// render opaque surfaces
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);

	renderEntity* cur = rnd->opaque;
	while(cur) {
		// render using the currently supplied material
		doRenderSurface(
			cur->mesh,
			cur->material,
			cur->transform,
			camTrans,
			atmInfo,
			atmTrans,
			view,
			proj,
			exposure,
			light,
			ctx->gl.shadowMap
		);

		cur = cur->next;
	}

	// render transparent surfaces
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);

	cur = rnd->transparent;
	while(cur) {
		// render using the currently supplied material
		doRenderSurface(
			cur->mesh,
			cur->material,
			cur->transform,
			camTrans,
			atmInfo,
			atmTrans,
			view,
			proj,
			exposure,
			light,
			ctx->gl.shadowMap
		);

		cur = cur->next;
	}

	// restore state
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
}
// frees a render context
static void freeRender(void* vCtx) {
	if(!vCtx) return;

	renderingContext* ctx = (renderingContext*)vCtx;

	if(ctx->gl.skyShader) {
		// free VBOs and VAO
		glDeleteBuffers(1, &ctx->gl.skyVBO);
		glDeleteVertexArrays(1, &ctx->gl.skyVAO);

		// free shadow FBO and map
		glDeleteTextures(1, &ctx->gl.shadowMap);
		glDeleteFramebuffers(1, &ctx->gl.shadowFBO);

		// free shaders
		shaderFree(ctx->gl.skyShader);
		shaderFree(ctx->gl.shadowShader);
	}

	free(ctx);
}

winRenderCallback makeRenderCallback(scene* scn) {
	// initialize context
	renderingContext* ctx = xmalloc(sizeof(renderingContext));
	ctx->scn = scn;
	ctx->gl.skyShader = NULL; // flag via shader

	// return callback
	return (winRenderCallback){
		render,
		ctx,
		freeRender
	};
}

float getCameraFov(camera* cam) {
	float fov = 2.0f * atan2f(CAMERA_GAUGE, 2.0f * cam->focalLength);
	return fov * RAD2DEG;
}

float getCameraExposure(camera* cam) {
	float ev = cam->iso / (100 * cam->aperture * cam->aperture);

	return ev * cam->shutterSpeed;
}

// -- views

// max depth of scenes
#define SCN_MAX_DEPTH 16

// rendering scene iterator
typedef struct {
	sceneIter base;

	// last depth 
	int lastDepth;

	// stack of transforms
	struct {
		// stack vector
		mat4 vec[SCN_MAX_DEPTH];

		// stack current pointer
		int cur;
	} stack;
} renderSceneIter;

// gets a rendering scene iterator for a scene
static renderSceneIter getRenderScIter(scene* s) {
	sceneIter base = getScIter(s);

	return (renderSceneIter){
		.base = base,

		// root transform
		.stack.vec[0] = transformToMat4(transformIdent()),

		// reset stack
		.lastDepth = 0,
		.stack.cur = 0	
	};
}

// advances a render scene iterator
static entity* renderScIterNext(renderSceneIter* it) {
	entity* new = scIterNext(&it->base);
	if(!new) return NULL;

	// compute delta
	int depthDelta = it->base.depth - it->lastDepth;

	// update stack cursor
	it->stack.cur += depthDelta;
	if(it->stack.cur < 1 || it->stack.cur >= SCN_MAX_DEPTH) return NULL;

	// get transform
	field* f = getField(new, REN_TRANSFORM_NAME);
	transform tf;
	if(f) tf = ((transformField*)f)->val;
	else tf = transformIdent();

	// convert to matrix 
	mat4 local = transformToMat4(tf);

	// compose with previous transform
	it->stack.vec[it->stack.cur] =
		matMul4(it->stack.vec[it->stack.cur - 1], local);

	it->lastDepth = it->base.depth;
	return new;
}

// gets current transform from render scene iterator
static mat4 renderScTransform(const renderSceneIter* it) {
	return it->stack.vec[it->stack.cur];
}

// appends render entity to render scene
static void appendRenderEntity(renderList* list, renderEntity* ent) {
	// append
	ent->next = *list;
	*list = ent;
}

void newRenderScene(scene* scn) {
	if(!scn) return;

	renderScene* rnd = &scn->render;
	memset(rnd, 0, sizeof(renderScene));

	// create arena
	rnd->a = newArena();
}

void updateRenderScene(scene* scn) {
	if(!scn) return;

	renderScene* rnd = &scn->render;

	// rewind scene
	rewindRenderScene(scn);
	scn->renderDirty = 0;

	// go through scene hierarchy
	renderSceneIter iter = getRenderScIter(scn);
	do {
		entity* cur = iter.base.cur;
		mat4 curTrans = renderScTransform(&iter);

		// get transform (field)
		field* transformF = getField(cur, REN_TRANSFORM_NAME);

		// get mesh (field)
		meshField* meshF = (meshField*)getField(cur, REN_MESH_NAME);
		mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
		int submshIdx = meshF ? meshF->submesh : 0;

		// get material (field)
		materialField* matF = (materialField*)getField(cur, REN_MATERIAL_NAME);
		materialBlock* mats = matF ? &matF->block : NULL;

		// get camera (field)
		cameraField* cameraF = (cameraField*)getField(cur, REN_CAMERA_NAME);
		camera* cam = cameraF ? &cameraF->val : NULL;

		// get atmosphere (field)
		atmosphereField* atmosF = (atmosphereField*)getField(cur, REN_ATMOSPHERE_NAME);
		atmosphere* atm = atmosF ? &atmosF->val : NULL;

		// check camera
		if(transformF && cam) {
			rnd->camera.info = cam;
			rnd->camera.transform = curTrans;
		}

		// check atmosphere
		if(atm) {
			rnd->atmosphere.info = atm;
			rnd->atmosphere.transform = curTrans;
		}

		// check renderable entity
		if(transformF && msh && mats) {
			meshSubmesh* submesh = getMeshSubmesh(msh, submshIdx);
			if(!submesh) continue;

			// iterate over submesh surfaces
			for(size_t i = 0; i < submesh->surfaceCount; i++) {
				meshSurface* surface = &submesh->surfaces[i];

				// get corresponding material
				material* mat = materialBlockGet(mats, i);
				if(!mat) continue;

				// create render entity
				renderEntity* ent = arenaAlloc(&rnd->a, sizeof(renderEntity));
				ent->transform = curTrans;
				ent->mesh = surface;
				ent->material = mat;
				ent->next = NULL;

				// classify by blend mode
				switch(mat->blend) {
					case BLEND_OPAQUE:
						appendRenderEntity(&rnd->opaque, ent);
						break;
					case BLEND_TRANSPARENT:
						appendRenderEntity(&rnd->transparent, ent);
						break;
					default: break;
				}
			}
		}
	} while(renderScIterNext(&iter));
}

void rewindRenderScene(scene* scn) {
	if(!scn) return;

	renderScene* rnd = &scn->render;

	// reset arena
	resetArena(&rnd->a);

	// clear everything after arena
	memset((char*)rnd + sizeof(rnd->a), 0,
		sizeof(*rnd) - sizeof(rnd->a));
}

void freeRenderScene(scene* scn) {
	if(!scn) return;

	renderScene* rnd = &scn->render;

	// free arena
	freeArena(&rnd->a);
}

// prints a render list
void printRenderList(renderList list) {
	// render entities
	renderEntity* cur = list;
	while(cur) {
		printf("Mesh: %p\n", (void*)cur->mesh);
		printf("Material: %p\n", (void*)cur->material);

		printf("Transform:\n");
		matPrint4(cur->transform);

		printf("\n");
		cur = cur->next;
	}
}

void printRenderScene(scene* scn) {
	if(!scn) return;

	renderScene* rnd = &scn->render;

	printf("%s (Render View):\n", scn->name);

	// print camera
	if(rnd->camera.info) {
		printf("Camera Info: Focal length: %f, ISO: %f, Shutter Speed: %f, Aperture: %f, Near: %f, Far: %f",
			rnd->camera.info->focalLength,
			rnd->camera.info->iso,
			rnd->camera.info->shutterSpeed,
			rnd->camera.info->aperture,
			rnd->camera.info->nearPlane,
			rnd->camera.info->farPlane);

		printf("Camera Transform:\n");
		matPrint4(rnd->camera.transform);
		printf("\n");
	}

	// atmosphere
	if(rnd->atmosphere.info) {
		printf("Atmosphere Info: Ambient: %f, %f, %f\n",
			rnd->atmosphere.info->ambient.r,
			rnd->atmosphere.info->ambient.g,
			rnd->atmosphere.info->ambient.b);

		printf("Atmosphere Transform:\n");
		matPrint4(rnd->atmosphere.transform);
		printf("\n");
	}

	// render lists
	printf("Opaque entities:\n");
	printRenderList(rnd->opaque);
	
	printf("Transparent entities:\n");
	printRenderList(rnd->transparent);

	printf("\n");
}
