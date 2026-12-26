#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>

// Shadows end to end: a plane, a cube above it and a light shining at 45 degrees, so the cube's shadow falls at
// (2, 0, 0) on the plane, seen from a camera above. The shadowed pixel must be darker than the same pixel with the
// shadows turned off, for a directional and a point light, with PCF and Hard filtering, and after the map sizes change.
// A material with an alpha cutoff (a see-through cube, flat or by texture) casts no shadow where it is below it.
class ShadowApplication : public CoreEngine::Application {
public:
    explicit ShadowApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    static CoreEngine::MeshData CreatePlane(float halfSize) {
        CoreEngine::MeshData mesh;
        mesh.Positions = {{-halfSize, 0, -halfSize}, {-halfSize, 0, halfSize}, {halfSize, 0, halfSize}, {halfSize, 0, -halfSize}};
        mesh.Normals.assign(4, glm::vec3(0, 1, 0));
        mesh.Indices = {0, 1, 2, 2, 3, 0};
        return mesh;
    }

    static CoreEngine::MeshData CreateCube(float halfSize) {
        CoreEngine::MeshData mesh;
        const glm::vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (const glm::vec3& normal : normals) {
            const glm::vec3 u = std::abs(normal.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            const glm::vec3 v = glm::cross(normal, u);
            const auto first = static_cast<unsigned int>(mesh.Positions.size());
            for (const glm::vec2 corner : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)}) {
                mesh.Positions.push_back((normal + corner.x * u + corner.y * v) * halfSize);
                mesh.Normals.push_back(normal);
            }
            for (unsigned int index : {0u, 1u, 2u, 2u, 3u, 0u}) mesh.Indices.push_back(first + index);
        }
        return mesh;
    }

    static CoreEngine::ECS::Actor CreateMeshActor(CoreEngine::MeshData mesh, const glm::vec3& position) {
        CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
        actor.AddComponent<CoreEngine::TransformComponent>()->SetPosition(position);
        actor.AddComponent<CoreEngine::MeshComponent>(std::move(mesh));
        actor.AddComponent<CoreEngine::MeshMaterialComponent>();
        return actor;
    }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        auto* cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        cameraTransform->SetPosition(glm::vec3(0, 12, 0));
        cameraTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 100.0f);

        CreateMeshActor(CreatePlane(10), glm::vec3(0));
        cube = CreateMeshActor(CreateCube(0.5f), glm::vec3(0, 2, 0));

        // Directional light travelling along (1, -1, 0): the cube at height 2 shadows (2, 0, 0)
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1));
        directional = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        directional->CastShadows = true;

        // Point light at (-2, 4, 0): through the cube's center (0, 2, 0) it also shadows (2, 0, 0)
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        point = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 40.0f, 20.0f);
        point->CastShadows = true;
        point->SetEnabled(false);
    }

    // Draws the scene now and returns the brightness (r + g + b) of the pixel showing world position.
    int RenderAndRead(const glm::vec3& world) {
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const glm::vec3 screen = glm::project(world, camera->GetViewMatrix(), camera->GetProjectionMatrix(), glm::vec4(0, 0, viewport.Width, viewport.Height));
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    // The shadowed point is clearly darker with the shadows on than off.
    void CheckShadowed(const char* what) {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        const int shadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        const int lit = RenderAndRead(shadowPoint);
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        std::cout << "  " << what << ": shadowed " << shadowed << ", lit " << lit << "\n";
        assert(shadowed + 60 < lit);
    }

    // How much brighter the point is with the shadows off than on (leaves them on).
    int ShadowContrast() {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        const int shadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        const int lit = RenderAndRead(shadowPoint);
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        return lit - shadowed;
    }

    // Gives every vertex of the cube the same texture coordinate.
    void SetCubeTextureCoordinate(const glm::vec2& uv) {
        CoreEngine::MeshComponent* mesh = cube.GetComponent<CoreEngine::MeshComponent>();
        CoreEngine::MeshData data = mesh->GetMeshData();
        data.TextureCoordinates.assign(data.Positions.size(), uv);
        mesh->SetMeshData(std::move(data));
    }

    // Alpha test of the shadow depth shaders, with the light that is on: a cube whose alpha is below its cutoff casts
    // no shadow, one above it does. The alpha is the material's (0.2), or the texture's (alpha_disc.png: opaque in the
    // middle, transparent in the corners).
    void CheckAlphaCutoff(const char* light) {
        CoreEngine::PhongMaterialData* material = cube.GetComponent<CoreEngine::MeshMaterialComponent>()->GetMaterialDataAs<CoreEngine::PhongMaterialData>();
        assert(material != nullptr);

        material->Diffuse.Alpha = 0.2f;
        material->AlphaCutoff = 0.1f;
        int contrast = ShadowContrast();
        std::cout << "  " << light << ", alpha above the cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);
        material->AlphaCutoff = 0.5f;
        contrast = ShadowContrast();
        std::cout << "  " << light << ", alpha below the cutoff: contrast " << contrast << "\n";
        assert(contrast < 10);

        material->Diffuse.Alpha = 1.0f;
        material->DiffuseTexture = GetRenderer()->GetResourceManager()->CreateTexture(TEST_ASSET_DIR "/features/textures/alpha_disc.png");
        assert(material->DiffuseTexture != nullptr);
        SetCubeTextureCoordinate(glm::vec2(0.5f, 0.5f));
        contrast = ShadowContrast();
        std::cout << "  " << light << ", texture alpha above the cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);
        SetCubeTextureCoordinate(glm::vec2(0.02f, 0.02f));
        contrast = ShadowContrast();
        std::cout << "  " << light << ", texture alpha below the cutoff: contrast " << contrast << "\n";
        assert(contrast < 10);

        // Without an alpha cutoff the see-through cube casts a full shadow again
        material->AlphaCutoff = 0.0f;
        contrast = ShadowContrast();
        std::cout << "  " << light << ", no cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);

        material->DiffuseTexture = nullptr;
    }

    void OnLoopClient() override {
        if (checked) return;
        auto& lights = CoreEngine::LightManager::GetInstance();
        assert(GetRenderer() != nullptr);

        CheckShadowed("directional PCF");
        assert(GetRenderer()->GetSoftShadowStrategy() != nullptr);

        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.SoftShadow = CoreEngine::SoftShadowSpec::Hard;
        settings.AtlasSize = 1024;
        lights.SetShadowSettings(settings);
        CheckShadowed("directional Hard, 1024 atlas");

        directional->SetEnabled(false);
        point->SetEnabled(true);
        CheckShadowed("point Hard");
        settings = lights.GetShadowSettings();
        settings.SoftShadow = CoreEngine::SoftShadowSpec::PCF;
        settings.PointMapSize = 256;
        lights.SetShadowSettings(settings);
        CheckShadowed("point PCF, 256 cubemap");

        CheckAlphaCutoff("point");
        point->SetEnabled(false);
        directional->SetEnabled(true);
        CheckAlphaCutoff("directional");
        directional->SetEnabled(false);
        point->SetEnabled(true);

        // A light without CastShadows lights the point
        point->CastShadows = false;
        const int unshadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        assert(std::abs(unshadowed - RenderAndRead(shadowPoint)) < 10);

        checked = true;
        RequestClose();
    }

private:
    CoreEngine::DirectionalLightComponent* directional = nullptr;
    CoreEngine::PointLightComponent* point = nullptr;
    CoreEngine::ECS::Actor cube;
    const glm::vec3 shadowPoint = glm::vec3(2, 0, 0);
};
