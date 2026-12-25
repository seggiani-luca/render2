#ifndef DATA_H
#define DATA_H

#include <limits.h> // PATH_MAX
#include <stdio.h>  // FILE, printf, fprintf, fopen

// -- data references

// data reference path size
#define DAT_PATH_SIZ PATH_MAX 

// data reference
struct dataRef {
    // path of loaded data
    char path[DAT_PATH_SIZ];

    // pointer to data
    void* data;

    // reference counter
    unsigned int refCount;

    // next data reference in data table
    struct dataRef* next;
};
typedef struct dataRef dataRef;

// -- data tables

// data table typedef
typedef struct {
    // root of table
    dataRef* root;
    
    // print method
    void (*print)(void*);

    // import method
    void* (*import)(FILE*);

    // free method
    void (*free)(void*);
} dataTable;

// data table and handlers declaration macro
#define DATA_TABLE_DECL(type)                    \
        dataRef* type##Import(const char* path); \
        void type##Free(type* dat);              \
        extern dataTable type##Table;

// data table and handlers implementation macro
#define DATA_TABLE_IMPL(type)                  \
    dataTable type##Table = {                  \
        .root   = NULL,                        \
        .print  = type##Print,                 \
        .import = type##_import,               \
        .free   = type##_free                  \
    };                                         \
                                               \
    dataRef* type##Import(const char* path) {  \
        return dataImport(path, &type##Table); \
    }                                          \
                                               \
    void type##Free(type* dat) {               \
        dataFree(dat, &type##Table);           \
    }

// debug prints a data table
void dataTablePrint(const dataTable* table);

// queries data table (importing on table miss) and returns value
dataRef* dataImport(const char* path, dataTable* table);

// frees an entry of a data table
void dataFree(void* dat, dataTable* table);

// frees a data table
void dataTableFree(dataTable* table);

// frees all data tables
void dataTablesFree();

#endif
