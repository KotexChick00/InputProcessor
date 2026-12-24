#pragma once
#include <pch.h>
#include <Editor/History/ComponentRecorders.hpp>
#include <Editor/History/ControllerRecord.hpp>
#include <Editor/History/SceneNodeIds.hpp>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Editor
{
    // One node at one moment. It never changes: the steps and the SceneRecord share it.
    struct NodeRecord
    {
        std::string Name;
        std::vector<SceneNodeId> Children; // In order
        std::vector<Shared<const IComponentRecord>>
            Components; // In the order of ComponentRecorders::GetAll; null: none
    };

    struct NodeChange
    {
        SceneNodeId Id = NoSceneNode;
        Shared<const NodeRecord> Before; // Null: the node didn't exist
        Shared<const NodeRecord> After;  // Null: it doesn't any more
    };

    // Of an animator's controller, which is an object of its own that several nodes can share. The nodes only know which
    // one they have.
    struct ControllerChange
    {
        Shared<CoreEngine::AnimatorController> Controller;
        Shared<const ControllerRecord> Before;
        Shared<const ControllerRecord> After;
    };

    // What an edit did to the scene. What stayed as it was isn't in it.
    struct SceneChange
    {
        std::vector<NodeChange> Nodes;
        std::vector<ControllerChange> Controllers;

        bool IsEmpty() const { return Nodes.empty() && Controllers.empty(); }
    };

    // The scene as it was at the last edit. Compared with the scene it tells what an edit changed, so no command has to
    // say so; and it makes such a change backwards or again.
    class SceneRecord
    {
    public:
        using NodeRemoving = std::function<void(const CoreEngine::Node&)>;

        // Records the scene below root (and root itself), which is another one from now on.
        void Reset(CoreEngine::Node& root);
        void Clear();
        // What differs from the record, which then holds the scene as it is now. The values an animation wrote aren't
        // part of the scene (AnimatorComponent::SwapSceneValues).
        SceneChange Update();
        // Makes the change backwards (undo) or again, on a scene that is as the record says and whose animators are
        // stopped. A node that goes is alone when removing gets it: its children are in their new place, or get a call
        // of their own. The others stay the same objects.
        void Apply(const SceneChange& change, bool undo, const NodeRemoving& removing);
        // The topmost node the last Apply made again, null when it made none.
        CoreEngine::Node* GetRestoredNode() const;
        // The id of a node of the scene: the same one after an undo or a redo made the node again.
        SceneNodeId GetNodeId(const CoreEngine::Node& node) { return mIds.GetId(node); }

    private:
        struct KnownNode
        {
            Shared<const NodeRecord> Record;
            uint64_t LastSeen = 0; // The number of the Update that found it
        };

        struct KnownController
        {
            std::weak_ptr<CoreEngine::AnimatorController> Controller; // The nodes and the steps keep it
            Shared<const ControllerRecord> Record;
        };

        // The changes of the controllers known so far. Then the new ones among those of the scene are known too: that is
        // no change, the node that got one is.
        std::vector<ControllerChange> UpdateControllers(
            const std::vector<Shared<CoreEngine::AnimatorController>>& controllers
        );

        // A null record: there is no such node.
        void SetRecord(SceneNodeId id, const Shared<const NodeRecord>& record);

        SceneNodeIds mIds;
        SceneNodeId mRoot = NoSceneNode;
        std::unordered_map<SceneNodeId, KnownNode> mNodes;
        // The ones of deleted nodes stay as long as a step can bring them back, so an edit after that is seen.
        std::unordered_map<const CoreEngine::AnimatorController*, KnownController> mControllers;
        uint64_t mUpdateCount = 0;
        SceneNodeId mRestored = NoSceneNode;
    };
}
