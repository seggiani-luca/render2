#include "scene.h"
#include "entity/entity.h"
#include "../render/render.h"
#include "../exception/exception.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// -- scenes

extern mapEntry entityMap[];

scene* newScene(const char* name) {
	if(*name == '\0') return NULL;

	// allocate scene
	scene* s = xmalloc(sizeof(scene));

	// copy name and clear root
	strncpy(s->name, name, ENT_NAME_SIZ);
	s->name[ENT_NAME_SIZ - 1] = '\0';

	// setup root
	strcpy(s->root.name, ROOT_NAME);
	s->root.root = NULL;
	s->root.fieldCount = 0;
	s->root.parent = s->root.child = s->root.peer = NULL;
	s->root.childCount = 0;
	s->root.id = 0;

	// reserve ID 0
	entityMap[0].generation = 0;
	entityMap[0].ent = &s->root;

	// initialize views
	newRenderScene(s);
	s->renderDirty = 1;
	newPhysicsScene(s);
	s->physicsDirty = 1;

	return s;
}

void dirtScene(scene* s) {
	s->renderDirty = 1;
	s->physicsDirty = 1;
}

void initDefaultScene(scene* s) {
	if(!s) return;

	// default camera
	appendChild(&s->root, newCameraEntity("Camera"));
	
	// default sun 
	appendChild(&s->root, newSunEntity("Sun"));
	
	// default entity
	entity* ent = newRenderableEntity("Entity");

	// set default mesh
	meshField* mesh = (meshField*)getField(ent, REN_MESH_NAME);
	mesh->ref = meshImport(DEF_MESH);
	if(!mesh->ref) {
		logEvent(FATAL, IO, "Couldn't load default mesh");
		exit(0);
	}

	// set default material
	materialField* material = (materialField*)getField(ent, REN_MATERIAL_NAME);
	dataRef* materialRef = materialImport(DEF_MATERIAL);
	if(!materialRef) {
		logEvent(FATAL, IO, "Couldn't load default material");
		exit(0);
	}
	materialBlockSet(&material->block, 0, materialRef);

	appendChild(&s->root, ent);
}

void freeScene(scene* s) {
	if(!s) return;

	// free views
	freeRenderScene(s);
	freePhysicsScene(s);

	// free scene
	freeEntityChildren(&s->root);
	free(s);
}

sceneIter getScIter(scene* s) {
	return (sceneIter){
		&s->root, 0
	};
}

entity* scIterNext(sceneIter* it) {
	if(!it->cur) return NULL;

	// first check children
	if(it->cur->child) {
		it->depth++;
		it->cur = it->cur->child;
		return it->cur;
	}

	// climb to first parent with peers
	while(it->cur && !it->cur->peer) {
		it->depth--;
		it->cur = it->cur->parent;
	}

	// return NULL when root reached
	if(!it->cur) return NULL;

	// go to peer
	it->cur = it->cur->peer;
	return it->cur;
}
