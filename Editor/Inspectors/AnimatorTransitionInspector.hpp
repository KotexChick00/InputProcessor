#pragma once
#include <Systems/Animation/StateMachine/AnimatorController.hpp>

class wxPropertyGrid;

namespace Editor
{
    // The fields the Animator panel shows for a transition selected on the graph, with one category per condition. Each
    // field is bound to its PropertyEdit.
    class AnimatorTransitionInspector
    {
    public:
        // The transition as in AnimationEditing::FindTransition; nothing is shown when there is none.
        static void Populate(
            wxPropertyGrid& grid,
            const Shared<CoreEngine::AnimatorController>& controller,
            size_t fromState,
            size_t transitionIndex
        );
    };
}
