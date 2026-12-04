#include <Editor/Animation/AnimatorGraphLayout.hpp>
#include <iterator>

namespace Editor
{
    using CoreEngine::AnimatorController;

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
        if (layout != nullptr && state < layout->States.size() && layout->States[state].has_value())
        {
            return *layout->States[state];
        }
        return GetDefaultStatePosition(state);
    }

    void AnimatorGraphLayout::SetStatePosition(const Shared<AnimatorController>& controller, size_t state, glm::vec2 position)
    {
        ControllerLayout& layout = FindOrCreate(controller);
        if (state >= layout.States.size())
        {
            layout.States.resize(state + 1);
        }
        layout.States[state] = position;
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

    void AnimatorGraphLayout::RemoveState(const Shared<AnimatorController>& controller, size_t state)
    {
        const ControllerLayout* found = Find(controller);
        if (found == nullptr || state >= found->States.size())
        {
            return;
        }
        ControllerLayout& layout = FindOrCreate(controller);
        layout.States.erase(std::next(layout.States.begin(), static_cast<std::ptrdiff_t>(state)));
    }
}
