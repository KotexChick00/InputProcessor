#include <Editor/Animation/TrackTargets.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <algorithm>

namespace Editor
{
    using CoreEngine::AnimationClip;
    using CoreEngine::AnimatorComponent;
    using CoreEngine::IAnimationTrack;
    using CoreEngine::Node;

    TrackTargets::TrackTargets(Node& node, Node* newParent)
    {
        AddTracksAbove(node.GetParent()); // The paths of an animator on the node itself start below it
        AddTracksAbove(newParent);
    }

    void TrackTargets::AddTracksAbove(Node* node)
    {
        for (Node* current = node; current != nullptr; current = current->GetParent())
        {
            const AnimatorComponent* animator = current->GetComponent<AnimatorComponent>();
            if (animator == nullptr || animator->GetController() == nullptr)
            {
                continue;
            }
            for (const Shared<AnimationClip>& clip : animator->GetController()->GetClips())
            {
                if (std::ranges::find(mTargets, clip, &TrackTarget::Clip) != mTargets.end())
                {
                    continue; // The old and the new parent are below the same animator
                }
                for (const Unique<IAnimationTrack>& track : clip->GetTracks())
                {
                    if (Node* target = AnimationClip::ResolveTarget(*current, track->GetTargetPath()))
                    {
                        mTargets.push_back({current, target, clip, track.get()});
                    }
                }
            }
        }
    }

    size_t TrackTargets::GetLostCount() const
    {
        return static_cast<size_t>(std::ranges::count_if(mTargets, [this](const TrackTarget& target) {
            return !FindPath(target).has_value();
        }));
    }

    void TrackTargets::Follow()
    {
        std::vector<std::pair<const TrackTarget*, std::string>> moves;
        for (const TrackTarget& target : mTargets)
        {
            std::optional<std::string> path = FindPath(target);
            if (path.has_value() && *path != target.Track->GetTargetPath())
            {
                moves.emplace_back(&target, std::move(*path));
            }
        }
        // A track may have to wait until another one has left the path it goes to.
        const auto move = [](const auto& entry) {
            return entry.first->Clip->SetTrackPath(entry.first->Track, entry.second);
        };
        while (std::erase_if(moves, move) > 0)
        { }
    }

    std::optional<std::string> TrackTargets::FindPath(const TrackTarget& target) const
    {
        if (target.Target != target.Animator && !target.Animator->IsAncestorOf(target.Target))
        {
            return std::nullopt;
        }
        std::string path = AnimationEditing::MakeTargetPath(*target.Animator, *target.Target);
        if (AnimationClip::ResolveTarget(*target.Animator, path) != target.Target)
        {
            return std::nullopt;
        }
        // A track there that found no node stays there; one that found another node goes with it.
        const IAnimationTrack* existing = target.Clip->FindTrack(path, target.Track->GetProperty());
        if (existing != nullptr && existing != target.Track &&
            std::ranges::find(mTargets, existing, &TrackTarget::Track) == mTargets.end())
        {
            return std::nullopt;
        }
        return path;
    }
}
