#pragma once
#include <pch.h>
#include <ECS/ECS.hpp>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace CoreEngine
{
    class TransformComponent;

    // An object of the scene tree: it owns one actor (its components) and its children. A parent owns its
    // children, so destroying a node destroys its whole subtree. A child's TransformComponent is relative to
    // the transform of its nearest ancestor that has one (a node without a TransformComponent acts as identity).
    //
    // A root node (Node::Create) is owned by the caller (later by the Scene). Release the nodes before
    // ECS::Shutdown (in OnShutdownClient), and don't destroy a node's actor yourself: destroy the node.
    class CORE_API Node
    {
    public:
        explicit Node(std::string name = "Node");
        ~Node();

        Node(const Node&) = delete;
        Node& operator=(const Node&) = delete;

        // A new root node, owned by the caller.
        static Unique<Node> Create(std::string name = "Node");
        // The node owning the entity, nullptr when the entity isn't the actor of a node.
        static Node* FromEntity(ECS::EntityID entityID);

        // --- Identity ---
        CORE_FORCE_INLINE const std::string& GetName() const { return mName; }
        CORE_FORCE_INLINE void SetName(std::string name) { mName = std::move(name); }
        CORE_FORCE_INLINE ECS::Actor GetActor() const { return mActor; }
        CORE_FORCE_INLINE ECS::EntityID GetEntityID() const { return mActor.GetID(); }

        // --- Components (forwarded to the actor) ---
        template <typename T, typename... Args>
        T* AddComponent(Args&&... args)
        {
            return mActor.AddComponent<T>(std::forward<Args>(args)...);
        }

        template <typename T>
        T* GetComponent() const
        {
            return mActor.GetComponent<T>();
        }

        template <typename T>
        bool HasComponent() const
        {
            return mActor.HasComponent<T>();
        }

        template <typename T>
        void RemoveComponent()
        {
            mActor.RemoveComponent<T>();
        }

        // --- Hierarchy ---
        CORE_FORCE_INLINE Node* GetParent() const { return mParent; }
        CORE_FORCE_INLINE bool IsRoot() const { return mParent == nullptr; }
        Node* GetRoot();
        const Node* GetRoot() const;

        CORE_FORCE_INLINE const std::vector<Unique<Node>>& GetChildren() const { return mChildren; }
        CORE_FORCE_INLINE size_t GetChildCount() const { return mChildren.size(); }
        // nullptr when index is out of range.
        Node* GetChild(size_t index) const;
        // First child with that name (depth-first when recursive), nullptr when none.
        Node* FindChild(std::string_view name, bool recursive = false) const;
        // True when node is a child, grandchild, ... of this node (false for the node itself).
        bool IsAncestorOf(const Node* node) const;

        Node* CreateChild(std::string name = "Node");
        // Takes a root node as the last child. With keepWorldTransform the child stays where it is in the
        // world, otherwise its local transform is kept. Returns the child, nullptr when it can't be added: the
        // caller then keeps it (a refused child may own this node, which freeing it would destroy).
        Node* AddChild(Unique<Node>&& child, bool keepWorldTransform = true);
        // Removes this node from its parent and hands it back as a root (nullptr when it's already a root).
        Unique<Node> Detach(bool keepWorldTransform = true);
        // Moves this node (with its subtree) under newParent. Refused (false) for a root node (use
        // newParent->AddChild(std::move(root))), a null parent, the node itself or one of its descendants.
        bool SetParent(Node* newParent, bool keepWorldTransform = true);
        // Destroys a direct child and its subtree. Does nothing when child isn't a direct child.
        void DestroyChild(Node* child);
        void DestroyChildren();

        // Visits this node then its descendants, depth-first in child order (pre-order).
        template <typename TVisit>
        void Traverse(TVisit&& visit)
        {
            visit(*this);
            for (const Unique<Node>& child : mChildren)
            {
                child->Traverse(visit);
            }
        }

        template <typename TVisit>
        void Traverse(TVisit&& visit) const
        {
            visit(*this);
            for (const Unique<Node>& child : mChildren)
            {
                static_cast<const Node&>(*child).Traverse(visit);
            }
        }

    private:
        // Transforms and the world matrices they had.
        using WorldMatrices = std::vector<std::pair<TransformComponent*, glm::mat4>>;
        // Of what has to stay in place when the node gets another parent: the node's own TransformComponent, or without
        // one (or with a disabled one) also the nearest ones below it.
        void CaptureWorldMatrices(WorldMatrices& matrices);
        static void RestoreWorldMatrices(const WorldMatrices& matrices);
        Unique<Node> ReleaseChild(Node* child);

    private:
        std::string mName;
        ECS::Actor mActor;
        Node* mParent = nullptr;             // Borrowed, the parent owns this node
        std::vector<Unique<Node>> mChildren; // Owned, in order
    };
}
