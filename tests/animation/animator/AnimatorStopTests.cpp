#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"

using namespace CoreEngine;

// The rotation came back: at most the last digit is another one (TransformComponent::SetRotation normalizes).
static bool IsSameTurn(const glm::quat& a, const glm::quat& b)
{
    const glm::vec4 difference(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-6f)));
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
    ECS::Shutdown();
}

static void TestAnimatorSwapSceneValuesSameRotation()
{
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
    ECS::Shutdown();
}

static void TestAnimatorSwapSceneValuesLostTarget()
{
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

// A track without keys writes nothing, so Stop has nothing to take back from it: an edit made by hand stays.
static void TestAnimatorStopKeylessTrack()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({1.f, 0.f, 0.f});
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Half");
        const Shared<AnimationClip> clip = controller->CreateClip("Half", AnimationWrapMode::Loop);
        clip->AddTrack<glm::vec3>("", "Transform.Position"); // Added, no key yet
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);

        animator->PreviewClip(*clip, 0.f);
        CHECK(transform->GetPosition().x == 1.f);
        CHECK(!animator->IsPosing());
        transform->SetPosition({8.f, 0.f, 0.f});
        animator->Stop();
        CHECK(transform->GetPosition().x == 8.f);
    }
    ECS::Shutdown();
}

// The same in a crossfade: a destination track without keys gets no snapshot, so nothing is written for it.
static void TestAnimatorStopKeylessTrackCrossFade()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({1.f, 0.f, 0.f});
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Half");
        controller->AddState("Empty", controller->CreateClip("Empty", AnimationWrapMode::Loop));
        const Shared<AnimationClip> added = controller->CreateClip("Added", AnimationWrapMode::Loop);
        added->AddTrack<glm::vec3>("", "Transform.Position");
        controller->AddState("Added", added);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->Play();
        StepAnimators(1);
        CHECK(animator->CrossFade("Added", 1.f));
        StepAnimators(2);
        CHECK(!animator->IsPosing());
        transform->SetPosition({8.f, 0.f, 0.f});
        StepAnimators(1);
        CHECK(transform->GetPosition().x == 8.f);
        animator->Stop();
        CHECK(transform->GetPosition().x == 8.f);
    }
    ECS::Shutdown();
}

// A track whose node doesn't exist is skipped; a node that appears later is animated and gets its own value back.
static void TestAnimatorStopTargetAddedLater()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = MakeHoldController("Ghost", 3.f);
        controller->FindClip("Hold")->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.f, glm::vec3(2.f));
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->Play();
        StepAnimators(2);
        CHECK(Vec3Near(transform->GetScale(), glm::vec3(2.f)));

        TransformComponent* ghost = root->CreateChild("Ghost")->AddComponent<TransformComponent>();
        ghost->SetPosition({6.f, 0.f, 0.f});
        StepAnimators(1);
        CHECK(ghost->GetPosition().x == 3.f);
        animator->Stop();
        CHECK(ghost->GetPosition().x == 6.f && Vec3Near(transform->GetScale(), glm::vec3(1.f)));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetAnimatorStopTests()
{
    return {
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
        {"AnimatorSwapSceneValuesSameRotation", TestAnimatorSwapSceneValuesSameRotation},
        {"AnimatorSwapSceneValuesLostTarget", TestAnimatorSwapSceneValuesLostTarget},
        {"AnimatorStopKeylessTrack", TestAnimatorStopKeylessTrack},
        {"AnimatorStopKeylessTrackCrossFade", TestAnimatorStopKeylessTrackCrossFade},
        {"AnimatorStopTargetAddedLater", TestAnimatorStopTargetAddedLater},
    };
}
