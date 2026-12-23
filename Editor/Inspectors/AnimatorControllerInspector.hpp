#pragma once
#include <Systems/Animation/StateMachine/AnimatorController.hpp>

class wxPropertyGrid;

namespace Editor
{
    // The fields the Animator panel shows when nothing is selected on the graph: the controller, and the default values
    // of its parameters. Each field is bound to its PropertyEdit.
    class AnimatorControllerInspector
    {
    public:
        static void Populate(wxPropertyGrid& grid, const Shared<CoreEngine::AnimatorController>& controller);
    };
}
