#pragma once
#include <pch.h>
#include <Editor/History/HistoryStack.hpp>
#include <Editor/History/SceneRecord.hpp>
#include <string>

namespace Editor
{
    // The edits of the scene, to undo and redo. An edit is made first, by whatever code; Commit then finds out what it
    // changed. All it keeps of a node is its values and its SceneNodeId.
    class SceneHistory
    {
    public:
        // removing: called with each node that Undo or Redo is about to destroy.
        explicit SceneHistory(SceneRecord::NodeRemoving removing = {});
        SceneHistory(const SceneHistory&) = delete;
        SceneHistory& operator=(const SceneHistory&) = delete;

        // A new scene: no steps, and nothing to lose.
        void Reset(CoreEngine::Node& root);
        // Before the scene goes.
        void Clear();

        // What changed since the last call becomes a step. False when nothing did.
        bool Commit(const HistoryLabel& label);
        // An edit that nobody committed becomes a step of its own. time as in HistoryLabel.
        void CommitUncommitted(float time);
        // False when there is nothing to undo (or redo). The animators are stopped before. CommitUncommitted runs first.
        bool Undo(float time);
        bool Redo(float time);
        std::string GetUndoName() const { return mStack.GetUndoName(); }
        std::string GetRedoName() const { return mStack.GetRedoName(); }
        // The topmost node the last Undo or Redo made again, null when it made none.
        CoreEngine::Node* GetRestoredNode() const { return mRecord.GetRestoredNode(); }
        SceneNodeId GetNodeId(const CoreEngine::Node& node) { return mRecord.GetNodeId(node); }

        // Whether the scene holds edits that are in no file (HistoryStack::IsClean).
        bool IsChanged() const { return !mStack.IsClean(); }
        void MarkClean() { mStack.MarkClean(); }
        void MarkSaved() { mStack.MarkSaved(); }
        void MarkUnsaved() { mStack.MarkUnsaved(); }

    private:
        static constexpr const char* UncommittedName = "Edit Scene";

        SceneRecord::NodeRemoving mRemoving;
        SceneRecord mRecord;
        HistoryStack mStack; // Its steps use the two above
    };
}
