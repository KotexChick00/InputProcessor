#pragma once
#include <pch.h>
#include <Systems/Animation/StateMachine/AnimatorController.hpp>
#include <glm/glm.hpp>
#include <unordered_map>

namespace Editor
{
    // Where the Animator graph draws the boxes of each AnimatorController: Editor-only data, kept out of the
    // runtime controller. Callers name a state by its index; its position is kept under its AnimatorState::Id, so it stays
    // with the state when others are removed. A state never placed (added by code, or before the graph saw it) gets a
    // default spot next to the previous ones.
    class AnimatorGraphLayout
    {
    public:
        glm::vec2 GetStatePosition(const Shared<CoreEngine::AnimatorController>& controller, size_t state) const;
        void SetStatePosition(const Shared<CoreEngine::AnimatorController>& controller, size_t state, glm::vec2 position);
        glm::vec2 GetAnyStatePosition(const Shared<CoreEngine::AnimatorController>& controller) const;
        void SetAnyStatePosition(const Shared<CoreEngine::AnimatorController>& controller, glm::vec2 position);

    private:
        struct ControllerLayout
        {
            std::weak_ptr<CoreEngine::AnimatorController> Controller; // Detects a new controller at a reused address
            std::unordered_map<size_t, glm::vec2> States;             // By AnimatorState::Id
            glm::vec2 AnyState = glm::vec2(20.f, 20.f);
        };

        // Null when the controller has no layout yet.
        const ControllerLayout* Find(const Shared<CoreEngine::AnimatorController>& controller) const;
        ControllerLayout& FindOrCreate(const Shared<CoreEngine::AnimatorController>& controller);

    private:
        std::unordered_map<const CoreEngine::AnimatorController*, ControllerLayout> mLayouts;
    };
}
