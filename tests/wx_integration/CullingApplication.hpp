#pragma once
#include "ShadowApplication.hpp"
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>

// View frustum culling end to end: a camera at (0, 0, 10) looking along -Z with cubes inside, on the edge of and
// outside what it sees. The renderer skips the meshes outside, except those with a shader of their own, which may put
// their vertices anywhere. A mesh that is skipped still casts its shadow into the view.
class CullingApplication : public CoreEngine::Application
{
public:
    explicit CullingApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return ShadowApplication::GetRenderer(); }

    static CoreEngine::ECS::Actor CreateCube(const glm::vec3& position)
    {
        return ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), position);
    }

    void OnInitClient() override
    {
        mCamera = CoreEngine::ECS::CreateActor();
        auto* cameraTransform = mCamera.AddComponent<CoreEngine::TransformComponent>();
        cameraTransform->SetPosition(glm::vec3(0, 0, 10));
        mCamera.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 50.0f);

        // At the cubes' depth the view is about 7.7 to each side and 5.8 up and down
        mInside = CreateCube(glm::vec3(0, 0, 0));
        mOnEdge = CreateCube(glm::vec3(7.7f, 0, 0));
        mBehind = CreateCube(glm::vec3(0, 0, 20));
        mLeft = CreateCube(glm::vec3(-20, 0, 0));
        mRight = CreateCube(glm::vec3(20, 0, 0));
        mAbove = CreateCube(glm::vec3(0, 20, 0));
        mBelow = CreateCube(glm::vec3(0, -20, 0));
        mBeyondFar = CreateCube(glm::vec3(0, 0, -60));
    }

    void CheckCounts(const char* what, size_t drawn, size_t culled)
    {
        GetRenderer()->OnUpdate(0.0f);
        std::cout << "  " << what << ": drawn " << GetRenderer()->GetDrawnMeshCount() << ", culled "
                  << GetRenderer()->GetCulledMeshCount() << "\n";
        assert(GetRenderer()->GetDrawnMeshCount() == drawn);
        assert(GetRenderer()->GetCulledMeshCount() == culled);
        assert(glGetError() == GL_NO_ERROR);
    }

    static void Move(CoreEngine::ECS::Actor actor, const glm::vec3& position)
    {
        actor.GetComponent<CoreEngine::TransformComponent>()->SetPosition(position);
    }

    void CheckOutsideSkipped()
    {
        CheckCounts("outside each plane", 2, 6);

        Move(mBehind, glm::vec3(0, 2, 0));
        CheckCounts("moved into view", 3, 5);
        Move(mBehind, glm::vec3(0, 0, 20));

        // Blending meshes are drawn in their own group, and are skipped like the others
        mLeft.AddComponent<CoreEngine::MeshConfigComponent>(GetRenderer()->GetConfig())->BlendOptions.Enabled = true;
        CheckCounts("blending mesh outside", 2, 6);
        Move(mLeft, glm::vec3(-2, 0, 0));
        CheckCounts("blending mesh inside", 3, 5);
        Move(mLeft, glm::vec3(-20, 0, 0));

        // The center is outside, the scaled mesh reaches into the view
        Move(mRight, glm::vec3(12, 0, 0));
        mRight.GetComponent<CoreEngine::TransformComponent>()->SetScale(glm::vec3(10));
        CheckCounts("large mesh reaching in", 3, 5);
        mRight.GetComponent<CoreEngine::TransformComponent>()->SetScale(glm::vec3(1));
        Move(mRight, glm::vec3(20, 0, 0));

        // Without a material: the vertex color shader, skipped like the lit ones
        CoreEngine::ECS::Actor plain = CoreEngine::ECS::CreateActor();
        plain.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 0, 20));
        plain.AddComponent<CoreEngine::MeshComponent>(ShadowApplication::CreateCube(0.5f));
        CheckCounts("vertex color mesh outside", 2, 7);
        plain.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // A shader of its own draws the mesh in the lower left corner, wherever the mesh's transform puts it.
    void CheckOwnShaderDrawn()
    {
        CoreEngine::IShader* shader = GetRenderer()->GetResourceManager()->CreateShaderFromSources(
            R"(#version 330 core
            layout(location = 0) in vec3 aPosition;
            void main() { gl_Position = vec4(aPosition.xy * 0.2 - vec2(0.7), 0.0, 1.0); })",
            R"(#version 330 core
            out vec4 FragColor;
            void main() { FragColor = vec4(1.0, 0.0, 0.0, 1.0); })"
        );
        assert(shader != nullptr);
        mBehind.GetComponent<CoreEngine::MeshMaterialComponent>()->SetShader(shader);
        CheckCounts("own shader behind the camera", 3, 5);

        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(viewport.Width * 0.15f),
            static_cast<GLint>(viewport.Height * 0.15f),
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel
        );
        assert(pixel[0] > 200 && pixel[1] < 50 && pixel[2] < 50);
        mBehind.GetComponent<CoreEngine::MeshMaterialComponent>()->SetShader(nullptr);
    }

    // The camera looks down on a plane; a cube far to the side and above the camera shadows the middle of the view.
    void CheckShadowOfSkippedCaster()
    {
        for (const CoreEngine::ECS::Actor& cube : {mInside, mOnEdge, mLeft, mRight, mAbove, mBelow, mBeyondFar})
        {
            cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        }
        Move(mCamera, glm::vec3(0, 12, 0));
        mCamera.GetComponent<CoreEngine::TransformComponent>()->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        // Light travelling along (1, -1, 0): the cube at height 20 shadows (0, 0, 0)
        Move(mBehind, glm::vec3(-20, 20, 0));
        mBehind.GetComponent<CoreEngine::TransformComponent>()->SetScale(glm::vec3(2));
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(
            glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1)
        );
        sun.AddComponent<CoreEngine::DirectionalLightComponent>()->CastShadows = true;

        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        CheckCounts("caster outside the view", 1, 1);
        const int shadowed = ReadMiddle();
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        GetRenderer()->OnUpdate(0.0f);
        const int lit = ReadMiddle();
        std::cout << "  shadow of a skipped caster: shadowed " << shadowed << ", lit " << lit << "\n";
        assert(shadowed + 60 < lit);
    }

    // Brightness (r + g + b) of the middle pixel of the last frame.
    int ReadMiddle()
    {
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(viewport.Width / 2),
            static_cast<GLint>(viewport.Height / 2),
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    void OnLoopClient() override
    {
        if (checked)
        {
            return;
        }
        assert(GetRenderer() != nullptr);

        CheckOutsideSkipped();
        CheckOwnShaderDrawn();
        CheckShadowOfSkippedCaster();

        checked = true;
        RequestClose();
    }

private:
    CoreEngine::ECS::Actor mCamera;
    CoreEngine::ECS::Actor mInside, mOnEdge, mBehind, mLeft, mRight, mAbove, mBelow, mBeyondFar;
};
