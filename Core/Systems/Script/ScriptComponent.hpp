#pragma once
#include <pch.h>
#include <ECS/Actor.hpp>
#include <ECS/IComponent.hpp>
#include <Systems/Script/Script.hpp>
#include <vector>

namespace CoreEngine
{
    // The scripts of one actor, run in the order they were added by the ScriptSystem (registered by the
    // Application). A disabled ScriptComponent pauses all of its scripts.
    class CORE_API ScriptComponent : public ECS::IComponent
    {
    public:
        ScriptComponent() = default;
        ~ScriptComponent() override;

        ScriptComponent(const ScriptComponent&) = delete;
        ScriptComponent& operator=(const ScriptComponent&) = delete;

        // Adds the script to the actor, creating the actor's ScriptComponent when it has none.
        template <typename T, typename... Args>
        static T* AddTo(ECS::Actor actor, Args&&... args)
        {
            ScriptComponent* component = actor.GetComponent<ScriptComponent>();
            if (component == nullptr)
            {
                component = actor.AddComponent<ScriptComponent>();
            }
            return component != nullptr ? component->AddScript<T>(std::forward<Args>(args)...) : nullptr;
        }

        // Its OnCreate runs on the next update, so a script added during an update starts on the next frame.
        template <typename T, typename... Args>
        T* AddScript(Args&&... args)
        {
            CORE_STATIC_ASSERT(std::is_base_of_v<Script, T>, "Script type must derive from Script!");

            Unique<T> script = std::make_unique<T>(std::forward<Args>(args)...);
            T* result = script.get();
            static_cast<Script*>(result)->mActor = ECS::Actor(GetOwner());
            mScripts.push_back(std::move(script));
            return result;
        }

        // The first script of type T (or derived from it), or nullptr.
        template <typename T>
        T* GetScript() const
        {
            for (const Unique<Script>& script : mScripts)
            {
                if (T* result = dynamic_cast<T*>(script.get()); result != nullptr && !script->mDestroyed)
                {
                    return result;
                }
            }
            return nullptr;
        }

        // Removes the first script of type T; does nothing without one.
        template <typename T>
        void RemoveScript()
        {
            RemoveScript(GetScript<T>());
        }

        // Calls its OnDestroy (if it was created) and deletes it; during an update it is deleted after the update.
        void RemoveScript(Script* script);

        size_t GetScriptCount() const;

    private:
        friend class ScriptSystem;

        // Creates the scripts that haven't been yet, then calls OnFixedUpdate / OnUpdate on the enabled ones.
        void FixedUpdateScripts(float fixedDeltaTime);
        void UpdateScripts(float deltaTime);
        void RunScripts(void (Script::*callback)(float), float deltaTime);
        // Calls OnDestroy on every created script that is still alive (the scripts are kept until destruction).
        void DestroyScripts();
        void EraseDestroyedScripts();

    private:
        std::vector<Unique<Script>> mScripts;
        bool mUpdating = false;
    };
}
