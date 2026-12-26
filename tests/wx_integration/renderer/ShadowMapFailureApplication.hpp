#pragma once
#include "../../ActiveAssert.hpp"
#include "ShadowApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererPlatform.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <cstdlib>
#include <iostream>

// The real framebuffer manager, which can be told to ask Opengl for depth textures bigger than it allows: they fail the
// way a shadow map the GPU has no room for does, without filling its memory.
class OversizedFrameBufferManager : public CoreEngine::BaseFrameBufferManager
{
public:
    explicit OversizedFrameBufferManager(CoreEngine::BaseFrameBufferManager* manager)
        : mManager(manager)
    { }

    bool IsOversized = false;
    int DepthRequests = 0;     // CreateDepthFrameBuffer calls
    int DepthCubeRequests = 0; // CreateDepthCubeFrameBuffer calls
    int MultisampleRequests = 0; // CreateMultisampleFrameBuffer calls

    static unsigned int GetTooLarge(GLenum limit)
    {
        GLint largest = 0;
        glGetIntegerv(limit, &largest);
        return static_cast<unsigned int>(largest) + 1;
    }

    CoreEngine::IFrameBuffer* GetFrameBuffer(CoreEngine::FrameBufferID id) override
    {
        return mManager->GetFrameBuffer(id);
    }

    CoreEngine::IFrameColorBuffer* CreateColorFrameBuffer(unsigned int width, unsigned int height) override
    {
        return mManager->CreateColorFrameBuffer(width, height);
    }

    CoreEngine::IFrameDepthBuffer* CreateDepthFrameBuffer(
        unsigned int width, unsigned int height, bool withStencil = false
    ) override
    {
        ++DepthRequests;
        return mManager->CreateDepthFrameBuffer(
            IsOversized ? GetTooLarge(GL_MAX_TEXTURE_SIZE) : width, height, withStencil
        );
    }

    CoreEngine::IFrameDepthCubeBuffer* CreateDepthCubeFrameBuffer(unsigned int size, unsigned int cubeCount) override
    {
        ++DepthCubeRequests;
        return mManager->CreateDepthCubeFrameBuffer(
            IsOversized ? GetTooLarge(GL_MAX_CUBE_MAP_TEXTURE_SIZE) : size, cubeCount
        );
    }

    CoreEngine::IFrameMultisampleBuffer* CreateMultisampleFrameBuffer(
        unsigned int width, unsigned int height, unsigned int sampleCount
    ) override
    {
        ++MultisampleRequests;
        return mManager->CreateMultisampleFrameBuffer(
            IsOversized ? GetTooLarge(GL_MAX_RENDERBUFFER_SIZE) : width, height, sampleCount
        );
    }

private:
    CoreEngine::BaseFrameBufferManager* mManager; // Borrowed, the platform's
};

class OversizedRendererPlatform : public CoreEngine::OpenglRendererPlatform
{
public:
    CoreEngine::BaseFrameBufferManager* GetFrameBufferManager() override { return &FrameBuffers; }

    OversizedFrameBufferManager FrameBuffers{OpenglRendererPlatform::GetFrameBufferManager()};
};

// Shadow maps that can't be created: the framebuffer manager returns null, and the lights are drawn without a shadow (not
// with a broken map), without trying again every frame. The shadows are back once a map can be created.
class ShadowMapFailureApplication : public CoreEngine::Application
{
public:
    // platform: the one of config, which the Application owns.
    ShadowMapFailureApplication(CoreEngine::ApplicationConfiguration& config, OversizedRendererPlatform* platform)
        : Application(config)
        , mPlatform(platform)
    { }
    bool checked = false;

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        auto* cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        cameraTransform->SetPosition(glm::vec3(0, 12, 0));
        cameraTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 100.0f);

        ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));

        // Both lights shadow (2, 0, 0) and light (-3, 0, 2), as in ShadowApplication
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(
            glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1)
        );
        mDirectional = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        mDirectional->CastShadows = true;

        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        mPoint = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 40.0f, 20.0f);
        mPoint->CastShadows = true;
        mPoint->SetEnabled(false);
    }

    // Draws the scene now and returns the brightness (r + g + b) of the pixel showing the world position.
    static int RenderAndRead(const glm::vec3& world)
    {
        CoreEngine::RendererSystem* renderer = ShadowApplication::GetRenderer();
        renderer->OnUpdate(0.0f);
        const auto viewport = renderer->GetConfig().ViewPortOptions;
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const glm::vec3 screen = glm::project(
            world,
            camera->GetViewMatrix(),
            camera->GetProjectionMatrix(),
            glm::vec4(0, 0, viewport.Width, viewport.Height)
        );
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel
        );
        return pixel[0] + pixel[1] + pixel[2];
    }

    static void EnableShadows(bool enabled)
    {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = enabled;
        lights.SetShadowSettings(settings);
    }

    // The error a texture that is too large leaves in Opengl, which is what the test asked for.
    static void TakeExpectedError()
    {
        assert(glGetError() == GL_INVALID_VALUE);
        assert(glGetError() == GL_NO_ERROR);
    }

    void CheckManagerReturnsNull()
    {
        CoreEngine::BaseFrameBufferManager* manager = CoreEngine::OpenglFrameBufferManager::GetInstance();
        const unsigned int tooLarge = OversizedFrameBufferManager::GetTooLarge(GL_MAX_TEXTURE_SIZE);
        assert(manager->CreateDepthFrameBuffer(tooLarge, 16) == nullptr);
        TakeExpectedError();
        assert(manager->CreateDepthFrameBuffer(tooLarge, 16, true) == nullptr);
        TakeExpectedError();
        assert(
            manager->CreateDepthCubeFrameBuffer(
                OversizedFrameBufferManager::GetTooLarge(GL_MAX_CUBE_MAP_TEXTURE_SIZE), 1
            ) == nullptr
        );
        TakeExpectedError();
        assert(manager->CreateColorFrameBuffer(tooLarge, 16) == nullptr);
        while (glGetError() != GL_NO_ERROR) // The renderbuffer is too large as well
        { }
        assert(
            manager->CreateMultisampleFrameBuffer(
                OversizedFrameBufferManager::GetTooLarge(GL_MAX_RENDERBUFFER_SIZE), 16, 4
            ) == nullptr
        );
        while (glGetError() != GL_NO_ERROR) // Both renderbuffers are too large
        { }
    }

    // With the light that is on: requests is the count of the OversizedFrameBufferManager for its kind of map, changeSize
    // changes the setting of that map's size.
    template <typename ChangeSize>
    void CheckLight(const char* light, const int& requests, ChangeSize changeSize)
    {
        EnableShadows(false);
        const int shadowPointLit = RenderAndRead(ShadowPoint);
        const int litPointLit = RenderAndRead(LitPoint);
        assert(glGetError() == GL_NO_ERROR);

        mPlatform->FrameBuffers.IsOversized = true;
        EnableShadows(true);
        const int before = requests;
        const int shadowPoint = RenderAndRead(ShadowPoint);
        const int litPoint = RenderAndRead(LitPoint);
        const int thirdFrame = RenderAndRead(ShadowPoint);
        const int tries = requests - before;
        std::cout << "  " << light << " without a map: shadow point " << shadowPoint << " (lit " << shadowPointLit
                  << "), lit point " << litPoint << " (lit " << litPointLit << "), " << tries << " tries in 3 frames\n";
        assert(shadowPoint == shadowPointLit && litPoint == litPointLit && thirdFrame == shadowPointLit);
        assert(tries == 1);
        TakeExpectedError();

        // Another size is tried, once too
        changeSize();
        RenderAndRead(ShadowPoint);
        RenderAndRead(ShadowPoint);
        assert(requests - before == 2);
        TakeExpectedError();

        mPlatform->FrameBuffers.IsOversized = false;
        changeSize();
        const int shadowed = RenderAndRead(ShadowPoint);
        std::cout << "  " << light << " with a map again: shadow point " << shadowed << "\n";
        assert(shadowed + 60 < shadowPointLit && RenderAndRead(LitPoint) == litPointLit);
        assert(requests - before == 3);
        assert(glGetError() == GL_NO_ERROR);
    }

    // A multisample target that can't be created: the scene is drawn straight into the window's framebuffer, without
    // trying again every frame. A new viewport size needs a new target.
    void CheckSceneTarget()
    {
        CoreEngine::RendererSystem* renderer = ShadowApplication::GetRenderer();
        const CoreEngine::RendererConfiguration before = renderer->GetConfig();
        EnableShadows(false); // No shadow map yet: CheckLight counts the tries to make one
        const int lit = RenderAndRead(LitPoint);

        mPlatform->FrameBuffers.IsOversized = true;
        CoreEngine::RendererConfiguration smaller = before;
        smaller.ViewPortOptions.Width -= 2;
        renderer->Config(smaller);
        const int requests = mPlatform->FrameBuffers.MultisampleRequests;
        const int withoutTarget = RenderAndRead(LitPoint);
        RenderAndRead(LitPoint);
        const int tries = mPlatform->FrameBuffers.MultisampleRequests - requests;
        std::cout << "  without a multisample target: lit point " << withoutTarget << " (lit " << lit << "), " << tries
                  << " tries in 2 frames\n";
        assert(tries == 1);
        assert(std::abs(withoutTarget - lit) <= 6);
        TakeExpectedError();

        mPlatform->FrameBuffers.IsOversized = false;
        renderer->Config(before);
        assert(RenderAndRead(LitPoint) == lit);
        assert(mPlatform->FrameBuffers.MultisampleRequests - requests == 2);
        assert(glGetError() == GL_NO_ERROR);
        EnableShadows(true);
    }

    void OnLoopClient() override
    {
        if (checked)
        {
            return;
        }
        CheckManagerReturnsNull();
        CheckSceneTarget();

        auto& lights = CoreEngine::LightManager::GetInstance();
        CheckLight("directional", mPlatform->FrameBuffers.DepthRequests, [&lights]() {
            CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
            settings.AtlasSize /= 2;
            lights.SetShadowSettings(settings);
        });
        mDirectional->SetEnabled(false);
        mPoint->SetEnabled(true);
        CheckLight("point", mPlatform->FrameBuffers.DepthCubeRequests, [&lights]() {
            CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
            settings.PointMapSize /= 2;
            lights.SetShadowSettings(settings);
        });

        checked = true;
        RequestClose();
    }

private:
    static constexpr glm::vec3 ShadowPoint = glm::vec3(2, 0, 0);
    static constexpr glm::vec3 LitPoint = glm::vec3(-3, 0, 2);

    OversizedRendererPlatform* mPlatform; // Borrowed
    CoreEngine::DirectionalLightComponent* mDirectional = nullptr;
    CoreEngine::PointLightComponent* mPoint = nullptr;
};
