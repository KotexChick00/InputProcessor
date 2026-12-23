#pragma once
#include "ShadowApplication.hpp"

// Cascaded shadow maps of a directional light: the shadow follows what the camera sees, however far it is, with a
// perspective and an orthographic camera, and keeps a caster far up toward the light. The light travels along
// (1, -1, 0), so a cube at (2 - h, h, 0) shadows (2, 0, 0) on the plane.
class CascadedShadowApplication : public CoreEngine::Application
{
public:
    explicit CascadedShadowApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    void OnInitClient() override
    {
        mCameraActor = CoreEngine::ECS::CreateActor();
        mCameraActor.AddComponent<CoreEngine::TransformComponent>();
        mCamera = mCameraActor.AddComponent<CoreEngine::CameraComponent>();

        ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(60), glm::vec3(0));
        mCube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));

        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(
            glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1)
        );
        sun.AddComponent<CoreEngine::DirectionalLightComponent>()->CastShadows = true;
    }

    // Looks at target from distance meters away, 45 degrees above it.
    void LookFrom(const glm::vec3& target, float distance)
    {
        auto* transform = mCameraActor.GetComponent<CoreEngine::TransformComponent>();
        transform->SetPosition(target + glm::normalize(glm::vec3(0, 1, 1)) * distance);
        transform->LookAt(target);
    }

    int RenderAndRead(const glm::vec3& world)
    {
        ShadowApplication::GetRenderer()->OnUpdate(0.0f);
        const auto viewport = ShadowApplication::GetRenderer()->GetConfig().ViewPortOptions;
        const glm::vec3 screen = glm::project(
            world,
            mCamera->GetViewMatrix(),
            mCamera->GetProjectionMatrix(),
            glm::vec4(0, 0, viewport.Width, viewport.Height)
        );
        assert(screen.x >= 0 && screen.x < viewport.Width && screen.y >= 0 && screen.y < viewport.Height);
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    // How much brighter the point is with the shadows off than on (leaves them on).
    int ShadowContrast(const glm::vec3& world)
    {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        const int lit = RenderAndRead(world);
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        return lit - RenderAndRead(world);
    }

    void CheckShadowed(const char* what, const glm::vec3& world)
    {
        const int contrast = ShadowContrast(world);
        std::cout << "  cascades, " << what << ": contrast " << contrast << "\n";
        assert(contrast > 60);
    }

    void OnLoopClient() override
    {
        if (checked) return;
        const glm::vec3 shadowPoint(2, 0, 0);

        mCamera->SetPerspective(glm::radians(60.0f), 0.1f, 1000.0f);
        for (const float distance : {12.0f, 25.0f, 60.0f, 100.0f})
        {
            LookFrom(shadowPoint, distance);
            const std::string what = "perspective camera at " + std::to_string(static_cast<int>(distance)) + " m";
            CheckShadowed(what.c_str(), shadowPoint);
        }

        mCamera->SetOrthographic(10.0f, 0.1f, 1000.0f);
        LookFrom(shadowPoint, 100.0f);
        CheckShadowed("orthographic camera at 100 m", shadowPoint);

        // A caster far up toward the light, far outside what the camera sees
        mCamera->SetPerspective(glm::radians(60.0f), 0.1f, 1000.0f);
        mCube.GetComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-58, 60, 0));
        LookFrom(shadowPoint, 12.0f);
        CheckShadowed("caster 85 m toward the light", shadowPoint);

        // A long bar along the view: its shadow has no gap where one cascade ends and the next begins, and the
        // plane beside it stays lit
        auto* bar = mCube.GetComponent<CoreEngine::TransformComponent>();
        bar->SetPosition(glm::vec3(0, 2, -15));
        bar->SetScale(glm::vec3(1, 1, 60));
        LookFrom(shadowPoint, 12.0f);
        int lowest = 1000;
        int highestBeside = 0;
        for (int halfMeters = 11; halfMeters >= -40; --halfMeters)
        {
            const float z = static_cast<float>(halfMeters) * 0.5f;
            lowest = std::min(lowest, ShadowContrast(glm::vec3(2, 0, z)));
            highestBeside = std::max(highestBeside, std::abs(ShadowContrast(glm::vec3(4, 0, z))));
        }
        std::cout << "  cascades, stripe: lowest contrast " << lowest << ", beside it " << highestBeside << "\n";
        assert(lowest > 60);
        assert(highestBeside < 10);

        checked = true;
        RequestClose();
    }

private:
    CoreEngine::ECS::Actor mCameraActor;
    CoreEngine::CameraComponent* mCamera = nullptr;
    CoreEngine::ECS::Actor mCube;
};
