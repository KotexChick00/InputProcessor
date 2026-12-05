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
        // ComponentView: iterate over the owners and look each component up again.
        mEntities.clear();
        for (const ScriptComponent& component : components.GetEnabledComponents<ScriptComponent>())
        {
            mEntities.push_back(component.GetOwner());
        }

        for (ECS::EntityID entityID : mEntities)
        {
            ScriptComponent* component = components.GetComponentByEntityID<ScriptComponent>(entityID);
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
