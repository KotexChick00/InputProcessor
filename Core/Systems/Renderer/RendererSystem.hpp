#pragma once
#include <pch.h>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/IRendererPlatform.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <ECS/ISystem.hpp>

namespace CoreEngine
{
    class MeshComponent;
    class CameraComponent;

    // Renderer facade, also an ECS system, independent of the graphics API: the API-specific work goes
    // through its IRendererPlatform. The Application owns it (it is not added to the SystemManager) and calls
    // OnUpdate after OnLoopClient, so it draws after the gameplay systems ran.
    // OnUpdate uploads the dirty MeshComponents and draws every enabled one: with its vertex colors when the
    // entity has no MeshMaterialComponent, otherwise with the component's shader (the built-in Phong shader
    // when it has none, uniforms in Material/PhongShaderUniforms.hpp) and its MaterialData applied.
    // View/Projection/view position (ShaderUniforms.hpp) come from the CameraManager's main camera, and the
    // LightBlock from the LightManager (one uniform buffer, uploaded once per frame).
    class CORE_API RendererSystem : public ECS::ISystem
    {
    public:
        explicit RendererSystem(Unique<IRendererPlatform> platform);
        ~RendererSystem() override = default;

        RendererSystem(const RendererSystem&) = delete;
        RendererSystem& operator=(const RendererSystem&) = delete;

        // ECS::ISystem
        void OnUpdate(float deltaTime) override;

        void Config(RendererConfiguration configuration);
        CORE_FORCE_INLINE RendererConfiguration GetConfig() const { return mConfiguration; }

        CORE_FORCE_INLINE IRendererPlatform* GetPlatform() const { return mPlatform.get(); }
        CORE_FORCE_INLINE BaseRendererCommand* GetRendererCommand() const { return mPlatform->GetRendererCommand(); }
        CORE_FORCE_INLINE BaseResourceManager* GetResourceManager() const { return mPlatform->GetResourceManager(); }
        CORE_FORCE_INLINE BaseFrameBufferManager* GetFrameBufferManager() const { return mPlatform->GetFrameBufferManager(); }

    private:
        // What the draws of one frame share.
        struct DrawState
        {
            bool HasMaterials = false;         // False skips the MeshMaterialComponent lookup
            IShader* BoundShader = nullptr;    // Program in use, switched only when it changes
            CameraComponent* Camera = nullptr; // CameraManager's main camera, null = identity View/Projection
        };

        // Uploads the mesh when dirty, then draws it with the shader of its MeshMaterialComponent (the shared
        // Phong shader when it has none) and its MaterialData applied, or the vertex color shader without one.
        // An enabled MeshConfigComponent's states are applied for this draw only: the renderer's states are
        // restored right after it.
        void DrawMesh(MeshComponent& mesh, DrawState& state);

        // Uses the shader when it isn't bound yet; the first time this frame, also sets the camera uniforms
        // and binds the LightBlock on it.
        void BindShader(IShader* shader, DrawState& state);
        // Sets the pipeline uniforms (ShaderUniforms.hpp) the shader declares from the camera.
        static void ApplyCamera(IShader* shader, const CameraComponent* camera);
        // Binds the shader's LightBlock (when it declares one) to the light buffer's binding point.
        void ApplyLightBlock(IShader* shader);
        // Fills the LightBlock from the LightManager and uploads it.
        void UploadLights();

        void ApplyDefaultRenderStates();

        // Compiles the built-in shaders and creates the light buffer once, on the first draw (the context is
        // current by then). False when one of the shaders didn't compile.
        bool CreateDefaultResources();
        IShader* CreateDefaultShader(DefaultShaderType type);

    private:
        Unique<IRendererPlatform> mPlatform;
        RendererConfiguration mConfiguration;
        IShader* mVertexColorShader = nullptr;  // Meshes without a MeshMaterialComponent. Owned by the resource manager
        IShader* mPhongShader = nullptr;        // Shared by the MeshMaterialComponents without a shader. Owned by the resource manager
        IUniformBuffer* mLightBuffer = nullptr; // LightBlock, owned by the resource manager (null without one)
        LightBlockData mLightBlock = {};        // CPU copy, rebuilt every frame
        bool mDefaultResourcesCreated = false;
        std::vector<IShader*> mFrameUniformShaders; // Shaders that got the camera/LightBlock this frame (reused, no allocation)
    };
}
