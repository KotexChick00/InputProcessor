#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"
#include "StateMachineTestHelpers.hpp"

using namespace CoreEngine;
using namespace StateMachineTestHelpers;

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
        PointLightComponent* light =
            root->CreateChild("Lamp")->AddComponent<PointLightComponent>(ColorRGBA(1.f, 1.f, 1.f), 1.f);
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

// States A (default), B and C, each holding x at its own place (0, 100, 300).
static Shared<AnimatorController> MakeHoldStatesController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Holds");
    const auto add = [&controller](const char* name, float x) {
        const Shared<AnimationClip> clip = controller->CreateClip(name, AnimationWrapMode::Loop);
        clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {x, 0.f, 0.f});
        clip->SetLength(1.f);
        controller->AddState(name, clip);
    };
    add("A", 0.f);
    add("B", 100.f);
    add("C", 300.f);
    return controller;
}

// A trigger stays set until a transition using it fires, and of the transitions that can fire the first one does.
static void TestAnimatorTriggerKeptUntilUsed()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = MakeHoldStatesController();
        controller->AddParameter("Go", AnimatorParameterSpec::Trigger);
        controller->AddParameter("Far", AnimatorParameterSpec::Trigger);
        controller->AddParameter("Ready", AnimatorParameterSpec::Bool);
        AnimatorTransition* toB = controller->AddTransition(0, 1);
        toB->Duration = 0.f;
        toB->AddCondition(AnimatorConditionSpec::If, "Go");
        toB->AddCondition(AnimatorConditionSpec::If, "Ready");
        AnimatorTransition* toC = controller->AddTransition(0, 2);
        toC->Duration = 0.f;
        toC->AddCondition(AnimatorConditionSpec::If, "Far");
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;

        CHECK(animator->SetTrigger("Go"));
        StepAnimatorSystem(system, 3);
        CHECK(animator->GetCurrentStateName() == "A" && animator->GetBool("Go")); // The other condition fails

        CHECK(animator->SetBool("Ready", true));
        CHECK(animator->SetTrigger("Far"));
        StepAnimatorSystem(system, 1);
        CHECK(animator->GetCurrentStateName() == "B");
        CHECK(!animator->GetBool("Go") && animator->GetBool("Far")); // Only what was used is consumed

        CHECK(animator->Play("A"));
        CHECK(animator->ResetTrigger("Far"));
        StepAnimatorSystem(system, 2);
        CHECK(animator->GetCurrentStateName() == "A");
    }
    // Any State doesn't restart the state it leads to; the trigger waits until that state is left.
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakeLocomotionController());
        AnimationSystem system;
        CHECK(animator->Play("Jump"));
        CHECK(animator->SetTrigger("Jump"));
        StepAnimatorSystem(system, 5);
        CHECK(animator->GetCurrentStateName() == "Jump" && animator->GetBool("Jump"));
        CHECK(NearlyEqual(animator->GetCurrentStateTime(), 0.1f));
        // Lands after 0.5 s and jumps again in the step after that.
        StepAnimatorSystem(system, 22);
        CHECK(animator->GetCurrentStateName() == "Jump" && !animator->GetBool("Jump"));
        CHECK(animator->GetCurrentStateTime() < 0.03f);
    }
    ECS::Shutdown();
}

// A crossfade isn't cut short by a transition: a trigger set during it fires once it is over.
static void TestAnimatorTriggerDuringCrossFade()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = MakeHoldStatesController();
        controller->AddParameter("Go", AnimatorParameterSpec::Trigger);
        controller->AddParameter("Hit", AnimatorParameterSpec::Trigger);
        AnimatorTransition* toB = controller->AddTransition(0, 1);
        toB->Duration = 0.2f;
        toB->AddCondition(AnimatorConditionSpec::If, "Go");
        AnimatorTransition* toC = controller->AddAnyStateTransition(2);
        toC->Duration = 0.f;
        toC->AddCondition(AnimatorConditionSpec::If, "Hit");
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;

        CHECK(animator->SetTrigger("Go"));
        StepAnimatorSystem(system, 1);
        CHECK(animator->IsInTransition() && animator->GetNextState() == 1);
        CHECK(animator->SetTrigger("Hit"));
        StepAnimatorSystem(system, 5);
        CHECK(animator->IsInTransition() && animator->GetNextState() == 1 && animator->GetBool("Hit"));
        StepAnimatorSystem(system, 10);
        CHECK(animator->GetCurrentStateName() == "C" && !animator->IsInTransition() && !animator->GetBool("Hit"));
    }
    ECS::Shutdown();
}

// Play drops a running crossfade for good; a state name that doesn't exist leaves it running.
static void TestAnimatorPlayDuringCrossFade()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(MakeHoldStatesController());
        AnimationSystem system;
        StepAnimatorSystem(system, 1);
        CHECK(animator->CrossFade("B", 1.f));
        StepAnimatorSystem(system, 25);

        CHECK(!animator->CrossFade("Nope", 1.f));
        CHECK(!animator->Play(""));
        CHECK(animator->IsInTransition() && animator->GetNextState() == 1);
        CHECK(NearlyEqual(animator->GetTransitionProgress(), 0.5f, 1e-3f));
        CHECK(NearlyEqual(transform->GetPosition().x, 50.f, 0.1f));

        CHECK(animator->Play("C"));
        CHECK(!animator->IsInTransition() && animator->GetNextState() == AnimatorComponent::NoIndex);
        CHECK(animator->GetTransitionProgress() == 0.f);
        CHECK(animator->GetCurrentStateName() == "C" && animator->GetCurrentStateTime() == 0.f);
        StepAnimatorSystem(system, 50);
        CHECK(animator->GetCurrentStateName() == "C" && transform->GetPosition().x == 300.f);
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetAnimatorCrossFadeTests()
{
    return {
        {"AnimatorCrossFade", TestAnimatorCrossFade},
        {"AnimatorChangeDuringCrossFade", TestAnimatorChangeDuringCrossFade},
        {"AnimatorCrossFadeInterrupted", TestAnimatorCrossFadeInterrupted},
        {"AnimatorTriggerKeptUntilUsed", TestAnimatorTriggerKeptUntilUsed},
        {"AnimatorTriggerDuringCrossFade", TestAnimatorTriggerDuringCrossFade},
        {"AnimatorPlayDuringCrossFade", TestAnimatorPlayDuringCrossFade},
    };
}
