#version 430 core

/*
 * Vert code of skybox shader. What we want to do is:
 * - Take in the skybox mesh attributes and camera transforms;
 * - Pass the vertex position as sky direction to the frag code;
 * - Calculate projected vertex position and pass it to gl_Position;
 * - Force depth to the far plane so the skybox is rendered behind
 *   the rest of the scene.
 *
 * The frag code uses the sky direction to sample the cubemap.
 */

                                    // attribute      format
layout(location = 0) in vec3 aPos;  // vertex         x, y, z

                                    // output         format
/* gl_Position */                   // out position   x, y, z (implicit)
out vec3 skyDir;                    // out sky vector x, y, z

                                    // uniform        format
uniform mat4 uView;                 // view           matrix
uniform mat4 uProjection;           // projection     matrix

void main() {
    // pass vertex position as sky direction
    skyDir = aPos;

    // calculate projected position
    // force depth to the far plane (z = w)
    gl_Position = (uProjection * uView * vec4(aPos, 1.0)).xyww;
}
