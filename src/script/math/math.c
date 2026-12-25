#include "arena/arena.h"         // arena allocator
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "math/math.h"           // float3, mat4, quat, transform
#include "script/lisp/execute.h" // Lisp AST constructors & evaluators
#include "script/lisp/lisp.h"    // value, environment, scriptContext
#include "script/math/math.h"    // Lisp native math bindings

// matrix / vector getters / setters
extern value* vectorGet(arena* a, void* vec, int n);
extern void vectorSet(void* vec, int n, const value* val);
extern value* matrixGet(arena* a, void* vec, int n);
extern void matrixSet(void* vec, int n, const value* val);

// typedef for vector arithmetic functions
typedef void (*vecArithmFunc)(float* a, float* b, int n, float* buf);

// typedef for matrix arithmetic functions
typedef void (*matArithmFunc)(float* a, float* b, int n, float* buf);

// tries to get vector, buf must be sized to contain at least a 4D vector
// returns -1 on failure
int isVector(float* buf, value* val) {
    int dim = 0;

    for(int i = 0; i < 4; i++) {
        // check for cons
        if(val->type != VAL_CONS) break;

        // check for number
        value* num = val->cons.car;
        if(num->type != VAL_NUMBER) return -1;

        // advance
        buf[dim++] = num->number;
        val = val->cons.cdr;
    }

    if(val->type != VAL_NIL) return -1;
    if(dim < 2) return -1;

    return dim;
}

// tries to get matrix, buf must be sized to contain at least a 4x4 matrix
// writes column-major
// returns -1 on failure
int isMatrix(float* buf, value* val) {
    int dim = -1;
    int rows = 0;

    for(int i = 0; i < 4; i++) {
        // check for cons
        if(val->type != VAL_CONS) break;

        // check for row
        value* row = val->cons.car;
        float tmp[4];

        int cols = isVector(tmp, row);
        if(cols < 0) return -1;

        if(dim != -1 && cols != dim) return -1;
        dim = cols;

        // transpose into column-major storage
        for(int c = 0; c < cols; c++)
            buf[c * dim + rows] = tmp[c];

        rows++;

        // advance row
        val = val->cons.cdr;
    }

    if(val->type != VAL_NIL) return -1;
    if(dim != rows || dim < 2) return -1;

    return dim;
}

// argument extraction helpers
#define ARGS_UNARY(dst, opName)                       \
    ARG_NEXT(dst, opName " requires first argument"); \
    ARG_END("Invalid argument to " opName)

#define ARGS_BINARY(lhs, rhs, opName)                    \
    ARG_NEXT(lhs, opName " requires first argument");    \
    ARG_NEXT(rhs, "Invalid lhs arguments to " opName);   \
    ARG_END("Invalid rhs arguments to " opName)

// dimension dispatch helpers
#define DISPATCH_234_BIN(n, type, dst, fn, lhs, rhs, err) \
    switch(n) {                                           \
        case 2: *(type##2*)(dst) = fn##2(*(type##2*)(lhs), *(type##2*)(rhs)); break; \
        case 3: *(type##3*)(dst) = fn##3(*(type##3*)(lhs), *(type##3*)(rhs)); break; \
        case 4: *(type##4*)(dst) = fn##4(*(type##4*)(lhs), *(type##4*)(rhs)); break; \
        default: err;                                     \
    }

#define DISPATCH_234_SCA(n, type, dst, fn, lhs, sca, err) \
    switch(n) {                                           \
        case 2: *(type##2*)(dst) = fn##2(*(type##2*)(lhs), (sca)); break; \
        case 3: *(type##3*)(dst) = fn##3(*(type##3*)(lhs), (sca)); break; \
        case 4: *(type##4*)(dst) = fn##4(*(type##4*)(lhs), (sca)); break; \
        default: err;                                     \
    }

#define DISPATCH_234_UN(n, type, dst, fn, val, err)       \
    switch(n) {                                           \
        case 2: *(type##2*)(dst) = fn##2(*(type##2*)(val)); break; \
        case 3: *(type##3*)(dst) = fn##3(*(type##3*)(val)); break; \
        case 4: *(type##4*)(dst) = fn##4(*(type##4*)(val)); break; \
        default: err;                                     \
    }

#define DISPATCH_234_RET(n, type, res, fn, val, err)      \
    switch(n) {                                           \
        case 2: (res) = fn##2(*(type##2*)(val)); break;   \
        case 3: (res) = fn##3(*(type##3*)(val)); break;   \
        case 4: (res) = fn##4(*(type##4*)(val)); break;   \
        default: err;                                     \
    }

// definition of native vector/matrix arithmetic function
value* nativeVecArithm(
    arena* a,
    environment* env,
    value* args,
    arithmFunc scaFunc,
    vecArithmFunc vecFunc,
    matArithmFunc matFunc
) {
    ARGS_BINARY(lhs, rhs, "vector arithmetic op.");

    // check if scalars 
    if(lhs->type == VAL_NUMBER
    && rhs->type == VAL_NUMBER) {
        return numberMake(a, scaFunc(lhs->number, rhs->number));
    }

    // argument buffers
    mat4 lhsVal;
    mat4 rhsVal;
    mat4 result;
    
    // check if vectors
    int lhsN = isVector((float*)&lhsVal, lhs);
    int rhsN = isVector((float*)&rhsVal, rhs);

    if(lhsN != -1
    && rhsN != -1
    && lhsN == rhsN) {
        vecFunc((float*)&lhsVal, (float*)&rhsVal, lhsN, (float*)&result);
        return vectorGet(a, (float*)&result, lhsN);
    }

    // check if matrices
    lhsN = isMatrix((float*)&lhsVal, lhs);
    rhsN = isMatrix((float*)&rhsVal, rhs);
    
    if(lhsN != -1
    && rhsN != -1
    && lhsN == rhsN) {
        matFunc((float*)&lhsVal, (float*)&rhsVal, lhsN, (float*)&result);
        return matrixGet(a, (float*)&result, lhsN);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to vector arithmetic op.");
    throw;
}

#define VEC_MAT_ARITHM_OP(name, scaFn, vecFn, matFn)                  \
    extern float scaFn(float a, float b);                             \
    void vec##name(float* a, float* b, int n, float* buf) {           \
        DISPATCH_234_BIN(n, float, buf, vecFn, a, b, break);          \
    }                                                                 \
    void mat##name(float* a, float* b, int n, float* buf) {           \
        DISPATCH_234_BIN(n, mat, buf, matFn, a, b, break);            \
    }                                                                 \
    value* nativeVec##name(arena* a, environment* env, value* args) { \
        return nativeVecArithm(a, env, args, scaFn, vec##name, mat##name); \
    }

VEC_MAT_ARITHM_OP(Add, add, vecAdd, matAdd)
VEC_MAT_ARITHM_OP(Sub, sub, vecSub, matSub)

// typedef for scalar and vector arithmetic functions
typedef void (*vecScaArithmFunc)(float* a, float b, int n, float* buf);

// typedef for scalar and matrix arithmetic functions
typedef void (*matScaArithmFunc)(float* a, float b, int n, float* buf);

// definition of native scalar and vector/matrix arithmetic function
value* nativeVecScaArithm(
    arena* a,
    environment* env,
    value* args,
    arithmFunc scaFunc,
    vecScaArithmFunc vecFunc,
    matScaArithmFunc matFunc
) {
    ARGS_BINARY(lhs, rhs, "vector arithmetic op.");

    // check if scalars
    if(lhs->type == VAL_NUMBER
    && rhs->type == VAL_NUMBER) {
        return numberMake(a, scaFunc(lhs->number, rhs->number));
    }

    // argument buffers
    mat4 lhsVal;
    mat4 rhsVal;
    mat4 result;

    // check if vectors
    int lhsN = isVector((float*)&lhsVal, lhs);
    int rhsN = isVector((float*)&rhsVal, rhs);

    if(lhsN != -1 && rhs->type == VAL_NUMBER) {
        vecFunc((float*)&lhsVal, rhs->number, lhsN, (float*)&result);
        return vectorGet(a, (float*)&result, lhsN);
    }

    if(rhsN != -1 && lhs->type == VAL_NUMBER) {
        vecFunc((float*)&rhsVal, lhs->number, rhsN, (float*)&result);
        return vectorGet(a, (float*)&result, rhsN);
    }

    // check if matrices
    lhsN = isMatrix((float*)&lhsVal, lhs);
    rhsN = isMatrix((float*)&rhsVal, rhs);

    if(lhsN != -1 && rhs->type == VAL_NUMBER) {
        matFunc((float*)&lhsVal, rhs->number, lhsN, (float*)&result);
        return matrixGet(a, (float*)&result, lhsN);
    }

    if(rhsN != -1 && lhs->type == VAL_NUMBER) {
        matFunc((float*)&rhsVal, lhs->number, rhsN, (float*)&result);
        return matrixGet(a, (float*)&result, rhsN);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to vector arithmetic op.");
    throw;
}

// definition of native vector mul function helper
extern float mul(float a, float b);

value* nativeVecMul(arena* a, environment* env, value* args) {
    ARGS_BINARY(lhs, rhs, "vector multiplication");

    // check if scalars
    if(lhs->type == VAL_NUMBER
    && rhs->type == VAL_NUMBER) {
        return numberMake(a, mul(lhs->number, rhs->number));
    }

    // argument buffers
    mat4 lhsVal;
    mat4 rhsVal;
    mat4 result;

    // check if vector by scalar
    int lhsN = isVector((float*)&lhsVal, lhs);

    if(lhsN != -1 && rhs->type == VAL_NUMBER) {
        DISPATCH_234_SCA(lhsN, float, &result, vecMul, &lhsVal, rhs->number, {
            eventLog(ERROR, EXEC, "Invalid argument size to vector multiplication");
            throw;
        });
        return vectorGet(a, (float*)&result, lhsN);
    }

    // check if matrix by scalar
    lhsN = isMatrix((float*)&lhsVal, lhs);

    if(lhsN != -1 && rhs->type == VAL_NUMBER) {
        DISPATCH_234_SCA(lhsN, mat, &result, matMulSca, &lhsVal, rhs->number, {
            eventLog(ERROR, EXEC, "Invalid argument size to matrix multiplication");
            throw;
        });
        return matrixGet(a, (float*)&result, lhsN);
    }

    // check if matrix by vector
    lhsN = isMatrix((float*)&lhsVal, lhs);
    int rhsN = isVector((float*)&rhsVal, rhs);

    if(lhsN != -1
    && rhsN != -1
    && lhsN == rhsN) {
        switch(lhsN) {
            case 2: *(float2*)&result = matVec2(*(mat2*)&lhsVal, *(float2*)&rhsVal); break;
            case 3: *(float3*)&result = matVec3(*(mat3*)&lhsVal, *(float3*)&rhsVal); break;
            case 4: *(float4*)&result = matVec4(*(mat4*)&lhsVal, *(float4*)&rhsVal); break;
            default: {
                eventLog(ERROR, EXEC, "Invalid argument sizes to matrix vector multiplication");
                throw;
            }
        }
        return vectorGet(a, (float*)&result, lhsN);
    }

    // check if matrix by matrix
    lhsN = isMatrix((float*)&lhsVal, lhs);
    rhsN = isMatrix((float*)&rhsVal, rhs);

    if(lhsN != -1
    && rhsN != -1
    && lhsN == rhsN) {
        DISPATCH_234_BIN(lhsN, mat, &result, matMul, &lhsVal, &rhsVal, {
            eventLog(ERROR, EXEC, "Invalid argument sizes to matrix multiplication");
            throw;
        });
        return matrixGet(a, (float*)&result, lhsN);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to vector multiplication");
    throw;
}

// definition of native vector division function helpers
extern float divs(float a, float b);
void vecDiv(float* a, float b, int n, float* buf) {
    DISPATCH_234_SCA(n, float, buf, vecDiv, a, b, break);
}
void matDiv(float* a, float b, int n, float* buf) {
    DISPATCH_234_SCA(n, mat, buf, matDivSca, a, b, break);
}

value* nativeVecDiv(arena* a, environment* env, value* args) {
    return nativeVecScaArithm(a, env, args,
        divs,
        vecDiv,
        matDiv
    );
}

value* nativeVecCross(arena* a, environment* env, value* args) {
    ARGS_BINARY(lhs, rhs, "vector cross");

    // argument buffers
    mat4 lhsVal;
    mat4 rhsVal;
    mat4 result;
    
    // check if vectors
    int lhsN = isVector((float*)&lhsVal, lhs);
    int rhsN = isVector((float*)&rhsVal, rhs);

    if(lhsN == 3 && rhsN == 3) {
        *(float3*)&result = vecCross3(*(float3*)&lhsVal, *(float3*)&rhsVal);
        return vectorGet(a, (float*)&result, 3);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to vector cross");
    throw;
}

#define VEC_BINARY_SCA_OP(name, cFn, opName)                          \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_BINARY(lhs, rhs, opName);                                \
        mat4 lhsVal, rhsVal;                                          \
        float result;                                                 \
        int lhsN = isVector((float*)&lhsVal, lhs);                    \
        int rhsN = isVector((float*)&rhsVal, rhs);                    \
        if(lhsN != -1 && rhsN != -1 && lhsN == rhsN) {                \
            switch(lhsN) {                                            \
                case 2: result = cFn##2(*(float2*)&lhsVal, *(float2*)&rhsVal); break; \
                case 3: result = cFn##3(*(float3*)&lhsVal, *(float3*)&rhsVal); break; \
                case 4: result = cFn##4(*(float4*)&lhsVal, *(float4*)&rhsVal); break; \
                default: {                                            \
                    eventLog(ERROR, EXEC, "Invalid argument sizes to " opName); \
                    throw;                                            \
                }                                                     \
            }                                                         \
            return numberMake(a, result);                             \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid arguments to " opName);        \
        throw;                                                        \
    }

#define VEC_BINARY_VEC_OP(name, cFn, opName)                          \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_BINARY(lhs, rhs, opName);                                \
        mat4 lhsVal, rhsVal, result;                                  \
        int lhsN = isVector((float*)&lhsVal, lhs);                    \
        int rhsN = isVector((float*)&rhsVal, rhs);                    \
        if(lhsN != -1 && rhsN != -1 && lhsN == rhsN) {                \
            DISPATCH_234_BIN(lhsN, float, &result, cFn, &lhsVal, &rhsVal, { \
                eventLog(ERROR, EXEC, "Invalid argument sizes to " opName); \
                throw;                                                \
            });                                                       \
            return vectorGet(a, (float*)&result, lhsN);               \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid arguments to " opName);        \
        throw;                                                        \
    }

#define VEC_UNARY_SCA_OP(name, cFn, opName)                           \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_UNARY(vec, opName);                                      \
        mat4 vecVal;                                                  \
        float result;                                                 \
        int vecN = isVector((float*)&vecVal, vec);                    \
        if(vecN != -1) {                                              \
            DISPATCH_234_RET(vecN, float, result, cFn, &vecVal, {     \
                eventLog(ERROR, EXEC, "Invalid argument size to " opName); \
                throw;                                                \
            });                                                       \
            return numberMake(a, result);                             \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid argument to " opName);         \
        throw;                                                        \
    }

#define VEC_UNARY_VEC_OP(name, cFn, opName)                           \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_UNARY(vec, opName);                                      \
        mat4 vecVal, result;                                          \
        int vecN = isVector((float*)&vecVal, vec);                    \
        if(vecN != -1) {                                              \
            DISPATCH_234_UN(vecN, float, &result, cFn, &vecVal, {     \
                eventLog(ERROR, EXEC, "Invalid argument size to " opName); \
                throw;                                                \
            });                                                       \
            return vectorGet(a, (float*)&result, vecN);               \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid argument to " opName);         \
        throw;                                                        \
    }

#define MAT_UNARY_MAT_OP(name, cFn, opName)                           \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_UNARY(mat, opName);                                      \
        mat4 matVal, result;                                          \
        int matN = isMatrix((float*)&matVal, mat);                    \
        if(matN != -1) {                                              \
            DISPATCH_234_UN(matN, mat, &result, cFn, &matVal, {       \
                eventLog(ERROR, EXEC, "Invalid argument size to " opName); \
                throw;                                                \
            });                                                       \
            return matrixGet(a, (float*)&result, matN);               \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid argument to " opName);         \
        throw;                                                        \
    }

#define MAT_UNARY_SCA_OP(name, cFn, opName)                           \
    value* native##name(arena* a, environment* env, value* args) {    \
        ARGS_UNARY(mat, opName);                                      \
        mat4 matVal;                                                  \
        float result;                                                 \
        int matN = isMatrix((float*)&matVal, mat);                    \
        if(matN != -1) {                                              \
            DISPATCH_234_RET(matN, mat, result, cFn, &matVal, {       \
                eventLog(ERROR, EXEC, "Invalid argument size to " opName); \
                throw;                                                \
            });                                                       \
            return numberMake(a, result);                             \
        }                                                             \
        eventLog(ERROR, EXEC, "Invalid argument to " opName);         \
        throw;                                                        \
    }

VEC_BINARY_SCA_OP(VecDot,        vecDot,        "vector dot")
VEC_BINARY_VEC_OP(VecHadamard,   vecHad,        "vector hadamard")
VEC_UNARY_SCA_OP (VecNormSqr,    vecNormSqr,    "vector norm squared")
VEC_UNARY_SCA_OP (VecNorm,       vecNorm,       "vector norm")
VEC_UNARY_VEC_OP (VecNormalized, vecNormalized, "vector normalize")
MAT_UNARY_MAT_OP (MatTran,       matTran,       "matrix transpose")
MAT_UNARY_SCA_OP (MatDet,        matDet,        "matrix determinant")
MAT_UNARY_MAT_OP (MatInv,        matInv,        "matrix inverse")

value* nativeQuatAdd(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion add requires first argument");
        throw;
    }

    // get arguments
    value* lhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid lhs arguments to quaternion add");
        throw;
    }

    value* rhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid rhs arguments to quaternion add");
        throw;
    }

    // argument buffers
    quat lhsVal;
    quat rhsVal;
    quat result;

    // check if quaternions
    if(isVector((float*)&lhsVal, lhs) == 4
    && isVector((float*)&rhsVal, rhs) == 4) {
        result = quatAdd(lhsVal, rhsVal);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to quaternion add");
    throw;
}

value* nativeQuatSub(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion sub requires first argument");
        throw;
    }

    // get arguments
    value* lhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid lhs arguments to quaternion sub");
        throw;
    }

    value* rhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid rhs arguments to quaternion sub");
        throw;
    }

    // argument buffers
    quat lhsVal;
    quat rhsVal;
    quat result;

    // check if quaternions
    if(isVector((float*)&lhsVal, lhs) == 4
    && isVector((float*)&rhsVal, rhs) == 4) {
        result = quatSub(lhsVal, rhsVal);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to quaternion sub");
    throw;
}

value* nativeQuatMul(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion multiplication requires first argument");
        throw;
    }

    // get arguments
    value* lhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid lhs arguments to quaternion multiplication");
        throw;
    }

    value* rhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid rhs arguments to quaternion multiplication");
        throw;
    }

    // argument buffers
    quat lhsVal;
    quat rhsVal;
    quat result;

    // check if quaternion by scalar
    if(rhs->type == VAL_NUMBER
    && isVector((float*)&lhsVal, lhs) == 4) {
        result = quatMulSca(lhsVal, rhs->number);
        return vectorGet(a, (float*)&result, 4);
    }

    // check if quaternion by quaternion
    if(isVector((float*)&lhsVal, lhs) == 4
    && isVector((float*)&rhsVal, rhs) == 4) {
        result = quatMul(lhsVal, rhsVal);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to quaternion multiplication");
    throw;
}

value* nativeQuatDivSca(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion scalar division requires first argument");
        throw;
    }

    // get arguments
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid quaternion arguments to scalar division");
        throw;
    }

    value* sca = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid scalar arguments to quaternion division");
        throw;
    }

    // check scalar
    if(sca->type != VAL_NUMBER) {
        eventLog(ERROR, EXEC, "Quaternion scalar division requires a scalar");
        throw;
    }

    // argument buffers
    quat quatBuf;
    quat result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatDivSca(quatBuf, sca->number);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to scalar division");
    throw;
}

value* nativeQuatConj(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion conjugate requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion conjugate");
        throw;
    }

    // argument buffers
    quat quatBuf;
    quat result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatConj(quatBuf);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to conjugate");
    throw;
}

value* nativeQuatInv(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion inverse requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion inverse");
        throw;
    }

    // argument buffers
    quat quatBuf;
    quat result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatInv(quatBuf);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to inverse");
    throw;
}

value* nativeQuatNormSqr(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion norm squared requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion norm squared");
        throw;
    }

    // argument buffers
    quat quatBuf;
    float result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatNormSqr(quatBuf);
        return numberMake(a, result);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to norm squared");
    throw;
}

value* nativeQuatNorm(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion norm requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion norm");
        throw;
    }

    // argument buffers
    quat quatBuf;
    float result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatNorm(quatBuf);
        return numberMake(a, result);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to norm");
    throw;
}

value* nativeQuatNormalized(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion normalize requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion normalize");
        throw;
    }

    // argument buffers
    quat quatBuf;
    quat result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatNormalized(quatBuf);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to normalize");
    throw;
}

value* nativeQuatAngleAxis(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion angle-axis requires first argument");
        throw;
    }

    // get arguments
    value* angle = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid angle arguments to quaternion angle-axis");
        throw;
    }

    value* axis = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid axis arguments to quaternion angle-axis");
        throw;
    }

    // check angle
    if(angle->type != VAL_NUMBER) {
        eventLog(ERROR, EXEC, "Quaternion angle-axis requires a scalar angle");
        throw;
    }

    // argument buffers
    float3 axisVal;
    quat result;

    // check if axis is a 3D vector
    if(isVector((float*)&axisVal, axis) == 3) {
        result = quatAngleAxis(angle->number, axisVal);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid axis argument to quaternion angle-axis");
    throw;
}

value* nativeQuatRotate(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion rotate requires first argument");
        throw;
    }

    // get arguments
    value* lhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Invalid quaternion arguments to rotate");
        throw;
    }

    value* rhs = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid vector arguments to quaternion rotate");
        throw;
    }

    // argument buffers
    quat quatVal;
    float3 vecVal;
    float3 result;

    // check arguments
    if(isVector((float*)&quatVal, lhs) == 4
    && isVector((float*)&vecVal, rhs) == 3) {
        result = quatRotate(quatVal, vecVal);
        return vectorGet(a, (float*)&result, 3);
    }

    eventLog(ERROR, EXEC, "Invalid arguments to quaternion rotate");
    throw;
}

value* nativeQuatToEuler(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Quaternion to euler requires first argument");
        throw;
    }

    // get argument
    value* quatVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to quaternion to euler");
        throw;
    }

    // argument buffers
    quat quatBuf;
    float3 result;

    // check if quaternion
    if(isVector((float*)&quatBuf, quatVal) == 4) {
        result = quatToEuler(quatBuf);
        return vectorGet(a, (float*)&result, 3);
    }

    eventLog(ERROR, EXEC, "Invalid quaternion argument to euler conversion");
    throw;
}

value* nativeEulerToQuat(arena* a, environment* env, value* args) {
    if(args->type != VAL_CONS) {
        eventLog(ERROR, EXEC, "Euler to quaternion requires first argument");
        throw;
    }

    // get argument
    value* eulerVal = valueEvaluate(a, env, args->cons.car);
    args = args->cons.cdr;

    if(args->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Invalid argument to euler to quaternion");
        throw;
    }

    // argument buffers
    float3 eulerBuf;
    quat result;

    // check if euler angles
    if(isVector((float*)&eulerBuf, eulerVal) == 3) {
        result = eulerToQuat(eulerBuf);
        return vectorGet(a, (float*)&result, 4);
    }

    eventLog(ERROR, EXEC, "Invalid euler argument to quaternion conversion");
    throw;
}
