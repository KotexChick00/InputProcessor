#pragma once
#include <Editor/History/IHistoryStep.hpp>
#include <Editor/History/SceneRecord.hpp>

namespace Editor
{
    // The step of a SceneChange that is already made. The record and the callback are borrowed: they outlive it.
    class SceneStep : public IHistoryStep
    {
    public:
        SceneStep(SceneRecord& record, SceneChange change, const SceneRecord::NodeRemoving& removing);

        void Undo() override;
        void Redo() override;

    private:
        SceneRecord& mRecord;
        SceneChange mChange;
        const SceneRecord::NodeRemoving& mRemoving;
    };
}
