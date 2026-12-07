#version 450
// HairHarpy Toon's outline (the inverted hull): the mesh pushed out along its normals by the width in screen pixels (times the Outline
// width map), its back faces drawn in the line's colour (front faces culled). pc.params.yz — the pane's size in pixels.
// (06.12: the video's "silhouette hull" — only the silhouette's vertices moved, front faces, so the line runs into the joins — was tried
//  over this hull on Miku and taken out the same day: moved or not vertex by vertex, its band changed width from one vertex to the next
//  on a lock — thick torn pieces next to the hull's thin line; the author, on a flat grey picture: "the outline must not be torn")
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 4) in vec3 inOutline;   // (02.12: the normal at this spot over all its polygons — the hull stays whole at the hard edges)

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
  float w = PB.v[17].w;
  if (PB.v[16].y > 0.5) w *= textureLod(tOutline, inUV, 0.0).r;
  // (06.12: a part switched to the screen outline (P[13].w) is drawn by outline_comp.frag where it runs — pc.params.w's 128 — not here)
  const bool screenHere = mod(floor(pc.params.w / 128.0), 2.0) > 0.5 && PB.v[13].w > 0.5;
  if (PB.v[18].x < 0.5 || screenHere || w <= 0.0 || (dot(inNormal, inNormal) < 1e-12 && dot(inOutline, inOutline) < 1e-12)) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }   // (off: behind the far plane — nothing drawn)
  // (the hull a little farther from the eye than the surface — 0.2 % of the distance, about the line's own width: pushed on the screen
  //  only, it lay at the surface's very depth, and on an open mesh seen from inside — a sleeve — its back faces fought the cloth there
  //  triangle by triangle in the line's dark colour. Behind it now; past the silhouette the line is seen as before)
  vec3 p = pc.extra.xyz + (inPos - pc.extra.xyz) * 1.002;
  vec4 c = pc.viewProj * vec4(p, 1.0);
  const vec3 nrm = dot(inOutline, inOutline) > 0.25 ? normalize(inOutline) : normalize(inNormal);
  vec4 cn = pc.viewProj * vec4(p + nrm * 0.01, 1.0);
  vec2 d = cn.xy / cn.w - c.xy / c.w;
  if (PB.v[35].z > 0.5) {
    // (02.12, the author: "the line's width depends on how far the camera is — it must be fixed": the width a length on the model —
    //  w px as seen from 150 units (1.5 m) through a 1000 px tall pane at 45 deg, ~0.124 units a px — pushed the way the normal goes on
    //  the screen and as long as that length looks from here: thinner as the camera goes away, as the model itself; ortho the same way)
    c.xy += d * (w * 0.124 / 0.01) * c.w;
  } else {
    if (dot(d, d) > 1e-14) d = normalize(d); else d = vec2(0.0);
    c.xy += d * w * 2.0 / max(pc.params.yz, vec2(1.0)) * c.w;
  }
  gl_Position = c;
}
