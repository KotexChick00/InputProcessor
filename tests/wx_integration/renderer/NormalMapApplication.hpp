#pragma once
#include "../../ActiveAssert.hpp"
#include "GltfMaterialApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <cmath>
#include <iostream>
#include <memory>

// Normal maps drawn by the real renderer. Every quad of normal_map.gltf has the same constant normal map,
// (0.48, 0.6, 0.64) in tangent space; the normal the shader ends up with is measured from the light it reflects.
class NormalMapApplication : public CoreEngine::Application {
public:
    explicit NormalMapApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return GltfMaterialApplication::GetRenderer(); }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(1.0f, 0.1f, 20.0f);
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sunTransform = sun.AddComponent<CoreEngine::TransformComponent>();
        sun.AddComponent<CoreEngine::DirectionalLightComponent>();
    }

    // Lit from +-X, +-Y and +-Z with a white diffuse only, the pixel is max(dot(normal, light), 0): the six of them give
    // the normal back, whose length is 1. PBR gamma encodes that light, and a dielectric reflects about 3% less of it.
    glm::vec3 MeasureNormal(const glm::vec3& point, bool front) {
        const glm::vec3 forward(0, 0, front ? -1 : 1);
        cameraTransform->SetPosition(point - forward * 5.0f);
        cameraTransform->LookAt(point, glm::vec3(0, 1, 0));
        glm::vec3 normal(0);
        for (int axis = 0; axis < 3; ++axis) {
            for (const float side : {1.0f, -1.0f}) {
                glm::vec3 toLight(0);
                toLight[axis] = side;
                sunTransform->SetForward(-toLight, axis == 1 ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
                GetRenderer()->OnUpdate(0.0f);
                const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
                unsigned char pixel[4] = {};
                glReadPixels(static_cast<GLint>(viewport.Width / 2), static_cast<GLint>(viewport.Height / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
                assert(glGetError() == GL_NO_ERROR);
                const float light = static_cast<float>(pixel[0]) / 255.0f;
                normal[axis] += side * (isPbr ? std::pow(light, 2.2f) : light);
            }
        }
        return isPbr ? glm::normalize(normal) : normal;
    }

    void Check(const char* name, bool front, const glm::vec3& expected) {
        const CoreEngine::Node* node = root->FindChild(name, true);
        assert(node);
        const glm::vec3 normal = MeasureNormal(glm::vec3(node->GetComponent<CoreEngine::TransformComponent>()->GetModelMatrix()[3]), front);
        const bool matches = glm::length(normal - expected) < 0.03f;
        std::cout << (isPbr ? "  PBR " : "  Phong ") << name << (front ? " (front)" : " (back)") << ": normal "
                  << normal.x << " " << normal.y << " " << normal.z << (matches ? "" : "  <- WRONG") << "\n";
        allMatch = allMatch && matches;
    }

    void OnLoopClient() override {
        if (checked) return;
        const CoreEngine::ColorRGBA ambient = CoreEngine::LightManager::GetInstance().GetAmbient();
        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
        for (const bool usePbr : {true, false})
        {
            isPbr = usePbr;
            CheckNormals();
        }
        std::cout.flush(); // The table above, even when the assert ends the program
        assert(allMatch);

        CoreEngine::LightManager::GetInstance().SetAmbient(ambient);
        checked = true;
        RequestClose();
    }

    // White without a highlight, with the normal map the file gives. A glTF file opens with PBR materials.
    void SetWhite(CoreEngine::MeshMaterialComponent& component) const
    {
        auto* opened = component.GetMaterialDataAs<CoreEngine::PbrMaterialData>();
        assert(opened);
        opened->Metallic = 0;
        if (isPbr) return;
        const CoreEngine::PbrMaterialData source = *opened;
        auto& phong = component.EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        phong.Specular = CoreEngine::ColorRGBA(0, 0, 0);
        phong.NormalTexture = source.NormalTexture;
        phong.NormalScale = source.NormalScale;
        phong.DoubleSided = source.DoubleSided;
    }

    void CheckNormals()
    {
        root = GltfMaterialApplication::Load("normal_map.gltf");
        root->Traverse([this](CoreEngine::Node& node) {
            if (auto* material = node.GetComponent<CoreEngine::MeshMaterialComponent>()) SetWhite(*material);
        });

        Check("plain", true, {0, 0, 1}); // No normal map: the vertex normal
        Check("upright", true, {0.48f, 0.6f, 0.64f});
        Check("rotated_uv", true, {-0.6f, 0.48f, 0.64f}); // U grows along +Y, V along -X
        Check("mirrored_uv", true, {-0.48f, 0.6f, 0.64f});
        Check("mirrored_node", true, {-0.48f, 0.6f, 0.64f});
        // The back of a double-sided face: the bumps seen from behind, so the whole normal turns around
        Check("double_sided", true, {0.48f, 0.6f, 0.64f});
        Check("double_sided", false, {-0.48f, -0.6f, -0.64f});
        Check("mirrored_double_sided", true, {-0.48f, 0.6f, 0.64f});
        Check("mirrored_double_sided", false, {0.48f, -0.6f, -0.64f});
        Check("half_scale", true, glm::normalize(glm::vec3(0.24f, 0.3f, 0.64f)));
        // The file's own tangents (+Y, bitangent +X) win over the direction of the texture coordinates
        Check("file_tangent", true, {0.6f, 0.48f, 0.64f});
        Check("mirrored_file_tangent", true, {-0.6f, 0.48f, 0.64f});

        // A mesh without tangents ignores its normal map
        root->FindChild("upright", true)->GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) { data.Tangents.clear(); });
        Check("upright", true, {0, 0, 1});
        root.reset();
    }

private:
    CoreEngine::TransformComponent* cameraTransform = nullptr;
    CoreEngine::TransformComponent* sunTransform = nullptr;
    std::unique_ptr<CoreEngine::Node> root;
    bool allMatch = true;
    bool isPbr = false; // The shader being checked
};
