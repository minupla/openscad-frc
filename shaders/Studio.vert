#version 120

attribute vec3 barycentric;

varying vec3 vBC;
varying vec3 vEyePos;
varying vec3 vEyeNormal;
varying vec3 vObjPos;
varying vec3 vObjNormal;
varying vec4 vColor;

void main(void) {
  vec4 eyePos = gl_ModelViewMatrix * gl_Vertex;
  vEyePos = eyePos.xyz;
  vEyeNormal = normalize(gl_NormalMatrix * gl_Normal);
  vObjPos = gl_Vertex.xyz;
  vObjNormal = gl_Normal;
  vColor = gl_Color;
  vBC = barycentric;
  gl_ClipVertex = eyePos;
  gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
}
