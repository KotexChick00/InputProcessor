#pragma once
// What the files of this folder share.
#include "../TestHarness.hpp"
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

inline bool NearlyEqual(float a, float b, float epsilon = 1e-4f)
{
    return std::fabs(a - b) <= epsilon;
}

inline bool Vec3Near(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f)
{
    return glm::length(a - b) <= epsilon;
}

// Idle (loop, x = 0) <-> Run (loop, x from 10 to 20 in 1 s) on Speed, Any State -> Jump (once, 0.5 s, x = 100) on
// the Jump trigger, Jump -> Idle at its end. Every transition is instant.
inline Shared<AnimatorController> MakeLocomotionController()
{
    Shared<AnimatorController> controller = std::make_shared<AnimatorController>("Locomotion");
    controller->AddParameter("Speed", AnimatorParameterSpec::Float);
    controller->AddParameter("Jump", AnimatorParameterSpec::Trigger);

    const auto makeClip = [&](const char* name, AnimationWrapMode wrapMode, float from, float to, float duration) {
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
