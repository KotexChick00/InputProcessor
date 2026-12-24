#pragma once
#include <pch.h>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/IRendererPlatform.hpp>
#include <Systems/Renderer/Resource/IFrameMultisampleBuffer.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Shadow/ISoftShadowStrategy.hpp>
#include <Systems/Renderer/Shadow/ShadowCaster.hpp>
#include <Systems/Renderer/Shadow/ShadowRenderer.hpp>
#include <Systems/Renderer/Environment/IrradianceSH.hpp>
#include <Systems/Renderer/Skinning/SkinBuffers.hpp>
#include <Systems/Renderer/Resource/ICubeMap.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <ECS/ISystem.hpp>
#include <cstdint>
#include <unordered_map>

namespace CoreEngine
{
    class MeshComponent;
    class CameraComponent;
    class IMaterialData;
    struct MeshConfigComponent;
    struct SkyboxComponent;

    // Renderer facade, also an ECS system, independent of the graphics API: the API-specific work goes
    // through its IRendererPlatform (borrowed: the Application owns it). The Application adds it to the
    // SystemManager with ESystemPriority::Last, so SystemManager::Update runs it after the gameplay systems.
    // OnUpdate first clears the color and depth buffers (ClearBufferColor), so anything drawn by hand in
    // OnLoopClient is erased; then it draws the scene's skybox (SkyboxComponent::GetSceneSkybox: the one of the root
    // Node) behind everything, without depth; then it draws in two groups: the opaque meshes first, in component order, then the transparent ones
    // (MeshConfigComponent with BlendOptions.Enabled), sorted from the farthest to the nearest to the camera
    // and without depth writes, so they blend over everything behind them.
    // Frustum culling: a mesh whose bounds are wholly outside what the main camera sees (ViewFrustum) is in neither
    // group, unless its material has a shader of its own. The shadow maps have their own culling (ShadowRenderer), so
    // a mesh the camera doesn't see still casts its shadow into the picture.
    // Skinning: a mesh with a SkinnedMeshComponent is drawn where its joints put it (SkinBuffers), so its own
    // transform places nothing and its bounds are those of the pose. A mesh with a shader of its own isn't skinned.
    // Each mesh is uploaded when dirty and drawn with its vertex colors when the
    // entity has no MeshMaterialComponent, otherwise with the component's shader (when it has
    // none, the built-in lit shader its MaterialData asks for: Phong or PBR) and its MaterialData applied.
    // Model/NormalMatrix (ShaderUniforms.hpp) come from the entity's TransformComponent, View/Projection/view
    // position from the CameraManager's main camera, and the LightBlock from the LightManager (one uniform
    // buffer, uploaded once per frame).
    // Shadows: before the draws, the ShadowRenderer draws the shadow maps of the lights with CastShadows (by the
    // LightManager's ShadowSettings, read every frame). The lit shaders filter them with the ISoftShadowStrategy
    // of ShadowSettings::SoftShadow (or the one given to SetSoftShadowStrategy), whose functions are compiled into it.
    class CORE_API RendererSystem : public ECS::ISystem
    {
    public:
        explicit RendererSystem(IRendererPlatform* platform);
        ~RendererSystem() override;

        RendererSystem(const RendererSystem&) = delete;
        RendererSystem& operator=(const RendererSystem&) = delete;

        // ECS::ISystem
        void OnFixedUpdate(float) override { } // Draws once per frame, in OnUpdate
        void OnUpdate(float deltaTime) override;

        void Config(RendererConfiguration configuration);
        CORE_FORCE_INLINE RendererConfiguration GetConfig() const { return mConfiguration; }

        CORE_FORCE_INLINE IRendererPlatform* GetPlatform() const { return mPlatform; }
        CORE_FORCE_INLINE BaseRendererCommand* GetRendererCommand() const { return mPlatform->GetRendererCommand(); }
        CORE_FORCE_INLINE BaseResourceManager* GetResourceManager() const { return mPlatform->GetResourceManager(); }
        CORE_FORCE_INLINE BaseFrameBufferManager* GetFrameBufferManager() const { return mPlatform->GetFrameBufferManager(); }

        // A shadow filtering of your own instead of the one of ShadowSettings::SoftShadow (null: back to it). The
        // lit shaders are compiled with it on the next frame (every strategy given compiles them once more).
        void SetSoftShadowStrategy(Unique<ISoftShadowStrategy> strategy);
        // The filtering in use, null before the first frame.
        CORE_FORCE_INLINE const ISoftShadowStrategy* GetSoftShadowStrategy() const { return mSoftShadowStrategy.get(); }

        // Of the last OnUpdate: the meshes drawn into the picture, and those skipped because the camera can't see them.
        // Neither counts the shadow maps.
        CORE_FORCE_INLINE size_t GetDrawnMeshCount() const { return mDrawnMeshCount; }
        CORE_FORCE_INLINE size_t GetCulledMeshCount() const { return mCulledMeshCount; }

    private:
        // The built-in lit shaders, compiled with the functions of one ISoftShadowStrategy. Owned by the resource manager.
        struct LitShaders
        {
            IShader* Phong = nullptr;
            IShader* Pbr = nullptr;

            // False when one of them didn't compile: the renderer doesn't work with half of them.
            CORE_FORCE_INLINE bool AreCompiled() const { return Phong != nullptr && Pbr != nullptr; }
            // The one a material without a shader is drawn with. Null data: Phong.
            IShader* Get(const IMaterialData* materialData) const;
        };

        // What the draws of one frame share.
        struct DrawState
        {
            bool HasMaterials = false;         // False skips the MeshMaterialComponent lookup
            IShader* BoundShader = nullptr;    // Program in use, switched only when it changes
            CameraComponent* Camera = nullptr; // CameraManager's main camera, null = identity View/Projection
            bool BoundHasModel = false;        // The bound shader declares uModel
            bool BoundHasNormalMatrix = false; // The bound shader declares uNormalMatrix
            bool BoundHasAlphaToCoverage = false; // The bound shader declares uAlphaToCoverage
            bool BoundHasSkinned = false;         // The bound shader declares uSkinned
            bool IsMultisampled = false;          // The scene is drawn with several samples per pixel
        };

        // The light of one skybox on the PBR materials, prepared from its cubemap.
        struct Environment
        {
            IrradianceSH Irradiance{};
            ICubeMap* Prefiltered = nullptr; // Null when it couldn't be made. Owned by the resource manager
        };

        // A transparent mesh waiting for the second group (sorted by Config->RenderOrder, then distance), with its
        // distance to the camera (GetSortDistance).
        struct TransparentDraw
        {
            MeshComponent* Mesh;
            const MeshConfigComponent* Config;
            float Distance;
        };

        // Uploads the mesh when dirty, then draws it with the shader of its MeshMaterialComponent (the shared lit shader
        // of its MaterialData when it has none) and its MaterialData applied, or the vertex color shader without one.
        // config (the mesh's enabled MeshConfigComponent, or null) is applied for this draw only: the renderer's
        // states are restored right after it. A blending config never writes depth.
        void DrawMesh(MeshComponent& mesh, const MeshConfigComponent* config, DrawState& state);
        // Draws the skybox's cubemap on a cube around the camera, with no depth test or write, so everything drawn
        // after it covers it. Skipped when the skybox shader or cube couldn't be created.
        void DrawSkybox(const SkyboxComponent& skybox, DrawState& state);

        // Room for count transparent draws: per-frame memory of the GlobalMemoryManager, or mTransparentFallback
        // when it isn't available. Null when count is 0.
        TransparentDraw* AllocateTransparentDraws(size_t count);
        // How far the mesh's bounds center is, to sort by: the squared distance from a perspective camera (or the
        // default view position without one), the depth in front of an orthographic camera.
        float GetSortDistance(const MeshComponent& mesh, const CameraComponent* camera) const;
        // Whether the camera can't see any of the mesh's bounds. Never true for a mesh with a shader of its own, which
        // may draw it somewhere else.
        bool IsOutsideView(const MeshComponent& mesh, const ViewFrustum& view, const DrawState& state) const;
        // Whether the mesh's model matrix mirrors it (an odd number of negative scales), which turns its winding around.
        static bool IsMirrored(const MeshComponent& mesh);

        // Uses the shader when it isn't bound yet; the first time this frame, also sets the camera uniforms
        // and binds the LightBlock on it.
        void BindShader(IShader* shader, DrawState& state);
        // Sets the camera uniforms (ShaderUniforms.hpp) the shader declares.
        static void ApplyCamera(IShader* shader, const CameraComponent* camera);
        // Sets the exposure and the tone mapping (ShaderUniforms.hpp) the shader declares.
        static void ApplyToneMapping(IShader* shader, const CameraComponent* camera);
        // Sets uModel/uNormalMatrix on the bound shader from the entity's TransformComponent (identity without one, and for
        // a skinned mesh, whose joints place it).
        static void ApplyTransform(const MeshComponent& mesh, bool isSkinned, const DrawState& state);
        // Binds the shader's LightBlock (when it declares one) to the light buffer's binding point.
        void ApplyLightBlock(IShader* shader);
        // Fills the LightBlock from the LightManager, draws the shadow maps (ShadowRenderer) and uploads it.
        void UploadLights(ECS::ComponentView<MeshComponent>& meshes, const CameraComponent* camera);
        // Binds the shadow maps and the strategy's uniforms on the shader (BindShader, once per frame).
        void ApplyShadows(IShader* shader);
        // Picks the environment of this frame (EnvironmentSettings, the scene's skybox), preparing it the first time.
        void UpdateEnvironment(const SkyboxComponent* skybox);
        // Sets the environment uniforms of the shader that declares them (BindShader, once per frame).
        void ApplyEnvironment(IShader* shader);
        // Follows ShadowSettings::SoftShadow (or the strategy of SetSoftShadowStrategy): creates the strategy and
        // switches to the lit shaders compiled with it, then configures it with the settings.
        void UpdateSoftShadowStrategy(const ShadowSettings& settings);
        // The lit shaders with the strategy's functions in place of the markers.
        LitShaders CreateLitShaders(const ISoftShadowStrategy& strategy);
        IShader* CreateLitShader(DefaultShaderType type, const ISoftShadowStrategy& strategy);

        void ApplyDefaultRenderStates();

        // The target the scene is drawn into with RendererConfiguration::SampleCount samples per pixel, made again when
        // the viewport or the count changes. Null with 1 sample or when it can't be created (not retried until then):
        // the scene is then drawn straight into the window's framebuffer.
        IFrameMultisampleBuffer* GetSceneTarget();

        // Compiles the built-in shaders and creates the light buffer once, on the first draw (the context is
        // current by then). False when one of the shaders didn't compile.
        bool CreateDefaultResources();
        IShader* CreateDefaultShader(DefaultShaderType type);
        // The unit cube of the skybox (positions only). Logged and left null on failure.
        void CreateSkyboxCube(BaseResourceManager* resourceManager);

    private:
        IRendererPlatform* mPlatform; // Borrowed, outlives the system
        RendererConfiguration mConfiguration;
        IShader* mVertexColorShader = nullptr;           // Meshes without a MeshMaterialComponent. Owned by the resource manager
        LitShaders mLitShaders;           // Shared by the materials without a shader, with the current shadow strategy
        LitShaders mLitShadersPerSpec[2]; // Compiled per SoftShadowSpec (Hard, PCF) on first use
        Unique<ISoftShadowStrategy> mSoftShadowStrategy; // Filtering of mLitShaders
        SoftShadowSpec mSoftShadowSpec = SoftShadowSpec::PCF;
        Unique<ISoftShadowStrategy> mCustomShadowStrategy; // SetSoftShadowStrategy, waiting for the next frame
        bool mUsingCustomShadowStrategy = false;
        Unique<ShadowRenderer> mShadowRenderer;    // Null when its shaders don't compile (no shadows)
        ShadowCasterList mShadowCasters;           // Rebuilt every frame
        IShader* mSkyboxShader = nullptr;          // The scene's skybox, null when the platform has none. Owned by the resource manager
        Unique<IVertexBuffer> mSkyboxVertexBuffer; // Cube of the skybox, released with the system (the context is still current)
        Unique<IIndexBuffer> mSkyboxIndexBuffer;
        IUniformBuffer* mLightBuffer = nullptr; // LightBlock, owned by the resource manager (null without one)
        LightBlockData mLightBlock = {};        // CPU copy, rebuilt every frame
        SkinBuffers mSkins;                     // Joint matrices of this frame, released with the system
        Unique<IFrameMultisampleBuffer> mSceneTarget; // GetSceneTarget, released with the system
        unsigned int mSceneTargetWidth = 0;           // What mSceneTarget was last made (or tried) for
        unsigned int mSceneTargetHeight = 0;
        unsigned int mSceneTargetSamples = 0;
        bool mDefaultResourcesCreated = false;
        size_t mDrawnMeshCount = 0;
        size_t mCulledMeshCount = 0;
        std::unordered_map<std::uint64_t, Environment> mEnvironments; // By ICubeMap::GetSerial
        const Environment* mEnvironment = nullptr;                    // Of this frame, null without one
        float mEnvironmentIntensity = 1.f;
        ITexture* mBrdfLut = nullptr; // Made with the first environment. Owned by the resource manager
        std::vector<IShader*> mFrameUniformShaders;        // Shaders that got the camera/LightBlock this frame (reused, no allocation)
        std::vector<TransparentDraw> mTransparentFallback; // Without per-frame memory (no Application, or it ran out)
    };
}
