#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// Writes down what it is asked.
class LoggedStep : public Editor::IHistoryStep
{
public:
    LoggedStep(std::string name, std::vector<std::string>& log)
        : mName(std::move(name))
        , mLog(&log)
    { }

    void Undo() override { mLog->push_back("undo " + mName); }
    void Redo() override { mLog->push_back("redo " + mName); }

private:
    std::string mName;
    std::vector<std::string>* mLog;
};

// A stack whose steps write into Log.
struct LoggedHistory
{
    HistoryStack Stack;
    std::vector<std::string> Log;

    void Push(const std::string& name, const std::string& mergeKey = "", float time = 0.0f)
    {
        Stack.Push(std::make_unique<LoggedStep>(name, Log), {name, mergeKey, time});
    }

    // What the steps were asked since the last call.
    std::vector<std::string> TakeLog() { return std::exchange(Log, {}); }
};

static void TestHistoryStackOrder()
{
    using Log = std::vector<std::string>;
    LoggedHistory history;
    CHECK(!history.Stack.Undo() && !history.Stack.Redo());
    CHECK(history.Stack.GetUndoName().empty() && history.Stack.GetRedoName().empty());

    history.Push("A");
    history.Push("B");
    CHECK(history.TakeLog().empty()); // Both are done already
    CHECK(history.Stack.GetUndoName() == "B" && history.Stack.GetRedoName().empty());
    CHECK(history.Stack.Undo() && history.Stack.GetUndoName() == "A" && history.Stack.GetRedoName() == "B");
    CHECK(history.Stack.Undo() && history.Stack.GetUndoName().empty() && history.Stack.GetRedoName() == "A");
    CHECK(!history.Stack.Undo());
    CHECK(history.TakeLog() == Log({"undo B", "undo A"}));
    CHECK(history.Stack.Redo() && history.Stack.Redo() && !history.Stack.Redo());
    CHECK(history.TakeLog() == Log({"redo A", "redo B"}));

    history.Stack.Clear();
    CHECK(!history.Stack.Undo() && !history.Stack.Redo() && history.TakeLog().empty());
}

static void TestHistoryStackNewEditDropsRedo()
{
    LoggedHistory history;
    history.Push("A");
    history.Push("B");
    CHECK(history.Stack.Undo() && history.Stack.Undo());
    history.Push("C");
    CHECK(history.Stack.GetRedoName().empty() && !history.Stack.Redo());
    history.TakeLog();
    CHECK(history.Stack.Undo() && !history.Stack.Undo());
    CHECK(history.TakeLog() == std::vector<std::string>({"undo C"}));
}

// Holding the arrow of a number field is one step, not fifty.
static void TestHistoryStackMerge()
{
    using Log = std::vector<std::string>;
    {
        // The window counts from the last push, not from the first one
        LoggedHistory history;
        history.Push("1", "length", 0.0f);
        history.Push("2", "length", 0.9f);
        history.Push("3", "length", 1.8f);
        CHECK(history.Stack.GetUndoName() == "1");
        CHECK(history.Stack.Undo() && !history.Stack.Undo());
        CHECK(history.TakeLog() == Log({"undo 3", "undo 2", "undo 1"}));
        CHECK(history.Stack.Redo() && !history.Stack.Redo());
        CHECK(history.TakeLog() == Log({"redo 1", "redo 2", "redo 3"}));

        // Undone and made again it is over: what follows is another edit
        history.Push("4", "length", 1.9f);
        CHECK(history.Stack.Undo() && history.TakeLog() == Log({"undo 4"}));
    }
    // Too late, another field, no key
    const auto countSteps = [](const std::string& firstKey, const std::string& secondKey, float secondTime) {
        LoggedHistory history;
        history.Push("1", firstKey, 5.0f);
        history.Push("2", secondKey, secondTime);
        size_t steps = 0;
        while (history.Stack.Undo())
        {
            ++steps;
        }
        return steps;
    };
    CHECK(countSteps("length", "length", 5.5f) == 1);
    CHECK(countSteps("length", "length", 6.1f) == 2);
    CHECK(countSteps("length", "speed", 5.5f) == 2);
    CHECK(countSteps("", "", 5.0f) == 2);
}

// Merged into the exported state, the later edit could not be undone without leaving it.
static void TestHistoryStackMergeKeepsSavedState()
{
    LoggedHistory history;
    history.Push("1", "length", 0.0f);
    history.Stack.MarkSaved();
    history.Push("2", "length", 0.1f);
    CHECK(!history.Stack.IsClean());
    CHECK(history.Stack.Undo() && history.Stack.IsClean());
    CHECK(history.TakeLog() == std::vector<std::string>({"undo 2"}));
}

static void TestHistoryStackClean()
{
    {
        LoggedHistory history;
        CHECK(history.Stack.IsClean());
        history.Push("A");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
        CHECK(history.Stack.Redo() && !history.Stack.IsClean());
    }
    {
        // Exported after A: the state before it is in no file any more
        LoggedHistory history;
        history.Push("A");
        history.Stack.MarkSaved();
        CHECK(history.Stack.IsClean());
        history.Push("B");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        CHECK(history.Stack.Redo() && history.Stack.IsClean());

        // Another edit instead of A: the exported state can't be reached again
        CHECK(history.Stack.Undo());
        history.Push("C");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean() && !history.Stack.Undo());
        CHECK(history.Stack.Redo() && !history.Stack.IsClean() && !history.Stack.Redo());
    }
    {
        // A model opened in a new scene: both are clean
        LoggedHistory history;
        history.Push("Open");
        history.Stack.MarkClean();
        CHECK(history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
    }
    {
        LoggedHistory history;
        history.Push("A");
        history.Stack.Clear(); // A new scene
        CHECK(history.Stack.IsClean());
    }
    {
        // Something else was written over the file
        LoggedHistory history;
        history.Push("Open");
        history.Stack.MarkClean();
        history.Push("A");
        history.Stack.MarkUnsaved();
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        history.Stack.MarkSaved();
        CHECK(history.Stack.IsClean());
    }
}

static void TestHistoryStackLimit()
{
    LoggedHistory history;
    for (size_t i = 0; i <= HistoryStack::MaxSteps; ++i)
    {
        history.Push(std::to_string(i));
    }
    size_t undone = 0;
    while (history.Stack.Undo())
    {
        ++undone;
    }
    CHECK(undone == HistoryStack::MaxSteps && history.Log.back() == "undo 1"); // The oldest one, 0, is gone
    CHECK(!history.Stack.IsClean());                                           // With it the way back to the new scene
    CHECK(history.Stack.GetRedoName() == "1");
}

// Typing on in a field after an Undo is a new edit: joined, it would sit in the step before the undone one.
static void TestHistoryStackUndoEndsMerge()
{
    LoggedHistory history;
    history.Push("A", "", 0.0f);
    history.Push("B", "length", 0.1f);
    CHECK(history.Stack.Undo());
    history.Push("C", "length", 0.2f);
    CHECK(history.Stack.GetUndoName() == "C");
    history.TakeLog();
    CHECK(history.Stack.Undo() && history.TakeLog() == std::vector<std::string>({"undo C"}));
    CHECK(history.Stack.GetUndoName() == "A");
}

static void TestHistoryStackLimitEdges()
{
    {
        // The state after the dropped step is the one all the Undos end at: saved there, nothing is lost
        LoggedHistory history;
        history.Push("0");
        history.Stack.MarkSaved();
        for (size_t i = 1; i <= HistoryStack::MaxSteps; ++i)
        {
            history.Push(std::to_string(i));
        }
        size_t undone = 0;
        while (history.Stack.Undo())
        {
            ++undone;
        }
        CHECK(undone == HistoryStack::MaxSteps && history.Stack.IsClean());
    }
    {
        // A full history loses no step to a push that joins the last one
        LoggedHistory history;
        for (size_t i = 0; i + 1 < HistoryStack::MaxSteps; ++i)
        {
            history.Push(std::to_string(i));
        }
        history.Push("drag", "length", 0.0f);
        history.Push("drag on", "length", 0.5f);
        size_t undone = 0;
        while (history.Stack.Undo())
        {
            ++undone;
        }
        CHECK(undone == HistoryStack::MaxSteps && history.Log.back() == "undo 0");
    }
}

std::vector<TestCase> GetHistoryStackTests()
{
    return {
        {"HistoryStackOrder", TestHistoryStackOrder},
        {"HistoryStackNewEditDropsRedo", TestHistoryStackNewEditDropsRedo},
        {"HistoryStackMerge", TestHistoryStackMerge},
        {"HistoryStackMergeKeepsSavedState", TestHistoryStackMergeKeepsSavedState},
        {"HistoryStackClean", TestHistoryStackClean},
        {"HistoryStackLimit", TestHistoryStackLimit},
        {"HistoryStackUndoEndsMerge", TestHistoryStackUndoEndsMerge},
        {"HistoryStackLimitEdges", TestHistoryStackLimitEdges},
    };
}
