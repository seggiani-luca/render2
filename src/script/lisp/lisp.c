#include "arena/arena.h"         // arena allocator
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "parse/parse.h"         // bufferSlurp, whitespaceEat, stringRead
#include "script/lisp/execute.h" // Lisp AST constructors & evaluators
#include "script/lisp/lisp.h"    // value, environment, scriptContext
#include "script/script.h"       // scriptScene, scriptEntity, scripts
#include <stdint.h>              // uint32_t, uintptr_t
#include <stdio.h>               // FILE, printf, fprintf, fopen
#include <stdlib.h>              // malloc, calloc, realloc, free, exit
#include <string.h>              // memcpy, memset, strcmp, strncpy

// helper for heap / arena allocation
void* frAllocate(arena* a, size_t siz) {
    return a
        ? arenaAlloc(a, siz)
        : xmalloc(siz);
}

// -- values

// copies a value to a the heap 
value* copyValue(value* orig) {
    // allocate copy
    value* nu = xmalloc(sizeof(value)); 

    // copy over
    memcpy(nu, orig, sizeof(value));

    // recurse for CONS
    if(nu->type == VAL_CONS) {
        nu->cons.car = copyValue(orig->cons.car);
        nu->cons.cdr = copyValue(orig->cons.cdr);
    }

    // recurse for functions
    if(nu->type == VAL_FUNCTION) {
        nu->func.params = copyValue(orig->func.params);
        nu->func.body   = copyValue(orig->func.body);
    }

    return nu;
}

// frees a value
void freeValue(value* val) {
    if(!val) return;

    // free CONS CAR and CDR 
    if(val->type == VAL_CONS) {
        freeValue(val->cons.car);
        freeValue(val->cons.cdr);
    }
    
    // free functions 
    if(val->type == VAL_FUNCTION) {
        freeValue(val->func.params);
        freeValue(val->func.body);
    }

    // free this
    free(val);
}

// gets the length of a CONS list
size_t consLen(value *v) {
    size_t len = 0;

    // go through whole list
    while (v && v->type == VAL_CONS) {
        len++;
        v = v->cons.cdr;
    }

    return len;
}

// -- values

value* symbolMake(arena* a, const char* sym) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_SYMBOL;

    // symbol string
    strncpy(nu->symbol, sym, SYM_SIZE);
    nu->symbol[SYM_SIZE - 1] = '\0';

    return nu;
}

value* symbolMakeN(arena* a, const char* sym, size_t len) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_SYMBOL;

    // symbol string
    if(len >= SYM_SIZE) len = SYM_SIZE - 1;
    memcpy(nu->symbol, sym, len);
    nu->symbol[len] = '\0';

    return nu;
}


value* numberMake(arena* a, float val) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_NUMBER;
    nu->number = val;

    return nu;
}

value* boolMake(arena* a, int val) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_BOOL;
    nu->boolean = val;

    return nu;
}

value* stringMake(arena* a, const char* str) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_STRING;
    nu->string = str;

    return nu;
}

value* consMake(arena* a, value* car, value* cdr) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_CONS;
    nu->cons.car = car;
    nu->cons.cdr = cdr;

    return nu;
}

value* functionMake(arena* a, function* func) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_FUNCTION;
    nu->func = *func; // by value

    return nu;
}

value* nativeMake(arena* a, nativeFn fn) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_NATIVE;
    nu->native = fn; 

    return nu;
}

value* nilMake() {
    static value nil = {
        .type = VAL_NIL
    };

    return &nil; 
}

value* customMake(arena* a, int type, uintptr_t val) {
    value* nu = frAllocate(a, sizeof(value));
    nu->type = VAL_OTHER;
    nu->other.type = type;
    nu->other.value = val;

    return nu;
}

// -- sugar

value* beginMake(arena* a, value* list) {
    value* begin = symbolMake(a, "begin");

    // make list
    return consMake(a, begin, list); 
}

// -- parsing

// walks to the end of a comment
void eatComment(char** buf) {
    while(**buf && **buf != '\n') (*buf)++;
    if(**buf == '\n') (*buf)++;
}

// eats multiple comments
void eatComments(char** buf) {
    // eat comments if present
    while(**buf && **buf == ';') {
        eatComment(buf);
        whitespaceEat(buf);
    }
}

// foward declarations for list parsing
value* parseValue(arena* a, char** buf);

// parses a symbol value 
value* parseSymbol(arena* a, char** buf) {
    if(!**buf
    || isWhitespace(**buf)
    || **buf == '('
    || **buf == ')') {
        eventLog(ERROR, LISP, "Trying to parse invalid symbol");
        throw;
    }

    // get symbol 
    char* start = *buf;
    while(**buf
    && !isWhitespace(**buf)
    && **buf != '('
    && **buf != ')') {
        (*buf)++;
    }

    // get length 
    size_t len = *buf - start;

    return symbolMakeN(a, start, len);
}

// parses a list value 
value* parseList(arena* a, char** buf) {
    // begin list
    expect(buf, "(");
    whitespaceEat(buf);
    
    // check for empty lists (nils)
    if(consume(buf, ")")) return nilMake();

    value* head = NULL;
    value** tail = &head;

    // until end of list 
    for(;;) {
        // get value
        value* val = parseValue(a, buf);
        if(!val) {
            eventLog(ERROR, LISP, "Malformed CONS near %.20s", *buf);
            throw;
        }

        // allocate cell
        value* cell = consMake(a, val, NULL);

        // append cell 
        *tail = cell;
        tail = &cell->cons.cdr;

        // eat stuff
        whitespaceEat(buf);
        eatComments(buf);

        // check for last value 
        if(consume(buf, ")")) break;
    }

    // terminate list
    *tail = nilMake();

    return head;
}

// parses a number value 
value* parseNumber(arena* a, char** buf) {
    // get number
    char *end;
    float num = strtof(*buf, &end);

    // validate trash reads
    if (end == *buf) {
        eventLog(ERROR, LISP, "Invalid number in script near %.20s", *buf);
        throw;
    }

    // advance 
    *buf = end;

    return numberMake(a, num); 
}

// parses a boolean value 
value* parseBool(arena* a, char** buf) {
    int val;

    // get boolean
    if(consume(buf, "#t")) {
        val = 1;
    } else if(consume(buf, "#f")) {
        val = 0;
    } else {
        eventLog(ERROR, LISP, "Invalid boolean value near %.20s", *buf);
        throw;
    }

    return boolMake(a, val); 
}

// parses a string value
value* parseString(arena* a, char** buf) {
    // get string
    const char* str = stringRead(buf);

    return stringMake(a, str);
}

// parses a value
value* parseValue(arena* a, char** buf) {
    // eat stuff
    whitespaceEat(buf);
    eatComments(buf);

    // distinguish value type
    switch(**buf) {
        case '#':              return parseBool(a, buf);
        case '"':              return parseString(a, buf); 
        case '(':              return parseList(a, buf);
        case '\0':             return NULL;
        default:
            if(isDigit(*buf))  return parseNumber(a, buf);
            else               return parseSymbol(a, buf);
    }
}

// -- scripts

scriptContext* scriptContextGet(char** buf) {
    INIT_JUMPS;

    // allocate script
    scriptContext* scr = xmalloc(sizeof(scriptContext));

    // initialize arenas
    scr->parseArena = arenaNew();
    scr->execArena = arenaNew();

    // parse script
    value* begin = NULL;
    try {
        // consider a script as a list
        value* head = NULL;
        value** tail = &head;

        // until end of list 
        for(;;) {
            // get value
            value* val = parseValue(&scr->parseArena, buf);
            if(!val) break; 

            // allocate cell
            value* cell = consMake(&scr->parseArena, val, NULL);

            // append cell 
            *tail = cell;
            tail = &cell->cons.cdr;
        }

        // terminate list
        *tail = nilMake(); 

        // sugar into a begin block 
        begin = beginMake(&scr->parseArena, head);

        // setup script
        scr->root = begin;
    } catch {
        eventLog(ERROR, LISP, "Couldn't parse script");
        arenaFree(&scr->parseArena);
        arenaFree(&scr->execArena);
        free(scr);
        scr = NULL;
    }

    if(!scr) return NULL;

    // initialize environment
    environmentInit(scr);

    // execute script from top level
    scriptEvaluate(scr);

    return scr;
}

void scriptContextFree(scriptContext* scr) {
    if(!scr) return;

    // free environment
    environmentFree(scr->env);
    
    // free arenas
    arenaFree(&scr->parseArena);
    arenaFree(&scr->execArena);

    free(scr);
}

// -- printing

// helper for depth increment
#define INC_DEPTH (depth < 0 ? depth : depth + 1)

// inserts tabs to reach given depth
void tabulate(int depth) {
    for(int i = 0; i < depth; i++) printf("  ");
}

// prints a symbol value
void printSymbol(value* val) {
    printf("%s", val->symbol);
}

// prints a number value
void printNumber(value* val) {
    printf("%f", val->number);
}

void printBool(value* val) {
    printf("%s", val->boolean ? "#t" : "#f");
}

// prints a string value
void printString(value* val) {
    printf("\"%s\"", val->string);
}

// forward declaration for list printing
void doPrintValue(value* val, int depth);

// prints a list value
void printList(value* val, int depth) {
    printf("(");

    // should print vertically?
    int vertical = 0;

    // walk list
    value* head = val;
    while(head->type == VAL_CONS) {
        // print value
        doPrintValue(head->cons.car, INC_DEPTH);

        // advance
        head = head->cons.cdr;

        // pretty-print
        if(head->type == VAL_CONS) {
            // see if next argument is atomic
            value* car = head->cons.car;
            int atomic = !(car->type == VAL_CONS && consLen(car) > PP_CONS_LEN)
            &&           car->type != VAL_FUNCTION;

            // try to stay on one line
            if(depth < 0 || (atomic && !vertical)) printf(" ");
            else {
                // otherwise begin vertical
                vertical = 1;
                printf("\n");
                tabulate(depth + 1);
            }
        }
    }

    // dot notation
    if(head->type != VAL_NIL) {
        printf(" . ");
        doPrintValue(head, depth);
    }

    printf(")");
}

// prints a function value
void printFunction(value* val, int depth) {
    printf("(lambda ");

    // print args
    printList(val->func.params, INC_DEPTH);

    printf(" ");
    
    // print body
    printList(val->func.body, INC_DEPTH);
    
    printf(")");
}

// prints a native value 
void printNative(value* val __attribute__ ((unused))) {
    printf("(native)");
}

// prints a nil value
void printNil(value* val __attribute__ ((unused))) {
    printf("()");
}

// prints a custom value 
void printOther(value* val) {
    printf("%lx, (type: %d)", val->other.value, val->other.type);
}

// actually prints a value, taking depth into account 
void doPrintValue(value* val, int depth) {
    // distinguish value type
    switch(val->type) {
        case VAL_SYMBOL:   printSymbol(val);          break;
        case VAL_NUMBER:   printNumber(val);          break;
        case VAL_BOOL:     printBool(val);            break;
        case VAL_STRING:   printString(val);          break;
        case VAL_CONS:     printList(val, depth);     break;
        case VAL_FUNCTION: printFunction(val, depth); break;
        case VAL_NATIVE:   printNative(val);          break;
        case VAL_NIL:      printNil(val);             break;
        case VAL_OTHER:    printOther(val);           break;
        default: break;
    }
}

void valuePrint(value* val) {
    doPrintValue(val, -1);
}

void valuePrettyPrint(value* val) {
    doPrintValue(val, 0);
}

// -- environment frames

envFrame* frameNew(arena* a) {
    // allocate frame
    envFrame* frame = frAllocate(a, sizeof(envFrame));

    // setup frame
    frame->root = NULL;
    frame->arena = a;

    return frame;
}

void frameFree(envFrame* frame) {
    if(!frame) return;

    // free only if on heap
    if(frame->arena) return;

    // go through all entries
    envEntry* head = frame->root;
    while(head) {
        // advance first
        envEntry* next = head->next;

        // free value
        freeValue(head->value);
        free(head);

        head = next;
    }

    free(frame);
}

envEntry* frameQuery(envFrame* frame, const char* key) {
    // go through all entries
    envEntry* head = frame->root;
    while(head) {
        if(strcmp(head->key, key) == 0) return head;

        head = head->next;
    }

    // not found 
    return NULL;

}

void frameAdd(envFrame* frame, const char* key, value* val) {
    // if on heap, make a copy 
    if(!frame->arena) val = copyValue(val);

    // go through all entries first
    envEntry** tail = &frame->root;
    while(*tail) {
        envEntry* entry = *tail;

        // entry already exists
        if(strcmp(entry->key, key) == 0) {
            // if on heap, free old value 
            if(!frame->arena) freeValue(entry->value);
            
            // assign value
            entry->value = val;

            return;
        } 

        tail = &entry->next;
    
    } // entry doesn't exist 

    // create new entry 
    envEntry* nu = frAllocate(frame->arena, sizeof(envEntry)); 
    
    // setup entry
    nu->next = NULL;

    // copy key over
    int len = strlen(key);
    if(len >= SYM_SIZE) len = SYM_SIZE - 1;
    memcpy(nu->key, key, len);
    nu->key[len] = '\0';

    // assign value
    nu->value = val;

    // append entry
    *tail = nu; 
}

void printFrame(envFrame* frame) {
    // go through all entries
    envEntry* head = frame->root;
    while(head) {
        printf("%s:\t", head->key);
        valuePrint(head->value);
        printf("\n");

        head = head->next;
    }
}

// -- environments

void framePush(environment* env, envFrame* frame) {
    // allocate link
    envLink* link = frAllocate(frame->arena, sizeof(envLink)); 
    
    // setup link
    link->frame = frame;

    // insert at root
    link->next = env->root;
    env->root = link;
}

envFrame* framePop(environment* env) {
    if(!env->root) return NULL;

    // extract root 
    envLink* link = env->root;
    env->root = link->next;

    // get frame
    envFrame* frame = link->frame;
    
    // free link if on heap
    if(!frame->arena) free(link);

    return frame;
}

envEntry* environmentQuery(environment* env, const char* key) {
    // go through all frames
    envLink* head = env->root;
    while(head) {
        envEntry* found = frameQuery(head->frame, key);
        if(found) return found;

        head = head->next;
    }

    // not found
    return NULL;
}

// get a nu environment
environment* newEnvironment() {
    // allocate environment
    environment* env = xmalloc(sizeof(environment));

    // setup environment
    env->root = NULL;
    env->scriptFrame = NULL;

    return env;
}

// forward declarations for initEnvironment
envFrame* initNativeEnvironment();
value* valueEvaluate(arena* a, environment* env, value* val);

void environmentInit(scriptContext* scr) {
    // allocate environment
    scr->env = newEnvironment();

    // push native frame
    envFrame* nativeFrame = initNativeEnvironment();
    framePush(scr->env, nativeFrame);

    // push script frame
    scr->env->scriptFrame = frameNew(NULL);
    framePush(scr->env, scr->env->scriptFrame);
}

void environmentFree(environment* env) {
    if(!env) return;

    // go through all frames 
    envLink* head = env->root;
    while(head) {
        // advance first
        envLink* next = head->next;

        // get frame
        envFrame* frame = head->frame;

        // free frame and link if on heap
        if(!frame->arena) {
            frameFree(frame);
            free(head);
        }

        head = next;
    }

    free(env);
}

void environmentPrint(environment* env) {
    // go through all frames
    envLink* head = env->root;
    while(head) {
        printf("Frame arena: %p\n", (void*)head->frame->arena);
        printFrame(head->frame);
        if(head->next) printf("\n");

        head = head->next;
    }
}

// helper that cleans the environment for temporary frames
void cleanEnvironment(environment *env) {
    while(env->root && env->root->frame->arena) framePop(env);
}

// -- natives

// definition of native arithmetic function
value* nativeArithm(arena* a, environment* env, value* args, arithmFunc func) {
    ARG_NEXT(lhs, "Arithmetic op. requires first argument");
    ARG_CHECK(lhs, VAL_NUMBER, "Invalid lhs arguments to arithmetic op.");

    ARG_NEXT(rhs, "Invalid lhs arguments to arithmetic op.");
    ARG_CHECK(rhs, VAL_NUMBER, "Invalid rhs arguments to arithmetic op.");

    ARG_END("Invalid rhs arguments to arithmetic op.");

    // make result
    return numberMake(a,
        func(lhs->number, rhs->number)
    );
}

#define ARITHM_NATIVE(name, fnName, expr)                  \
    float fnName(float a, float b) { return (expr); }      \
    value* native##name(arena* a, environment* env, value* args) { \
        return nativeArithm(a, env, args, fnName);         \
    }

ARITHM_NATIVE(Add, add,  a + b)
ARITHM_NATIVE(Sub, sub,  a - b)
ARITHM_NATIVE(Mul, mul,  a * b)
ARITHM_NATIVE(Div, divs, a / b)

// typedef for relational functions
typedef int (*relateFunc)(float a, float b);

// definition of native relational function
value* nativeRelate(arena* a, environment* env, value* args, relateFunc func) {
    ARG_NEXT(lhs, "Relational op. requires first argument");
    ARG_CHECK(lhs, VAL_NUMBER, "Invalid lhs arguments to relational op.");

    ARG_NEXT(rhs, "Invalid lhs arguments to relational op.");
    ARG_CHECK(rhs, VAL_NUMBER, "Invalid rhs arguments to relational op.");

    ARG_END("Invalid rhs arguments to relational op.");

    // make result
    return boolMake(a,
        func(lhs->number, rhs->number)
    );
}

#define RELATE_NATIVE(name, fnName, expr)                  \
    int fnName(float a, float b) { return (expr); }        \
    value* native##name(arena* a, environment* env, value* args) { \
        return nativeRelate(a, env, args, fnName);         \
    }

RELATE_NATIVE(Less,         less,         a <  b)
RELATE_NATIVE(LessEqual,    lessEqual,    a <= b)
RELATE_NATIVE(Greater,      greater,      a >  b)
RELATE_NATIVE(GreaterEqual, greaterEqual, a >= b)
RELATE_NATIVE(Equal,        equal,        a == b)
RELATE_NATIVE(NotEqual,     notEqual,     a != b)

#define PREDICATE_NATIVE(name, predName, cond)                 \
    value* native##name(arena* a, environment* env, value* args) { \
        ARG_NEXT(val, predName " requires an argument");       \
        ARG_END(predName " takes exactly one argument");       \
        return boolMake(a, (cond));                            \
    }

PREDICATE_NATIVE(SymbolP,    "Symbol?",    val->type == VAL_SYMBOL)
PREDICATE_NATIVE(NumberP,    "Number?",    val->type == VAL_NUMBER)
PREDICATE_NATIVE(BoolP,      "Boolean?",   val->type == VAL_BOOL)
PREDICATE_NATIVE(StringP,    "String?",    val->type == VAL_STRING)
PREDICATE_NATIVE(PairP,      "Pair?",      val->type == VAL_CONS)
PREDICATE_NATIVE(ProcedureP, "Procedure?", val->type == VAL_FUNCTION || val->type == VAL_NATIVE)
PREDICATE_NATIVE(PrimitiveP, "Primitive?", val->type == VAL_NATIVE)
PREDICATE_NATIVE(NullP,      "Null?",      val->type == VAL_NIL)

// check for equality
int valueEqual(const value* lhs, const value* rhs) {
    if(lhs->type != rhs->type)
        return 0;

    switch(lhs->type) {
        case VAL_NIL:
            return 1;

        case VAL_BOOL:
            return lhs->boolean == rhs->boolean;

        case VAL_NUMBER:
            return lhs->number == rhs->number;

        case VAL_STRING:
            return strcmp(lhs->string, rhs->string) == 0;

        case VAL_SYMBOL:
            return strcmp(lhs->symbol, rhs->symbol) == 0;

        case VAL_CONS:
            return valueEqual(lhs->cons.car, rhs->cons.car) &&
                   valueEqual(lhs->cons.cdr, rhs->cons.cdr);

        case VAL_FUNCTION:
        case VAL_NATIVE:
            return lhs == rhs;

        default:
            return lhs == rhs;
    }
}

// definition of native equal? function
value* nativeEq(arena* a, environment* env, value* args) {
    ARG_NEXT(lhs, "Equal requires first argument");
    ARG_NEXT(rhs, "Invalid lhs arguments to equal");
    ARG_END("Invalid rhs arguments to equal");
    
    // make result
    return boolMake(a, valueEqual(lhs, rhs));
}

// definition of native define function
value* nativeDefine(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Define requires symbol to define");
        throw;
    }

    // get and validate key
    value* key = args->cons.car;
    args = args->cons.cdr;

    // desugar compact functions
    if(key->type == VAL_CONS) {
        value* params = key->cons.cdr;
        key = key->cons.car;
        value* body = args;

        // validate
        if(key->type != VAL_SYMBOL) {
            eventLog(ERROR, EXEC, "Trying to define a desugared non-symbolic key");
            throw;
        }

        // make lambda
        value* lambdaSym = symbolMake(a, "lambda");
        value* lambdaArgs = consMake(a,
            params,
            body
        );
        value* lambda = consMake(a,
            lambdaSym,
            lambdaArgs  
        );

        // rebuild args
        args = consMake(a,
            lambda,
            nilMake()
        );
    }

    if(key->type != VAL_SYMBOL) {
        eventLog(ERROR, EXEC, "Trying to define a non-symbolic key");
        throw;
    }

    // get definition 
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Define requires symbol definition");
        throw;
    }
    if(args->cons.cdr->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Define takes exactly two arguments");
        throw;
    }
    value* val = valueEvaluate(a, env, args->cons.car);

    // define
    frameAdd(env->scriptFrame, key->symbol, val);

    // return nil
    return nilMake();
}

// definition of native lambda function
value* nativeLambda(
    arena* a,
    environment* env __attribute__ ((unused)),
    value* args
) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Lambda requires a parameter list");
        throw;
    }

    // get parameter list
    value* params = args->cons.car;

    // validate parameters
    value* head = params;
    while(head->type != VAL_NIL) {
        if(head->type != VAL_CONS) {
            eventLog(ERROR, EXEC, "Malformed lambda parameter list");
            throw;
        }

        // make sure it's symbol
        value* param = head->cons.car;
        if(param->type != VAL_SYMBOL) {
            eventLog(ERROR, EXEC, "Lambda parameter is not a symbol");
            throw;
        }

        head = head->cons.cdr;
    }

    // body starts after parameter list
    value* body = args->cons.cdr;
    if(body->type == VAL_NIL) {
        eventLog(ERROR, EXEC, "Lambda requires a body");
        throw;
    }

    // create function
    function func;
    func.params = params;

    // sugar begin
    value* begin = beginMake(a, body);
    func.body = begin;

    // return function
    return functionMake(a, &func);
}

// definition of native begin function
value* nativeBegin(arena* a, environment* env, value* args) {
    // keep track of last result
    value* result = nilMake();

    // execute all found expressions
    while(args->type == VAL_CONS) {
        result = valueEvaluate(a, env, args->cons.car);
        args = args->cons.cdr;
    }

    // make sure is end
    ARG_END("Malformed begin body");

    return result;
}

// definition of native quote function
value* nativeQuote(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* args
) {
    ARG_NEXT_RAW(quote, "Quote requires data");
    ARG_END("Quote takes exactly one argument");

    return quote;
}

// definition of native list function
value* nativeList(arena* a, environment* env, value* args) {
    if(args->type == VAL_NIL) return args;

    // go through arguments
    value* result = NULL;
    value** tail = &result;
    while(args->type == VAL_CONS) {
        value* val = valueEvaluate(a, env, args->cons.car);
        CONS_APPEND(a, tail, val);
        args = args->cons.cdr;
    }

    ARG_END("Malformed list arguments");

    return result;
}

// definition of native cons function
value* nativeCons(arena* a, environment* env, value* args) {
    ARG_NEXT(first,  "Cons requires first argument");
    ARG_NEXT(second, "Cons requires second argument");
    ARG_END("Cons takes exactly two arguments");

    return consMake(a, first, second); 
}

#define PAIR_ACCESS_NATIVE(name, label, field)                  \
    value* native##name(arena* a, environment* env, value* args) { \
        ARG_NEXT(pair, label " requires an argument");           \
        ARG_END(label " takes exactly one argument");            \
        ARG_CHECK(pair, VAL_CONS, label " requires a pair");     \
        return pair->cons.field;                                 \
    }

PAIR_ACCESS_NATIVE(Car, "Car", car)
PAIR_ACCESS_NATIVE(Cdr, "Cdr", cdr)

// definition of native eval function
value* nativeEval(arena* a, environment* env, value* args) {
    ARG_NEXT(val, "Eval requires an argument");
    ARG_END("Eval takes exactly one argument");

    // actually evaluate
    return valueEvaluate(a, env, val);
}

// forward declaration for conditionals
int isTrue(value* val);

// definition of native if function
value* nativeIf(arena* a, environment* env, value* args) {
    ARG_NEXT(condition, "If requires condition");
    ARG_NEXT_RAW(branch1, "If requires first branch");
    ARG_NEXT_RAW(branch2, "If requires second branch");
    ARG_END("If takes exactly three arguments");

    // execute appropiate branch
    if(isTrue(condition)) return valueEvaluate(a, env, branch1);
    else                  return valueEvaluate(a, env, branch2);
}

#define LOGIC_NATIVE(name, label, shortCond)                    \
    value* native##name(arena* a, environment* env, value* args) { \
        ARG_NEXT_RAW(first,  label " requires first argument");  \
        ARG_NEXT_RAW(second, label " requires second argument"); \
        ARG_END(label " takes exactly two arguments");           \
        value* firstVal = valueEvaluate(a, env, first);          \
        if(shortCond) return firstVal;                           \
        return valueEvaluate(a, env, second);                    \
    }

LOGIC_NATIVE(And, "And", !isTrue(firstVal))
LOGIC_NATIVE(Or,  "Or",   isTrue(firstVal))

// definition of native not function
value* nativeNot(arena* a, environment* env, value* args) {
    ARG_NEXT(val, "Not requires an argument");
    ARG_END("Not takes exactly one argument");

    // take the opposite
    return boolMake(a, !isTrue(val));
}

// definition of native cond function
value* nativeCond(arena* a, environment* env, value* args) {
    // go through conditions
    while(args->type == VAL_CONS) {
        // get clause 
        value* clause = args->cons.car;
        args = args->cons.cdr;

        ARG_CHECK(clause, VAL_CONS, "Cond requires clauses");

        // condition first, expression second
        value* condition = clause->cons.car;
        value* expressions = clause->cons.cdr;

        ARG_CHECK(expressions, VAL_CONS, "Cond clause requires expression");

        // evaluate condition (unless else)
        if(condition->type == VAL_SYMBOL
        && strcmp(condition->symbol, "else") == 0) {
            return valueEvaluate(a, env, expressions->cons.car);
        }

        value* conditionVal = valueEvaluate(a, env, condition);

        if(isTrue(conditionVal))
            return valueEvaluate(a, env, expressions->cons.car);
    }

    ARG_END("Cond requires proper list");

    return nilMake();
}

#define BRANCH_NATIVE(name, label, cond)                        \
    value* native##name(arena* a, environment* env, value* args) { \
        ARG_NEXT(condition, label " requires condition");        \
        ARG_NEXT_RAW(expression, label " requires expression");  \
        ARG_END(label " takes exactly two arguments");           \
        if(cond) return valueEvaluate(a, env, expression);       \
        return nilMake();                                        \
    }

BRANCH_NATIVE(When,   "When",    isTrue(condition))
BRANCH_NATIVE(Unless, "Unless", !isTrue(condition))

// native environment entries helper
static nativeEnvEntry nativeEntriesHelper[] = {
    // arithmetic
    { .key = "+",        .fn = nativeAdd },
    { .key = "-",        .fn = nativeSub },
    { .key = "*",        .fn = nativeMul },
    { .key = "/",        .fn = nativeDiv },

    // relational
    { .key = "<",        .fn = nativeLess         },
    { .key = "<=",       .fn = nativeLessEqual    },
    { .key = ">",        .fn = nativeGreater      },
    { .key = ">=",       .fn = nativeGreaterEqual },
    { .key = "=",        .fn = nativeEqual        },
    { .key = "!=",       .fn = nativeNotEqual     },
    
    { .key = "symbol?",    .fn = nativeSymbolP    },
    { .key = "number?",    .fn = nativeNumberP    },
    { .key = "bool?",      .fn = nativeBoolP      },
    { .key = "string?",    .fn = nativeStringP    },
    { .key = "pair?",      .fn = nativePairP      },
    { .key = "procedure?", .fn = nativeProcedureP },
    { .key = "null?",      .fn = nativeNullP      },
    { .key = "equal?",     .fn = nativeEq         },

    // environment
    { .key = "define",   .fn = nativeDefine },

    // functions
    { .key = "lambda",   .fn = nativeLambda },

    // sequential
    { .key = "begin",    .fn = nativeBegin },

    // data manipulatoin
    { .key = "quote",    .fn = nativeQuote },
    { .key = "list",     .fn = nativeList  },
    { .key = "cons",     .fn = nativeCons  },
    { .key = "car",      .fn = nativeCar   },
    { .key = "cdr",      .fn = nativeCdr   },
    { .key = "eval",     .fn = nativeEval  },

    // conditionals
    { .key = "if",       .fn = nativeIf     },
    { .key = "and",      .fn = nativeAnd    },
    { .key = "or",       .fn = nativeOr     },
    { .key = "not",      .fn = nativeNot    },
    { .key = "cond",     .fn = nativeCond   },
    { .key = "when",     .fn = nativeWhen   },
    { .key = "unless",   .fn = nativeUnless }
};
#define NUM_NATIVE_ENTRIES \
    (sizeof(nativeEntriesHelper) / sizeof(nativeEnvEntry))

// custom native environment entries helper
extern nativeEnvEntry customNativeEntriesHelper[];

// initializes the native environment
envFrame* initNativeEnvironment() {
    envEntry* head = NULL;
    envEntry* last = NULL;

    // go through all native entries
    size_t i = 0;
    size_t j = 0;
    for(;;) {
        nativeEnvEntry* help;
        
#ifdef USE_CUSTOM_NATIVE_ENTRIES
        // custom entries, if requested
        if(j == NUM_CUSTOM_NATIVE_ENTRIES) break;
        if(i == NUM_NATIVE_ENTRIES) help = &customNativeEntriesHelper[j++];
        else help = &nativeEntriesHelper[i++];
#else
        (void)j;
        if(i == NUM_NATIVE_ENTRIES) break; 
        else help = &nativeEntriesHelper[i++];
#endif
        // get value
        value* val   = nativeMake(NULL, help->fn);

        // check for existing symbol
        envEntry* existing = head;
        while(existing) {
            if(strcmp(existing->key, help->key) == 0) break;
            existing = existing->next;
        }

        // override existing entry
        if(existing) {
            free(existing->value);
            existing->value = val;
            continue;
        }

        // initialize value and assign
        envEntry*       entry = xmalloc(sizeof(envEntry));
        entry->value = val;
        entry->next = NULL;
    
        // initialize entry
        memcpy(entry->key, help->key, SYM_SIZE);

        // concatenate
        if(last) last->next = entry;
        else head = entry;
        last = entry;
    }

    // setup native frame 
    envFrame* nativeFrame = xmalloc(sizeof(envFrame));
    nativeFrame->arena = NULL;
    nativeFrame->root = head;

    return nativeFrame;
}

// -- evaluating

int isTrue(value* val) {
    int fls = val->type == VAL_BOOL && !val->boolean;
    return !fls;
}

value* symbolEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env,
    value* val
) {
    envEntry* entry = environmentQuery(env, val->symbol);
    if(entry) return entry->value;

    eventLog(ERROR, EXEC, "Symbol \"%s\" unknown", val->symbol);
    throw;
}

value* numberEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* boolEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* stringEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* functionApply(arena* a, environment* env, function func, value* args) {
    // get parameters to bind
    value* params = func.params;

    // local environment frame
    envFrame* local = frameNew(a);

    // walk function params alongside cdr
    while(params && params->type != VAL_NIL
    &&    args   && args->type   != VAL_NIL) {
        // bind parameter
        value* arg = valueEvaluate(a, env, args->cons.car);
        frameAdd(local, params->cons.car->symbol, arg);

        // advance
        params = params->cons.cdr;
        args   = args->cons.cdr;
    }

    // check sizes match
    if((params && params->type != VAL_NIL)
    || (args   && args->type   != VAL_NIL)) {
        eventLog(ERROR, EXEC, "Wrong number of arguments");
        frameFree(local);
        throw;
    }

    // push local frame
    framePush(env, local);

    // apply function
    value* result = NULL;
    result = valueEvaluate(a, env, func.body);
    
    // pop local frame
    framePop(env);
    
    return result;
}

value* listEvaluate(arena* a, environment* env, value* val) {
    // get function symbol
    value* car = val->cons.car;

    // evaluate function symbol
    value* func = valueEvaluate(a, env, car);
    
    // get arguments
    value* args = val->cons.cdr;

    // distinguish on callable types
    switch(func->type) {
        case VAL_FUNCTION: return functionApply(a, env, func->func, args);
        case VAL_NATIVE:   return func->native(a, env, args);
        default: break;
    }

    eventLog(ERROR, EXEC, "Trying to call non-callable value");
    throw;
}

value* functionEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* nativeEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* nilEvaluate(
    arena* a __attribute__ ((unused)),
    environment* env __attribute__ ((unused)),
    value* val
) {
    return val;
}

value* valueEvaluate(arena* a, environment* env, value* val) {
    // distinguish value type
    switch(val->type) {
        case VAL_SYMBOL:   return symbolEvaluate(a, env, val);  
        case VAL_NUMBER:   return numberEvaluate(a, env, val);  
        case VAL_BOOL:     return boolEvaluate(a, env, val);  
        case VAL_STRING:   return stringEvaluate(a, env, val);  
        case VAL_CONS:     return listEvaluate(a, env, val);    
        case VAL_FUNCTION: return functionEvaluate(a, env, val);
        case VAL_NATIVE:   return nativeEvaluate(a, env, val);
        case VAL_NIL:      return nilEvaluate(a, env, val);     
        default: return NULL;
    }
}

void scriptRewind(scriptContext* scr) {
    // reset
    arenaReset(&scr->execArena);
    cleanEnvironment(scr->env);
}

value* scriptEvaluate(scriptContext* scr) {
    INIT_JUMPS;

    // evaluate
    value* res = NULL;
    try {
        res = valueEvaluate(&scr->execArena, scr->env, scr->root);
    } catch {
        eventLog(ERROR, EXEC, "Error evaluating script, things may break");
    }

    return res;
}

value* scriptEvaluateFunc(scriptContext* scr, const char* key) {
    INIT_JUMPS;
    
    // get key 
    envEntry* entry = environmentQuery(scr->env, key);
    if(!entry) {
        eventLog(WARN, EXEC, "Script doesn't define key \"%s\"", key);
        return NULL;
    }

    // get function to evaluate
    value* val = entry->value;
    if(val->type != VAL_FUNCTION) {
        eventLog(ERROR, EXEC, "Script doesn't define key \"%s\" as function",
            key);
        return NULL;
    }

    // call function
    value* res = NULL;
    try {
        res = functionApply(&scr->execArena, scr->env, val->func, nilMake());
    } catch {
        eventLog(ERROR, EXEC, "Couldn't apply function \"%s\"", key);
    }

    return res;
}
