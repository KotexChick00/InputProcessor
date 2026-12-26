#include <Systems/Script/ScriptSystem.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <ECS/ComponentManager.hpp>

namespace CoreEngine
{
    ScriptSystem::ScriptSystem()
        : ISystem(ECS::ESystemPriority::Medium)
    {
    }

    void ScriptSystem::OnFixedUpdate(float fixedDeltaTime)
    {
        RunScripts(&ScriptComponent::FixedUpdateScripts, fixedDeltaTime);
    }

    void ScriptSystem::OnUpdate(float deltaTime)
    {
        RunScripts(&ScriptComponent::UpdateScripts, deltaTime);
    }

    void ScriptSystem::RunScripts(void (ScriptComponent::*run)(float), float deltaTime)
    {
        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();

        // Scripts may add or remove ScriptComponents (create or destroy actors), which invalidates a
        // ComponentView: iterate over the owners and look each component up again. An Actor, not the bare id:
        // a script may destroy an actor and create one that gets its id, whose scripts start next frame.
        mActors.clear();
        for (const ScriptComponent& component : components.GetEnabledComponents<ScriptComponent>())
        {
            mActors.emplace_back(component.GetOwner());
        }

        for (const ECS::Actor& actor : mActors)
        {
            ScriptComponent* component =
                actor.IsValid() ? components.GetComponentByEntityID<ScriptComponent>(actor.GetID()) : nullptr;
            if (component != nullptr && component->IsEnabled())
            {
                (component->*run)(deltaTime);
            }
        }
    }

    void ScriptSystem::OnDestroy()
    {
        for (ScriptComponent& component : ECS::ComponentManager::GetInstance().GetAllComponents<ScriptComponent>())
        {
            component.DestroyScripts();
        }
    }
}
