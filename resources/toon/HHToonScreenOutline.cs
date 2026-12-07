// HairHarpy Toon's screen outline (Outline → Lines at the joins) for URP: add it to the URP Renderer (Universal Renderer Data → Add
// Renderer Feature → HH Toon Screen Outline). The parts whose Outline has "Lines at the joins" on then get their line drawn on the screen,
// as in HairHarpy: the same width everywhere, into the joins of the parts (a strand on the head, the eye in its socket). Without the
// feature, or with it switched off, they get the usual outline (the hull).
// Cost: one more draw of the toon parts into a float buffer and one pass over the picture (8 directions × the widest line). Unity 6
// (Render Graph) and Unity 2022 LTS (URP 14); not Unity 6 in Render Graph's compatibility mode.
using UnityEngine;
using UnityEngine.Experimental.Rendering;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;
#if UNITY_6000_0_OR_NEWER
using UnityEngine.Rendering.RenderGraphModule;
#endif

public class HHToonScreenOutline : ScriptableRendererFeature
{
    [Tooltip("The widest line in pixels the pass looks for (it reads up to this far round each pixel). Raise it if lines fixed on the model get wider than this up close.")]
    [Range(1, 24)] public float widestLine = 6;
    [Tooltip("Hidden/HairHarpy/ToonScreenOutline — kept here so a build includes it.")]
    public Shader shader;

    static readonly int ScreenOn = Shader.PropertyToID("_HHScreenOutline");
    Material mat;
    Pass pass;

    // (the hull comes back for every camera this feature does not run for: switched off, another renderer, the preview cameras)
    static bool hooked;
    static void Reset(ScriptableRenderContext c, Camera cam) => Shader.SetGlobalFloat(ScreenOn, 0);

    public override void Create()
    {
#if UNITY_EDITOR
        if (shader == null) shader = Shader.Find("Hidden/HairHarpy/ToonScreenOutline");
#endif
        if (!hooked) { RenderPipelineManager.beginCameraRendering += Reset; hooked = true; }
        pass = new Pass { renderPassEvent = RenderPassEvent.AfterRenderingSkybox };
    }

    public override void AddRenderPasses(ScriptableRenderer renderer, ref RenderingData renderingData)
    {
        if (shader == null) return;
        var t = renderingData.cameraData.cameraType;
        if (t != CameraType.Game && t != CameraType.SceneView) return;
        if (mat == null) mat = CoreUtils.CreateEngineMaterial(shader);
        Shader.SetGlobalFloat(ScreenOn, 1);   // (the hull steps aside for the parts drawn here — HHToon.shader's HHToonOutline pass)
        pass.mat = mat; pass.widest = Mathf.Clamp(widestLine, 1, 24);
        renderer.EnqueuePass(pass);
    }

    protected override void Dispose(bool disposing) { pass?.Release(); CoreUtils.Destroy(mat); mat = null; Shader.SetGlobalFloat(ScreenOn, 0); }

    class Pass : ScriptableRenderPass
    {
        public Material mat; public float widest;
        static readonly ShaderTagId IdTag = new ShaderTagId("HHToonId");
        static readonly int IdsTex = Shader.PropertyToID("_HHIds"), Proj = Shader.PropertyToID("_HHProj"), Misc = Shader.PropertyToID("_HHMisc"), Size = Shader.PropertyToID("_HHSize");
        readonly MaterialPropertyBlock props = new MaterialPropertyBlock();

        public Pass()
        {
            profilingSampler = new ProfilingSampler("HH Toon Screen Outline");
#if UNITY_6000_0_OR_NEWER
            requiresIntermediateTexture = true;   // (the buffer and the picture read the same way up)
#endif
        }

        static RenderTextureDescriptor IdDesc(RenderTextureDescriptor cam)
        {
            var d = cam; d.msaaSamples = 1; d.depthBufferBits = 0; d.graphicsFormat = GraphicsFormat.R32G32B32A32_SFloat; d.useMipMap = false; d.autoGenerateMips = false;
            return d;
        }
        static RenderTextureDescriptor DepthDesc(RenderTextureDescriptor cam)
        {
            var d = cam; d.msaaSamples = 1; d.graphicsFormat = GraphicsFormat.None; d.depthBufferBits = 32; d.useMipMap = false; d.autoGenerateMips = false;
            return d;
        }
        void SetProps(Camera cam, int w, int h)
        {
            var P = GL.GetGPUProjectionMatrix(cam.projectionMatrix, true);
            props.SetVector(Proj, new Vector4(P.m22, P.m23, P.m32, P.m33));
            // (a step that is a line: 1 % of the depth within one object, 0.06 % between two — ortho: of the view's size)
            props.SetVector(Misc, cam.orthographic ? new Vector4(0, 0.01f * cam.orthographicSize, widest, 0) : new Vector4(0.01f, 0, widest, 0));
            props.SetVector(Size, new Vector4(w, h, 0, 0));
        }

#if UNITY_6000_0_OR_NEWER
        class IdData { public RendererListHandle list; }
        class CompData { public Material mat; public TextureHandle ids; public MaterialPropertyBlock props; }

        public override void RecordRenderGraph(RenderGraph rg, ContextContainer frameData)
        {
            var res = frameData.Get<UniversalResourceData>(); var cam = frameData.Get<UniversalCameraData>();
            var rend = frameData.Get<UniversalRenderingData>(); var light = frameData.Get<UniversalLightData>();
            if (res.isActiveTargetBackBuffer) { Shader.SetGlobalFloat(ScreenOn, 0); return; }   // (no picture of its own to draw into: the hull)
            var idDesc = IdDesc(cam.cameraTargetDescriptor);
            TextureHandle ids = UniversalRenderer.CreateRenderGraphTexture(rg, idDesc, "_HHToonIds", false, FilterMode.Point);
            TextureHandle depth = UniversalRenderer.CreateRenderGraphTexture(rg, DepthDesc(cam.cameraTargetDescriptor), "_HHToonIdsDepth", false);
            using (var b = rg.AddRasterRenderPass<IdData>("HH Toon ids", out var d, profilingSampler))
            {
                var drawing = RenderingUtils.CreateDrawingSettings(IdTag, rend, cam, light, SortingCriteria.CommonOpaque);
                d.list = rg.CreateRendererList(new RendererListParams(rend.cullResults, drawing, new FilteringSettings(RenderQueueRange.all)));
                b.UseRendererList(d.list);
                b.SetRenderAttachment(ids, 0); b.SetRenderAttachmentDepth(depth, AccessFlags.Write);
                b.SetRenderFunc((IdData x, RasterGraphContext c) => { c.cmd.ClearRenderTarget(true, true, Color.clear); c.cmd.DrawRendererList(x.list); });
            }
            SetProps(cam.camera, idDesc.width, idDesc.height);
            using (var b = rg.AddRasterRenderPass<CompData>("HH Toon screen outline", out var d, profilingSampler))
            {
                d.mat = mat; d.ids = ids; d.props = props;
                b.UseTexture(ids);
                b.SetRenderAttachment(res.activeColorTexture, 0); b.SetRenderAttachmentDepth(res.activeDepthTexture, AccessFlags.Read);
                b.SetRenderFunc((CompData x, RasterGraphContext c) => { x.props.SetTexture(IdsTex, ((RTHandle)x.ids).rt); c.cmd.DrawProcedural(Matrix4x4.identity, x.mat, 0, MeshTopology.Triangles, 3, 1, x.props); });
            }
        }
        public void Release() { }
#else
        // (URP 14 — Unity 2022 LTS)
        RTHandle idsRT, depthRT;
        public override void OnCameraSetup(CommandBuffer cmd, ref RenderingData rd)
        {
            var cd = rd.cameraData.cameraTargetDescriptor;
            RenderingUtils.ReAllocateIfNeeded(ref idsRT, IdDesc(cd), FilterMode.Point, TextureWrapMode.Clamp, name: "_HHToonIds");
            RenderingUtils.ReAllocateIfNeeded(ref depthRT, DepthDesc(cd), FilterMode.Point, TextureWrapMode.Clamp, name: "_HHToonIdsDepth");
        }
        public override void Execute(ScriptableRenderContext ctx, ref RenderingData rd)
        {
            var cmd = CommandBufferPool.Get();
            using (new ProfilingScope(cmd, profilingSampler))
            {
                CoreUtils.SetRenderTarget(cmd, idsRT, depthRT, ClearFlag.All, Color.clear);
                ctx.ExecuteCommandBuffer(cmd); cmd.Clear();
                var drawing = CreateDrawingSettings(IdTag, ref rd, SortingCriteria.CommonOpaque);
                var filter = new FilteringSettings(RenderQueueRange.all);
                ctx.DrawRenderers(rd.cullResults, ref drawing, ref filter);
                var r = rd.cameraData.renderer;
                CoreUtils.SetRenderTarget(cmd, r.cameraColorTargetHandle, r.cameraDepthTargetHandle);
                SetProps(rd.cameraData.camera, idsRT.rt.width, idsRT.rt.height);
                props.SetTexture(IdsTex, idsRT.rt);
                cmd.DrawProcedural(Matrix4x4.identity, mat, 0, MeshTopology.Triangles, 3, 1, props);
            }
            ctx.ExecuteCommandBuffer(cmd); CommandBufferPool.Release(cmd);
        }
        public void Release() { idsRT?.Release(); depthRT?.Release(); idsRT = depthRT = null; }
#endif
    }
}
