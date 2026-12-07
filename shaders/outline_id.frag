#version 450
// HairHarpy Toon's screen outline (06.12), step 1: the solid toon parts drawn into a buffer of their own, not shown — per pixel the
// depth from the camera, how fast it changes across the screen, the object's number, the line's width in pixels and its colour.
// outline_comp.frag then draws the line round each part from this buffer: the same width everywhere, into the joins of the parts.
// (with mesh_tex.vert; pc.lightDir — minus the view matrix's 3rd row: the depth; pc.color — x the device pixel ratio, y the pixels
//  a world unit makes at depth 1 (ortho: at any depth), z the object's number)
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec3 vPos;
layout(location = 0) out uvec4 outId;

layout(set = 1, binding = 9) uniform sampler2D tOutline;
layout(std140, set = 1, binding = 19) uniform Params { vec4 v[36]; } PB;
layout(push_constant) uniform PC {
  mat4 viewProj;
  vec4 color;
  vec4 lightDir;
  vec4 params;
  vec4 extra;
} pc;

void main() {
  const bool ortho = mod(floor(pc.params.w / 16.0), 2.0) > 0.5;
  const float d = dot(pc.lightDir.xyz, vPos) + pc.lightDir.w;
  float w = 0.0;
  if (PB.v[18].x > 0.5 && PB.v[13].w > 0.5) {                     // (the outline on, drawn on the screen — the hull's parts give none)
    w = PB.v[17].w;
    if (PB.v[16].y > 0.5) w *= texture(tOutline, vUV).r;
    // (fixed on the model: as the hull — the width a length on the model, w px at 1.5 m through a 1000 px pane ≈ 0.124 units a px)
    if (PB.v[35].z > 0.5) w *= 0.124 * pc.color.y / (ortho ? 1.0 : max(d, 1e-4));
    else w *= pc.color.x;
  }
  const vec2 g = vec2(dFdx(d), dFdy(d));
  const vec3 c = pow(max(PB.v[17].rgb, vec3(0.0)), vec3(1.0 / 2.2));   // (the colour in 8 bits: stored as sRGB, the dark lines keep their steps)
  outId = uvec4(floatBitsToUint(d), packHalf2x16(g), (uint(pc.color.z + 0.5) & 0xffffu) | (uint(clamp(w, 0.0, 255.0) * 16.0 + 0.5) << 16),
                packUnorm4x8(vec4(c, 1.0)));
}
