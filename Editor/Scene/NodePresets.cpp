#include <Editor/Scene/NodePresets.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>

namespace Editor
{
    using CoreEngine::ColorRGBA;
    using CoreEngine::DirectionalLightComponent;
    using CoreEngine::PointLightComponent;
    using CoreEngine::SpotLightComponent;
    using CoreEngine::Node;
    using CoreEngine::TransformComponent;

    const char* GetNodePresetName(NodePreset preset)
    {
        switch (preset)
        {
        case NodePreset::Empty:            return "Empty";
        case NodePreset::Cube:             return "Cube";
        case NodePreset::Plane:            return "Plane";
        case NodePreset::Sphere:           return "Sphere";
        case NodePreset::Cylinder:         return "Cylinder";
        case NodePreset::DirectionalLight: return "Directional Light";
        case NodePreset::PointLight:       return "Point Light";
        case NodePreset::SpotLight:        return "Spot Light";
        case NodePreset::Camera:           return "Camera";
        default:                           return "Node";
        }
    }

    void NodePresets::AddPrimitiveMesh(Node& node, PrimitiveShape shape, const ColorRGBA& color)
    {
        AddMesh(node, MeshPrimitives::Make(shape), color);
    }

    void NodePresets::AddMesh(Node& node, CoreEngine::MeshData mesh, const ColorRGBA& color)
    {
        node.AddComponent<CoreEngine::MeshComponent>(std::move(mesh));
        CoreEngine::PhongMaterialData& material = node.AddComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        material.Diffuse = color;
        material.Specular = ColorRGBA(0.3f, 0.3f, 0.3f);
        material.Shininess = 32.0f;
    }

    void NodePresets::Apply(Node& node, NodePreset preset)
    {
        TransformComponent* transform = node.AddComponent<TransformComponent>();
        switch (preset)
        {
        case NodePreset::Cube:
            AddPrimitiveMesh(node, PrimitiveShape::Cube);
            break;
        case NodePreset::Plane:
            AddMesh(node, MeshPrimitives::MakePlane(5.0f)); // Not a scale: it would stretch the nodes placed under it
            break;
        case NodePreset::Sphere:
            AddPrimitiveMesh(node, PrimitiveShape::Sphere);
            break;
        case NodePreset::Cylinder:
            AddPrimitiveMesh(node, PrimitiveShape::Cylinder);
            break;
        case NodePreset::DirectionalLight:
            transform->SetPosition(glm::vec3(0.0f, 4.0f, 0.0f));
            transform->SetForward(glm::vec3(-0.4f, -1.0f, -0.3f));
            node.AddComponent<DirectionalLightComponent>(ColorRGBA(1.0f, 0.96f, 0.9f), 0.8f)->CastShadows = true;
            break;
        case NodePreset::PointLight:
            transform->SetPosition(glm::vec3(0.0f, 2.0f, 0.0f));
            node.AddComponent<PointLightComponent>(ColorRGBA(1.0f, 1.0f, 1.0f), 3.0f, 8.0f)->CastShadows = true;
            break;
        case NodePreset::SpotLight:
            transform->SetPosition(glm::vec3(0.0f, 4.0f, 0.0f));
            transform->SetForward(glm::vec3(0.0f, -1.0f, 0.0f));
            node.AddComponent<SpotLightComponent>(glm::radians(15.0f), glm::radians(25.0f), ColorRGBA(1.0f, 1.0f, 1.0f), 10.0f, 12.0f)->CastShadows = true;
            break;
        case NodePreset::Camera:
            transform->SetPosition(glm::vec3(0.0f, 1.5f, 5.0f));
            transform->LookAt(glm::vec3(0.0f, 0.5f, 0.0f));
            node.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 200.0f);
            break;
        default:
            break;
        }
    }

    void NodePresets::CreateDefaultScene(Node& root)
    {
        Node* ground = root.CreateChild("Ground");
        ground->AddComponent<TransformComponent>(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(20.0f, 1.0f, 20.0f));
        AddPrimitiveMesh(*ground, PrimitiveShape::Plane, ColorRGBA(0.45f, 0.47f, 0.5f));

        Node* cube = root.CreateChild("Cube");
        cube->AddComponent<TransformComponent>(glm::vec3(-1.0f, 0.5f, 0.0f));
        AddPrimitiveMesh(*cube, PrimitiveShape::Cube, ColorRGBA(0.85f, 0.35f, 0.25f));

        Node* sphere = root.CreateChild("Sphere");
        sphere->AddComponent<TransformComponent>(glm::vec3(1.2f, 0.5f, 0.3f));
        AddPrimitiveMesh(*sphere, PrimitiveShape::Sphere, ColorRGBA(0.3f, 0.55f, 0.9f));

        Apply(*root.CreateChild("Directional Light"), NodePreset::DirectionalLight);
    }
}
