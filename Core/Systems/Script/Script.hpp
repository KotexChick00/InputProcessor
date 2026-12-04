#pragma once
#include <pch.h>
#include <ECS/Actor.hpp>

namespace CoreEngine
{
    class ScriptComponent;

    // Client gameplay logic attached to an actor: derive from it, override the callbacks you need and add it with
    // ScriptComponent::AddTo<T>(actor, ...). The engine's ScriptSystem runs it every frame during SystemManager::Update,
    // before the RendererSystem draws, so clients never write or register systems themselves.
    //   OnCreate        once, on the first (fixed) update the script is enabled (the actor's other components exist by then)
    //   OnFixedUpdate   zero or more times per frame with the fixed step (ApplicationConfiguration::FixedDeltaTime),
    //                   before OnUpdate, while the script and its ScriptComponent are enabled
    //   OnUpdate        every frame while enabled, with the frame's real time (Time::GetDeltaTime())
    //   OnDestroy  once, when the script is removed or its actor destroyed, only if OnCreate ran
    // Don't destroy the script's own actor (or its Node) from its callbacks: the ScriptComponent running it
    // would be freed while it is still updating.
    class CORE_API Script
    {
    public:
        virtual ~Script() = default;

        Script(const Script&) = delete;
        Script& operator=(const Script&) = delete;

        CORE_FORCE_INLINE ECS::Actor GetActor() const { return mActor; }
        CORE_FORCE_INLINE bool IsEnabled() const { return mEnabled; }
        CORE_FORCE_INLINE void SetEnabled(bool enabled) { mEnabled = enabled; }

        // The actor's component of type T, or nullptr.
        template <typename T>
        T* GetComponent() const
        {
            return mActor.GetComponent<T>();
        }

    protected:
        Script() = default;

        virtual void OnCreate() { }
        virtual void OnFixedUpdate(float fixedDeltaTime) { }
        virtual void OnUpdate(float deltaTime) { }
        virtual void OnDestroy() { }

    private:
        friend class ScriptComponent;

        ECS::Actor mActor;
        bool mEnabled = true;
        bool mCreated = false;   // OnCreate ran
        bool mDestroyed = false; // Removed (OnDestroy ran if it was created), erased by its ScriptComponent
    };
}
