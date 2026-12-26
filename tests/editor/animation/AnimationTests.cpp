#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// -----------------------------------------------------------------------------
// AnimationEditing (the wx-free helpers of the Animator and Animation panels)
// -----------------------------------------------------------------------------

static void TestAnimationEditing()
{
    {
        Unique<Node> root = Node::Create("Scene");
        Node* character = root->CreateChild("Character");
        Node* arm = character->CreateChild("Arm")->CreateChild("Hand");
        Node* other = root->CreateChild("Other");
        character->AddComponent<CoreEngine::AnimatorComponent>();

        // The node itself or its nearest ancestor with an animator
        CHECK(AnimationEditing::FindAnimatorNode(character) == character);
        CHECK(AnimationEditing::FindAnimatorNode(arm) == character);
        CHECK(AnimationEditing::FindAnimatorNode(other) == nullptr);
        CHECK(AnimationEditing::FindAnimatorNode(nullptr) == nullptr);

        // Track target paths: child names from the animator node, empty for itself or outside its subtree
        CHECK(AnimationEditing::MakeTargetPath(*character, *arm) == "Arm/Hand");
        CHECK(AnimationEditing::MakeTargetPath(*character, *character).empty());
        CHECK(AnimationEditing::MakeTargetPath(*character, *other).empty());
    }
    ECS::Shutdown();

    CHECK(AnimationEditing::MakeUniqueName("Idle", {}) == "Idle");
    CHECK(AnimationEditing::MakeUniqueName("Idle", {"Idle"}) == "Idle 1");
    CHECK(AnimationEditing::MakeUniqueName("Idle", {"Idle", "Idle 1", "Walk"}) == "Idle 2");

    // Which condition modes a parameter type offers (the first is the default of a new condition)
    using CoreEngine::AnimatorConditionSpec;
    using CoreEngine::AnimatorParameterSpec;
    const auto allowed = [](AnimatorParameterSpec type) {
        return AnimationEditing::GetAllowedConditionSpecs(type);
    };
    CHECK(
        allowed(AnimatorParameterSpec::Float) ==
        std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::Greater, AnimatorConditionSpec::Less})
    );
    CHECK(allowed(AnimatorParameterSpec::Int).size() == 4);
    CHECK(
        allowed(AnimatorParameterSpec::Bool) ==
        std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::If, AnimatorConditionSpec::IfNot})
    );
    CHECK(allowed(AnimatorParameterSpec::Trigger) == std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::If}));
    CHECK(
        AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Float) &&
        AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Int)
    );
    CHECK(
        !AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Bool) &&
        !AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Trigger)
    );

    // Labels: a threshold only for the numeric modes
    CoreEngine::AnimatorTransition transition;
    const CoreEngine::IAnimatorCondition* greater =
        transition.AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.5f);
    const CoreEngine::IAnimatorCondition* ifNot = transition.AddCondition(AnimatorConditionSpec::IfNot, "Grounded");
    CHECK(AnimationEditing::DescribeCondition(*greater) == "Speed Greater 0.5");
    CHECK(AnimationEditing::DescribeCondition(*ifNot) == "Grounded If Not");

    // Every enum value has a label
    CHECK(AnimationEditing::GetConditionSpecNames().size() == 6);
    CHECK(AnimationEditing::GetParameterSpecNames().size() == 4);
}

// Before an export: the file gets the scene, not the pose an animation is in.
static void TestAnimationEditingStopAnimators()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        CHECK(!AnimationEditing::StopAnimators(*root));
        std::vector<Node*> nodes = {root->CreateChild("Body")};
        nodes.push_back(nodes.front()->CreateChild("Arm"));
        for (Node* node : nodes) // One animator below the other
        {
            node->AddComponent<TransformComponent>()->SetPosition(glm::vec3(100.0f, 0.0f, 0.0f));
            AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*node);
            const Shared<AnimationClip>& clip = animator->GetController()->GetClips().front();
            clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, glm::vec3(3.0f, 0.0f, 0.0f));
            animator->GetController()->AddParameter("Speed", AnimatorParameterSpec::Float);
            animator->SetFloat("Speed", 2.0f);
        }
        const auto getX = [&nodes](size_t i) {
            return nodes[i]->GetComponent<TransformComponent>()->GetPosition().x;
        };
        AnimatorComponent* body = nodes[0]->GetComponent<AnimatorComponent>();
        AnimatorComponent* arm = nodes[1]->GetComponent<AnimatorComponent>();

        // Nothing plays: the values tried in the Animator panel stay
        CHECK(!AnimationEditing::StopAnimators(*root));
        CHECK(NearlyEqual(body->GetFloat("Speed"), 2.0f));

        body->Play();
        arm->PreviewClip(*arm->GetController()->GetClips().front(), 0.0f);
        CHECK(NearlyEqual(getX(1), 3.0f));
        CHECK(AnimationEditing::StopAnimators(*root));
        CHECK(!body->IsPlaying() && !arm->IsPosing() && NearlyEqual(getX(1), 100.0f));
    }
    ECS::Shutdown();
}

// Hero (animator) with Head and Body/Arm, and a clip whose tracks move them.
struct AnimatedHero
{
    Unique<Node> Root = Node::Create("Scene");
    Node* Hero = Root->CreateChild("Hero");
    Node* Head = Hero->CreateChild("Head");
    Node* Body = Hero->CreateChild("Body");
    Node* Arm = Body->CreateChild("Arm");
    Shared<AnimationClip> Clip = AnimationEditing::AddDefaultAnimator(*Hero)->GetController()->GetClips().front();
    const CoreEngine::IAnimationTrack* ArmTrack = Clip->AddTrack("Body/Arm", "Transform.Position");

    // Whether the track is where the node is now.
    bool Finds(const CoreEngine::IAnimationTrack& track, const Node* node) const
    {
        return AnimationClip::ResolveTarget(*Hero, track.GetTargetPath()) == node;
    }
};

// A track finds its node by name: it gets the new names, or the rename is refused.
static void TestTrackTargetsRename()
{
    const auto rename = [](Node& node, const char* name) {
        TrackTargets targets(node);
        node.SetName(name);
        const size_t lost = targets.GetLostCount();
        targets.Follow();
        return lost;
    };
    {
        const AnimatedHero hero;
        const CoreEngine::IAnimationTrack* headTrack = hero.Clip->AddTrack("Head", "Transform.Position");
        CHECK(rename(*hero.Body, "Torso") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Torso/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));
        CHECK(headTrack->GetTargetPath() == "Head");

        // The paths start at the animator: its own name isn't in them
        CHECK(rename(*hero.Hero, "Boss") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Torso/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));
    }
    {
        // An animator further up has tracks on the node too
        const AnimatedHero hero;
        const Shared<CoreEngine::AnimatorController> scene =
            AnimationEditing::AddDefaultAnimator(*hero.Root)->GetController();
        const CoreEngine::IAnimationTrack* far =
            scene->GetClips().front()->AddTrack("Hero/Body/Arm", "Transform.Scale");
        CHECK(rename(*hero.Arm, "Left Arm") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Left Arm" && far->GetTargetPath() == "Hero/Body/Left Arm");
        CHECK(rename(*hero.Hero, "Boss") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Left Arm" && far->GetTargetPath() == "Boss/Body/Left Arm");
    }
    ECS::Shutdown();
}

static void TestTrackTargetsRenameLosesTrack()
{
    const auto countLost = [](Node& node, const char* name) {
        const std::string before = node.GetName();
        TrackTargets targets(node);
        node.SetName(name);
        const size_t lost = targets.GetLostCount();
        targets.Follow(); // Changes nothing about the lost ones
        node.SetName(before);
        return lost;
    };
    {
        const AnimatedHero hero;
        Node* first = hero.Body->GetChild(0);
        Node* second = hero.Body->CreateChild("Hand");
        CHECK(first == hero.Arm);
        CHECK(countLost(*hero.Arm, "L/R") == 1); // '/' separates the names of a path
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));

        // Of two siblings with one name the first is found: a later one may take the name, an earlier one may not
        const CoreEngine::IAnimationTrack* handTrack = hero.Clip->AddTrack("Body/Hand", "Transform.Position");
        CHECK(countLost(*second, "Arm") == 1); // Its own track would move the arm
        CHECK(countLost(*first, "Hand") == 1); // It would get the track of the hand
        CHECK(hero.Finds(*hero.ArmTrack, first) && hero.Finds(*handTrack, second));
        hero.Clip->RemoveTrack(handTrack);
        CHECK(countLost(*second, "Arm") == 0);
        CHECK(hero.Finds(*hero.ArmTrack, first));
    }
    {
        // The same with a node no track moves: it would take the arm's
        const AnimatedHero hero;
        CHECK(countLost(*hero.Head, "Body") == 1);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Arm");
    }
    ECS::Shutdown();
}

// A name that gives a track without a node one is how such a clip is repaired.
static void TestTrackTargetsRepair()
{
    {
        const AnimatedHero hero;
        const CoreEngine::IAnimationTrack* legTrack = hero.Clip->AddTrack("Leg", "Transform.Position");
        {
            TrackTargets targets(*hero.Head);
            hero.Head->SetName("Leg");
            CHECK(targets.GetLostCount() == 0);
            targets.Follow();
        }
        CHECK(hero.Finds(*legTrack, hero.Head) && legTrack->GetTargetPath() == "Leg");
        hero.Head->SetName("Head");

        // Not when the node has a track for that property: the clip would have two
        const CoreEngine::IAnimationTrack* headTrack = hero.Clip->AddTrack("Head", "Transform.Position");
        TrackTargets targets(*hero.Head);
        hero.Head->SetName("Leg");
        CHECK(targets.GetLostCount() == 1);
        targets.Follow();
        CHECK(headTrack->GetTargetPath() == "Head" && legTrack->GetTargetPath() == "Leg");
    }
    ECS::Shutdown();
}

static void TestTrackTargetsReparent()
{
    {
        const AnimatedHero hero;
        const Node* hand = hero.Arm->CreateChild("Hand");
        const CoreEngine::IAnimationTrack* handTrack = hero.Clip->AddTrack("Body/Arm/Hand", "Transform.Position");

        TrackTargets inside(*hero.Arm, hero.Head);
        CHECK(hero.Arm->SetParent(hero.Head));
        CHECK(inside.GetLostCount() == 0);
        inside.Follow();
        CHECK(hero.ArmTrack->GetTargetPath() == "Head/Arm" && handTrack->GetTargetPath() == "Head/Arm/Hand");
        CHECK(hero.Finds(*hero.ArmTrack, hero.Arm) && hero.Finds(*handTrack, hand));

        // Out of the animator: the tracks keep their path, and find the node again when it comes back
        TrackTargets outside(*hero.Arm, hero.Root.get());
        CHECK(hero.Arm->SetParent(hero.Root.get()));
        CHECK(outside.GetLostCount() == 2);
        outside.Follow();
        CHECK(hero.ArmTrack->GetTargetPath() == "Head/Arm" && handTrack->GetTargetPath() == "Head/Arm/Hand");
    }
    {
        // The new parent stands under an animator of its own, which must not lose a track to the node that comes in
        const AnimatedHero hero;
        Node* stranger = hero.Root->CreateChild("Arm");
        TrackTargets targets(*stranger, hero.Body);
        CHECK(stranger->SetParent(hero.Body));
        CHECK(targets.GetLostCount() == 0);
        targets.Follow();
        CHECK(hero.Finds(*hero.ArmTrack, hero.Arm) && hero.ArmTrack->GetTargetPath() == "Body/Arm");
    }
    {
        // A node called like its new sibling: every track ends on its own node, whatever the order
        const AnimatedHero hero;
        Node* outer = hero.Hero->CreateChild("Bone");
        const Node* inner = outer->CreateChild("Bone");
        const CoreEngine::IAnimationTrack* outerTrack = hero.Clip->AddTrack("Bone", "Transform.Position");
        const CoreEngine::IAnimationTrack* innerTrack = hero.Clip->AddTrack("Bone/Bone", "Transform.Position");
        TrackTargets targets(*outer, hero.Body);
        CHECK(outer->SetParent(hero.Body));
        targets.Follow();
        CHECK(hero.Finds(*outerTrack, outer) && hero.Finds(*innerTrack, inner));
    }
    ECS::Shutdown();
}

// The rules behind the fields of a state and of a condition in the Animator panel.
static void TestAnimationEditingStates()
{
    AnimatorController controller("Hero");
    controller.AddState("Idle", controller.CreateClip("Idle"));
    controller.AddState("Run");

    CHECK(AnimationEditing::RenameState(controller, 0, "Stand") && controller.GetStates()[0].Name == "Stand");
    CHECK(AnimationEditing::RenameState(controller, 0, "Stand")); // Its own name isn't taken
    CHECK(!AnimationEditing::RenameState(controller, 0, "Run") && !AnimationEditing::RenameState(controller, 0, ""));
    CHECK(!AnimationEditing::RenameState(controller, 2, "Walk"));
    CHECK(controller.GetStates()[0].Name == "Stand");

    AnimationEditing::CreateStateClip(controller, 1);
    CHECK(controller.GetClips().size() == 2 && controller.GetStates()[1].Clip == controller.GetClips()[1]);
    CHECK(controller.GetClips()[1]->GetName() == "Run");
    AnimationEditing::CreateStateClip(controller, 1); // The name is taken now
    CHECK(controller.GetClips().size() == 3 && controller.GetStates()[1].Clip->GetName() == "Run 1");
    AnimationEditing::CreateStateClip(controller, 2);
    CHECK(controller.GetClips().size() == 3);
}

static void TestAnimationEditingConditions()
{
    AnimatorController controller("Hero");
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    controller.AddParameter("Count", AnimatorParameterSpec::Int);
    controller.AddParameter("Grounded", AnimatorParameterSpec::Bool);
    controller.AddState("Idle");
    controller.AddState("Run");
    controller.AddTransition(0, 1);
    controller.AddAnyStateTransition(0);

    AnimatorTransition* transition = AnimationEditing::FindTransition(controller, 0, 0);
    CHECK(transition != nullptr && transition->TargetState == 1);
    if (transition == nullptr)
    {
        return;
    }
    const AnimatorTransition* any = AnimationEditing::FindTransition(controller, AnimatorController::NoIndex, 0);
    CHECK(any != nullptr && any->TargetState == 0);
    CHECK(AnimationEditing::FindTransition(controller, 0, 1) == nullptr);
    CHECK(AnimationEditing::FindTransition(controller, 1, 0) == nullptr);
    CHECK(AnimationEditing::FindTransition(controller, 2, 0) == nullptr);

    transition->AddCondition(AnimatorConditionSpec::Less, "Speed", 0.5f);
    const auto describe = [&] {
        return AnimationEditing::DescribeCondition(*transition->GetConditions()[0]);
    };
    AnimationEditing::SetConditionParameter(*transition, 0, controller.GetParameters()[1]);
    CHECK(describe() == "Count Less 0.5"); // The mode fits an Int too
    AnimationEditing::SetConditionParameter(*transition, 0, controller.GetParameters()[2]);
    CHECK(describe() == "Grounded If");                                                     // It doesn't fit a Bool
    AnimationEditing::SetConditionParameter(*transition, 1, controller.GetParameters()[0]); // No such condition
    CHECK(transition->GetConditions().size() == 1 && describe() == "Grounded If");
}

// Dragging a key on the timeline moves it a step at a time, over the keys in its way.
static void TestAnimationEditingMoveKey()
{
    using CoreEngine::IAnimationTrack;
    CoreEngine::AnimationClip clip("Move");
    auto* track = clip.AddTrack<glm::vec3>("", "Transform.Position");
    CHECK(track != nullptr);
    if (track == nullptr)
    {
        return;
    }
    const auto valueAt = [track](float time) {
        const size_t key = track->FindKey(time);
        return key != IAnimationTrack::NoKey ? track->GetKey(key).Value.x : -1.0f;
    };
    const auto reset = [track]() {
        while (track->GetKeyCount() > 0)
        {
            track->RemoveKey(0);
        }
        track->AddKey(0.0f, glm::vec3(1.0f), CoreEngine::KeyInterpolationSpec::EaseIn);
        track->AddKey(0.5f, glm::vec3(2.0f));
        track->AddKey(1.0f, glm::vec3(3.0f));
    };
    const auto drag = [track](size_t key, int from, int to) { // Hundredths of a second, as the timeline snaps
        for (int step = from; step != to; step += to > from ? 1 : -1)
        {
            key = AnimationEditing::MoveKey(*track, key, static_cast<float>(step + (to > from ? 1 : -1)) / 100.0f);
        }
        return key;
    };

    // Past the key at 0.5 s, which stays as it was; the moved one keeps its value and interpolation
    reset();
    CHECK(drag(0, 0, 60) == 1);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f && valueAt(0.6f) == 1.0f && valueAt(1.0f) == 3.0f);
    CHECK(track->GetKeyInterpolation(1) == CoreEngine::KeyInterpolationSpec::EaseIn);
    // And back again
    CHECK(drag(1, 60, 20) == 0);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f && valueAt(0.2f) == 1.0f);

    // Left on the time of another key: it stays beside it, on the side it came from
    reset();
    CHECK(drag(0, 0, 50) == 0);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.49f) == 1.0f && valueAt(0.5f) == 2.0f);
    reset();
    CHECK(AnimationEditing::MoveKey(*track, 1, -0.3f) == 1); // Before the start is 0 s, where a key is
    CHECK(track->GetKeyCount() == 3 && valueAt(0.0f) == 1.0f && valueAt(0.5f) == 2.0f);
    CHECK(AnimationEditing::MoveKey(*track, 1, 0.5f) == 1); // Where it is already
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f);
}

static void TestAnimatorGraphLayout()
{
    const auto controller = std::make_shared<AnimatorController>();
    for (const char* name : {"Idle", "Run", "Jump"})
    {
        controller->AddState(name);
    }
    AnimatorGraphLayout layout;
    const glm::vec2 defaultRun = layout.GetStatePosition(controller, 1);
    CHECK(layout.GetStatePosition(controller, 0) != defaultRun);

    layout.SetStatePosition(controller, 0, glm::vec2(1.0f, 2.0f));
    layout.SetStatePosition(controller, 2, glm::vec2(5.0f, 6.0f));
    layout.SetStatePosition(controller, 9, glm::vec2(7.0f, 8.0f)); // No such state: ignored
    CHECK(layout.GetStatePosition(controller, 0) == glm::vec2(1.0f, 2.0f));
    CHECK(layout.GetStatePosition(controller, 1) == defaultRun);

    // Jump becomes state 1 and keeps its place; a state added later doesn't inherit one
    CHECK(controller->RemoveState(0));
    CHECK(layout.GetStatePosition(controller, 1) == glm::vec2(5.0f, 6.0f));
    controller->AddState("Fall");
    CHECK(layout.GetStatePosition(controller, 2) != glm::vec2(5.0f, 6.0f));

    // Every controller has its own places
    const auto other = std::make_shared<AnimatorController>();
    other->AddState("Idle");
    CHECK(layout.GetStatePosition(other, 0) != glm::vec2(1.0f, 2.0f));
}

static void TestAnimatorSelection()
{
    {
        Unique<Node> root = Node::Create("Scene");
        Node* character = root->CreateChild("Character");
        Node* hand = character->CreateChild("Arm")->CreateChild("Hand");
        Node* other = root->CreateChild("Other");
        AnimationEditing::AddDefaultAnimator(*character);

        AnimatorSelection selection;
        CHECK(
            selection.GetNode() == nullptr && selection.GetAnimator() == nullptr && selection.GetController() == nullptr
        );

        // Selecting a child of the animated node follows its animator; the same selection again changes nothing
        CHECK(selection.Follow(hand));
        CHECK(selection.GetNode() == character);
        CHECK(selection.GetAnimator() != nullptr && selection.GetController() != nullptr);
        CHECK(!selection.Follow(character));
        CHECK(selection.Follow(other));
        CHECK(selection.GetNode() == nullptr);
        CHECK(selection.Follow(hand));

        // Removing an unrelated node keeps the selection; removing the animator node or an ancestor clears it
        CHECK(!selection.NodeRemoving(*other));
        CHECK(!selection.NodeRemoving(*hand));
        CHECK(selection.GetNode() == character);
        CHECK(selection.NodeRemoving(*character));
        CHECK(selection.GetNode() == nullptr && selection.GetController() == nullptr);

        CHECK(selection.Follow(hand));
        CHECK(selection.NodeRemoving(*root)); // The whole scene goes (File > New)
        CHECK(selection.GetAnimator() == nullptr);

        // The node can now be destroyed without the selection ever touching it
        root->DestroyChild(character);
        CHECK(!selection.Follow(nullptr));
    }
    ECS::Shutdown();
}

// "Add Animator" on a node that has one must leave the clips and states alone.
static void TestAnimationEditingEnsureAnimator()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* hero = root->CreateChild("Hero");
        const AnimatorComponent* added = AnimationEditing::EnsureAnimator(*hero);
        CHECK(added != nullptr && added->GetController() != nullptr && !added->IsPlaying());
        const Shared<AnimatorController> controller = added->GetController();
        CHECK(controller->GetName() == "Hero Animator");
        CHECK(controller->GetStates().size() == 1 && controller->GetStates()[0].Name == "Idle");
        CHECK(controller->GetClips().size() == 1 && controller->GetStates()[0].Clip == controller->GetClips()[0]);

        controller->AddState("Run");
        CHECK(AnimationEditing::EnsureAnimator(*hero) == added && added->GetController() == controller);
        CHECK(controller->GetStates().size() == 2);

        // Made by code without a controller: it gets the default one, and doesn't start to move the edited scene
        Node* bare = root->CreateChild("Bare");
        const AnimatorComponent* empty = bare->AddComponent<AnimatorComponent>();
        CHECK(AnimationEditing::EnsureAnimator(*bare) == empty && empty->GetController() != nullptr);
        CHECK(empty->GetController() != nullptr && empty->GetController()->GetName() == "Bare Animator");
        AnimationSystem().OnFixedUpdate(0.02f);
        CHECK(!empty->IsPlaying());
    }
    ECS::Shutdown();
}

// The panels rebuild only when Follow says so: also when the same node has another controller, or none any more.
static void TestAnimatorSelectionControllerChange()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* hero = root->CreateChild("Hero");
        AnimatorComponent* animator = hero->AddComponent<AnimatorComponent>();

        AnimatorSelection selection;
        CHECK(selection.Follow(hero) && selection.GetNode() == hero && selection.GetController() == nullptr);

        const auto controller = std::make_shared<AnimatorController>("Other");
        animator->SetController(controller);
        CHECK(selection.Follow(hero) && selection.GetController() == controller);
        CHECK(!selection.Follow(hero));

        hero->RemoveComponent<AnimatorComponent>();
        CHECK(selection.Follow(hero));
        CHECK(selection.GetNode() == nullptr && selection.GetController() == nullptr);
    }
    ECS::Shutdown();
}

// The empty path means the animator node itself: a child that loses its name must not hand its track to it.
static void TestTrackTargetsEmptyName()
{
    {
        const AnimatedHero hero;
        const CoreEngine::IAnimationTrack* headTrack = hero.Clip->AddTrack("Head", "Transform.Position");
        TrackTargets targets(*hero.Head);
        hero.Head->SetName("");
        CHECK(targets.GetLostCount() == 1);
        targets.Follow();
        CHECK(headTrack->GetTargetPath() == "Head");
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetAnimationTests()
{
    return {
        {"AnimationEditing", TestAnimationEditing},
        {"AnimationEditingStopAnimators", TestAnimationEditingStopAnimators},
        {"AnimationEditingStates", TestAnimationEditingStates},
        {"AnimationEditingConditions", TestAnimationEditingConditions},
        {"AnimationEditingMoveKey", TestAnimationEditingMoveKey},
        {"TrackTargetsRename", TestTrackTargetsRename},
        {"TrackTargetsRenameLosesTrack", TestTrackTargetsRenameLosesTrack},
        {"TrackTargetsRepair", TestTrackTargetsRepair},
        {"TrackTargetsReparent", TestTrackTargetsReparent},
        {"AnimatorGraphLayout", TestAnimatorGraphLayout},
        {"AnimatorSelection", TestAnimatorSelection},
        {"AnimationEditingEnsureAnimator", TestAnimationEditingEnsureAnimator},
        {"AnimatorSelectionControllerChange", TestAnimatorSelectionControllerChange},
        {"TrackTargetsEmptyName", TestTrackTargetsEmptyName},
    };
}
