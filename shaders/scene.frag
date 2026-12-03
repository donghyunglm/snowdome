#version 330 core
in vec3 vWorldPosition;
in vec3 vWorldNormal;
in vec2 vUV;
uniform vec3 uColor;
uniform vec3 uLightDirection;
uniform vec3 uCameraPosition;
uniform float uAmbient;
uniform float uAlpha;
out vec4 FragColor;
void main(){ vec3 N=normalize(vWorldNormal); vec3 L=normalize(-uLightDirection); vec3 V=normalize(uCameraPosition-vWorldPosition); vec3 H=normalize(L+V); float d=max(dot(N,L),0.0); float s=pow(max(dot(N,H),0.0),24.0); vec3 c=uColor*(uAmbient+0.78*d)+vec3(0.16)*s; FragColor=vec4(c,uAlpha); }


