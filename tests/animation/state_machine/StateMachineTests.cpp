#include "../AnimationTests.hpp"
#include "../AnimationTestHelpers.hpp"
#include "StateMachineTestHelpers.hpp"

using namespace CoreEngine;
using namespace StateMachineTestHelpers;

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
        {"AnimatorSpeeds", TestAnimatorSpeeds},
        {"AnimatorParameterDefaults", TestAnimatorParameterDefaults},
        {"AnimatorWithoutStates", TestAnimatorWithoutStates},
        {"AnimatorStateWithoutClip", TestAnimatorStateWithoutClip},
        {"AnimatorExitTimeOfOnePoseClip", TestAnimatorExitTimeOfOnePoseClip},
    };
}
