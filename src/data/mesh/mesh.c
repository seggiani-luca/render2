#include "mesh.h"
#include "../../render/render.h"
#include "../../exception/exception.h"
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

// hook into main window
extern window* mainWin;

extern int meshDecode(mesh* mesh, FILE* file);

void meshPrint(void* dat) {
	mesh* msh = (mesh*)dat;

	size_t surfaceCount = 0;
	size_t vertCount = 0;

	for (size_t i = 0; i < msh->submeshCount; i++) {
		meshSubmesh* sm = &msh->submeshes[i];

		surfaceCount += sm->surfaceCount;

		for (size_t j = 0; j < sm->surfaceCount; j++) {
			vertCount += sm->surfaces[j].vertCount;
		}
	}

	printf("Mesh (submeshes: %zu, surfaces: %zu, vertices: %zu)",
		msh->submeshCount, surfaceCount, vertCount);
}

// generates a VBO and VAO for a surface
static void generateGLSurface(meshSurface* surf) {
	// generate VBO
	glGenBuffers(1, &surf->vbo);
	GL_ERR("VBO generation");

	glBindBuffer(GL_ARRAY_BUFFER, surf->vbo);
	GL_ERR("VBO binding");

	glBufferData(
		GL_ARRAY_BUFFER,
		surf->vertCount * sizeof(vertex),
		surf->verts,
		GL_STATIC_DRAW
	);
	GL_ERR("VBO data");

	// generate VAO
	glGenVertexArrays(1, &surf->vao);
	GL_ERR("VAO generation");

	glBindVertexArray(surf->vao);
	GL_ERR("VAO binding");

	// bind VBO to VAO
	glBindBuffer(GL_ARRAY_BUFFER, surf->vbo);
	GL_ERR("VBO to VAO binding");

	// vertex position attribute
	glVertexAttribPointer(
		0, 3, GL_FLOAT, GL_FALSE,
		sizeof(vertex), (void*)offsetof(vertex, x)
	);
	glEnableVertexAttribArray(0);

	// vertex UV attribute
	glVertexAttribPointer(
		1, 2, GL_FLOAT, GL_FALSE,
		sizeof(vertex), (void*)offsetof(vertex, u)
	);
	glEnableVertexAttribArray(1);

	// vertex normal attribute
	glVertexAttribPointer(
		2, 3, GL_FLOAT, GL_FALSE,
		sizeof(vertex), (void*)offsetof(vertex, nx)
	);
	glEnableVertexAttribArray(2);

	// vertex color attribute
	glVertexAttribPointer(
		3, 3, GL_FLOAT, GL_FALSE,
		sizeof(vertex), (void*)offsetof(vertex, r)
	);
	glEnableVertexAttribArray(3);

	GL_ERR("vertex attribute configuration");
}

// generates OpenGL objects for all surfaces
void generateGLMeshes(mesh* msh) {
	// move to main window context
	GLFWwindow* old = glfwGetCurrentContext();
	glfwMakeContextCurrent(mainWin->gl);

	for (size_t i = 0; i < msh->submeshCount; i++) {
		meshSubmesh* sm = &msh->submeshes[i];

		for (size_t j = 0; j < sm->surfaceCount; j++) {
			generateGLSurface(&sm->surfaces[j]);
		}
	}

	// unbind and restore context
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	glfwMakeContextCurrent(old);
}

// destroys OpenGL objects for a surface
static void destroyGLSurface(meshSurface* surf) {
	glDeleteBuffers(1, &surf->vbo);
	glDeleteVertexArrays(1, &surf->vao);

	surf->vbo = 0;
	surf->vao = 0;
}

// destroys OpenGL objects for all surfaces
void destroyGLMeshes(mesh* msh) {
	GLFWwindow* old = glfwGetCurrentContext();
	glfwMakeContextCurrent(mainWin->gl);

	for (size_t i = 0; i < msh->submeshCount; i++) {
		meshSubmesh* sm = &msh->submeshes[i];

		for (size_t j = 0; j < sm->surfaceCount; j++) {
			destroyGLSurface(&sm->surfaces[j]);
		}
	}

	glfwMakeContextCurrent(old);
}

// frees mesh CPU-side allocations
static void freeMeshData(mesh* msh) {
	if (!msh) return;

	for (size_t i = 0; i < msh->submeshCount; i++) {
		meshSubmesh* sm = &msh->submeshes[i];

		for (size_t j = 0; j < sm->surfaceCount; j++) {
			free(sm->surfaces[j].verts);
		}

		free(sm->surfaces);
	}

	free(msh->submeshes);
}

void* mesh_import(FILE* file) {
	// initialize mesh
	mesh* new_mesh = xmalloc(sizeof(mesh));
	memset(new_mesh, 0, sizeof(mesh));

	if (!meshDecode(new_mesh, file)) {
		logEvent(ERROR, IO, "Couldn't parse mesh");
		freeMeshData(new_mesh);
		free(new_mesh);
		return NULL;
	}

	// generate OpenGL buffers
	generateGLMeshes(new_mesh);

	return new_mesh;
}

void mesh_free(void* dat) {
	if (!dat) return;

	mesh* msh = (mesh*)dat;

	// free OpenGL objects
	destroyGLMeshes(msh);

	// free CPU-side allocations
	freeMeshData(msh);
	free(msh);
}

meshSubmesh* getMeshSubmesh(mesh* m, int idx) {
	if(!m) return NULL;
	if(m->submeshCount== 0) return NULL;
	if(idx < 0) idx = 0;
	if((size_t)idx >= m->submeshCount) idx = m->submeshCount - 1;

	return &m->submeshes[idx];
}

meshSurface* getMeshSurface(meshSubmesh* sm, int idx) {
	if(!sm) return NULL;
	if(sm->surfaceCount== 0) return NULL;
	if(idx < 0) idx = 0;
	if((size_t)idx >= sm->surfaceCount) idx = sm->surfaceCount - 1;

	return &sm->surfaces[idx];
}

// mesh handler implementations
DATA_TABLE_IMPL(mesh)
