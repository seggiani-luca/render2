#version 420 core

/*
 * Frag code of standard shader.
 */

                                  // input               format
in vec2 vUV;                      // vertex UV           u, v 
in vec3 vNormal;                  // vertex normal       x, y, z
in vec3 vColor;                   // vertex color        r, g, b
in vec3 vViewDir;                 // view vector         x, y, z

                                  // output              format
out vec4 oColor;                  // out color           color

                                  // uniform             format
uniform vec3 uAlbedoCol;          // albedo              color
uniform sampler2D uAlbedoMap;     // albedo map          texture 
uniform vec3 uMetallicCol;        // metallic            color
uniform sampler2D uMetallicMap;   // metallic map        texture 
uniform float uRoughness;         // roughness value     float
uniform sampler2D uRoughnessMap;  // roughness map       texture 
uniform vec3 uSunDir;             // sun direction       x, y, z
uniform vec3 uSunCol;             // sun tint            color
uniform vec3 uAmbientCol;         // ambient tint        color
uniform sampler2D uAmbientMap;    // ambient map         texture
uniform bool uHasAmbientMap;      // ambient map flag    bool
uniform bool uHasAlbedoMap;       // albedo map flag     bool
uniform bool uHasMetallicMap;     // metallic map flag   bool
uniform bool uHasRoughnessMap;    // roughness map flag  bool

void main() {
	oColor = vec4(vColor, 1.0);
}
