#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>

namespace CoreEngine
{
    class Node;

    // Added by a Node to its actor so the Node of an entity can be found (Node::FromEntity), e.g. by the
    // TransformComponent to reach its parent's transform. Don't add or remove it yourself.
    class CORE_API NodeComponent : public ECS::IComponent
    {
    public:
        explicit NodeComponent(Node* node)
            : mNode(node)
        {
        }

        CORE_FORCE_INLINE Node* GetNode() const { return mNode; }

    private:
        Node* mNode = nullptr; // Borrowed, the Node owns the actor
    };
}
