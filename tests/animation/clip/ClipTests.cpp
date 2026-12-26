#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"

using namespace CoreEngine;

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
        CHECK(Vec3Near(track->Evaluate(1.f), glm::vec3(0.f)));            // No key yet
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

// The ends of each wrap mode, and a clip that lasts no time.
static void TestAnimationClipWrapBoundaries()
{
    {
        const Unique<Node> root = Node::Create("Root");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        AnimationClip clip("Edge", AnimationWrapMode::Loop);
        AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("", "Transform.Position");
        track->AddKey(0.f, {4.f, 0.f, 0.f});

        // One key at 0: no length, so every time is the start, and the pose is still applied.
        for (const AnimationWrapMode mode :
             {AnimationWrapMode::Once, AnimationWrapMode::Loop, AnimationWrapMode::PingPong})
        {
            clip.SetWrapMode(mode);
            CHECK(clip.GetDuration() == 0.f);
            CHECK(clip.WrapTime(0.f) == 0.f && clip.WrapTime(5.f) == 0.f);
        }
        clip.Sample(*root, clip.WrapTime(5.f));
        CHECK(transform->GetPosition().x == 4.f);

        track->AddKey(2.f, {8.f, 0.f, 0.f});
        clip.SetWrapMode(AnimationWrapMode::Once);
        CHECK(clip.WrapTime(2.f) == 2.f && clip.WrapTime(1000.f) == 2.f);
        clip.SetWrapMode(AnimationWrapMode::Loop); // The end of a loop is the start of the next one
        CHECK(clip.WrapTime(2.f) == 0.f && clip.WrapTime(4.f) == 0.f && clip.WrapTime(-0.5f) == 0.f);
        clip.SetWrapMode(AnimationWrapMode::PingPong); // Turns at the end, is back at the start after twice as long
        CHECK(clip.WrapTime(2.f) == 2.f && clip.WrapTime(3.f) == 1.f);
        CHECK(clip.WrapTime(4.f) == 0.f && clip.WrapTime(8.f) == 0.f);

        // A length shorter than the keys cuts the clip; a negative one means none.
        clip.SetWrapMode(AnimationWrapMode::Once);
        clip.SetLength(1.f);
        CHECK(clip.GetDuration() == 1.f && clip.WrapTime(5.f) == 1.f);
        clip.SetLength(-3.f);
        CHECK(clip.GetLength() == 0.f && clip.GetDuration() == 2.f);
    }
    ECS::Shutdown();
}

// Two keys never share a time: the one added or moved there replaces the other.
static void TestAnimationTrackKeyCollisions()
{
    AnimationClip clip;
    AnimationTrack<float>* track = clip.AddTrack<float>("", "PointLight.Intensity");
    track->AddKey(-1.f, 5.f); // A negative time is 0
    CHECK(track->GetKeyTime(0) == 0.f);
    CHECK(track->AddKey(0.f, 6.f) == 0);
    CHECK(track->GetKeyCount() == 1 && track->GetKey(0).Value == 6.f);

    CHECK(track->AddKey(1.f, 10.f, KeyInterpolationSpec::EaseIn) == 1);
    CHECK(track->AddKey(1.00005f, 12.f) == 1); // Within the epsilon of the key at 1
    CHECK(track->GetKeyCount() == 2 && track->GetKey(1).Value == 12.f);
    CHECK(track->GetKeyInterpolation(1) == KeyInterpolationSpec::Linear);

    // The last key moved onto the first: it takes its place, with its own value and interpolation.
    CHECK(track->AddKey(2.f, 20.f, KeyInterpolationSpec::Step) == 2);
    CHECK(track->SetKeyTime(2, 0.f) == 0);
    CHECK(track->GetKeyCount() == 2 && track->GetKey(0).Value == 20.f);
    CHECK(track->GetKeyInterpolation(0) == KeyInterpolationSpec::Step);
    CHECK(track->GetKey(1).Value == 12.f);

    CHECK(track->SetKeyTime(1, -4.f) == 0); // Before the start: onto the key at 0
    CHECK(track->GetKeyCount() == 1 && track->GetKey(0).Value == 12.f);
    track->RemoveKey(7); // No such key
    CHECK(track->GetKeyCount() == 1);
    CHECK(track->Evaluate(-1.f) == 12.f && track->Evaluate(100.f) == 12.f);
}

std::vector<TestCase> GetClipTests()
{
    return {
        {"KeyInterpolation", TestKeyInterpolation},
        {"AnimationTrack", TestAnimationTrack},
        {"AnimationClip", TestAnimationClip},
        {"AnimationClipTrackPath", TestAnimationClipTrackPath},
        {"AnimationTrackClone", TestAnimationTrackClone},
        {"AnimationClipSetTracks", TestAnimationClipSetTracks},
        {"AnimationClipWrapBoundaries", TestAnimationClipWrapBoundaries},
        {"AnimationTrackKeyCollisions", TestAnimationTrackKeyCollisions},
    };
}
