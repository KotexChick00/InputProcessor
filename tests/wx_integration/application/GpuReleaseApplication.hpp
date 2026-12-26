#pragma once
#include "../../ActiveAssert.hpp"
#include "../renderer/ShadowApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererPlatform.hpp>
#include <iostream>
#include <memory>

// How many GL objects of each kind exist in the current context.
struct GlObjectCounts
{
    int Buffers = 0;
    int VertexArrays = 0;
    int Textures = 0;
    int Programs = 0;
    int Shaders = 0;
    int Framebuffers = 0;
    int Renderbuffers = 0;

    static GlObjectCounts Read()
    {
        GlObjectCounts counts;
        // Drivers hand out small names; these scenes make some tens of objects
        for (GLuint name = 1; name <= 4096; ++name)
        {
            counts.Buffers += glIsBuffer(name) == GL_TRUE ? 1 : 0;
            counts.VertexArrays += glIsVertexArray(name) == GL_TRUE ? 1 : 0;
            counts.Textures += glIsTexture(name) == GL_TRUE ? 1 : 0;
            counts.Programs += glIsProgram(name) == GL_TRUE ? 1 : 0;
            counts.Shaders += glIsShader(name) == GL_TRUE ? 1 : 0;
            counts.Framebuffers += glIsFramebuffer(name) == GL_TRUE ? 1 : 0;
            counts.Renderbuffers += glIsRenderbuffer(name) == GL_TRUE ? 1 : 0;
        }
        return counts;
    }

    void Print(const char* what) const
    {
        std::cout << "  GL objects " << what << ": " << Buffers << " buffers, " << VertexArrays << " vertex arrays, "
                  << Textures << " textures, " << Programs << " programs, " << Shaders << " shaders, " << Framebuffers
                  << " framebuffers, " << Renderbuffers << " renderbuffers\n";
    }
};

struct GpuReleaseResult
{
    bool PlatformDestroyed = false;
    bool HadContext = false;
    GlObjectCounts BeforePlatform; // The systems and components are gone
    GlObjectCounts AfterPlatform;
};

// The Opengl platform, which looks at what is left on the GPU when the Application releases it.
class CountingRendererPlatform : public CoreEngine::IRendererPlatform
{
public:
    explicit CountingRendererPlatform(GpuReleaseResult& result)
        : mResult(result)
    { }

    ~CountingRendererPlatform() override
    {
        mResult.PlatformDestroyed = true;
        mResult.HadContext = glGetString(GL_VERSION) != nullptr;
        mResult.BeforePlatform = GlObjectCounts::Read();
        mPlatform.reset();
        mResult.AfterPlatform = GlObjectCounts::Read();
    }

    CoreEngine::BaseRendererCommand* GetRendererCommand() override { return mPlatform->GetRendererCommand(); }
    CoreEngine::BaseResourceManager* GetResourceManager() override { return mPlatform->GetResourceManager(); }
    CoreEngine::BaseFrameBufferManager* GetFrameBufferManager() override { return mPlatform->GetFrameBufferManager(); }
    void ApplyConfiguration(const CoreEngine::RendererConfiguration& configuration) override
    {
        mPlatform->ApplyConfiguration(configuration);
    }
    void ApplyRenderStates(
        const CoreEngine::DepthOptions& depth,
        const CoreEngine::StencilOptions& stencil,
        const CoreEngine::BlendOptions& blend,
        const CoreEngine::CullFaceOptions& cullFace
    ) override
    {
        mPlatform->ApplyRenderStates(depth, stencil, blend, cullFace);
    }
    CoreEngine::ShaderSources GetDefaultShaderSources(CoreEngine::DefaultShaderType type) const override
    {
        return mPlatform->GetDefaultShaderSources(type);
    }
    Unique<CoreEngine::ISoftShadowStrategy> CreateSoftShadowStrategy(CoreEngine::SoftShadowSpec spec) const override
    {
        return mPlatform->CreateSoftShadowStrategy(spec);
    }

private:
    GpuReleaseResult& mResult;
    Unique<CoreEngine::OpenglRendererPlatform> mPlatform = std::make_unique<CoreEngine::OpenglRendererPlatform>();
};

// GPU resources are released when their owner goes: the buffers of a mesh with its actor, a changed mesh without
// leaving the old ones behind, and at shutdown everything the engine made (skybox, environment light, shadow maps,
// multisampled target, textures, shaders), while the context is current.
class GpuReleaseApplication : public CoreEngine::Application
{
public:
    static void Check()
    {
        GpuReleaseResult result;
        {
            CoreEngine::ApplicationConfiguration config{320, 240, "wx GPU release check"};
            config.RendererConfig.DepthOptions.Enabled = true;
            config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
            config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
            config.RenderAPI = CoreEngine::RenderAPI::Injection;
            config.InjectedRendererPlatform = new CountingRendererPlatform(result); // The application takes ownership
            GpuReleaseApplication app(config);
            app.Run();
            assert(app.mChecked);
        }
        assert(result.PlatformDestroyed && result.HadContext);
        result.BeforePlatform.Print("before the platform goes");
        result.AfterPlatform.Print("after it");
        // The systems' own framebuffers go with the systems, and every vertex array of a mesh with its component
        assert(result.BeforePlatform.Framebuffers == 0 && result.BeforePlatform.Renderbuffers == 0);
        const GlObjectCounts& left = result.AfterPlatform;
        assert(left.Buffers == 0 && left.VertexArrays == 0 && left.Textures == 0);
        assert(left.Programs == 0 && left.Shaders == 0 && left.Framebuffers == 0 && left.Renderbuffers == 0);
    }

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        auto* cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        cameraTransform->SetPosition(glm::vec3(0, 8, 8));
        cameraTransform->LookAt(glm::vec3(0), glm::vec3(0, 1, 0));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 50.0f);

        auto* resources = GetRenderer()->GetResourceManager();
        mSky = CoreEngine::Node::Create("Sky");
        CoreEngine::ICubeMap* cubeMap =
            resources->CreateCubeMapFromFile(TEST_ASSET_DIR "/features/skybox/panorama_2x1.png");
        assert(cubeMap != nullptr);
        mSky->AddComponent<CoreEngine::SkyboxComponent>(cubeMap);

        const CoreEngine::ECS::Actor floor =
            ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(5), glm::vec3(0));
        auto& pbr =
            floor.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        pbr.BaseColorTexture = resources->CreateTexture(TEST_ASSET_DIR "/features/textures/alpha_disc.png");
        assert(pbr.BaseColorTexture != nullptr);

        mCube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));
        CoreEngine::ECS::Actor glass =
            ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(2, 1, 0));
        glass.AddComponent<CoreEngine::MeshConfigComponent>(GetRenderer()->GetConfig())->BlendOptions.Enabled = true;

        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(
            glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1)
        );
        sun.AddComponent<CoreEngine::DirectionalLightComponent>()->CastShadows = true;
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 40.0f, 20.0f)->CastShadows =
            true;
    }

    // The first frames draw everything, then the cube is changed and destroyed.
    void OnLoopClient() override
    {
        ++mFrame;
        if (mFrame == 3)
        {
            const GlObjectCounts drawn = GlObjectCounts::Read();
            drawn.Print("of the drawn scene");
            // The counting sees objects, and the multisample target and both shadow maps are there
            assert(drawn.Textures >= 4 && drawn.Programs >= 4 && drawn.Framebuffers >= 4);
            mDrawn = drawn;
        }
        else if (mFrame > 3 && mFrame <= 6)
        {
            // Every frame the cube is uploaded again, which replaces its buffers
            CoreEngine::MeshComponent* mesh = mCube.GetComponent<CoreEngine::MeshComponent>();
            mesh->EditMeshData([](CoreEngine::MeshData& data) { data.Positions.front().x += 0.01f; });
        }
        else if (mFrame == 7)
        {
            const GlObjectCounts edited = GlObjectCounts::Read();
            assert(edited.Buffers == mDrawn.Buffers && edited.VertexArrays == mDrawn.VertexArrays);
            const CoreEngine::MeshComponent* mesh = mCube.GetComponent<CoreEngine::MeshComponent>();
            const GLuint vertexArray = mesh->GetVertexBuffer()->GetVertexBufferId();
            const GLuint indexBuffer = mesh->GetIndexBuffer()->GetIndexBufferId();

            CoreEngine::ECS::DestroyActor(mCube);
            assert(glIsVertexArray(vertexArray) == GL_FALSE && glIsBuffer(indexBuffer) == GL_FALSE);
            // Its positions, its normals and its indices
            const GlObjectCounts destroyed = GlObjectCounts::Read();
            assert(destroyed.Buffers == mDrawn.Buffers - 3 && destroyed.VertexArrays == mDrawn.VertexArrays - 1);
        }
        else if (mFrame == 8)
        {
            assert(glGetError() == GL_NO_ERROR);
            mChecked = true;
            RequestClose();
        }
    }

    void OnShutdownClient() override { mSky.reset(); }

private:
    explicit GpuReleaseApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }

    static CoreEngine::RendererSystem* GetRenderer() { return ShadowApplication::GetRenderer(); }

    Unique<CoreEngine::Node> mSky;
    CoreEngine::ECS::Actor mCube;
    GlObjectCounts mDrawn;
    int mFrame = 0;
    bool mChecked = false;
};
