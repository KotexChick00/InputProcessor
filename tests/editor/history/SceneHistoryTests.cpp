#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"
#include "SceneHistoryTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;
using namespace SceneHistoryTestHelpers;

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
        {"SceneHistoryUncommitted", TestSceneHistoryUncommitted},
        {"SceneHistorySharesRecords", TestSceneHistorySharesRecords},
        {"SceneHistoryRemoving", TestSceneHistoryRemoving},
        {"SceneHistoryRestoredNodeIsOldest", TestSceneHistoryRestoredNodeIsOldest},
    };
}
