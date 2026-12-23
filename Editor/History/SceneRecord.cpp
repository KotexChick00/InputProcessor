#include <Editor/History/SceneRecord.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <algorithm>
#include <ranges>
#include <span>
#include <unordered_set>

using CoreEngine::AnimatorComponent;
using CoreEngine::AnimatorController;
using CoreEngine::Node;

namespace Editor
{
    namespace
    {
        // For as long as it lives, the nodes hold the values of the scene and not those an animation wrote.
        class SceneValues
        {
        public:
            explicit SceneValues(Node& root)
            {
                root.Traverse([this](Node& node) {
                    AnimatorComponent* animator = node.GetComponent<AnimatorComponent>();
                    if (animator != nullptr && animator->IsPosing())
                    {
                        mAnimators.push_back(animator);
                    }
                });
                for (AnimatorComponent* animator : mAnimators)
                {
                    animator->SwapSceneValues();
                }
            }

            ~SceneValues()
            {
                // The last first: two animators may drive the same property.
                for (AnimatorComponent* animator : mAnimators | std::views::reverse)
                {
                    animator->SwapSceneValues();
                }
            }

            SceneValues(const SceneValues&) = delete;
            SceneValues& operator=(const SceneValues&) = delete;

        private:
            std::vector<AnimatorComponent*> mAnimators;
        };

        // A node on the way through the tree.
        struct VisitedNode
        {
            SceneNodeId Id = NoSceneNode;
            const Node* Current = nullptr;
        };

        bool IsUnchanged(const Node& node, std::span<const VisitedNode> children, const NodeRecord& record)
        {
            if (node.GetName() != record.Name || !std::ranges::equal(children, record.Children, {}, &VisitedNode::Id))
            {
                return false;
            }
            const std::vector<Unique<IComponentRecorder>>& recorders = ComponentRecorders::GetAll();
            for (size_t i = 0; i < recorders.size(); ++i)
            {
                if (!recorders[i]->Matches(node, record.Components[i].get()))
                {
                    return false;
                }
            }
            return true;
        }

        // previous: the record before, which goes on being used for the components that are still the same. May be null.
        Shared<const NodeRecord> Capture(
            const Node& node, std::span<const VisitedNode> children, const NodeRecord* previous
        )
        {
            auto record = std::make_shared<NodeRecord>();
            record->Name = node.GetName();
            for (const VisitedNode& child : children)
            {
                record->Children.push_back(child.Id);
            }
            const std::vector<Unique<IComponentRecorder>>& recorders = ComponentRecorders::GetAll();
            for (size_t i = 0; i < recorders.size(); ++i)
            {
                Shared<const IComponentRecord> component = previous != nullptr ? previous->Components[i] : nullptr;
                const bool isSame = recorders[i]->Matches(node, component.get());
                record->Components.push_back(isSame ? std::move(component) : recorders[i]->Capture(node));
            }
            return record;
        }

        // from: null for a node that was just created, which has no component yet.
        void ApplyValues(Node& node, const NodeRecord* from, const NodeRecord& to)
        {
            node.SetName(to.Name);
            const std::vector<Unique<IComponentRecorder>>& recorders = ComponentRecorders::GetAll();
            for (size_t i = 0; i < recorders.size(); ++i)
            {
                const IComponentRecord* before = from != nullptr ? from->Components[i].get() : nullptr;
                if (before != to.Components[i].get())
                {
                    recorders[i]->Apply(node, to.Components[i].get());
                }
            }
        }
    }

    void SceneRecord::Reset(Node& root)
    {
        Clear();
        mRoot = mIds.GetId(root);
        Update();
    }

    void SceneRecord::Clear()
    {
        mIds.Clear();
        mNodes.clear();
        mControllers.clear();
        mRoot = NoSceneNode;
        mRestored = NoSceneNode;
    }

    SceneChange SceneRecord::Update()
    {
        SceneChange change;
        Node* root = mIds.Find(mRoot);
        if (root == nullptr)
        {
            return change;
        }
        ++mUpdateCount;
        std::vector<Shared<AnimatorController>> controllers;
        {
            const SceneValues sceneValues(*root);
            size_t knownCount = 0;
            std::vector<VisitedNode> visited = {{mRoot, root}};
            for (size_t i = 0; i < visited.size(); ++i)
            {
                const VisitedNode node = visited[i];
                const AnimatorComponent* animator = node.Current->GetComponent<AnimatorComponent>();
                if (animator != nullptr && animator->GetController() != nullptr)
                {
                    controllers.push_back(animator->GetController());
                }
                const size_t firstChild = visited.size();
                for (const Unique<Node>& child : node.Current->GetChildren())
                {
                    visited.push_back({mIds.GetId(*child), child.get()});
                }
                const std::span<const VisitedNode> children = std::span(visited).subspan(firstChild);

                const auto known = mNodes.find(node.Id);
                if (known == mNodes.end())
                {
                    change.Nodes.push_back({node.Id, nullptr, Capture(*node.Current, children, nullptr)});
                    continue;
                }
                ++knownCount;
                known->second.LastSeen = mUpdateCount;
                const Shared<const NodeRecord>& record = known->second.Record;
                if (!IsUnchanged(*node.Current, children, *record))
                {
                    change.Nodes.push_back({node.Id, record, Capture(*node.Current, children, record.get())});
                }
            }
            if (knownCount < mNodes.size())
            {
                for (const auto& [id, known] : mNodes)
                {
                    if (known.LastSeen != mUpdateCount)
                    {
                        change.Nodes.push_back({id, known.Record, nullptr});
                    }
                }
            }
        }
        for (const NodeChange& node : change.Nodes)
        {
            SetRecord(node.Id, node.After);
        }
        change.Controllers = UpdateControllers(controllers);
        return change;
    }

    std::vector<ControllerChange> SceneRecord::UpdateControllers(
        const std::vector<Shared<AnimatorController>>& controllers
    )
    {
        std::erase_if(mControllers, [](const auto& known) { return known.second.Controller.expired(); });
        std::vector<ControllerChange> changes;
        for (auto& [address, known] : mControllers)
        {
            const Shared<AnimatorController> controller = known.Controller.lock();
            if (!known.Record->Matches(*controller))
            {
                Shared<const ControllerRecord> after = ControllerRecord::Capture(*controller, known.Record.get());
                changes.push_back({controller, known.Record, after});
                known.Record = std::move(after);
            }
        }
        for (const Shared<AnimatorController>& controller : controllers)
        {
            if (!mControllers.contains(controller.get()))
            {
                mControllers[controller.get()] = {controller, ControllerRecord::Capture(*controller, nullptr)};
            }
        }
        return changes;
    }

    void SceneRecord::SetRecord(SceneNodeId id, const Shared<const NodeRecord>& record)
    {
        if (record != nullptr)
        {
            mNodes[id].Record = record;
            return;
        }
        mNodes.erase(id);
        mIds.Forget(id);
    }

    void SceneRecord::Apply(const SceneChange& change, bool undo, const NodeRemoving& removing)
    {
        for (const ControllerChange& controller : change.Controllers)
        {
            const Shared<const ControllerRecord>& record = undo ? controller.Before : controller.After;
            record->Apply(*controller.Controller);
            mControllers[controller.Controller.get()] = {controller.Controller, record};
        }

        struct Target
        {
            SceneNodeId Id = NoSceneNode;
            Node* Current = nullptr;
            const Shared<const NodeRecord>& From;
            const Shared<const NodeRecord>& To;
            // A node that goes gives its children back too
            bool MovesChildren() const { return From == nullptr || To == nullptr || From->Children != To->Children; }
        };

        // The nodes that are in no tree for now: the new ones, and the children of a parent that gets other ones. Those
        // still here at the end are the ones that go.
        std::unordered_map<SceneNodeId, Unique<Node>> loose;
        std::unordered_set<const Node*> createdNodes;
        std::vector<Target> targets;
        targets.reserve(change.Nodes.size());
        for (const NodeChange& node : change.Nodes)
        {
            Target target{
                node.Id, mIds.Find(node.Id), undo ? node.After : node.Before, undo ? node.Before : node.After};
            if (target.From == nullptr)
            {
                Unique<Node> created = Node::Create(target.To->Name);
                target.Current = created.get();
                createdNodes.insert(created.get());
                mIds.Assign(node.Id, *created);
                loose.emplace(node.Id, std::move(created));
            }
            targets.push_back(target);
        }

        // All are taken off before one is put back: a node may go below one that was its own child. The local transforms
        // stay, the records have the new ones.
        for (const Target& target : targets)
        {
            while (target.MovesChildren() && target.Current->GetChildCount() > 0)
            {
                Node* child = target.Current->GetChildren().back().get();
                const SceneNodeId id = mIds.GetId(*child);
                loose.emplace(id, child->Detach(false));
            }
        }
        for (const Target& target : targets)
        {
            if (target.To != nullptr && target.MovesChildren())
            {
                for (const SceneNodeId id : target.To->Children)
                {
                    const auto child = loose.find(id);
                    CORE_ASSERT(child != loose.end() && "The scene isn't as the record says!");
                    target.Current->AddChild(std::move(child->second), false);
                    loose.erase(child);
                }
            }
        }

        mRestored = NoSceneNode;
        for (const Target& target : targets)
        {
            if (target.To != nullptr)
            {
                ApplyValues(*target.Current, target.From.get(), *target.To);
            }
            const bool isTopmost =
                createdNodes.contains(target.Current) && !createdNodes.contains(target.Current->GetParent());
            if (isTopmost && (mRestored == NoSceneNode || target.Id < mRestored)) // Several: the one that is the oldest
            {
                mRestored = target.Id;
            }
        }

        if (removing)
        {
            for (const auto& [id, node] : loose)
            {
                removing(*node);
            }
        }
        for (const Target& target : targets)
        {
            SetRecord(target.Id, target.To);
        }
    }

    Node* SceneRecord::GetRestoredNode() const
    {
        return mIds.Find(mRestored);
    }
}
