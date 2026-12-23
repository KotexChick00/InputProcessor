#include <Systems/Animation/AnimationClip.hpp>
#include <Scene/Node.hpp>
#include <Logger/Logger.hpp>
#include <cmath>

namespace CoreEngine
{
    AnimationClip::AnimationClip(std::string name, AnimationWrapMode wrapMode)
        : mName(std::move(name))
        , mWrapMode(wrapMode)
    {
    }

    float AnimationClip::GetDuration() const
    {
        if (mLength > 0.f)
        {
            return mLength;
        }
        float duration = 0.f;
        for (const Unique<IAnimationTrack>& track : mTracks)
        {
            duration = std::max(duration, track->GetEndTime());
        }
        return duration;
    }

    IAnimationTrack* AnimationClip::AddTrack(std::string targetPath, std::string_view propertyName)
    {
        const IAnimatableProperty* property = AnimatablePropertyRegistry::GetInstance().Find(propertyName);
        if (property == nullptr)
        {
            IP_ENGINE_WARN("AnimationClip '{}': no animatable property named '{}'", mName, propertyName);
            return nullptr;
        }
        if (IAnimationTrack* existing = FindTrack(targetPath, property))
        {
            return existing;
        }
        mTracks.push_back(property->CreateTrack(std::move(targetPath)));
        ++mVersion;
        return mTracks.back().get();
    }

    IAnimationTrack* AnimationClip::FindTrack(std::string_view targetPath, std::string_view propertyName) const
    {
        return FindTrack(targetPath, AnimatablePropertyRegistry::GetInstance().Find(propertyName));
    }

    IAnimationTrack* AnimationClip::FindTrack(std::string_view targetPath, const IAnimatableProperty* property) const
    {
        if (property == nullptr)
        {
            return nullptr;
        }
        for (const Unique<IAnimationTrack>& track : mTracks)
        {
            if (track->GetProperty() == property && track->GetTargetPath() == targetPath)
            {
                return track.get();
            }
        }
        return nullptr;
    }

    bool AnimationClip::RemoveTrack(const IAnimationTrack* track)
    {
        const auto found = std::find_if(mTracks.begin(), mTracks.end(), [track](const Unique<IAnimationTrack>& t) { return t.get() == track; });
        if (found == mTracks.end())
        {
            return false;
        }
        mTracks.erase(found);
        ++mVersion;
        return true;
    }

    bool AnimationClip::SetTrackPath(const IAnimationTrack* track, std::string targetPath)
    {
        const auto found = std::ranges::find(mTracks, track, &Unique<IAnimationTrack>::get);
        if (found == mTracks.end())
        {
            return false;
        }
        const IAnimationTrack* existing = FindTrack(targetPath, track->GetProperty());
        if (existing != nullptr && existing != track)
        {
            return false;
        }
        (*found)->mTargetPath = std::move(targetPath);
        ++mVersion;
        return true;
    }

    void AnimationClip::SetTracks(std::vector<Unique<IAnimationTrack>> tracks)
    {
        mTracks = std::move(tracks);
        ++mVersion;
    }

    float AnimationClip::WrapTime(float time) const
    {
        const float duration = GetDuration();
        if (duration <= 0.f || time <= 0.f)
        {
            return 0.f;
        }

        switch (mWrapMode)
        {
        case AnimationWrapMode::Once:
            return std::min(time, duration);
        case AnimationWrapMode::Loop:
        {
            const float wrapped = std::fmod(time, duration);
            // Exactly at the end of a loop: 0, the start of the next one.
            return wrapped;
        }
        case AnimationWrapMode::PingPong:
        {
            const float wrapped = std::fmod(time, 2.f * duration);
            return wrapped <= duration ? wrapped : 2.f * duration - wrapped;
        }
        }
        return 0.f;
    }

    void AnimationClip::Sample(Node& root, float time) const
    {
        for (const Unique<IAnimationTrack>& track : mTracks)
        {
            if (Node* target = ResolveTarget(root, track->GetTargetPath()))
            {
                track->Apply(*target, time);
            }
        }
    }

    Node* AnimationClip::ResolveTarget(Node& root, std::string_view path)
    {
        Node* node = &root;
        while (!path.empty() && node != nullptr)
        {
            const size_t separator = path.find('/');
            const std::string_view name = path.substr(0, separator);
            if (!name.empty())
            {
                node = node->FindChild(name, false);
            }
            path = separator == std::string_view::npos ? std::string_view() : path.substr(separator + 1);
        }
        return node;
    }
}
