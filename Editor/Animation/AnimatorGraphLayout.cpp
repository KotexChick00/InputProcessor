#include <Editor/Animation/AnimatorGraphLayout.hpp>

namespace Editor
{
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorState;

    namespace
    {
        // Next to the previous state, in a staircase of four rows.
        glm::vec2 GetDefaultStatePosition(size_t state)
        {
            return glm::vec2(200.f + 40.f * static_cast<float>(state), 60.f + 70.f * static_cast<float>(state % 4));
        }
    }

    const AnimatorGraphLayout::ControllerLayout* AnimatorGraphLayout::Find(const Shared<AnimatorController>& controller) const
    {
        const auto it = mLayouts.find(controller.get());
        if (it == mLayouts.end() || it->second.Controller.lock() != controller)
        {
            return nullptr;
        }
        return &it->second;
    }

    AnimatorGraphLayout::ControllerLayout& AnimatorGraphLayout::FindOrCreate(const Shared<AnimatorController>& controller)
    {
        // Forget the layouts of the controllers destroyed since (one of them may have had this address).
        std::erase_if(mLayouts, [](const auto& entry) { return entry.second.Controller.expired(); });
        ControllerLayout& layout = mLayouts[controller.get()];
        layout.Controller = controller;
        return layout;
    }

    glm::vec2 AnimatorGraphLayout::GetStatePosition(const Shared<AnimatorController>& controller, size_t state) const
    {
        const ControllerLayout* layout = Find(controller);
        const AnimatorState* placed = layout != nullptr ? controller->GetState(state) : nullptr;
        if (placed != nullptr)
        {
            const auto position = layout->States.find(placed->Id);
            if (position != layout->States.end())
            {
                return position->second;
            }
        }
        return GetDefaultStatePosition(state);
    }

    void AnimatorGraphLayout::SetStatePosition(const Shared<AnimatorController>& controller, size_t state, glm::vec2 position)
    {
        const AnimatorState* placed = controller->GetState(state);
        if (placed != nullptr)
        {
            FindOrCreate(controller).States[placed->Id] = position;
        }
    }

    glm::vec2 AnimatorGraphLayout::GetAnyStatePosition(const Shared<AnimatorController>& controller) const
    {
        const ControllerLayout* layout = Find(controller);
        return layout != nullptr ? layout->AnyState : ControllerLayout().AnyState;
    }

    void AnimatorGraphLayout::SetAnyStatePosition(const Shared<AnimatorController>& controller, glm::vec2 position)
    {
        FindOrCreate(controller).AnyState = position;
    }
}
