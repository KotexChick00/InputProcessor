#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"

using namespace CoreEngine;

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

std::vector<TestCase> GetAnimationSystemTests()
{
    return {
        {"AnimationSystem", TestAnimationSystem},
        {"AnimationFollowsRealTime", TestAnimationFollowsRealTime},
    };
}
