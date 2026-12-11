#pragma once
#include <pch.h>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>

namespace Editor
{
    // The animator the Animator and Animation panels edit: the node selected in the scene or its nearest ancestor with
    // an AnimatorComponent, and that animator's controller. The node is a borrowed pointer: whoever destroys nodes
    // calls NodeRemoving first, so a panel never uses a freed node and needs no per-frame check.
    class AnimatorSelection
    {
    public:
        // Follows the node selected in the scene (null: nothing). Returns true when the animator node or its
        // controller is not the same as before.
        bool Follow(CoreEngine::Node* selected);

        // Called before removed (and its descendants) is destroyed. Returns true when the animator node was among
        // them and the selection is now empty.
        bool NodeRemoving(const CoreEngine::Node& removed);

        void Clear();

        CoreEngine::Node* GetNode() const { return mNode; }
        const Shared<CoreEngine::AnimatorController>& GetController() const { return mController; }
        // The AnimatorComponent of the node, null when there is none.
        CoreEngine::AnimatorComponent* GetAnimator() const;

    private:
        CoreEngine::Node* mNode = nullptr;
        Shared<CoreEngine::AnimatorController> mController;
    };
}
