#ifndef MATH_H
#define MATH_H

#include <math.h> // fabsf, sqrtf, sinf, cosf, tanf

#define EPSILON 0.001f

// -- utils

#define RAD2DEG (180.0f / M_PI)
#define DEG2RAD (M_PI / 180.0f)

// distance of sun
#define SUN_DISTANCE 500.0f

// shadow map parameters
#define SHADOW_MAP_SIZE 500.0f
#define SHADOW_MAP_NEAR 200.0f
#define SHADOW_MAP_FAR  800.0f

// -- vectors

// generic vector declaration
#define VEC_DECL(n, ...)                               \
    typedef union {                                    \
        struct { float __VA_ARGS__; };                 \
        float dat[n];                                  \
    } float##n;                                        \
                                                       \
    /* vector negation */                              \
    float##n vecNeg##n(float##n v1);                   \
                                                       \
    /* vector component-wise max */                    \
    float##n vecMax##n(float##n v1, float##n v2);      \
                                                       \
    /* vector component-wise min */                    \
    float##n vecMin##n(float##n v1, float##n v2);      \
                                                       \
    /* vector addition */                              \
    float##n vecAdd##n(float##n v1, float##n v2);      \
                                                       \
    /* vector subtraction */                           \
    float##n vecSub##n(float##n v1, float##n v2);      \
                                                       \
    /* vector multiplication by scalar */              \
    float##n vecMul##n(float##n v,  float s);          \
                                                       \
    /* vector division by scalar */                    \
    float##n vecDiv##n(float##n v,  float s);          \
                                                       \
    /* vector dot product */                           \
    float vecDot##n(float##n v1, float##n v2);         \
                                                       \
    /* vector hadamard (component-wise) product */     \
    float##n vecHad##n(float##n v1, float##n v2);      \
                                                       \
    /* vector squared norm */                          \
    float vecNormSqr##n(float##n v);                   \
                                                       \
    /* vector norm */                                  \
    float vecNorm##n(float##n v);                      \
                                                       \
    /* normalizes a vector */                          \
    float##n vecNormalized##n(float##n v);             \
                                                       \
    /* prints a vector */                              \
    void vecPrint##n(float##n v);                      \
                                                       \
    /* qsort() compare function */                     \
    int vecCompare##n(const void* a, const void* b);

// 2D vector
VEC_DECL(2, x, y)

// 3D vector
VEC_DECL(3, x, y, z)

// cross product (for 3D vectors only)
float3 vecCross3(float3 v1, float3 v2);

// 4D vector
VEC_DECL(4, x, y, z, w)

// converts 4D vector to 3D vector
float3 float4ToFloat3(float4 v);

// converts 3D vector to 2D vector
float2 float3ToFloat2(float3 v);

// color vector
typedef union {
    struct { float r, g, b; };
    float dat[3];
} color;

// basic color definitions
#define COLOR_WHITE   ((color){1.0f, 1.0f, 1.0f})
#define COLOR_BLACK   ((color){0.0f, 0.0f, 0.0f})
#define COLOR_RED     ((color){1.0f, 0.0f, 0.0f})
#define COLOR_GREEN   ((color){0.0f, 1.0f, 0.0f})
#define COLOR_BLUE    ((color){0.0f, 0.0f, 1.0f})

// secondary colors
#define COLOR_YELLOW  ((color){1.0f, 1.0f, 0.0f})
#define COLOR_CYAN    ((color){0.0f, 1.0f, 1.0f})
#define COLOR_MAGENTA ((color){1.0f, 0.0f, 1.0f})

// neutral colors
#define COLOR_GRAY    ((color){0.5f, 0.5f, 0.5f})
#define COLOR_DARK_GRAY ((color){0.25f, 0.25f, 0.25f})
#define COLOR_LIGHT_GRAY ((color){0.75f, 0.75f, 0.75f})

// debug colors
#define COLOR_ORANGE  ((color){1.0f, 0.5f, 0.0f})
#define COLOR_PURPLE  ((color){0.6f, 0.2f, 0.8f})
#define COLOR_PINK    ((color){1.0f, 0.4f, 0.6f})
#define COLOR_LIME    ((color){0.5f, 1.0f, 0.0f})
#define COLOR_TEAL    ((color){0.0f, 0.5f, 0.5f})
#define COLOR_BROWN   ((color){0.45f, 0.25f, 0.1f})

// -- matrices

#define MAT_DECL(n, ...)                          \
    typedef union {                               \
        struct { float __VA_ARGS__; };            \
        float##n col[n];                          \
        float dat[n * n];                         \
    } mat##n;                                     \
                                                  \
    /* identity matrix */                         \
    mat##n matEye##n();                           \
                                                  \
    /* absolute matrix */                         \
    mat##n matAbs##n(mat##n m);                   \
                                                  \
    /* matrix from row major array */             \
    mat##n matMake##n(float f[n * n]);            \
                                                  \
    /* vector multiplication by matrix (right) */ \
    float##n matVec##n (mat##n m,  float##n v);   \
                                                  \
    /* matrix addition */                         \
    mat##n matAdd##n(mat##n m1, mat##n m2);       \
                                                  \
    /* matrix subtraction */                      \
    mat##n matSub##n(mat##n m,  mat##n m2);       \
                                                  \
    /* matrix multiplication by scalar */         \
    mat##n matMulSca##n(mat##n m,  float s);      \
                                                  \
    /*  matrix division by scalar */              \
    mat##n matDivSca##n(mat##n m1, float s);      \
                                                  \
    /* matrix multiplication */                   \
    mat##n matMul##n(mat##n m1, mat##n m2);       \
                                                  \
    /* matrix transpose */                        \
    mat##n matTran##n(mat##n m);                  \
                                                  \
    /* prints a matrix */                         \
    void matPrint##n(mat##n m);

// 2x2 matrix
MAT_DECL(2, a, c, b, d)

// 2D matrix determinant 
float matDet2(mat2 m);

// 2D matrix inverse
mat2 matInv2(mat2 m);

// 3x3 matrix
MAT_DECL(3, a, d, g, b, e, h, c, f, i)

// 3D matrix determinant 
float matDet3(mat3 m);

// 3D matrix inverse
mat3 matInv3(mat3 m);

// 4x4 matrix
MAT_DECL(4, a, e, i, m, b, f, j, n, c, g, k, o, d, h, l, p)

// 4D matrix determinant 
float matDet4(mat4 m);

// 4D matrix inverse
mat4 matInv4(mat4 m);

// converts 4x4 matrix to 3x3 matrix (upper-left)
mat3 mat4ToMat3(mat4 m);

// converts 3x3 matrix to 2x2 matrix (upper-left)
mat2 mat3ToMat2(mat3 m);

// gets a perspective projection matrix
mat4 matPersp(float fov, float near, float far, float aspect);

// gets an orthographic projection matrix
mat4 matOrtho(float left, float right,
              float bottom, float top,
              float near, float far);

// -- quaternions

// quaternion
typedef union {
    struct { float x, y, z, w; };
    struct {
        float3 v;
        float w;
    } vec;
    float dat[4];
} quat;

// identity quaternion
quat quatIdent();

// quaternion addition 
quat quatAdd(quat q1, quat q2);

// quaternion subtraction 
quat quatSub(quat q1, quat q2);

// quaternion multiplication by scalar
quat quatMulSca(quat q, float s);

// quaternion division by scalar
quat quatDivSca(quat q, float s);

// quaternion multiplication
quat quatMul(quat q1, quat q2);

// quaternion conjugate
quat quatConj(quat q);

// quaternion inverse
quat quatInv(quat q);

// quaternion squared norm 
float quatNormSqr(quat q);

// quaternion norm
float quatNorm(quat q);

// normalizes a quaternion
quat quatNormalized(quat q);

// builds quaternion from axis and angles
quat quatAngleAxis(float angle, float3 axis);

// rotates vector by quaternion
float3 quatRotate(quat q, float3 v);

// quaternion to 3x3 matrix
mat3 quatToMat3(quat q);

// quaternion to 4x4 matrix
mat4 quatToMat4(quat q);

// quaternion to euler, XYZ intrinsic
float3 quatToEuler(quat q);

// euler to quaternion, XYZ intrinsic
quat eulerToQuat(float3 e);

// prints a quaternion
void quatPrint(quat q);

// -- transform

// definition of transform
typedef struct {
    // position
    float3 position;

    // rotation
    quat rotation;

    // scale
    float3 scale;
} transform;

// identity transform
transform transformIdent();

// translation to 4x4 matrix
mat4 translationToMat4(float3 v);

// scale to 4x4 matrix
mat4 scaleToMat4(float3 s);

// transform to 4x4 matrix
mat4 transformToMat4(transform t);

// prints a transform
void transformPrint(transform t);

// extracts position from a transform matrix
float3 mat4ExPosition(mat4* m);

// extracts forward vector from a transform matrix
float3 mat4ExForward(mat4* m);

// extracts up vector from a transform matrix
float3 mat4ExUp(mat4* m);

// extracts right vector from a transform matrix
float3 mat4ExRight(mat4* m);

// applies a 4x4 transform matrix to a 3D point (with homogeneous divide)
float3 mat4TransformPoint(mat4 m, float3 v);

// applies a 4x4 transform matrix to a 3D direction
float3 mat4TransformDir(mat4 m, float3 v);

// generates light projectino matrix from light vector
mat4 mat4LightProjection(mat4* m);

#endif
