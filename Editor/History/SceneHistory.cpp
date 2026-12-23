#include <Editor/History/SceneHistory.hpp>
#include <Editor/History/SceneStep.hpp>

namespace Editor
{
    SceneHistory::SceneHistory(SceneRecord::NodeRemoving removing)
        : mRemoving(std::move(removing))
    { }

    void SceneHistory::Reset(CoreEngine::Node& root)
    {
        mStack.Clear();
        mRecord.Reset(root);
    }

    void SceneHistory::Clear()
    {
        mStack.Clear();
        mRecord.Clear();
    }

    bool SceneHistory::Commit(const HistoryLabel& label)
    {
        SceneChange change = mRecord.Update();
        if (change.IsEmpty())
        {
            return false;
        }
        mStack.Push(std::make_unique<SceneStep>(mRecord, std::move(change), mRemoving), label);
        return true;
    }

    void SceneHistory::CommitUncommitted(float time)
    {
        Commit({UncommittedName, "", time});
    }

    bool SceneHistory::Undo(float time)
    {
        CommitUncommitted(time);
        return mStack.Undo();
    }

    bool SceneHistory::Redo(float time)
    {
        CommitUncommitted(time);
        return mStack.Redo();
    }
}
