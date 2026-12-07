// HairHarpy Toon for Unity (URP 14+) — the same shader as HairHarpy's shader mode: hh_toon_core.hlsl (toon_core.glsl, unchanged),
// the parameters packed as HairHarpy packs them (_P00…_P35), the maps of the UV set. Made by Editor/HHToonImporter.cs from hh_toon.json.
// Roles: Over the hair — writes stencil 1 (queue 2000) and gets a second material (queue 3100, no depth test, drawn where the stencil is 3:
// the part seen and hair in front of it); hair — sets the stencil's bit 2 (queue 2002); the rest — writes 0 (queue 2001).
Shader "HairHarpy/Toon"
{
  Properties
  {
    _BaseColorTex ("Base colour", 2D) = "white" {}
    _ShadeTex ("Shade colour", 2D) = "black" {}
    _ShadowMaskTex ("Shadow mask", 2D) = "gray" {}
    _SpecularTex ("Highlight mask", 2D) = "white" {}
    _RimTex ("Rim mask", 2D) = "white" {}
    _EmissionTex ("Emission", 2D) = "black" {}
    _NormalTex ("Normal (OpenGL, linear)", 2D) = "bump" {}
    _FlowTex ("Flow", 2D) = "gray" {}
    _SdfTex ("Face SDF", 2D) = "gray" {}
    _OutlineTex ("Outline width", 2D) = "white" {}
    _OverHairTex ("Over hair", 2D) = "white" {}
    _IdTex ("Material ID", 2D) = "black" {}
    _FlowUVTex ("Flow coordinates (uncompressed)", 2D) = "black" {}
    _HairShapeTex ("Highlight shape", 2D) = "black" {}
    _GlitterTex ("Glitter mask", 2D) = "white" {}
    _HeadBallTex ("Head ball mask", 2D) = "white" {}
    _P00 ("P00", Vector) = (1,1,1,0) _P01 ("P01", Vector) = (0.55,0.35,0.015,0) _P02 ("P02", Vector) = (0,0,0,0) _P03 ("P03", Vector) = (0,0,0,0)
    _P04 ("P04", Vector) = (0,0,0,0) _P05 ("P05", Vector) = (0,1,1,0.5) _P06 ("P06", Vector) = (0,0,0,0) _P07 ("P07", Vector) = (0,0,0,0)
    _P08 ("P08", Vector) = (0,0,0,0) _P09 ("P09", Vector) = (0,0,0,0) _P10 ("P10", Vector) = (0,0,0,0) _P11 ("P11", Vector) = (0,0,0,0)
    _P12 ("P12", Vector) = (1,0,0,0) _P13 ("P13", Vector) = (0,0,0,0) _P14 ("P14", Vector) = (0,0,0,0) _P15 ("P15", Vector) = (0,0,0,0)
    _P16 ("P16", Vector) = (0,0,0,0) _P17 ("P17", Vector) = (0,0,0,1.5) _P18 ("P18", Vector) = (0,0,0,0) _P19 ("P19", Vector) = (0,0,0,0)
    _P20 ("P20", Vector) = (0,0,0,0) _P21 ("P21", Vector) = (0,0,0,0) _P22 ("P22", Vector) = (0,0,1,0) _P23 ("P23", Vector) = (1,0,0,0)
    _P24 ("P24", Vector) = (0,1,0,0) _P25 ("P25", Vector) = (0,0,0,0) _P26 ("P26", Vector) = (1,0.15,0.55,0) _P27 ("P27", Vector) = (0,0,0,0)
    _P28 ("P28", Vector) = (1,1,1,0) _P29 ("P29", Vector) = (1,1,1,0) _P30 ("P30", Vector) = (1,1,1,0) _P31 ("P31", Vector) = (1,1,1,0)
    _P32 ("P32", Vector) = (1,1,1,0) _P33 ("P33", Vector) = (500,0.45,0.5,0.6) _P34 ("P34", Vector) = (0.7,0,0.25,0) _P35 ("P35", Vector) = (0,0,0,0)
    [HideInInspector] _OverPass ("Over pass", Float) = 0
    [HideInInspector] _HHObjectId ("Object number (the screen outline)", Float) = 1
    [HideInInspector] _UseAlpha ("Use the map's alpha (see-through sets)", Float) = 0
    [HideInInspector] _StencilRef ("Stencil ref", Float) = 0
    [HideInInspector] _StencilComp ("Stencil comp", Float) = 8
    [HideInInspector] _StencilPass ("Stencil pass", Float) = 2
    [HideInInspector] _StencilWrite ("Stencil write mask", Float) = 255
    [HideInInspector] _StencilRead ("Stencil read mask", Float) = 255
    [HideInInspector] _ZTest ("ZTest", Float) = 4
    [HideInInspector] _ZWrite ("ZWrite", Float) = 1
    [HideInInspector] _SrcBlend ("Src", Float) = 1
    [HideInInspector] _DstBlend ("Dst", Float) = 0
  }

  HLSLINCLUDE
  #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
  #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Lighting.hlsl"
  TEXTURE2D(_BaseColorTex); TEXTURE2D(_ShadeTex); TEXTURE2D(_ShadowMaskTex); TEXTURE2D(_SpecularTex); TEXTURE2D(_RimTex); TEXTURE2D(_EmissionTex);
  TEXTURE2D(_NormalTex); TEXTURE2D(_FlowTex); TEXTURE2D(_SdfTex); TEXTURE2D(_OutlineTex); TEXTURE2D(_OverHairTex); TEXTURE2D(_IdTex);
  TEXTURE2D(_FlowUVTex); TEXTURE2D(_HairShapeTex); TEXTURE2D(_GlitterTex); TEXTURE2D(_HeadBallTex);
  SAMPLER(sampler_linear_repeat);
  CBUFFER_START(UnityPerMaterial)
    float4 _P00,_P01,_P02,_P03,_P04,_P05,_P06,_P07,_P08,_P09,_P10,_P11,_P12,_P13,_P14,_P15,_P16,_P17,_P18,_P19,_P20,_P21,_P22,_P23,_P24,_P25,_P26,_P27,_P28,_P29,_P30,_P31,_P32,_P33,_P34,_P35;
    float _OverPass;
    float _UseAlpha;
    float _HHObjectId;
  CBUFFER_END
  // (1 while the HHToonScreenOutline renderer feature runs for this camera: the parts with Outline → Lines at the joins get their line
  //  from it, not from the hull)
  float _HHScreenOutline;
  #define HH_P float4 P[36] = {_P00,_P01,_P02,_P03,_P04,_P05,_P06,_P07,_P08,_P09,_P10,_P11,_P12,_P13,_P14,_P15,_P16,_P17,_P18,_P19,_P20,_P21,_P22,_P23,_P24,_P25,_P26,_P27,_P28,_P29,_P30,_P31,_P32,_P33,_P34,_P35};
  #include "hh_toon_core.hlsl"
  // (the maps as imported: Unity's v runs up the picture as the model's UV does — sampled at the mesh's UV as it is; the shader works with
  //  the picture's directions: the flow's y runs down the picture, the normal map's green up it — OpenGL's, as Unity's own)
  float2 hhUV(float2 uv) { return uv; }
  #define HHS(t, uv) SAMPLE_TEXTURE2D(t, sampler_linear_repeat, uv)
  ENDHLSL

  SubShader
  {
    Tags { "RenderType"="Opaque" "RenderPipeline"="UniversalPipeline" "Queue"="Geometry" }

    Pass
    {
      Name "HHToon"
      Tags { "LightMode"="UniversalForward" }
      Cull Off ZWrite [_ZWrite] ZTest [_ZTest] Blend [_SrcBlend] [_DstBlend]
      Stencil { Ref [_StencilRef] Comp [_StencilComp] Pass [_StencilPass] WriteMask [_StencilWrite] ReadMask [_StencilRead] }
      HLSLPROGRAM
      #pragma vertex vert
      #pragma fragment frag
      struct A { float4 pos : POSITION; float3 n : NORMAL; float4 t : TANGENT; float2 uv : TEXCOORD0; };
      struct V { float4 cs : SV_POSITION; float2 uv : TEXCOORD0; float3 ws : TEXCOORD1; float3 n : TEXCOORD2; float4 t : TEXCOORD3; };
      V vert(A a) { V o; VertexPositionInputs p = GetVertexPositionInputs(a.pos.xyz); VertexNormalInputs nn = GetVertexNormalInputs(a.n, a.t);
        o.cs = p.positionCS; o.ws = p.positionWS; o.n = nn.normalWS; o.t = float4(nn.tangentWS, a.t.w * GetOddNegativeScale()); o.uv = hhUV(a.uv); return o; }
      half4 frag(V i, bool front : SV_IsFrontFace) : SV_Target {
        HH_P
        float2 uv = i.uv;
        float4 tex = HHS(_BaseColorTex, uv); float3 base = tex.rgb * P[0].xyz; float a = _UseAlpha > 0.5 ? tex.a : 1.0;   // (the map's alpha on see-through sets only, as HairHarpy)
        clip(a - 0.02);
        float3 N = normalize(i.n); if (!front) N = -N;
        float3 Tt = normalize(i.t.xyz); float3 Bu = cross(N, Tt) * i.t.w;        // (Unity's: the bitangent along the UV's v — up)
        float3 V = normalize(GetWorldSpaceViewDir(i.ws));
        float3 n = N;
        if (P[15].z > 0.5 && P[11].y > 0.5) { float3 t = HHS(_NormalTex, uv).xyz * 2.0 - 1.0; t.xy *= P[11].z; n = normalize(Tt * t.x + Bu * t.y + N * max(t.z, 1e-3)); }
        float3 T = float3(0, 0, 0); float flowW = 0.0; int axis = (int)(P[21].x + 0.5);
        // (the hair flows' coordinates — HairHarpy's Hair flows, VNShader's UV3 baked into the set: r across the strand, g along it, ba its
        //  direction in the picture; the highlight shape read where the band stands — the picture's rows turned as Unity imports them)
        float4 fc = P[27].w > 0.5 ? HHS(_FlowUVTex, uv) : float4(0, 0, 0, 0); bool fcOn = fc.b + fc.a > 0.02;
        float4 hairFl = fcOn ? float4(fc.r * max(P[3].w, 1.0), fc.g * 2.0 - 1.0, 1.0, 0.0) : hh_hairJit(uv, P);
        if (fcOn && P[25].w > 0.5) { float2 su = hh_shapeUV(hairFl, V, P);
          float sv = SAMPLE_TEXTURE2D_GRAD(_HairShapeTex, sampler_linear_repeat, float2(su.x, 1.0 - clamp(su.y, 0.002, 0.998)), float2(ddx(hairFl.x), -ddx(su.y)), float2(ddy(hairFl.x), -ddy(su.y))).r;
          hairFl.w = 1.0 + sv * step(0.0, su.y) * step(su.y, 1.0); }
        if (P[20].x > 0.5) {
          if (fcOn && !(axis == 0 && P[15].w > 0.5 && HHS(_FlowTex, uv).a > 0.05)) { float2 d = fc.ba * 2.0 - 1.0; T = dot(d, d) > 1e-4 ? Tt * d.x - Bu * d.y : Bu; }
          else if (axis == 0 && P[15].w > 0.5) { float4 f = HHS(_FlowTex, uv); float2 d = f.xy * 2.0 - 1.0; float dl = length(d);
            T = Bu; if (dl > 1e-3) { float3 Tp = Tt * (d.x / dl) - Bu * (d.y / dl); float w = smoothstep(0.0, 0.85, f.a) * smoothstep(0.0, 0.5, dl); T = normalize(lerp(Bu * sign(dot(Tp, Bu) + 1e-4), Tp, w)); flowW = w; }
            hairFl.x = lerp(hairFl.x, hh_flowAcross(float2(uv.x, 1.0 - uv.y), f.z, P), smoothstep(0.1, 0.5, f.a)); }   // (the teeth across the painted piece's own line)
          else T = axis == 2 ? Tt : Bu;
          T = T - n * dot(T, n); if (dot(T, T) > 1e-8) T = normalize(T);
        }
        float4 shadeMap = P[14].y > 0.5 ? HHS(_ShadeTex, uv) : float4(0, 0, 0, 0);
        float mask = P[14].z > 0.5 ? HHS(_ShadowMaskTex, uv).r : 0.5;
        float specMask = P[14].w > 0.5 ? HHS(_SpecularTex, uv).r : 1.0;
        float rimMask = P[15].x > 0.5 ? HHS(_RimTex, uv).r : 1.0;
        float3 emis = P[15].y > 0.5 ? HHS(_EmissionTex, uv).rgb : float3(0, 0, 0);
        float sdfA = P[16].x > 0.5 ? HHS(_SdfTex, uv).r : 0.5, sdfB = P[16].x > 0.5 ? HHS(_SdfTex, float2(1.0 - uv.x, uv.y)).r : 0.5;
        float3 idMap = P[16].w > 0.5 ? HHS(_IdTex, uv).rgb : float3(0, 0, 0);
        Light L = GetMainLight();
        float hb = P[35].w > 0.5 ? HHS(_HeadBallTex, uv).r : 1.0;   // (the Head ball mask: black — the part keeps its own normals)
        float4 nh4 = hh_ballKeep(hh_hairN(n, i.ws, P), n, hb); nh4.w *= 1.0 - flowW;   // (a painted Flow outweighs Round the head where it is)
        float3 col = hh_toon(base, hh_ballKeepN(hh_shadeN(n, i.ws, P), n, hb), normalize(L.direction), V, T, shadeMap, mask, specMask, rimMask, emis, sdfA, sdfB, idMap, nh4, hairFl, P) * L.color;
        col += hh_glitter(uv, n, normalize(L.direction), V, base, P[34].w > 0.5 ? HHS(_GlitterTex, uv).r : 1.0, P) * L.color;   // (the sequins)
        if (_OverPass > 0.5) { a *= hh_overHair(V, P[16].z > 0.5 ? HHS(_OverHairTex, uv).r : 1.0, P); clip(a - 0.01); }
        return half4(col, a);
      }
      ENDHLSL
    }

    Pass
    {
      Name "HHToonOutline"
      Tags { "LightMode"="SRPDefaultUnlit" }
      Cull Front ZWrite On
      HLSLPROGRAM
      #pragma vertex vert
      #pragma fragment frag
      struct A { float4 pos : POSITION; float3 n : NORMAL; float2 uv : TEXCOORD0; };
      struct V { float4 cs : SV_POSITION; };
      V vert(A a) {
        HH_P
        V o; float w = P[17].w; if (P[16].y > 0.5) w *= SAMPLE_TEXTURE2D_LOD(_OutlineTex, sampler_linear_repeat, hhUV(a.uv), 0).r;
        if (P[18].x < 0.5 || _OverPass > 0.5) w = 0.0;
        if (w <= 0.0 || (P[13].w > 0.5 && _HHScreenOutline > 0.5)) { o.cs = float4(0, 0, 2, 1); return o; }   // (no hull: beyond the clip)
        // (the hull 0.2 % of the distance behind the surface: on an open mesh seen from inside it must not fight the cloth at the same depth)
        float3 pw = TransformObjectToWorld(a.pos.xyz); float3 back = (pw - _WorldSpaceCameraPos) * 0.002;
        float4 c = TransformWorldToHClip(pw + back); float4 cn = TransformWorldToHClip(TransformObjectToWorld(a.pos.xyz + normalize(a.n) * 0.01) + back);
        float2 d = cn.xy / cn.w - c.xy / c.w;
        // (P[35].z — Outline → Fixed on the model: a length on the model, 1.24 mm a "pixel" as HairHarpy — the normal's 0.01 above is in
        //  the mesh's units, its world length measured; else screen pixels)
        if (P[35].z > 0.5) { float l = length(TransformObjectToWorld(a.pos.xyz + normalize(a.n) * 0.01) - pw); c.xy += d * (w * 0.00124 / max(l, 1e-8)) * c.w; }
        else { d = dot(d, d) > 1e-14 ? normalize(d) : float2(0, 0); c.xy += d * w * 2.0 / _ScreenParams.xy * c.w; }
        o.cs = c; return o; }
      half4 frag(V i) : SV_Target { return half4(_P17.rgb, 1.0); }
      ENDHLSL
    }

    // The screen outline's buffer (Outline → Lines at the joins; drawn only by the HHToonScreenOutline renderer feature, into a float
    // target of its own): x the depth from the camera, y the object's number * 256 + the line's width * 8 (pixels), z the depth's slope
    // on the screen, w the line's colour (sRGB, 8 bits a channel). Its second pass (HHToonScreenOutline.shader) draws the line round
    // each part from it — the same width everywhere, into the joins of the parts.
    Pass
    {
      Name "HHToonId"
      Tags { "LightMode"="HHToonId" }
      Cull Off ZWrite On ZTest LEqual
      HLSLPROGRAM
      #pragma target 3.5
      #pragma vertex vert
      #pragma fragment frag
      struct A { float4 pos : POSITION; float2 uv : TEXCOORD0; };
      struct V { float4 cs : SV_POSITION; float2 uv : TEXCOORD0; float3 ws : TEXCOORD1; };
      V vert(A a) { V o; o.ws = TransformObjectToWorld(a.pos.xyz); o.cs = TransformWorldToHClip(o.ws); o.uv = hhUV(a.uv); return o; }
      float4 frag(V i) : SV_Target {
        HH_P
        if (_UseAlpha > 0.5 || _OverPass > 0.5) discard;   // (the solid parts only, as HairHarpy)
        float d = -TransformWorldToView(i.ws).z;
        float w = 0.0;
        if (P[18].x > 0.5 && P[13].w > 0.5) {
          w = P[17].w; if (P[16].y > 0.5) w *= HHS(_OutlineTex, i.uv).r;
          // (Fixed on the model: 1.24 mm a "pixel" as HairHarpy — the pixels it makes at this depth; else screen pixels as the hull)
          float kpx = abs(UNITY_MATRIX_P[1][1]) * _ScreenParams.y * 0.5;
          if (P[35].z > 0.5) w *= 0.00124 * kpx / (unity_OrthoParams.w > 0.5 ? 1.0 : max(d, 1e-6));
        }
        float3 c = floor(pow(saturate(P[17].rgb), 1.0 / 2.2) * 255.0 + 0.5);
        return float4(d, max(_HHObjectId, 1.0) * 256.0 + clamp(floor(w * 8.0 + 0.5), 0.0, 255.0), max(abs(ddx(d)), abs(ddy(d))), c.r * 65536.0 + c.g * 256.0 + c.b);
      }
      ENDHLSL
    }
  }
}
