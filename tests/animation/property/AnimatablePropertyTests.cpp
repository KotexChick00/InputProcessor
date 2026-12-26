#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"

using namespace CoreEngine;

static void TestAnimatablePropertyRegistry()
{
    AnimatablePropertyRegistry& registry = AnimatablePropertyRegistry::GetInstance();
    for (const char* name :
         {"Transform.Position",
          "Transform.Rotation",
          "Transform.RotationEuler",
          "Transform.Scale",
          "DirectionalLight.Color",
          "DirectionalLight.Intensity",
          "PointLight.Color",
          "PointLight.Intensity",
          "PointLight.Range",
          "SpotLight.Color",
          "SpotLight.Intensity",
          "SpotLight.Range",
          "SpotLight.InnerConeAngle",
          "SpotLight.OuterConeAngle",
          "Material.Ambient",
          "Material.Diffuse",
          "Material.Specular",
          "Material.Shininess",
          "Camera.FovY"})
    {
        CHECK(registry.Find(name) != nullptr);
    }
    CHECK(registry.Find("Transform.Nope") == nullptr);
    CHECK(registry.FindAs<glm::vec3>("Transform.Position") != nullptr);
    CHECK(registry.FindAs<float>("Transform.Position") == nullptr);

    {
        Unique<Node> node = Node::Create("Prop");
        const TypedAnimatableProperty<glm::vec3>* position = registry.FindAs<glm::vec3>("Transform.Position");
        glm::vec3 value(0.f);
        CHECK(!position->IsAvailableOn(*node));
        CHECK(!position->Get(*node, value));
        CHECK(!position->Set(*node, {1.f, 2.f, 3.f}));

        node->AddComponent<TransformComponent>();
        CHECK(position->IsAvailableOn(*node));
        CHECK(position->Set(*node, {1.f, 2.f, 3.f}));
        CHECK(position->Get(*node, value));
        CHECK(Vec3Near(value, {1.f, 2.f, 3.f}));

        node->AddComponent<PointLightComponent>();
        CHECK(registry.FindAs<float>("PointLight.Intensity")->Set(*node, 4.f));
        CHECK(NearlyEqual(node->GetComponent<PointLightComponent>()->Intensity, 4.f));

        node->AddComponent<MeshMaterialComponent>();
        CHECK(registry.FindAs<ColorRGBA>("Material.Diffuse")->Set(*node, ColorRGBA(0.5f, 0.25f, 0.f)));
        CHECK(NearlyEqual(
            node->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->Diffuse.Green, 0.25f
        ));

        // CreateTrack builds a track of the property's type.
        Unique<IAnimationTrack> track = registry.Find("PointLight.Intensity")->CreateTrack("Lamp");
        CHECK(dynamic_cast<AnimationTrack<float>*>(track.get()) != nullptr);
        CHECK(track->GetTargetPath() == "Lamp");
        CHECK(track->GetProperty() == registry.Find("PointLight.Intensity"));
    }

    // A name can only be registered once; clients add their own properties.
    const auto getScale = [](const TransformComponent& transform) {
        return transform.GetScale().x;
    };
    const auto setScale = [](TransformComponent& transform, float value) {
        transform.SetScale(value);
    };
    CHECK((registry.Register<TransformComponent, float>("Transform.Position", getScale, setScale)) == nullptr);
    if (registry.Find("Test.UniformScale") == nullptr)
    {
        CHECK((registry.Register<TransformComponent, float>("Test.UniformScale", getScale, setScale)) != nullptr);
    }
    CHECK(registry.FindAs<float>("Test.UniformScale") != nullptr);
    ECS::Shutdown();
}

// The material properties work on the kind of material they are named after: on another kind they read zero and write
// nothing.
static void TestAnimatablePbrMaterial()
{
    const AnimatablePropertyRegistry& registry = AnimatablePropertyRegistry::GetInstance();
    {
        Unique<Node> node = Node::Create("Prop");
        auto* component = node->AddComponent<MeshMaterialComponent>();
        const auto& material = component->EmplaceMaterialData<PbrMaterialData>();
        const auto* baseColor = registry.FindAs<ColorRGBA>("Material.BaseColor");
        const auto* emissive = registry.FindAs<ColorRGBA>("Material.Emissive");
        const auto* metallic = registry.FindAs<float>("Material.Metallic");
        const auto* roughness = registry.FindAs<float>("Material.Roughness");
        const auto* emissiveStrength = registry.FindAs<float>("Material.EmissiveStrength");
        if (baseColor == nullptr || emissive == nullptr || metallic == nullptr || roughness == nullptr ||
            emissiveStrength == nullptr)
        {
            CHECK(!"a PBR property isn't registered");
            return;
        }

        CHECK(baseColor->Set(*node, ColorRGBA(0.5f, 0.25f, 0.f, 0.75f)));
        CHECK(NearlyEqual(material.BaseColor.Green, 0.25f) && NearlyEqual(material.BaseColor.Alpha, 0.75f));
        CHECK(emissive->Set(*node, ColorRGBA(0.f, 0.f, 2.f)) && NearlyEqual(material.Emissive.Blue, 2.f));
        CHECK(metallic->Set(*node, 0.25f) && NearlyEqual(material.Metallic, 0.25f));
        CHECK(roughness->Set(*node, 0.75f) && NearlyEqual(material.Roughness, 0.75f));
        CHECK(emissiveStrength->Set(*node, 5.f) && NearlyEqual(material.EmissiveStrength, 5.f));
        float value = 0.f;
        CHECK(roughness->Get(*node, value) && NearlyEqual(value, 0.75f));
        CHECK(registry.FindAs<float>("Material.Shininess")->Get(*node, value) && value == 0.f);

        component->EmplaceMaterialData<PhongMaterialData>();
        CHECK(metallic->Set(*node, 1.f) && metallic->Get(*node, value) && value == 0.f);
    }
    ECS::Shutdown();
}

// A material property can be added to a track only on a kind of material that has the field it is named after.
static void TestAnimatablePropertyOfOtherMaterial()
{
    const AnimatablePropertyRegistry& registry = AnimatablePropertyRegistry::GetInstance();
    {
        Unique<Node> node = Node::Create("Prop");
        auto* component = node->AddComponent<MeshMaterialComponent>();
        const auto isAvailable = [&](const char* name) {
            return registry.Find(name)->IsAvailableOn(*node);
        };

        component->EmplaceMaterialData<PbrMaterialData>();
        for (const char* name : {"Material.Ambient", "Material.Diffuse", "Material.Specular", "Material.Shininess"})
        {
            CHECK(!isAvailable(name));
        }
        CHECK(isAvailable("Material.BaseColor") && isAvailable("Material.Metallic"));

        component->EmplaceMaterialData<PhongMaterialData>();
        for (const char* name :
             {"Material.BaseColor", "Material.Metallic", "Material.Roughness", "Material.EmissiveStrength"})
        {
            CHECK(!isAvailable(name));
        }
        CHECK(isAvailable("Material.Diffuse") && isAvailable("Material.Shininess"));
        CHECK(isAvailable("Material.Emissive"));
        const auto* emissive = registry.FindAs<ColorRGBA>("Material.Emissive");
        CHECK(emissive->Set(*node, ColorRGBA(0.5f, 0.25f, 0.f)));
        CHECK(NearlyEqual(component->GetMaterialDataAs<PhongMaterialData>()->Emissive.Green, 0.25f));
        ColorRGBA value;
        CHECK(emissive->Get(*node, value) && NearlyEqual(value.Red, 0.5f));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetAnimatablePropertyTests()
{
    return {
        {"AnimatablePropertyRegistry", TestAnimatablePropertyRegistry},
        {"AnimatablePbrMaterial", TestAnimatablePbrMaterial},
        {"AnimatablePropertyOfOtherMaterial", TestAnimatablePropertyOfOtherMaterial},
    };
}
