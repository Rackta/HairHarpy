// HairHarpy Toon's screen outline (Outline → Lines at the joins), the second pass: drawn by the HHToonScreenOutline renderer feature over
// the camera's picture. A pixel gets a line when a pixel near it (up to the widest line away, 8 directions) belongs to a part nearer the
// camera — a jump in depth, the background, or another object at about the same depth (a strand lying on the head) — and that part's line
// is that wide. Drawn at that nearer part's depth: what stands in front of it hides it, as any surface. The buffer: HHToon.shader's
// HHToonId pass.
Shader "Hidden/HairHarpy/ToonScreenOutline"
{
  SubShader
  {
    Tags { "RenderPipeline"="UniversalPipeline" }
    Pass
    {
      Name "HHToonScreenOutline"
      Cull Off ZWrite Off ZTest LEqual Blend SrcAlpha OneMinusSrcAlpha
      HLSLPROGRAM
      #pragma target 3.5
      #pragma vertex vert
      #pragma fragment frag
      #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
      TEXTURE2D_FLOAT(_HHIds);
      float4 _HHProj;   // the GPU projection's z row and w row: clip.z = x * ze + y, clip.w = z * ze + w (ze — the view space z, minus the depth)
      float4 _HHMisc;   // x — the depth step that is a line, part of the depth (perspective), y — the same in world units (ortho), z — the widest line in pixels
      float4 _HHSize;   // the buffer's size in pixels
      static const int2 DIRS[8] = { int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1), int2(1, 1), int2(-1, 1), int2(1, -1), int2(-1, -1) };

      float4 vert(uint id : SV_VertexID) : SV_POSITION { return GetFullScreenTriangleVertexPosition(id); }

      float4 frag(float4 pos : SV_POSITION, out float depth : SV_Depth) : SV_Target
      {
        int2 Pp = int2(pos.xy);
        float4 p = LOAD_TEXTURE2D(_HHIds, Pp);
        bool bgP = p.y < 0.5; float dP = p.x, idP = floor(p.y / 256.0);
        int R = (int)(_HHMisc.z + 0.999);
        float best = 0.0, bestD = 0.0, bestC = 0.0;
        for (int r = 1; r <= R; r++)
        {
          for (int k = 0; k < 8; k++)
          {
            int2 o = DIRS[k] * r, Q = Pp + o;
            if (Q.x < 0 || Q.y < 0 || Q.x >= (int)_HHSize.x || Q.y >= (int)_HHSize.y) continue;
            float4 q = LOAD_TEXTURE2D(_HHIds, Q);
            float wQ = fmod(q.y, 256.0) / 8.0; if (q.y < 0.5 || wQ <= 0.0) continue;   // (nothing there, or a part with no screen line)
            float dist = length(float2(o)), cov = saturate(wQ - dist + 0.5);
            if (cov <= best) continue;
            float dQ = q.x; bool line = bgP;
            if (!line)
            {
              float m = _HHMisc.x * dQ + _HHMisc.y, idQ = floor(q.y / 256.0);
              // (another object: behind it by a hair already, at the same depth on one side only; the same object: only a step bigger
              //  than the surface's own slope — a crease turns fast but without a jump)
              if (idQ != idP) { float mo = m * 0.06; line = dP - dQ > mo || (abs(dP - dQ) <= mo && idP < idQ); }
              else line = dP - dQ > m + 1.5 * max(q.z, p.z) * (abs((float)o.x) + abs((float)o.y));
            }
            if (line) { best = cov; bestD = dQ; bestC = q.w; }
          }
        }
        if (best <= 0.0) discard;
        float ze = -bestD;
        float z = (_HHProj.x * ze + _HHProj.y) / (_HHProj.z * ze + _HHProj.w);
        #if !UNITY_REVERSED_Z
        z = z * 0.5 + 0.5;   // (OpenGL: -1…1)
        #endif
        depth = saturate(z);   // (at the nearer part's depth: what is in front hides it)
        float3 c = float3(floor(bestC / 65536.0), fmod(floor(bestC / 256.0), 256.0), fmod(bestC, 256.0)) / 255.0;
        return float4(pow(c, 2.2), best);
      }
      ENDHLSL
    }
  }
}
