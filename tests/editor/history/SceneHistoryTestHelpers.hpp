#pragma once
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

namespace SceneHistoryTestHelpers
{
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
inline bool IsSameTurn(const glm::quat& a, const glm::quat& b)
{
    const glm::vec4 difference(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-6f)));
}
}
