#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/Animation/AnimatorSelection.hpp>

namespace Editor
{
    using CoreEngine::AnimatorComponent;
    using CoreEngine::Node;

    bool AnimatorSelection::Follow(Node* selected)
    {
        Node* node = AnimationEditing::FindAnimatorNode(selected);
        const AnimatorComponent* animator = node != nullptr ? node->GetComponent<AnimatorComponent>() : nullptr;
        Shared<CoreEngine::AnimatorController> controller = animator != nullptr ? animator->GetController() : nullptr;

        const bool changed = node != mNode || controller != mController;
        mNode = node;
        mController = std::move(controller);
        return changed;
    }

    bool AnimatorSelection::NodeRemoving(const Node& removed)
    {
        if (mNode == nullptr || (mNode != &removed && !removed.IsAncestorOf(mNode)))
        {
            return false;
        }
        Clear();
        return true;
    }

    void AnimatorSelection::Clear()
    {
        mNode = nullptr;
        mController = nullptr;
    }

    AnimatorComponent* AnimatorSelection::GetAnimator() const
    {
        return mNode != nullptr ? mNode->GetComponent<AnimatorComponent>() : nullptr;
    }
}
