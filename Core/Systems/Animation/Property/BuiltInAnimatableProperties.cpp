#include <Systems/Animation/Property/BuiltInAnimatableProperties.hpp>
#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>

namespace CoreEngine
{
    namespace
    {
        // A field of the MeshMaterialComponent's TMaterial; reads zero (black) and ignores writes when the material is another
        // kind.
        template <typename TMaterial, typename TValue>
        void RegisterMaterialField(AnimatablePropertyRegistry& registry, std::string name, TValue TMaterial::* field)
        {
            registry.Register<MeshMaterialComponent, TValue>(
                std::move(name),
                [field](const MeshMaterialComponent& component) {
                    const TMaterial* material = component.GetMaterialDataAs<TMaterial>();
                    return material != nullptr ? material->*field : TValue();
                },
                [field](MeshMaterialComponent& component, const TValue& value) {
                    if (TMaterial* material = component.GetMaterialDataAs<TMaterial>())
                    {
                        material->*field = value;
                    }
                },
                [](const MeshMaterialComponent& component) {
                    return component.GetMaterialDataAs<TMaterial>() != nullptr;
                }
            );
        }

        // "Material.Emissive" is a field of both kinds of material: the one of the component's material (const for a const
        // component), null on another kind.
        template <typename TComponent>
        auto FindEmissive(TComponent& component)
        {
            if (auto* phong = component.template GetMaterialDataAs<PhongMaterialData>())
            {
                return &phong->Emissive;
            }
            auto* pbr = component.template GetMaterialDataAs<PbrMaterialData>();
            return pbr != nullptr ? &pbr->Emissive : nullptr;
        }

        void RegisterMaterialEmissive(AnimatablePropertyRegistry& registry)
        {
            registry.Register<MeshMaterialComponent, ColorRGBA>(
                "Material.Emissive",
                [](const MeshMaterialComponent& component) {
                    const ColorRGBA* emissive = FindEmissive(component);
                    return emissive != nullptr ? *emissive : ColorRGBA();
                },
                [](MeshMaterialComponent& component, const ColorRGBA& value) {
                    if (ColorRGBA* emissive = FindEmissive(component))
                    {
                        *emissive = value;
                    }
                },
                [](const MeshMaterialComponent& component) { return FindEmissive(component) != nullptr; }
            );
        }

        // Color and Intensity, shared by the three light components.
        template <typename TLight>
        void RegisterLightColor(AnimatablePropertyRegistry& registry, const std::string& prefix)
        {
            registry.Register<TLight, ColorRGBA>(prefix + ".Color", [](const TLight& light) { return light.Color; }, [](TLight& light, const ColorRGBA& value) { light.Color = value; });
            registry.Register<TLight, float>(prefix + ".Intensity", [](const TLight& light) { return light.Intensity; }, [](TLight& light, float value) { light.Intensity = value; });
        }
    }

    void BuiltInAnimatableProperties::Register(AnimatablePropertyRegistry& registry)
    {
        // --- Transform (local space) ---
        registry.Register<TransformComponent, glm::vec3>("Transform.Position", [](const TransformComponent& transform) { return transform.GetPosition(); }, [](TransformComponent& transform, const glm::vec3& value) { transform.SetPosition(value); });
        registry.Register<TransformComponent, glm::quat>("Transform.Rotation", [](const TransformComponent& transform) { return transform.GetRotation(); }, [](TransformComponent& transform, const glm::quat& value) { transform.SetRotation(value); });
        // Euler angles in radians: unlike Rotation, keys can turn more than half a turn (0 -> 2*pi spins once).
        registry.Register<TransformComponent, glm::vec3>("Transform.RotationEuler", [](const TransformComponent& transform) { return transform.GetRotationEuler(); }, [](TransformComponent& transform, const glm::vec3& value) { transform.SetRotationEuler(value); });
        registry.SetStored("Transform.RotationEuler", "Transform.Rotation");
        // The quaternion can't tell which Euler angles were there: they are given back first, then the exact rotation.
        registry.SetCompanion("Transform.Rotation", "Transform.RotationEuler");
        registry.Register<TransformComponent, glm::vec3>("Transform.Scale", [](const TransformComponent& transform) { return transform.GetScale(); }, [](TransformComponent& transform, const glm::vec3& value) { transform.SetScale(value); });

        // --- Lights ---
        RegisterLightColor<DirectionalLightComponent>(registry, "DirectionalLight");
        RegisterLightColor<PointLightComponent>(registry, "PointLight");
        registry.Register<PointLightComponent, float>("PointLight.Range", [](const PointLightComponent& light) { return light.Range; }, [](PointLightComponent& light, float value) { light.Range = value; });
        RegisterLightColor<SpotLightComponent>(registry, "SpotLight");
        registry.Register<SpotLightComponent, float>("SpotLight.Range", [](const SpotLightComponent& light) { return light.Range; }, [](SpotLightComponent& light, float value) { light.Range = value; });
        registry.Register<SpotLightComponent, float>("SpotLight.InnerConeAngle", [](const SpotLightComponent& light) { return light.InnerConeAngle; }, [](SpotLightComponent& light, float value) { light.InnerConeAngle = value; });
        registry.Register<SpotLightComponent, float>("SpotLight.OuterConeAngle", [](const SpotLightComponent& light) { return light.OuterConeAngle; }, [](SpotLightComponent& light, float value) { light.OuterConeAngle = value; });

        // --- Material: the Phong and the PBR ones ---
        RegisterMaterialField(registry, "Material.Ambient", &PhongMaterialData::Ambient);
        RegisterMaterialField(registry, "Material.Diffuse", &PhongMaterialData::Diffuse);
        RegisterMaterialField(registry, "Material.Specular", &PhongMaterialData::Specular);
        RegisterMaterialField(registry, "Material.Shininess", &PhongMaterialData::Shininess);
        RegisterMaterialField(registry, "Material.BaseColor", &PbrMaterialData::BaseColor);
        RegisterMaterialField(registry, "Material.Metallic", &PbrMaterialData::Metallic);
        RegisterMaterialField(registry, "Material.Roughness", &PbrMaterialData::Roughness);
        RegisterMaterialEmissive(registry);
        RegisterMaterialField(registry, "Material.EmissiveStrength", &PbrMaterialData::EmissiveStrength);

        // --- Camera ---
        registry.Register<CameraComponent, float>("Camera.FovY", [](const CameraComponent& camera) { return camera.GetFovY(); }, [](CameraComponent& camera, float value) { camera.SetPerspective(value, camera.GetNearClip(), camera.GetFarClip()); });
    }
}
