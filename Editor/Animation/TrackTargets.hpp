#pragma once
#include <pch.h>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationClip.hpp>
#include <optional>
#include <string>
#include <vector>

namespace Editor
{
    // Keeps the tracks on their nodes when a node gets another name or parent: a track finds its node by the names on the
    // way there (IAnimationTrack::GetTargetPath), so both would leave it without one. Made before the change, asked
    // after it:
    //   TrackTargets targets(node);
    //   node.SetName(name);
    //   targets.GetLostCount() == 0 ? targets.Follow() : node.SetName(oldName);
    // It holds node pointers: only for the time of one command.
    class TrackTargets
    {
    public:
        // Remembers the node of every track of the animators above node, and above newParent when it moves there. The
        // tracks that find no node now aren't looked at.
        explicit TrackTargets(CoreEngine::Node& node, CoreEngine::Node* newParent = nullptr);

        // The tracks that can't be kept on their node: it left the subtree of the animator, no path leads to it any more
        // (a '/' in a name, a sibling with the same name before it) or another track has that path and property.
        size_t GetLostCount() const;
        // Gives the tracks the new path to their node. The lost ones keep the path they have.
        void Follow();

    private:
        struct TrackTarget
        {
            CoreEngine::Node* Animator = nullptr; // Where the path starts
            CoreEngine::Node* Target = nullptr;
            Shared<CoreEngine::AnimationClip> Clip;
            const CoreEngine::IAnimationTrack* Track = nullptr;
        };

        void AddTracksAbove(CoreEngine::Node* node);
        // The path to the node now; nothing when the track is lost.
        std::optional<std::string> FindPath(const TrackTarget& target) const;

    private:
        std::vector<TrackTarget> mTargets;
    };
}
