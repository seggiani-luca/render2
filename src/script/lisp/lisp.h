/*
 * Execution engine for the Scene programming language. Scene is a Scheme-based
 * functional programming language aimed at representing game entities and
 * their interaction. It was originally developed as a scripting layer within
 * the render2 project.
 *
 * This header contains the general definitions needed to use Scene scripts. If
 * you wish to extend the language with custom types and special forms, you
 * should check the execute.h header.
 *
 * SYNTAX
 * The syntax is Scheme-based, and users familiar with it should pick it right
 * up. Most special forms are defined to agree with the usual Scheme syntax.
 *
 * Available special forms are:
 *   - +, -, *, /, redefined by the engine as a special set of vector
 *                 arithmetic functions (see below)
 *   - <, <=, >, >=, =, !=
 *   - symbol?, number?, bool?, string?, pair?, procedure?, null?
 *   - equal?
 *   - define
 *   - lambda
 *   - begin
 *   - quote
 *   - list
 *   - cons
 *   - car
 *   - cdr
 *   - eval
 *   - if
 *   - cond
 *   - when
 *   - unless
 *   - and, or, not
 *
 * The main difference from standard Scheme is that only define exists
 * (no set!), and all definitions pollute the global namespace.
 * No closures exist (as of now).
 *
 * EXTENSIONS
 * The language can be extended at compile time to allow for engine-specific
 * hooks. These hooks can then be manipulated at runtime to generate basically
 * any behavior, both of the language and the entities it controls. Both custom
 * types and special forms can be defined.
 *
 * For more information, you should check the execute.h header.
 *
 * Custom special forms
 *
 * 2026 - Luca Seggiani
 */

#ifndef LISP_H
#define LISP_H

#include "arena/arena.h" // arena allocator
#include <stdint.h>      // uint32_t, uintptr_t

// -- values

/**
 * Maximum length of a symbol, including its null terminator.
 */
#define SYM_SIZE 32

// forward declarations for functions
typedef struct environment environment;
typedef struct value value;

/**
 * Native function signature used by the execution engine.
 *
 * @param a    arena used to allocate the return value
 * @param env  environment in which to evaluate the function
 * @param args arguments passed to the function
 * @return     result of the function evaluation
 */
typedef value* (*nativeFn)(arena* a, environment* env, value* args); 

/**
 * Represents a user-defined function.
 */
typedef struct function {
    /**
     * CONS list containing the function parameters.
     */
    value* params;

    /**
     * Body of the function.
     */
    value* body;
} function;

/**
 * Types of values supported by the execution engine.
 */
typedef enum {
    VAL_SYMBOL,
    VAL_NUMBER,
    VAL_BOOL,
    VAL_STRING,
    VAL_CONS,
    VAL_FUNCTION,
    VAL_NATIVE,
    VAL_NIL,
    VAL_OTHER
} valueType;

/**
 * Represents any value handled by the Scheme execution engine.
 */
struct value {
    /**
     * Type of the stored value.
     */
    valueType type;

    /**
     * Payload associated with the value type.
     */
    union {
        /**
         * Symbol value.
         */
        char symbol[SYM_SIZE];

        /**
         * Floating-point number value.
         */
        float number;

        /**
         * Integer representation of a boolean value.
         */
        int boolean;

        /**
         * Pointer to a string value.
         */
        const char* string;

        /**
         * CAR/CDR pair representing a list element.
         */
        struct {
            struct value *car; /**< First element of the list. */
            struct value *cdr; /**< Continuation of the list. */
        } cons;

        /**
         * User-defined function.
         */
        function func;

        /**
         * Native function.
         */
        nativeFn native;

        /**
         * Engine-specific custom value.
         */
        struct {
            int type;        /** Type identifier of the custom value. */
            uintptr_t value; /** Payload of the custom value. */
        } other;
    };
};

// -- environment entries

/**
 * Represents a key-value entry in an environment frame.
 */
struct envEntry {
    /**
     * Symbol associated with the entry.
     */
    char key[SYM_SIZE];

    /**
     * Value associated with the symbol.
     */
    value* value;

    /**
     * Next entry in the frame, or NULL if this is the last entry.
     */
    struct envEntry* next;
};
typedef struct envEntry envEntry;

// -- environment frames

/**
 * Stores the entries belonging to a single environment frame.
 */
struct envFrame {
    /**
     * Arena used for allocations. NULL indicates heap allocation.
     */
    arena* arena;

    /**
     * Root of the frame's entry list.
     */
    envEntry* root;
};
typedef struct envFrame envFrame;

/**
 * Allocates and initializes a new environment frame.
 *
 * @param a arena to use for allocations, or NULL to use the heap
 * @return  pointer to the new environment frame
 */
envFrame* frameNew(arena* a);

/**
 * Frees an environment frame and its associated resources.
 *
 * @param frame frame to free
 */
void frameFree(envFrame* frame);

/**
 * Searches an environment frame for an entry.
 *
 * @param frame frame to search
 * @param key   symbol associated with the requested entry
 * @return      matching entry, or NULL if not found
 */
envEntry* frameQuery(envFrame* frame, const char* key);

/**
 * Adds a key-value pair to an environment frame.
 *
 * @param frame frame to modify
 * @param key   symbol to associate with the value
 * @param val   value to store
 */
void frameAdd(envFrame* frame, const char* key, value* val);

// -- environments

/**
 * Represents a link between an environment and one of its frames.
 */
struct envLink {
    /**
     * Frame associated with this link.
     */
    envFrame* frame;

    /**
     * Next link in the environment's frame list.
     */
    struct envLink* next;
};
typedef struct envLink envLink;

/**
 * Represents a script execution environment.
 */
struct environment {
    /**
     * Root of the environment's frame list.
     */
    envLink* root;

    /**
     * Frame owned by the environment's script.
     */
    envFrame* scriptFrame;
};

/**
 * Pushes a frame onto the top of an environment.
 *
 * @param env   environment to modify
 * @param frame frame to push
 */
void framePush(environment* env, envFrame* frame);

/**
 * Removes the top frame from an environment.
 *
 * @param env environment to modify
 * @return    removed frame, or NULL if the environment is empty
 */
envFrame* framePop(environment* env);

/**
 * Searches an environment for an entry, starting from the top frame.
 *
 * @param env environment to search
 * @param key symbol associated with the requested entry
 * @return    matching entry, or NULL if not found
 */
envEntry* environmentQuery(environment* env, const char* key);

// forward declaration for initEnvironment
typedef struct scriptContext scriptContext;

/**
 * Initializes a script's environment and its associated frames.
 *
 * @param scr script context whose environment to initialize
 */
void environmentInit(scriptContext* scr);

/**
 * Frees an environment and its associated resources.
 *
 * @param env environment to free
 */
void environmentFree(environment* env);

// -- scripts

/**
 * Stores the execution context of a script, including its arenas and
 * environment.
 */
struct scriptContext {
    /**
     * Arena used for parsing and storing the script syntax tree.
     */
    arena parseArena;

    /**
     * Arena used for temporary allocations during execution.
     */
    arena execArena;

    /**
     * Environment associated with the script.
     */
    environment* env;

    /**
     * Root of the parsed script syntax tree.
     */
    value* root;
};

/**
 * Parses a Scheme script and allocates its execution context.
 *
 * @param buf pointer to the script buffer
 * @return    allocated script context, or NULL on failure
 */
scriptContext* scriptContextGet(char** buf);

/**
 * Frees a script context and its associated resources.
 *
 * @param scr script context to free
 */
void scriptContextFree(scriptContext* scr);

// -- debug printing

/**
 * Maximum number of CONS elements to print when pretty-printing a list.
 */
#define PP_CONS_LEN 1

/**
 * Prints a value in its raw representation.
 *
 * @param val value to print
 */
void valuePrint(value* val);

/**
 * Pretty-prints a value using the configured CONS list limit.
 *
 * @param val value to print
 */
void valuePrettyPrint(value* val);

/**
 * Prints all entries in an environment.
 *
 * @param env environment to print
 */
void environmentPrint(environment* env);

// -- evaluating

/**
 * Rewinds a script's execution state before evaluation. Basically, it resets
 * the arenas to allow future allocations at the next iteration.
 *
 * @param scr script context to rewind
 */
void scriptRewind(scriptContext* scr);

/**
 * Evaluates the complete script.
 *
 * @param scr script context to evaluate
 * @return    result of the evaluation
 */
value* scriptEvaluate(scriptContext* scr);

/**
 * Looks up and evaluates a function in a script's environment.
 *
 * @param scr script context containing the function
 * @param key symbol identifying the function to evaluate
 * @return    result of the function evaluation
 */
value* scriptEvaluateFunc(scriptContext* scr, const char* key);

#endif
