#pragma once
#include <pch.h>
#include <Systems/Animation/Interpolation/KeyInterpolationSpec.hpp>
#include <string>

namespace CoreEngine
{
    class Node;
    class IAnimatableProperty;

    // The keyframes of one property (IAnimatableProperty, by name in the AnimatablePropertyRegistry) on one node,
    // independent of the value type: AnimationClip, AnimatorComponent and the Editor only work through it.
    // The node is found from the animated root by the target path: child names separated by '/', empty for the
    // root itself (AnimationClip::ResolveTarget). Create one with IAnimatableProperty::CreateTrack or
    // AnimationClip::AddTrack; AnimationTrack<T> is the implementation, with the typed keys.
    class CORE_API IAnimationTrack
    {
    public:
        static constexpr size_t NoKey = static_cast<size_t>(-1);

        virtual ~IAnimationTrack() = default;

        CORE_FORCE_INLINE const std::string& GetTargetPath() const { return mTargetPath; }
        CORE_FORCE_INLINE const IAnimatableProperty* GetProperty() const { return mProperty; }

        // Another track with the same path, property and keys.
        virtual Unique<IAnimationTrack> Clone() const = 0;
        // Whether other has the same path, property and keys, to the last digit.
        virtual bool IsSameAs(const IAnimationTrack& other) const = 0;

        // --- Keys (sorted by time) ---
        virtual size_t GetKeyCount() const = 0;
        virtual float GetKeyTime(size_t index) const = 0;
        // Moves a key (a key already at that time is replaced); returns its new index.
        virtual size_t SetKeyTime(size_t index, float time) = 0;
        virtual KeyInterpolationSpec GetKeyInterpolation(size_t index) const = 0;
        virtual void SetKeyInterpolation(size_t index, KeyInterpolationSpec interpolation) = 0;
        virtual void RemoveKey(size_t index) = 0;
        // Index of the key within epsilon of time, NoKey when none.
        virtual size_t FindKey(float time, float epsilon = 1e-4f) const = 0;
        // Time of the last key, 0 without keys.
        virtual float GetEndTime() const = 0;

        // Adds a key at time with the property's current value on target (replacing a key already at that time).
        // False when target doesn't have the property's component.
        virtual bool RecordKey(const Node& target, float time, KeyInterpolationSpec interpolation) = 0;

        // --- Playback ---
        // Sets the property on target to the value at time. False without keys or when target lacks the component.
        virtual bool Apply(Node& target, float time) const = 0;
        // Crossfade: sets the property to Lerp(from's value at fromTime, this track's value at time, weight).
        // from must animate the same property (same value type); otherwise this track is applied alone.
        virtual bool ApplyBlended(Node& target, const IAnimationTrack& from, float fromTime, float time, float weight) const = 0;

    protected:
        IAnimationTrack(const IAnimatableProperty* property, std::string targetPath)
            : mProperty(property)
            , mTargetPath(std::move(targetPath))
        {
        }

    private:
        friend class AnimationClip; // Changes the path: a clip has one track per path and property

        const IAnimatableProperty* mProperty; // Borrowed, owned by the AnimatablePropertyRegistry
        std::string mTargetPath;
    };
}
