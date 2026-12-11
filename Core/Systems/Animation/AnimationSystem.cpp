#include <Systems/Animation/AnimationSystem.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <ECS/ComponentManager.hpp>

namespace CoreEngine
{
    AnimationSystem::AnimationSystem()
        : ISystem(ECS::ESystemPriority::Medium)
    {
    }

    void AnimationSystem::OnFixedUpdate(float fixedDeltaTime)
    {
        for (AnimatorComponent& animator : ECS::ComponentManager::GetInstance().GetEnabledComponents<AnimatorComponent>())
        {
            animator.FixedStep(fixedDeltaTime);
        }
    }

    void AnimationSystem::OnUpdate(float deltaTime)
    {
        for (AnimatorComponent& animator : ECS::ComponentManager::GetInstance().GetEnabledComponents<AnimatorComponent>())
        {
            animator.SampleFrame(deltaTime);
        }
    }
}
