"""HairHarpy Toon -> Unreal Engine 5 (editor Python). Run in the editor: Tools > Execute Python Script... > this file
(Python Editor Script Plugin on). It reads hh_toon.json beside its folder (the export of HairHarpy's Materials & Shader).

Select the model first: its meshes in the Content Browser (or its actors in the level; nothing selected — every actor whose mesh has
a slot named as an exported UV set). Beside the model (the folder its meshes are in) it makes:

  Textures/<map>/T_<set>_<map>        the maps by their kind (BaseColor, ShadeColor, ShadowMask...)
  Materials/M_HHToon                  the material: every parameter by name, in a group per HairHarpy block ("03 Light steps"),
                                      HairHarpy's tip as its description, a "Use ..." switch per map; one Custom node "HairHarpy Toon"
                                      packs them as HairHarpy does and shades; Global: Brightness on its colour
  Materials/M_HHToon_Outline          the inverted hull for the slots' Overlay Material (its parameters as M_HHToon's Outline group)
  Materials/Instances/MI_<model>      the model's master instance: the head locator, Brightness, what the model's main material sets
                      MI_<model>_<mat>  one per HairHarpy material (Default, Skin, Hair...): only what differs from the model's
                      MI_<instance>   one per HairHarpy instance (Body, Hair...): only what differs from its material, its maps
                      MIO_...         the same three for the outline

Each instance sets only what differs from its parent: a value turned in MI_<model> reaches every part that does not set it itself.
The mesh assets' own slots (named as the UV sets; a second instance in a set has a slot of its own: Hair_UVSet_Brows) get the
instances and the outline (a static mesh's slot: its own Overlay Material). The parts over the hair (brows, lashes) are pulled toward
the eye ("Over the hair: Pull to the camera, cm"): drawn over the fringe in one mesh, rigged or not. The light: the Sky Atmosphere's
first directional light (SkyAtmosphereLightDirection). Nanite is turned off on the meshes it sets.
"""
import json
import re
import os
import posixpath
import struct
import zlib

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SLOT_PARAM = ["BaseColorTex", "ShadeTex", "ShadowMaskTex", "SpecularTex", "RimTex", "EmissionTex", "NormalTex", "FlowTex", "SdfTex",
              "OutlineTex", "OverHairTex", "IdTex", None, None, "OpacityTex", "FlowUVTex", "HairShapeTex", "GlitterTex", "HeadBallTex"]   # (by the slot's place; Roughness, Metallic, Opacity: not this shader's)
TEX_PARAMS = [n for n in SLOT_PARAM if n]
# REBUILD_MATERIALS: False — M_HHToon, M_HHToon_Outline and the MF_HH_ functions already in the model's Materials folder are kept as they
# are (your own nodes in them stay); only the textures and the instances are made again. True — they are made anew from this script.
REBUILD_MATERIALS = False
# the materials' version: an M_HHToon made by another version of this script is made anew all the same (its fixes would be missing) —
# the Output Log says so
MATERIALS_VERSION = "2026-12-03.11"
# (M_HHToon_Outline's own: made anew when older — it holds no hand edits; 06.12: the screen outline's switch)
OUTLINE_VERSION = "2026-12-06.1"
OVER_SUFFIX = "_HHOverHair"
# (03.12: the export window's choices — hh_toon.json "options": "unreal": hierarchy, model, folder, outline, naniteOff, rebuild, overPull)
OPTS = {}
PACKABLE = ("ShadowMask", "Specular", "RimMask", "OutlineWidth")   # (the masks the export may pack in one RGBA picture: R, G, B, A)   # (the over-the-hair copies of the scripts before 02.12: removed when found)
OVER_PULL_CM = 3.0   # (how far an over-the-hair part (the brows) is pulled toward the eye: the fringe within this distance in front of it is drawn under it)

MEL = unreal.MaterialEditingLibrary
ATL = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary


def inputs(names):
    """The Custom node's inputs (a struct built field by field: UE 5.7's CustomInput takes no keyword arguments)."""
    out = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        out.append(ci)
    return out


def white_linear(dest):
    """A white texture read linear: the default of the mask / normal / direction slots (a linear sampler wants a linear texture)."""
    path = dest + "/T_HHToon_WhiteLinear"
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    raw = b"".join(b"\x00" + b"\xff" * 16 for _ in range(4))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    f = os.path.join(unreal.Paths.project_intermediate_dir(), "T_HHToon_WhiteLinear.png")
    with open(f, "wb") as o:
        o.write(png)
    t = unreal.AssetImportTask(); t.filename = f; t.destination_path = dest; t.destination_name = "T_HHToon_WhiteLinear"
    t.automated = True; t.replace_existing = True; t.save = True
    ATL.import_asset_tasks([t])
    tex = unreal.load_asset(path)
    tex.set_editor_property("srgb", False)
    EAL.save_loaded_asset(tex)
    return tex


def load_json():
    with open(os.path.join(ROOT, "hh_toon.json"), "r", encoding="utf-8") as f:
        return json.load(f)


def core_text(lib):
    with open(os.path.join(ROOT, lib.get("core", "toon_core.glsl")), "r", encoding="utf-8") as f:
        return f.read()


def norm(name):
    """An object's name as it can be compared: Unreal reads the FBX's UTF-8 names as Latin-1 ("Head · Face" → "Head_Â·_Face") and puts
    "_" for spaces — undone, then lower case with every run of other characters one "_" (02.12)"""
    s = str(name)
    try:
        s = s.encode("cp1252").decode("utf-8")
    except Exception:
        pass
    return re.sub(r"[\W_]+", "_", s.lower()).strip("_")


def safe(name):
    return "".join(c if c.isalnum() or c in "_-" else "_" for c in name)


def import_textures(lib, dest):
    """Every map file of every set, once; colour maps sRGB, the rest linear (Normal not as a normal map: unpacked by the shader)."""
    out = {}
    srgb = dict(zip(lib["slots"], lib["srgb"]))
    files = {}
    for set_name, s in lib["sets"].items():
        for slot, rel in s.get("maps", {}).items():
            files[rel] = (srgb.get(slot, False), "Masks" if rel.endswith("_Masks.png") else slot)
    for p in lib["parts"]:
        if p.get("sdf"):
            files[p["sdf"]] = (False, "FaceSDF")
    tasks = []
    for rel, (is_srgb, kind) in files.items():
        t = unreal.AssetImportTask()
        t.filename = os.path.join(ROOT, rel)
        t.destination_path = dest + "/" + safe(kind)   # (a folder per kind of map — 02.12, the author's layout)
        t.destination_name = "T_" + safe(os.path.splitext(os.path.basename(rel))[0])
        t.automated = True
        t.replace_existing = True
        t.save = True
        tasks.append((t, rel, is_srgb, kind))
    ATL.import_asset_tasks([t[0] for t in tasks])
    TCS = unreal.TextureCompressionSettings
    for t, rel, is_srgb, kind in tasks:
        path = t.destination_path + "/" + t.destination_name
        tex = unreal.load_asset(path)
        if not tex:
            continue
        tex.set_editor_property("srgb", bool(is_srgb))
        # (02.12, "TEXTURE STREAMING POOL OVER 1.523 GiB BUDGET": the masks, the flow, the normals were kept uncompressed — 85 MB a 4K map.
        #  Now block-compressed as the colours are (BC1, BC3 with an alpha: ~11 / 21 MB a 4K map; BC7 where blocks showed); left exact only:
        #  the hair flows' coordinates — numbers, 16 bits a channel (8 bits step the band's edge) — and the face's SDF, whose steps a
        #  4×4 block would break into stairs)
        if kind == "FlowCoords":
            tex.set_editor_property("compression_settings", TCS.TC_HDR)
        elif kind == "FaceSDF":
            tex.set_editor_property("compression_settings", TCS.TC_VECTOR_DISPLACEMENTMAP)
        elif kind in ("Flow", "ShadowMask", "Normal", "HairShape", "Masks"):
            # (BC7: the strands' directions, the shadow's shift, the normals — BC1/BC3's 4×4 blocks showed as squares in the hair band and the
            #  shadow's edge; BC7 at BC3's size keeps them smooth)
            tex.set_editor_property("compression_settings", TCS.TC_BC7)
        else:
            tex.set_editor_property("compression_settings", TCS.TC_DEFAULT)
        try:
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        except Exception:
            pass
        EAL.save_loaded_asset(tex)
        out[rel] = tex
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# The parameters by name (02.12, the author: "the shader's structure is not clear — I can't tune it by hand"): every HairHarpy parameter
# the shading reads is a named parameter of the master material, in a group per HairHarpy block ("03 Light steps"), with HairHarpy's
# tip as its description; each map has its texture and a "Use ..." switch. Inside, one Custom node packs them as HairHarpy does
# (hh_toon.json "layout" — the same packing, checked number by number) and runs the shading core.
# ---------------------------------------------------------------------------------------------------------------------------------
GLOBAL_GROUP = "00 Global"
HEAD_GROUP = "99 Head locator"
BRIGHTNESS = "Global: Brightness"
SEE_THROUGH = "Base colour: See-through"
FLIP_GREEN = "Normals: DirectX normal map (green down)"
PULL = "Over the hair: Pull to the camera, cm"
HEAD = {"headPos": "Head locator: Position", "headFwd": "Head locator: Forward", "headRight": "Head locator: Right",
        "headUp": "Head locator: Up", "headOn": "Head locator: On", "headSize": "Head locator: Size"}


class Spec:
    """What the master material shows: the parameters the packing reads, by HairHarpy's blocks, and the maps."""
    def __init__(self, lib):
        self.defs = {p["key"]: p for p in lib["params"]}
        self.mlabel = {m["key"]: m["label"] for m in lib["modules"]}
        self.mtip = {m["key"]: m["tip"] for m in lib["modules"]}
        self.layout = lib["layout"]
        used = set(re.findall(r"[A-Za-z_]\w*", " ".join(e for row in self.layout for e in row)))
        # (the packed ones, and the base map's own alpha as the opacity — read by the material itself, not packed)
        self.keys = [p["key"] for p in lib["params"] if (p["key"] in used or p["key"] == "alphaFromBase") and p["kind"] in "bfec"]
        # the maps: slot → (the core's texture input, the parameter key that names it)
        self.tex = []
        for s, (tin, key) in enumerate(zip(SLOT_PARAM, lib["slotKeys"])):
            if tin:
                d = self.defs.get(key)
                mod = d["module"] if d else ("aniso" if s in (15, 16) else "base")
                label = d["label"] if d else lib["slots"][s]
                self.tex.append((s, tin, lib["slots"][s], mod, label))
        self.slot_keys = lib["slotKeys"]
        self.tname, self.uname_t, seen = {}, {}, set()
        for t in self.tex:
            base = "%s: %s" % (self.mlabel[t[3]], t[4])
            if base in seen:
                base = "%s: %s map" % (self.mlabel[t[3]], t[2])
            seen.add(base)
            self.tname[t[0]] = base
            short = base.split(": ", 1)[1]
            self.uname_t[t[0]] = "%s: Use %s" % (self.mlabel[t[3]], "map" if short == "Map" else short.lower())
        mods = [m["key"] for m in lib["modules"]]
        present = {self.defs[k]["module"] for k in self.keys} | {t[3] for t in self.tex}
        self.order = [m for m in mods if m in present]
        self.group = {m: "%02d %s" % (i + 1, self.mlabel[m]) for i, m in enumerate(self.order)}

    def uname(self, key):
        d = self.defs[key]
        return "%s: %s" % (self.mlabel[d["module"]], d["label"])

    def tex_name(self, t):
        return self.tname[t[0]]

    def use_name(self, t):
        return self.uname_t[t[0]]

    def value(self, params, key):
        """A parameter's value as the instance takes it: a colour linear (as HairHarpy packs it), a switch a bool, the rest a number."""
        d = self.defs[key]
        v = params.get(key, d["def"])
        if d["kind"] == "c":
            h = (v if isinstance(v, str) and v.startswith("#") else d["def"]).lstrip("#")
            return tuple(lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))
        if d["kind"] == "b":
            return bool(v)
        return float(v) if isinstance(v, (int, float)) else float(d["def"] or 0)


def lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hlsl(e, keys):
    """A layout expression of hh_toon.json in HLSL (a parameter comes in as p_<key>: no clash with HLSL's own words)."""
    e = e.strip()
    if " ? " in e:
        c, rest = e.split(" ? ", 1); a, b = rest.split(" : ", 1)
        return "(%s > 0.5 ? %s : %s)" % (hlsl(c, keys), hlsl(a, keys), hlsl(b, keys))
    if " * " in e:
        a, b = e.split(" * ", 1)
        return "(%s * %s)" % (hlsl(a, keys), hlsl(b, keys))
    if re.fullmatch(r"-?\d+(\.\d+)?", e):
        return e if "." in e else e + ".0"
    return ("p_" + e) if e.split(".")[0] in keys else e


def expr(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def mat_prop(name):
    """A material output by name across engine versions (UE 5.5's Python has no MP_WORLD_POSITION_OFFSET member under that name)."""
    e = unreal.MaterialProperty
    if hasattr(e, "MP_" + name):
        return getattr(e, "MP_" + name)
    key = name.replace("_", "").lower()
    for attr in dir(e):
        if attr.startswith("MP_") and attr[3:].replace("_", "").lower() == key:
            return getattr(e, attr)
    raise AttributeError("MaterialProperty " + name + ": " + ", ".join(a for a in dir(e) if a.startswith("MP_")))


class Graph:
    """A material's parameter nodes laid out in a column, a comment box round each group."""
    def __init__(self, mat, x=-2600, y=-200):
        self.mat, self.x, self.y, self.top, self.group, self.prio = mat, x, y, y, None, 0
        self.one = expr(mat, unreal.MaterialExpressionConstant, x - 400, y - 200); self.one.set_editor_property("r", 1.0)
        self.zero = expr(mat, unreal.MaterialExpressionConstant, x - 400, y - 120); self.zero.set_editor_property("r", 0.0)

    def begin(self, group):
        self.end(); self.group, self.top, self.prio = group, self.y, 0; self.y += 50

    def end(self):
        if self.group is None:
            return
        try:
            c = expr(self.mat, unreal.MaterialExpressionComment, self.x - 30, self.top)
            c.set_editor_property("text", self.group)
            c.set_editor_property("size_x", 420); c.set_editor_property("size_y", self.y - self.top + 10)
        except Exception:
            pass
        self.y += 60; self.group = None

    def _p(self, e, name, tip, h=80):
        e.set_editor_property("parameter_name", name); e.set_editor_property("group", self.group or "")
        e.set_editor_property("sort_priority", self.prio); self.prio += 1
        if tip:
            try:
                e.set_editor_property("desc", tip)
            except Exception:
                pass
        self.y += h
        return e

    def scalar(self, name, default, tip="", lo=None, hi=None):
        e = self._p(expr(self.mat, unreal.MaterialExpressionScalarParameter, self.x, self.y), name, tip)
        e.set_editor_property("default_value", float(default))
        if lo is not None and hi is not None and hi > lo:
            e.set_editor_property("slider_min", float(lo)); e.set_editor_property("slider_max", float(hi))
        return e

    def switch(self, name, default, tip=""):
        e = self._p(expr(self.mat, unreal.MaterialExpressionStaticSwitchParameter, self.x, self.y), name, tip, 110)
        e.set_editor_property("default_value", bool(default))
        MEL.connect_material_expressions(self.one, "", e, "True"); MEL.connect_material_expressions(self.zero, "", e, "False")
        return e

    def color(self, name, rgb, tip=""):
        e = self._p(expr(self.mat, unreal.MaterialExpressionVectorParameter, self.x, self.y), name, tip, 120)
        e.set_editor_property("default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        return e

    def texture(self, name, tex, linear, tip=""):
        e = self._p(expr(self.mat, unreal.MaterialExpressionTextureObjectParameter, self.x, self.y), name, tip, 150)
        e.set_editor_property("texture", tex)
        if linear:
            e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        return e


def to_world(mat, e, x, y, position=False):
    if position:
        tr = expr(mat, unreal.MaterialExpressionTransformPosition, x, y)
        tr.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
        tr.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    else:
        tr = expr(mat, unreal.MaterialExpressionTransform, x, y)
        tr.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
        tr.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    MEL.connect_material_expressions(e, "", tr, "")
    return tr


# ---------------------------------------------------------------------------------------------------------------------------------
# The Material Functions (02.12, the author: "split it into Material Functions — the shader must be easy to tune and to put together
# again"): a function per block of HairHarpy's shading, MF_HH_<block>, its inputs named as the material's parameters; inside, one
# Custom node with that block's piece of toon_core.glsl (the "// @section" it needs) — the same text HairHarpy draws with. M_HHToon
# reads the maps and chains the functions: a block can be unplugged, moved, or a node of one's own put between them.
# ---------------------------------------------------------------------------------------------------------------------------------
def core_sections(core):
    out, name, buf = {}, None, []
    for line in core.splitlines():
        m = re.match(r"//\s*@section\s+(\w+)", line)
        if m:
            if name:
                out[name] = "\n".join(buf)
            name, buf = m.group(1), []
        elif name:
            buf.append(line)
    if name:
        out[name] = "\n".join(buf)
    return out


V2, V3, V4, S, TX = "v2", "v3", "v4", "s", "tex"
# name, description, the core's sections, the inputs (not parameters), the parameters' packed places it reads, the outputs (first —
# the Custom node's return), the code (C. — the core's functions; P — the packed parameters)
MF_DEFS = [
    ("MF_HH_ReadMap", "A map read at the UV when its Use switch is on, else the default (the plain value of a missing map)", [],
     [("Texture", TX), ("UV", V2), ("Use", S), ("Default", V4), ("Channel", S)], [], [("RGBA", V4)],
     "float4 t = Use > 0.5 ? Texture2DSample(Texture, TextureSampler, UV) : Default;\n"
     "// (Channel: -1 — the picture as it is; 0…3 — one channel of a packed picture (R, G, B, A) given in all four)\n"
     "if (Use > 0.5 && Channel > -0.5) { float c = Channel < 0.5 ? t.r : (Channel < 1.5 ? t.g : (Channel < 2.5 ? t.b : t.a)); t = float4(c, c, c, c); }\n"
     "return t;"),
    ("MF_HH_Normals", "The Normal map (OpenGL, green up — DirectX: Flip green) bending the surface's normal; the tangent frame", [],
     [("UV", V2), ("Vertex Normal", V3), ("Vertex Tangent", V3), ("Normal Map", TX), ("Flip Green", S), ("Two Sided Sign", S)], ["11.y", "11.z", "15.z"],
     [("Normal", V3), ("Tangent", V3), ("Bitangent", V3)],
     "// (a back face — the inside of a sleeve, a dress seen from within: its normal turned toward the eye, as HairHarpy does; 02.12, UE:\n"
     "//  lit from the wrong side, the rim lit all of it white)\n"
     "float3 N = normalize(Vertex_Normal) * (Two_Sided_Sign < 0.0 ? -1.0 : 1.0); Tangent = normalize(Vertex_Tangent); Bitangent = normalize(cross(N, Tangent));\n"
     "float3 n = N;\n"
     "if (P[15].z > 0.5 && P[11].y > 0.5) { float3 t = Texture2DSample(Normal_Map, Normal_MapSampler, UV).xyz * 2.0 - 1.0; t.xy *= P[11].z;\n"
     "  n = normalize(Tangent * t.x + Bitangent * t.y * Flip_Green + N * max(t.z, 1e-3)); }\n"
     "return n;"),
    ("MF_HH_HairDirection", "The strands' direction: the Flow map where painted, else along the UV's V / U; the strand coordinates (the flow "
     "coordinates baked, the highlight shape)", ["strand"],
     [("UV", V2), ("Normal", V3), ("Tangent", V3), ("Bitangent", V3), ("View", V3), ("Flip Green", S), ("Flow Map", TX),
      ("Flow Coordinates", TX), ("Highlight Shape", TX)],
     ["3.z", "3.w", "15.w", "20.x", "20.y", "20.z", "21.x", "21.w", "24.x", "24.y", "24.z", "25.w", "26.w", "27.y", "27.w", "35.x", "35.y"],
     [("Strand", V3), ("Strand Coords", V4), ("Flow Weight", S)],
     "float3 Tt = Tangent; float3 Bb = Bitangent; float3 n = Normal; float2 uv = UV; float FlipGreen = Flip_Green;\n"
     "float3 T = float3(0,0,0); float flowW = 0.0; int axis = (int)(P[21].x + 0.5);\n"
     "float4 fc = P[27].w > 0.5 ? Texture2DSample(Flow_Coordinates, Flow_CoordinatesSampler, uv) : float4(0,0,0,0); bool fcOn = fc.b + fc.a > 0.02;\n"
     "float4 hairFl = fcOn ? float4(fc.r * max(P[3].w, 1.0), fc.g * 2.0 - 1.0, 1.0, 0.0) : C.hh_hairJit(uv, P);\n"
     "if (fcOn && P[25].w > 0.5) { float2 su = C.hh_shapeUV(hairFl, normalize(View), P);\n"
     "  float sv = Texture2DSampleGrad(Highlight_Shape, Highlight_ShapeSampler, float2(su.x, clamp(su.y, 0.002, 0.998)), float2(ddx(hairFl.x), ddx(su.y)), float2(ddy(hairFl.x), ddy(su.y))).r;\n"
     "  hairFl.w = 1.0 + sv * step(0.0, su.y) * step(su.y, 1.0); }\n"
     "if (P[20].x > 0.5) { if (fcOn && !(axis == 0 && P[15].w > 0.5 && Texture2DSample(Flow_Map, Flow_MapSampler, uv).a > 0.05)) { float2 d = fc.ba * 2.0 - 1.0;\n"
     "  T = dot(d, d) > 1e-4 ? Tt * d.x - Bb * FlipGreen * d.y : -Bb * FlipGreen; } else if (axis == 0 && P[15].w > 0.5) { float4 f = Texture2DSample(Flow_Map, Flow_MapSampler, uv); float2 d = f.xy * 2.0 - 1.0;\n"
     "  float dl = length(d); float3 Ba = -Bb * FlipGreen; T = Ba; if (dl > 1e-3) { float3 Tp = Tt * (d.x / dl) - Bb * FlipGreen * (d.y / dl);\n"
     "  float w = smoothstep(0.0, 0.85, f.a) * smoothstep(0.0, 0.5, dl); T = normalize(lerp(Ba * sign(dot(Tp, Ba) + 1e-4), Tp, w)); flowW = w; }\n"
     "  hairFl.x = lerp(hairFl.x, C.hh_flowAcross(uv, f.z, P), smoothstep(0.1, 0.5, f.a)); } else T = axis == 2 ? Tt : -Bb * FlipGreen;\n"
     "  T = T - n * dot(T, n); if (dot(T, T) > 1e-8) T = normalize(T); }\n"
     "Strand_Coords = hairFl; Flow_Weight = flowW; return T;"),
    ("MF_HH_RoundTheHead", "The normals smoothed round the head locator's ball: the shading's (Hair highlight: Round the head: shadows too) and the "
     "hair band's (Round the head)", ["round"],
     [("Normal", V3), ("World Position", V3), ("Flow Weight", S), ("Head Ball", S)], ["11.w", "18.y", "18.z", "18.w", "21.z", "22.w", "23.w"],
     [("Shade Normal", V3), ("Hair Normal", V4)],
     "Hair_Normal = C.hh_ballKeep(C.hh_hairN(normalize(Normal), World_Position, P), normalize(Normal), Head_Ball); Hair_Normal.w *= 1.0 - Flow_Weight;\n"
     "return C.hh_ballKeepN(C.hh_shadeN(normalize(Normal), World_Position, P), normalize(Normal), Head_Ball);"),
    ("MF_HH_LightPlace", "Where the light falls: the half Lambert moved by the Shadow mask; on the face — the SDF picture against the light's turn "
     "about the head", ["lightPlace"],
     [("Normal", V3), ("Light", V3), ("Shadow Mask", S), ("UV", V2), ("Face SDF", TX)],
     ["1.x", "1.z", "5.w", "16.x", "22.x", "22.y", "22.z", "22.w", "23.x", "23.y", "23.z", "24.x", "24.y", "24.z", "25.x", "25.y", "25.z"],
     [("Light Place", S)],
     "float sdfA = P[16].x > 0.5 ? Texture2DSample(Face_SDF, Face_SDFSampler, UV).r : 0.5;\n"
     "float sdfB = P[16].x > 0.5 ? Texture2DSample(Face_SDF, Face_SDFSampler, float2(1.0 - UV.x, UV.y)).r : 0.5;\n"
     "return C.hh_lightPlace(normalize(Normal), normalize(Light), Shadow_Mask, sdfA, sdfB, P);"),
    ("MF_HH_ShadeColour", "The colour in the shadow: the base darkened (hue, saturation, value) and tinted by the Tint and the Shade colour map; "
     "the Material ID zones", ["hsv", "shadeColour"],
     [("Base", V3), ("Shade Map", V4), ("ID Map", V3)],
     ["4.x", "4.y", "4.z", "5.x", "5.y", "5.z", "7.w", "16.w", "27.x", "28.x", "28.y", "28.z", "29.x", "29.y", "29.z", "30.x", "30.y", "30.z", "31.x", "31.y", "31.z"],
     [("Shade", V3)],
     "return C.hh_shadeColour(Base, Shade_Map, ID_Map, P);"),
    ("MF_HH_LightSteps", "The light cut into steps — lit, the penumbra, the shadow — and the colour by them", ["lightSteps"],
     [("Base", V3), ("Shade", V3), ("Light Place", S)], ["1.x", "1.y", "1.z", "4.w"],
     [("Colour", V3), ("Lit", S)],
     "float2 st = C.hh_lightSteps(Light_Place, P); Lit = st.x; return C.hh_stepsMix(Base, Shade, st, P);"),
    ("MF_HH_TerminatorLine", "A coloured line where the light turns into the penumbra", ["terminatorLine"],
     [("Colour", V3), ("Light Place", S)], ["1.x", "2.x", "2.y", "2.z", "2.w", "3.x", "3.y"],
     [("Colour", V3)],
     "return C.hh_terminatorLine(Colour, Light_Place, P);"),
    ("MF_HH_Highlight", "A hard highlight where the surface faces the light and the eye, through the Highlight mask (to add)", ["highlight"],
     [("Normal", V3), ("Light", V3), ("View", V3), ("Highlight Mask", S)], ["6.x", "6.y", "6.z", "6.w", "7.x", "7.y", "7.z"],
     [("Highlight", V3)],
     "return C.hh_highlight(normalize(Normal), normalize(Light), normalize(View), Highlight_Mask, P);"),
    ("MF_HH_HairHighlight", "The hair's anisotropic band across the strands (Kajiya-Kay), a second band, the strands' teeth (to add)",
     ["strand", "hairBand"],
     [("Light", V3), ("View", V3), ("Strand", V3), ("Highlight Mask", S), ("Lit", S), ("Hair Normal", V4), ("Strand Coords", V4)],
     ["3.z", "12.w", "19.x", "19.y", "19.z", "19.w", "20.x", "20.y", "20.z", "20.w", "21.y", "21.w", "22.x", "22.y", "22.z",
      "23.x", "23.y", "23.z", "24.x", "24.y", "24.z", "24.w", "26.w", "27.y", "27.z", "35.x", "35.y"],
     [("Hair Highlight", V3)],
     "return C.hh_hairBand(normalize(Light), normalize(View), Strand, Highlight_Mask, Lit, Hair_Normal, Strand_Coords, P);"),
    ("MF_HH_RimLight", "A rim on the edge seen from the camera, through the Rim mask (to add)", ["rim"],
     [("Normal", V3), ("View", V3), ("Rim Mask", S), ("Lit", S)], ["8.x", "8.y", "8.z", "8.w", "9.x", "9.y", "9.z", "9.w"],
     [("Rim", V3)],
     "return C.hh_rim(normalize(Normal), normalize(View), Rim_Mask, Lit, P);"),
    ("MF_HH_Light", "The light's strength and the ambient added everywhere", ["lightAmbient"],
     [("Colour", V3), ("Base", V3)], ["12.x", "12.y", "13.x", "13.y", "13.z"],
     [("Colour", V3)],
     "return C.hh_lightAmbient(Colour, Base, P);"),
    ("MF_HH_Emission", "What glows by itself: the Emission map times its colour (to add)", ["emission"],
     [("Emission Map", V3)], ["10.x", "10.y", "10.z", "10.w", "11.x"],
     [("Emission", V3)],
     "return C.hh_emission(Emission_Map, P);"),
    ("MF_HH_Glitter", "Sequins: flakes over the UV flashing where they mirror the light into the eye (to add)", ["glitter"],
     [("UV", V2), ("Normal", V3), ("Light", V3), ("View", V3), ("Base", V3), ("Glitter Mask", S)],
     ["12.x", "32.x", "32.y", "32.z", "32.w", "33.x", "33.y", "33.z", "33.w", "34.x", "34.y", "34.z"],
     [("Glitter", V3)],
     "return C.hh_glitter(UV, normalize(Normal), normalize(Light), normalize(View), Base, Glitter_Mask, P);"),
    ("MF_HH_OverHairPull", "The part drawn this many centimetres nearer the camera along its own line of sight: on the screen where it was, in "
     "depth in front of the fringe (World Position Offset)", [],
     [("Pull", S)], [], [("Offset", V3)], None),
]
# ---------------------------------------------------------------------------------------------------------------------------------
# The starry sky (02.12, the author: "for the blue dress and the blue skirt — a starry sky: animated, the stars slowly twinkling, their
# place depending on the side the model is looked at from; the dress by my mask, the skirt all over. Not needed in HairHarpy — Unreal
# only"): MF_HH_StarrySky — three layers of stars lying deeper and deeper behind the surface, in the model's own space, read along the
# line of sight: turning round the model the layers slide past one another as through a window; each star its own size, tint, twinkle;
# a few with a cross of rays; a faint nebula deepest. Added to the colour where its mask is (the part's own switch On).
# ---------------------------------------------------------------------------------------------------------------------------------
STAR_GROUP = "17 Starry sky"
# pin, the parameter's name, kind, default, slider, tip
STAR_PARAMS = [
    ("On", "Starry sky: On", "b", False, None, None, "The starry sky on this part (its mask: Starry sky: Mask, else all over)"),
    ("Star Colour", "Starry sky: Star colour", "c", (1.0, 0.97, 0.9), None, None, "The stars' colour"),
    ("Brightness", "Starry sky: Brightness", "f", 6.0, 0, 20, "How bright the stars are"),
    ("Cell Size", "Starry sky: Spacing, cm", "f", 1.0, 0.2, 10, "About one star in a cube of this size — smaller: more stars"),
    ("Star Size", "Starry sky: Star size", "f", 0.12, 0.01, 0.25, "A star's radius, a share of its spacing"),
    ("Depth", "Starry sky: Depth, cm", "f", 4.0, 0, 30, "How deep behind the surface the layers lie: deeper — they slide more as the view turns"),
    ("Twinkle Speed", "Starry sky: Twinkle speed", "f", 0.35, 0, 5, "Twinkles a second (each star a little its own)"),
    ("Twinkle Amount", "Starry sky: Twinkle amount", "f", 0.8, 0, 1, "0 — steady, 1 — a star dims out fully between flashes"),
    ("Colour Variation", "Starry sky: Colour variation", "f", 0.5, 0, 1, "The stars tinted bluish to golden, each its own"),
    ("Sparkles", "Starry sky: Sparkles", "f", 0.06, 0, 1, "The share of stars with a cross of rays"),
    # (02.12, the author: "the pattern must be adjustable, so I can tune it in the instance")
    ("Seed", "Starry sky: Seed", "f", 0.0, 0, 100, "Another arrangement of the stars: any number"),
    ("Amount", "Starry sky: Amount", "f", 0.35, 0, 1, "The share of places holding a star: fewer — a sparser sky"),
    ("Layers", "Starry sky: Layers", "f", 3.0, 1, 3, "How many layers of stars behind the surface (1 — flat, 3 — the deepest)"),
    ("Brightness Variation", "Starry sky: Brightness variation", "f", 0.8, 0, 1,
     "Each star its own brightness: 0 — all alike, 1 — most of them faint, as if very far, only a few bright"),
    ("Size Variation", "Starry sky: Size variation", "f", 0.65, 0, 1, "0 — every star the same size, 1 — from tiny to large"),
    ("Ray Length", "Starry sky: Ray length", "f", 4.0, 0, 10, "The rays of the stars with a cross, in their sizes"),
    ("Sky Colour", "Starry sky: Sky colour", "c", (0.02, 0.03, 0.12), None, None, "The night sky's colour under the stars"),
    ("Sky Amount", "Starry sky: Sky amount", "f", 0.0, 0, 1, "How far the cloth's own colour turns into the sky's (0 — the cloth as it is)"),
    ("Nebula Colour", "Starry sky: Nebula colour", "c", (0.35, 0.45, 1.0), None, None, "The faint clouds' colour"),
    ("Nebula Strength", "Starry sky: Nebula strength", "f", 0.3, 0, 2, "How bright the clouds behind the stars are (0 — none)"),
    ("Nebula Size", "Starry sky: Nebula size, cm", "f", 25.0, 1, 200, "How large the clouds are"),
    # (02.12, the author: "the central star on the chest is needed — twinkling, but not moving, there from any side": one star fixed to a
    #  place of the cloth — its UV — not in the layers behind it)
    ("Big Star", "Starry sky: Big star", "b", False, None, None, "One large star fixed to a place of the cloth (its UV): twinkling, it does not slide"),
    ("Big Star UV", "Starry sky: Big star place (UV)", "c", (0.276, 0.067, 0.0), None, None, "Where it is: R — U, G — V of the UV set (V down the picture)"),
    ("Big Star Size", "Starry sky: Big star size (UV)", "f", 0.012, 0.001, 0.1, "Its core's size, in the UV"),
    ("Big Star Rays", "Starry sky: Big star rays", "f", 3.5, 0, 15, "Its four rays' length, in its sizes"),
    ("Big Star Ray Width", "Starry sky: Big star ray width", "f", 0.09, 0.01, 0.5, "Its rays' thickness, in its sizes"),
    ("Big Star Brightness", "Starry sky: Big star brightness", "f", 6.0, 0, 30, "How bright it is"),
    ("Big Star Colour", "Starry sky: Big star colour", "c", (1.0, 0.98, 0.92), None, None, "Its colour"),
]
STAR_MASK = "Starry sky: Mask"
STAR_USE_MASK = "Starry sky: Use mask"
UE_ONLY = [p[1] for p in STAR_PARAMS] + [STAR_MASK, STAR_USE_MASK, "Global: Brightness"]   # (kept on a part's instance when the script runs again)

STAR_CODE = r"""
// a hash of a cell: three numbers 0…1 (Dave Hoskins' hash without sine — the same on every GPU)
struct HHStar { float3 h33(float3 p) { p = frac(p * float3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return frac((p.xxy + p.yzz) * p.zyx); } };
HHStar S;
Sky = Sky_Colour; Sky_Amount_Out = 0.0;
if (On < 0.5) return float3(0, 0, 0);
// the big star: fixed to its place on the cloth (the UV) — it twinkles, its rays grow and shrink, it never slides
float3 big = float3(0, 0, 0);
if (Big_Star > 0.5) {
  float2 d = UV - Big_Star_UV.xy; float2 pw = max(fwidth(UV), float2(1e-6, 1e-6));
  float sz = max(Big_Star_Size, 1e-4); float r = length(d);
  float pulse = 0.72 + 0.28 * sin(6.2831853 * Time * Twinkle_Speed * 0.55);
  float stretch = 0.8 + 0.2 * sin(6.2831853 * Time * Twinkle_Speed * 0.9 + 1.7);
  float core = exp(-(r * r) / (sz * sz * 0.35));
  float glow = 0.25 * exp(-r / (sz * 1.2));
  float len = sz * max(Big_Star_Rays, 0.0) * stretch;
  float thx = max(sz * Big_Star_Ray_Width, pw.y * 0.8), thy = max(sz * Big_Star_Ray_Width, pw.x * 0.8);
  float rx = len > 0.0 ? pow(saturate(1.0 - abs(d.x) / len), 2.0) * exp(-abs(d.y) / thx) : 0.0;
  float ry = len > 0.0 ? pow(saturate(1.0 - abs(d.y) / len), 2.0) * exp(-abs(d.x) / thy) : 0.0;
  big = Big_Star_Colour * ((core + glow + 0.8 * max(rx, ry)) * pulse * Big_Star_Brightness);
}
if (Mask <= 0.001) return big;
float3 V0 = normalize(View); float3 P0 = Position; float3 col = float3(0, 0, 0);
// (03.12, the author: "the stars stand in plain columns, too many, no depth": the lattice lay along the model's axes — a flat panel cut it
//  in rows. Each layer's lattice is turned its own way, only some of its cells hold a star (Amount), the star anywhere in its cell; the
//  near layer few large bright stars (the rays only there), the far one many small dim ones lying deepest — sliding most as the view turns)
float3x3 RL[3] = { float3x3(-0.00138, -0.22237, -0.97496, 0.99773, -0.06600, 0.01364, -0.06738, -0.97273, 0.22196),
                   float3x3(-0.66160, -0.48265, 0.57388, 0.11240, -0.82050, -0.56048, 0.74139, -0.30631, 0.59709),
                   float3x3(-0.98914, 0.09677, 0.11066, -0.12231, -0.95936, -0.25429, 0.08155, -0.26506, 0.96078) };
float spacingK[3] = { 1.7, 1.0, 0.65 }; float sizeK[3] = { 1.45, 0.9, 0.55 }; float brightK[3] = { 1.0, 0.7, 0.45 }; float depthK[3] = { 0.35, 1.2, 2.6 };
int nL = (int)clamp(Layers + 0.5, 1.0, 3.0);
for (int L = 0; L < nL; L++) {
  int li = 3 - nL + L;                                     // (fewer layers: the far ones dropped first)
  float cs = max(Cell_Size, 0.05) * spacingK[li];
  float3 V = mul(RL[li], V0);
  float3 q = mul(RL[li], P0 - V0 * (Depth * depthK[li])) / cs + float3(41.7, 13.1, 29.3) * floor(Seed);
  float3 c = floor(q); float3 f = q - c;
  float3 h = S.h33(c); float3 h2 = S.h33(c + 71.7);
  if (h2.z > saturate(Amount)) continue;                   // (only some cells hold a star)
  float3 ax = normalize(cross(V, abs(V.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))); float3 ay = cross(V, ax);
  float3 o = f - (0.2 + 0.6 * h);                          // (the star anywhere in its cell, clear of the walls)
  float x = dot(o, ax), y = dot(o, ay);                    // (across the line of sight: a point seen down the view)
  float d = sqrt(x * x + y * y);
  float px = max(length(fwidth(q)), 1e-4);                 // (cells a pixel spans — a star never thinner than a pixel, no flicker)
  float r = min(clamp(Star_Size, 0.005, 0.28) * sizeK[li] * lerp(1.0, 0.25 + 1.0 * h2.x * h2.x, saturate(Size_Variation)), 0.19);
  float rr = max(r, px * 0.7);
  float core = saturate(1.0 - d / rr); core = core * core * (r / rr);   // (a star smaller than a pixel spread over it, dimmed less than its area)
  float rays = 0.0;
  if (li == 0 && h2.y < Sparkles) { float arm = min(0.19, r * max(Ray_Length, 0.0)); float th = max(px * 0.6, r * 0.18);
    rays = saturate(1.0 - abs(x) / arm) * saturate(1.0 - abs(y) / th) + saturate(1.0 - abs(y) / arm) * saturate(1.0 - abs(x) / th); rays *= rays; }
  float tw = 1.0 - Twinkle_Amount * (0.5 + 0.5 * sin(6.2831853 * (Time * Twinkle_Speed * (0.6 + 0.8 * h2.x) + h.z)));
  float3 tint = lerp(float3(1, 1, 1), lerp(float3(0.62, 0.75, 1.0), float3(1.0, 0.86, 0.62), h.x), Colour_Variation);
  // (03.12, the author: "change the stars' brightness at random too — some as if very far away": most faint, a few bright)
  float bv = lerp(1.0, 0.06 + 0.94 * pow(S.h33(c + 13.9).x, 2.6), saturate(Brightness_Variation));
  col += Star_Colour * tint * ((core + rays * 0.7) * tw * brightK[li] * bv);
}
// the nebula: soft value noise deepest behind the stars
float3 nq = (P0 - V0 * (Depth * 3.5)) / max(Nebula_Size, 0.1); float n = 0.0; float amp = 0.5;
for (int k = 0; k < 3; k++) {
  float3 i0 = floor(nq); float3 t = frac(nq); t = t * t * (3.0 - 2.0 * t);
  float a = lerp(lerp(lerp(S.h33(i0).x, S.h33(i0 + float3(1, 0, 0)).x, t.x), lerp(S.h33(i0 + float3(0, 1, 0)).x, S.h33(i0 + float3(1, 1, 0)).x, t.x), t.y),
                 lerp(lerp(S.h33(i0 + float3(0, 0, 1)).x, S.h33(i0 + float3(1, 0, 1)).x, t.x), lerp(S.h33(i0 + float3(0, 1, 1)).x, S.h33(i0 + float3(1, 1, 1)).x, t.x), t.y), t.z);
  n += a * amp; amp *= 0.5; nq = nq * 2.03 + 5.1;
}
col += Nebula_Colour * (Nebula_Strength * smoothstep(0.45, 0.85, n));
Sky = Sky_Colour; Sky_Amount_Out = saturate(Sky_Amount) * saturate(Mask);
return col * Brightness * saturate(Mask) + big;
"""

MF_DEFS.append(("MF_HH_StarrySky", "The starry sky (Unreal only): stars in three layers behind the surface, read along the line of sight in the model's "
                "own space — they slide as the view turns — each twinkling slowly; a few with rays; a faint nebula (to add)", [],
                [("Position", V3), ("View", V3), ("Time", S), ("Mask", S), ("UV", V2)] + [(p[0], V3 if p[2] == "c" else S) for p in STAR_PARAMS],
                [], [("Stars", V3), ("Sky", V3), ("Sky Amount Out", S)], STAR_CODE))


FN_TYPE = {V2: "FUNCTION_INPUT_VECTOR2", V3: "FUNCTION_INPUT_VECTOR3", V4: "FUNCTION_INPUT_VECTOR4", S: "FUNCTION_INPUT_SCALAR", TX: "FUNCTION_INPUT_TEXTURE2D"}
OUT_TYPE = {V3: "CMOT_FLOAT3", V4: "CMOT_FLOAT4", S: "CMOT_FLOAT1", V2: "CMOT_FLOAT2"}


def ident(name):
    return re.sub(r"\W", "_", name)


def comp_idents(spec, comps):
    """The parameters (and map switches, head values) the packed places read: their identifiers in the layout, in order."""
    out = []
    for c in comps:
        r, ch = c.split(".")
        for t in re.findall(r"(?<![.\w])[A-Za-z_]\w*", spec.layout[int(r)]["xyzw".index(ch)]):   # (not a channel after a dot)
            if t not in out:
                out.append(t)
    return out


def ident_kind(spec, t):
    if t in HEAD:
        return V3 if t in ("headPos", "headFwd", "headRight", "headUp") else S
    if t in spec.defs and spec.defs[t]["kind"] == "c":
        return V3
    return S


def ident_pin(spec, t):
    """The function's input pin for a packed identifier: named as the material's parameter."""
    if t in HEAD:
        return HEAD[t]
    if t.startswith("has_"):
        tt = next(x for x in spec.tex if x[2] == t[4:])
        return spec.use_name(tt)
    return spec.uname(t)


def pack_code(spec, comps):
    rows = {}
    for c in comps:
        r, ch = c.split("."); rows.setdefault(int(r), set()).add("xyzw".index(ch))
    keys = set(spec.keys)
    lines = ["float4 P[36];", "for (int i = 0; i < 36; i++) P[i] = float4(0.0, 0.0, 0.0, 0.0);"]
    for r in sorted(rows):
        vals = [hlsl(spec.layout[r][k], keys) if k in rows[r] else "0.0" for k in range(4)]
        lines.append("P[%d] = float4(%s);" % (r, ", ".join(vals)))
    return "\n".join(lines)


def fexpr(mf, cls, x, y):
    return MEL.create_material_expression_in_function(mf, cls, x, y)


def make_function(path, d, spec, sections):
    name, desc, secs, ins, comps, outs, body = d
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, nm = path.rsplit("/", 1)
    mf = ATL.create_asset(nm, folder, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    mf.set_editor_property("description", desc)
    mf.set_editor_property("expose_to_library", True)
    try:
        mf.set_editor_property("library_categories_text", [unreal.Text("HairHarpy Toon")])
    except Exception:
        pass
    pins = []   # (pin name, kind, the Custom node's input name)
    for pn, k in ins:
        pins.append((pn, k, ident(pn)))
    for t in comp_idents(spec, comps):
        pn = ident_pin(spec, t)
        pins.append((pn, ident_kind(spec, t), ("p_" + t) if t in spec.keys else t))
    fin = {}
    for i, (pn, k, cn) in enumerate(pins):
        e = fexpr(mf, unreal.MaterialExpressionFunctionInput, -900, i * 90)
        e.set_editor_property("input_name", pn); e.set_editor_property("sort_priority", i)
        e.set_editor_property("input_type", getattr(unreal.FunctionInputType, FN_TYPE[k]))
        fin[pn] = e
    if body is None:   # (MF_HH_OverHairPull: the pull toward the eye)
        c = fexpr(mf, unreal.MaterialExpressionCustom, -400, 0)
        c.set_editor_property("description", "Pull toward the eye")
        c.set_editor_property("code", "float3 d = Cam - Pos; float l = length(d); return (Pull > 0.0 && l > Pull * 2.0) ? d / l * Pull : float3(0, 0, 0);")
        c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        c.set_editor_property("inputs", inputs(["Pos", "Cam", "Pull"]))
        MEL.connect_material_expressions(fexpr(mf, unreal.MaterialExpressionWorldPosition, -700, 200), "", c, "Pos")
        MEL.connect_material_expressions(fexpr(mf, unreal.MaterialExpressionCameraPositionWS, -700, 260), "", c, "Cam")
        MEL.connect_material_expressions(fin["Pull"], "", c, "Pull")
    else:
        c = fexpr(mf, unreal.MaterialExpressionCustom, -400, 0)
        c.set_editor_property("description", name[3:])
        code = ""
        if secs:
            code += "struct HHC {\n" + "\n".join(sections[s] for s in ["hsv", "round", "strand"] + [x for x in secs if x not in ("hsv", "round", "strand")]
                                                    if s in secs) + "\n};\nHHC C;\n"
        if comps:
            code += pack_code(spec, comps) + "\n"
        code += body
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, OUT_TYPE[outs[0][1]]))
        c.set_editor_property("inputs", inputs([cn for _, _, cn in pins]))
        extra = []
        for on, k in outs[1:]:
            co = unreal.CustomOutput(); co.set_editor_property("output_name", ident(on))
            co.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, OUT_TYPE[k])); extra.append(co)
        if extra:
            c.set_editor_property("additional_outputs", extra)
        for pn, k, cn in pins:
            MEL.connect_material_expressions(fin[pn], "", c, cn)
    for i, (on, k) in enumerate(outs):
        o = fexpr(mf, unreal.MaterialExpressionFunctionOutput, 0, i * 120)
        o.set_editor_property("output_name", on); o.set_editor_property("sort_priority", i)
        MEL.connect_material_expressions(c, "" if i == 0 else ident(on), o, "")
    MEL.update_material_function(mf); EAL.save_loaded_asset(mf)
    return mf, [p for p, _, _ in pins], [o for o, _ in outs]


def make_master(path, spec, white_lin, fns):
    """M_HHToon: Unlit, Opaque (an instance turns a see-through part Masked / Translucent), two-sided.
    (03.12, the author: "hard to find one's way in the material — too many wires crossing; structure the nodes, use reroutes")
    The blocks in turn, left to right, each in its own box with all it takes beside it — its own copies of the parameters it reads (a
    parameter may stand in a material many times: one name, one value in the instance), the scene's nodes, the maps it reads — and its
    Material Function. What one block hands the next runs along a named BUS above them (reroute knots, one lane a signal), dropping
    to the pins that take it. Last: RESULT (× Global: Brightness → Emissive), OPACITY, the OVER-THE-HAIR PULL."""
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    mat = ATL.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")

    def comment(text, x, y, w, h, color=None):
        try:
            c = expr(mat, unreal.MaterialExpressionComment, x, y)
            c.set_editor_property("text", text); c.set_editor_property("size_x", int(w)); c.set_editor_property("size_y", int(h))
            if color is not None:
                c.set_editor_property("comment_color", color)
            c.set_editor_property("font_size", 20)
        except Exception:
            pass

    # ---- every parameter described once: kind, default, range, group, order, tip — placed as a copy in each block that reads it
    P = {}
    prio = {}
    def add_p(key, nm, kind, dv, group, tip="", lo=None, hi=None, tex=None, linear=False):
        prio[group] = prio.get(group, -1) + 1
        P[key] = dict(name=nm, kind=kind, dv=dv, group=group, prio=prio[group], tip=tip, lo=lo, hi=hi, tex=tex, linear=linear)
    add_p("brightness", BRIGHTNESS, "s", 1.0, GLOBAL_GROUP, "The whole model's brightness: the colour times this (1 — as in HairHarpy)", 0, 2)
    for m in spec.order:
        grp = spec.group[m]
        for k in [k for k in spec.keys if spec.defs[k]["module"] == m]:
            d = spec.defs[k]
            add_p(k, spec.uname(k), {"b": "b", "c": "c"}.get(d["kind"], "s"), spec.value({}, k) if d["kind"] == "c" else (d["def"] > 0.5 if d["kind"] == "b" else d["def"]),
                  grp, d["tip"], d["lo"], d["hi"])
        for t in [t for t in spec.tex if t[3] == m]:
            sname = t[2]; srgb = sname in ("BaseColor", "ShadeColor", "Emission")
            add_p("tex_" + sname, spec.tex_name(t), "t", None, grp, spec.defs.get(spec.slot_keys[t[0]], {}).get("tip", ""), tex=white if srgb else white_lin, linear=not srgb)
            add_p("has_" + sname, spec.use_name(t), "b", False, grp, "The map is there: the shading reads it")
            if sname in PACKABLE:
                add_p("ch_" + sname, spec.tex_name(t) + " channel", "s", 0.0, grp, "Which channel of the picture holds it: 0 R, 1 G, 2 B, 3 A (the masks packed in one picture)", 0, 3)
        if m == "base":
            add_p("see", SEE_THROUGH, "b", False, grp, "The part is see-through (an Opacity map, or the base map's alpha): its instance is made Masked (dithered) "
                  "or Translucent and the opacity drawn, as HairHarpy draws it")
        if m == "normal":
            add_p("flipGreen", FLIP_GREEN, "b", False, grp, "A DirectX normal map (green pointing down); HairHarpy's are OpenGL")
        if m == "over":
            add_p("pull", PULL, "s", 0.0, grp, "The part (brows, lashes) is drawn this many centimetres nearer the camera along its own line of sight: on the "
                  "screen it stays put, in depth it comes in front of the fringe lying closer than that", 0, 10)
    if "pull" not in P:
        add_p("pull", PULL, "s", 0.0, "Over the hair", "", 0, 10)
    for pin, nm, k, dv, lo, hi, tip in STAR_PARAMS:
        add_p("star_" + pin, nm, {"b": "b", "c": "c"}.get(k, "s"), dv, STAR_GROUP, tip, lo, hi)
    add_p("tex_StarMask", STAR_MASK, "t", None, STAR_GROUP, "Where the stars are (white). None put in — all over the part", tex=white, linear=False)
    add_p("headPos", HEAD["headPos"], "c", (0, 0, 0), HEAD_GROUP, "The head's middle, in the model's own space (centimetres)")
    for k in ("headFwd", "headRight", "headUp"):
        add_p(k, HEAD[k], "c", (0, 1, 0), HEAD_GROUP, "The head's axis, in the model's own space")
    add_p("headOn", HEAD["headOn"], "b", False, HEAD_GROUP, "The head locator is set: the face shadow and the hair's band go round it")
    add_p("headSize", HEAD["headSize"], "s", 20.0, HEAD_GROUP, "How far the hair band's ball reaches, cm", 1, 100)

    def const(v, x, y):
        if isinstance(v, (int, float)):
            e = expr(mat, unreal.MaterialExpressionConstant, x, y); e.set_editor_property("r", float(v)); return e
        e = expr(mat, unreal.MaterialExpressionConstant4Vector, x, y); e.set_editor_property("constant", unreal.LinearColor(*v)); return e

    def param(key, x, y):
        """A copy of the parameter at (x, y) — the same name, group, order, default and tip as every other copy."""
        d = P[key]
        cls = {"s": unreal.MaterialExpressionScalarParameter, "b": unreal.MaterialExpressionStaticSwitchParameter,
               "c": unreal.MaterialExpressionVectorParameter, "t": unreal.MaterialExpressionTextureObjectParameter}[d["kind"]]
        e = expr(mat, cls, x, y)
        e.set_editor_property("parameter_name", d["name"]); e.set_editor_property("group", d["group"]); e.set_editor_property("sort_priority", d["prio"])
        if d["tip"]:
            try:
                e.set_editor_property("desc", d["tip"])
            except Exception:
                pass
        if d["kind"] == "s":
            e.set_editor_property("default_value", float(d["dv"]))
            if d["lo"] is not None and d["hi"] is not None and d["hi"] > d["lo"]:
                e.set_editor_property("slider_min", float(d["lo"])); e.set_editor_property("slider_max", float(d["hi"]))
        elif d["kind"] == "b":
            e.set_editor_property("default_value", bool(d["dv"]))
            MEL.connect_material_expressions(const(1.0, x - 120, y), "", e, "True"); MEL.connect_material_expressions(const(0.0, x - 120, y + 50), "", e, "False")
        elif d["kind"] == "c":
            e.set_editor_property("default_value", unreal.LinearColor(d["dv"][0], d["dv"][1], d["dv"][2], 1.0))
        else:
            e.set_editor_property("texture", d["tex"])
            if d["linear"]:
                e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        if key == "flipGreen":   # (1 or −1)
            f = expr(mat, unreal.MaterialExpressionCustom, x + 230, y); f.set_editor_property("description", "1 or -1")
            f.set_editor_property("code", "return S > 0.5 ? -1.0 : 1.0;"); f.set_editor_property("inputs", inputs(["S"]))
            MEL.connect_material_expressions(e, "", f, "S"); return f
        if key in ("headPos", "headFwd", "headRight", "headUp"):   # (the model's own space → the world, as the actor stands)
            return to_world(mat, e, x + 230, y, key == "headPos")
        return e

    # the scene's nodes, made where they are taken
    def scene(nm, x, y):
        if nm == "UV":
            return expr(mat, unreal.MaterialExpressionTextureCoordinate, x, y)
        if nm == "Vertex Normal":
            return expr(mat, unreal.MaterialExpressionVertexNormalWS, x, y)
        if nm == "Vertex Tangent":
            return expr(mat, unreal.MaterialExpressionVertexTangentWS, x, y)
        if nm == "Two Sided Sign":
            return expr(mat, unreal.MaterialExpressionTwoSidedSign, x, y)
        if nm == "Light":
            return expr(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, x, y)
        if nm == "View":
            return expr(mat, unreal.MaterialExpressionCameraVectorWS, x, y)
        if nm == "World Position":
            return expr(mat, unreal.MaterialExpressionWorldPosition, x, y)
        if nm == "Time":
            return expr(mat, unreal.MaterialExpressionTime, x, y)
        if nm == "Local Position":   # (before the skin moves it — the stars stay on the cloth)
            pp = expr(mat, unreal.MaterialExpressionPreSkinnedPosition, x - 220, y)
            vi = expr(mat, unreal.MaterialExpressionVertexInterpolator, x, y)
            if not MEL.connect_material_expressions(pp, "", vi, "VS"):
                MEL.connect_material_expressions(pp, "", vi, "")
            return vi
        if nm == "Local View":
            v = expr(mat, unreal.MaterialExpressionCameraVectorWS, x - 220, y)
            t = expr(mat, unreal.MaterialExpressionTransform, x, y)
            t.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
            t.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
            MEL.connect_material_expressions(v, "", t, "")
            return t
        raise KeyError(nm)

    def mask(src, out, chans, x, y):
        e = expr(mat, unreal.MaterialExpressionComponentMask, x, y)
        for ch in "rgba":
            e.set_editor_property(ch, ch in chans)
        MEL.connect_material_expressions(src, out, e, "")
        return e

    def fcall(fname, x, y):
        mf, pins, outs = fns[fname]
        c = expr(mat, unreal.MaterialExpressionMaterialFunctionCall, x, y)
        if not (hasattr(c, "set_material_function") and c.set_material_function(mf)):
            c.set_editor_property("material_function", mf)
        return c, pins

    def read_map(sname, default, chans, x, y, plain_use=False):
        """A map read in the block: its texture, Use and channel copies, MF_HH_ReadMap, the channels kept. Returns (node, out pin)."""
        c, _ = fcall("MF_HH_ReadMap", x, y)
        MEL.connect_material_expressions(param("tex_" + sname, x - 700, y), "", c, "Texture")
        MEL.connect_material_expressions(scene("UV", x - 300, y - 60), "", c, "UV")
        MEL.connect_material_expressions(const(1.0, x - 300, y + 40) if plain_use else param("has_" + sname, x - 420, y + 90), "", c, "Use")
        MEL.connect_material_expressions(const(default, x - 300, y + 230), "", c, "Default")
        MEL.connect_material_expressions(param("ch_" + sname, x - 420, y + 300) if ("ch_" + sname) in P else const(-1.0, x - 300, y + 300), "", c, "Channel")
        if chans == "rgba":
            return c, "RGBA"
        return mask(c, "RGBA", chans, x + 260, y), ""

    # ---- the BUSES: one lane a signal, above the blocks; a knot where it is handed in and one at each block that takes it
    lanes = {}
    def bus_feed(nm, src, out, x):
        lane = len(lanes)
        y = -260 - 70 * lane
        k = expr(mat, unreal.MaterialExpressionReroute, x, y)
        MEL.connect_material_expressions(src, out, k, "")
        try:
            k.set_editor_property("desc", nm)
        except Exception:
            pass
        lanes[nm] = [y, k]
    def bus_tap(nm, x):
        y, last = lanes[nm]
        k = expr(mat, unreal.MaterialExpressionReroute, x, y)
        MEL.connect_material_expressions(last, "", k, "")
        lanes[nm][1] = k
        return k

    # ---- the BLOCKS
    bx = [0]
    def block(title, fname, take, outs, w=1500):
        """take: pin → ("p", key) a parameter copy, ("s", name) a scene node, ("m", slot, default, chans) a map read, ("b", signal) the bus,
        ("n", node, out) a node of the block. outs: pin → the bus signal it is handed in as."""
        x0 = bx[0]; cx = x0 + w - 620
        c, pins = fcall(fname, cx, 0)
        order = [p for p, _ in pins]
        for pn, idn in pins:
            if idn and idn in P and idn not in take and pn not in take:
                take[pn] = ("p", idn)
        yy = 0
        for pn in order:
            t = take.get(pn)
            if t is None:
                continue
            kind = t[0]
            if kind == "p":
                src, out = param(t[1], cx - 560, yy), ""; yy += 120 if P[t[1]]["kind"] in "bt" else 90
            elif kind == "s":
                src, out = scene(t[1], cx - 300, yy), ""; yy += 80
            elif kind == "m":
                src, out = read_map(t[1], t[2], t[3], cx - 420, yy + 60, plain_use=("has_" + t[1]) not in P); yy += 420
            elif kind == "b":
                src, out = bus_tap(t[1], cx - 120), ""
            else:
                src, out = t[1], t[2]
            MEL.connect_material_expressions(src, out, c, pn)
        for pin, sig in outs:
            bus_feed(sig, c, pin, cx + 420)
        comment(title, x0, -200, w, max(yy, len(order) * 26 + 120) + 260)
        bx[0] += w + 160
        return c

    T = lambda *a: a
    block("NORMALS — the normal map", "MF_HH_Normals", {"UV": T("s", "UV"), "Vertex Normal": T("s", "Vertex Normal"), "Vertex Tangent": T("s", "Vertex Tangent"),
          "Normal Map": T("p", "tex_Normal"), "Flip Green": T("p", "flipGreen"), "Two Sided Sign": T("s", "Two Sided Sign")},
          [("Normal", "Normal"), ("Tangent", "Tangent"), ("Bitangent", "Bitangent")])
    block("HAIR DIRECTION — the strands' line", "MF_HH_HairDirection", {"UV": T("s", "UV"), "Normal": T("b", "Normal"), "Tangent": T("b", "Tangent"),
          "Bitangent": T("b", "Bitangent"), "View": T("s", "View"), "Flip Green": T("p", "flipGreen"), "Flow Map": T("p", "tex_Flow"),
          "Flow Coordinates": T("p", "tex_FlowCoords"), "Highlight Shape": T("p", "tex_HairShape")},
          [("Strand", "Strand"), ("Strand Coords", "Strand Coords"), ("Flow Weight", "Flow Weight")], 1700)
    block("ROUND THE HEAD — the normals round the head locator", "MF_HH_RoundTheHead", {"Normal": T("b", "Normal"), "World Position": T("s", "World Position"),
          "Flow Weight": T("b", "Flow Weight"), "Head Ball": T("m", "HeadBall", (1, 1, 1, 1), "r")}, [("Shade Normal", "Shade Normal"), ("Hair Normal", "Hair Normal")])
    take = {"Position": T("s", "Local Position"), "View": T("s", "Local View"), "Time": T("s", "Time"), "Mask": T("m", "StarMask", (1, 1, 1, 1), "r"), "UV": T("s", "UV")}
    take.update({pin: T("p", "star_" + pin) for pin, *_ in STAR_PARAMS})
    # (the star mask: no Use switch — white by default)
    sky = block("STARRY SKY (Unreal only)", "MF_HH_StarrySky", take, [("Stars", "Stars"), ("Sky", "Sky colour"), ("Sky Amount Out", "Sky amount")], 1900)
    # BASE COLOUR: the map × Tint, toward the night sky by Sky amount
    x0 = bx[0]
    bmap, bout = read_map("BaseColor", (1, 1, 1, 1), "rgba", x0 + 720, 60)
    b_rgb = mask(bmap, bout, "rgb", x0 + 1000, 60)
    b_mul = expr(mat, unreal.MaterialExpressionMultiply, x0 + 1180, 60)
    MEL.connect_material_expressions(b_rgb, "", b_mul, "A"); MEL.connect_material_expressions(param("baseTint", x0 + 900, 500), "", b_mul, "B")
    b_sky = expr(mat, unreal.MaterialExpressionLinearInterpolate, x0 + 1360, 60)
    MEL.connect_material_expressions(b_mul, "", b_sky, "A"); MEL.connect_material_expressions(bus_tap("Sky colour", x0 + 1260), "", b_sky, "B")
    MEL.connect_material_expressions(bus_tap("Sky amount", x0 + 1300), "", b_sky, "Alpha")
    bus_feed("Base", b_sky, "", x0 + 1500)
    comment("BASE COLOUR — the map × Tint (toward the night sky by Sky amount)", x0, -200, 1640, 1000); bx[0] += 1800
    block("LIGHT PLACE — where the light falls (the shadow mask, the face SDF)", "MF_HH_LightPlace", {"Normal": T("b", "Shade Normal"), "Light": T("s", "Light"),
          "Shadow Mask": T("m", "ShadowMask", (0.5, 0.5, 0.5, 0.5), "r"), "UV": T("s", "UV"), "Face SDF": T("p", "tex_FaceSDF")}, [("Light Place", "Light Place")], 1900)
    block("SHADE COLOUR — the colour in the shadow", "MF_HH_ShadeColour", {"Base": T("b", "Base"), "Shade Map": T("m", "ShadeColor", (0, 0, 0, 0), "rgba"),
          "ID Map": T("m", "ID", (0, 0, 0, 0), "rgb")}, [("Shade", "Shade")], 1900)
    block("LIGHT STEPS — lit, penumbra, shadow", "MF_HH_LightSteps", {"Base": T("b", "Base"), "Shade": T("b", "Shade"), "Light Place": T("b", "Light Place")},
          [("Colour", "Stepped colour"), ("Lit", "Lit")])
    block("TERMINATOR LINE", "MF_HH_TerminatorLine", {"Colour": T("b", "Stepped colour"), "Light Place": T("b", "Light Place")}, [("Colour", "Lined colour")])
    block("HIGHLIGHT", "MF_HH_Highlight", {"Normal": T("b", "Shade Normal"), "Light": T("s", "Light"), "View": T("s", "View"),
          "Highlight Mask": T("m", "Specular", (1, 1, 1, 1), "r")}, [("Highlight", "Highlight")], 1800)
    block("HAIR HIGHLIGHT — the band across the strands", "MF_HH_HairHighlight", {"Light": T("s", "Light"), "View": T("s", "View"), "Strand": T("b", "Strand"),
          "Highlight Mask": T("m", "Specular", (1, 1, 1, 1), "r"), "Lit": T("b", "Lit"), "Hair Normal": T("b", "Hair Normal"),
          "Strand Coords": T("b", "Strand Coords")}, [("Hair Highlight", "Hair highlight")], 1900)
    block("RIM LIGHT", "MF_HH_RimLight", {"Normal": T("b", "Shade Normal"), "View": T("s", "View"), "Rim Mask": T("m", "RimMask", (1, 1, 1, 1), "r"),
          "Lit": T("b", "Lit")}, [("Rim", "Rim")], 1800)
    # LIGHT: the highlights and the rim added to the stepped colour; the light's strength and the ambient
    x0 = bx[0]

    def add(a, b, x, y):
        e = expr(mat, unreal.MaterialExpressionAdd, x, y)
        MEL.connect_material_expressions(a, "", e, "A"); MEL.connect_material_expressions(b, "", e, "B")
        return e
    s1 = add(bus_tap("Lined colour", x0 + 100), bus_tap("Highlight", x0 + 140), x0 + 260, 40)
    s2 = add(s1, bus_tap("Hair highlight", x0 + 300), x0 + 440, 80)
    s3 = add(s2, bus_tap("Rim", x0 + 480), x0 + 620, 120)
    lc, _ = fcall("MF_HH_Light", x0 + 1000, 60)
    MEL.connect_material_expressions(s3, "", lc, "Colour"); MEL.connect_material_expressions(bus_tap("Base", x0 + 880), "", lc, "Base")
    yy = 260
    for pn, idn in fns["MF_HH_Light"][1]:
        if idn and idn in P:
            MEL.connect_material_expressions(param(idn, x0 + 440, yy), "", lc, pn); yy += 100
    bus_feed("Lit colour", lc, "Colour", x0 + 1420)
    comment("LIGHT — the highlights and the rim added; the light's strength and the ambient", x0, -200, 1640, yy + 300); bx[0] += 1800
    block("EMISSION", "MF_HH_Emission", {"Emission Map": T("m", "Emission", (0, 0, 0, 0), "rgb")}, [("Emission", "Emission")], 1800)
    block("GLITTER", "MF_HH_Glitter", {"UV": T("s", "UV"), "Normal": T("b", "Normal"), "Light": T("s", "Light"), "View": T("s", "View"), "Base": T("b", "Base"),
          "Glitter Mask": T("m", "Glitter", (1, 1, 1, 1), "r")}, [("Glitter", "Glitter")], 1900)
    # RESULT: the lit colour + emission + glitter + stars, × Global: Brightness → Emissive
    x0 = bx[0]
    r1 = add(bus_tap("Lit colour", x0 + 100), bus_tap("Emission", x0 + 140), x0 + 260, 40)
    r2 = add(r1, bus_tap("Glitter", x0 + 300), x0 + 440, 80)
    r3 = add(r2, bus_tap("Stars", x0 + 480), x0 + 620, 120)
    out = expr(mat, unreal.MaterialExpressionMultiply, x0 + 820, 120)
    MEL.connect_material_expressions(r3, "", out, "A"); MEL.connect_material_expressions(param("brightness", x0 + 560, 300), "", out, "B")
    MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    comment("RESULT — the colour × Global: Brightness → Emissive", x0, -200, 1200, 700, unreal.LinearColor(0.3, 0.8, 0.4, 1))
    # OPACITY: the Opacity map × (the base map's alpha where Map's alpha is on), see-through parts only; dithered for Masked
    oy = 700
    omap, oout = read_map("BaseColor", (1, 1, 1, 1), "rgba", x0 + 600, oy + 60)
    o_a = mask(omap, oout, "a", x0 + 860, oy + 60)
    o_fb = expr(mat, unreal.MaterialExpressionLinearInterpolate, x0 + 1040, oy + 60)
    MEL.connect_material_expressions(const(1.0, x0 + 860, oy + 160), "", o_fb, "A"); MEL.connect_material_expressions(o_a, "", o_fb, "B")
    MEL.connect_material_expressions(param("alphaFromBase", x0 + 860, oy + 240), "", o_fb, "Alpha")
    opm, opo = read_map("Opacity", (1, 1, 1, 1), "r", x0 + 600, oy + 520)
    o_al = expr(mat, unreal.MaterialExpressionMultiply, x0 + 1220, oy + 60)
    MEL.connect_material_expressions(o_fb, "", o_al, "A"); MEL.connect_material_expressions(opm, opo, o_al, "B")
    op = expr(mat, unreal.MaterialExpressionLinearInterpolate, x0 + 1400, oy + 60)
    MEL.connect_material_expressions(const(1.0, x0 + 1220, oy + 160), "", op, "A"); MEL.connect_material_expressions(o_al, "", op, "B")
    MEL.connect_material_expressions(param("see", x0 + 1160, oy + 260), "", op, "Alpha")
    MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    # (a see-through part is Masked by default, its opacity dithered — TSR / TAA smooth the dither into see-through, depth written, nothing
    #  to sort: a Translucent mesh's triangles are not sorted. Translucent — the Opacity above: Material Property Overrides on the instance)
    dith = expr(mat, unreal.MaterialExpressionCustom, x0 + 1400, oy + 300)
    dith.set_editor_property("description", "Dithered opacity")
    dith.set_editor_property("code", "float2 px = Parameters.SvPosition.xy + 5.588238 * fmod(floor(Time * 60.0), 64.0);\n"
                                     "float t = frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));\n"
                                     "return A > t * 0.98 + 0.01 ? 1.0 : 0.0;")
    dith.set_editor_property("inputs", inputs(["A", "Time"]))
    MEL.connect_material_expressions(op, "", dith, "A"); MEL.connect_material_expressions(scene("Time", x0 + 1220, oy + 380), "", dith, "Time")
    MEL.connect_material_property(dith, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    comment("OPACITY — see-through parts (Masked: dithered; Translucent: Opacity)", x0, oy - 120, 1700, 1100, unreal.LinearColor(0.3, 0.8, 0.4, 1))
    # the OVER-THE-HAIR PULL → World Position Offset
    py = 1900
    pl, _ = fcall("MF_HH_OverHairPull", x0 + 600, py)
    MEL.connect_material_expressions(param("pull", x0 + 200, py), "", pl, "Pull")
    try:
        MEL.connect_material_property(pl, "Offset", mat_prop("WORLD_POSITION_OFFSET"))
    except AttributeError:
        unreal.log_warning("HairHarpy Toon: open " + path + " and connect MF_HH_OverHairPull to World Position Offset")
    comment("OVER THE HAIR — the brows pulled toward the eye → World Position Offset", x0, py - 120, 1200, 400, unreal.LinearColor(0.3, 0.8, 0.4, 1))
    try:   # (the material's outputs beside the result)
        mat.set_editor_property("editor_x", x0 + 1800); mat.set_editor_property("editor_y", 0)
    except Exception:
        pass
    MEL.recompile_material(mat); EAL.save_loaded_asset(mat)
    return mat


def make_functions(fn_dir, core, spec):
    sections = core_sections(core)
    fns = {}
    for d in MF_DEFS:
        mf, pins, outs = make_function(fn_dir + "/" + d[0], d, spec, sections)
        idn = []
        for p in pins:
            t = next((t for t in comp_idents(spec, d[4]) if ident_pin(spec, t) == p), None)
            idn.append((p, t))
        fns[d[0]] = (mf, idn, outs)
    return fns


OUTLINE_KEYS = ["outlineOn", "outlineColor", "outlineWidth", "outlineFixed", "outlineScreen"]
SCREEN_PARAM = "ScreenOutline"   # (MPC_HHToon's one value: 1 — the parts with Outline → Lines at the joins get the screen outline, 0 — the hull)


def make_mpc(path):
    """MPC_HHToon: the screen outline's switch for the whole project — ScreenOutline 1: M_HHToon_ScreenOutline draws the line of the parts
    with Lines at the joins and their hull steps aside; 0: the hull for all (as without the post process)."""
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    try:
        mpc = ATL.create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
        sp = unreal.CollectionScalarParameter()
        sp.set_editor_property("parameter_name", SCREEN_PARAM); sp.set_editor_property("default_value", 1.0)
        mpc.set_editor_property("scalar_parameters", [sp])
        EAL.save_loaded_asset(mpc)
        return mpc
    except Exception as e:
        unreal.log_warning("HairHarpy Toon: MPC_HHToon not made (%s) — the screen outline can't be switched off by one value" % e)
        return None


def mpc_node(mat, mpc, x, y):
    """MPC_HHToon's ScreenOutline in a material (no collection: a constant 1)."""
    if mpc is not None:
        try:
            e = expr(mat, unreal.MaterialExpressionCollectionParameter, x, y)
            e.set_editor_property("collection", mpc); e.set_editor_property("parameter_name", SCREEN_PARAM)
            return e
        except Exception as ex:
            unreal.log_warning("HairHarpy Toon: the MPC_HHToon node not made (%s)" % ex)
    e = expr(mat, unreal.MaterialExpressionConstant, x, y); e.set_editor_property("r", 1.0)
    return e


def make_outline(path, spec, white_lin, mpc=None):
    """M_HHToon_Outline — the inverted hull for the slots' Overlay Material: the mesh pushed out along the outline's normal (UV2 + UV3
    of HairHarpy's FBX, else its own), back faces only, in the line's colour. Its parameters named as in M_HHToon's Outline group."""
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    mat = ATL.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    g = Graph(mat, -2000, -300)
    g.begin(spec.group.get("outline", "Outline"))
    d = spec.defs
    on = g.switch(spec.uname("outlineOn"), d["outlineOn"]["def"] > 0.5, d["outlineOn"]["tip"])
    colp = g.color(spec.uname("outlineColor"), spec.value({}, "outlineColor"), d["outlineColor"]["tip"])
    wid = g.scalar(spec.uname("outlineWidth"), d["outlineWidth"]["def"], d["outlineWidth"]["tip"], d["outlineWidth"]["lo"], d["outlineWidth"]["hi"])
    fix = g.switch(spec.uname("outlineFixed"), d["outlineFixed"]["def"] > 0.5, d["outlineFixed"]["tip"])
    t = next(t for t in spec.tex if t[2] == "OutlineWidth")
    tw = g.texture(spec.tex_name(t), white_lin, True, "")
    use = g.switch(spec.use_name(t), False, "The map is there: the width times it")
    wch = g.scalar(spec.tex_name(t) + " channel", 0.0, "Which channel of the picture holds it: 0 R, 1 G, 2 B, 3 A", 0, 3)
    pa = g.scalar("Outline: Pixel angle", 0.0012, "Fixed on the model off: the width in pixels — centimetres a pixel at 1 cm from the camera", 0.0001, 0.01)
    scr = g.switch(spec.uname("outlineScreen"), d["outlineScreen"]["def"] > 0.5, d["outlineScreen"]["tip"]) if "outlineScreen" in d else None
    g.end()
    c = expr(mat, unreal.MaterialExpressionCustom, -700, 0)
    c.set_editor_property("description", "Outline: push")
    # (02.12, "a torn outline": the hull along the shading normal split open at the hard edges — the outline's normal of the FBX (UV2 x, y;
    #  UV3 z — the model's axes made Unreal's: x, z, y), to the world; a skinned mesh's bones turn it as they turn the vertex's normal)
    c.set_editor_property("code", "float px = Width * (UseMap > 0.5 ? W : 1.0) * (On > 0.5 ? 1.0 : 0.0);\n"
                                  "float3 n = normalize(N);\n"
                                  "if (dot(O, O) > 0.25) { float3 o = normalize(O); float3 a = normalize(Pre); float c = dot(a, n);\n"
                                  "  if (c > -0.95) { float3 v = cross(a, n); o = o * c + cross(v, o) + v * dot(v, o) / (1.0 + c); }\n"
                                  "  n = normalize(o); }\n"
                                  "float dist = length(Pos - Cam);\n"
                                  "// (the hull 0.2 % of the distance behind the surface, as HairHarpy draws it: on an open mesh seen from inside — a\n"
                                  "//  sleeve — where the width map says 0 its back faces lay on the cloth and fought it triangle by triangle)\n"
                                  "return n * px * (Fixed > 0.5 ? 0.124 : dist * PixelAngle) + (Pos - Cam) * 0.002;")
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("inputs", inputs(["N", "O", "Pre", "Pos", "Cam", "W", "PixelAngle", "On", "Width", "Fixed", "UseMap"]))
    def wire(e, n, pin=""):
        MEL.connect_material_expressions(e, pin, c, n)
    wire(expr(mat, unreal.MaterialExpressionVertexNormalWS, -1300, -400), "N")
    t2 = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1600, -300); t2.set_editor_property("coordinate_index", 2)
    t3 = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1600, -220); t3.set_editor_property("coordinate_index", 3)
    ax = expr(mat, unreal.MaterialExpressionCustom, -1400, -260)
    ax.set_editor_property("description", "Outline normal: UV2 + UV3")
    ax.set_editor_property("code", "return float3(A.x, B.x, A.y);"); ax.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ax.set_editor_property("inputs", inputs(["A", "B"]))
    MEL.connect_material_expressions(t2, "", ax, "A"); MEL.connect_material_expressions(t3, "", ax, "B")
    wire(to_world(mat, ax, -1150, -260), "O")
    wire(to_world(mat, expr(mat, unreal.MaterialExpressionPreSkinnedNormal, -1400, -150), -1150, -150), "Pre")
    wire(expr(mat, unreal.MaterialExpressionWorldPosition, -1300, -80), "Pos")
    wire(expr(mat, unreal.MaterialExpressionCameraPositionWS, -1300, -20), "Cam")
    ts = expr(mat, unreal.MaterialExpressionTextureSample, -1600, 60)
    MEL.connect_material_expressions(tw, "", ts, "Tex")
    ts.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    wsel = expr(mat, unreal.MaterialExpressionCustom, -1350, 60); wsel.set_editor_property("description", "The width map's channel")
    wsel.set_editor_property("code", "return C < 0.5 ? T.r : (C < 1.5 ? T.g : (C < 2.5 ? T.b : T.a));")
    wsel.set_editor_property("inputs", inputs(["T", "C"]))
    MEL.connect_material_expressions(ts, "RGBA", wsel, "T"); MEL.connect_material_expressions(wch, "", wsel, "C")
    wire(wsel, "W")
    wire(pa, "PixelAngle"); wire(on, "On"); wire(wid, "Width"); wire(fix, "Fixed"); wire(use, "UseMap")
    try:
        MEL.connect_material_property(c, "", mat_prop("WORLD_POSITION_OFFSET"))
    except AttributeError:
        unreal.log_warning("HairHarpy Toon: open " + path + " and connect the Custom node \"Outline: push\" to World Position Offset")
    MEL.connect_material_property(colp, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    back = expr(mat, unreal.MaterialExpressionCustom, -700, 300)
    back.set_editor_property("description", "Back faces only; none where the screen outline draws the line")
    # (06.12: a part with Lines at the joins gets its line from M_HHToon_ScreenOutline while MPC_HHToon's ScreenOutline is 1)
    back.set_editor_property("code", "return S < 0.0 && !(Screen > 0.5 && On > 0.5) ? 1.0 : 0.0;"); back.set_editor_property("inputs", inputs(["S", "Screen", "On"]))
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionTwoSidedSign, -1000, 300), "", back, "S")
    MEL.connect_material_expressions(scr or g.zero, "", back, "Screen")
    MEL.connect_material_expressions(mpc_node(mat, mpc, -1000, 380), "", back, "On")
    MEL.connect_material_property(back, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat); EAL.save_loaded_asset(mat)
    return mat


SCREEN_CODE = r"""
// HairHarpy Toon's screen outline (Outline -> Lines at the joins), as HairHarpy draws it: a pixel gets the line when a pixel near it (up
// to the line's width away, 8 directions) belongs to a part nearer the camera - a jump in depth, the background, or another component
// (Custom Depth Stencil) at about the same depth - drawn only where that part is not hidden at the pixel itself (the scene's depth).
float3 scene = Scene;
if (On * (1.0 + 0.0 * (CDn + CSn + SDn)) < 0.5) return scene;
struct HHS {
  float D(float2 u) { return SceneTextureLookup(ClampSceneTextureUV(u, 13), 13, false).r; }
  float S(float2 u) { return SceneTextureLookup(ClampSceneTextureUV(u, 25), 25, false).r; }
  float Z(float2 u) { return SceneTextureLookup(ClampSceneTextureUV(u, 1), 1, false).r; }
};
HHS t;
const float2 DIRS[8] = { float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1), float2(1, 1), float2(-1, 1), float2(1, -1), float2(-1, -1) };
float2 uv = GetDefaultSceneTextureUV(Parameters, 13);
float2 px = View.BufferSizeAndInvSize.zw;
float kpx = abs(View.ViewToClip[1][1]) * View.ViewSizeAndInvSize.y * 0.5;     // (pixels a centimetre makes at 1 cm; ortho: at any depth)
bool ortho = View.ViewToClip[3][3] >= 0.999;
float sP = t.S(uv), dP = t.D(uv), zP = t.Z(uv);
bool bgP = sP < 0.5;
// (the width in pixels: Fixed on the model - 1.24 mm a "pixel" as HairHarpy; else as the hull: Pixel angle a pixel)
float wNear = Width * (Fixed > 0.5 ? 0.124 * kpx / (ortho ? 1.0 : max(min(zP, dP), 1.0)) : PixelAngle * kpx);
int R = (int)clamp(ceil(wNear * 1.25), 1.0, 24.0);
float best = 0.0;
[loop] for (int k = 0; k < 8; k++)
{
  float2 dir = DIRS[k];
  float2 uB = uv - dir * px;
  float sPdir = abs(t.S(uB) - sP) < 0.5 ? abs(dP - t.D(uB)) : 0.0;   // (P's own slope, on its far side from the edge)
  float dQ = t.D(uv + dir * px), sQ = t.S(uv + dir * px);
  [loop] for (int r = 1; r <= R; r++)
  {
    float2 uN = uv + dir * px * (r + 1);
    float dN = t.D(uN), sN = t.S(uN);
    if (sQ > 0.5)
    {
      float wQ = Width * (Fixed > 0.5 ? 0.124 * kpx / (ortho ? 1.0 : max(dQ, 1.0)) : PixelAngle * kpx);
      float cov = saturate(wQ - length(dir) * r + 0.5);
      if (cov > best)
      {
        bool hit = bgP;   // ("line" is a word of HLSL's own)
        if (!hit)
        {
          float m = ortho ? 0.01 / abs(View.ViewToClip[1][1]) : 0.01 * dQ;
          if (abs(sQ - sP) > 0.5) { float mo = m * 0.06; hit = dP - dQ > mo || (abs(dP - dQ) <= mo && sP < sQ); }
          else { float slQ = abs(sN - sQ) < 0.5 ? abs(dN - dQ) : 0.0; hit = dP - dQ > m + 1.5 * max(slQ, sPdir) * r; }
        }
        // (seen: not behind anything at the pixel, and the part itself not hidden where it is - Custom Depth draws it through walls)
        if (hit && dQ <= zP + 0.002 * dQ + 0.1 && t.Z(uv + dir * px * r) >= dQ * 0.998 - 0.1) best = cov;
      }
    }
    dQ = dN; sQ = sN;
  }
}
return lerp(scene, Color, best);
"""


def make_screen_outline(path, spec, mpc):
    """M_HHToon_ScreenOutline — the post process that draws the screen outline (Outline → Lines at the joins) round the components the
    script gave Render CustomDepth and a stencil number: the line's colour, width and Fixed on the model from the model's main material
    (MIS_<model>); on while MPC_HHToon's ScreenOutline is 1."""
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    mat = ATL.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    for loc in ("BL_SCENE_COLOR_AFTER_DOF", "BL_BEFORE_TONEMAPPING"):   # (before the tonemapper: the line's colour as the hull's emissive)
        if hasattr(unreal.BlendableLocation, loc):
            mat.set_editor_property("blendable_location", getattr(unreal.BlendableLocation, loc)); break
    g = Graph(mat, -2000, -300)
    g.begin(spec.group.get("outline", "Outline"))
    d = spec.defs
    colp = g.color(spec.uname("outlineColor"), spec.value({}, "outlineColor"), d["outlineColor"]["tip"])
    wid = g.scalar(spec.uname("outlineWidth"), d["outlineWidth"]["def"], d["outlineWidth"]["tip"], d["outlineWidth"]["lo"], d["outlineWidth"]["hi"])
    fix = g.switch(spec.uname("outlineFixed"), d["outlineFixed"]["def"] > 0.5, d["outlineFixed"]["tip"])
    pa = g.scalar("Outline: Pixel angle", 0.0012, "Fixed on the model off: the width in pixels — centimetres a pixel at 1 cm from the camera", 0.0001, 0.01)
    g.end()
    c = expr(mat, unreal.MaterialExpressionCustom, -700, 0)
    c.set_editor_property("description", "HairHarpy Toon: screen outline")
    c.set_editor_property("code", SCREEN_CODE)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("inputs", inputs(["Scene", "CDn", "CSn", "SDn", "Color", "Width", "Fixed", "PixelAngle", "On"]))
    y = -500
    for nm, sid, pin in (("Scene", "PPI_POST_PROCESS_INPUT0", "Color"), ("CDn", "PPI_CUSTOM_DEPTH", "Color"), ("CSn", "PPI_CUSTOM_STENCIL", "Color"),
                         ("SDn", "PPI_SCENE_DEPTH", "Color")):
        st = expr(mat, unreal.MaterialExpressionSceneTexture, -1100, y); y += 120
        st.set_editor_property("scene_texture_id", getattr(unreal.SceneTextureId, sid))
        if nm == "Scene":
            m3 = expr(mat, unreal.MaterialExpressionComponentMask, -900, y - 120)
            for ch, on in (("r", True), ("g", True), ("b", True), ("a", False)):
                m3.set_editor_property(ch, on)
            MEL.connect_material_expressions(st, pin, m3, ""); MEL.connect_material_expressions(m3, "", c, nm)
        else:
            m1 = expr(mat, unreal.MaterialExpressionComponentMask, -900, y - 120)
            for ch, on in (("r", True), ("g", False), ("b", False), ("a", False)):
                m1.set_editor_property(ch, on)
            MEL.connect_material_expressions(st, pin, m1, ""); MEL.connect_material_expressions(m1, "", c, nm)
    MEL.connect_material_expressions(colp, "", c, "Color"); MEL.connect_material_expressions(wid, "", c, "Width")
    MEL.connect_material_expressions(fix, "", c, "Fixed"); MEL.connect_material_expressions(pa, "", c, "PixelAngle")
    MEL.connect_material_expressions(mpc_node(mat, mpc, -1100, 200), "", c, "On")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat); EAL.save_loaded_asset(mat)
    return mat


def screen_parts(lib):
    """The parts the screen outline draws: outline on, Lines at the joins on, solid."""
    return [p for p in lib["parts"] if p["P"][18 * 4] > 0.5 and p["P"][13 * 4 + 3] > 0.5 and not p.get("transparent")]


def stencil_on():
    """The stencil numbers need Project Settings → Rendering → Custom Depth-Stencil Pass = Enabled with Stencil (r.CustomDepth=3): set
    now and written to the project's DefaultEngine.ini, as the settings window would."""
    try:
        unreal.SystemLibrary.execute_console_command(None, "r.CustomDepth 3")
    except Exception:
        pass
    try:
        ini = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_config_dir()), "DefaultEngine.ini")
        text = open(ini, encoding="utf-8-sig").read() if os.path.exists(ini) else ""
        if re.search(r"(?m)^r\.CustomDepth=3\s*$", text):
            return
        sec = "[/Script/Engine.RendererSettings]"
        if re.search(r"(?m)^r\.CustomDepth=", text):
            text = re.sub(r"(?m)^r\.CustomDepth=.*$", "r.CustomDepth=3", text)
        elif sec in text:
            text = text.replace(sec, sec + "\nr.CustomDepth=3", 1)
        else:
            text = text.rstrip("\n") + "\n\n" + sec + "\nr.CustomDepth=3\n"
        open(ini, "w", encoding="utf-8").write(text)
        unreal.log("HairHarpy Toon: Custom Depth-Stencil Pass = Enabled with Stencil (r.CustomDepth=3 in " + ini + ")")
    except Exception as e:
        unreal.log_warning("HairHarpy Toon: set Project Settings → Rendering → Custom Depth-Stencil Pass to Enabled with Stencil (%s)" % e)


def setup_screen(lib, spec, recs, comps, mat_dir, inst_dir, screen_mat, model_vals):
    """The screen outline in the level: the components of its parts draw into Custom Depth with a number each (stencil), the post
    process volume "HHToon_ScreenOutline" (unbound) wears MIS_<model> — the model's line colour and width."""
    parts = screen_parts(lib)
    if not parts or screen_mat is None:
        return 0
    stencil_on()
    want = [recs[(norm(p["object"]), p["set"])] for p in parts if (norm(p["object"]), p["set"]) in recs]
    n, num = 0, 0
    for a, comp, m in comps:
        who = [norm(a.get_actor_label()), norm(m.get_name())]
        if not any(any(r is w for w in want) for r in (find(recs, who, s) for s in slot_names(m)) if r):
            continue
        num = num % 255 + 1
        comp.set_editor_property("render_custom_depth", True)
        comp.set_editor_property("custom_depth_stencil_value", num)
        n += 1
    model = safe(OPTS.get("model") or lib.get("project") or "Model")
    mi = new_instance(inst_dir + "/MIS_" + model, screen_mat)
    set_diff(mi, spec, [k for k in ("outlineColor", "outlineWidth", "outlineFixed") if k in spec.defs], model_vals, {k: spec.value({}, k) for k in spec.keys})
    MEL.update_material_instance(mi); EAL.save_loaded_asset(mi)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    vol = next((x for x in eas.get_all_level_actors() if x and x.get_actor_label() == "HHToon_ScreenOutline"), None)
    if vol is None:
        vol = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0)); vol.set_actor_label("HHToon_ScreenOutline")
    vol.set_editor_property("unbound", True)
    s = vol.get_editor_property("settings"); wb = s.get_editor_property("weighted_blendables")
    arr = [b for b in list(wb.get_editor_property("array")) if not (b.get_editor_property("object") and b.get_editor_property("object").get_name().startswith("MIS_"))]
    b = unreal.WeightedBlendable(); b.set_editor_property("weight", 1.0); b.set_editor_property("object", mi); arr.append(b)
    wb.set_editor_property("array", arr); s.set_editor_property("weighted_blendables", wb); vol.set_editor_property("settings", s)
    return n


# ---------------------------------------------------------------------------------------------------------------------------------
# The instances, as the author's own projects keep them (M_MainShader0626 → MI_MainShader0626 → MI_Body…): the material → the model's
# master instance (MI_<model>: Brightness, the head locator — the whole model) → one per HairHarpy material (MI_<model>_Default…) →
# one per HairHarpy instance (MI_Body…). Each sets only what differs from its parent, so a value turned higher up reaches every part
# that does not set it itself.
# ---------------------------------------------------------------------------------------------------------------------------------
def same(a, b):
    if isinstance(a, tuple) or isinstance(b, tuple):
        return isinstance(a, tuple) and isinstance(b, tuple) and all(abs(x - y) < 1e-5 for x, y in zip(a, b))
    if isinstance(a, bool) or isinstance(b, bool):
        return bool(a) == bool(b)
    return abs(float(a) - float(b)) < 1e-6


def keep_ue_only(path):
    """What an instance made before carries of the Unreal-only parameters (UE_ONLY: the starry sky, Global: Brightness) — set by hand
    in Unreal, not from HairHarpy: put back on the instance made anew."""
    if not EAL.does_asset_exist(path):
        return []
    mi = unreal.load_asset(path); out = []
    for prop, kind in (("scalar_parameter_values", "s"), ("vector_parameter_values", "c"), ("texture_parameter_values", "t")):
        try:
            for v in mi.get_editor_property(prop):
                nm = str(v.parameter_info.name)
                if nm in UE_ONLY:
                    out.append((kind, nm, v.parameter_value))
        except Exception:
            pass
    for nm in UE_ONLY:
        try:
            if MEL.get_material_instance_static_switch_parameter_value(mi, nm):
                out.append(("b", nm, True))
        except Exception:
            pass
    return out


def restore_ue_only(mi, kept):
    for kind, nm, v in kept:
        try:
            if kind == "s":
                MEL.set_material_instance_scalar_parameter_value(mi, nm, float(v))
            elif kind == "c":
                MEL.set_material_instance_vector_parameter_value(mi, nm, v)
            elif kind == "t":
                if nm == STAR_MASK and v:
                    # (the mask's own settings made what M_HHToon samples it as — an ordinary colour texture: 03.12, "Mask samples … as
                    #  Color" / "as Linear Color" — its sRGB switched by hand to the other side; for a black-and-white mask they change nothing)
                    try:
                        if not v.get_editor_property("srgb") or v.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_DEFAULT:
                            v.set_editor_property("srgb", True)
                            v.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
                            EAL.save_loaded_asset(v)
                            unreal.log("HairHarpy Toon: " + v.get_name() + " made an ordinary sRGB texture, as Starry sky: Mask samples it")
                    except Exception:
                        pass
                MEL.set_material_instance_texture_parameter_value(mi, nm, v)
            else:
                MEL.set_material_instance_static_switch_parameter_value(mi, nm, bool(v))
        except Exception:
            pass


def new_instance(path, parent):
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    mi = ATL.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    return mi


def set_param(mi, kind, name, v):
    if kind == "b":
        MEL.set_material_instance_static_switch_parameter_value(mi, name, bool(v))
    elif kind == "c":
        MEL.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(v[0], v[1], v[2], 1.0))
    else:
        MEL.set_material_instance_scalar_parameter_value(mi, name, float(v))


def set_diff(mi, spec, keys, values, parent_values):
    n = 0
    for k in keys:
        if not same(values[k], parent_values[k]):
            set_param(mi, spec.defs[k]["kind"], spec.uname(k), values[k]); n += 1
    return n


def ue_axes(v):
    """HairHarpy's axes (Y up) → Unreal's as its FBX import turns the model (x, z, y)."""
    return (v[0], v[2], v[1])


def set_head(mi, lib):
    """The head locator (the model's own axes, Unreal's way round) and Brightness — on the instance at the top of the chain."""
    MEL.set_material_instance_scalar_parameter_value(mi, BRIGHTNESS, 1.0)
    H = lib.get("headAxes") or {}
    if H:
        p = ue_axes(H["pos"]); MEL.set_material_instance_vector_parameter_value(mi, HEAD["headPos"], unreal.LinearColor(p[0], p[1], p[2], 1))
        for k, j in (("headFwd", "fwd"), ("headRight", "right"), ("headUp", "up")):
            v = ue_axes(H[j]); MEL.set_material_instance_vector_parameter_value(mi, HEAD[k], unreal.LinearColor(v[0], v[1], v[2], 0))
        MEL.set_material_instance_static_switch_parameter_value(mi, HEAD["headOn"], bool(H["on"]))
        MEL.set_material_instance_scalar_parameter_value(mi, HEAD["headSize"], float(H["size"]))


def build_instances(lib, spec, inst_dir, master, outline, textures):
    model = safe(OPTS.get("model") or lib.get("project") or "Model")
    hier = OPTS.get("hierarchy", "full")   # (full: material → model → HairHarpy materials → parts; master: material → model → parts; flat: material → parts)
    mats = {m["id"]: m for m in lib["materials"]}
    insts = {i["name"]: i for i in lib["instances"]}
    use = {}
    for p in lib["parts"]:
        mid = insts.get(p.get("instance"), {}).get("material")
        use[mid] = use.get(mid, 0) + 1
    top = max(use, key=lambda k: use[k]) if use else lib["materials"][0]["id"]
    defaults = {k: spec.value({}, k) for k in spec.keys}
    vals_of = lambda params: {k: spec.value(params, k) for k in spec.keys}
    model_vals = vals_of(mats[top]["params"])
    any_outline = OPTS.get("outline", True) and any(p["P"][18 * 4] > 0.5 for p in lib["parts"])
    okeys = [k for k in OUTLINE_KEYS if k in spec.defs]
    mm = mo = None
    if hier != "flat":
        # the model's master instance: everything the model's main material sets, Brightness, the head locator
        kept_mm = keep_ue_only(inst_dir + "/MI_" + model)
        mm = new_instance(inst_dir + "/MI_" + model, master)
        set_diff(mm, spec, spec.keys, model_vals, defaults)
        set_head(mm, lib)
        restore_ue_only(mm, kept_mm)
        MEL.update_material_instance(mm); EAL.save_loaded_asset(mm)
        if any_outline:
            mo = new_instance(inst_dir + "/MIO_" + model, outline)
            set_diff(mo, spec, okeys, model_vals, defaults); MEL.update_material_instance(mo); EAL.save_loaded_asset(mo)
    else:
        model_vals = defaults   # (no master instance: each part sets all it differs in from M_HHToon)
    # one per HairHarpy material (the full chain only)
    lvl, lvlo, mvals = {}, {}, {}
    for mid, m in mats.items():
        if mid not in use or hier != "full":
            continue
        mname = safe(m["name"][2:] if m["name"].startswith("M_") else m["name"])
        v = vals_of(m["params"]); mvals[mid] = v
        mi = new_instance(inst_dir + "/MI_" + model + "_" + mname, mm)
        set_diff(mi, spec, spec.keys, v, model_vals); MEL.update_material_instance(mi); EAL.save_loaded_asset(mi); lvl[mid] = mi
        if mo:
            o = new_instance(inst_dir + "/MIO_" + model + "_" + mname, mo)
            set_diff(o, spec, okeys, v, model_vals); MEL.update_material_instance(o); EAL.save_loaded_asset(o); lvlo[mid] = o
    # one per HairHarpy instance (its maps; see-through or not)
    made, recs, names = {}, {}, {}
    all_keys = {(p.get("instance") or p["set"], p.get("maps") or p["set"], bool(p.get("transparent"))) for p in lib["parts"]}
    tex_of = {t[2]: t for t in spec.tex}
    for part in lib["parts"]:
        inst = insts.get(part.get("instance"), {})
        mid = inst.get("material", top)
        key = (part.get("instance") or part["set"], part.get("maps") or part["set"], bool(part.get("transparent")))
        rec = made.get(key)
        if rec is None:
            both = any((k[0], k[1]) == (key[0], key[1]) and k[2] != key[2] for k in all_keys)   # (a solid and a see-through variant: told apart)
            tag = inst_name(part) + ("_Translucent" if key[2] and both else "")
            if names.get(tag, key) != key:
                tag = tag + "_" + safe(key[1])
            names[tag] = key
            v = vals_of(inst.get("params", {}))
            kept = keep_ue_only(inst_dir + "/MI_" + tag)
            mi = new_instance(inst_dir + "/MI_" + tag, lvl.get(mid, mm or master))
            set_diff(mi, spec, spec.keys, v, mvals.get(mid, model_vals))
            if mm is None:
                set_head(mi, lib)
            maps = lib["sets"].get(key[1], {}).get("maps", {})
            files = dict(maps)
            if part.get("sdf"):
                files["FaceSDF"] = part["sdf"]
            for sname, rel in files.items():
                t = tex_of.get(sname)
                if t and rel in textures:
                    MEL.set_material_instance_texture_parameter_value(mi, spec.tex_name(t), textures[rel])
                    MEL.set_material_instance_static_switch_parameter_value(mi, spec.use_name(t), True)
            chans = lib["sets"].get(key[1], {}).get("channels", {})   # (packed masks: which channel holds which)
            for sname, ch in chans.items():
                t = tex_of.get(sname)
                if t:
                    MEL.set_material_instance_scalar_parameter_value(mi, spec.tex_name(t) + " channel", float(ch))
            if key[2]:   # (see-through: the base map's alpha, the instance Translucent)
                MEL.set_material_instance_static_switch_parameter_value(mi, SEE_THROUGH, True)
                bp = mi.get_editor_property("base_property_overrides")
                bp.set_editor_property("override_blend_mode", True); bp.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)   # (dithered — see M_HHToon)
                mi.set_editor_property("base_property_overrides", bp)
            if part.get("role") == "over":
                MEL.set_material_instance_scalar_parameter_value(mi, PULL, float(OPTS.get("overPull", OVER_PULL_CM)))
            restore_ue_only(mi, kept)
            MEL.update_material_instance(mi); EAL.save_loaded_asset(mi)
            rec = {"mi": mi, "role": part.get("role", ""), "maps": key[1]}
            if any_outline and part["P"][18 * 4] > 0.5 and not key[2]:   # (no outline round a see-through part — as in HairHarpy)
                o = new_instance(inst_dir + "/MIO_" + tag, lvlo.get(mid, mo or outline))
                set_diff(o, spec, okeys, v, mvals.get(mid, model_vals))
                t = tex_of.get("OutlineWidth"); rel = maps.get("OutlineWidth")
                if t and rel in textures:
                    MEL.set_material_instance_texture_parameter_value(o, spec.tex_name(t), textures[rel])
                    MEL.set_material_instance_static_switch_parameter_value(o, spec.use_name(t), True)
                    if "OutlineWidth" in chans:
                        MEL.set_material_instance_scalar_parameter_value(o, spec.tex_name(t) + " channel", float(chans["OutlineWidth"]))
                MEL.update_material_instance(o); EAL.save_loaded_asset(o); rec["outline"] = o
            made[key] = rec
        recs[(norm(part["object"]), part["set"])] = rec
    return made, recs


def mesh_of(comp):
    for prop in ("static_mesh", "skeletal_mesh_asset", "skeletal_mesh"):
        try:
            m = comp.get_editor_property(prop)
            if m:
                return m
        except Exception:
            pass
    return None


def slot_names(mesh):
    if isinstance(mesh, unreal.StaticMesh):
        return [str(m.material_slot_name) for m in mesh.static_materials]
    if isinstance(mesh, unreal.SkeletalMesh):
        return [str(m.material_slot_name) for m in mesh.materials]
    return []


def gather(lib, eas):
    """What gets the materials: the meshes selected in the Content Browser, the meshes of the selected actors — else every actor's mesh
    in the level; only meshes with a slot named as an exported UV set. Returns (meshes, [(actor, component, mesh)])."""
    sets = {p["set"] for p in lib["parts"]}
    picked = globals().get("HH_TARGETS")
    if picked is None:
        picked = [a for a in unreal.EditorUtilityLibrary.get_selected_assets() if isinstance(a, (unreal.StaticMesh, unreal.SkeletalMesh))]
    actors = list(eas.get_selected_level_actors())
    if not picked and not actors:
        actors = list(eas.get_all_level_actors())
    comps = []
    for a in actors:
        if not a or a.get_actor_label().endswith(OVER_SUFFIX):
            continue
        for c in a.get_components_by_class(unreal.MeshComponent):
            m = mesh_of(c)
            if m and sets & set(slot_names(m)):
                comps.append((a, c, m))
    meshes = []
    for m in list(picked) + [m for _, _, m in comps]:
        if m and m not in meshes and sets & set(slot_names(m)):
            meshes.append(m)
    if picked:   # (meshes picked in the Content Browser: the level's actors wearing them follow — the over copies, the stencil)
        for a in eas.get_all_level_actors():
            if not a or a.get_actor_label().endswith(OVER_SUFFIX) or a in [x for x, _, _ in comps]:
                continue
            for c in a.get_components_by_class(unreal.MeshComponent):
                if mesh_of(c) in meshes:
                    comps.append((a, c, mesh_of(c)))
    return meshes, comps


def folder_of(meshes, lib):
    if OPTS.get("folder"):   # (the export window's folder in Unreal)
        f = "/" + str(OPTS["folder"]).strip().strip("/")
        return f if f.startswith("/Game") else "/Game" + f
    return folder_of_meshes(meshes, lib)


def folder_of_meshes(meshes, lib):
    """Beside the model: the folder its meshes are in (the deepest one they share); none picked — /Game/HairHarpyToon/<project>."""
    dirs = [m.get_path_name().split(".")[0].rsplit("/", 1)[0] for m in meshes]
    if not dirs:
        return "/Game/HairHarpyToon/" + safe(lib.get("project") or "Project")
    base = posixpath.commonpath(dirs)
    return base if base.startswith("/Game") else dirs[0]


def find(recs, who, slot):
    """The part a mesh's slot wears: its object's own (by the mesh's / actor's name), else the UV set's owner (the instance whose maps
    the set's name holds), else the first part in that set."""
    for w in who:
        r = recs.get((w, slot))
        if r:
            return r
    cands = [r for (o, s), r in recs.items() if s == slot]
    own = [r for r in cands if r["maps"] == slot]
    return (own or cands or [None])[0]


def nanite_off(mesh):
    if not OPTS.get("naniteOff", True):
        return
    """A character without Nanite (02.12, the author: "Nanite is better off on characters"): the outline's push and the brows' pull are
    World Position Offset, and the sleeves' inner side came out light on a Nanite mesh."""
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if not ns.get_editor_property("enabled"):
            return
        ns.set_editor_property("enabled", False)
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if hasattr(sub, "set_nanite_settings"):
            sub.set_nanite_settings(mesh, ns, True)
        else:
            mesh.set_editor_property("nanite_settings", ns)
        unreal.log("HairHarpy Toon: Nanite turned off on " + mesh.get_name())
    except Exception as e:
        unreal.log_warning("HairHarpy Toon: Nanite could not be turned off on %s (%s)" % (mesh.get_name(), e))


def assign_asset(mesh, recs):
    """The mesh asset's own slots get the instances (the model wears them wherever it is placed) and the outline: a static mesh's slot
    has an overlay of its own (UE 5.7 — each part its own line's width), a skeletal mesh one for the whole mesh. Returns (slots set,
    the outline for the components when the asset could not take it)."""
    who = [norm(mesh.get_name())]
    names = slot_names(mesh)
    n, outline, on_asset = 0, None, True
    if isinstance(mesh, unreal.StaticMesh):
        mats = list(mesh.static_materials)
        for i, s in enumerate(names):
            r = find(recs, who, s)
            if not r:
                continue
            m = mats[i]; m.set_editor_property("material_interface", r["mi"]); n += 1
            outline = outline or r.get("outline")
            try:
                m.set_editor_property("overlay_material_interface", r.get("outline"))
            except Exception:
                on_asset = False
            mats[i] = m
        mesh.set_editor_property("static_materials", mats)
        nanite_off(mesh)
    else:
        mats = list(mesh.materials)
        for i, s in enumerate(names):
            r = find(recs, who, s)
            if r:
                m = mats[i]; m.set_editor_property("material_interface", r["mi"]); mats[i] = m; n += 1; outline = outline or r.get("outline")
        mesh.set_editor_property("materials", mats)
        try:
            mesh.set_editor_property("overlay_material", outline)
        except Exception:
            on_asset = False
    EAL.save_loaded_asset(mesh)
    return n, (None if on_asset else outline)


def apply(lib, recs, meshes, comps):
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in list(eas.get_all_level_actors()):     # (the over-the-hair copies of the scripts before 02.12: no longer needed)
        if a and a.get_actor_label().endswith(OVER_SUFFIX):
            eas.destroy_actor(a)
    n, overlay = 0, {}
    for m in meshes:
        k, left = assign_asset(m, recs)
        n += k; overlay[m.get_path_name()] = left
    for a, comp, m in comps:
        # (the component wears its mesh's materials: an override of an earlier run taken off)
        try:
            comp.set_editor_property("override_materials", [])
        except Exception:
            who = [norm(a.get_actor_label()), norm(m.get_name())]
            for i, slot in enumerate(comp.get_material_slot_names()):
                r = find(recs, who, str(slot))
                if r:
                    comp.set_material(i, r["mi"])
        if hasattr(comp, "set_overlay_material"):
            comp.set_overlay_material(overlay.get(m.get_path_name()))   # (None: the mesh's own slots carry the outline)
    return n


def inst_name(part):
    nm = part.get("instance") or part["set"]
    return safe(nm[3:] if nm.startswith("MI_") else nm)


def main():
    lib = load_json()
    OPTS.clear(); OPTS.update((lib.get("options") or {}).get("unreal") or {})
    if "layout" not in lib:
        raise RuntimeError("hh_toon.json is from HairHarpy before 02.12 (no parameter layout): export the shader again")
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    meshes, comps = gather(lib, eas)
    base = folder_of(meshes, lib)
    tex_dir, mat_dir, inst_dir = base + "/Textures", base + "/Materials", base + "/Materials/Instances"
    textures = import_textures(lib, tex_dir)
    spec = Spec(lib)
    white_lin = white_linear(tex_dir)
    # (kept only when made by this version — its functions beside it; an M_HHToon of the scripts before (one node, P00…P35) is made anew)
    keep = (not (REBUILD_MATERIALS or OPTS.get("rebuild")) and EAL.does_asset_exist(mat_dir + "/M_HHToon") and EAL.does_asset_exist(mat_dir + "/M_HHToon_Outline")
            and all(EAL.does_asset_exist(mat_dir + "/Functions/" + d[0]) for d in MF_DEFS))
    if keep and EAL.get_metadata_tag(unreal.load_asset(mat_dir + "/M_HHToon"), "HHToonVersion") != MATERIALS_VERSION:
        keep = False
        unreal.log_warning("HairHarpy Toon: M_HHToon and its functions are from another version of this script — made anew (your nodes in them are gone)")
    if keep:   # (the materials as they are — edited by hand maybe: the instances made under them)
        master = unreal.load_asset(mat_dir + "/M_HHToon"); outline = unreal.load_asset(mat_dir + "/M_HHToon_Outline")
        if EAL.get_metadata_tag(outline, "HHToonVersion") != OUTLINE_VERSION:
            outline = make_outline(mat_dir + "/M_HHToon_Outline", spec, white_lin, make_mpc(mat_dir + "/MPC_HHToon"))
            EAL.set_metadata_tag(outline, "HHToonVersion", OUTLINE_VERSION); EAL.save_loaded_asset(outline)
            unreal.log("HairHarpy Toon: M_HHToon_Outline made anew (the screen outline's switch)")
        screen_mat = unreal.load_asset(mat_dir + "/M_HHToon_ScreenOutline") if EAL.does_asset_exist(mat_dir + "/M_HHToon_ScreenOutline") else None
        if screen_mat is None and screen_parts(lib):
            screen_mat = make_screen_outline(mat_dir + "/M_HHToon_ScreenOutline", spec, make_mpc(mat_dir + "/MPC_HHToon"))
        unreal.log("HairHarpy Toon: M_HHToon and its functions kept as they are (REBUILD_MATERIALS = False)")
    else:
        fns = make_functions(mat_dir + "/Functions", core_text(lib), spec)
        master = make_master(mat_dir + "/M_HHToon", spec, white_lin, fns)
        mpc = make_mpc(mat_dir + "/MPC_HHToon")
        outline = make_outline(mat_dir + "/M_HHToon_Outline", spec, white_lin, mpc)
        screen_mat = make_screen_outline(mat_dir + "/M_HHToon_ScreenOutline", spec, mpc)
        EAL.set_metadata_tag(master, "HHToonVersion", MATERIALS_VERSION); EAL.save_loaded_asset(master)
        EAL.set_metadata_tag(outline, "HHToonVersion", OUTLINE_VERSION); EAL.save_loaded_asset(outline)
    for old in ("/M_HHToon_Translucent", "/M_HHToon_OverHair", "/M_HHToon_Hidden"):   # (the masters of the scripts before 02.12)
        if EAL.does_asset_exist(mat_dir + old):
            EAL.delete_asset(mat_dir + old)
    made, recs = build_instances(lib, spec, inst_dir, master, outline, textures)
    n = apply(lib, recs, meshes, comps)
    ns = 0
    if OPTS.get("outline", True):
        insts = {i["name"]: i for i in lib["instances"]}; mats = {m["id"]: m for m in lib["materials"]}
        use = {}
        for p in lib["parts"]:
            mid = insts.get(p.get("instance"), {}).get("material"); use[mid] = use.get(mid, 0) + 1
        top = max(use, key=lambda k: use[k]) if use and max(use, key=lambda k: use[k]) in mats else lib["materials"][0]["id"]
        ns = setup_screen(lib, spec, recs, comps, mat_dir, inst_dir, screen_mat, {k: spec.value(mats[top]["params"], k) for k in spec.keys})
        if ns:
            unreal.log("HairHarpy Toon: screen outline (Lines at the joins) on %d component(s) — post process volume HHToon_ScreenOutline, "
                       "MPC_HHToon → ScreenOutline 0 gives them the hull instead" % ns)
    unreal.log("HairHarpy Toon: %d part instance(s), hierarchy %s (model MI_%s) in %s, %d slot(s) of %d mesh(es) assigned"
               % (len(made), OPTS.get("hierarchy", "full"), safe(OPTS.get("model") or lib.get("project") or "Model"), inst_dir, n, len(meshes)))
    if not meshes:
        unreal.log_warning("HairHarpy Toon: no mesh with a slot named as a UV set of hh_toon.json — select the model's meshes in the Content Browser "
                           "(or its actors) and run the script again; slots: " + ", ".join(sorted({p['set'] for p in lib['parts']})))


main()
