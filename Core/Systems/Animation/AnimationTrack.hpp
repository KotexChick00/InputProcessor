#pragma once
#include <pch.h>
#include <Systems/Animation/IAnimationTrack.hpp>
#include <Systems/Animation/Keyframe.hpp>
#include <Systems/Animation/AnimationValueTraits.hpp>
#include <Systems/Animation/Interpolation/KeyInterpolationFactory.hpp>
#include <Systems/Animation/Property/TypedAnimatableProperty.hpp>
#include <algorithm>
#include <vector>

namespace CoreEngine
{
    // The keyframes of a property of type T. Between two keys the value is
    // AnimationValueTraits<T>::Lerp(a, b, s'), where s' is the progress in the segment eased by the
    // IKeyInterpolation of the first key; before the first key and after the last one it stays at their value.
    template <typename T>
    class AnimationTrack : public IAnimationTrack
    {
    public:
        AnimationTrack(const TypedAnimatableProperty<T>& property, std::string targetPath)
            : IAnimationTrack(&property, std::move(targetPath))
            , mTypedProperty(&property)
        {
        }

        CORE_FORCE_INLINE const TypedAnimatableProperty<T>& GetTypedProperty() const { return *mTypedProperty; }
        CORE_FORCE_INLINE const std::vector<Keyframe<T>>& GetKeys() const { return mKeys; }

        // Adds a key (replacing a key already within epsilon of time); returns its index. Negative times become 0.
        size_t AddKey(float time, const T& value, KeyInterpolationSpec interpolation = KeyInterpolationSpec::Linear)
        {
            time = std::max(time, 0.f);
            const size_t existing = FindKey(time);
            if (existing != NoKey)
            {
                mKeys[existing].Value = value;
                mKeys[existing].Interpolation = interpolation;
                return existing;
            }

            Keyframe<T> key;
            key.Time = time;
            key.Value = value;
            key.Interpolation = interpolation;
            const auto position = std::upper_bound(mKeys.begin(), mKeys.end(), time, [](float t, const Keyframe<T>& k) { return t < k.Time; });
            return static_cast<size_t>(mKeys.insert(position, key) - mKeys.begin());
        }

        CORE_FORCE_INLINE const Keyframe<T>& GetKey(size_t index) const { return mKeys.at(index); }
        CORE_FORCE_INLINE void SetKeyValue(size_t index, const T& value) { mKeys.at(index).Value = value; }

        // The value at time; T{} without keys.
        T Evaluate(float time) const
        {
            if (mKeys.empty())
            {
                return T{};
            }
            if (time <= mKeys.front().Time)
            {
                return mKeys.front().Value;
            }
            if (time >= mKeys.back().Time)
            {
                return mKeys.back().Value;
            }

            // First key after time; the segment starts at the key before it.
            const auto next = std::upper_bound(mKeys.begin(), mKeys.end(), time, [](float t, const Keyframe<T>& k) { return t < k.Time; });
            const auto previous = next - 1;
            const float span = next->Time - previous->Time;
            const float progress = span > 0.f ? (time - previous->Time) / span : 1.f;
            const float eased = KeyInterpolationFactory::Get(previous->Interpolation).Evaluate(progress);
            return AnimationValueTraits<T>::Lerp(previous->Value, next->Value, eased);
        }

        // --- IAnimationTrack ---
        Unique<IAnimationTrack> Clone() const override { return std::make_unique<AnimationTrack<T>>(*this); }

        bool IsSameAs(const IAnimationTrack& other) const override
        {
            // Same property means same T, as in ApplyBlended
            return other.GetProperty() == GetProperty() && other.GetTargetPath() == GetTargetPath() &&
                static_cast<const AnimationTrack<T>&>(other).mKeys == mKeys;
        }

        size_t GetKeyCount() const override { return mKeys.size(); }
        float GetKeyTime(size_t index) const override { return mKeys.at(index).Time; }

        size_t SetKeyTime(size_t index, float time) override
        {
            const Keyframe<T> key = mKeys.at(index);
            mKeys.erase(mKeys.begin() + static_cast<std::ptrdiff_t>(index));
            return AddKey(time, key.Value, key.Interpolation);
        }

        KeyInterpolationSpec GetKeyInterpolation(size_t index) const override { return mKeys.at(index).Interpolation; }
        void SetKeyInterpolation(size_t index, KeyInterpolationSpec interpolation) override { mKeys.at(index).Interpolation = interpolation; }

        void RemoveKey(size_t index) override
        {
            if (index < mKeys.size())
            {
                mKeys.erase(mKeys.begin() + static_cast<std::ptrdiff_t>(index));
            }
        }

        size_t FindKey(float time, float epsilon = 1e-4f) const override
        {
            const auto key = std::lower_bound(
                mKeys.begin(), mKeys.end(), time - epsilon, [](const Keyframe<T>& k, float t) { return k.Time < t; }
            );
            return key != mKeys.end() && key->Time - time <= epsilon ? static_cast<size_t>(key - mKeys.begin()) : NoKey;
        }

        float GetEndTime() const override { return mKeys.empty() ? 0.f : mKeys.back().Time; }

        bool RecordKey(const Node& target, float time, KeyInterpolationSpec interpolation) override
        {
            T value{};
            if (!mTypedProperty->Get(target, value))
            {
                return false;
            }
            AddKey(time, value, interpolation);
            return true;
        }

        bool Apply(Node& target, float time) const override
        {
            if (mKeys.empty())
            {
                return false;
            }
            return mTypedProperty->Set(target, Evaluate(time));
        }

        bool ApplyBlended(Node& target, const IAnimationTrack& from, float fromTime, float time, float weight) const override
        {
            // Same property means same T: tracks are only created by TypedAnimatableProperty<T>::CreateTrack.
            if (from.GetProperty() != GetProperty() || from.GetKeyCount() == 0)
            {
                return Apply(target, time);
            }
            if (mKeys.empty())
            {
                return from.Apply(target, fromTime);
            }
            const T fromValue = static_cast<const AnimationTrack<T>&>(from).Evaluate(fromTime);
            return mTypedProperty->Set(target, AnimationValueTraits<T>::Lerp(fromValue, Evaluate(time), weight));
        }

    private:
        const TypedAnimatableProperty<T>* mTypedProperty; // Borrowed, owned by the AnimatablePropertyRegistry
        std::vector<Keyframe<T>> mKeys;                   // Sorted by time
    };

    template <typename T>
    Unique<IAnimationTrack> TypedAnimatableProperty<T>::CreateTrack(std::string targetPath) const
    {
        return std::make_unique<AnimationTrack<T>>(*this, std::move(targetPath));
    }
}
