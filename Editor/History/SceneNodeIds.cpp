#include <Editor/History/SceneNodeIds.hpp>
#include <Scene/Node.hpp>

using CoreEngine::Node;

namespace Editor
{
    SceneNodeId SceneNodeIds::GetId(const Node& node)
    {
        const auto known = mIds.find(node.GetEntityID());
        if (known != mIds.end())
        {
            // An EntityID is used again: the id may be the one of a node that is gone.
            const auto actor = mActors.find(known->second);
            if (actor != mActors.end() && actor->second == node.GetActor())
            {
                return known->second;
            }
        }
        const SceneNodeId id = ++mLastId;
        Assign(id, node);
        return id;
    }

    Node* SceneNodeIds::Find(SceneNodeId id) const
    {
        const auto actor = mActors.find(id);
        return actor != mActors.end() && actor->second.IsValid() ? Node::FromEntity(actor->second.GetID()) : nullptr;
    }

    void SceneNodeIds::Assign(SceneNodeId id, const Node& node)
    {
        mActors[id] = node.GetActor();
        mIds[node.GetEntityID()] = id;
    }

    void SceneNodeIds::Forget(SceneNodeId id)
    {
        const auto actor = mActors.find(id);
        if (actor == mActors.end())
        {
            return;
        }
        const auto known = mIds.find(actor->second.GetID());
        if (known != mIds.end() && known->second == id) // Not the id of a newer node with the same EntityID
        {
            mIds.erase(known);
        }
        mActors.erase(actor);
    }

    void SceneNodeIds::Clear()
    {
        mActors.clear();
        mIds.clear();
    }
}
