#pragma once
#include <pch.h>
#include <ECS/ECS.hpp>
#include <cstdint>
#include <unordered_map>

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    // Names a node of the scene for good: given once and never used again, unlike an EntityID. A deleted node that Undo
    // makes again gets its old one back.
    using SceneNodeId = uint64_t;
    inline constexpr SceneNodeId NoSceneNode = 0;

    // Which living node has which id.
    class SceneNodeIds
    {
    public:
        // Gives the node an id when it has none.
        SceneNodeId GetId(const CoreEngine::Node& node);
        // Null when no node with that id is alive.
        CoreEngine::Node* Find(SceneNodeId id) const;
        // The node is made for one that had this id.
        void Assign(SceneNodeId id, const CoreEngine::Node& node);
        // The node with that id is gone. It may come back with Assign.
        void Forget(SceneNodeId id);
        // Forgets every node; the ids given so far aren't used again.
        void Clear();

    private:
        std::unordered_map<SceneNodeId, CoreEngine::ECS::Actor> mActors;
        std::unordered_map<CoreEngine::ECS::EntityID, SceneNodeId> mIds; // Holds for the actor in mActors only
        SceneNodeId mLastId = NoSceneNode;
    };
}
