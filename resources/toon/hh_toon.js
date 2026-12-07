// HairHarpy Toon for three.js (r160+, WebGL2) — the same shader as HairHarpy's shader mode: toon_core.glsl, the parameters of every
// object's UV set from hh_toon.json (packed: 36 vec4, P), the maps of each UV set. Written by HairHarpy's Materials & Shader → Export.
//
//   import * as THREE from 'three';
//   import { loadHHToon } from './hh_toon.js';
//   const renderer = new THREE.WebGLRenderer({ antialias: true, stencil: true });       // (stencil: the brows over the hair)
//   const hh = await loadHHToon(THREE, 'export-folder-url');      // a glTF model (Blender's export): loadHHToon(THREE, url, { gltf: true })
//   hh.applyTo(model);                         // a glTF / FBX scene: meshes named as HairHarpy's objects, materials named as the UV sets
//   hh.setLight(new THREE.Vector3(0.4, 0.8, 0.5));       // to the light, world space (or hh.followLight(directionalLight) every frame)
//   hh.setHead(headBone);                      // optional: the head's Object3D — its forward (+Z) / up (+Y) drive the face SDF and the
//                                              // brows over the hair; without it the export's head locator (the rest pose) is used
//   hh.render(renderer, scene, camera);        // every frame, in place of renderer.render: the scene, then the outline of the parts with
//                                              // Outline → Lines at the joins (hh.screenOutline = false: those parts get the hull instead)
// Roles (hh_toon.json parts[].role): "over" — drawn again over the hair where it was seen (the stencil); "hair" — the hair.

const PRELUDE = `
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define frac fract
#define saturate(x) clamp((x), 0.0, 1.0)
#define atan2 atan
`;

const VERT = `
#include <common>
#include <skinning_pars_vertex>
uniform float uFlipV;
varying vec3 vN; varying vec2 vUV; varying vec3 vPos;
void main() {
  #include <skinbase_vertex>
  #include <begin_vertex>
  #include <beginnormal_vertex>
  #include <skinnormal_vertex>
  #include <skinning_vertex>
  vec4 wp = modelMatrix * vec4(transformed, 1.0);
  vPos = wp.xyz; vN = normalize(mat3(modelMatrix) * objectNormal); vUV = vec2(uv.x, uFlipV > 0.5 ? 1.0 - uv.y : uv.y);   // (the maps' rows top-down, flipY off: an FBX's V turned, a glTF's as it is)
  gl_Position = projectionMatrix * viewMatrix * wp;
}`;

const OUTLINE_VERT = `
#include <common>
#include <skinning_pars_vertex>
uniform vec4 P[36]; uniform sampler2D tOutline; uniform vec2 uView; uniform float uFlipV;
varying vec2 vUV;
void main() {
  #include <skinbase_vertex>
  #include <begin_vertex>
  #include <beginnormal_vertex>
  #include <skinnormal_vertex>
  #include <skinning_vertex>
  vec3 pos = transformed, nrm = objectNormal;
  vUV = vec2(uv.x, uFlipV > 0.5 ? 1.0 - uv.y : uv.y);
  float w = P[17].w; if (P[16].y > 0.5) w *= textureLod(tOutline, vUV, 0.0).r;
  // (the hull 0.2 % of the distance behind the surface — the eye is the view space's origin: on an open mesh seen from inside it
  //  must not fight the cloth at the same depth)
  vec4 mv = modelViewMatrix * vec4(pos, 1.0); mv.xyz *= 1.002;
  vec4 mvn = modelViewMatrix * vec4(pos + normalize(nrm) * 0.01, 1.0); mvn.xyz = mvn.xyz + (mv.xyz - mv.xyz / 1.002);
  vec4 c = projectionMatrix * mv;
  vec4 cn = projectionMatrix * mvn;
  vec2 d = cn.xy / cn.w - c.xy / c.w;
  if (P[18].x < 0.5) w = 0.0;
  // (P[35].z — Outline → Fixed on the model: the width a length on the model, 0.124 units a "pixel" as HairHarpy; else screen pixels)
  if (P[35].z > 0.5) c.xy += d * (w * 0.124 / 0.01) * c.w;
  else { d = dot(d, d) > 1e-14 ? normalize(d) : vec2(0.0); c.xy += d * w * 2.0 / max(uView, vec2(1.0)) * c.w; }
  gl_Position = c;
}`;
const OUTLINE_FRAG = `uniform vec4 P[36]; void main() { gl_FragColor = vec4(P[17].rgb, 1.0);
  #include <colorspace_fragment>
}`;   // (linear, as the surfaces: the same dark as HairHarpy's)

// The screen outline (Outline → Lines at the joins, P[13].w), as HairHarpy draws it: the parts drawn first into a float target —
// x the depth from the camera, y the object * 256 + the line's width * 8, z the depth's slope, w the line's colour (sRGB, 8 bits a
// channel) — then one pass over the screen puts the line on a pixel when a pixel near it (up to the widest line away, 8 directions)
// belongs to a part nearer the camera: a jump in depth, the background, or another object at about the same depth.
const ID_FRAG = `
uniform vec4 P[36]; uniform sampler2D tOutline; uniform float uObj; uniform vec2 uPx;
varying vec3 vN; varying vec2 vUV; varying vec3 vPos;
void main() {
  float d = -(viewMatrix * vec4(vPos, 1.0)).z;
  float w = 0.0;
  if (P[18].x > 0.5 && P[13].w > 0.5) {
    w = P[17].w; if (P[16].y > 0.5) w *= texture(tOutline, vUV).r;
    // (uPx: x — device pixels a HairHarpy pixel, y — pixels a unit makes at depth 1; Fixed on the model: 0.124 units a pixel)
    w *= P[35].z > 0.5 ? 0.124 * uPx.y / (isOrthographic ? 1.0 : max(d, 1e-4)) : uPx.x;
  }
  vec3 c = floor(pow(clamp(P[17].rgb, 0.0, 1.0), vec3(1.0 / 2.2)) * 255.0 + 0.5);
  gl_FragColor = vec4(d, uObj * 256.0 + clamp(floor(w * 8.0 + 0.5), 0.0, 255.0), max(abs(dFdx(d)), abs(dFdy(d))), c.r * 65536.0 + c.g * 256.0 + c.b);
}`;
const COMP_VERT = `void main() { gl_Position = vec4(position.xy, 0.0, 1.0); }`;
const COMP_FRAG = `
uniform sampler2D tIds; uniform vec4 uProj; uniform vec3 uMisc;   // uProj: the projection's z and w rows; uMisc: the step (part of the depth, units), the widest line
const ivec2 DIRS[8] = ivec2[8](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1), ivec2(1, 1), ivec2(-1, 1), ivec2(1, -1), ivec2(-1, -1));
void main() {
  ivec2 Pp = ivec2(gl_FragCoord.xy), sz = textureSize(tIds, 0);
  vec4 p = texelFetch(tIds, Pp, 0);
  bool bgP = p.y < 0.5; float dP = p.x, idP = floor(p.y / 256.0);
  int R = int(uMisc.z + 0.999);
  float best = 0.0, bestD = 0.0, bestC = 0.0;
  for (int r = 1; r <= R; r++) for (int k = 0; k < 8; k++) {
    ivec2 o = DIRS[k] * r, Q = Pp + o;
    if (Q.x < 0 || Q.y < 0 || Q.x >= sz.x || Q.y >= sz.y) continue;
    vec4 q = texelFetch(tIds, Q, 0);
    float wQ = mod(q.y, 256.0) / 8.0; if (q.y < 0.5 || wQ <= 0.0) continue;   // (nothing there, or a part with no screen line)
    float dist = length(vec2(o)), cov = clamp(wQ - dist + 0.5, 0.0, 1.0);
    if (cov <= best) continue;
    float dQ = q.x; bool line = bgP;
    if (!line) {
      float m = uMisc.x * dQ + uMisc.y, idQ = floor(q.y / 256.0);
      // (another object: behind it by a hair already, at the same depth on one side only; the same object: only a step bigger than
      //  the surface's own slope — a crease turns fast but without a jump)
      if (idQ != idP) { float mo = m * 0.06; line = dP - dQ > mo || (abs(dP - dQ) <= mo && idP < idQ); }
      else line = dP - dQ > m + 1.5 * max(q.z, p.z) * (abs(float(o.x)) + abs(float(o.y)));
    }
    if (line) { best = cov; bestD = dQ; bestC = q.w; }
  }
  if (best <= 0.0) discard;
  float ze = -bestD;
  gl_FragDepth = clamp((uProj.x * ze + uProj.y) / (uProj.z * ze + uProj.w) * 0.5 + 0.5, 0.0, 1.0);   // (at the nearer part's depth: what is in front hides it)
  vec3 c = vec3(floor(bestC / 65536.0), mod(floor(bestC / 256.0), 256.0), mod(bestC, 256.0)) / 255.0;
  gl_FragColor = vec4(pow(c, vec3(2.2)), best);
  #include <colorspace_fragment>
}`;
const ID_LAYER = 31;

function fragment(core) {
  return PRELUDE + `
uniform vec4 P[36]; uniform vec3 uLight; uniform float uOverPass; uniform float uUseAlpha; uniform vec3 uBaseColor;
uniform sampler2D tBase, tShade, tMask, tSpec, tRim, tEmis, tNormal, tFlow, tSdf, tOutline, tOver, tId, tFlowUV, tShape, tGlitter, tHeadBall;
varying vec3 vN; varying vec2 vUV; varying vec3 vPos;
` + core + `
void main() {
  vec4 h14 = P[14], h15 = P[15], h16 = P[16];
  vec4 tex = h14.x > 0.5 ? texture(tBase, vUV) : vec4(uBaseColor, 1.0);
  // (the map's alpha only on a see-through part, as HairHarpy: a solid part's map is 0 outside the shells — no holes from its mips)
  vec3 base = tex.rgb * P[0].rgb; float a = uUseAlpha > 0.5 ? tex.a : 1.0; if (a < 0.02) discard;
  vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;
  vec3 V = normalize(cameraPosition - vPos);
  vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos); vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
  vec3 p2 = cross(dp2, N), p1 = cross(N, dp1);
  vec3 Tu = p2 * du1.x + p1 * du2.x, Bd = p2 * du1.y + p1 * du2.y;
  float im = inversesqrt(max(max(dot(Tu, Tu), dot(Bd, Bd)), 1e-20)); Tu *= im; Bd *= im;
  vec3 n = N;
  if (h15.z > 0.5 && P[11].y > 0.5) { vec3 t = texture(tNormal, vUV).xyz * 2.0 - 1.0; t.xy *= P[11].z; n = normalize(Tu * t.x - Bd * t.y + N * max(t.z, 1e-3)); }
  vec3 T = vec3(0.0); float flowW = 0.0; int axis = int(P[21].x + 0.5);
  // (the hair flows' coordinates — r across the strand, g along it, ba its direction in the picture — and the highlight shape, as HairHarpy)
  vec4 fc = P[27].w > 0.5 ? texture(tFlowUV, vUV) : vec4(0.0); bool fcOn = fc.b + fc.a > 0.02;
  vec4 hairFl = fcOn ? vec4(fc.r * max(P[3].w, 1.0), fc.g * 2.0 - 1.0, 1.0, 0.0) : hh_hairJit(vUV, P);
  if (fcOn && P[25].w > 0.5) { vec2 su = hh_shapeUV(hairFl, V, P); vec2 gx = vec2(dFdx(hairFl.x), dFdx(su.y)), gy = vec2(dFdy(hairFl.x), dFdy(su.y));
    hairFl.w = 1.0 + textureGrad(tShape, vec2(su.x, clamp(su.y, 0.002, 0.998)), gx, gy).r * step(0.0, su.y) * step(su.y, 1.0); }
  if (P[20].x > 0.5) {
    if (fcOn && !(axis == 0 && h15.w > 0.5 && texture(tFlow, vUV).a > 0.05)) { vec2 d = fc.ba * 2.0 - 1.0; T = dot(d, d) > 1e-4 ? Tu * d.x + Bd * d.y : Bd; }
    else if (axis == 0 && h15.w > 0.5) { vec4 f = texture(tFlow, vUV); vec2 d = f.xy * 2.0 - 1.0; float dl = length(d);
      T = Bd; if (dl > 1e-3) { vec3 Tp = Tu * (d.x / dl) + Bd * (d.y / dl); float w = smoothstep(0.0, 0.85, f.a) * smoothstep(0.0, 0.5, dl); T = normalize(mix(Bd * sign(dot(Tp, Bd) + 1e-4), Tp, w)); flowW = w; }
      hairFl.x = mix(hairFl.x, hh_flowAcross(vUV, f.z, P), smoothstep(0.1, 0.5, f.a)); }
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
  float hb = P[35].w > 0.5 ? texture(tHeadBall, vUV).r : 1.0;   // (the Head ball mask: black — the part keeps its own normals)
  vec4 nh4 = hh_ballKeep(hh_hairN(n, vPos, P), n, hb); nh4.w *= 1.0 - flowW;   // (a painted Flow outweighs Round the head where it is)
  vec3 col = hh_toon(base, hh_ballKeepN(hh_shadeN(n, vPos, P), n, hb), normalize(uLight), V, T, shadeMap, mask, specMask, rimMask, emis, sdfA, sdfB, idMap, nh4, hairFl, P);
  col += hh_glitter(vUV, n, normalize(uLight), V, base, P[34].w > 0.5 ? texture(tGlitter, vUV).r : 1.0, P);   // (the sequins)
  if (uOverPass > 0.5) { a *= hh_overHair(V, h16.z > 0.5 ? texture(tOver, vUV).r : 1.0, P); if (a < 0.01) discard; }
  gl_FragColor = vec4(col, a);
  #include <colorspace_fragment>
}`;
}

export async function loadHHToon(THREE, baseUrl, options = {}) {
  const lib = await (await fetch(baseUrl + '/hh_toon.json')).json();
  const core = await (await fetch(baseUrl + '/' + (lib.core || 'toon_core.glsl'))).text();
  return new HHToon(THREE, lib, core, baseUrl, options);
}

export class HHToon {
  constructor(THREE, lib, core, baseUrl, options = {}) {
    this.flipV = options.gltf ? 0 : 1;   // (a glTF keeps its V top-down already; an FBX / OBJ has it bottom-up)
    this.THREE = THREE; this.lib = lib; this.core = core; this.base = baseUrl;
    this.loader = new THREE.TextureLoader(); this.tex = new Map(); this.mats = [];
    this.light = new THREE.Vector3(0.4, 0.8, 0.5).normalize(); this.view = new THREE.Vector2(1280, 720);
    const white = new Uint8Array([255, 255, 255, 255]); this.white = new THREE.DataTexture(white, 1, 1); this.white.needsUpdate = true;
    // (the screen outline: on by default where a part asks for it; false — those parts get the hull)
    this.screenOutline = true; this.idMeshes = []; this.screenHulls = []; this.anyScreen = false; this.center = new THREE.Vector3();
    this.px = new THREE.Vector2(1, 1); this.noId = new THREE.MeshBasicMaterial({ visible: false });
  }
  texture(file, srgb) {
    if (!file) return this.white;
    if (!this.tex.has(file)) { const t = this.loader.load(this.base + '/' + file); t.flipY = false; t.wrapS = t.wrapT = this.THREE.RepeatWrapping;
      t.colorSpace = srgb ? this.THREE.SRGBColorSpace : this.THREE.NoColorSpace; this.tex.set(file, t); }
    return this.tex.get(file);
  }
  part(objectName, set) { return this.lib.parts.find(p => p.object === objectName && p.set === set) || this.lib.parts.find(p => p.set === set); }
  uniforms(part) {
    const T = this.THREE, maps = (this.lib.sets[part.maps || part.set] || {}).maps || {}, slots = this.lib.slots, srgb = this.lib.srgb;
    const P = []; for (let i = 0; i < 36; i++) P.push(new T.Vector4(part.P[i * 4] ?? 0, part.P[i * 4 + 1] ?? 0, part.P[i * 4 + 2] ?? 0, part.P[i * 4 + 3] ?? 0));
    // (by the slot's place in hh_toon.json's "slots"; Roughness, Metallic, Opacity are not this shader's)
    const names = ['tBase', 'tShade', 'tMask', 'tSpec', 'tRim', 'tEmis', 'tNormal', 'tFlow', 'tSdf', 'tOutline', 'tOver', 'tId', null, null, null, 'tFlowUV', 'tShape', 'tGlitter', 'tHeadBall'];
    const u = { P: { value: P }, uLight: { value: this.light }, uOverPass: { value: 0 }, uUseAlpha: { value: part.transparent ? 1 : 0 }, uBaseColor: { value: new T.Color(1, 1, 1) }, uView: { value: this.view }, uFlipV: { value: this.flipV } };
    names.forEach((n, i) => { if (!n) return; const f = i === 8 ? part.sdf : maps[slots[i]]; u[n] = { value: this.texture(f, srgb[i]) }; });
    return u;
  }
  material(part, overPass = false) {
    const T = this.THREE;
    const m = new T.ShaderMaterial({ uniforms: this.uniforms(part), vertexShader: VERT, fragmentShader: fragment(this.core), side: T.DoubleSide, transparent: overPass || !!part.transparent });
    m.uniforms.uOverPass.value = overPass ? 1 : 0;
    if (part.role === 'over' && !overPass) { m.stencilWrite = true; m.stencilRef = 1; m.stencilFunc = T.AlwaysStencilFunc; m.stencilZPass = T.ReplaceStencilOp; }
    else if (part.role === 'hair' && !overPass) { m.stencilWrite = true; m.stencilRef = 2; m.stencilWriteMask = 2; m.stencilFunc = T.AlwaysStencilFunc; m.stencilZPass = T.ReplaceStencilOp; }
    else if (!overPass) { m.stencilWrite = true; m.stencilRef = 0; m.stencilFunc = T.AlwaysStencilFunc; m.stencilZPass = T.ReplaceStencilOp; }
    // (bit 0 — the over part seen, bit 1 — hair in front of it: drawn again only where both are)
    if (overPass) { m.depthTest = false; m.depthWrite = false; m.stencilWrite = true; m.stencilRef = 3; m.stencilFuncMask = 3; m.stencilFunc = T.EqualStencilFunc; m.stencilZPass = T.KeepStencilOp; m.stencilWriteMask = 0; }
    this.mats.push(m); return m;
  }
  outline(part) {
    const T = this.THREE, u = this.uniforms(part);
    const m = new T.ShaderMaterial({ uniforms: u, vertexShader: OUTLINE_VERT, fragmentShader: OUTLINE_FRAG, side: T.BackSide });
    this.mats.push(m); return m;
  }
  // (the screen outline's buffer: the part's depth, object, line width and colour; a see-through part leaves nothing there)
  idMaterial(part, obj) {
    const T = this.THREE;
    if (part.transparent) return this.noId;
    const u = this.uniforms(part); u.uObj = { value: obj }; u.uPx = { value: this.px };
    const m = new T.ShaderMaterial({ uniforms: u, vertexShader: VERT, fragmentShader: ID_FRAG, side: T.DoubleSide });
    this.mats.push(m); return m;
  }
  // every mesh of the model: its material (by the UV set's name) made a HairHarpy Toon material; the outline and the over-the-hair copy added
  applyTo(root) {
    const extra = [];
    new this.THREE.Box3().setFromObject(root).getCenter(this.center);
    root.traverse(o => {
      if (!o.isMesh) return;
      const list = Array.isArray(o.material) ? o.material : [o.material];
      const made = list.map(m => { const part = this.part(o.name, m && m.name); return part ? { part, mat: this.material(part) } : { part: null, mat: m }; });
      o.material = Array.isArray(o.material) ? made.map(x => x.mat) : made[0].mat;
      const order = { over: 0, '': 1, hair: 2 };
      const first = made.find(x => x.part); if (!first) return;
      o.renderOrder = order[first.part.role || ''] ?? 1;
      const screen = first.part.P[13 * 4 + 3] > 0.5;
      if (first.part.P[18 * 4] > 0.5) extra.push([o, this.outline(first.part), 3, screen]);
      if (first.part.role === 'over') extra.push([o, this.material(first.part, true), 10, false]);
      const obj = this.idMeshes.length + 1, ids = made.map(x => x.part ? this.idMaterial(x.part, obj) : this.noId);
      o.userData.hhIds = Array.isArray(o.material) ? ids : ids[0]; o.layers.enable(ID_LAYER); this.idMeshes.push(o);
      if (made.some(x => x.part && x.part.P[18 * 4] > 0.5 && x.part.P[13 * 4 + 3] > 0.5)) this.anyScreen = true;
    });
    const T = this.THREE;
    for (const [o, mat, order, screen] of extra) {
      let c;
      if (o.isSkinnedMesh) { c = new T.SkinnedMesh(o.geometry, mat); c.bind(o.skeleton, o.bindMatrix); c.position.copy(o.position); c.quaternion.copy(o.quaternion); c.scale.copy(o.scale); o.parent.add(c); }
      else { c = new T.Mesh(o.geometry, mat); o.add(c); }
      c.renderOrder = order; c.frustumCulled = o.frustumCulled;
      if (screen) this.screenHulls.push(c);   // (shown only while the screen outline is off)
    }
  }
  // the scene and its screen outline — in place of renderer.render(scene, camera)
  render(renderer, scene, camera) {
    const use = this.screenOutline && this.anyScreen;
    for (const h of this.screenHulls) h.visible = !use;
    renderer.render(scene, camera);
    if (use) this.renderOutline(renderer, scene, camera);
  }
  renderOutline(renderer, scene, camera) {
    const T = this.THREE, size = renderer.getDrawingBufferSize(new T.Vector2()), W = size.x, H = size.y;
    if (!this.ids) {
      this.ids = new T.WebGLRenderTarget(W, H, { type: T.FloatType, format: T.RGBAFormat, minFilter: T.NearestFilter, magFilter: T.NearestFilter, depthBuffer: true, generateMipmaps: false });
      this.compMat = new T.ShaderMaterial({ vertexShader: COMP_VERT, fragmentShader: COMP_FRAG, transparent: true, depthTest: true, depthWrite: false,
        uniforms: { tIds: { value: this.ids.texture }, uProj: { value: new T.Vector4() }, uMisc: { value: new T.Vector3() } } });
      const q = new T.Mesh(new T.PlaneGeometry(2, 2), this.compMat); q.frustumCulled = false;
      this.compScene = new T.Scene(); this.compScene.add(q); this.compCam = new T.OrthographicCamera(-1, 1, 1, -1, 0, 1);
    }
    if (this.ids.width !== W || this.ids.height !== H) this.ids.setSize(W, H);
    const e = camera.projectionMatrix.elements, ortho = !!camera.isOrthographicCamera, kpx = Math.abs(e[5]) * H * 0.5;
    this.px.set(H / Math.max(1, this.view.y), kpx);
    // (the widest line: how far the screen pass looks round a pixel)
    const dist = Math.max(1e-3, camera.getWorldPosition(new T.Vector3()).distanceTo(this.center));
    let wMax = 1;
    for (const o of this.idMeshes) for (const m of [].concat(o.userData.hhIds)) { const P = m.uniforms && m.uniforms.P.value; if (!P || P[13].w < 0.5 || P[18].x < 0.5) continue;
      wMax = Math.max(wMax, P[35].z > 0.5 ? P[17].w * 0.124 * kpx / (ortho ? 1 : 0.5 * dist) : P[17].w * this.px.x); }
    this.compMat.uniforms.uProj.value.set(e[10], e[14], e[11], e[15]);
    this.compMat.uniforms.uMisc.value.set(ortho ? 0 : 0.01, ortho ? 0.01 * dist : 0, Math.min(wMax, 24));   // (a step: 1 % of the depth in one object, 0.06 % between two)
    // the buffer: only the model's meshes (their layer), each in its outline-buffer material
    const prev = { target: renderer.getRenderTarget(), color: renderer.getClearColor(new T.Color()), alpha: renderer.getClearAlpha(), auto: renderer.autoClear,
                   bg: scene.background, over: scene.overrideMaterial, mask: camera.layers.mask };
    const keep = this.idMeshes.map(o => o.material);
    this.idMeshes.forEach(o => { o.material = o.userData.hhIds; });
    scene.background = null; scene.overrideMaterial = null; camera.layers.set(ID_LAYER);
    renderer.setRenderTarget(this.ids); renderer.setClearColor(0x000000, 0); renderer.clear(true, true, false);
    renderer.render(scene, camera);
    this.idMeshes.forEach((o, i) => { o.material = keep[i]; });
    scene.background = prev.bg; scene.overrideMaterial = prev.over; camera.layers.mask = prev.mask;
    renderer.setRenderTarget(prev.target); renderer.setClearColor(prev.color, prev.alpha);
    // the line over the picture, depth tested against the scene drawn just before
    renderer.autoClear = false; renderer.render(this.compScene, this.compCam); renderer.autoClear = prev.auto;
  }
  setLight(dir) { this.light.copy(dir).normalize(); }
  followLight(directional) { this.light.copy(directional.position).sub(directional.target.position).normalize(); }
  setViewSize(w, h) { this.view.set(w, h); }
  // the head's axes from a bone / an object: forward +Z, up +Y (as HairHarpy's locator)
  setHead(obj) {
    const T = this.THREE, q = obj.getWorldQuaternion(new T.Quaternion());
    const f = new T.Vector3(0, 0, 1).applyQuaternion(q), u = new T.Vector3(0, 1, 0).applyQuaternion(q), r = new T.Vector3().crossVectors(u, f);
    for (const m of this.mats) { const P = m.uniforms.P.value; P[22].set(f.x, f.y, f.z, 1); P[23].set(r.x, r.y, r.z, 0); P[24].set(u.x, u.y, u.z, 0); }
  }
}
