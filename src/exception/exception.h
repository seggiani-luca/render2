#ifndef EXCEPTION_H
#define EXCEPTION_H

#include <setjmp.h> // jmp_buf, setjmp
#include <stddef.h> // size_t
#include <stdlib.h> // malloc, calloc, realloc, free, exit

// -- logging

// number of events to keep logged
#define LOG_EVENTS 64

// max size of an event
#define EVENT_SIZE 256

// enum for event classes
typedef enum {
    INFO,  // nothing wrong happened, just info - basically unused 
    WARN,  // an error happened but the operation can be recovered
    ERROR, // an error happened and the operation has to be halted
    FATAL  // a fatal error happened and the whole program has to shutdown
} eventClass;

// sets verbosity up to event class
void verboseSet(eventClass clas);

// enum for event categories 
typedef enum {
    IO,     // file I/O
    JSON,   // json parsing
    SERIAL, // object serialization
    LISP,   // lisp script parsing
    EXEC,   // lisp script execution
    GUI,    // windows / GUI
    GL,     // OpenGL loading
    SCENE,  // scene management
    GLSL,   // GLSL shader compilation
    MEMORY, // memory allocation
    EXCEPT  // exceptions
} eventCategory;

// struct for events
typedef struct {
    // class of event
    eventClass clas;

    // category of event
    eventCategory categ;

    // message of event
    char mess[EVENT_SIZE];
} event;

// logs an event
void eventLog(eventClass clas, eventCategory categ, const char* fmt, ...);

// -- allocation

// failure handling malloc
void* xmalloc(size_t size);

// failure handling calloc 
void* xcalloc(size_t count, size_t size);

// failure handling realloc 
void* xrealloc(void* old, size_t size);

// -- exceptions

// jump buffer pointer
extern jmp_buf* cpPointer;

// initializes exceptions
#define INIT_JUMPS                                       \
    jmp_buf cp;                                          \
    __attribute__((unused)) jmp_buf* prevCp = cpPointer; \
    cpPointer = &cp

// restores exceptions
#define RESTORE_JUMPS \
    (cpPointer = prevCp)

// try-catch blocks, automatically restores jumps
// WARNING - Don't return from the catch block or you'll leak state!
#define try                            \
    for (int _exc_once = 1; _exc_once; \
         _exc_once = 0, RESTORE_JUMPS) \
        if (setjmp(cp) == 0)
#define catch else

// throw clause
#define throw                                                     \
    {                                                             \
        if (cpPointer) longjmp(*cpPointer, 1);                    \
        else {                                                    \
            eventLog(FATAL, EXCEPT, "Unhandled exception throw"); \
            exit(1);                                              \
        }                                                         \
    }

#endif
