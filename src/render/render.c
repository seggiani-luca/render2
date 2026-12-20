#include "render.h"
#include "../scene/scene.h"
#include "../gizmo/gizmo.h"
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

// frees a render context
static void freeRender(void* vCtx) {
    if(!vCtx) return;

    renderingContext* ctx = (renderingContext*)vCtx;

    if(ctx->gl.skyShader) {
        // free VBOs and VAOs
        glDeleteBuffers(1, &ctx->gl.skyVBO);
        glDeleteVertexArrays(1, &ctx->gl.skyVAO);

        // free shadow FBO and map
        glDeleteTextures(1, &ctx->gl.shadowMap);
        glDeleteFramebuffers(1, &ctx->gl.shadowFBO);

        // free shaders
        shaderFree(ctx->gl.skyShader);
        shaderFree(ctx->gl.shadowShader);
    }

    // free gizmos
    freeGizmo();

    free(ctx);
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
    mat4 light,
    frustum* frustum
) {
    // get shader
    shader* shd = ctx->gl.shadowShader;

    glUseProgram(shd->program);
    GL_ERR("shadow program selection");

    // send light transform matrix
    sendUniform(shd, LIGHT, &light);

    // go through opaques only for now
    spatialIter iter = spatialQuery(&rnd->opaque, bvhQueryFrustum, frustum);
    renderEntity* cur = NULL;
    while(spatialNext(&iter, (void**)&cur)) {
        // send model matrix 
        sendUniform(shd, MODEL, &cur->transform);

        // send all surfaces 
        for(size_t i = 0; i < cur->sm->surfaceCount; i++) {
            meshSurface* surface = &cur->sm->surfaces[i];
            material* mat = materialBlockGet(cur->block, i);
            if(!mat || mat->blend != BLEND_OPAQUE)
                continue;

            // send albedo map for alpha clipping
            sendUniform(shd, ALBEDO_MAP, mat->albedoMap);

            glBindVertexArray(surface->vao);
            GL_ERR("shadow draw call VAO binding");

            glDrawArrays(GL_TRIANGLES, 0, surface->vertCount);
            GL_ERR("shadow draw call issue");
        }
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
    float3 camPos = mat4ExPosition(&camTrans);
    sendUniform(shd, CAMERA_POSITION, &camPos);
    
    // send sun
    float3 sunDir = mat4ExForward(&atmTrans);
    sendUniform(shd, SUN_DIRECTION, &sunDir);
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

// quick macro for frustum corners
#define FRUSTUM_CORNER(center, up, right, height, width, sy, sx) \
    vecAdd3(center, vecAdd3(                                     \
        vecMul3(up, height * 0.5f * sy),                         \
        vecMul3(right, width * 0.5f * sx)                        \
    ))

// gets camera frustum
frustum cameraFrustum(mat4 camTrans, camera* camInfo, float aspect) {
    // get camera info
    float3 point   = mat4ExPosition(&camTrans);
    float3 forward = vecNeg3(mat4ExForward(&camTrans));
    float3 up      = mat4ExUp(&camTrans);
    float3 right   = mat4ExRight(&camTrans);

    // get FOV info
    float fov = getCameraFov(camInfo) * DEG2RAD;
    float nearHeight = 2.0f * tanf(fov / 2.0f) * camInfo->nearPlane;
    float farHeight = 2.0f * tanf(fov / 2.0f) * camInfo->farPlane;
    float nearWidth = nearHeight * aspect;
    float farWidth = farHeight * aspect;

    // get near and far center
    float3 nearCenter = vecAdd3(point, vecMul3(forward, camInfo->nearPlane));
    float3 farCenter = vecAdd3(point, vecMul3(forward, camInfo->farPlane));

    // get near plane corners
    float3 nearTopLeft     = FRUSTUM_CORNER(nearCenter, up, right, nearHeight, nearWidth,  1, -1);
    float3 nearTopRight    = FRUSTUM_CORNER(nearCenter, up, right, nearHeight, nearWidth,  1,  1);
    float3 nearBottomLeft  = FRUSTUM_CORNER(nearCenter, up, right, nearHeight, nearWidth, -1, -1);
    float3 nearBottomRight = FRUSTUM_CORNER(nearCenter, up, right, nearHeight, nearWidth, -1,  1);

    // get far plane corners
    float3 farTopLeft      = FRUSTUM_CORNER(farCenter, up, right, farHeight, farWidth,  1, -1);
    float3 farTopRight     = FRUSTUM_CORNER(farCenter, up, right, farHeight, farWidth,  1,  1);
    float3 farBottomLeft   = FRUSTUM_CORNER(farCenter, up, right, farHeight, farWidth, -1, -1);
    float3 farBottomRight  = FRUSTUM_CORNER(farCenter, up, right, farHeight, farWidth, -1,  1);

    frustum f;

    // construct near and far planes
    f.planes[FRUSTUM_NEAR] = (plane){
        .point = nearCenter,
        .normal = forward
    };
    f.planes[FRUSTUM_FAR] = (plane){
        .point = farCenter,
        .normal = vecNeg3(forward)
    };

    // construct other planes
    float3 p0, p1, p2;

    p0 = nearBottomLeft; p1 = farBottomLeft; p2 = farTopLeft;
    float3 leftPlaneNormal = vecNormalized3(vecCross3(
        vecSub3(p1, p0), vecSub3(p2, p1)
    ));
    f.planes[FRUSTUM_LEFT] = (plane){
        .point = nearBottomLeft,
        .normal = leftPlaneNormal
    };

    p0 = nearTopLeft; p1 = farTopLeft; p2 = farTopRight;
    float3 topPlaneNormal = vecNormalized3(vecCross3(
        vecSub3(p1, p0), vecSub3(p2, p1)
    ));
    f.planes[FRUSTUM_TOP] = (plane){
        .point = nearTopLeft,
        .normal = topPlaneNormal 
    };

    p0 = nearTopRight; p1 = farTopRight; p2 = farBottomRight;
    float3 rightPlaneNormal = vecNormalized3(vecCross3(
        vecSub3(p1, p0), vecSub3(p2, p1)
    ));
    f.planes[FRUSTUM_RIGHT] = (plane){
        .point = nearTopRight,
        .normal = rightPlaneNormal 
    };

    p0 = nearBottomRight; p1 = farBottomRight; p2 = farBottomLeft;
    float3 bottomPlaneNormal = vecNormalized3(vecCross3(
        vecSub3(p1, p0), vecSub3(p2, p1)
    ));
    f.planes[FRUSTUM_BOTTOM] = (plane){
        .point = nearBottomRight,
        .normal = bottomPlaneNormal 
    };

    return f;
}

#undef FRUSTUM_CORNER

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

    // get view frustum for culling
    frustum frustum = cameraFrustum(camTrans, camInfo, aspect);
    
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
    doRenderShadows(rnd, ctx, light, &frustum);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, win->fbWidth, win->fbHeight);

    // setup depth test for objects 
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    
    // render opaque surfaces
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    // go through opaques
    spatialIter iter = spatialQuery(&rnd->opaque, bvhQueryFrustum, &frustum);
    renderEntity* cur = NULL;
    while(spatialNext(&iter, (void**)&cur)) {
        for(size_t i = 0; i < cur->sm->surfaceCount; i++) {
            meshSurface* surface = &cur->sm->surfaces[i];
            material* mat = materialBlockGet(cur->block, i);
            if(!mat || mat->blend != BLEND_OPAQUE)
                continue;

            doRenderSurface(
                surface,
                mat,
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
        }
    }

    // render transparent surfaces
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    // go through transparents 
    iter = spatialQuery(&rnd->transparent, bvhQueryFrustum, &frustum);
    cur = NULL;
    while(spatialNext(&iter, (void**)&cur)) {
        for(size_t i = 0; i < cur->sm->surfaceCount; i++) {
            meshSurface* surface = &cur->sm->surfaces[i];
            material* mat = materialBlockGet(cur->block, i);
            if(!mat || mat->blend != BLEND_TRANSPARENT)
                continue;

            doRenderSurface(
                surface,
                mat,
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
        }
    }

    // restore state
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // draw gizmos
    drawGizmos(view, proj);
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

// -- spatial index

// rendering spatial callback context
typedef struct {
    blendMode mode;
} renderSpatialCallbackCtx;

void* renderFilter(
    scene* scn __attribute__((unused)),
    entity* ent,
    void* ctx
) {
    renderSpatialCallbackCtx* rctx = (renderSpatialCallbackCtx*)ctx;

    // get transform
    field* transformF = getField(ent, REN_TRANSFORM_NAME);
    if(!transformF) return NULL;

    // get world position
    mat4 transform = worldPosition(ent, 1);

    // opaque pass owns scene-level render state
    if(rctx->mode == BLEND_OPAQUE) {
        // get camera and atmosphere
        cameraField* cameraF =
            (cameraField*)getField(ent, REN_CAMERA_NAME);
        atmosphereField* atmosF =
            (atmosphereField*)getField(ent, REN_ATMOSPHERE_NAME);

        // populate scene camera
        if(cameraF) {
            scn->render.camera.info = &cameraF->val;
            scn->render.camera.transform = transform;
        }

        // populate scene atmosphere
        if(atmosF) {
            scn->render.atmosphere.info = &atmosF->val;
            scn->render.atmosphere.transform = transform;
        }
    }

    // get mesh and material block
    meshField* meshF = (meshField*)getField(ent, REN_MESH_NAME);
    materialField* matF = (materialField*)getField(ent, REN_MATERIAL_NAME);

    // check mesh and material block
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    if(!msh || !matF) return NULL;

    // get submesh
    meshSubmesh* sm = getMeshSubmesh(msh, meshF->submesh);
    if(!sm) return NULL;

    // check whether this entity has at least one valid surface for this pass.
    int found = 0;
    for(size_t i = 0; i < sm->surfaceCount; i++) {
        material* mat = materialBlockGet(&matF->block, i);
        if(mat && mat->blend == rctx->mode) {
            found = 1;
            break;
        }
    }
    if(!found) return NULL;

    // create entity
    renderEntity* rent = xmalloc(sizeof(renderEntity));
    rent->transform = transform;
    rent->sm = sm;
    rent->block = &matF->block;

    return rent;
}

void renderFree(void* ent, void* ctx __attribute__((unused)) ) {
    free(ent);
}

void renderPrint(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    renderEntity* rent = ent;

    printf("Submesh: %p\n", (void*)rent->sm);
    printf("Material block: %p\n", (void*)rent->block);
    printf("Transform:\n");
    matPrint4(rent->transform);
}

aabb renderBounds(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    renderEntity* rent = ent;

    // get mesh bounds
    aabb meshBounds = rent->sm->bounds;

    // convert to world bounds
    aabb worldBounds = aabbToWorld(meshBounds, rent->transform);

    return worldBounds; 
}

// rendering spatial callbacks
renderSpatialCallbackCtx opaqueSpatialCbackCtx = {
    .mode = BLEND_OPAQUE
};
spatialCallbacks opaqueSpatialCbacks = {
    .filter = renderFilter,
    .free = renderFree,
    .print = renderPrint,
    .bounds = renderBounds,
    .ctx = &opaqueSpatialCbackCtx
};
renderSpatialCallbackCtx transparentSpatialCbackCtx = {
    .mode = BLEND_TRANSPARENT 
};
spatialCallbacks transparentSpatialCbacks = {
    .filter = renderFilter,
    .free = renderFree,
    .print = renderPrint,
    .bounds = renderBounds,
    .ctx = &transparentSpatialCbackCtx
};

void newRenderScene(scene* scn) {
    // work on render scene
    if(!scn) return;
    renderScene* rnd = &scn->render;

    // create spatial indices
    rnd->opaque = newSpatialIndex(&opaqueSpatialCbacks);
    rnd->transparent = newSpatialIndex(&transparentSpatialCbacks);
}

void updateRenderScene(scene* scn) {
    // work on render scene
    if(!scn) return;
    renderScene* rnd = &scn->render;
    
    // update spatial indices
    updateSpatialIndex(scn, &rnd->opaque);
    updateSpatialIndex(scn, &rnd->transparent);
}

void resetRenderScene(scene* scn) {
    // work on render scene
    if(!scn) return;
    renderScene* rnd = &scn->render;
    
    // reset spatial indices
    resetSpatialIndex(&rnd->opaque);
    resetSpatialIndex(&rnd->transparent);
}

void freeRenderScene(scene* scn) {
    // work on render scene
    if(!scn) return;
    renderScene* rnd = &scn->render;
    
    // free spatial indices
    freeSpatialIndex(&rnd->opaque);
    freeSpatialIndex(&rnd->transparent);
}

void printRenderScene(scene* scn) {
    // work on render scene
    if(!scn) return;
    renderScene* rnd = &scn->render;
    
    // print spatial indices
    printSpatialIndex(&rnd->opaque);
    printSpatialIndex(&rnd->transparent);
}
