#include "EditorTests.hpp"
#include "EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// A scene with its history. An edit is made on the nodes, then committed, as the commands of the Editor do.
struct RecordedScene
{
    Unique<Node> Root = Node::Create("Scene");
    std::vector<std::string> Removed; // The nodes Undo and Redo reported before destroying them
    SceneHistory History{[this](const Node& node) {
        // Still alive: the panels look at it to know whether they show it
        CHECK(node.GetActor().IsValid() && Node::FromEntity(node.GetEntityID()) == &node);
        Removed.push_back(node.GetName());
    }};

    RecordedScene() { History.Reset(*Root); }

    // A child of parent (the root when null) that is somewhere of its own.
    Node* Add(const std::string& name, const glm::vec3& position, Node* parent = nullptr) const
    {
        Node* node = (parent != nullptr ? parent : Root.get())->CreateChild(name);
        node->AddComponent<TransformComponent>()->SetPosition(position);
        return node;
    }

    bool Commit(const std::string& name = "Edit") { return History.Commit({name, "", 0.0f}); }
    bool Undo() { return History.Undo(0.0f); }
    bool Redo() { return History.Redo(0.0f); }

    // The names below the root: "A(B C) D".
    std::string GetTree() const { return GetTree(*Root); }

    static std::string GetTree(const Node& node)
    {
        std::string tree;
        for (const Unique<Node>& child : node.GetChildren())
        {
            tree += (tree.empty() ? "" : " ") + child->GetName();
            if (child->GetChildCount() > 0)
            {
                tree += "(" + GetTree(*child) + ")";
            }
        }
        return tree;
    }

    // The local position of the first node of that name. Not a number when there is none, which equals nothing.
    float GetX(const std::string& name) const
    {
        const Node* node = Root->FindChild(name, true);
        const TransformComponent* transform = node != nullptr ? node->GetComponent<TransformComponent>() : nullptr;
        return transform != nullptr ? transform->GetPosition().x : std::numeric_limits<float>::quiet_NaN();
    }
};

// The rotation came back: at most the last digit is another one (TransformComponent::SetRotation normalizes).
static bool IsSameTurn(const glm::quat& a, const glm::quat& b)
{
    const glm::vec4 difference(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-6f)));
}

static void TestSceneHistoryDelete()
{
    RecordedScene scene;
    scene.Add("First", {1, 0, 0});
    Node* middle = scene.Add("Middle", {2, 0, 0});
    middle->AddComponent<MeshComponent>(MakeTriangle());
    middle->AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PbrMaterialData>().Metallic = 0.25f;
    middle->AddComponent<PointLightComponent>()->Range = 6;
    middle->GetComponent<PointLightComponent>()->Disable();
    const Shared<const MeshData> vertices = middle->GetComponent<MeshComponent>()->ShareMeshData();
    Node* hand = scene.Add("Hand", {3, 0, 0}, middle);
    const Node* finger = scene.Add("Finger", {4, 0, 0}, hand);
    scene.Add("Last", {5, 0, 0});
    CHECK(scene.Commit("Create"));
    finger->GetComponent<TransformComponent>()->SetPosition({40, 0, 0});
    CHECK(scene.Commit("Move"));

    scene.Root->DestroyChild(middle);
    CHECK(scene.Commit("Delete"));
    for (int i = 0; i < 3; ++i)
    {
        scene.Removed.clear();
        CHECK(scene.Undo() && scene.GetTree() == "First Middle(Hand(Finger)) Last");
        CHECK(scene.GetX("Middle") == 2 && scene.GetX("Hand") == 3 && scene.GetX("Finger") == 40);
        CHECK(scene.Removed.empty());
        middle = scene.Root->FindChild("Middle");
        CHECK(scene.History.GetRestoredNode() == middle);
        if (middle == nullptr)
        {
            return;
        }
        const MeshComponent* mesh = middle->GetComponent<MeshComponent>();
        CHECK(mesh != nullptr && mesh->ShareMeshData() == vertices);
        const auto* material = middle->GetComponent<MeshMaterialComponent>();
        CHECK(material != nullptr && material->GetMaterialDataAs<PbrMaterialData>()->Metallic == 0.25f);
        const PointLightComponent* light = middle->GetComponent<PointLightComponent>();
        CHECK(light != nullptr && light->Range == 6 && !light->IsEnabled());

        CHECK(scene.Redo() && scene.GetTree() == "First Last" && scene.History.GetRestoredNode() == nullptr);
        std::ranges::sort(scene.Removed);
        CHECK(scene.Removed == std::vector<std::string>({"Finger", "Hand", "Middle"}));
    }

    // The steps from before know the nodes that came back
    CHECK(scene.Undo() && scene.Undo() && scene.GetX("Finger") == 4);
    CHECK(scene.Undo() && scene.GetTree().empty() && !scene.Undo());
    CHECK(scene.Redo() && scene.Redo() && scene.GetTree() == "First Middle(Hand(Finger)) Last");
    CHECK(scene.GetX("Finger") == 40);
}

// The id of a deleted node goes to the next one that is created: a step must not take one for the other.
static void TestSceneHistoryEntityIdReused()
{
    ECS::Shutdown(); // No other id waits to be used again
    {
        RecordedScene scene;
        Node* deleted = scene.Add("A", {1, 0, 0});
        CHECK(scene.Commit("Create A"));
        deleted->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
        CHECK(scene.Commit("Move A"));
        const ECS::EntityID id = deleted->GetEntityID();
        scene.Root->DestroyChild(deleted);
        CHECK(scene.Commit("Delete A"));
        const Node* created = scene.Add("B", {9, 0, 0});
        CHECK(created->GetEntityID() == id);
        CHECK(scene.Commit("Create B"));

        CHECK(scene.Undo() && scene.GetTree().empty());
        CHECK(scene.Undo() && scene.GetTree() == "A" && scene.GetX("A") == 2);
        CHECK(scene.Undo() && scene.GetX("A") == 1);
        CHECK(scene.Redo() && scene.Redo() && scene.Redo() && scene.GetTree() == "B" && scene.GetX("B") == 9);

        // In one step too: B is another node, not A with other values
        scene.Root->DestroyChildren();
        scene.Add("C", {7, 0, 0});
        CHECK(scene.Commit("Replace"));
        CHECK(scene.Undo() && scene.GetTree() == "B" && scene.GetX("B") == 9);
        CHECK(!scene.Removed.empty() && scene.Removed.back() == "C");
    }
    ECS::Shutdown();
}

static void TestSceneHistoryCreate()
{
    RecordedScene scene;
    const Node* cube = scene.Add("Cube", {1, 0, 0});
    CHECK(scene.Commit("Create Cube"));
    CHECK(scene.History.GetUndoName() == "Create Cube" && scene.History.IsChanged());
    cube->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
    CHECK(scene.Commit("Move Cube"));
    CHECK(scene.Undo() && scene.GetX("Cube") == 1 && scene.Root->FindChild("Cube") == cube);
    CHECK(scene.Undo() && scene.GetTree().empty() && !scene.History.IsChanged());
    CHECK(scene.Redo() && scene.GetX("Cube") == 1);
    CHECK(scene.Redo() && scene.GetX("Cube") == 2);
    CHECK(scene.Undo() && scene.GetX("Cube") == 1); // Finds the node that Redo made

    // Another scene: nothing of this one is left
    const Unique<Node> other = Node::Create("Other");
    other->CreateChild("Child");
    scene.History.Reset(*other);
    CHECK(!scene.Undo() && !scene.Redo() && !scene.History.IsChanged() && !scene.Commit());
    scene.History.Clear();
    CHECK(!scene.Undo() && !scene.Commit());
}

static void TestSceneHistoryRename()
{
    RecordedScene scene;
    Node* node = scene.Add("Old", {});
    CHECK(scene.Commit());
    node->SetName("New");
    CHECK(scene.Commit("Rename"));
    CHECK(scene.Undo() && scene.GetTree() == "Old" && scene.History.GetRestoredNode() == nullptr);
    CHECK(scene.Redo() && scene.GetTree() == "New" && scene.Root->GetChild(0) == node);
}

static void TestSceneHistoryComponent()
{
    RecordedScene scene;
    Node* node = scene.Add("Lamp", {});
    CHECK(scene.Commit());
    node->AddComponent<PointLightComponent>()->Range = 1;
    CHECK(scene.Commit("Add"));
    node->GetComponent<PointLightComponent>()->Range = 2;
    CHECK(scene.Commit("Change"));
    node->GetComponent<PointLightComponent>()->Disable();
    CHECK(scene.Commit("Disable"));
    node->RemoveComponent<PointLightComponent>();
    CHECK(scene.Commit("Remove"));

    const auto isLit = [node](float range, bool enabled) {
        const PointLightComponent* light = node->GetComponent<PointLightComponent>();
        return light != nullptr && light->Range == range && light->IsEnabled() == enabled;
    };
    CHECK(scene.Undo() && isLit(2, false));
    CHECK(scene.Undo() && isLit(2, true));
    CHECK(scene.Undo() && isLit(1, true));
    CHECK(scene.Undo() && !node->HasComponent<PointLightComponent>() && node->HasComponent<TransformComponent>());
    CHECK(scene.Redo() && isLit(1, true) && scene.Redo() && isLit(2, true) && scene.Redo() && isLit(2, false));
    CHECK(scene.Redo() && !node->HasComponent<PointLightComponent>());

    // One step for a field that is held down
    for (int i = 1; i <= 3; ++i)
    {
        node->GetComponent<TransformComponent>()->SetPosition({i, 0, 0});
        CHECK(scene.History.Commit({"Drag", "position", 0.1f * static_cast<float>(i)}));
    }
    CHECK(scene.Undo() && scene.GetX("Lamp") == 0 && scene.Redo() && scene.GetX("Lamp") == 3);
}

// The local values come back as they were, not out of a world matrix: a sheared one can't give them back.
static void TestSceneHistoryReparent()
{
    RecordedScene scene;
    scene.Add("First", {});
    Node* moved = scene.Add("Moved", {1, 2, 3});
    Node* parent = scene.Add("Parent", {4, 5, 6});
    auto* transform = moved->GetComponent<TransformComponent>();
    transform->SetRotationEuler({0, 0, glm::radians(45.0f)});
    transform->SetScale({1, 3, 1});
    parent->GetComponent<TransformComponent>()->SetScale({1, 2, 1});
    const glm::vec3 position = transform->GetPosition();
    const glm::quat rotation = transform->GetRotation();
    const glm::vec3 scale = transform->GetScale();
    CHECK(scene.Commit());

    CHECK(moved->SetParent(parent));
    const glm::vec3 movedPosition = transform->GetPosition();
    const glm::quat movedRotation = transform->GetRotation();
    CHECK(movedPosition != position && scene.Commit("Reparent"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "First Moved Parent" && scene.Root->GetChild(1) == moved);
        CHECK(transform->GetPosition() == position && IsSameTurn(transform->GetRotation(), rotation));
        CHECK(transform->GetScale() == scale);
        CHECK(scene.Redo() && scene.GetTree() == "First Parent(Moved)" && moved->GetParent() == parent);
        CHECK(transform->GetPosition() == movedPosition && IsSameTurn(transform->GetRotation(), movedRotation));
    }
}

static void TestSceneHistorySwapParentAndChild()
{
    RecordedScene scene;
    Node* a = scene.Add("A", {1, 0, 0});
    Node* b = scene.Add("B", {2, 0, 0}, a);
    scene.Add("C", {3, 0, 0}, b);
    CHECK(scene.Commit());
    CHECK(b->SetParent(scene.Root.get()) && a->SetParent(b));
    CHECK(scene.GetTree() == "B(C A)" && scene.Commit("Swap"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "A(B(C))" && scene.Root->GetChild(0) == a && a->GetChild(0) == b);
        CHECK(scene.GetX("A") == 1 && scene.GetX("B") == 2 && scene.GetX("C") == 3);
        CHECK(scene.Redo() && scene.GetTree() == "B(C A)" && scene.Root->GetChild(0) == b && a->GetParent() == b);
    }
    // A parent that goes while its child stays
    Node* c = scene.Root->FindChild("C", true);
    CHECK(c->SetParent(scene.Root.get()) && scene.Commit());
    scene.Root->DestroyChild(b);
    CHECK(scene.GetTree() == "C" && scene.Commit("Delete"));
    CHECK(scene.Undo() && scene.Undo() && scene.GetTree() == "B(C A)" && scene.Root->FindChild("C", true) == c);
    CHECK(scene.Removed.empty());
}

// The panels, the selection and a running drag hold nodes: those a step doesn't create or delete stay the same objects.
static void TestSceneHistoryKeepsLiveNodes()
{
    RecordedScene scene;
    const Node* first = scene.Add("First", {});
    Node* deleted = scene.Add("Deleted", {});
    Node* last = scene.Add("Last", {});
    const Node* child = scene.Add("Child", {}, last);
    const auto* transform = last->GetComponent<TransformComponent>();
    CHECK(scene.Commit());
    scene.Root->DestroyChild(deleted);
    CHECK(scene.Commit("Delete"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "First Deleted Last(Child)");
        CHECK(scene.Root->GetChild(0) == first && scene.Root->GetChild(2) == last && last->GetChild(0) == child);
        CHECK(last->GetComponent<TransformComponent>() == transform);
        CHECK(scene.Redo() && scene.Root->GetChild(0) == first && scene.Root->GetChild(1) == last);
    }
}

static void TestSceneHistoryNothingChanged()
{
    RecordedScene scene;
    CHECK(!scene.Commit() && !scene.History.IsChanged());
    Node* node = scene.Add("Node", {1, 0, 0});
    CHECK(scene.Commit("Create") && !scene.Commit("Nothing"));
    CHECK(scene.History.GetUndoName() == "Create" && scene.History.IsChanged());
    scene.History.MarkSaved();
    // Written over with the same values
    node->GetComponent<TransformComponent>()->SetPosition({1, 0, 0});
    node->SetName("Node");
    CHECK(!scene.Commit("Nothing") && !scene.History.IsChanged());
    // Undo and Redo leave nothing to commit either
    CHECK(scene.Undo() && !scene.Commit() && scene.Redo() && !scene.Commit() && !scene.History.IsChanged());
}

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

static void TestSceneHistoryUncommitted()
{
    RecordedScene scene;
    const Node* node = scene.Add("Node", {1, 0, 0});
    CHECK(scene.Commit("Create"));
    auto* transform = node->GetComponent<TransformComponent>();
    transform->SetPosition({2, 0, 0});
    CHECK(scene.Undo() && scene.GetX("Node") == 1);
    CHECK(scene.History.GetUndoName() == "Create" && !scene.History.GetRedoName().empty());
    CHECK(scene.Redo() && scene.GetX("Node") == 2);

    // Before a Redo it is a new edit: what was undone is gone
    CHECK(scene.Undo());
    transform->SetPosition({3, 0, 0});
    CHECK(!scene.Redo() && scene.GetX("Node") == 3 && scene.Undo() && scene.GetX("Node") == 1);
}

// An edit of one node costs one node, whatever the size of the scene.
static void TestSceneHistorySharesRecords()
{
    const Unique<Node> root = Node::Create("Scene");
    SceneRecord record;
    record.Reset(*root);
    for (int i = 0; i < 100; ++i)
    {
        Node* node = root->CreateChild("Node");
        node->AddComponent<TransformComponent>();
        node->AddComponent<MeshComponent>(MakeTriangle());
    }
    CHECK(record.Update().Nodes.size() == 101); // With the root, whose children changed
    CHECK(record.Update().IsEmpty());

    const Node* node = root->GetChild(40);
    const MeshData* vertices = &node->GetComponent<MeshComponent>()->GetMeshData();
    node->GetComponent<TransformComponent>()->SetPosition({1, 0, 0});
    const SceneChange change = record.Update();
    CHECK(change.Nodes.size() == 1);
    if (change.Nodes.size() == 1)
    {
        const NodeRecord& before = *change.Nodes.front().Before;
        const NodeRecord& after = *change.Nodes.front().After;
        size_t changed = 0;
        for (size_t i = 0; i < after.Components.size(); ++i)
        {
            changed += before.Components[i] != after.Components[i] ? 1 : 0;
        }
        CHECK(after.Components.size() == ComponentRecorders::GetAll().size() && changed == 1);
    }
    CHECK(&node->GetComponent<MeshComponent>()->GetMeshData() == vertices);
}

static void TestSceneHistoryRemoving()
{
    RecordedScene scene;
    Node* parent = scene.Add("Parent", {});
    scene.Add("Child", {}, parent);
    CHECK(scene.Commit());
    CHECK(scene.Undo());
    std::ranges::sort(scene.Removed);
    CHECK(scene.Removed == std::vector<std::string>({"Child", "Parent"}));
    scene.Removed.clear();
    CHECK(scene.Redo() && scene.Removed.empty());

    // Without anybody to tell
    SceneHistory quiet;
    const Unique<Node> root = Node::Create("Scene");
    quiet.Reset(*root);
    root->CreateChild("Node");
    CHECK(quiet.Commit({"Create", "", 0.0f}) && quiet.Undo(0.0f) && root->GetChildCount() == 0);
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

// Undo selects what it brought back. Of several nodes deleted at once that is the oldest, not any of them.
static void TestSceneHistoryRestoredNodeIsOldest()
{
    RecordedScene scene;
    const std::vector<std::string> names = {"A", "B", "C", "D", "E", "F"};
    for (const std::string& name : names)
    {
        scene.Add(name, {});
        CHECK(scene.Commit("Create"));
    }
    for (auto name = names.rbegin(); name != names.rend(); ++name)
    {
        scene.Root->DestroyChild(scene.Root->FindChild(*name));
    }
    CHECK(scene.Commit("Delete all"));

    CHECK(scene.Undo() && scene.GetTree() == "A B C D E F");
    CHECK(scene.History.GetRestoredNode() != nullptr && scene.History.GetRestoredNode() == scene.Root->FindChild("A"));
}

std::vector<TestCase> GetSceneHistoryTests()
{
    return {
        {"SceneHistoryDelete", TestSceneHistoryDelete},
        {"SceneHistoryEntityIdReused", TestSceneHistoryEntityIdReused},
        {"SceneHistoryCreate", TestSceneHistoryCreate},
        {"SceneHistoryRename", TestSceneHistoryRename},
        {"SceneHistoryComponent", TestSceneHistoryComponent},
        {"SceneHistoryReparent", TestSceneHistoryReparent},
        {"SceneHistorySwapParentAndChild", TestSceneHistorySwapParentAndChild},
        {"SceneHistoryKeepsLiveNodes", TestSceneHistoryKeepsLiveNodes},
        {"SceneHistoryNothingChanged", TestSceneHistoryNothingChanged},
        {"SceneHistoryPose", TestSceneHistoryPose},
        {"SceneHistoryPoseOfTwoAnimators", TestSceneHistoryPoseOfTwoAnimators},
        {"SceneHistoryRestoredAnimatorWaits", TestSceneHistoryRestoredAnimatorWaits},
        {"SceneHistoryUncommitted", TestSceneHistoryUncommitted},
        {"SceneHistorySharesRecords", TestSceneHistorySharesRecords},
        {"SceneHistoryRemoving", TestSceneHistoryRemoving},
        {"SceneHistoryAnimation", TestSceneHistoryAnimation},
        {"SceneHistoryDeleteAnimatedNode", TestSceneHistoryDeleteAnimatedNode},
        {"SceneHistoryRenameAnimatedNode", TestSceneHistoryRenameAnimatedNode},
        {"SceneHistoryAddKeyWhilePosing", TestSceneHistoryAddKeyWhilePosing},
        {"SceneHistoryFreesControllers", TestSceneHistoryFreesControllers},
        {"SceneHistorySkin", TestSceneHistorySkin},
        {"SceneHistorySkinDuringAnimation", TestSceneHistorySkinDuringAnimation},
        {"SceneHistoryRestoredNodeIsOldest", TestSceneHistoryRestoredNodeIsOldest},
    };
}
