#include "data/data.h"              // dataRef, dataTable, dataImport
#include "data/material/material.h" // material, blendMode, materialTable
#include "data/mesh/mesh.h"         // mesh, meshSubmesh, meshSurface
#include "data/shader/shader.h"     // shader, uniformSend, shaderTable
#include "data/texture/texture.h"   // texture, textureTable, textureFilter
#include "exception/exception.h"    // eventLog, throw, xmalloc
#include "script/script.h"          // scriptScene, scriptEntity, scripts
#include <stdio.h>                  // FILE, printf, fprintf, fopen
#include <stdlib.h>                 // malloc, calloc, realloc, free, exit
#include <string.h>                 // memcpy, memset, strcmp, strncpy

// -- data tables 

void dataTablePrint(const dataTable* table) {
    printf("%-25s %-25s %-25s %s\n", "Address", "Path", "References", "Data");

    // go through each table entry
    dataRef* ref = table->root;
    while(ref) {
        // print entry
        printf("%-25p %-25s %-25d ", ref->data, ref->path, ref->refCount);

        // print the data
        table->print(ref->data);
        printf("\n");

        ref = ref->next;
    }
}

dataRef* dataImport(const char* path, dataTable* table) {
    // query table by path
    dataRef* ref = table->root;
    while(ref) {
        // return if found
        if(strcmp(ref->path, path) == 0) {
            ref->refCount++;
            return ref; 
        }

        ref = ref->next;
    }

    // walk table to end
    dataRef** cur = &table->root;
    while(*cur)cur = &(*cur)->next;
    
    // allocate entry
    dataRef* newRef = xmalloc(sizeof(dataRef));

    // open file file
    FILE* file = fopen(path, "rb");
    if(file == NULL) {
        eventLog(ERROR, IO, "Couldn't open data file at \"%s\"", path);
        free(newRef);
        return NULL;
    }

    // import data
    void* data = table->import(file);
    if(data == NULL) {
        eventLog(ERROR, IO, "Couldn't load data from file at \"%s\"", path);
        fclose(file);
        free(newRef);
        return NULL;
    }

    // close file
    fclose(file);

    // insert in table
    newRef->next = NULL;
    *cur = newRef;

    // copy path
    size_t len = strlen(path);
    if(len >= DAT_PATH_SIZ) { 
        eventLog(ERROR, IO, "Path \"%s\" too long", path);
        free(newRef);
        return NULL;
    }
    memcpy(newRef->path, path, len + 1);
    
    // setup reference
    newRef->refCount = 1;
    newRef->data = data;

    // return data
    return newRef; 
}

void dataFree(void* dat, dataTable* table) {
    // only if data is not NULL
    if(!dat) return;

    // locate in table
    dataRef** cur = &table->root;
    while(*cur) {
        // match by data
        if((*cur)->data == dat) {
            (*cur)->refCount--;

            // free on no refs
            if((*cur)->refCount == 0) {
                table->free((*cur)->data);
                dataRef* tmp = *cur;
                (*cur) = (*cur)->next;
                free(tmp);
            }

            return;
        }

        cur = &(*cur)->next;
    }
}

void dataTableFree(dataTable* table) {
    // delete each entry
    dataRef* cur = table->root;
    while(cur) {
        table->free(cur->data);

        dataRef* tmp = cur;
        cur = cur->next;
        free(tmp);
    }

    table->root = NULL;
}

void dataTablesFree() {
    dataTableFree(&textureTable);
    dataTableFree(&shaderTable);
    dataTableFree(&meshTable);
    dataTableFree(&materialTable);
    dataTableFree(&scriptTable);
}
