#include "AnimationTests.hpp"
#include "AnimationTestHelpers.hpp"

using namespace CoreEngine;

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
    const Unique<IAnimatorCondition> greater =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::Greater, "Speed", 0.1f);
    CHECK(dynamic_cast<GreaterCondition*>(greater.get()) != nullptr);
    CHECK(greater->GetSpec() == AnimatorConditionSpec::Greater);
    CHECK(greater->GetParameter() == "Speed");
    CHECK(greater->Evaluate(AnimatorParameterValue::MakeFloat(0.5f)));
    CHECK(!greater->Evaluate(AnimatorParameterValue::MakeFloat(0.1f)));

    const Unique<IAnimatorCondition> less = AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Lives", 2.f);
    CHECK(less->Evaluate(AnimatorParameterValue::MakeInt(1)));
    CHECK(!less->Evaluate(AnimatorParameterValue::MakeInt(2)));

    const Unique<IAnimatorCondition> equals =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::Equals, "Weapon", 3.f);
    CHECK(equals->Evaluate(AnimatorParameterValue::MakeInt(3)));
    CHECK(!equals->Evaluate(AnimatorParameterValue::MakeFloat(3.1f)));
    const Unique<IAnimatorCondition> notEqual =
        AnimatorConditionFactory::Create(AnimatorConditionSpec::NotEqual, "Weapon", 3.f);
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

// A hero with the locomotion controller, and the system that steps it.
struct LocomotionRig
{
    Unique<Node> Root = Node::Create("Hero");
    TransformComponent* Transform = Root->AddComponent<TransformComponent>();
    AnimatorComponent* Animator = Root->AddComponent<AnimatorComponent>(MakeLocomotionController());
    AnimationSystem System;

    void Step(int count)
    {
        for (int i = 0; i < count; ++i)
        {
            System.OnFixedUpdate(0.02f);
        }
        System.OnUpdate(0.f);
    }
};

static void TestAnimatorStateMachine()
{
    {
        LocomotionRig rig;
        auto& [root, transform, animator, system] = rig;
        const auto step = [&rig](int count) {
            rig.Step(count);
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
    }
    ECS::Shutdown();
}

static void TestAnimatorStateMachinePlayAndPause()
{
    {
        LocomotionRig rig;
        auto& [root, transform, animator, system] = rig;
        const auto step = [&rig](int count) {
            rig.Step(count);
        };

        step(1);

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
    }
    ECS::Shutdown();
}

static void TestAnimatorStateMachineStopAndRebind()
{
    {
        LocomotionRig rig;
        auto& [root, transform, animator, system] = rig;
        const auto step = [&rig](int count) {
            rig.Step(count);
        };

        step(1);
        CHECK(animator->Play("Run"));
        system.OnUpdate(0.f);
        animator->Pause();
        transform->SetPosition({-1.f, 0.f, 0.f});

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
    ECS::Shutdown();
}

// Removing a state drops the transitions to it and shifts the indices.
static void TestAnimatorStateMachineRemoveState()
{
    {
        Shared<AnimatorController> controller = MakeLocomotionController();
        CHECK(controller->RenameParameter(0, "Velocity"));
        CHECK(controller->GetState(0)->Transitions[0].GetConditions()[0]->GetParameter() == "Velocity");
        CHECK(!controller->RenameParameter(0, "Jump")); // Taken
        CHECK(controller->RemoveState(0));              // Idle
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

static void StepAnimatorSystem(AnimationSystem& system, int count)
{
    for (int i = 0; i < count; ++i)
    {
        system.OnFixedUpdate(0.02f);
    }
    system.OnUpdate(0.f);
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

// State and animator speeds move the clips; a crossfade lasts its duration whatever the states' speeds are.
static void TestAnimatorSpeeds()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Lines");
        // x moves by 1 per second of the clip, from 0 in A and from 100 in B.
        const auto add = [&controller](const char* name, float from, float speed) {
            const Shared<AnimationClip> clip = controller->CreateClip(name, AnimationWrapMode::Once);
            AnimationTrack<glm::vec3>* track = clip->AddTrack<glm::vec3>("", "Transform.Position");
            track->AddKey(0.f, {from, 0.f, 0.f});
            track->AddKey(10.f, {from + 10.f, 0.f, 0.f});
            controller->AddState(name, clip).Speed = speed;
        };
        add("A", 0.f, 2.f);
        add("B", 100.f, 3.f);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        animator->SetSpeed(0.5f);
        AnimationSystem system;

        StepAnimatorSystem(system, 10); // 0.1 s of the animator, 0.2 s of A
        CHECK(NearlyEqual(transform->GetPosition().x, 0.2f));
        CHECK(animator->CrossFade("B", 0.2f));
        StepAnimatorSystem(system, 10); // Halfway: A at 0.4, B at 0.3
        CHECK(NearlyEqual(animator->GetTransitionProgress(), 0.5f, 1e-3f));
        CHECK(NearlyEqual(transform->GetPosition().x, 0.5f * 0.4f + 0.5f * 100.3f, 1e-3f));
        StepAnimatorSystem(system, 11);
        CHECK(!animator->IsInTransition() && animator->GetCurrentStateName() == "B");
        CHECK(NearlyEqual(animator->GetCurrentStateTime(), 0.63f));
        CHECK(NearlyEqual(transform->GetPosition().x, 100.63f, 1e-3f));

        // A negative speed is 0: nothing runs backwards.
        animator->SetSpeed(-2.f);
        CHECK(animator->GetSpeed() == 0.f);
        StepAnimatorSystem(system, 10);
        CHECK(NearlyEqual(animator->GetCurrentStateTime(), 0.63f));
        CHECK(NearlyEqual(transform->GetPosition().x, 100.63f, 1e-3f));
        animator->SetTime(-5.f);
        StepAnimatorSystem(system, 1);
        CHECK(animator->GetCurrentStateTime() == 0.f && transform->GetPosition().x == 100.f);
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

// Parameters start at the controller's defaults, can be set before the first update, and take the new default when
// their type changes.
static void TestAnimatorParameterDefaults()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = MakeLocomotionController();
        controller->SetParameterDefault(controller->FindParameter("Speed"), AnimatorParameterValue::MakeFloat(0.05f));
        controller->AddParameter("Ammo", AnimatorParameterValue::MakeInt(30));
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;

        CHECK(animator->SetFloat("Speed", 1.f)); // Before the animator has ever updated
        CHECK(animator->GetInt("Ammo") == 30);
        StepAnimatorSystem(system, 1);
        CHECK(animator->GetCurrentStateName() == "Run" && animator->GetFloat("Speed") == 1.f);

        CHECK(animator->SetInt("Ammo", 3));
        animator->Stop();
        CHECK(animator->GetFloat("Speed") == 0.05f && animator->GetInt("Ammo") == 30);

        CHECK(animator->SetFloat("Speed", 0.07f));
        CHECK(animator->SetInt("Ammo", 3));
        controller->SetParameterDefault(controller->FindParameter("Ammo"), AnimatorParameterValue::MakeBool(true));
        StepAnimatorSystem(system, 1); // The animator takes the change at its next update
        CHECK(animator->GetBool("Ammo"));
        CHECK(!animator->SetInt("Ammo", 4) && animator->GetInt("Ammo") == 0);
        CHECK(animator->GetFloat("Speed") == 0.07f); // Same name and type: kept

        // Another controller: its own defaults, not the values of the old one.
        animator->SetController(MakeLocomotionController());
        CHECK(animator->GetFloat("Speed") == 0.f && animator->GetCurrentStateName() == "Idle");
        CHECK(!animator->SetBool("Ammo", true));
    }
    ECS::Shutdown();
}

// No controller, no state, and every state removed while playing: nothing is written, and a state added later plays.
static void TestAnimatorWithoutStates()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({1.f, 0.f, 0.f});
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>();
        AnimationSystem system;
        const auto hasNoState = [&animator]() {
            return animator->GetCurrentState() == AnimatorComponent::NoIndex &&
                animator->GetCurrentStateName().empty() && !animator->IsInTransition();
        };

        StepAnimatorSystem(system, 2);
        CHECK(hasNoState());
        CHECK(!animator->Play("First") && !animator->CrossFade("First", 1.f) && !animator->SetFloat("Speed", 1.f));

        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Late");
        animator->SetController(controller);
        StepAnimatorSystem(system, 2);
        CHECK(hasNoState() && !animator->Play("First"));
        CHECK(!animator->IsPosing() && transform->GetPosition().x == 1.f);

        const Shared<AnimationClip> clip = controller->CreateClip("First", AnimationWrapMode::Loop);
        clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {7.f, 0.f, 0.f});
        controller->AddState("First", clip);
        StepAnimatorSystem(system, 1);
        CHECK(animator->GetCurrentStateName() == "First" && transform->GetPosition().x == 7.f);

        CHECK(controller->RemoveState(0));
        transform->SetPosition({2.f, 0.f, 0.f});
        StepAnimatorSystem(system, 2);
        CHECK(hasNoState() && transform->GetPosition().x == 2.f);
        animator->Stop();
        CHECK(transform->GetPosition().x == 1.f);
    }
    ECS::Shutdown();
}

// A state without a clip shows nothing, is over at once, and a crossfade out of it starts from the node's own values.
static void TestAnimatorStateWithoutClip()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        TransformComponent* transform = root->AddComponent<TransformComponent>();
        transform->SetPosition({4.f, 0.f, 0.f});
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Gap");
        const Shared<AnimationClip> pose = controller->CreateClip("Pose", AnimationWrapMode::Once);
        pose->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {10.f, 0.f, 0.f});
        controller->AddState("Empty");
        controller->AddState("Pose", pose);
        AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;

        StepAnimatorSystem(system, 3);
        CHECK(!animator->IsPosing() && transform->GetPosition().x == 4.f);
        CHECK(animator->CrossFade("Pose", 0.2f));
        StepAnimatorSystem(system, 5);
        CHECK(NearlyEqual(transform->GetPosition().x, 7.f, 1e-3f));
        StepAnimatorSystem(system, 6);
        CHECK(animator->GetCurrentStateName() == "Pose" && transform->GetPosition().x == 10.f);
        animator->Stop();
        CHECK(transform->GetPosition().x == 4.f);

        // With an exit time it is left in the first step.
        AnimatorTransition* leave = controller->AddTransition(0, 1);
        leave->Duration = 0.f;
        leave->HasExitTime = true;
        animator->Play();
        StepAnimatorSystem(system, 1);
        CHECK(animator->GetCurrentStateName() == "Pose");
    }
    ECS::Shutdown();
}

// A looping clip of one pose lasts no time, so its end is already reached: an exit time must not hold the state.
static void TestAnimatorExitTimeOfOnePoseClip()
{
    {
        const Unique<Node> root = Node::Create("Hero");
        const TransformComponent* transform = root->AddComponent<TransformComponent>();
        const Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Pose");
        const auto add = [&controller](const char* name, float x) {
            const Shared<AnimationClip> clip = controller->CreateClip(name, AnimationWrapMode::Loop);
            clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.f, {x, 0.f, 0.f});
            controller->AddState(name, clip);
        };
        add("Hold", 5.f);
        add("Next", 9.f);
        AnimatorTransition* leave = controller->AddTransition(0, 1);
        leave->Duration = 0.f;
        leave->HasExitTime = true;
        leave->ExitTime = 1.f;
        const AnimatorComponent* animator = root->AddComponent<AnimatorComponent>(controller);
        AnimationSystem system;

        StepAnimatorSystem(system, 5);
        CHECK(animator->GetCurrentStateName() == "Next");
        CHECK(transform->GetPosition().x == 9.f);
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetStateMachineTests()
{
    return {
        {"AnimatorConditions", TestAnimatorConditions},
        {"AnimatorIntComparisons", TestAnimatorIntComparisons},
        {"AnimatorStateMachine", TestAnimatorStateMachine},
        {"AnimatorStateMachinePlayAndPause", TestAnimatorStateMachinePlayAndPause},
        {"AnimatorStateMachineStopAndRebind", TestAnimatorStateMachineStopAndRebind},
        {"AnimatorStateMachineRemoveState", TestAnimatorStateMachineRemoveState},
        {"AnimatorRemoveState", TestAnimatorRemoveState},
        {"AnimatorSetParameter", TestAnimatorSetParameter},
        {"AnimatorCrossFade", TestAnimatorCrossFade},
        {"AnimatorChangeDuringCrossFade", TestAnimatorChangeDuringCrossFade},
        {"AnimatorCrossFadeInterrupted", TestAnimatorCrossFadeInterrupted},
        {"AnimatorTriggerKeptUntilUsed", TestAnimatorTriggerKeptUntilUsed},
        {"AnimatorTriggerDuringCrossFade", TestAnimatorTriggerDuringCrossFade},
        {"AnimatorSpeeds", TestAnimatorSpeeds},
        {"AnimatorPlayDuringCrossFade", TestAnimatorPlayDuringCrossFade},
        {"AnimatorParameterDefaults", TestAnimatorParameterDefaults},
        {"AnimatorWithoutStates", TestAnimatorWithoutStates},
        {"AnimatorStateWithoutClip", TestAnimatorStateWithoutClip},
        {"AnimatorExitTimeOfOnePoseClip", TestAnimatorExitTimeOfOnePoseClip},
    };
}
