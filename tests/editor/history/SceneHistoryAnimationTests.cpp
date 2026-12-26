#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"
#include "SceneHistoryTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;
using namespace SceneHistoryTestHelpers;

// Watching an animation isn't an edit, neither while it holds the nodes nor after it has given them back.
static void TestSceneHistoryPose()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    const Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    const Node* other = scene.Add("Other", {1, 0, 0});
    auto* transform = arm->GetComponent<TransformComponent>();
    transform->SetRotationEuler(glm::radians(glm::vec3(-150, -90, -30)));
    AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*hero);
    AnimationClip& clip = *animator->GetController()->GetClips().front();
    clip.AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0, {3, 0, 0});
    clip.AddTrack<glm::vec3>("Arm", "Transform.RotationEuler")->AddKey(0, {0, 1, 0});
    CHECK(scene.Commit());

    animator->PreviewClip(clip, 0);
    const glm::quat posed = transform->GetRotation();
    CHECK(!scene.Commit("Preview"));
    CHECK(scene.GetX("Arm") == 3 && IsSameTurn(transform->GetRotation(), posed)); // The pose is still on
    transform->SetPosition({4, 0, 0}); // Stop takes this one back: no edit of the scene
    CHECK(!scene.Commit("Edit the pose") && scene.GetX("Arm") == 4);

    other->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
    CHECK(scene.Commit("Move Other") && scene.GetX("Arm") == 4);
    animator->Stop();
    CHECK(scene.GetX("Arm") == 100 && !scene.Commit("Stop"));
    CHECK(scene.Undo() && scene.GetX("Other") == 1 && scene.GetX("Arm") == 100 && !scene.Commit());
}

// The same with two animators on one property: the scene holds the value from before both.
static void TestSceneHistoryPoseOfTwoAnimators()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    AnimatorComponent* outer = AnimationEditing::AddDefaultAnimator(*hero);
    AnimatorComponent* inner = AnimationEditing::AddDefaultAnimator(*arm);
    AnimationClip& outerClip = *outer->GetController()->GetClips().front();
    AnimationClip& innerClip = *inner->GetController()->GetClips().front();
    outerClip.AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0, {3, 0, 0});
    innerClip.AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0, {4, 0, 0});
    CHECK(scene.Commit());

    outer->PreviewClip(outerClip, 0);
    inner->PreviewClip(innerClip, 0);
    CHECK(!scene.Commit("Preview"));
    CHECK(scene.GetX("Arm") == 4); // The pose is still on
}

// An added animator waits for Play. Undo gives that one back, not one that starts by itself.
static void TestSceneHistoryRestoredAnimatorWaits()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {100, 0, 0});
    const auto waits = [&scene]() {
        auto* animator = scene.Root->FindChild("Hero")->GetComponent<AnimatorComponent>();
        if (animator == nullptr)
        {
            return false;
        }
        AnimationSystem().OnFixedUpdate(0.02f);
        return animator->IsPlayOnStart() && !animator->IsPlaying();
    };
    CHECK(scene.Commit("Create"));
    AnimationEditing::AddDefaultAnimator(*hero);
    CHECK(scene.Commit("Add Animator") && waits());
    CHECK(scene.Undo() && scene.Redo() && waits());

    hero->RemoveComponent<AnimatorComponent>();
    CHECK(scene.Commit("Remove Animator") && scene.Undo() && waits());

    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete") && scene.GetTree().empty() && scene.Undo() && waits());
}

// Every edit of the two animation panels is one step, there and back.
static void TestSceneHistoryAnimation()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    scene.Add("Arm", {1, 0, 0}, hero);
    scene.Add("Leg", {2, 0, 0}, hero);
    const Shared<AnimatorController> controller = MakeFullController();
    hero->AddComponent<AnimatorComponent>(controller);
    CHECK(scene.Commit("Open") && !scene.Commit("Nothing"));

    AnimatorController& c = *controller;
    const Shared<AnimationClip> run = c.FindClip("Run");
    const auto armKeys = [&run]() {
        return run->FindTrack("Arm", "Transform.Position");
    };
    const std::vector<std::function<void()>> edits = {
        [&] { c.CreateClip("New"); },
        [&] { run->SetName("Sprint"); },
        [&] { run->SetWrapMode(AnimationWrapMode::Once); },
        [&] { run->SetLength(4); },
        [&] { c.RemoveClip(c.FindClip("Idle").get()); }, // The state that played it plays nothing
        [&] { run->AddTrack("Leg", "Transform.Scale"); },
        [&] { armKeys()->RecordKey(*hero->FindChild("Arm"), 0.5f, KeyInterpolationSpec::Linear); },
        [&] { armKeys()->SetKeyInterpolation(1, KeyInterpolationSpec::EaseOut); },
        [&] { AnimationEditing::MoveKey(*armKeys(), 1, 1.7f); },
        [&] { armKeys()->RemoveKey(0); },
        [&] { run->RemoveTrack(armKeys()); },
        [&] { c.AddState("Fall", c.CreateClip("Fall")); },
        [&] { CHECK(AnimationEditing::RenameState(c, 0, "Stand")); },
        [&] { c.GetState(0)->Speed = 0.5f; },
        [&] { c.GetState(0)->Clip = run; },
        [&] { c.SetDefaultState(3); },
        [&] { c.AddTransition(3, 0); },
        [&] { c.GetTransitions(3)->front().Duration = 1; },
        [&] { c.GetTransitions(3)->front().AddCondition(AnimatorConditionSpec::If, "Grounded"); },
        [&] { c.GetTransitions(3)->front().RemoveCondition(0); },
        [&] { c.RemoveTransition(3, 0); },
        [&] { c.RemoveState(1); },
        [&] { c.AddParameter("Lives", AnimatorParameterSpec::Int); },
        [&] { CHECK(c.RenameParameter(0, "Pace")); }, // In the conditions too
        [&] { c.SetParameterDefault(0, AnimatorParameterValue::MakeFloat(8)); },
        [&] { c.RemoveParameter("Pace"); },
    };
    std::vector<std::string> states = {DescribeController(c)};
    for (const std::function<void()>& edit : edits)
    {
        edit();
        CHECK(scene.Commit("Edit") && !scene.Commit("Nothing"));
        states.push_back(DescribeController(c));
        CHECK(states.back() != states[states.size() - 2]);
        CHECK(scene.Undo() && DescribeController(c) == states[states.size() - 2]);
        CHECK(scene.Redo() && DescribeController(c) == states.back());
    }
    for (size_t i = states.size() - 1; i > 0; --i)
    {
        CHECK(scene.Undo() && DescribeController(c) == states[i - 1]);
    }
    for (size_t i = 1; i < states.size(); ++i)
    {
        CHECK(scene.Redo() && DescribeController(c) == states[i]);
    }
    CHECK(scene.Removed.empty() && hero->GetComponent<AnimatorComponent>()->GetController() == controller);
}

static void TestSceneHistoryDeleteAnimatedNode()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    scene.Add("Arm", {}, hero);
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    CHECK(scene.Commit("Open"));
    const auto describe = [&scene]() {
        const Node* node = scene.Root->FindChild("Hero");
        const auto* animator = node != nullptr ? node->GetComponent<AnimatorComponent>() : nullptr;
        return animator != nullptr ? DescribeController(*animator->GetController()) : std::string();
    };
    const std::string opened = describe();
    hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(9);
    const std::string edited = describe();
    CHECK(scene.Commit("Change Length"));
    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete Hero"));

    CHECK(scene.Undo() && describe() == edited);
    CHECK(scene.History.GetUndoName() == "Change Length");
    CHECK(scene.Undo() && describe() == opened);
    CHECK(scene.Redo() && describe() == edited && scene.Redo() && scene.GetTree().empty());

    // An edit right after the node came back is seen
    CHECK(scene.Undo());
    hero = scene.Root->FindChild("Hero");
    CHECK(hero != nullptr);
    if (hero != nullptr)
    {
        hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(10);
        CHECK(scene.Commit("Change Length again") && scene.Undo() && describe() == edited);

        // So is one that goes with the node in the same step
        hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(11);
        scene.Root->DestroyChild(hero);
        CHECK(scene.Commit("Edit and delete") && scene.Undo() && describe() == edited);
        CHECK(!scene.Commit("Nothing"));
    }
}

static void TestSceneHistoryRenameAnimatedNode()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    Node* arm = scene.Add("Arm", {}, hero);
    const Shared<AnimatorController> controller = MakeFullController();
    hero->AddComponent<AnimatorComponent>(controller);
    CHECK(scene.Commit());
    const auto getPath = [&controller]() {
        return controller->GetClips()[1]->GetTracks()[0]->GetTargetPath();
    };
    TrackTargets targets(*arm);
    arm->SetName("Wing");
    targets.Follow();
    CHECK(getPath() == "Wing" && scene.Commit("Rename"));
    CHECK(scene.Undo() && arm->GetName() == "Arm" && getPath() == "Arm" && scene.History.GetUndoName() == "Edit");
    CHECK(scene.Redo() && arm->GetName() == "Wing" && getPath() == "Wing");
}

// Add Key takes the value a node has while it is posed; the node itself isn't edited by it.
static void TestSceneHistoryAddKeyWhilePosing()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    const Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*hero);
    AnimationClip& clip = *animator->GetController()->GetClips().front();
    AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("Arm", "Transform.Position");
    track->AddKey(0, {3, 0, 0});
    CHECK(scene.Commit());

    animator->PreviewClip(clip, 0);
    arm->GetComponent<TransformComponent>()->SetPosition({4, 0, 0});
    CHECK(track->RecordKey(*arm, 1, KeyInterpolationSpec::Linear));
    CHECK(scene.Commit("Add Key"));
    animator->Stop(); // Undo comes after it
    CHECK(scene.GetX("Arm") == 100 && !scene.Commit("Stop"));
    CHECK(scene.Undo() && clip.GetTracks().front()->GetKeyCount() == 1 && scene.GetX("Arm") == 100);
    CHECK(scene.Redo() && clip.GetTracks().front()->GetKeyCount() == 2 && scene.GetX("Arm") == 100);
    animator->PreviewClip(clip, 1);
    CHECK(scene.GetX("Arm") == 4);
}

// The steps keep the controllers they need, and only those.
static void TestSceneHistoryFreesControllers()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    CHECK(scene.Commit());
    const std::weak_ptr<AnimatorController> controller = hero->GetComponent<AnimatorComponent>()->GetController();
    const std::weak_ptr<AnimationClip> clip = controller.lock()->GetClips()[0];
    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete") && !controller.expired());
    scene.History.Reset(*scene.Root);
    CHECK(controller.expired() && clip.expired());

    // The steps that were undone go when there is a new edit, and so does what only they knew
    hero = scene.Add("Hero", {});
    CHECK(scene.Commit("Create"));
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    const std::weak_ptr<AnimatorController> undone = hero->GetComponent<AnimatorComponent>()->GetController();
    const std::weak_ptr<AnimationClip> undoneClip = undone.lock()->GetClips()[0];
    CHECK(scene.Commit("Add Animator") && scene.Undo() && !undone.expired());
    hero->SetName("Villain");
    CHECK(scene.Commit("Rename") && undone.expired());
    CHECK(!scene.Commit("Nothing") && undoneClip.expired());

    // Nothing is left when the program ends
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    const std::weak_ptr<AnimationClip> last = hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0];
    CHECK(scene.Commit("Add Animator"));
    scene.Root->DestroyChildren();
    scene.History.Clear();
    CHECK(last.expired());
}

// The mesh stays bound to its joints through what Undo does and through edits of the joints.
static void TestSceneHistorySkin()
{
    {
        RecordedScene scene;
        const SkinnedStrip strip = MakeSkinnedStrip(*scene.Root);
        strip.Turn(90);
        CHECK(scene.Commit("Create"));
        const auto isPosed = [&scene] {
            glm::vec3 minimum;
            glm::vec3 maximum;
            return NodeBounds::GetWorldBounds(*scene.Root, minimum, maximum) &&
                NearlyEqual(minimum, glm::vec3(-2, 0, 0)) && NearlyEqual(maximum, glm::vec3(.5f, 1.5f, 0));
        };
        CHECK(isPosed());

        // A joint deleted and brought back
        strip.Joint1->GetParent()->DestroyChild(strip.Joint1);
        CHECK(scene.Commit("Delete") && !isPosed());
        CHECK(scene.Undo() && isPosed());

        // A joint renamed and moved under another node
        Node* joint = scene.Root->FindChild("Joint1", true);
        Node* model = scene.Root->FindChild("Model");
        CHECK(joint != nullptr && model != nullptr);
        if (joint == nullptr || model == nullptr)
        {
            return;
        }
        joint->SetName("Elbow");
        CHECK(joint->SetParent(model) && scene.Commit("Move") && isPosed());
        CHECK(scene.Undo() && isPosed() && scene.Redo() && isPosed());

        // The components themselves removed and brought back
        Node* mesh = scene.Root->FindChild("Mesh", true);
        CHECK(mesh != nullptr);
        if (mesh == nullptr)
        {
            return;
        }
        mesh->RemoveComponent<SkinnedMeshComponent>();
        CHECK(scene.Commit("Remove") && !isPosed());
        CHECK(scene.Undo() && isPosed());
    }
    ECS::Shutdown();
}

static void TestSceneHistorySkinDuringAnimation()
{
    // Undo while an animation turns the joint: what it wrote is no part of the scene, so no step holds the pose
    {
        RecordedScene scene;
        const SkinnedStrip strip = MakeSkinnedStrip(*scene.Root);
        AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*strip.Model);
        AnimationClip& clip = *animator->GetController()->GetClips().front();
        clip.AddTrack<glm::vec3>("Joint0/Joint1", "Transform.RotationEuler")->AddKey(0, {0, 0, glm::radians(90.f)});
        CHECK(scene.Commit("Create"));
        const auto isAt = [&scene](const glm::vec3& expectedMinimum, const glm::vec3& expectedMaximum) {
            glm::vec3 minimum;
            glm::vec3 maximum;
            return NodeBounds::GetWorldBounds(*scene.Root, minimum, maximum) && NearlyEqual(minimum, expectedMinimum) &&
                NearlyEqual(maximum, expectedMaximum);
        };
        const auto isBind = [&isAt] {
            return isAt({-.5f, 0, 0}, {.5f, 3, 0});
        };
        const auto isPosed = [&isAt] {
            return isAt({-2, 0, 0}, {.5f, 1.5f, 0});
        };
        CHECK(isBind());

        animator->PreviewClip(clip, 0);
        CHECK(isPosed() && !scene.Commit("Preview") && isPosed());

        // The posed joint deleted: it comes back as it was before the animation
        strip.Joint1->GetParent()->DestroyChild(strip.Joint1);
        CHECK(scene.Commit("Delete"));
        animator->Stop(); // As the Editor does before Undo
        CHECK(scene.Undo() && isBind());

        // The animator finds the new node, and gives back what it had
        animator->PreviewClip(clip, 0);
        CHECK(isPosed());
        animator->Stop();
        CHECK(isBind() && !scene.Commit("Stop"));
        CHECK(scene.Redo() && !isBind() && !isPosed() && scene.Undo() && isBind());
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetSceneHistoryAnimationTests()
{
    return {
        {"SceneHistoryPose", TestSceneHistoryPose},
        {"SceneHistoryPoseOfTwoAnimators", TestSceneHistoryPoseOfTwoAnimators},
        {"SceneHistoryRestoredAnimatorWaits", TestSceneHistoryRestoredAnimatorWaits},
        {"SceneHistoryAnimation", TestSceneHistoryAnimation},
        {"SceneHistoryDeleteAnimatedNode", TestSceneHistoryDeleteAnimatedNode},
        {"SceneHistoryRenameAnimatedNode", TestSceneHistoryRenameAnimatedNode},
        {"SceneHistoryAddKeyWhilePosing", TestSceneHistoryAddKeyWhilePosing},
        {"SceneHistoryFreesControllers", TestSceneHistoryFreesControllers},
        {"SceneHistorySkin", TestSceneHistorySkin},
        {"SceneHistorySkinDuringAnimation", TestSceneHistorySkinDuringAnimation},
    };
}
