#include "data/data.h"           // dataRef, dataTable, dataImport
#include "data/script/script.h"  // script asset & scriptTable
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "parse/parse.h"         // bufferSlurp, whitespaceEat, stringRead
#include "script/lisp/lisp.h"    // value, environment, scriptContext
#include <stdio.h>               // FILE, printf, fprintf, fopen
#include <stdlib.h>              // malloc, calloc, realloc, free, exit
#include <string.h>              // memcpy, memset, strcmp, strncpy

void scriptPrint(void* dat) {
    script* scr = (script*)dat;
    printf("Script:");
    valuePrint(scr->ctx->root);
}

void* script_import(FILE* file) {
    // initialize script 
    script* new_script = xmalloc(sizeof(script));
    memset(new_script, 0, sizeof(script));
    
    // load buffer      
    new_script->buf = bufferSlurpPreprocess(file);
    if(!new_script->buf) {
        eventLog(ERROR, IO, "Couldn't load script");
        free(new_script->buf);
        return NULL;
    }

    // parse script from buffer 
    char* ptr = new_script->buf;
    new_script->ctx = scriptContextGet(&ptr);
    if(!new_script->ctx) {
        eventLog(ERROR, LISP, "Couldn't load script");
        free(new_script->buf);
        free(new_script);
        return NULL;
    }

    return new_script;
}

void script_free(void* dat) {
    if(!dat) return;

    script* scr = (script*)dat;
    scriptContextFree(scr->ctx);
    free(scr->buf);

    free(dat);
}

// material handler implementations
DATA_TABLE_IMPL(script)
