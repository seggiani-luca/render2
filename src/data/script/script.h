#ifndef DATA_SCRIPT_H
#define DATA_SCRIPT_H

#include "data/data.h" // dataRef, dataTable, dataImport

// -- script 

typedef struct scriptContext scriptContext;

// material data type
struct script {
    // text buffer
    char* buf;

    // AST of script 
    scriptContext* ctx;
};
typedef struct script script;

// print script info
void scriptPrint(void* dat);

// script handler declarations
DATA_TABLE_DECL(script)

#endif
