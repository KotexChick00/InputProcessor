#include <Editor/History/HistoryStack.hpp>
#include <ranges>

namespace Editor
{
    void HistoryStack::Push(Unique<IHistoryStep> step, const HistoryLabel& label)
    {
        // A clean state stays one that Undo comes back to, so nothing joins the step that led to it
        const bool merges = !label.MergeKey.empty() && label.MergeKey == mMergeKey &&
            label.Time - mMergeTime <= MergeWindow && !IsClean();
        mMergeKey = label.MergeKey;
        mMergeTime = label.Time;

        mEntries.resize(mDoneCount);
        if (!merges)
        {
            mEntries.push_back({{}, label.Name, 0});
            ++mDoneCount;
        }
        mEntries.back().Steps.push_back(std::move(step));
        mEntries.back().State = ++mLastState;

        if (mEntries.size() > MaxSteps)
        {
            mFirstState = mEntries.front().State;
            mEntries.pop_front();
            --mDoneCount;
        }
    }

    bool HistoryStack::Undo()
    {
        if (mDoneCount == 0)
        {
            return false;
        }
        mMergeKey.clear();
        --mDoneCount;
        for (const Unique<IHistoryStep>& step : mEntries[mDoneCount].Steps | std::views::reverse)
        {
            step->Undo();
        }
        return true;
    }

    bool HistoryStack::Redo()
    {
        if (mDoneCount == mEntries.size())
        {
            return false;
        }
        mMergeKey.clear();
        for (const Unique<IHistoryStep>& step : mEntries[mDoneCount].Steps)
        {
            step->Redo();
        }
        ++mDoneCount;
        return true;
    }

    std::string HistoryStack::GetUndoName() const
    {
        return mDoneCount > 0 ? mEntries[mDoneCount - 1].Name : std::string();
    }

    std::string HistoryStack::GetRedoName() const
    {
        return mDoneCount < mEntries.size() ? mEntries[mDoneCount].Name : std::string();
    }

    void HistoryStack::Clear()
    {
        mEntries.clear();
        mDoneCount = 0;
        mMergeKey.clear();
        mFirstState = ++mLastState;
        MarkSaved();
    }

    bool HistoryStack::IsClean() const
    {
        return mCleanStates.contains(GetState());
    }

    void HistoryStack::MarkClean()
    {
        mCleanStates.insert(GetState());
    }

    void HistoryStack::MarkSaved()
    {
        mCleanStates = {GetState()};
    }

    void HistoryStack::MarkUnsaved()
    {
        mCleanStates.clear();
    }

    uint64_t HistoryStack::GetState() const
    {
        return mDoneCount > 0 ? mEntries[mDoneCount - 1].State : mFirstState;
    }
}
