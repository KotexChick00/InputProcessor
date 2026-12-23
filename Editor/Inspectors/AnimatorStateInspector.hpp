#pragma once
#include <Systems/Animation/StateMachine/AnimatorController.hpp>

class wxPropertyGrid;

namespace Editor
{
    // The fields the Animator panel shows for a state selected on the graph, or for Any State. Each field is bound to its
    // PropertyEdit.
    class AnimatorStateInspector
    {
    public:
        // index: a state of the controller; nothing is shown when it has none there.
        static void Populate(
            wxPropertyGrid& grid, const Shared<CoreEngine::AnimatorController>& controller, size_t index
        );
        static void PopulateAnyState(wxPropertyGrid& grid, const CoreEngine::AnimatorController& controller);
    };
}
