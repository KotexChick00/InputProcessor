#include <Scene/Node.hpp>
#include <Scene/NodeComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    Node::Node(std::string name)
        : mName(std::move(name))
        , mActor(ECS::CreateActor())
    {
        mActor.AddComponent<NodeComponent>(this);
    }

    Node::~Node()
    {
        // Children first, so their actors go before the parent's (and never see a dead parent).
        DestroyChildren();

        // After ECS::Shutdown the actor is already gone.
        if (mActor.IsValid())
        {
            mActor.Destroy();
        }
    }

    Unique<Node> Node::Create(std::string name)
    {
        return std::make_unique<Node>(std::move(name));
    }

    Node* Node::FromEntity(ECS::EntityID entityID)
    {
        const NodeComponent* component = ECS::ComponentManager::GetInstance().GetComponentByEntityID<NodeComponent>(entityID);
        return component != nullptr ? component->GetNode() : nullptr;
    }

    Node* Node::GetRoot()
    {
        Node* node = this;
        while (node->mParent != nullptr)
        {
            node = node->mParent;
        }
        return node;
    }

    const Node* Node::GetRoot() const
    {
        return const_cast<Node*>(this)->GetRoot();
    }

    Node* Node::GetChild(size_t index) const
    {
        return index < mChildren.size() ? mChildren[index].get() : nullptr;
    }

    Node* Node::FindChild(std::string_view name, bool recursive) const
    {
        for (const Unique<Node>& child : mChildren)
        {
            if (child->mName == name)
            {
                return child.get();
            }
            if (recursive)
            {
                if (Node* found = child->FindChild(name, true))
                {
                    return found;
                }
            }
        }
        return nullptr;
    }

    bool Node::IsAncestorOf(const Node* node) const
    {
        for (const Node* current = node != nullptr ? node->mParent : nullptr; current != nullptr; current = current->mParent)
        {
            if (current == this)
            {
                return true;
            }
        }
        return false;
    }

    Node* Node::CreateChild(std::string name)
    {
        return AddChild(Create(std::move(name)), false);
    }

    Node* Node::AddChild(Unique<Node>&& child, bool keepWorldTransform)
    {
        if (!child)
        {
            IP_ENGINE_WARN("Can't add a null child to node '{}'!", mName);
            return nullptr;
        }
        if (child->mParent != nullptr)
        {
            IP_ENGINE_WARN("Node '{}' already has a parent, use SetParent to move it!", child->mName);
            return nullptr;
        }
        // A root is never below this node, but this node may be inside the child's subtree.
        if (child.get() == this || child->IsAncestorOf(this))
        {
            IP_ENGINE_WARN("Can't add node '{}' under itself or one of its descendants!", child->mName);
            return nullptr;
        }

        WorldMatrices world;
        if (keepWorldTransform)
        {
            child->CaptureWorldMatrices(world);
        }

        Node* result = child.get();
        result->mParent = this;
        mChildren.push_back(std::move(child));

        RestoreWorldMatrices(world);
        return result;
    }

    Unique<Node> Node::Detach(bool keepWorldTransform)
    {
        if (mParent == nullptr)
        {
            return nullptr;
        }

        WorldMatrices world;
        if (keepWorldTransform)
        {
            CaptureWorldMatrices(world);
        }
        Unique<Node> self = mParent->ReleaseChild(this);
        RestoreWorldMatrices(world);
        return self;
    }

    bool Node::SetParent(Node* newParent, bool keepWorldTransform)
    {
        if (newParent == nullptr)
        {
            IP_ENGINE_WARN("Can't set a null parent on node '{}', use Detach to make it a root!", mName);
            return false;
        }
        if (mParent == nullptr)
        {
            IP_ENGINE_WARN("Node '{}' is a root, add it with AddChild(std::move(root))!", mName);
            return false;
        }
        if (newParent == this || IsAncestorOf(newParent))
        {
            IP_ENGINE_WARN("Can't move node '{}' under itself or one of its descendants!", mName);
            return false;
        }
        if (newParent == mParent)
        {
            return true;
        }

        WorldMatrices world;
        if (keepWorldTransform)
        {
            CaptureWorldMatrices(world);
        }

        Unique<Node> self = mParent->ReleaseChild(this);
        mParent = newParent;
        newParent->mChildren.push_back(std::move(self));

        RestoreWorldMatrices(world);
        return true;
    }

    void Node::DestroyChild(Node* child)
    {
        if (child == nullptr || child->mParent != this)
        {
            return;
        }

        // Released first so the child is out of mChildren while its subtree is destroyed.
        Unique<Node> released = ReleaseChild(child);
        released.reset();
    }

    void Node::DestroyChildren()
    {
        // Last to first, popped before being destroyed so mChildren never holds a dead node.
        while (!mChildren.empty())
        {
            Unique<Node> child = std::move(mChildren.back());
            mChildren.pop_back();
            child.reset();
        }
    }

    void Node::CaptureWorldMatrices(WorldMatrices& matrices)
    {
        if (TransformComponent* transform = GetComponent<TransformComponent>())
        {
            matrices.emplace_back(transform, transform->GetModelMatrix());
            if (transform->IsEnabled())
            {
                return; // What is below follows it
            }
        }
        for (const Unique<Node>& child : mChildren)
        {
            child->CaptureWorldMatrices(matrices);
        }
    }

    void Node::RestoreWorldMatrices(const WorldMatrices& matrices)
    {
        for (const auto& [transform, world] : matrices)
        {
            transform->SetWorldMatrix(world);
        }
    }

    Unique<Node> Node::ReleaseChild(Node* child)
    {
        auto found = std::find_if(mChildren.begin(), mChildren.end(), [child](const Unique<Node>& owned) { return owned.get() == child; });
        if (found == mChildren.end())
        {
            return nullptr;
        }

        Unique<Node> released = std::move(*found);
        mChildren.erase(found);
        released->mParent = nullptr;
        return released;
    }
}
