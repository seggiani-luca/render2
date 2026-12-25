/*
 * Extension engine for the Scene programming language. The language can be
 * extended at compile time to allow for engine-specific hooks. These hooks can
 * then be manipulated at runtime to generate basically any behavior, both of
 * the language and the entities it controls. Both custom types and special
 * forms can be defined.
 *
 * CUSTOM TYPES
 * To describe custom types, the macro USE_CUSTOM_TYPES should be defined
 * before including the library. Then, the library will define in its values a
 * custom type, allowing for subtypes defined by an enum queried at:
 *
 * int type;
 *
 * So all enums decay to ints. Sorry! This can be defined by the user with all
 * needed types. Custom types also hold a region of size sizeof(uintptr_t), to
 * allow storing both integer and pointer types. Ownership of types by the
 * execution engine is not natively handled.
 *
 * CUSTOM SPECIAL FORMS
 * To describe custom special forms, the macro USE_CUSTOM_NATIVE_ENTRIES should
 * be defined before including the library. Then, the NUM_CUSTOM_NATIVE_ENTRIES
 * macro should be defined with the number of custom special forms to be
 * defined. These are to be inserted into an array that the library will query
 * with:
 *
 * extern nativeEnvEntry customNativeEntriesHelper[];
 *
 * The signature of the nativeFn function pointer is in the lisp.h header,
 * while the nativeEnvEntry struct is in this header. All that's basically
 * needed is a symbol name associated to the special form, and a function that
 * takes in the execution arena, the execution environment and an argument
 * list.
 *
 * 2026 - Luca Seggiani
 */

#ifndef SCRIPT_EXECUTE_H
#define SCRIPT_EXECUTE_H

#include "script/lisp/lisp.h" // value, environment, scriptContext

// -- custom special forms

/**
 * Defines the array of custom native entries used by the execution engine.
 *
 * Define NUM_CUSTOM_NATIVE_ENTRIES and populate a:
 *
 * nativeEnvEntry customNativeEntriesHelper[];
 *
 * Each entry associates a symbol name with a native function.
 */
typedef struct {
    /**
     * Symbol associated with the native function.
     */
    char key[SYM_SIZE];

    /**
     * Native function implementing the special form.
     */
    nativeFn fn;
} nativeEnvEntry;

// -- arithmetic

/**
 * Signature of a binary arithmetic function.
 *
 * @param a first operand
 * @param b second operand
 * @return  result of the arithmetic operation
 */
typedef float (*arithmFunc)(float a, float b);

// -- cons & argument macros

// pops the next element from a CONS list into a new variable
#define CONS_NEXT(list, dst, err)           \
    if((list)->type != VAL_CONS) {          \
        eventLog(ERROR, EXEC, "%s", (err)); \
        throw;                              \
    }                                       \
    value* dst = (list)->cons.car;          \
    (list) = (list)->cons.cdr

// asserts the end of a CONS list
#define CONS_END(list, err)                 \
    if((list)->type != VAL_NIL) {           \
        eventLog(ERROR, EXEC, "%s", (err)); \
        throw;                              \
    }

// appends a value to a CONS list using a tail pointer
#define CONS_APPEND(arenaPtr, tail, val)                   \
    {                                                      \
        value* _node = consMake((arenaPtr), (val), nilMake()); \
        *(tail) = _node;                                   \
        (tail) = &_node->cons.cdr;                         \
    }

// pops and evaluates the next argument from args
#define ARG_NEXT(dst, err)                                \
    if(args->type != VAL_CONS) {                          \
        eventLog(ERROR, EXEC, "%s", (err));               \
        throw;                                            \
    }                                                     \
    value* dst = valueEvaluate(a, env, args->cons.car);   \
    args = args->cons.cdr

// pops the next unevaluated argument from args
#define ARG_NEXT_RAW(dst, err) CONS_NEXT(args, dst, err)

// asserts no remaining arguments in args
#define ARG_END(err) CONS_END(args, err)

// asserts a value has the expected type
#define ARG_CHECK(val, expected, err)       \
    if((val)->type != (expected)) {         \
        eventLog(ERROR, EXEC, "%s", (err)); \
        throw;                              \
    }

// -- values

/**
 * Allocates and initializes a symbol value.
 *
 * @param a   arena used for allocation
 * @param sym null-terminated symbol name
 * @return    newly allocated symbol value
 */
value* symbolMake(arena* a, const char* sym);

/**
 * Allocates and initializes a symbol value from a string of known length.
 *
 * @param a   arena used for allocation
 * @param sym symbol name
 * @param len length of the symbol name
 * @return    newly allocated symbol value
 */
value* symbolMakeN(arena* a, const char* sym, size_t len);

/**
 * Allocates and initializes a numeric value.
 *
 * @param a   arena used for allocation
 * @param val floating-point value to store
 * @return    newly allocated number value
 */
value* numberMake(arena* a, float val);

/**
 * Allocates and initializes a boolean value.
 *
 * @param a   arena used for allocation
 * @param val integer representation of the boolean value
 * @return    newly allocated boolean value
 */
value* boolMake(arena* a, int val);

/**
 * Allocates and initializes a string value.
 *
 * @param a   arena used for allocation
 * @param str null-terminated string to store
 * @return    newly allocated string value
 */
value* stringMake(arena* a, const char* str);

/**
 * Allocates and initializes a CONS pair.
 *
 * @param a    arena used for allocation
 * @param car  first element of the pair
 * @param cdr  continuation of the pair
 * @return     newly allocated CONS value
 */
value* consMake(arena* a, value* car, value* cdr);

/**
 * Allocates and initializes a user-defined function value.
 *
 * @param a    arena used for allocation
 * @param func function descriptor to store
 * @return     newly allocated function value
 */
value* functionMake(arena* a, function* func);

/**
 * Allocates and initializes a native function value.
 *
 * @param a  arena used for allocation
 * @param fn native function to store
 * @return   newly allocated native function value
 */
value* nativeMake(arena* a, nativeFn fn);

/**
 * Creates a nil value. This doesn't require an allocation. There is only one
 * nil value in the whole engine, and it moves around really fast to give the
 * illusion there are more.
 *
 * @return nil value
 */
value* nilMake();

/**
 * Creates a custom, engine-specific value.
 *
 * @param a    arena used for allocation
 * @param type type of custom value 
 * @param val  value of custom value, should fit in an uintptr_t 
 * @return newly allocated custom value
 */
value* customMake(arena* a, int type, uintptr_t val);

// -- sugar

/**
 * Constructs a begin expression from a list of statements.
 *
 * @param a    arena used for allocation
 * @param list list of statements to evaluate sequentially
 * @return     newly allocated begin expression
 */
value* beginMake(arena* a, value* list);

// -- evaluating

/**
 * Tests whether a value is considered true by the execution engine.
 *
 * @param val value to test
 * @return    non-zero if true, zero otherwise
 */
int isTrue(value* val);

/**
 * Applies a user-defined function to an argument list.
 *
 * @param a    arena used for temporary allocations
 * @param env  environment in which to execute the function
 * @param func function descriptor to apply
 * @param args list of arguments passed to the function
 * @return     result of the function application
 */
value* functionApply(arena* a, environment* env, function func, value* args);

/**
 * Evaluates a symbol by looking it up in the current environment.
 *
 * @param a   arena used for allocation (unused)
 * @param env environment in which to search
 * @param val symbol value to evaluate
 * @return    resolved value
 */
value* symbolEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env,
    value* val
);

/**
 * Evaluates a numeric value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val number value to evaluate
 * @return    evaluated value
 */
value* numberEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a boolean value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val boolean value to evaluate
 * @return    evaluated value
 */
value* boolEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a string value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val string value to evaluate
 * @return    evaluated value
 */
value* stringEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a list expression.
 *
 * @param a   arena used for allocations during evaluation
 * @param env environment in which to evaluate the expression
 * @param val list value to evaluate
 * @return    result of the evaluation
 */
value* listEvaluate(arena* a, environment* env, value* val);

/**
 * Evaluates a user-defined function value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val function value to evaluate
 * @return    evaluated value
 */
value* functionEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a native function value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val native function value to evaluate
 * @return    evaluated value
 */
value* nativeEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a nil value.
 *
 * @param a   arena used for allocation (unused)
 * @param env execution environment (unused)
 * @param val nil value to evaluate
 * @return    evaluated value
 */
value* nilEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
);

/**
 * Evaluates a value according to its type.
 *
 * @param a   arena used for allocations during evaluation
 * @param env environment in which to evaluate the value
 * @param val value to evaluate
 * @return    result of the evaluation
 */
value* valueEvaluate(arena* a, environment* env, value* val);

#endif
