#include <Editor/History/SceneStep.hpp>

namespace Editor
{
    SceneStep::SceneStep(SceneRecord& record, SceneChange change, const SceneRecord::NodeRemoving& removing)
        : mRecord(record)
        , mChange(std::move(change))
        , mRemoving(removing)
    { }

    void SceneStep::Undo()
    {
        mRecord.Apply(mChange, true, mRemoving);
    }

    void SceneStep::Redo()
    {
        mRecord.Apply(mChange, false, mRemoving);
    }
}
