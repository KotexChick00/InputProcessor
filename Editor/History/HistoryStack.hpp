#pragma once
#include <pch.h>
#include <Editor/History/IHistoryStep.hpp>
#include <deque>
#include <set>
#include <string>
#include <vector>

namespace Editor
{
    // What an edit is called, and whether it goes on with the one before.
    struct HistoryLabel
    {
        std::string Name;     // As the Edit menu shows it: "Move Cube"
        std::string MergeKey; // Not empty: with the same key soon after (MergeWindow) it joins the last step
        float Time = 0.0f;    // Seconds (Time::GetTimeNow); the stack has no clock of its own
    };

    // The order of the steps and which of them are done. It knows nothing of what a step changes. It also knows which
    // states of the scene are clean (in a file, or new), so undoing back to one says that nothing would be lost.
    class HistoryStack
    {
    public:
        static constexpr size_t MaxSteps = 100;    // The oldest step goes when one more comes
        static constexpr float MergeWindow = 1.0f; // Seconds since the last push

        // A step that is already done (Redo isn't called). The undone steps are gone.
        void Push(Unique<IHistoryStep> step, const HistoryLabel& label);
        // False when there is nothing to undo.
        bool Undo();
        // False when there is nothing to redo.
        bool Redo();
        // Of the step Undo would take back; empty when there is none.
        std::string GetUndoName() const;
        std::string GetRedoName() const;

        // Forgets every step; the state there is now is clean.
        void Clear();
        bool IsClean() const;
        // This state is clean too.
        void MarkClean();
        // Only this state is: the file that held an earlier one may just have been written over.
        void MarkSaved();
        // None is any more: that file holds something else now.
        void MarkUnsaved();

    private:
        // One line of the Edit menu: the steps that were merged into it, in the order they were made.
        struct Entry
        {
            std::vector<Unique<IHistoryStep>> Steps;
            std::string Name;
            uint64_t State = 0; // Of the scene after it
        };

        uint64_t GetState() const;

        std::deque<Entry> mEntries; // The done ones, then the undone ones
        size_t mDoneCount = 0;

        // Every state of the scene has a number of its own, never used again: a state that can't be reached any more
        // can't be taken for a clean one.
        uint64_t mFirstState = 0; // Before the first entry
        uint64_t mLastState = 0;  // The highest number given so far
        std::set<uint64_t> mCleanStates = {0};

        std::string mMergeKey; // Of the last push; empty when nothing may join it
        float mMergeTime = 0.0f;
    };
}
