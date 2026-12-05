// HairHarpy Toon — the shading core. ONE text for every place the shader goes: HairHarpy (Vulkan GLSL), the website (WebGL2 GLSL ES),
// Unreal (a Custom node's HLSL), Unity (URP HLSL). Written in a neutral dialect — float3 / lerp / saturate / frac, every vector built with
// all its components — and made GLSL by a prelude of #defines (toon.frag, the web shader) or used as HLSL as it is. Nothing here samples
// a texture: the maps are read by the shader around it and handed in, so each engine keeps its own samplers and its own normals.
// P: the parameters, 36 float4 in scene/Toon.cpp's order (ubo()). "// @section <name>" marks the pieces an engine may take one by one
// (Unreal's Material Functions): a piece needs the ones it calls — hsv, round, strand.

// @section hsv
float3 hh_rgb2hsv(float3 c) {
  float4 K = float4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
  float4 p = lerp(float4(c.b, c.g, K.w, K.z), float4(c.g, c.b, K.x, K.y), step(c.b, c.g));
  float4 q = lerp(float4(p.x, p.y, p.w, c.r), float4(c.r, p.y, p.z, p.x), step(p.x, c.r));
  float d = q.x - min(q.w, q.y);
  return float3(abs(q.z + (q.w - q.y) / (6.0 * d + 1.0e-10)), d / (q.x + 1.0e-10), q.x);
}
float3 hh_hsv2rgb(float3 c) {
  float3 p = abs(frac(float3(c.x + 1.0, c.x + 2.0 / 3.0, c.x + 1.0 / 3.0)) * 6.0 - float3(3.0, 3.0, 3.0));
  return c.z * lerp(float3(1.0, 1.0, 1.0), saturate(p - float3(1.0, 1.0, 1.0)), c.y);
}

// @section round
// base: the lit colour (linear) · n, L, V: the shading normal, to the light, to the eye (world, unit) · T: along the strands (unit;
// zero length — none) · shadeMap: the shadows' tint map (a — where painted; the material's Tint under it) · mask, specMask, rimMask: the gray maps (their plain values
// where there is no map) · emis: the Emission map · sdfA / sdfB: the face SDF read at the UV and at the mirrored U · idMap: the
// Material ID map's colour
// (30.11, the author: "the highlights look wrong — check how they should look": the anime ring is one band round the head, toothed along
//  the strands, drawn crisp — Kajiya-Kay on each card's own normal gave a spot per card) the hair band's normal: a ball round the head locator
//  (P[18].yzw) blended over the surface's by Round the head; none — the surface's
//  w: how much of the ball holds here — 30.11 rec 23:27, "no highlight though I painted it": the long hair below the shoulders lies far from the
//  head's ball, its latitude never reaches them — the ball fades out past about twice the head's size, the strands' own band there
// (03.12, the Head ball mask: 1 — Round the head as set, 0 — the part keeps its own normals — a bun, a ponytail given their normals in
//  Topology (Sphere, Tube) shade round on their own, the head's ball does not override them) the two normals below taken back by it
float4 hh_ballKeep(float4 nh4, float3 n, float hb) { return float4(normalize(lerp(n, nh4.xyz, hb)), nh4.w * hb); }
float3 hh_ballKeepN(float3 sn, float3 n, float hb) { return normalize(lerp(n, sn, hb)); }
float4 hh_hairN(float3 n, float3 pos, float4 P[36]) {
  if (P[22].w < 0.5 || P[21].z <= 0.0) return float4(n, 0.0);
  float3 s = pos - P[18].yzw; float l = length(s); if (l < 1.0e-5) return float4(n, 0.0);
  float hs = max(P[23].w, 1.0e-3); float rh = saturate(P[21].z) * (1.0 - smoothstep(hs * 1.6, hs * 3.2, l));
  return float4(normalize(lerp(n, s / l, rh)), rh);
}
// a strand of the band (Scheuermann's shift texture, as a hash of the strand's place across the texture): x — its own shift, y — where across
// it the texel lies (1 — its middle, 0 — its sides): the band's piece of each strand pointed at both ends, a drawn tooth, not a block
// (30.11: x — the strand coordinate the teeth are counted by (across the texture here; the flow coordinates' strips where they are baked),
//  y — the place along the strand from the root (−1…1, with the flow), z — 1: the flow coordinates are there)
// (01.12, by the games' hair — Genshin, Wuthering Waves: spherical normals copied onto the hair, the strands' shadows and the highlight's
//  shape painted in maps over them) the hair's shading normal smoothed round the head's ball — handed to hh_toon as its n; past about
//  twice the head's size the cards' own normals again
float3 hh_shadeN(float3 n, float3 pos, float4 P[36]) {
  if (P[22].w < 0.5 || P[11].w <= 0.0) return n;
  float3 s = pos - P[18].yzw; float l = length(s); if (l < 1.0e-5) return n;
  float hs = max(P[23].w, 1.0e-3); float k = saturate(P[11].w) * (1.0 - smoothstep(hs * 1.6, hs * 3.2, l));
  return normalize(lerp(n, s / l, k));
}
// @section strand
float4 hh_hairJit(float2 uv, float4 P[36]) { return float4(uv.x * max(P[27].y, 1.0), 0.0, 0.0, 0.0); }
// (01.12) the strands counted across a painted Flow piece's own line: uvImg — the UV as the picture's pixels go (y down the picture), b — the
//  Flow map's blue (the piece's strand line, 0…1 — 0…180° in the picture; 0.5 — down it: the same as hh_hairJit)
float hh_flowAcross(float2 uvImg, float b, float4 P[36]) { float a = b * 3.14159265; return dot(uvImg, float2(sin(a), -cos(a))) * max(P[27].y, 1.0); }

float hh_h1(float i) { return frac(sin(i * 12.9898 + 78.233) * 43758.5453); }
// (01.12, the author: "the highlight's drawing is too even — not so mechanical", by pictures of sound waves — a middle line, spikes of
//  every length out of it, long ones in bunches, quiet stretches between) a strand of the band across the hair, from the strands'
//  coordinate x (strips across) and the place's angle round the head: x — the band's shift along the strand (Jagged edge), y — where
//  across its strip the texel lies (1 — the middle), z — the strand's tooth length (0.08…1: 1 — the band in full), w — its number.
//  Spikes: each strand its own length, mostly short, now and then a long one, the strips wider and narrower; Waves: the lengths swell and
//  die away in waves of three lengths round the head (whole numbers of them — no seam where the angle comes round, none at a UV seam)
float4 hh_strand(float x, float ang, float4 P[36]) {
  float vary = saturate(P[35].y), wav = saturate(P[35].x);
  float i0 = floor(x * 0.17); float t0 = frac(x * 0.17); t0 = t0 * t0 * (3.0 - 2.0 * t0);
  float q = x + vary * 2.4 * (lerp(hh_h1(i0 + 5.0), hh_h1(i0 + 6.0), t0) - 0.5);   // (the strips wider and narrower in turn — about half to twice)
  float jk = floor(q); float jh = hh_h1(jk), jh2 = hh_h1(jk + 31.0);
  // (the band's own width — 1 — for an ordinary strand; the spikes reach past it, the quiet stretches fall short of it)
  float env = sin(ang * 3.0 + 1.7) * 0.5 + sin(ang * 7.0 + 4.1) * 0.3 + sin(ang * 13.0 + 0.6) * 0.2;   // (−1…1)
  env = 1.0 + wav * 0.45 * env;
  float spike = lerp(1.0, 0.55 + 1.6 * pow(jh2, 1.8), vary);
  // (01.12, the author: "it is symmetric now, the gaps all the same": each tooth's point at its own place across the strip, one side
  //  steep and the other long, each side its own steepness — w: the side's exponent, 1 when even)
  float jh3 = hh_h1(jk + 57.0), jh4 = hh_h1(jk + 83.0), jh5 = hh_h1(jk + 101.0);
  float u = frac(q), c = lerp(0.5, 0.15 + 0.7 * jh3, vary);
  float left = step(u, c); float t = left > 0.5 ? u / max(c, 1.0e-3) : (1.0 - u) / max(1.0 - c, 1.0e-3);
  float side = lerp(1.0, left > 0.5 ? 0.45 + 2.2 * jh4 : 0.45 + 2.2 * jh5, vary);
  return float4((jh - 0.5) * P[21].w * 0.5, saturate(t), clamp(env * spike, 0.25, 2.4), side);
}
// (01.12) the flow band's middle along the strand: Shift, the view's slide, each strip's own shift
float hh_bandC(float4 fl, float3 V, float4 P[36]) {
  float w = 0.8 / sqrt(max(P[20].y, 1.0)); float4 st = hh_strand(fl.x, fl.x * 0.05, P);
  return 0.25 + P[20].z * 0.5 - P[3].z * dot(V, P[24].xyz) + st.x * 2.0 * w;
}
// where the highlight shape map is read: x across the strip (repeated over every strip), y along the band — 0.5 its middle, the root at 0.
// Any shader reads the shape so: fl.w = 1 + shape(hh_shapeUV(fl, V, P)).r (0 outside y 0…1)
float2 hh_shapeUV(float4 fl, float3 V, float4 P[36]) {
  float w = 0.8 / sqrt(max(P[20].y, 1.0)) * max(P[26].w, 0.05);
  return float2(frac(fl.x), 0.5 + (fl.y - hh_bandC(fl, V, P)) / (3.0 * w));   // (the picture: ±1.5 × the band's half width)
}
// @section lightPlace
// (02.12, the author: "split it into Material Functions — the shader must be easy to tune and to put together again": hh_toon is the
//  blocks below called in turn; an engine may call them one by one — Unreal makes a Material Function of each)
// the light's place on the surface (half Lambert, 0 — away, 1 — facing it), moved by the Shadow mask; on a face with its SDF picture —
// the light's turn about the head (the locator) against the picture. mask: the Shadow mask (0.5 — none); sdfA / sdfB: the SDF read at the
// UV and at the mirrored U
float hh_lightPlace(float3 n, float3 L, float mask, float sdfA, float sdfB, float4 P[36]) {
  float hl = saturate(dot(n, L) * 0.5 + 0.5 + (mask - 0.5) * P[5].w);
  // (the half Lambert's and the SDF's change across a pixel — taken here, outside any branch, where the derivatives hold)
  float dHl = fwidth(dot(n, L) * 0.5); float dSa = fwidth(sdfA), dSb = fwidth(sdfB);
  if (P[25].x > 0.5 && P[22].w > 0.5 && P[16].x > 0.5) {
    float3 F = P[22].xyz; float3 R = P[23].xyz; float3 U = P[24].xyz;
    float3 Lh = L - U * dot(L, U); float lh = length(Lh);
    if (lh > 1.0e-4) {
      Lh = Lh / lh;
      float front = dot(Lh, F), side = dot(Lh, R);
      float thr = acos(clamp(front, -1.0, 1.0)) / 3.14159265;           // (0 — straight in front, 1 — straight behind)
      float s = (side >= 0.0) != (P[25].z > 0.5) ? sdfA : sdfB;
      // (30.11, the author: "the shadow's edge on the face and on the body are not as sharp") the picture read as a half Lambert that
      // changes across the screen as the half Lambert itself would there: the face's edge as wide on the screen as the neck's beside it,
      // under the material's Softness alike; the SDF's own Softness past 0.02 widens it further
      float dS = (side >= 0.0) != (P[25].z > 0.5) ? dSa : dSb;
      // (an 8-bit SDF steps by 1/255 from texel to texel — under 1.5/255 it counts as that; on a plateau of the generator the edge is not
      //  let spread wider than ~7° of the light's turn)
      float k = max(min(dHl / max(dS, 1.5 / 255.0), 12.0), max(P[1].z, 1.0e-4) / 0.04) / (1.0 + max(P[25].y - 0.02, 0.0) * 50.0);
      hl = saturate(P[1].x + (s - thr) * k);
    }
  }
  return hl;
}

// @section lightSteps
// the light cut into steps: x — lit (past the terminator), y — the penumbra (past the shadow's edge)
float2 hh_lightSteps(float hl, float4 P[36]) {
  float sft = max(P[1].z, 1.0e-4);
  return float2(smoothstep(P[1].x - sft, P[1].x + sft, hl), smoothstep(P[1].y - sft, P[1].y + sft, hl));
}
// the colour by the steps: the shade, the penumbra (the shade mixed toward the base), the lit base
float3 hh_stepsMix(float3 base, float3 shade, float2 steps, float4 P[36]) {
  float3 penC = lerp(shade, base, P[4].w);
  float3 col = lerp(shade, penC, steps.y);
  return lerp(col, base, steps.x);
}

// @section shadeColour
// the shade: the base colour darkened (hue turned, saturation and value changed — the light has no colour of its own), then tinted so
// it is not gray: by the tint map — the material's Tint its bottom layer, the colours painted on the Shade colour map over it; Tint amount
// — how strongly. The Material ID's zones: each tints the shadow its own way (the strongest of red, green, blue — or the rest)
float3 hh_shadeColour(float3 base, float4 shadeMap, float3 idMap, float4 P[36]) {
  float3 h = hh_rgb2hsv(max(base, float3(0.0, 0.0, 0.0)));
  h.x = frac(h.x + P[5].x); h.y = saturate(h.y * P[5].y); h.z = h.z * P[5].z;
  float3 tintC = lerp(P[4].xyz, shadeMap.xyz, shadeMap.w);
  float3 shade = hh_hsv2rgb(h) * lerp(float3(1.0, 1.0, 1.0), tintC, P[7].w);
  if (P[27].x > 0.5 && P[16].w > 0.5) {
    float3 zt = P[31].xyz; float best = 0.5;
    if (idMap.x > best) { best = idMap.x; zt = P[28].xyz; }
    if (idMap.y > best) { best = idMap.y; zt = P[29].xyz; }
    if (idMap.z > best) { best = idMap.z; zt = P[30].xyz; }
    shade = shade * zt;
  }
  return shade;
}

// @section terminatorLine
// a coloured line where the light turns into the penumbra
float3 hh_terminatorLine(float3 col, float hl, float4 P[36]) {
  if (P[3].y > 0.5) { float band = 1.0 - smoothstep(0.0, max(P[3].x, 1.0e-4), abs(hl - P[1].x)); col = lerp(col, P[2].xyz, band * P[2].w); }
  return col;
}

// @section highlight
// the hard highlight where the surface faces the light and the eye, through the Highlight mask — added to the colour
float3 hh_highlight(float3 n, float3 L, float3 V, float specMask, float4 P[36]) {
  if (P[7].z < 0.5) return float3(0.0, 0.0, 0.0);
  float3 H = normalize(L + V);
  float th = 1.0 - P[7].x * 0.5; float ss = max(P[7].y, 1.0e-4);
  return P[6].xyz * (smoothstep(th - ss, th + ss, max(dot(n, H), 0.0)) * specMask * P[6].w);
}

// @section hairBand
// the hair's band (Kajiya-Kay along the strands; a second band shifted along them) — added to the colour. T: along the strands (zero
// length — none) · nh4: the band's normal round the head and how much of the ball holds (hh_hairN) · fl: the strand coordinates
// (hh_hairJit / the flow coordinates; w — 1 + the painted shape) · litK: lit (hh_lightSteps x)
float3 hh_hairBand(float3 L, float3 V, float3 T, float specMask, float litK, float4 nh4, float4 fl, float4 P[36]) {
  if (!(P[20].x > 0.5 && dot(T, T) > 1.0e-6)) return float3(0.0, 0.0, 0.0);
  float3 nh = nh4.xyz; float3 H = normalize(L + V);
  // a strand's strip: its own shift of the band and where across it the texel lies (1 — its middle); the waves and the spikes — the
  // angle round the head from the band's ball normal (the head's forward / right)
  float4 strand = hh_strand(fl.x, atan2(dot(nh4.xyz, P[23].xyz), dot(nh4.xyz, P[22].xyz) + 1.0e-6), P);
  float2 jit = strand.xy;
  // (the strand's line laid on the band's surface — the ball round the head — and shifted along its normal, each strand its own bit more)
  float3 Th = T - nh * dot(T, nh); Th = dot(Th, Th) > 1.0e-8 ? normalize(Th) : T;
  // (Round the head: the strand read down the ball's meridian — the band a latitude of the head, as the anime ring is)
  float rh = nh4.w;
  float3 Up = P[24].xyz; float3 Tm = -(Up - nh * dot(Up, nh)); bool tmOk = dot(Tm, Tm) > 1.0e-6; if (tmOk) Tm = normalize(Tm);
  if (rh > 0.0 && tmOk) Th = normalize(lerp(Th * (dot(Th, Tm) < 0.0 ? -1.0 : 1.0), Tm, rh));
  float sh = P[20].z + jit.x;
  // (the strand read pointing down the head — the band shifted toward the tips everywhere; where it runs round the head, blended)
  float wO = tmOk ? smoothstep(-0.2, 0.2, dot(Th, Tm)) : 1.0;
  // (Follows the camera: the band by the eye; 0 — by the light and the eye, Kajiya-Kay's way)
  float fv = saturate(P[24].w); float3 Hb = normalize(lerp(H, V, fv));
  float a1p = dot(normalize(Th + nh * sh), Hb), a1m = dot(normalize(-Th + nh * sh), Hb);
  float a2p = dot(normalize(Th + nh * (sh + P[21].y)), Hb), a2m = dot(normalize(-Th + nh * (sh + P[21].y)), Hb);
  float th1 = sqrt(lerp(a1m * a1m, a1p * a1p, wO)); float th2 = sqrt(lerp(a2m * a2m, a2p * a2p, wO));
  // (a strand's tooth length — at a soft edge the band's falloff; at a crisp edge drawn by the cut below)
  float edgeK = saturate(P[27].z);
  float prof = pow(jit.y, (1.5 + 2.5 * saturate(P[35].y)) * strand.w);
  float ampHere = lerp(1.0, strand.z, prof);
  float lenK = pow(1.0 / max(ampHere * ampHere, 0.04), 1.0 - edgeK);
  float k1 = pow(sqrt(max(1.0 - th1 * th1, 0.0)), P[20].y * lenK); float k2 = pow(sqrt(max(1.0 - th2 * th2, 0.0)), P[20].y * 0.5 * lenK);
  // (Toon edge: the band cut crisp at its half; each strand's piece pointed — Jagged edge; Spikes blends the needles over the even teeth)
  float hw = lerp(0.5, 0.02, edgeK);
  float cutEven = lerp(0.5, 0.985, sqrt(1.0 - jit.y) * saturate(P[21].w * 5.0));
  float gi = floor(fl.x * 0.31); float gt = frac(fl.x * 0.31); gt = gt * gt * (3.0 - 2.0 * gt);
  float gap = 0.72 + saturate(P[35].y) * 0.26 * (lerp(hh_h1(gi + 211.0), hh_h1(gi + 212.0), gt) - 0.5);
  float cutSpike = clamp(gap - 0.42 * prof * strand.z, 0.03, 0.98);
  float cut = lerp(cutEven, cutSpike, saturate(P[35].y * 1.6));
  k1 = lerp(k1, smoothstep(cut - hw, cut + hw, k1), saturate(P[27].z)); k2 = lerp(k2, smoothstep(cut - hw, cut + hw, k2), saturate(P[27].z));
  // (the flow coordinates baked: the band at its place along each strand from the root, as VNShader's Flow Coordinates)
  if (fl.z > 0.5) {
    float w = 0.8 / sqrt(max(P[20].y, 1.0)); float c = hh_bandC(fl, V, P);
    float bw1 = w * lerp(1.0, max(jit.y, 0.05), saturate(P[21].w * 4.0)) * strand.z; float sft = lerp(w * 0.5, 0.002, saturate(P[27].z));
    k1 = 1.0 - smoothstep(bw1 - sft, bw1 + sft, abs(fl.y - c));
    float c2 = c + P[21].y * 0.5; float bw2 = bw1 * 0.6; k2 = 1.0 - smoothstep(bw2 - sft, bw2 + sft, abs(fl.y - c2));
    if (fl.w > 0.5) { k1 = fl.w - 1.0; k2 = 0.0; }   // (the painted shape: the band as drawn)
  }
  float band = (k1 + k2 * P[20].w) * lerp(smoothstep(0.0, 0.2, dot(nh, L)), 1.0, fv);   // (following the eye: seen in the shade too)
  band = band * lerp(1.0, litK, saturate(P[12].w));            // (Hidden in the shadow: only where the hair is lit)
  return P[19].xyz * (band * specMask * P[19].w);
}

// @section rim
// a rim on the edge seen from the camera, through the Rim mask — added to the colour
float3 hh_rim(float3 n, float3 V, float rimMask, float litK, float4 P[36]) {
  if (P[9].z < 0.5) return float3(0.0, 0.0, 0.0);
  float fr = 1.0 - max(dot(n, V), 0.0); float th = 1.0 - P[9].x; float ss = max(P[9].y, 1.0e-4);
  float r = smoothstep(th - ss, th + ss, fr) * rimMask;
  if (P[9].w > 0.5) r = r * litK;
  return P[8].xyz * (r * P[8].w);
}

// @section lightAmbient
// the light's strength and the ambient added everywhere
float3 hh_lightAmbient(float3 col, float3 base, float4 P[36]) { return col * P[12].x + base * P[13].xyz * P[12].y; }

// @section emission
// what glows by itself: the Emission map times its colour — added to the colour
float3 hh_emission(float3 emis, float4 P[36]) { return P[11].x > 0.5 ? emis * P[10].xyz * P[10].w : float3(0.0, 0.0, 0.0); }

// @section toon
// base: the lit colour (linear) · n, L, V: the shading normal, to the light, to the eye (world, unit) · T: along the strands (unit;
// zero length — none) · shadeMap: the shadows' tint map (a — where painted) · mask, specMask, rimMask: the gray maps (their plain values
// where there is no map) · emis: the Emission map · sdfA / sdfB: the face SDF read at the UV and at the mirrored U · idMap: the Material
// ID map's colour · nh4: hh_hairN · fl: the strand coordinates. The blocks in turn:
float3 hh_toon(float3 base, float3 n, float3 L, float3 V, float3 T, float4 shadeMap, float mask, float specMask, float rimMask,
               float3 emis, float sdfA, float sdfB, float3 idMap, float4 nh4, float4 fl, float4 P[36]) {
  float hl = hh_lightPlace(n, L, mask, sdfA, sdfB, P);
  float2 steps = hh_lightSteps(hl, P);
  float3 col = hh_stepsMix(base, hh_shadeColour(base, shadeMap, idMap, P), steps, P);
  col = hh_terminatorLine(col, hl, P);
  col = col + hh_highlight(n, L, V, specMask, P);
  col = col + hh_hairBand(L, V, T, specMask, steps.x, nh4, fl, P);
  col = col + hh_rim(n, V, rimMask, steps.x, P);
  col = hh_lightAmbient(col, base, P);
  col = col + hh_emission(emis, P);
  return col;
}

// @section overHair
// the over-the-hair strength of a part (brows, lashes) by how squarely the face looks at the camera (the head locator; none — always)
float hh_overHair(float3 toEye, float mapValue, float4 P[36]) {
  float f = 1.0;
  if (P[22].w > 0.5) f = smoothstep(P[26].y, P[26].z, dot(P[22].xyz, toEye));
  return saturate(P[26].x * mapValue * f);
}

// @section glitter
// three numbers 0…1 of a cell (Dave Hoskins' hash without sine: the same on every GPU, no large sines)
float3 hh_hash32(float2 p) {
  float3 p3 = frac(float3(p.x, p.y, p.x) * float3(0.1031, 0.1030, 0.0973));
  p3 = p3 + dot(p3, p3.yxz + 33.33);
  return frac((p3.xxy + p3.yzz) * p3.zyx);
}
// (01.12, the author: "small point highlights on the cloth, as a wedding dress covered with sequins") the glitter: flakes over the UV — a
//  grid of Density cells across it, in a cell (Amount: how many hold one) a round flake at its own place and of its own size, its face
//  turned its own way from the surface (Scatter); it flashes where that face mirrors the light into the eye (Sparkle: how narrow the
//  angle) — so the flakes twinkle as the camera or the light moves. Added over hh_toon's colour by each engine.
//  uv: the texture's UV · n: the shading normal · L, V: to the light, to the eye · base: the lit colour (Takes the colour) · gm: the
//  Glitter mask (1 — none: everywhere). P[32]: colour, strength (0 — off) · P[33]: density, size, scatter, sparkle · P[34]: amount, in
//  the shadow, takes the colour, the mask is there
float3 hh_glitter(float2 uv, float3 n, float3 L, float3 V, float3 base, float gm, float4 P[36]) {
  float2 q = uv * max(P[33].x, 1.0);
  float px = length(fwidth(q));                                  // (the cells one pixel spans: before any branch — a derivative)
  float2 c = floor(q); float2 f = q - c;
  if (P[32].w <= 0.0 || gm <= 0.002) return float3(0.0, 0.0, 0.0);
  float3 h1 = hh_hash32(c); float3 h2 = hh_hash32(c + float2(37.0, 17.0));
  if (h1.z > P[34].x) return float3(0.0, 0.0, 0.0);              // (Amount: no flake in this cell)
  float r = 0.5 * saturate(P[33].y) * lerp(0.55, 1.0, h2.z);    // (its radius in the cell, each a little its own)
  float2 o = lerp(float2(r, r), float2(1.0 - r, 1.0 - r), h1.xy); // (its middle: anywhere it fits whole)
  float aa = max(px * 0.7, 0.01);
  float cov = 1.0 - smoothstep(r - aa, r + aa, length(f - o));
  // (far off, the flake smaller than a pixel: its light spread over the pixel as its share of the cell — a fine shimmer, not lost)
  cov = lerp(cov, 3.14159 * r * r, saturate(px - 0.6));
  // (its face: the surface's normal turned toward its own side, as far as Scatter lets it)
  float3 up = abs(n.y) < 0.95 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
  float3 t1 = normalize(cross(up, n)); float3 t2 = cross(n, t1);
  float2 tl = (h2.xy * 2.0 - 1.0) * (saturate(P[33].z) * 1.2);
  float3 nf = normalize(n + t1 * tl.x + t2 * tl.y);
  float k = dot(nf, normalize(L + V));
  float th = lerp(0.9, 0.9995, saturate(P[33].w));
  float fl = smoothstep(th, th + (1.0 - th) * 0.35, k);
  float lit = lerp(smoothstep(-0.05, 0.15, dot(n, L)), 1.0, saturate(P[34].y));   // (In the shadow: 0 — the lit side only)
  float3 tint = P[32].xyz * lerp(float3(1.0, 1.0, 1.0), base, saturate(P[34].z));   // (Takes the colour: tinted by the cloth)
  return tint * (cov * fl * lit * saturate(gm) * P[32].w * P[12].x);
}
