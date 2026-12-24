// Headless test program for the animation system (Core/Systems/Animation/): key interpolation, tracks, the
// animatable property registry, clips, the Animator state machine (conditions, transitions, cross fade) and
// the AnimationSystem. No window or OpenGL context is needed.
//
// Usage:
//   test_animation            run every test
//   test_animation <filter>   run only tests whose name contains <filter> (e.g. "CrossFade")

#ifdef NDEBUG
    #undef NDEBUG
#endif

#include "ExitOnFailure.hpp"
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationClip.hpp>
#include <Systems/Animation/AnimationSystem.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Animation/Interpolation/KeyInterpolationFactory.hpp>
#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <Systems/Animation/StateMachine/Condition/GreaterCondition.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Script/ScriptSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Time/Time.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#include <vector>

using namespace CoreEngine;

// -----------------------------------------------------------------------------
// Minimal test harness
// -----------------------------------------------------------------------------

static int sChecks = 0;
static int sFailures = 0;

#define CHECK(expr)                                                                         \
    do                                                                                      \
    {                                                                                       \
        ++sChecks;                                                                          \
        if (!(expr))                                                                        \
        {                                                                                   \
            ++sFailures;                                                                    \
            std::cerr << "    FAILED: " #expr " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        }                                                                                   \
    } while (0)


static bool NearlyEqual(float a, float b, float epsilon = 1e-4f)
{
    return std::fabs(a - b) <= epsilon;
}

// The rotation came back: at most the last digit is another one (TransformComponent::SetRotation normalizes).
static bool IsSameTurn(const glm::quat& a, const glm::quat& b)
{
    const glm::vec4 difference(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-6f)));
}

static bool Vec3Near(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f)
{
    return glm::length(a - b) <= epsilon;
}

// -----------------------------------------------------------------------------
// Animation
// -----------------------------------------------------------------------------

static void TestKeyInterpolation()
{
    const IKeyInterpolation& step = KeyInterpolationFactory::Get(KeyInterpolationSpec::Step);
    const IKeyInterpolation& linear = KeyInterpolationFactory::Get(KeyInterpolationSpec::Linear);
    const IKeyInterpolation& easeIn = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseIn);
    const IKeyInterpolation& easeOut = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseOut);
    const IKeyInterpolation& easeInOut = KeyInterpolationFactory::Get(KeyInterpolationSpec::EaseInOut);

    // Step keeps the first key for the whole segment.
    CHECK(NearlyEqual(step.Evaluate(0.f), 0.f));
    CHECK(NearlyEqual(step.Evaluate(0.99f), 0.f));

    // The others go from 0 to 1.
    for (const IKeyInterpolation* interpolation : {&linear, &easeIn, &easeOut, &easeInOut})
    {
        CHECK(NearlyEqual(interpolation->Evaluate(0.f), 0.f));
        CHECK(NearlyEqual(interpolation->Evaluate(1.f), 1.f));
    }
    CHECK(NearlyEqual(linear.Evaluate(0.5f), 0.5f));
    CHECK(NearlyEqual(easeIn.Evaluate(0.5f), 0.125f));
    CHECK(NearlyEqual(easeOut.Evaluate(0.5f), 0.875f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.25f), 0.0625f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.5f), 0.5f));
    CHECK(NearlyEqual(easeInOut.Evaluate(0.75f), 0.9375f));

    // EaseInOut: both halves meet in the middle with the same slope (3).
    const float h = 1e-3f;
    const float leftSlope = (easeInOut.Evaluate(0.5f) - easeInOut.Evaluate(0.5f - h)) / h;
    const float rightSlope = (easeInOut.Evaluate(0.5f + h) - easeInOut.Evaluate(0.5f)) / h;
    CHECK(NearlyEqual(leftSlope, 3.f, 1e-2f));
    CHECK(NearlyEqual(rightSlope, 3.f, 1e-2f));
}

static void TestAnimationTrack()
{
    {
        Unique<Node> root = Node::Create("Root");
        TransformComponent* transform = root->AddComponent<TransformComponent>();

        AnimationClip clip("Move");
        AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("", "Transform.Position");
        CHECK(track != nullptr);
        CHECK(clip.AddTrack<float>("", "Transform.Position") == nullptr); // Not a float property
        CHECK(Vec3Near(track->Evaluate(1.f), glm::vec3(0.f)));           // No key yet
        CHECK(!track->Apply(*root, 0.f));

        // Keys are kept sorted.
        track->AddKey(3.f, {10.f, 0.f, 0.f});
        track->AddKey(1.f, {0.f, 0.f, 0.f});
        CHECK(track->GetKeyCount() == 2);
        CHECK(NearlyEqual(track->GetKeyTime(0), 1.f));
        CHECK(NearlyEqual(track->GetEndTime(), 3.f));

        // Clamped outside the keys, interpolated in between.
        CHECK(Vec3Near(track->Evaluate(0.f), {0.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(5.f), {10.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(2.f), {5.f, 0.f, 0.f}));
        track->SetKeyInterpolation(0, KeyInterpolationSpec::EaseIn);
        CHECK(Vec3Near(track->Evaluate(2.f), {1.25f, 0.f, 0.f}));
        track->SetKeyInterpolation(0, KeyInterpolationSpec::Step);
        CHECK(Vec3Near(track->Evaluate(2.99f), {0.f, 0.f, 0.f}));
        CHECK(Vec3Near(track->Evaluate(3.f), {10.f, 0.f, 0.f}));

        // Moving a key re-sorts the keys.
        const size_t moved = track->SetKeyTime(0, 4.f);
        CHECK(moved == 1);
        CHECK(NearlyEqual(track->GetKeyTime(0), 3.f));
        CHECK(NearlyEqual(track->GetEndTime(), 4.f));

        // RecordKey takes the current value and replaces the key at the same time.
        transform->SetPosition({7.f, 8.f, 9.f});
        CHECK(track->RecordKey(*root, 3.f, KeyInterpolationSpec::Linear));
        CHECK(track->GetKeyCount() == 2);
        CHECK(Vec3Near(track->GetKey(0).Value, {7.f, 8.f, 9.f}));

        // Apply writes the property: halfway between (7, 8, 9) at 3 s and (0, 0, 0) at 4 s.
        transform->SetPosition(glm::vec3(0.f));
        CHECK(track->Apply(*root, 3.5f));
        CHECK(Vec3Near(transform->GetPosition(), {3.5f, 4.f, 4.5f}));

        CHECK(track->FindKey(4.f) == 1);
        CHECK(track->FindKey(1.f) == IAnimationTrack::NoKey);
        CHECK(track->FindKey(3.99995f) == 1 && track->FindKey(4.00005f) == 1); // within epsilon on both sides
        CHECK(track->FindKey(3.999f) == IAnimationTrack::NoKey && track->FindKey(4.001f) == IAnimationTrack::NoKey);
        track->RemoveKey(0);
        CHECK(track->GetKeyCount() == 1);

        // A node without the component isn't written.
        Unique<Node> empty = Node::Create("Empty");
        CHECK(!track->Apply(*empty, 0.f));
        CHECK(!track->RecordKey(*empty, 0.f, KeyInterpolationSpec::Linear));
    }

    // Rotations are slerped: always unit length, constant angular speed.
    {
        AnimationClip clip;
        AnimationTrack<glm::quat>* rotation = clip.AddTrack<glm::quat>("", "Transform.Rotation");
        rotation->AddKey(0.f, glm::quat(1.f, 0.f, 0.f, 0.f));
        rotation->AddKey(1.f, glm::angleAxis(glm::radians(170.f), glm::vec3(0.f, 1.f, 0.f)));
        for (int step = 0; step <= 10; ++step)
        {
            const float time = static_cast<float>(step) / 10.f;
            CHECK(NearlyEqual(glm::length(rotation->Evaluate(time)), 1.f));
        }
        CHECK(NearlyEqual(glm::degrees(glm::angle(rotation->Evaluate(0.5f))), 85.f, 1e-2f));
    }
    ECS::Shutdown();
}

static void TestAnimatablePropertyRegistry()
{
    AnimatablePropertyRegistry& registry = AnimatablePropertyRegistry::GetInstance();
    for (const char* name : {"Transform.Position", "Transform.Rotation", "Transform.RotationEuler", "Transform.Scale", "DirectionalLight.Color", "DirectionalLight.Intensity", "PointLight.Color", "PointLight.Intensity", "PointLight.Range", "SpotLight.Color", "SpotLight.Intensity", "SpotLight.Range", "SpotLight.InnerConeAngle", "SpotLight.OuterConeAngle", "Material.Ambient", "Material.Diffuse", "Material.Specular", "Material.Shininess", "Camera.FovY"})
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
        CHECK(NearlyEqual(node->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->Diffuse.Green, 0.25f));

        // CreateTrack builds a track of the property's type.
        Unique<IAnimationTrack> track = registry.Find("PointLight.Intensity")->CreateTrack("Lamp");
        CHECK(dynamic_cast<AnimationTrack<float>*>(track.get()) != nullptr);
        CHECK(track->GetTargetPath() == "Lamp");
        CHECK(track->GetProperty() == registry.Find("PointLight.Intensity"));
    }

    // A name can only be registered once; clients add their own properties.
    const auto getScale = [](const TransformComponent& transform) { return transform.GetScale().x; };
    const auto setScale = [](TransformComponent& transform, float value) { transform.SetScale(value); };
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

// A material property can be added to a track only on the kind of material it is named after.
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
             {"Material.BaseColor",
              "Material.Metallic",
              "Material.Roughness",
              "Material.Emissive",
              "Material.EmissiveStrength"})
        {
            CHECK(!isAvailable(name));
        }
        CHECK(isAvailable("Material.Diffuse") && isAvailable("Material.Shininess"));
    }
    ECS::Shutdown();
}

static void TestAnimationClip()
{
    {
        Unique<Node> root = Node::Create("Root");
        Node* child = root->CreateChild("Child");
        Node* grand = child->CreateChild("Grand");
        TransformComponent* grandTransform = grand->AddComponent<TransformComponent>();

        CHECK(AnimationClip::ResolveTarget(*root, "") == root.get());
        CHECK(AnimationClip::ResolveTarget(*root, "Child") == child);
        CHECK(AnimationClip::ResolveTarget(*root, "Child/Grand") == grand);
        CHECK(AnimationClip::ResolveTarget(*root, "Child/Missing") == nullptr);

        AnimationClip clip("Wave", AnimationWrapMode::Loop);
        AnimationTrack<glm::vec3>* scale = clip.AddTrack<glm::vec3>("Child/Grand", "Transform.Scale");
        scale->AddKey(0.f, glm::vec3(1.f));
        scale->AddKey(2.f, glm::vec3(3.f));
        AnimationTrack<glm::vec3>* lost = clip.AddTrack<glm::vec3>("Nobody", "Transform.Scale");
        lost->AddKey(0.f, glm::vec3(5.f));
        CHECK(clip.AddTrack("", "Unknown.Property") == nullptr);
        CHECK(clip.AddTrack("Child/Grand", "Transform.Scale") == scale); // Already there
        CHECK(clip.FindTrack("Child/Grand", "Transform.Scale") == scale);
        CHECK(NearlyEqual(clip.GetDuration(), 2.f));

        // The track on a missing node is skipped.
        clip.Sample(*root, 1.f);
        CHECK(Vec3Near(grandTransform->GetScale(), glm::vec3(2.f)));

        // Wrap modes.
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 0.5f));
        clip.SetWrapMode(AnimationWrapMode::Once);
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 2.f));
        CHECK(NearlyEqual(clip.WrapTime(-1.f), 0.f));
        clip.SetWrapMode(AnimationWrapMode::PingPong);
        CHECK(NearlyEqual(clip.WrapTime(2.5f), 1.5f));
        CHECK(NearlyEqual(clip.WrapTime(4.5f), 0.5f));
        clip.SetLength(4.f);
        CHECK(NearlyEqual(clip.GetDuration(), 4.f));

        const uint64_t version = clip.GetVersion();
        CHECK(clip.RemoveTrack(lost));
        CHECK(clip.GetVersion() != version);
        CHECK(clip.GetTracks().size() == 1);
    }
    ECS::Shutdown();
}

static void TestAnimationClipTrackPath()
{
    {
        const Unique<Node> root = Node::Create("Root");
        const TransformComponent* arm = root->CreateChild("Arm")->AddComponent<TransformComponent>();
        const TransformComponent* leg = root->CreateChild("Leg")->AddComponent<TransformComponent>();
        AnimationClip clip;
        AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("Arm", "Transform.Position");
        track->AddKey(1.f, glm::vec3(3.f));

        const uint64_t version = clip.GetVersion();
        CHECK(clip.SetTrackPath(track, "Leg"));
        CHECK(track->GetTargetPath() == "Leg" && clip.GetVersion() != version);
        CHECK(
            clip.FindTrack("Leg", "Transform.Position") == track &&
            clip.FindTrack("Arm", "Transform.Position") == nullptr
        );
        clip.Sample(*root, 1.f);
        CHECK(track->GetKeyCount() == 1 && Vec3Near(leg->GetPosition(), glm::vec3(3.f)));
        CHECK(Vec3Near(arm->GetPosition(), glm::vec3(0.f)));

        // Refused: a track of another clip, and a path that has a track of this property
        AnimationClip other;
        const IAnimationTrack* foreign = other.AddTrack("Arm", "Transform.Position");
        const IAnimationTrack* second = clip.AddTrack("Arm", "Transform.Position");
        const uint64_t unchanged = clip.GetVersion();
        CHECK(!clip.SetTrackPath(foreign, "Body") && !clip.SetTrackPath(nullptr, "Body"));
        CHECK(!clip.SetTrackPath(second, "Leg"));
        CHECK(foreign->GetTargetPath() == "Arm" && second->GetTargetPath() == "Arm" && clip.GetVersion() == unchanged);

        // Another property may have the same path
        CHECK(clip.SetTrackPath(clip.AddTrack("Arm", "Transform.Scale"), "Leg"));
    }
    ECS::Shutdown();
}

// A copy has everything of the track, and any difference shows.
template <typename T>
static void CheckTrackClone(std::string_view property, const T& first, const T& second)
{
    AnimationClip clip;
    AnimationTrack<T>* track = clip.AddTrack<T>("Body/Arm", property);
    CHECK(track != nullptr);
    if (track == nullptr)
    {
        return;
    }
    CHECK(track->Clone()->IsSameAs(*track)); // Without keys
    track->AddKey(0.25f, first, KeyInterpolationSpec::EaseIn);
    track->AddKey(1.f, second, KeyInterpolationSpec::Step);
    const Unique<IAnimationTrack> clone = track->Clone();
    CHECK(clone->IsSameAs(*track) && track->IsSameAs(*clone));
    const auto* keys = dynamic_cast<const AnimationTrack<T>*>(clone.get());
    CHECK(keys != nullptr && keys->GetKeyCount() == 2);
    if (keys != nullptr && keys->GetKeyCount() == 2)
    {
        CHECK(keys->GetKey(0).Value == first && keys->GetKey(1).Value == second);
        CHECK(keys->GetKeyTime(0) == 0.25f && keys->GetKeyInterpolation(0) == KeyInterpolationSpec::EaseIn);
    }
    CHECK(clone->GetTargetPath() == "Body/Arm" && clone->GetProperty() == track->GetProperty());

    // One difference at a time. The copy the track is compared with never changes.
    track->SetKeyValue(1, first);
    CHECK(!clone->IsSameAs(*track));
    track->SetKeyValue(1, second);
    CHECK(clone->IsSameAs(*track));
    track->SetKeyInterpolation(0, KeyInterpolationSpec::Linear);
    CHECK(!clone->IsSameAs(*track));
    track->SetKeyInterpolation(0, KeyInterpolationSpec::EaseIn);
    CHECK(clone->IsSameAs(*track));
    track->SetKeyTime(1, 1.001f);
    CHECK(!clone->IsSameAs(*track));
    track->SetKeyTime(1, 1.f);
    CHECK(clone->IsSameAs(*track));
    track->AddKey(2.f, second);
    CHECK(!clone->IsSameAs(*track));
    track->RemoveKey(2);
    CHECK(clone->IsSameAs(*track));
    CHECK(clip.SetTrackPath(track, "Body/Leg"));
    CHECK(!clone->IsSameAs(*track));
}

static void TestAnimationTrackClone()
{
    AnimatablePropertyRegistry::GetInstance().Register<TransformComponent, bool>(
        "Test.IsRaised",
        [](const TransformComponent& transform) { return transform.GetPosition().y > 0.f; },
        [](TransformComponent& transform, bool value) { transform.SetPosition({0.f, value ? 1.f : 0.f, 0.f}); }
    );
    CheckTrackClone<glm::vec3>("Transform.Position", {1.f, 2.f, 3.f}, {1.f, 2.f, 3.001f});
    CheckTrackClone<glm::quat>("Transform.Rotation", {1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f});
    CheckTrackClone<bool>("Test.IsRaised", true, false);
    CheckTrackClone<ColorRGBA>("PointLight.Color", {1.f, 0.f, 0.f, 1.f}, {1.f, 0.f, 0.f, 0.5f});
    CheckTrackClone<float>("PointLight.Range", 1.f, 2.f);

    // The same path and no keys, but another property: of the same type, and of another one
    AnimationClip clip;
    const IAnimationTrack* position = clip.AddTrack("Arm", "Transform.Position");
    CHECK(!position->IsSameAs(*clip.AddTrack("Arm", "Transform.Scale")));
    CHECK(!position->IsSameAs(*clip.AddTrack("Arm", "Transform.Rotation")));
}

static void TestAnimationClipSetTracks()
{
    AnimationClip clip("Walk");
    clip.AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(1.f, glm::vec3(3.f));
    AnimationClip other("Run");
    other.AddTrack<glm::vec3>("Leg", "Transform.Scale")->AddKey(2.f, glm::vec3(2.f));
    other.AddTrack("Leg", "Transform.Position");
    std::vector<Unique<IAnimationTrack>> tracks;
    for (const Unique<IAnimationTrack>& track : other.GetTracks())
    {
        tracks.push_back(track->Clone());
    }

    const uint64_t version = clip.GetVersion();
    clip.SetTracks(std::move(tracks));
    CHECK(clip.GetTracks().size() == 2 && clip.GetVersion() != version && NearlyEqual(clip.GetDuration(), 2.f));
    CHECK(
        clip.FindTrack("Leg", "Transform.Scale") != nullptr && clip.FindTrack("Arm", "Transform.Position") == nullptr
    );
    CHECK(other.GetTracks().size() == 2);
    clip.SetTracks({});
    CHECK(clip.GetTracks().empty() && clip.GetDuration() == 0.f);
}

// An Int is compared as an integer: as a float, 16777217 is 16777216.
static void TestAnimatorIntComparisons()
{
    const Unique<IAnimatorCondition> equals =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::Equals, "Score", 16777216.f);
    const Unique<IAnimatorCondition> notEqual =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::NotEqual, "Score", 16777216.f);
    CHECK(equals->Evaluate(AnimatorParameterValue::MakeInt(16777216)));
    CHECK(!notEqual->Evaluate(AnimatorParameterValue::MakeInt(16777216)));
    CHECK(!equals->Evaluate(AnimatorParameterValue::MakeInt(16777217)));
    CHECK(notEqual->Evaluate(AnimatorParameterValue::MakeInt(16777217)));
    const Unique<IAnimatorCondition> greater =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::Greater, "Score", 16777216.f);
    CHECK(!greater->Evaluate(AnimatorParameterValue::MakeInt(16777216)));
    CHECK(greater->Evaluate(AnimatorParameterValue::MakeInt(16777217)));
    const Unique<IAnimatorCondition> less =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Score", -16777216.f);
    CHECK(!less->Evaluate(AnimatorParameterValue::MakeInt(-16777216)));
    CHECK(less->Evaluate(AnimatorParameterValue::MakeInt(-16777217)));
    // A threshold that is no integer equals no Int.
    equals->SetThreshold(2.5f);
    CHECK(
        !equals->Evaluate(AnimatorParameterValue::MakeInt(2)) && !equals->Evaluate(AnimatorParameterValue::MakeInt(3))
    );
}

static void TestAnimatorConditions()
{
    const Unique<IAnimatorCondition> greater = AnimatorConditionFactory::Create(AnimatorConditionSpec::Greater, "Speed", 0.1f);
    CHECK(dynamic_cast<GreaterCondition*>(greater.get()) != nullptr);
    CHECK(greater->GetSpec() == AnimatorConditionSpec::Greater);
    CHECK(greater->GetParameter() == "Speed");
    CHECK(greater->Evaluate(AnimatorParameterValue::MakeFloat(0.5f)));
    CHECK(!greater->Evaluate(AnimatorParameterValue::MakeFloat(0.1f)));

    const Unique<IAnimatorCondition> less = AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Lives", 2.f);
    CHECK(less->Evaluate(AnimatorParameterValue::MakeInt(1)));
    CHECK(!less->Evaluate(AnimatorParameterValue::MakeInt(2)));

    const Unique<IAnimatorCondition> equals = AnimatorConditionFactory::Create(AnimatorConditionSpec::Equals, "Weapon", 3.f);
    CHECK(equals->Evaluate(AnimatorParameterValue::MakeInt(3)));
    CHECK(!equals->Evaluate(AnimatorParameterValue::MakeFloat(3.1f)));
    const Unique<IAnimatorCondition> notEqual = AnimatorConditionFactory::Create(AnimatorConditionSpec::NotEqual, "Weapon", 3.f);
    CHECK(notEqual->Evaluate(AnimatorParameterValue::MakeInt(4)));
    CHECK(!notEqual->Evaluate(AnimatorParameterValue::MakeInt(3)));

    const Unique<IAnimatorCondition> ifTrue = AnimatorConditionFactory::Create(AnimatorConditionSpec::If, "Grounded");
    const Unique<IAnimatorCondition> ifNot = AnimatorConditionFactory::Create(AnimatorConditionSpec::IfNot, "Grounded");
    CHECK(ifTrue->Evaluate(AnimatorParameterValue::MakeBool(true)));
    CHECK(!ifTrue->Evaluate(AnimatorParameterValue::MakeTrigger())); // A trigger starts unset
    CHECK(ifNot->Evaluate(AnimatorParameterValue::MakeBool(false)));

    // Transitions: all conditions must pass, plus the exit time.
    AnimatorController controller;
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    std::vector<AnimatorParameterValue> values = {AnimatorParameterValue::MakeFloat(1.f)};
    AnimatorTransition transition(0);
    CHECK(!transition.IsValid()); // Neither conditions nor exit time: never fires
    CHECK(!transition.CanFire(controller, values, 0.f, 1.f, false));
    transition.AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.5f);
    CHECK(transition.CanFire(controller, values, 0.f, 0.1f, false));
    values[0].Float = 0.f;
    CHECK(!transition.CanFire(controller, values, 0.f, 0.1f, false));
    transition.RemoveCondition(0);

    transition.HasExitTime = true;
    transition.ExitTime = 0.5f; // Looping: once per loop
    CHECK(!transition.CanFire(controller, values, 0.3f, 0.45f, true));
    CHECK(transition.CanFire(controller, values, 0.45f, 0.55f, true));
    CHECK(transition.CanFire(controller, values, 1.45f, 1.55f, true));
    CHECK(!transition.CanFire(controller, values, 1.55f, 1.6f, true));
    transition.ExitTime = 1.5f; // From 1 up: only once
    CHECK(transition.CanFire(controller, values, 1.45f, 1.55f, true));
    CHECK(!transition.CanFire(controller, values, 2.45f, 2.55f, true));
    transition.ExitTime = 1.f; // Not looping: from the end on
    CHECK(!transition.CanFire(controller, values, 0.8f, 0.9f, false));
    CHECK(transition.CanFire(controller, values, 1.2f, 1.3f, false));

    // A condition on an unknown parameter fails.
    transition.AddCondition(AnimatorConditionSpec::If, "Missing");
    CHECK(!transition.CanFire(controller, values, 1.2f, 1.3f, false));
}

// Idle (loop, x = 0) <-> Run (loop, x from 10 to 20 in 1 s) on Speed, Any State -> Jump (once, 0.5 s, x = 100) on
// the Jump trigger, Jump -> Idle at its end. Every transition is instant.
static Shared<AnimatorController> MakeLocomotionController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Locomotion");
    controller->AddParameter("Speed", AnimatorParameterSpec::Float);
    controller->AddParameter("Jump", AnimatorParameterSpec::Trigger);

    const auto makeClip = [&](const char* name, AnimationWrapMode wrapMode, float from, float to, float duration)
    {
        Shared<AnimationClip> clip = controller->CreateClip(name, wrapMode);
        AnimationTrack<glm::vec3>* track = clip->AddTrack<glm::vec3>("", "Transform.Position");
        track->AddKey(0.f, {from, 0.f, 0.f});
        track->AddKey(duration, {to, 0.f, 0.f});
        return clip;
    };
    controller->AddState("Idle", makeClip("Idle", AnimationWrapMode::Loop, 0.f, 0.f, 1.f));
    controller->AddState("Run", makeClip("Run", AnimationWrapMode::Loop, 10.f, 20.f, 1.f));
    controller->AddState("Jump", makeClip("Jump", AnimationWrapMode::Once, 100.f, 100.f, 0.5f));

    AnimatorTransition* toRun = controller->AddTransition(0, 1);
    toRun->Duration = 0.f;
    toRun->AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.1f);
    AnimatorTransition* toIdle = controller->AddTransition(1, 0);
    toIdle->Duration = 0.f;
    toIdle->AddCondition(AnimatorConditionSpec::Less, "Speed", 0.1f);
    AnimatorTransition* jump = controller->AddAnyStateTransition(2);
    jump->Duration = 0.f;
    jump->AddCondition(AnimatorConditionSpec::If, "Jump");
    AnimatorTransition* land = controller->AddTransition(2, 0);
    land->Duration = 0.f;
    land->HasExitTime = true;
    land->ExitTime = 1.f;
    return controller;
}

static void TestAnimatorStateMachine()
{
    {
        Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakeLocomotionController());
        AnimationSystem system;
        const auto step = [&](int count)
        {
            for (int i = 0; i < count; ++i)
            {
                system.OnFixedUpdate(0.02f);
            }
            system.OnUpdate(0.f);
        };

        // PlayOnStart: the default state plays from the first update.
        step(1);
        CHECK(animator->IsPlaying());
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // Speed > 0.1: Idle -> Run, whose clip then plays from 0.
        CHECK(animator->SetFloat("Speed", 1.f));
        step(1);
        CHECK(animator->GetCurrentStateName() == "Run");
        step(25);
        CHECK(NearlyEqual(transform->GetPosition().x, 15.f, 1e-2f));

        // Unknown name or wrong type.
        CHECK(!animator->SetFloat("Nope", 1.f));
        CHECK(!animator->SetBool("Speed", true));

        // The trigger goes through Any State (checked first) and is consumed.
        CHECK(animator->SetTrigger("Jump"));
        CHECK(animator->GetBool("Jump"));
        step(1);
        CHECK(animator->GetCurrentStateName() == "Jump");
        CHECK(!animator->GetBool("Jump"));
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f));

        // Exit time 1 on the 0.5 s Once clip: back to Idle at its end.
        animator->SetFloat("Speed", 0.f);
        step(24);
        CHECK(animator->GetCurrentStateName() == "Jump");
        step(2);
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // Play(name) switches at once.
        CHECK(animator->Play("Run"));
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));
        CHECK(!animator->Play("Fly"));

        // Paused: the properties aren't written...
        animator->Pause();
        transform->SetPosition({-1.f, 0.f, 0.f});
        step(5);
        CHECK(NearlyEqual(transform->GetPosition().x, -1.f));
        // ...except once after SetTime.
        animator->SetTime(0.5f);
        step(1);
        CHECK(NearlyEqual(transform->GetPosition().x, 15.f));
        transform->SetPosition({-1.f, 0.f, 0.f});
        step(1);
        CHECK(NearlyEqual(transform->GetPosition().x, -1.f));

        // Stop: default state, default values, paused.
        animator->SetFloat("Speed", 3.f);
        animator->Stop();
        step(1);
        CHECK(!animator->IsPlaying());
        CHECK(animator->GetCurrentStateName() == "Idle");
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 0.f));
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));

        // A structural change rebinds, keeping the current state and the values.
        animator->Play();
        animator->SetFloat("Speed", 0.05f);
        animator->GetController()->AddParameter("Grounded", AnimatorParameterSpec::Bool);
        step(1);
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 0.05f));
        CHECK(animator->SetBool("Grounded", true));
        CHECK(animator->GetCurrentStateName() == "Idle");
    }

    // Removing a state drops the transitions to it and shifts the indices.
    {
        Shared<AnimatorController> controller = MakeLocomotionController();
        CHECK(controller->RenameParameter(0, "Velocity"));
        CHECK(controller->GetState(0)->Transitions[0].GetConditions()[0]->GetParameter() == "Velocity");
        CHECK(!controller->RenameParameter(0, "Jump")); // Taken
        CHECK(controller->RemoveState(0));             // Idle
        CHECK(controller->GetStates().size() == 2);
        CHECK(controller->GetDefaultState() == 0);
        CHECK(controller->GetState(0)->Name == "Run");
        CHECK(controller->GetState(0)->Transitions.empty()); // Run -> Idle is gone
        CHECK(controller->GetState(1)->Transitions.empty()); // Jump -> Idle too
        CHECK(controller->GetAnyStateTransitions()[0].TargetState == 1);
        CHECK(controller->GetClips().size() == 3);
        CHECK(controller->RemoveClip(controller->FindClip("Run").get()));
        CHECK(controller->GetState(0)->Clip == nullptr);
    }
    ECS::Shutdown();
}

// Steps the way the Application does: fixed steps, then one sample.
static void StepAnimators(int count)
{
    AnimationSystem system;
    for (int i = 0; i < count; ++i)
    {
        system.OnFixedUpdate(0.02f);
    }
    system.OnUpdate(0.f);
}

// Grow (scale 2) and Idle (x = 3): each state animates a property the other one doesn't.
static Shared<AnimatorController> MakePosesController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Poses");
    const Shared<AnimationClip> grow = controller->CreateClip("Grow", AnimationWrapMode::Loop);
    grow->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.f, glm::vec3(2.f));
    const Shared<AnimationClip> idle = controller->CreateClip("Idle", AnimationWrapMode::Loop);
    idle->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {3.f, 0.f, 0.f});
    controller->AddState("Grow", grow);
    controller->AddState("Idle", idle);
    return controller;
}

// Stop gives every property the animator wrote to the value it had before, also the ones of a state left long ago.
static void TestAnimatorStopGivesValuesBack()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({100.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakePosesController());

        animator->Play();
        StepAnimators(1);
        CHECK(Vec3Near(transform->GetScale(), glm::vec3(2.f)));
        CHECK(animator->Play("Idle"));
        StepAnimators(1);
        CHECK(NearlyEqual(transform->GetPosition().x, 3.f));
        animator->Stop();
        StepAnimators(1);
        CHECK(!animator->IsPlaying() && animator->GetCurrentStateName() == "Grow");
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f));
        CHECK(Vec3Near(transform->GetScale(), glm::vec3(1.f)));

        // The next Stop gives back what was set in between, not the values of the first time.
        transform->SetPosition({50.f, 0.f, 0.f});
        CHECK(animator->Play("Idle"));
        StepAnimators(1);
        animator->Stop();
        StepAnimators(1);
        CHECK(NearlyEqual(transform->GetPosition().x, 50.f));
    }
    ECS::Shutdown();
}

// An animator that doesn't play leaves the node alone: one that never started, and a stopped one whose controller is
// edited.
static void TestAnimatorStoppedWritesNothing()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakePosesController());
        animator->SetPlayOnStart(false);
        StepAnimators(2);
        CHECK(Vec3Near(transform->GetScale(), glm::vec3(1.f)));

        animator->Stop();
        StepAnimators(1);
        animator->GetController()->AddParameter("Speed", AnimatorParameterSpec::Float);
        StepAnimators(1);
        CHECK(Vec3Near(transform->GetScale(), glm::vec3(1.f)));

        // A paused one still shows its pose after such an edit.
        animator->Play();
        StepAnimators(1);
        animator->Pause();
        CHECK(animator->Play("Idle"));
        animator->Pause();
        animator->GetController()->AddParameter("Grounded", AnimatorParameterSpec::Bool);
        StepAnimators(1);
        CHECK(NearlyEqual(transform->GetPosition().x, 3.f));
    }
    ECS::Shutdown();
}

// The Editor's clip preview: Stop gives back what the clips wrote, at once.
static void TestAnimatorStopAfterPreview()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({100.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakePosesController());
        animator->Pause();
        animator->PreviewClip(*animator->GetController()->FindClip("Idle"), 0.f);
        animator->PreviewClip(*animator->GetController()->FindClip("Grow"), 0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 3.f) && NearlyEqual(transform->GetScale().x, 2.f));
        animator->Stop();
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f) && NearlyEqual(transform->GetScale().x, 1.f));
    }
    ECS::Shutdown();
}

// Two properties of the same rotation: the second one is first written when the first has already turned the node.
static void TestAnimatorStopSharedRotation()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        const glm::quat before = glm::angleAxis(0.7f, glm::vec3(0.f, 0.f, 1.f));
        transform->SetRotation(before);
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Turns");
        const Shared<AnimationClip> euler = controller->CreateClip("Euler", AnimationWrapMode::Loop);
        euler->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.f, {0.f, 1.f, 0.f});
        const Shared<AnimationClip> quaternion = controller->CreateClip("Quaternion", AnimationWrapMode::Loop);
        quaternion->AddTrack<glm::quat>("", "Transform.Rotation")
            ->AddKey(0.f, glm::angleAxis(1.f, glm::vec3(1.f, 0.f, 0.f)));
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->PreviewClip(*euler, 0.f);
        animator->PreviewClip(*quaternion, 0.f);
        CHECK(std::fabs(glm::dot(transform->GetRotation(), before)) < 0.99f);
        animator->Stop();
        CHECK(IsSameTurn(transform->GetRotation(), before));
    }
    ECS::Shutdown();
}

// Euler keys recorded at a yaw of 0 and 120 degrees turn the node around its up axis, the short way of the angles.
static void TestAnimatorRecordEulerKeys()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Turns");
        const Shared<AnimationClip> clip = controller->CreateClip("Turn", AnimationWrapMode::Once);
        auto* track = clip->AddTrack<glm::vec3>("", "Transform.RotationEuler");
        CHECK(track->RecordKey(*root, 0.f, KeyInterpolationSpec::Linear));
        transform->SetRotationEuler({0.f, glm::radians(120.f), 0.f});
        CHECK(track->RecordKey(*root, 1.f, KeyInterpolationSpec::Linear));
        for (const float time : {0.25f, 0.5f})
        {
            CHECK(track->Apply(*root, time));
            CHECK(Vec3Near(transform->GetRotation() * glm::vec3(0.f, 1.f, 0.f), {0.f, 1.f, 0.f}));
        }
    }
    ECS::Shutdown();
}

// Stop gives back the Euler angles that were there, not only the rotation, whichever of the two kinds of track wrote.
static void TestAnimatorStopKeepsEulerAngles()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Turns");
        const Shared<AnimationClip> euler = controller->CreateClip("Euler", AnimationWrapMode::Loop);
        euler->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.f, {0.f, 1.f, 0.f});
        const Shared<AnimationClip> quaternion = controller->CreateClip("Quaternion", AnimationWrapMode::Loop);
        quaternion->AddTrack<glm::quat>("", "Transform.Rotation")
            ->AddKey(0.f, glm::angleAxis(1.f, glm::vec3(1.f, 0.f, 0.f)));
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        const glm::vec3 written(0.f, glm::radians(270.f), 0.f);
        for (const auto& order : {std::vector{euler}, std::vector{euler, quaternion}, std::vector{quaternion, euler}})
        {
            transform->SetRotationEuler(written);
            const glm::quat before = transform->GetRotation();
            for (const Shared<AnimationClip>& clip : order)
            {
                animator->PreviewClip(*clip, 0.f);
            }
            animator->Stop();
            CHECK(IsSameTurn(transform->GetRotation(), before));
            CHECK(Vec3Near(transform->GetRotationEuler(), written));
        }
    }
    ECS::Shutdown();
}

// A clip that holds the node at the given x, on the path from the animator's node.
static Shared<AnimatorController> MakeHoldController(const std::string& path, float x)
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Hold");
    const Shared<AnimationClip> clip = controller->CreateClip("Hold", AnimationWrapMode::Loop);
    clip->AddTrack<glm::vec3>(path, "Transform.Position")->AddKey(0.f, {x, 0.f, 0.f});
    controller->AddState("Hold", clip);
    return controller;
}

// Two animators drive one property: it gets back the value from before both, once neither holds it, whichever stops
// first.
static void TestAnimatorStopTwoAnimators()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        Node* arm = root->CreateChild("Arm");
        TransformComponent* transform = arm->AddComponent<TransformComponent>();
        AnimatorComponent* outer = root->AddComponent<AnimatorComponent>(MakeHoldController("Arm", 3.f));
        AnimatorComponent* inner = arm->AddComponent<AnimatorComponent>(MakeHoldController("", 4.f));
        const auto preview = [](AnimatorComponent& animator) {
            animator.PreviewClip(*animator.GetController()->FindClip("Hold"), 0.f);
        };
        for (const bool outerFirst : {true, false})
        {
            transform->SetPosition({100.f, 0.f, 0.f});
            preview(*outer);
            preview(*inner);
            (outerFirst ? outer : inner)->Stop();
            CHECK(transform->GetPosition().x == 4.f); // The other one still holds it
            (outerFirst ? inner : outer)->Stop();
            CHECK(transform->GetPosition().x == 100.f);
        }

        // One that goes without Stop doesn't keep the value from coming back.
        preview(*outer);
        preview(*inner);
        root->RemoveComponent<AnimatorComponent>();
        inner->Stop();
        CHECK(transform->GetPosition().x == 100.f);

        // Once nobody holds it, the next value is read again.
        transform->SetPosition({50.f, 0.f, 0.f});
        preview(*inner);
        inner->Stop();
        CHECK(transform->GetPosition().x == 50.f);
    }
    ECS::Shutdown();
}

// Euler angles lose digits near a yaw of 90 degrees: what Stop gives back must not come from them.
static void TestAnimatorStopExactRotation()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Turns");
        const Shared<AnimationClip> clip = controller->CreateClip("Turn", AnimationWrapMode::Loop);
        clip->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.f, {0.f, 1.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        for (const glm::vec3& degrees : {glm::vec3(0.f, 90.f, 0.f), glm::vec3(-150.f, -90.f, -30.f)})
        {
            transform->SetRotationEuler(glm::radians(degrees));
            const glm::quat before = transform->GetRotation();
            animator->PreviewClip(*clip, 0.f);
            CHECK(std::fabs(glm::dot(transform->GetRotation(), before)) < 0.99f);
            animator->Stop();
            CHECK(IsSameTurn(transform->GetRotation(), before));
        }
    }
    ECS::Shutdown();
}

// The pose can be taken off and put on again, for reading the scene in the middle of a preview.
static void TestAnimatorSwapSceneValues()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({100.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakePosesController());
        animator->SwapSceneValues(); // No pose yet
        CHECK(transform->GetPosition().x == 100.f && !animator->IsPosing());

        animator->Pause();
        animator->PreviewClip(*animator->GetController()->FindClip("Idle"), 0.f);
        const float posed = transform->GetPosition().x;
        CHECK(NearlyEqual(posed, 3.f));
        animator->SwapSceneValues();
        CHECK(transform->GetPosition().x == 100.f && animator->IsPosing());
        animator->SwapSceneValues();
        CHECK(transform->GetPosition().x == posed && animator->IsPosing());
        animator->Stop();
        CHECK(transform->GetPosition().x == 100.f && !animator->IsPosing());
    }
    // Two properties of the same rotation, whichever is written first
    for (const bool eulerFirst : {true, false})
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetRotationEuler({0.3f, 0.7f, -0.2f});
        const glm::quat before = transform->GetRotation();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Turns");
        const Shared<AnimationClip> clip = controller->CreateClip("Turn", AnimationWrapMode::Loop);
        const auto addEuler = [&clip]() {
            clip->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.f, {0.f, 1.f, 0.f});
        };
        if (eulerFirst)
        {
            addEuler();
        }
        clip->AddTrack<glm::quat>("", "Transform.Rotation")->AddKey(0.f, glm::angleAxis(1.f, glm::vec3(1.f, 0.f, 0.f)));
        if (!eulerFirst)
        {
            addEuler();
        }
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->PreviewClip(*clip, 0.f);
        const glm::quat posed = transform->GetRotation();
        for (int i = 0; i < 3; ++i)
        {
            animator->SwapSceneValues();
            CHECK(IsSameTurn(transform->GetRotation(), before));
            animator->SwapSceneValues();
            CHECK(IsSameTurn(transform->GetRotation(), posed));
        }
        animator->Stop();
        CHECK(IsSameTurn(transform->GetRotation(), before));
    }
    {
        // A target that is gone, or lost the component, is left out
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        Node* arm = root->CreateChild("Arm");
        arm->AddComponent<TransformComponent>();
        Node* leg = root->CreateChild("Leg");
        leg->AddComponent<TransformComponent>()->SetPosition({5.f, 0.f, 0.f});
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Wave");
        const Shared<AnimationClip> wave = controller->CreateClip("Wave", AnimationWrapMode::Loop);
        wave->AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0.f, {3.f, 0.f, 0.f});
        wave->AddTrack<glm::vec3>("Leg", "Transform.Position")->AddKey(0.f, {4.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->PreviewClip(*wave, 0.f);
        root->DestroyChild(arm);
        TransformComponent* other = root->CreateChild("Arm")->AddComponent<TransformComponent>();
        other->SetPosition({7.f, 0.f, 0.f});
        leg->RemoveComponent<TransformComponent>();
        animator->SwapSceneValues();
        CHECK(other->GetPosition().x == 7.f && !leg->HasComponent<TransformComponent>());
        // It has one again: the value from before the animation still goes there
        const TransformComponent* added = leg->AddComponent<TransformComponent>();
        animator->Stop();
        CHECK(other->GetPosition().x == 7.f && added->GetPosition().x == 5.f);
    }
    ECS::Shutdown();
}

// A node destroyed while it was animated is left out, and the new node of the same name keeps its own values.
static void TestAnimatorStopWithoutTarget()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        Node* arm = root->CreateChild("Arm");
        arm->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Wave");
        const Shared<AnimationClip> wave = controller->CreateClip("Wave", AnimationWrapMode::Loop);
        wave->AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0.f, {3.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->PreviewClip(*wave, 0.f);
        root->DestroyChild(arm);
        TransformComponent* other = root->CreateChild("Arm")->AddComponent<TransformComponent>();
        other->SetPosition({7.f, 0.f, 0.f});
        animator->Stop();
        CHECK(NearlyEqual(other->GetPosition().x, 7.f));
    }
    ECS::Shutdown();
}

// The states left keep their identity when another one is removed, although their indices shift.
static void TestAnimatorRemoveState()
{
    {
        // The state an animator is in once the state called removed is gone, when it was in the one called current.
        const auto stateAfter = [](const char* current, const char* removed) {
            const Unique<Node> root = Node::Create("Hero");
            root->AddComponent<TransformComponent>();
            const Shared<AnimatorController> controller = MakeLocomotionController();
            AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
            AnimationSystem system;
            CHECK(animator->Play(current));
            animator->Pause();
            animator->SetTime(0.25f);
            CHECK(controller->RemoveState(controller->FindState(removed)));
            system.OnFixedUpdate(0.02f); // Rebinds
            // The time goes on in a state that is still there; another one starts at 0.
            CHECK(
                NearlyEqual(animator->GetCurrentStateTime(), animator->GetCurrentStateName() == current ? 0.25f : 0.f)
            );
            return animator->GetCurrentStateName();
        };
        CHECK(stateAfter("Run", "Idle") == "Run");
        CHECK(stateAfter("Jump", "Idle") == "Jump");
        CHECK(stateAfter("Idle", "Jump") == "Idle");
        // The current state itself goes: back to the default one.
        CHECK(stateAfter("Run", "Run") == "Idle");
        CHECK(stateAfter("Idle", "Idle") == "Run");

        // An id finds its state wherever it moved to, and no later state takes the id of a removed one.
        const Shared<AnimatorController> controller = MakeLocomotionController();
        const size_t idle = controller->GetState(0)->Id;
        const size_t jump = controller->GetState(2)->Id;
        CHECK(controller->RemoveState(0));
        CHECK(controller->FindStateById(jump) == 1);
        controller->AddState("Fall");
        CHECK(controller->FindStateById(idle) == AnimatorController::NoIndex);
    }
    ECS::Shutdown();
}

static void TestAnimatorSetParameter()
{
    {
        Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        Shared<AnimatorController> controller = MakeLocomotionController();
        controller->AddParameter("Count", AnimatorParameterSpec::Int);
        controller->AddParameter("Grounded", AnimatorParameterSpec::Bool);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;
        system.OnUpdate(0.f); // Binds the controller: the animator now holds its parameter values

        // One call for every type, as the Animator panel edits a parameter
        CHECK(animator->SetParameter("Speed", AnimatorParameterValue::MakeFloat(2.5f)));
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 2.5f));
        CHECK(animator->SetParameter("Count", AnimatorParameterValue::MakeInt(7)));
        CHECK(animator->GetInt("Count") == 7);
        CHECK(animator->SetParameter("Grounded", AnimatorParameterValue::MakeBool(true)));
        CHECK(animator->GetBool("Grounded"));

        // A trigger is set when Bool is true, reset when it is false
        AnimatorParameterValue trigger = AnimatorParameterValue::MakeTrigger();
        trigger.Bool = true;
        CHECK(animator->SetParameter("Jump", trigger));
        CHECK(animator->GetBool("Jump"));
        trigger.Bool = false;
        CHECK(animator->SetParameter("Jump", trigger));
        CHECK(!animator->GetBool("Jump"));

        // Unknown name or another type
        CHECK(!animator->SetParameter("Nope", AnimatorParameterValue::MakeFloat(1.f)));
        CHECK(!animator->SetParameter("Speed", AnimatorParameterValue::MakeBool(true)));
        CHECK(NearlyEqual(animator->GetFloat("Speed"), 2.5f));
    }
    ECS::Shutdown();
}

static void TestAnimatorCrossFade()
{
    {
        Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Fade");
        // A: x = 0 and scale 2 (only in A). B: x = 10 and the light's intensity 5 (only in B).
        Shared<AnimationClip> a = controller->CreateClip("A");
        a->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, glm::vec3(0.f));
        a->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.f, glm::vec3(2.f));
        a->SetLength(1.f);
        Shared<AnimationClip> b = controller->CreateClip("B");
        b->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {10.f, 0.f, 0.f});
        b->AddTrack<float>("Lamp", "PointLight.Intensity")->AddKey(0.f, 5.f);
        b->SetLength(1.f);
        controller->AddState("A", a);
        controller->AddState("B", b);

        Unique<Node> root = Node::Create("Root");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        PointLightComponent* light = root->CreateChild("Lamp")->AddComponent<PointLightComponent>(ColorRGBA(1.f, 1.f, 1.f), 1.f);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;
        system.OnFixedUpdate(0.02f);
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(transform->GetScale().x, 2.f));

        CHECK(animator->CrossFade("B", 0.2f));
        CHECK(animator->IsInTransition());
        CHECK(animator->GetNextState() == 1);

        // Halfway through: the shared track is mixed, the light fades from the value it had (1), the track only in
        // A keeps playing A.
        for (int i = 0; i < 5; ++i)
        {
            system.OnFixedUpdate(0.02f);
        }
        system.OnUpdate(0.f);
        CHECK(NearlyEqual(animator->GetTransitionProgress(), 0.5f, 1e-3f));
        CHECK(NearlyEqual(transform->GetPosition().x, 5.f, 1e-3f));
        CHECK(NearlyEqual(light->Intensity, 3.f, 1e-3f));
        CHECK(NearlyEqual(transform->GetScale().x, 2.f));
        // What is left of the frame after the fixed steps moves the blend on smoothly; its real time must not matter.
        Time::GetInstance()->SetFixedRemainder(0.02f);
        system.OnUpdate(0.5f);
        CHECK(NearlyEqual(transform->GetPosition().x, 6.f, 1e-3f));
        Time::GetInstance()->SetFixedRemainder(0.f);

        // At the end, the destination becomes the current state.
        for (int i = 0; i < 6; ++i)
        {
            system.OnFixedUpdate(0.02f);
        }
        system.OnUpdate(0.f);
        CHECK(!animator->IsInTransition());
        CHECK(animator->GetCurrentStateName() == "B");
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));
        CHECK(NearlyEqual(light->Intensity, 5.f));
    }
    ECS::Shutdown();
}

// A character halfway through a one second crossfade from A (x = 100) to B (x = 200, and only B animates the lamp).
struct CrossFadeRig
{
    Unique<Node> Root = Node::Create("Hero");
    TransformComponent* Transform = Root->AddComponent<TransformComponent>();
    PointLightComponent* Lamp =
        Root->CreateChild("Lamp")->AddComponent<PointLightComponent>(ColorRGBA(1.f, 1.f, 1.f), 1.f);
    Shared<AnimatorController> Controller = std::make_shared<AnimatorController>("Fade");
    AnimatorComponent* Animator = nullptr;
    AnimationSystem System;

    CrossFadeRig()
    {
        Controller->AddParameter("Go", AnimatorParameterSpec::Trigger);
        float x = 0.f;
        for (const char* name : {"Other", "A", "B", "C"})
        {
            const Shared<AnimationClip> clip = Controller->CreateClip(name, AnimationWrapMode::Loop);
            clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {x, 0.f, 0.f});
            clip->SetLength(1.f);
            Controller->AddState(name, clip);
            x += 100.f;
        }
        Controller->FindClip("B")->AddTrack<float>("Lamp", "PointLight.Intensity")->AddKey(0.f, 5.f);
        Controller->SetDefaultState(1);
        AnimatorTransition* transition = Controller->AddTransition(1, 2);
        transition->Duration = 1.f;
        transition->AddCondition(AnimatorConditionSpec::If, "Go");
        Controller->AddTransition(3, 0);

        Animator = Root->AddComponent<AnimatorComponent>(Controller);
        Step(1);
        Animator->SetTrigger("Go");
        Step(1 + 25);
    }

    void Step(int count)
    {
        for (int i = 0; i < count; ++i)
        {
            System.OnFixedUpdate(0.02f);
        }
        System.OnUpdate(0.f);
    }

    // The crossfade from A to B is at progress, and so is what it shows.
    bool IsFadingAt(float progress) const
    {
        return Animator->IsInTransition() && Animator->GetCurrentStateName() == "A" &&
            Controller->GetState(Animator->GetNextState())->Name == "B" &&
            NearlyEqual(Animator->GetTransitionProgress(), progress, 1e-3f) &&
            NearlyEqual(Transform->GetPosition().x, 100.f + 100.f * progress, 0.1f) &&
            NearlyEqual(Lamp->Intensity, 1.f + 4.f * progress, 1e-2f);
    }
};

// A crossfade goes on when the controller changes, as long as the state it leads to is there.
static void TestAnimatorChangeDuringCrossFade()
{
    using Change = void (*)(AnimatorController&);
    // Nothing of A, B or the transition between them
    const Change unrelatedChanges[] = {
        [](AnimatorController& controller) { controller.RemoveState(controller.FindState("Other")); }, // Shifts A and B
        [](AnimatorController& controller) { controller.RemoveState(controller.FindState("C")); },
        [](AnimatorController& controller) { controller.AddState("New"); },
        [](AnimatorController& controller) { controller.AddParameter("New", AnimatorParameterSpec::Bool); },
        [](AnimatorController& controller) { controller.RemoveClip(controller.FindClip("C").get()); },
        [](AnimatorController& controller) { controller.RemoveTransition(controller.FindState("C"), 0); },
    };
    for (const Change change : unrelatedChanges)
    {
        for (const bool isPaused : {false, true})
        {
            CrossFadeRig rig;
            CHECK(rig.IsFadingAt(0.5f));
            if (isPaused)
            {
                rig.Animator->Pause();
            }
            change(*rig.Controller);
            rig.Step(10);
            CHECK(rig.IsFadingAt(isPaused ? 0.5f : 0.7f));
            // The Editor finds the arrow to highlight with these two.
            CHECK(rig.Animator->GetTransitionSource() == rig.Controller->FindState("A"));
            CHECK(rig.Animator->GetTransitionIndex() == 0);

            rig.Animator->Play();
            rig.Step(30);
            CHECK(!rig.Animator->IsInTransition());
            CHECK(rig.Animator->GetCurrentStateName() == "B");
            CHECK(NearlyEqual(rig.Transform->GetPosition().x, 200.f));
            CHECK(NearlyEqual(rig.Lamp->Intensity, 5.f));
        }
    }

    // The transition itself goes: the crossfade it started still ends, but no arrow stands for it.
    {
        CrossFadeRig rig;
        CHECK(rig.Controller->RemoveTransition(rig.Controller->FindState("A"), 0));
        rig.Step(10);
        CHECK(rig.IsFadingAt(0.7f));
        CHECK(rig.Animator->GetTransitionSource() == AnimatorController::NoIndex);
        CHECK(rig.Animator->GetTransitionIndex() == AnimatorController::NoIndex);
    }
    // The state it comes from goes: straight to the other one, whose time goes on.
    {
        CrossFadeRig rig;
        CHECK(rig.Controller->RemoveState(rig.Controller->FindState("A")));
        rig.Step(10);
        CHECK(!rig.Animator->IsInTransition());
        CHECK(rig.Animator->GetCurrentStateName() == "B");
        CHECK(NearlyEqual(rig.Animator->GetCurrentStateTime(), 0.7f, 1e-3f));
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 200.f));
    }
    // The state it leads to goes: back to the one it comes from.
    {
        CrossFadeRig rig;
        CHECK(rig.Controller->RemoveState(rig.Controller->FindState("B")));
        rig.Step(10);
        CHECK(!rig.Animator->IsInTransition());
        CHECK(rig.Animator->GetCurrentStateName() == "A");
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 100.f));
    }
    // The clip it leads to goes: its tracks are destroyed and must not be read any more.
    {
        CrossFadeRig rig;
        CHECK(rig.Controller->RemoveClip(rig.Controller->FindClip("B").get()));
        rig.Step(10);
        CHECK(rig.Animator->IsInTransition());
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 100.f));
    }
    ECS::Shutdown();
}

// A CrossFade called while another one runs fades from the pose on screen: nothing jumps to the end of the first one.
static void TestAnimatorCrossFadeInterrupted()
{
    // The rig is halfway from A (x = 100) to B (x = 200), the lamp at 3 on its way from 1 to 5. C is at x = 300 and
    // doesn't animate the lamp.
    {
        CrossFadeRig rig;
        CHECK(rig.IsFadingAt(0.5f));
        CHECK(rig.Animator->CrossFade("C", 1.f));
        rig.Step(1);
        CHECK(rig.Animator->IsInTransition());
        CHECK(rig.Controller->GetState(rig.Animator->GetNextState())->Name == "C");
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 150.f + 150.f * 0.02f, 0.1f));
        CHECK(NearlyEqual(rig.Lamp->Intensity, 3.f, 1e-2f));
        rig.Step(24);
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 225.f, 0.1f));

        // Interrupted a second time, from the pose between the first mix and C
        CHECK(rig.Animator->CrossFade("A", 1.f));
        rig.Step(1);
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 225.f - 125.f * 0.02f, 0.1f));
        rig.Step(60);
        CHECK(!rig.Animator->IsInTransition());
        CHECK(rig.Animator->GetCurrentStateName() == "A");
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 100.f));
        CHECK(NearlyEqual(rig.Lamp->Intensity, 3.f, 1e-2f));

        rig.Animator->Stop();
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 0.f));
        CHECK(NearlyEqual(rig.Lamp->Intensity, 1.f));
    }
    // Twice without a step in between: still from the pose on screen
    {
        CrossFadeRig rig;
        CHECK(rig.Animator->CrossFade("C", 1.f));
        CHECK(rig.Animator->CrossFade("Other", 1.f));
        rig.Step(1);
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 150.f - 150.f * 0.02f, 0.1f));
    }
    // Without a duration: at once, as outside a crossfade
    {
        CrossFadeRig rig;
        CHECK(rig.Animator->CrossFade("C", 0.f));
        rig.Step(1);
        CHECK(!rig.Animator->IsInTransition());
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 300.f));
    }
    // Paused halfway: the new crossfade plays from there
    {
        CrossFadeRig rig;
        rig.Animator->Pause();
        rig.Step(5);
        CHECK(rig.Animator->CrossFade("C", 1.f));
        rig.Step(1);
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 150.f + 150.f * 0.02f, 0.1f));
    }
    // The controller changes during the second crossfade: the pose it started from stays
    {
        CrossFadeRig rig;
        CHECK(rig.Animator->CrossFade("C", 1.f));
        rig.Step(25);
        rig.Controller->AddParameter("New", AnimatorParameterSpec::Bool);
        rig.Step(1);
        CHECK(NearlyEqual(rig.Transform->GetPosition().x, 150.f + 150.f * 0.52f, 0.1f));
        CHECK(NearlyEqual(rig.Lamp->Intensity, 3.f, 1e-2f));
    }
    ECS::Shutdown();
}

// Sets the Speed parameter in every fixed step (before the AnimationSystem runs).
class SpeedScript : public Script
{
protected:
    void OnFixedUpdate(float) override { GetComponent<AnimatorComponent>()->SetFloat("Speed", 1.f); }
};

static void TestAnimationSystem()
{
    {
        ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
        systems.Shutdown();
        systems.AddSystem<ScriptSystem>();
        systems.AddSystem<AnimationSystem>();
        systems.AddDependency<AnimationSystem, ScriptSystem>();
        CHECK(systems.Init());

        Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        Shared<AnimatorController> controller = MakeLocomotionController();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        ScriptComponent::AddTo<SpeedScript>(root->GetActor());

        // The script ran first in this step, so the animator already sees Speed = 1.
        systems.FixedUpdate(0.02f);
        systems.Update(0.f);
        CHECK(animator->GetCurrentStateName() == "Run");
        CHECK(NearlyEqual(transform->GetPosition().x, 10.f));

        // A disabled animator isn't updated.
        animator->SetEnabled(false);
        transform->SetPosition(glm::vec3(0.f));
        systems.FixedUpdate(0.02f);
        systems.Update(0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 0.f));
        animator->SetEnabled(true);

        // PreviewClip applies a clip at once without touching the state machine.
        animator->Pause();
        animator->PreviewClip(*controller->FindClip("Jump"), 0.f);
        CHECK(NearlyEqual(transform->GetPosition().x, 100.f));
        CHECK(animator->GetCurrentStateName() == "Run");
    }
    ECS::Shutdown();
}

// Runs the frames the way Application::Run does (StepFixed, then Update with the frame's real time): the value
// shown must be the one of the real time at any frame rate, without frames that stand still or run ahead.
static void TestAnimationFollowsRealTime()
{
    Time* time = Time::GetInstance();
    for (const float framesPerSecond : {30.f, 60.f, 144.f})
    {
        time->SetFixedDeltaTime(0.02f);
        time->SetTimeNow(0.f);
        time->SetFixedTime(0.f);
        time->SetFixedRemainder(0.f);
        time->SetDeltaTime(1.f / framesPerSecond);

        ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
        systems.Shutdown();
        systems.AddSystem<AnimationSystem>();
        CHECK(systems.Init());
        {
            // x moves by 1 per second.
            Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Line");
            Shared<AnimationClip> clip = controller->CreateClip("Line", AnimationWrapMode::Once);
            AnimationTrack<glm::vec3>* track = clip->AddTrack<glm::vec3>("", "Transform.Position");
            track->AddKey(0.f, glm::vec3(0.f));
            track->AddKey(100.f, {100.f, 0.f, 0.f});
            controller->AddState("Line", clip);
            Unique<Node> root = Node::Create("Root");
            TransformComponent* transform = root->AddComponent<TransformComponent>();
            AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);

            float largestError = 0.f;
            for (int frame = 1; frame <= 120; ++frame)
            {
                time->SetTimeNow(static_cast<float>(frame) / framesPerSecond);
                time->StepFixed(0.3333f, [&systems](float fixedDeltaTime) { systems.FixedUpdate(fixedDeltaTime); });
                systems.Update(time->GetDeltaTime());
                if (animator->IsPlaying()) // From the first fixed step on
                {
                    largestError = std::max(largestError, std::fabs(transform->GetPosition().x - time->GetTimeNow()));
                }
            }
            CHECK(animator->IsPlaying());
            CHECK(largestError < 1e-3f);
        }
        ECS::Shutdown();
    }
    time->SetTimeNow(0.f);
    time->SetFixedTime(0.f);
    time->SetFixedRemainder(0.f);
    time->SetDeltaTime(0.f);
}

// -----------------------------------------------------------------------------
// Entry point
// -----------------------------------------------------------------------------

struct TestCase
{
    const char* Name;
    void (*Run)();
};

int main(int argc, char** argv)
{
    ExitOnFailure();
    const TestCase tests[] = {
        {"KeyInterpolation", TestKeyInterpolation},
        {"AnimationTrack", TestAnimationTrack},
        {"AnimatablePropertyRegistry", TestAnimatablePropertyRegistry},
        {"AnimatablePbrMaterial", TestAnimatablePbrMaterial},
        {"AnimatablePropertyOfOtherMaterial", TestAnimatablePropertyOfOtherMaterial},
        {"AnimationClip", TestAnimationClip},
        {"AnimationClipTrackPath", TestAnimationClipTrackPath},
        {"AnimationTrackClone", TestAnimationTrackClone},
        {"AnimationClipSetTracks", TestAnimationClipSetTracks},
        {"AnimatorConditions", TestAnimatorConditions},
        {"AnimatorIntComparisons", TestAnimatorIntComparisons},
        {"AnimatorStateMachine", TestAnimatorStateMachine},
        {"AnimatorStopGivesValuesBack", TestAnimatorStopGivesValuesBack},
        {"AnimatorStoppedWritesNothing", TestAnimatorStoppedWritesNothing},
        {"AnimatorStopAfterPreview", TestAnimatorStopAfterPreview},
        {"AnimatorStopSharedRotation", TestAnimatorStopSharedRotation},
        {"AnimatorStopTwoAnimators", TestAnimatorStopTwoAnimators},
        {"AnimatorStopExactRotation", TestAnimatorStopExactRotation},
        {"AnimatorRecordEulerKeys", TestAnimatorRecordEulerKeys},
        {"AnimatorStopKeepsEulerAngles", TestAnimatorStopKeepsEulerAngles},
        {"AnimatorStopWithoutTarget", TestAnimatorStopWithoutTarget},
        {"AnimatorSwapSceneValues", TestAnimatorSwapSceneValues},
        {"AnimatorRemoveState", TestAnimatorRemoveState},
        {"AnimatorSetParameter", TestAnimatorSetParameter},
        {"AnimatorCrossFade", TestAnimatorCrossFade},
        {"AnimatorChangeDuringCrossFade", TestAnimatorChangeDuringCrossFade},
        {"AnimatorCrossFadeInterrupted", TestAnimatorCrossFadeInterrupted},
        {"AnimationSystem", TestAnimationSystem},
        {"AnimationFollowsRealTime", TestAnimationFollowsRealTime},
    };

    std::string_view filter = argc > 1 ? argv[1] : "";
    int ran = 0;
    for (const TestCase& test : tests)
    {
        if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos) continue;

        int failuresBefore = sFailures;
        std::cout << "[ RUN  ] " << test.Name << "\n";
        try
        {
            test.Run();
        }
        catch (const std::exception& e)
        {
            ++sFailures;
            std::cerr << "    FAILED: unexpected exception: " << e.what() << "\n";
        }
        std::cout << (sFailures == failuresBefore ? "[  OK  ] " : "[ FAIL ] ") << test.Name << "\n";
        ++ran;
    }

    if (ran == 0)
    {
        std::cerr << "No test matches filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "\n" << ran << " test(s), " << sChecks << " check(s), " << sFailures << " failure(s)\n";
    return sFailures == 0 ? 0 : 1;
}
