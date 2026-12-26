#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

// glTF materials drawn by the real renderer: the sampler's wrap modes reach the GL textures, a single-sided face is
// only seen from its front (also under a mirrored node), a double-sided one is lit alike from both sides.
class GltfMaterialApplication : public CoreEngine::Application {
public:
    explicit GltfMaterialApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    static std::unique_ptr<CoreEngine::Node> Load(const char* name) {
        const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf" / name).string();
        const auto scene = Model::SceneImporterFactory::Create(Model::SceneImporterFactory::GetSpec(file), GetRenderer()->GetResourceManager())->ImportScene(file.c_str(), 1000);
        assert(scene);
        auto root = CoreEngine::Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root, "model"));
        return root;
    }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(1.0f, 0.1f, 20.0f);
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sunTransform = sun.AddComponent<CoreEngine::TransformComponent>();
        sun.AddComponent<CoreEngine::DirectionalLightComponent>();
    }

    // Brightness (r + g + b) of the point seen from the front (+Z) or the back, lit from the camera.
    int RenderAndRead(const glm::vec3& point, bool front) {
        const glm::vec3 forward(0, 0, front ? -1 : 1);
        cameraTransform->SetPosition(point - forward * 5.0f);
        cameraTransform->LookAt(point, glm::vec3(0, 1, 0));
        sunTransform->SetForward(forward, glm::vec3(0, 1, 0));
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(viewport.Width / 2), static_cast<GLint>(viewport.Height / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    static glm::ivec2 WrapOf(CoreEngine::Node& root, const std::string& node) {
        const auto* material =
            root.FindChild(node, true)
                ->GetComponent<CoreEngine::MeshMaterialComponent>()
                ->GetMaterialDataAs<CoreEngine::PbrMaterialData>();
        assert(material && material->BaseColorTexture);
        glm::ivec2 wrap(0);
        glBindTexture(GL_TEXTURE_2D, material->BaseColorTexture->GetTextureId());
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrap.x);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrap.y);
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return wrap;
    }

    void OnLoopClient() override {
        if (checked) return;
        {
            const auto sides = Load("double_sided.gltf");
            // The triangle is (0,0) (1,0) (0,1) facing +Z; the mirrored one spans x 19..20
            const glm::vec3 single(0.25f, 0.25f, 0), both(10.25f, 0.25f, 0), mirrored(19.75f, 0.25f, 0);
            const int singleFront = RenderAndRead(single, true), singleBack = RenderAndRead(single, false);
            const int bothFront = RenderAndRead(both, true), bothBack = RenderAndRead(both, false);
            const int mirroredFront = RenderAndRead(mirrored, true), mirroredBack = RenderAndRead(mirrored, false);
            std::cout << "  single-sided: front " << singleFront << ", back " << singleBack << "; double-sided: front " << bothFront << ", back " << bothBack
                      << "; mirrored single-sided: front " << mirroredFront << ", back " << mirroredBack << "\n";
            assert(singleFront > 300 && singleBack == 0);
            assert(mirroredFront > 300 && mirroredBack == 0);
            assert(bothFront > 300 && std::abs(bothFront - bothBack) < 10);
        }
        {
            const auto wraps = Load("texture_wrap.gltf");
            for (const std::string image : {"file", "embedded"}) {
                assert(WrapOf(*wraps, image + "_repeat") == glm::ivec2(GL_REPEAT, GL_REPEAT));
                assert(WrapOf(*wraps, image + "_clamp_s") == glm::ivec2(GL_CLAMP_TO_EDGE, GL_REPEAT));
                assert(WrapOf(*wraps, image + "_mirror_t") == glm::ivec2(GL_REPEAT, GL_MIRRORED_REPEAT));
            }
        }
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::TransformComponent* cameraTransform = nullptr;
    CoreEngine::TransformComponent* sunTransform = nullptr;
};
