#version 450
#extension GL_GOOGLE_include_directive : enable
// HairHarpy Toon (the shader mode): toon_core.glsl around HairHarpy's own reads. Set 0: the mesh's own colour / opacity (as
// mesh_tex.frag); set 1: the UV set's toon maps (each optional — P[14..16] say which are there) and the instance's parameters.
// pc.params.y > 0.5: the over-the-hair pass — the brows / lashes drawn again over the hair, only where they were seen (the stencil)
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec3 vPos;
layout(location = 3) in vec4 vTan;   // (V × N — the strands' line turned in the surface; w's sign: U = ±xyz — 30.11)
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D mapTex;
layout(set = 0, binding = 1) uniform sampler2D alphaTex;
layout(set = 1, binding = 0) uniform sampler2D tBase;
layout(set = 1, binding = 1) uniform sampler2D tShade;
layout(set = 1, binding = 2) uniform sampler2D tMask;
layout(set = 1, binding = 3) uniform sampler2D tSpec;
layout(set = 1, binding = 4) uniform sampler2D tRim;
layout(set = 1, binding = 5) uniform sampler2D tEmis;
layout(set = 1, binding = 6) uniform sampler2D tNormal;
layout(set = 1, binding = 7) uniform sampler2D tFlow;
layout(set = 1, binding = 8) uniform sampler2D tSdf;
layout(set = 1, binding = 9) uniform sampler2D tOutline;
layout(set = 1, binding = 10) uniform sampler2D tOver;
layout(set = 1, binding = 11) uniform sampler2D tId;
layout(set = 1, binding = 16) uniform sampler2D tShape;    // (01.12: the highlight's shape — x across one strip, y along the band, the root at the top)
layout(set = 1, binding = 15) uniform sampler2D tFlowUV;   // (r: across the strand 0…1, g: along it — 0.5 + (along − phase)/2, ba: its direction in the UV)
layout(set = 1, binding = 17) uniform sampler2D tGlitter;  // (01.12: the Glitter mask — where the sequins are)
layout(set = 1, binding = 18) uniform sampler2D tHeadBall; // (03.12: the Head ball mask — black: the part keeps its own normals)
layout(std140, set = 1, binding = 19) uniform Params { vec4 v[36]; } PB;

layout(push_constant) uniform PC {
  mat4 viewProj;
  vec4 color;
  vec4 lightDir;
  vec4 params;
  vec4 extra;
} pc;

#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define frac fract
#define saturate(x) clamp((x), 0.0, 1.0)
#define atan2 atan
#include "toon_core.glsl"

void main() {
  int flags = int(pc.params.w + 0.5);
  vec4 h14 = PB.v[14], h15 = PB.v[15], h16 = PB.v[16];
  bool hasBase = h14.x > 0.5;
  // the base colour and its opacity: the painted Base colour where the set has one, else the mesh's own (as mesh_tex.frag)
  vec4 tex = hasBase ? texture(tBase, vUV) : ((flags & 1) != 0 ? texture(mapTex, vUV) : vec4(1.0));
  vec3 base = (hasBase ? tex.rgb : pc.color.rgb * tex.rgb) * PB.v[0].rgb;
  // (30.11, the author: "a display to see the model without textures and the map's work well") 32: the hair highlight's preview — every
  //  surface one neutral gray, only the light and the highlight
  if ((flags & 32) != 0) base = vec3(0.13, 0.135, 0.15);
  float a = pc.color.a;
  if ((flags & 4) != 0) a *= tex.a;
  if ((flags & 2) != 0) a *= texture(alphaTex, vUV).g;           // (the opacity map: the mesh's own, or the library material's in set 0)
  if ((flags & 8) != 0 && a < 0.02) discard;
  if ((flags & 8) == 0) a = 1.0;

  vec3 N = normalize(vNormal); if (!gl_FrontFacing) N = -N;
  vec3 V = normalize(pc.extra.xyz - vPos);
  // the UV's directions on the surface (the cotangent frame: from the derivatives — no tangents stored): Tu along U, Bd down the picture
  vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos); vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
  vec3 p2 = cross(dp2, N), p1 = cross(N, dp1);
  vec3 Tu = p2 * du1.x + p1 * du2.x, Bd = p2 * du1.y + p1 * du2.y;
  float im = inversesqrt(max(max(dot(Tu, Tu), dot(Bd, Bd)), 1e-20)); Tu *= im; Bd *= im;
  // (30.11: the mesh's own tangent where it has one — smoothed over the polygons as the normal is: the hair's highlight and the normal map
  //  no longer break along the triangles. The derivatives above — a polygon at a time — only where there is none)
  // (t = V × N, blended smoothly; U = ±t by w's sign — see buildTexDraw)
  if (dot(vTan.xyz, vTan.xyz) > 1e-8) { vec3 t = vTan.xyz - N * dot(vTan.xyz, N); if (dot(t, t) > 1e-10) { t = normalize(t); Bd = normalize(cross(N, t)); Tu = vTan.w < 0.0 ? -t : t; } }
  // the normal map (OpenGL's: green toward the picture's top)
  vec3 n = N;
  if (h15.z > 0.5 && PB.v[11].y > 0.5) {
    // (Z made from X and Y, as Unreal's normal maps are read: a game's packed map — roughness / metal in its blue — bends the light right too)
    vec3 t = texture(tNormal, vUV).xyz * 2.0 - 1.0; t.z = sqrt(max(1.0 - dot(t.xy, t.xy), 0.0)); t.xy *= PB.v[11].z;
    n = normalize(Tu * t.x - Bd * t.y + N * max(t.z, 1e-3));
  }
  // the strands' direction: the Flow map where painted, else along V or U
  vec3 T = vec3(0.0); float flowW = 0.0;   // (flowW: how much a painted Flow holds here — it outweighs Round the head there, 01.12)
  int axis = int(PB.v[21].x + 0.5);
  vec4 fc = PB.v[27].w > 0.5 ? texture(tFlowUV, vUV) : vec4(0.0); bool fcOn = fc.b + fc.a > 0.02;
  vec4 hairFl = fcOn ? vec4(fc.r * max(PB.v[3].w, 1.0), fc.g * 2.0 - 1.0, 1.0, 0.0) : hh_hairJit(vUV, PB.v);
  // (the painted shape: read where the band stands on this strand — handed to the core as fl.w = 1 + its value)
  if (fcOn && PB.v[25].w > 0.5) { vec2 su = hh_shapeUV(hairFl, V, PB.v); vec2 gx = vec2(dFdx(hairFl.x), dFdx(su.y)), gy = vec2(dFdy(hairFl.x), dFdy(su.y));
    float sv = textureGrad(tShape, vec2(su.x, clamp(su.y, 0.002, 0.998)), gx, gy).r * step(0.0, su.y) * step(su.y, 1.0); hairFl.w = 1.0 + sv; }
  if (PB.v[20].x > 0.5) {
    if (fcOn && !(axis == 0 && h15.w > 0.5 && texture(tFlow, vUV).a > 0.05)) { vec2 d = fc.ba * 2.0 - 1.0; T = dot(d, d) > 1e-4 ? Tu * d.x + Bd * d.y : Bd; }
    else if (axis == 0 && h15.w > 0.5) { vec4 f = texture(tFlow, vUV); vec2 d = f.xy * 2.0 - 1.0; float dl = length(d);   // (the painted direction fading into the automatic one with the stroke's strength — no seam round a stroke)
      T = Bd; if (dl > 1e-3) { vec3 Tp = Tu * (d.x / dl) + Bd * (d.y / dl); float w = smoothstep(0.0, 0.85, f.a) * smoothstep(0.0, 0.5, dl); T = normalize(mix(Bd * sign(dot(Tp, Bd) + 1e-4), Tp, w)); flowW = w; }
      hairFl.x = mix(hairFl.x, hh_flowAcross(vUV, f.z, PB.v), smoothstep(0.1, 0.5, f.a)); }   // (the teeth counted across the painted piece's own line — 01.12)
    else T = axis == 2 ? Tu : Bd;
    T = T - n * dot(T, n); if (dot(T, T) > 1e-8) T = normalize(T);
  }
  vec4 shadeMap = h14.y > 0.5 ? texture(tShade, vUV) : vec4(0.0);
  float mask = h14.z > 0.5 ? texture(tMask, vUV).r : 0.5;
  float specMask = h14.w > 0.5 ? texture(tSpec, vUV).r : 1.0;
  float rimMask = h15.x > 0.5 ? texture(tRim, vUV).r : 1.0;
  vec3 emis = h15.y > 0.5 ? texture(tEmis, vUV).rgb : vec3(0.0);
  float sdfA = h16.x > 0.5 ? texture(tSdf, vUV).r : 0.5, sdfB = h16.x > 0.5 ? texture(tSdf, vec2(1.0 - vUV.x, vUV.y)).r : 0.5;
  vec3 idMap = h16.w > 0.5 ? texture(tId, vUV).rgb : vec3(0.0);
  vec3 L = normalize(pc.lightDir.xyz);
  // (the viewport's light: pc.params.x — switched off (the colours as they are), pc.params.z — the source's strength over the material's)
  vec3 col;
  if (pc.params.x > 0.5) col = base;
  else { vec4 P[36] = PB.v; if (P[12].z < 0.5) P[12].x *= pc.params.z;   // (the material's Light block off: flat, the viewport's brightness not applied)
    // (01.12, the author: "I painted a flow on this lock so its highlight runs across — nothing": Round the head 1 took the strands' line
    //  from the head's ball whole, the painted Flow had no say. Where the Flow is painted it holds, Round the head the rest)
    float hb = PB.v[35].w > 0.5 ? texture(tHeadBall, vUV).r : 1.0;
    vec4 nh4 = hh_ballKeep(hh_hairN(n, vPos, P), n, hb); nh4.w *= 1.0 - flowW;
    col = hh_toon(base, hh_ballKeepN(hh_shadeN(n, vPos, P), n, hb), L, V, T, shadeMap, mask, specMask, rimMask, emis, sdfA, sdfB, idMap, nh4, hairFl, P);
    col += hh_glitter(vUV, n, L, V, base, PB.v[34].w > 0.5 ? texture(tGlitter, vUV).r : 1.0, P); }   // (01.12: the sequins over it)
  if (pc.params.y > 0.5) {                                       // (over the hair: this much)
    float om = h16.z > 0.5 ? texture(tOver, vUV).r : 1.0;
    a *= hh_overHair(V, om, PB.v); if (a < 0.01) discard;
  }
  // (64: the flow's grid — its strips across, every tenth of its length along; uncovered hair in a dull red)
  if ((flags & 64) != 0 && PB.v[20].x > 0.5) {
    if (fcOn) { float q = fc.r * max(PB.v[3].w, 1.0), al = fc.g * 2.0;
      float lq = 1.0 - smoothstep(0.0, 1.5 * fwidth(q), min(fract(q), 1.0 - fract(q))), la = 1.0 - smoothstep(0.0, 1.5 * fwidth(al * 10.0), min(fract(al * 10.0), 1.0 - fract(al * 10.0)));
      col = mix(col, vec3(0.25, 0.75, 1.0), max(lq * 0.6, la * 0.8)); col = mix(col, vec3(0.2, 1.0, 0.4), (1.0 - smoothstep(0.0, 0.02, al)) * 0.7); }
    else col = mix(col, PB.v[27].w > 0.5 ? vec3(0.6, 0.15, 0.15) : vec3(0.15, 0.2, 0.6), 0.35); }   // (red: no flow here; blue: the material has no flow coordinates)
  outColor = vec4(col, a);
}
