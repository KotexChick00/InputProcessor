#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

static void TestControllerRecordRoundTrip()
{
    const Shared<AnimatorController> controller = MakeFullController();
    const std::string before = DescribeController(*controller);
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(*controller, nullptr);
    CHECK(record->Matches(*controller) && DescribeController(*controller) == before);
    const Shared<AnimationClip> idle = controller->FindClip("Idle");
    const Shared<AnimationClip> run = controller->FindClip("Run");
    const IAnimationTrack* untouched = run->GetTracks().front().get();

    // Everything goes or changes
    controller->SetName("Villain");
    controller->RemoveParameter("Speed");
    controller->RenameParameter(0, "Lives");
    controller->SetParameterDefault(1, AnimatorParameterValue::MakeFloat(9));
    controller->AddParameter("New", AnimatorParameterSpec::Bool);
    controller->RemoveState(0);
    controller->GetState(0)->Speed = 3;
    controller->GetState(0)->Name = "Walk";
    controller->AddTransition(0, 1);
    controller->RemoveTransition(AnimatorController::NoIndex, 0);
    controller->SetDefaultState(0);
    controller->RemoveClip(run.get());
    controller->CreateClip("New");
    idle->SetName("Stand");
    idle->SetWrapMode(AnimationWrapMode::Once);
    idle->SetLength(7);
    idle->RemoveTrack(idle->GetTracks().front().get());
    idle->GetTracks().front()->SetKeyTime(0, 0.6f);
    idle->AddTrack("Leg", "Transform.Scale");
    CHECK(!record->Matches(*controller));
    const std::string after = DescribeController(*controller);
    const Shared<const ControllerRecord> changed = ControllerRecord::Capture(*controller, record.get());

    const uint64_t version = controller->GetVersion();
    record->Apply(*controller);
    CHECK(DescribeController(*controller) == before && record->Matches(*controller) && !changed->Matches(*controller));
    CHECK(controller->GetVersion() != version); // The animators have to bind again
    CHECK(run->GetTracks().front().get() == untouched);
    changed->Apply(*controller);
    CHECK(DescribeController(*controller) == after && changed->Matches(*controller) && !record->Matches(*controller));
    // The record gives copies away: an edit doesn't reach it
    record->Apply(*controller);
    idle->GetTracks().front()->SetKeyTime(0, 5);
    record->Apply(*controller);
    CHECK(DescribeController(*controller) == before);
}

// Any one difference shows, or an edit would get no step.
static void TestControllerRecordMatches()
{
    using Edit = std::function<void(AnimatorController&)>;
    const std::vector<Edit> edits = {
        [](AnimatorController& c) { c.SetName("Other"); },
        [](AnimatorController& c) { c.SetDefaultState(0); },
        [](AnimatorController& c) { c.RenameParameter(0, "Other"); },
        [](AnimatorController& c) { c.SetParameterDefault(0, AnimatorParameterValue::MakeFloat(0.6f)); },
        [](AnimatorController& c) { c.SetParameterDefault(3, AnimatorParameterValue::MakeBool(false)); },
        [](AnimatorController& c) { c.AddParameter("Other", AnimatorParameterSpec::Float); },
        [](AnimatorController& c) { c.GetState(0)->Name = "Other"; },
        [](AnimatorController& c) { c.GetState(0)->Speed = 2; },
        [](AnimatorController& c) { c.GetState(0)->Clip = nullptr; },
        [](AnimatorController& c) { c.GetState(0)->Id = 100; },
        [](AnimatorController& c) { c.AddState("Other"); },
        [](AnimatorController& c) { c.AddTransition(2, 0); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().TargetState = 2; },
        [](AnimatorController& c) { c.GetTransitions(0)->front().Duration = 0.2f; },
        [](AnimatorController& c) { c.GetTransitions(1)->front().HasExitTime = false; },
        [](AnimatorController& c) { c.GetTransitions(1)->front().ExitTime = 0.5f; },
        [](AnimatorController& c) { c.GetTransitions(0)->front().RemoveCondition(1); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().GetConditions()[0]->SetThreshold(0.3f); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().GetConditions()[0]->SetParameter("Count"); },
        [](AnimatorController& c) {
            c.GetTransitions(0)->front().SetCondition(
                0, AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Speed", 0.25f)
            );
        },
        [](AnimatorController& c) { c.GetTransitions(AnimatorController::NoIndex)->front().Duration = 1; },
        [](AnimatorController& c) { c.CreateClip("Other"); },
        [](AnimatorController& c) { c.GetClips()[0]->SetName("Other"); },
        [](AnimatorController& c) { c.GetClips()[0]->SetWrapMode(AnimationWrapMode::Once); },
        [](AnimatorController& c) { c.GetClips()[0]->SetLength(3); },
        [](AnimatorController& c) { c.GetClips()[0]->AddTrack("Arm", "Transform.Scale"); },
        [](AnimatorController& c) { c.GetClips()[1]->GetTracks()[0]->RemoveKey(1); },
    };
    for (size_t i = 0; i < edits.size(); ++i)
    {
        const Shared<AnimatorController> controller = MakeFullController();
        const std::string before = DescribeController(*controller);
        const Shared<const ControllerRecord> record = ControllerRecord::Capture(*controller, nullptr);
        CHECK(record->Matches(*controller));
        edits[i](*controller);
        const bool isSeen = !record->Matches(*controller) && DescribeController(*controller) != before;
        record->Apply(*controller);
        const bool isUndone = record->Matches(*controller) && DescribeController(*controller) == before;
        if (!isSeen || !isUndone)
        {
            std::cerr << "    edit " << i << "\n";
        }
        CHECK(isSeen && isUndone);
    }
}

static void TestControllerRecordEmpty()
{
    AnimatorController controller("Empty");
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(controller, nullptr);
    controller.AddState("Idle", controller.CreateClip("Idle"));
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    const Shared<const ControllerRecord> filled = ControllerRecord::Capture(controller, record.get());
    record->Apply(controller);
    CHECK(controller.GetStates().empty() && controller.GetDefaultState() == AnimatorController::NoIndex);
    CHECK(controller.GetClips().empty() && controller.GetParameters().empty() && record->Matches(controller));
    filled->Apply(controller);
    CHECK(controller.GetDefaultState() == 0 && filled->Matches(controller));
}

// An id names one state for good: the graph layout keeps the place of its box by it.
static void TestControllerRecordNewStateId()
{
    AnimatorController controller("Hero");
    controller.AddState("Idle");
    const size_t removedId = controller.AddState("Run").Id;
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(controller, nullptr);
    controller.RemoveState(1);
    const size_t laterId = controller.AddState("Later").Id;
    record->Apply(controller);
    CHECK(controller.GetStates().size() == 2 && controller.GetStates()[1].Id == removedId);
    const size_t newId = controller.AddState("New").Id;
    CHECK(newId != removedId && newId != laterId && newId != controller.GetStates()[0].Id);
}

static void TestControllerRecordSharesTracks()
{
    const Shared<AnimatorController> controller = MakeFullController();
    const Shared<const ControllerRecord> before = ControllerRecord::Capture(*controller, nullptr);
    controller->FindClip("Idle")->GetTracks()[0]->SetKeyTime(0, 0.1f);
    const Shared<const ControllerRecord> after = ControllerRecord::Capture(*controller, before.get());
    CHECK(before->GetClips().size() == 2 && after->GetClips().size() == 2);
    if (before->GetClips().size() == 2 && after->GetClips().size() == 2)
    {
        CHECK(before->GetClips()[0].Tracks[0] != after->GetClips()[0].Tracks[0]);
        CHECK(before->GetClips()[0].Tracks[1] == after->GetClips()[0].Tracks[1]);
        CHECK(before->GetClips()[1].Tracks == after->GetClips()[1].Tracks);
    }
    // One goes: the others are still the same, at another place
    controller->FindClip("Idle")->RemoveTrack(controller->FindClip("Idle")->GetTracks()[0].get());
    const Shared<const ControllerRecord> removed = ControllerRecord::Capture(*controller, after.get());
    CHECK(removed->GetClips().size() == 2 && removed->GetClips()[0].Tracks.size() == 1);
    CHECK(!removed->GetClips().empty() && removed->GetClips()[0].Tracks[0] == before->GetClips()[0].Tracks[1]);
}

std::vector<TestCase> GetControllerRecordTests()
{
    return {
        {"ControllerRecordRoundTrip", TestControllerRecordRoundTrip},
        {"ControllerRecordMatches", TestControllerRecordMatches},
        {"ControllerRecordEmpty", TestControllerRecordEmpty},
        {"ControllerRecordNewStateId", TestControllerRecordNewStateId},
        {"ControllerRecordSharesTracks", TestControllerRecordSharesTracks},
    };
}
