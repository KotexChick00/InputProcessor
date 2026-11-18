#pragma once
#include <Systems/Renderer/IRendererSystem.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererCommand.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <memory>

namespace CoreEngine
{
    class MeshComponent;
    class CameraComponent;

    class OpenglRendererSystem : public IRendererSystem
    {
    public:
        ~OpenglRendererSystem() override;
        static OpenglRendererSystem* GetInstance();

        static void SFree();

        // ECS::ISystem
        void OnUpdate(float deltaTime) override;

        void Free() override;
        void Config(RendererConfiguration configuration) override;
        BaseRendererCommand* GetRendererCommand() override;
        BaseResourceManager* GetResourceManager() override;
        BaseFrameBufferManager* GetFrameBufferManager() override;

        RendererConfiguration GetConfig() override;

    private:
        OpenglRendererSystem();

        // Applies the render states to GL (shared by Config and the per-mesh MeshConfigComponent).
        static void ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions);
        void ApplyDefaultRenderStates();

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

        // Uses the shader when it isn't bound yet, and sets the camera uniforms on it the first time this frame.
        void BindShader(IShader* shader, DrawState& state);
        // Sets the pipeline uniforms (ShaderUniforms.hpp) the shader declares from the camera.
        static void ApplyCamera(IShader* shader, const CameraComponent* camera);

        // Compiles the built-in shaders once, on the first draw (the GL context is current by then).
        // False when one of them didn't compile.
        bool CreateDefaultShaders();

    private:
        RendererConfiguration mConfiguration;
        IShader* mVertexColorShader = nullptr; // Meshes without a MeshMaterialComponent. Owned by the resource manager
        IShader* mPhongShader = nullptr;       // Shared by the MeshMaterialComponents without a shader. Owned by the resource manager
        bool mDefaultShadersCreated = false;
        std::vector<IShader*> mCameraAppliedShaders; // Shaders that got the camera this frame (reused, no allocation)

        inline static OpenglRendererSystem* sInstance = nullptr;
    };
}
