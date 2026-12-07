#version 450
// HairHarpy Toon's screen outline (06.12), step 2: a pixel gets a line when a pixel near it (up to the widest line away, 8 directions)
// belongs to a part nearer the camera — a jump in depth, the background, or another object at about the same depth (a strand lying on
// the head) — and that part's line is that wide. Drawn at that nearer part's depth (gl_FragDepth): what stands in front hides it, as
// any surface. One pass over the pane, only where the toon parts' lines are switched to "on the screen".
layout(set = 0, binding = 0) uniform usampler2D ids;
layout(push_constant) uniform PC {
  vec4 rect;    // the pane in device pixels: x0, y0, x1, y1
  vec4 proj;    // the projection's z row and w row: clip.z = x * ze + y, clip.w = z * ze + w (ze — the view space z, minus the depth)
  vec4 misc;    // x — the depth step that is a line, part of the depth (perspective), y — the same in world units (ortho), z — the widest line in pixels
} pc;
layout(location = 0) out vec4 outColor;

const ivec2 DIRS[8] = ivec2[8](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1), ivec2(1, 1), ivec2(-1, 1), ivec2(1, -1), ivec2(-1, -1));

void main() {
  const ivec2 P = ivec2(gl_FragCoord.xy);
  const uvec4 p = texelFetch(ids, P, 0);
  const bool bgP = p.z == 0u;                                     // (no toon part here: the background, or a mesh of another kind)
  const float dP = uintBitsToFloat(p.x);
  const uint idP = p.z & 0xffffu;
  const int R = int(pc.misc.z + 0.999);
  float best = 0.0, bestD = 0.0; uint bestC = 0u;
  for (int r = 1; r <= R; r++) {
    for (int k = 0; k < 8; k++) {
      const ivec2 o = DIRS[k] * r, Q = P + o;
      if (Q.x < int(pc.rect.x) || Q.y < int(pc.rect.y) || Q.x >= int(pc.rect.z) || Q.y >= int(pc.rect.w)) continue;
      const uvec4 q = texelFetch(ids, Q, 0);
      if (q.z < 65536u) continue;                                 // (no line from there: nothing, or a part with no screen line)
      const float dist = length(vec2(o)), wQ = float(q.z >> 16) / 16.0;
      const float cov = clamp(wQ - dist + 0.5, 0.0, 1.0);
      if (cov <= best) continue;
      const float dQ = uintBitsToFloat(q.x);
      bool line = bgP;
      if (!line) {
        const float m = pc.misc.x * dQ + pc.misc.y;
        const uint idQ = q.z & 0xffffu;
        if (idQ != idP) {
          // (another object: behind it by a hair already — the eye in its socket, a strand on the head; at the same depth (where they
          //  cross) the line on one side only)
          const float mo = m * 0.06;
          line = dP - dQ > mo || (abs(dP - dQ) <= mo && idP < idQ);
        } else {
          // (the same object: only a step bigger than the surface's own slope on either side — a crease (a lock's edge turning into
          //  its side, a fold of the neck) changes the depth fast but without a jump, a lock over the same mesh's other lock jumps)
          const vec2 gQ = unpackHalf2x16(q.y), gP = unpackHalf2x16(p.y), fo = vec2(o);
          line = dP - dQ > m + 1.5 * max(abs(dot(gQ, fo)), abs(dot(gP, fo)));
        }
      }
      if (line) { best = cov; bestD = dQ; bestC = q.w; }
    }
  }
  if (best <= 0.0) discard;
  const float ze = -bestD;
  gl_FragDepth = clamp((pc.proj.x * ze + pc.proj.y) / (pc.proj.z * ze + pc.proj.w), 0.0, 1.0);
  const vec4 c = unpackUnorm4x8(bestC);
  outColor = vec4(pow(c.rgb, vec3(2.2)), best);
}
