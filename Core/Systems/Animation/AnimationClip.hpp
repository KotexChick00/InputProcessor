#pragma once
#include <pch.h>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace CoreEngine
{
    class Node;

    // How a clip plays past its end.
    enum class AnimationWrapMode
    {
        Once,    // Stops on the last frame
        Loop,    // Starts again from 0
        PingPong // Plays backwards, then forwards again
    };

    // A named animation: tracks of keyframes, each on a property of a node found from the animated root by a
    // path (IAnimationTrack). Clips are shared (Shared<AnimationClip>) by the states of AnimatorControllers.
    class CORE_API AnimationClip
    {
    public:
        explicit AnimationClip(std::string name = "Clip", AnimationWrapMode wrapMode = AnimationWrapMode::Loop);

        AnimationClip(const AnimationClip&) = delete;
        AnimationClip& operator=(const AnimationClip&) = delete;

        CORE_FORCE_INLINE const std::string& GetName() const { return mName; }
        CORE_FORCE_INLINE void SetName(std::string name) { mName = std::move(name); }
        CORE_FORCE_INLINE AnimationWrapMode GetWrapMode() const { return mWrapMode; }
        CORE_FORCE_INLINE void SetWrapMode(AnimationWrapMode wrapMode) { mWrapMode = wrapMode; }
        CORE_FORCE_INLINE bool IsLooping() const { return mWrapMode != AnimationWrapMode::Once; }

        // Explicit length in seconds; 0 (default) means the time of the last key of all tracks.
        CORE_FORCE_INLINE float GetLength() const { return mLength; }
        CORE_FORCE_INLINE void SetLength(float length) { mLength = std::max(length, 0.f); }
        float GetDuration() const;

        // --- Tracks ---
        // The track of the registered property propertyName on the node at targetPath, created when missing.
        // nullptr (logged) when no property has that name.
        IAnimationTrack* AddTrack(std::string targetPath, std::string_view propertyName);

        // Typed version for code: nullptr when the property is missing or isn't of type T.
        template <typename T>
        AnimationTrack<T>* AddTrack(std::string targetPath, std::string_view propertyName)
        {
            if (AnimatablePropertyRegistry::GetInstance().FindAs<T>(propertyName) == nullptr)
            {
                return nullptr;
            }
            return static_cast<AnimationTrack<T>*>(AddTrack(std::move(targetPath), propertyName));
        }

        IAnimationTrack* FindTrack(std::string_view targetPath, std::string_view propertyName) const;
        IAnimationTrack* FindTrack(std::string_view targetPath, const IAnimatableProperty* property) const;
        bool RemoveTrack(const IAnimationTrack* track);
        // Points the track at another node, with the keys it has. False, with nothing changed, when it isn't a track of
        // this clip or the clip already has one for that path and property.
        bool SetTrackPath(const IAnimationTrack* track, std::string targetPath);
        // Replaces every track. No two of them have the same path and property.
        void SetTracks(std::vector<Unique<IAnimationTrack>> tracks);
        CORE_FORCE_INLINE const std::vector<Unique<IAnimationTrack>>& GetTracks() const { return mTracks; }
        // Changes every time a track is added, removed or gets another path (animators rebuild their crossfade pairs).
        CORE_FORCE_INLINE uint64_t GetVersion() const { return mVersion; }

        // --- Playback ---
        // Turns a time elapsed since the start into a time in the clip, following the wrap mode.
        float WrapTime(float time) const;
        // Applies every track at time (in the clip, see WrapTime) to the nodes under root. Tracks whose node or
        // component is missing are skipped.
        void Sample(Node& root, float time) const;

        // The node at path under root: child names separated by '/', empty for root itself; nullptr when missing.
        static Node* ResolveTarget(Node& root, std::string_view path);

    private:
        std::string mName;
        AnimationWrapMode mWrapMode;
        float mLength = 0.f;
        std::vector<Unique<IAnimationTrack>> mTracks;
        uint64_t mVersion = 0;
    };
}
