#pragma once
#include <pch.h>
#include <ECS/Actor.hpp>
#include <ECS/ISystem.hpp>
#include <vector>

namespace CoreEngine
{
    class ScriptComponent;

    // Runs the scripts of every enabled ScriptComponent (Script.hpp). Registered by the Application with
    // ESystemPriority::Medium, so the scripts run before the RendererSystem (ESystemPriority::Last) draws.
    class CORE_API ScriptSystem : public ECS::ISystem
    {
    public:
        ScriptSystem();

        void OnFixedUpdate(float fixedDeltaTime) override;
        void OnUpdate(float deltaTime) override;
        // Calls OnDestroy on every script while all the components still exist (ECS::Shutdown destroys the
        // systems before the components).
        void OnDestroy() override;

    private:
        // Runs (component.*run)(deltaTime) on the enabled ScriptComponents.
        void RunScripts(void (ScriptComponent::*run)(float), float deltaTime);

    private:
        std::vector<ECS::Actor> mActors; // Owners of the ScriptComponents to update this frame (reused)
    };
}
