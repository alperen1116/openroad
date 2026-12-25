#pragma once

#ifdef OR_GLES
static const char* GLSL_VER = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DShadow;\n";
#else
static const char* GLSL_VER = "#version 330 core\n";
#endif

static const char* VS_HEAD = R"GLSL(
uniform mat4 uVP;
uniform mat4 uRefl;
uniform float uClipOn;
uniform float uWy;
void emit(vec3 wp){
  gl_Position = uVP * (uRefl * vec4(wp, 1.0));
  gl_ClipDistance[0] = mix(1.0, wp.y - uWy, uClipOn);
}
)GLSL";

static const char* FS_HEAD = R"GLSL(
uniform vec3 uSunDir;
uniform vec3 uSunCol;
uniform vec3 uCam;
uniform vec3 uFogColor;
uniform float uFogDen;
uniform float uExposure;
uniform float uTime;
uniform float uLinearOut;
uniform float uWy;
uniform sampler2DShadow uShadowMap;
uniform mat4 uShadowVP;
uniform float uShadowOn;
uniform float uShadowTexel;

float hash12(vec2 p){
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p){
  vec2 i = floor(p); vec2 f = fract(p);
  f = f*f*(3.0-2.0*f);
  float a = hash12(i), b = hash12(i+vec2(1,0)), c = hash12(i+vec2(0,1)), d = hash12(i+vec2(1,1));
  return mix(mix(a,b,f.x), mix(c,d,f.x), f.y);
}
vec3 skyCol(vec3 d){
  float y = clamp(d.y, 0.0, 1.0);
  vec3 hor = vec3(0.60, 0.62, 0.62);
  vec3 zen = vec3(0.21, 0.27, 0.37);
  vec3 c = mix(hor, zen, pow(y, 0.5));
  float s = max(dot(d, uSunDir), 0.0);
  c += vec3(1.0, 0.85, 0.6) * (pow(s, 6.0) * 0.12 + pow(s, 40.0) * 0.25);
  float below = clamp(-d.y * 5.0, 0.0, 1.0);
  c = mix(c, uFogColor * 0.9, below);
  return c;
}
vec3 aces(vec3 x){
  float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
  return clamp((x*(a*x+b))/(x*(c*x+d)+e), 0.0, 1.0);
}
vec3 finishColor(vec3 c, float dist){
  float f = 1.0 - exp(-dist*dist*uFogDen*uFogDen);
  c = mix(c, uFogColor, f);
  if (uLinearOut > 0.5) return c;
  c = aces(c * uExposure);
  return pow(c, vec3(1.0/2.2));
}
float shadowAt(vec3 wp, vec3 n){
  if (uShadowOn < 0.5) return 1.0;
  vec4 sp = uShadowVP * vec4(wp + n*0.06, 1.0);
  vec3 p = sp.xyz / sp.w * 0.5 + 0.5;
  if (p.z > 1.0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) return 1.0;
  float s = 0.0;
  for (int x = -1; x <= 1; x++)
    for (int y = -1; y <= 1; y++)
      s += texture(uShadowMap, vec3(p.xy + vec2(x, y) * uShadowTexel, p.z - 0.0008));
  s /= 9.0;
  float e = smoothstep(0.80, 1.0, max(abs(p.x-0.5), abs(p.y-0.5)) * 2.0);
  return mix(s, 1.0, e);
}
)GLSL";

// ---------------- sky ----------------
static const char* SKY_VS = R"GLSL(
out vec2 vNdc;
void main(){
  vec2 v = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
  vNdc = v;
  gl_Position = vec4(v, 0.9999, 1.0);
}
)GLSL";

static const char* SKY_FS = R"GLSL(
in vec2 vNdc;
out vec4 oCol;
uniform mat3 uInvRot;
uniform float uTanH;
uniform float uAspect;
uniform float uSkyFlip;
void main(){
  vec3 d = normalize(uInvRot * vec3(vNdc.x * uTanH * uAspect, vNdc.y * uTanH, -1.0));
  if (uSkyFlip > 0.5) d.y = -d.y;
  vec3 c = skyCol(d);
  vec2 cp = d.xz / (abs(d.y) + 0.25) * 1.3 + vec2(uTime * 0.01, 0.0);
  float cl = vnoise(cp) * 0.55 + vnoise(cp * 2.3) * 0.3 + vnoise(cp * 5.1) * 0.15;
  c *= 0.82 + 0.34 * cl;
  float h = smoothstep(0.0, 0.22, d.y);
  c = mix(uFogColor, c, h);
  oCol = vec4(finishColor(c, 0.0), 1.0);
}
)GLSL";

// ---------------- terrain ----------------
static const char* TERRAIN_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in float aSd;
out vec3 vPos; out vec3 vN; out float vSd;
void main(){
  vPos = aPos; vN = aNrm; vSd = aSd;
  emit(aPos);
}
)GLSL";

static const char* TERRAIN_FS = R"GLSL(
in vec3 vPos; in vec3 vN; in float vSd;
out vec4 oCol;
void main(){
  vec3 N0 = normalize(vN);
  vec2 q = vPos.xz;
  float n1 = vnoise(q * 0.45);
  float n2 = vnoise(q * 2.3);
  float n3 = vnoise(q * 11.0);
  float e = 0.12;
  float bx = vnoise((q + vec2(e, 0.0)) * 3.1) - vnoise((q - vec2(e, 0.0)) * 3.1);
  float bz = vnoise((q + vec2(0.0, e)) * 3.1) - vnoise((q - vec2(0.0, e)) * 3.1);
  vec3 N = normalize(N0 + vec3(-bx, 0.0, -bz) * 0.30);
  float slope = 1.0 - N0.y;
  float ad = abs(vSd);
  float road = 1.0 - smoothstep(2.4, 4.3, ad + (n1 - 0.5) * 1.7);
  float rut = road * (1.0 - smoothstep(0.0, 0.5, abs(ad - 1.0 + (n2 - 0.5) * 0.45)));
  vec3 snow = vec3(0.70, 0.74, 0.81) * (0.93 + 0.07 * n3);
  vec3 packedC = vec3(0.27, 0.29, 0.33);
  vec3 dirt = vec3(0.09, 0.065, 0.045);
  vec3 rock = vec3(0.17, 0.17, 0.19);
  vec3 alb = mix(snow, packedC, road * 0.85);
  float mud = road * smoothstep(0.45, 0.8, n2 * 0.7 + n3 * 0.3) * 0.6 + rut * 0.55;
  alb = mix(alb, dirt, clamp(mud, 0.0, 1.0));
  float rockAmt = smoothstep(0.36, 0.60, slope + (n3 - 0.5) * 0.15);
  alb = mix(alb, rock, rockAmt);
  float wetL = 1.0 - smoothstep(uWy + 0.05, uWy + 1.1, vPos.y);
  alb *= mix(1.0, 0.55, wetL);
  float gloss = clamp(road * 0.30 + rut * 0.35 + wetL * 0.85, 0.0, 1.0) * (1.0 - rockAmt);
  vec3 V = normalize(uCam - vPos);
  float ndl = max(dot(N, uSunDir), 0.0);
  float sh = shadowAt(vPos, N0);
  vec3 amb = mix(vec3(0.33, 0.35, 0.40), vec3(0.50, 0.56, 0.68), N.y * 0.5 + 0.5);
  vec3 col = alb * (uSunCol * ndl * sh + amb);
  vec3 R = reflect(-V, N);
  float fr = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
  col = mix(col, skyCol(R), clamp(fr * gloss * 1.3 + gloss * 0.07, 0.0, 0.8));
  col += uSunCol * pow(max(dot(R, uSunDir), 0.0), 60.0) * 0.5 * (0.2 + gloss) * sh;
  float gl = step(0.9968, hash12(floor(q * 38.0))) * (0.5 + 0.5 * sin(uTime * 2.0 + q.x * 50.0)) * 0.5 * (1.0 - road);
  col += gl * sh;
  oCol = vec4(finishColor(col, length(uCam - vPos)), 1.0);
}
)GLSL";

// ---------------- trees ----------------
static const char* TREE_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec3 aCol;
layout(location=3) in vec4 aInst;
layout(location=4) in vec2 aInstB;
out vec3 vWP; out vec3 vN; out vec3 vCol;
void main(){
  vec3 p = aPos * vec3(aInstB.x, aInstB.y, aInstB.x);
  float c = cos(aInst.w), s = sin(aInst.w);
  vec3 r = vec3(c*p.x + s*p.z, p.y, -s*p.x + c*p.z);
  vec3 nn = vec3(c*aNrm.x + s*aNrm.z, aNrm.y, -s*aNrm.x + c*aNrm.z);
  vec3 wp = r + aInst.xyz;
  vWP = wp; vN = nn; vCol = aCol;
  emit(wp);
}
)GLSL";

static const char* TREE_FS = R"GLSL(
in vec3 vWP; in vec3 vN; in vec3 vCol;
uniform float uBaked;
out vec4 oCol;
void main(){
  vec3 N = normalize(vN);
  vec3 alb = vCol;
  float isFoliage = step(0.06, vCol.g) * (1.0 - uBaked);
  float snowAmt = smoothstep(0.10, 0.60, N.y) * 0.80 * isFoliage;
  float n = vnoise(vWP.xz * 3.0 + vWP.y);
  snowAmt = clamp(snowAmt + (n - 0.5) * 0.35 * isFoliage, 0.0, 1.0);
  alb = mix(alb, vec3(0.82, 0.86, 0.92), snowAmt);
  float dist = length(uCam - vWP);
  float sh = (dist < 70.0) ? shadowAt(vWP, N) : 1.0;
  float ndl = max(dot(N, uSunDir), 0.0);
  vec3 amb = mix(vec3(0.30, 0.32, 0.36), vec3(0.50, 0.56, 0.68), N.y * 0.5 + 0.5);
  vec3 col = alb * (uSunCol * ndl * sh * 0.9 + amb);
  oCol = vec4(finishColor(col, dist), 1.0);
}
)GLSL";

// ---------------- truck / generic lit mesh ----------------
static const char* TRUCK_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec3 aCol;
layout(location=3) in float aMat;
uniform mat4 uModel;
out vec3 vWP; out vec3 vN; out vec3 vCol; out vec3 vLocal;
flat out float vMat;
void main(){
  vec4 wp = uModel * vec4(aPos, 1.0);
  vWP = wp.xyz; vN = mat3(uModel) * aNrm; vCol = aCol; vMat = aMat; vLocal = aPos;
  emit(wp.xyz);
}
)GLSL";

static const char* TRUCK_FS = R"GLSL(
in vec3 vWP; in vec3 vN; in vec3 vCol; in vec3 vLocal;
flat in float vMat;
uniform float uBody;
uniform float uLamps;
out vec4 oCol;
void main(){
  vec3 N = normalize(vN);
  vec3 V = normalize(uCam - vWP);
  float ndv = max(dot(N, V), 0.0);
  float fres = pow(1.0 - ndv, 5.0);
  int m = int(vMat + 0.5);
  float sh = shadowAt(vWP, N);
  vec3 amb = mix(vec3(0.30, 0.31, 0.34), vec3(0.50, 0.56, 0.68), N.y * 0.5 + 0.5);
  float ndl = max(dot(N, uSunDir), 0.0);
  vec3 R = reflect(-V, N);
  vec3 env = skyCol(R);
  if (R.y < 0.0) env = mix(vec3(0.42, 0.44, 0.48), env, smoothstep(-0.35, 0.0, R.y));
  vec3 base = vCol;
  float nz = vnoise(vLocal.xz * 6.0 + vLocal.y * 3.0);
  float nz2 = vnoise(vLocal.xz * 19.0 + vLocal.y * 11.0);
  vec3 col;
  if (m == 0) {
    float dirt = uBody * (1.0 - smoothstep(0.50, 1.00, vLocal.y)) * (0.40 + 0.60 * nz);
    dirt += uBody * 0.10 * nz2;
    dirt = clamp(dirt, 0.0, 0.85);
    base = mix(base, vec3(0.16, 0.13, 0.10), dirt);
    vec3 diff = base * (uSunCol * ndl * sh + amb);
    float F = (0.04 + 0.96 * fres) * (1.0 - dirt * 0.85);
    float sp = pow(max(dot(R, uSunDir), 0.0), 80.0) * (1.0 - dirt) * sh * 2.0;
    col = diff + env * F * 1.6 + uSunCol * sp;
  } else if (m == 1) {
    float F = 0.10 + 0.90 * fres;
    col = vec3(0.012, 0.02, 0.03) * (amb * 0.8 + 0.6) + env * F * 0.85;
  } else if (m == 2) {
    col = env * base * 0.85 + base * amb * 0.10 + uSunCol * pow(max(dot(R, uSunDir), 0.0), 40.0) * 0.6 * sh;
  } else if (m == 3) {
    float dust = 0.10 * nz + 0.08 * nz2;
    base = mix(base, vec3(0.22, 0.21, 0.21), dust);
    col = base * (uSunCol * ndl * sh * 0.8 + amb) + env * 0.025;
  } else if (m == 4) {
    col = base * (1.6 + 1.2 * uLamps) + env * 0.1;
  } else if (m == 5) {
    col = base * (1.5 + 2.5 * uLamps) + env * 0.1;
  } else if (m == 6) {
    col = base * (uSunCol * ndl * sh * 0.7 + amb) + env * base * 0.35 + uSunCol * pow(max(dot(R, uSunDir), 0.0), 30.0) * 0.25 * sh;
  } else {
    col = vec3(0.008);
  }
  oCol = vec4(finishColor(col, length(uCam - vWP)), 1.0);
}
)GLSL";


// ---------------- textured truck (photo-derived model) ----------------
static const char* TRUCKT_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUV;
layout(location=3) in float aMat;
uniform mat4 uModel;
out vec3 vWP; out vec3 vN; out vec2 vUV; out vec3 vLocal;
flat out float vMat;
void main(){
  vec4 wp = uModel * vec4(aPos, 1.0);
  vWP = wp.xyz; vN = mat3(uModel) * aNrm; vUV = aUV; vMat = aMat; vLocal = aPos;
  emit(wp.xyz);
}
)GLSL";

static const char* TRUCKT_FS = R"GLSL(
in vec3 vWP; in vec3 vN; in vec2 vUV; in vec3 vLocal;
flat in float vMat;
uniform float uBody;
uniform float uLamps;
uniform sampler2D uTex;
out vec4 oCol;
void main(){
  vec3 N = normalize(vN);
  vec3 V = normalize(uCam - vWP);
  float ndv = max(dot(N, V), 0.0);
  float fres = pow(1.0 - ndv, 5.0);
  int m = int(vMat + 0.5);
  float sh = shadowAt(vWP, N);
  vec3 amb = mix(vec3(0.30, 0.31, 0.34), vec3(0.50, 0.56, 0.68), N.y * 0.5 + 0.5);
  float ndl = max(dot(N, uSunDir), 0.0);
  vec3 R = reflect(-V, N);
  vec3 env = skyCol(R);
  if (R.y < 0.0) env = mix(vec3(0.42, 0.44, 0.48), env, smoothstep(-0.35, 0.0, R.y));
  vec3 base = texture(uTex, vUV).rgb;
  float nz = vnoise(vLocal.xz * 6.0 + vLocal.y * 3.0);
  float nz2 = vnoise(vLocal.xz * 19.0 + vLocal.y * 11.0);
  vec3 col;
  if (m == 0) {
    float dirt = uBody * (1.0 - smoothstep(0.45, 0.95, vLocal.y)) * (0.40 + 0.60 * nz);
    dirt += uBody * 0.08 * nz2 * (1.0 - smoothstep(0.45, 1.3, vLocal.y));
    dirt = clamp(dirt, 0.0, 0.80);
    base = mix(base, vec3(0.16, 0.13, 0.10), dirt);
    vec3 diff = base * (uSunCol * ndl * sh + amb);
    float F = (0.04 + 0.96 * fres) * (1.0 - dirt * 0.85);
    float sp = pow(max(dot(R, uSunDir), 0.0), 80.0) * (1.0 - dirt) * sh * 2.0;
    col = diff + env * F * 1.1 + uSunCol * sp;
  } else if (m == 1) {
    float F = 0.10 + 0.90 * fres;
    col = base * 0.30 * (amb * 0.8 + 0.6) + env * F * 0.85;
  } else if (m == 3) {
    float dust = 0.10 * nz + 0.08 * nz2;
    base = mix(base, vec3(0.22, 0.21, 0.21), dust);
    col = base * (uSunCol * ndl * sh * 0.8 + amb) + env * 0.025;
  } else if (m == 4) {
    col = base * (1.0 + 1.4 * uLamps) + env * 0.1;
  } else if (m == 5) {
    col = base * (1.0 + 2.5 * uLamps) + env * 0.1;
  } else {
    col = base * (uSunCol * ndl * sh * 0.7 + amb) + env * base * 0.30 + uSunCol * pow(max(dot(R, uSunDir), 0.0), 30.0) * 0.25 * sh;
  }
  oCol = vec4(finishColor(col, length(uCam - vWP)), 1.0);
}
)GLSL";

// ---------------- depth-only (shadow) ----------------
static const char* DEPTH_TRUCK_VS = R"GLSL(
layout(location=0) in vec3 aPos;
uniform mat4 uLightVP;
uniform mat4 uModel;
void main(){ gl_Position = uLightVP * uModel * vec4(aPos, 1.0); }
)GLSL";

static const char* DEPTH_TREE_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=3) in vec4 aInst;
layout(location=4) in vec2 aInstB;
uniform mat4 uLightVP;
void main(){
  vec3 p = aPos * vec3(aInstB.x, aInstB.y, aInstB.x);
  float c = cos(aInst.w), s = sin(aInst.w);
  vec3 r = vec3(c*p.x + s*p.z, p.y, -s*p.x + c*p.z);
  gl_Position = uLightVP * vec4(r + aInst.xyz, 1.0);
}
)GLSL";

static const char* DEPTH_FS = R"GLSL(
void main(){}
)GLSL";

// ---------------- water ----------------
static const char* WATER_VS = R"GLSL(
layout(location=0) in vec3 aPos;
out vec3 vPos;
void main(){ vPos = aPos; emit(aPos); }
)GLSL";

static const char* WATER_FS = R"GLSL(
in vec3 vPos;
out vec4 oCol;
uniform sampler2D uReflTex;
uniform vec2 uRes;
uniform float uReflOn;
uniform vec4 uWheel[4];
float wave(vec2 p, float t){
  return vnoise(p * 0.7 + vec2(t * 0.35, t * 0.2)) * 0.5
       + vnoise(p * 1.9 - vec2(t * 0.5, -t * 0.4)) * 0.25
       + vnoise(p * 4.3 + vec2(t * 0.8, t * 0.6)) * 0.12;
}
void main(){
  vec2 p = vPos.xz;
  float t = uTime;
  float e = 0.15;
  float h0 = wave(p, t);
  float hx = wave(p + vec2(e, 0.0), t);
  float hz = wave(p + vec2(0.0, e), t);
  vec3 N = vec3((h0 - hx) / e * 0.30, 1.0, (h0 - hz) / e * 0.30);
  float foam = 0.0;
  for (int i = 0; i < 4; i++) {
    float w = uWheel[i].z;
    if (w > 0.0) {
      vec2 d = p - uWheel[i].xy;
      float r = length(d);
      float a = exp(-r * 0.45) * w;
      float g = cos(r * 7.0 - t * 6.0) * 0.4 * a;
      N.xz += normalize(d + vec2(1e-4)) * g;
      foam += w * smoothstep(1.8, 0.2, r) * (0.5 + 0.5 * vnoise(p * 6.0 + t));
    }
  }
  N = normalize(N);
  vec3 V = normalize(uCam - vPos);
  float ndv = max(dot(N, V), 0.0);
  float fres = 0.03 + 0.97 * pow(1.0 - ndv, 4.0);
  vec3 R = reflect(-V, N);
  vec2 uv = gl_FragCoord.xy / uRes + N.xz * 0.04;
  vec3 refl = (uReflOn > 0.5) ? texture(uReflTex, uv).rgb : skyCol(R);
  vec3 deep = vec3(0.020, 0.048, 0.058);
  vec3 col = mix(deep, refl, clamp(fres + 0.20, 0.0, 1.0));
  col = mix(col, vec3(0.80, 0.86, 0.92), clamp(foam * 0.55, 0.0, 0.85));
  col += uSunCol * pow(max(dot(R, uSunDir), 0.0), 160.0) * 2.5;
  float alpha = mix(0.66, 0.97, clamp(fres * 1.3, 0.0, 1.0));
  alpha = max(alpha, clamp(foam * 0.6, 0.0, 0.9));
  oCol = vec4(finishColor(col, length(uCam - vPos)), alpha);
}
)GLSL";

// ---------------- tire tracks ----------------
static const char* TRACK_VS = R"GLSL(
layout(location=0) in vec3 aPos;
layout(location=1) in float aA;
out float vA; out vec3 vWP;
void main(){ vA = aA; vWP = aPos; emit(aPos); }
)GLSL";

static const char* TRACK_FS = R"GLSL(
in float vA; in vec3 vWP;
out vec4 oCol;
void main(){
  vec3 c = vec3(0.10, 0.11, 0.13);
  oCol = vec4(finishColor(c, length(uCam - vWP)), vA);
}
)GLSL";

// ---------------- particles ----------------
static const char* PART_VS = R"GLSL(
layout(location=0) in vec4 aP;
layout(location=1) in vec4 aQ;
uniform vec3 uRight;
uniform vec3 uUp;
out vec2 vUV; out float vAlpha; out float vType; out vec3 vWP;
void main(){
  vec2 c = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0);
  vUV = c; vAlpha = aQ.x; vType = aQ.y;
  float rot = aQ.z;
  float cs = cos(rot), sn = sin(rot);
  vec2 rc = vec2(cs * c.x - sn * c.y, sn * c.x + cs * c.y);
  vec3 wp = aP.xyz + (uRight * rc.x + uUp * rc.y) * aP.w;
  vWP = wp;
  emit(wp);
}
)GLSL";

static const char* PART_FS = R"GLSL(
in vec2 vUV; in float vAlpha; in float vType; in vec3 vWP;
out vec4 oCol;
void main(){
  float r = length(vUV);
  if (r > 1.0) discard;
  vec3 c; float a;
  if (vType < 0.5) {
    a = pow(1.0 - r, 1.6) * vAlpha;
    c = vec3(0.86, 0.90, 0.96);
  } else if (vType < 1.5) {
    a = smoothstep(1.0, 0.35, r) * vAlpha;
    c = vec3(1.2, 1.25, 1.3);
  } else {
    a = pow(1.0 - r, 1.4) * vAlpha;
    c = vec3(0.66, 0.74, 0.82);
  }
  oCol = vec4(finishColor(c, length(uCam - vWP)), a);
}
)GLSL";

// ---------------- falling snow ----------------
static const char* FLAKE_VS = R"GLSL(
layout(location=0) in vec3 aSeed;
uniform vec3 uBox;
uniform float uPointScale;
uniform float uTime;
uniform vec3 uCam;
out float vFade;
void main(){
  vec3 q = aSeed * uBox;
  float fall = 1.2 + aSeed.x * 1.4;
  q.y -= uTime * fall;
  q.x += uTime * 0.9 + sin(uTime * 0.7 + aSeed.z * 40.0) * 0.5;
  q.z += cos(uTime * 0.6 + aSeed.y * 30.0) * 0.5;
  q = mod(q - uCam + uBox * 0.5, uBox) - uBox * 0.5 + uCam;
  emit(q);
  float size = 0.035 + aSeed.y * 0.03;
  gl_PointSize = clamp(uPointScale * size / max(gl_Position.w, 0.1), 1.0, 7.0);
  vFade = 1.0 - smoothstep(0.35, 0.5, length(q - uCam) / (uBox.x * 0.5));
}
)GLSL";

static const char* FLAKE_FS = R"GLSL(
in float vFade;
out vec4 oCol;
void main(){
  vec2 d = gl_PointCoord * 2.0 - 1.0;
  float r = length(d);
  if (r > 1.0) discard;
  float a = (1.0 - r) * 0.85 * vFade;
  oCol = vec4(finishColor(vec3(1.25, 1.3, 1.35), 20.0), a);
}
)GLSL";

// ---------------- touch-control overlay (drawn as screen-space quads, shapes by distance functions)
static const char* UI_VS = R"GLSL(
uniform vec4 uRect;   // centre x, centre y, half size x, half size y (pixels)
uniform vec2 uRes;
out vec2 vP;
void main(){
  vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
  vP = vec2(c.x, -c.y);
  vec2 px = uRect.xy + c * uRect.zw;
  gl_Position = vec4(px.x / uRes.x * 2.0 - 1.0, 1.0 - px.y / uRes.y * 2.0, 0.0, 1.0);
}
)GLSL";

static const char* UI_FS = R"GLSL(
in vec2 vP;
uniform float uShape;
uniform float uPress;
uniform vec3 uTint;
out vec4 oCol;
float tri(vec2 p, vec2 a, vec2 b, vec2 c){
  vec2 e0=b-a, e1=c-b, e2=a-c;
  float s0=e0.x*(p.y-a.y)-e0.y*(p.x-a.x);
  float s1=e1.x*(p.y-b.y)-e1.y*(p.x-b.x);
  float s2=e2.x*(p.y-c.y)-e2.y*(p.x-c.x);
  return (s0>=0.0&&s1>=0.0&&s2>=0.0) || (s0<=0.0&&s1<=0.0&&s2<=0.0) ? 1.0 : 0.0;
}
float icon(float t, vec2 p){
  if(t<0.5) return tri(p, vec2(-0.45,0.0), vec2(0.35,0.55), vec2(0.35,-0.55));           // left
  if(t<1.5) return tri(p, vec2(0.45,0.0), vec2(-0.35,0.55), vec2(-0.35,-0.55));          // right
  if(t<2.5) return max(tri(p, vec2(0.0,0.55), vec2(-0.5,0.0), vec2(0.5,0.0)), tri(p, vec2(0.0,0.05), vec2(-0.5,-0.5), vec2(0.5,-0.5))); // gas (double chevron)
  if(t<3.5) return (abs(p.x)<0.42&&abs(p.y)<0.42) ? 1.0 : 0.0;                           // brake (square)
  if(t<4.5) return ((abs(p.x)<0.12&&p.y>-0.15&&p.y<0.55)||(length(p-vec2(0.0,-0.42))<0.15)) ? 1.0 : 0.0; // handbrake "!"
  if(t<5.5){ float r=length(p); return (r>0.22&&r<0.5)||(r<0.1) ? 1.0 : 0.0; }          // camera (ring + dot)
  if(t<6.5){ float r=length(p); float a=atan(p.y,p.x); return (r>0.28&&r<0.5&&!(a>0.2&&a<1.2)) ? 1.0 : 0.0; } // reset (open ring)
  float r=length(p); float a=atan(p.y,p.x); float ray=step(0.5,fract(a*8.0/6.2831853+0.5)); return (r<0.2)||(r>0.32&&r<0.52&&ray>0.5) ? 1.0 : 0.0; // lights
}
void main(){
  float r = length(vP);
  if(r>1.0) discard;
  float a = mix(0.30, 0.55, uPress);
  vec3 col = mix(vec3(0.06,0.09,0.14), uTint, 0.35 + 0.45*uPress);
  float ring = smoothstep(0.86,0.90,r);
  float ic = icon(uShape, vP*1.15);
  col = mix(col, vec3(1.0), ring*0.85);
  col = mix(col, vec3(1.0), ic*0.95);
  a = max(a, max(ring*0.85, ic*0.9));
  oCol = vec4(col, a);
}
)GLSL";

// ---------------- upscale of the reduced-resolution scene to the real screen
static const char* BLIT_VS = R"GLSL(
out vec2 vUV;
void main(){
  vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
  vUV = c;
  gl_Position = vec4(c * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
static const char* BLIT_FS = R"GLSL(
in vec2 vUV;
uniform sampler2D uTex;
out vec4 oCol;
void main(){ oCol = vec4(texture(uTex, vUV).rgb, 1.0); }
)GLSL";
