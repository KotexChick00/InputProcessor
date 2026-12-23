#pragma once
#include <pch.h>
#include <Systems/Animation/Interpolation/KeyInterpolationSpec.hpp>

namespace CoreEngine
{
    // A value of an AnimationTrack<T> at a time (seconds from the start of the clip).
    template <typename T>
    struct Keyframe
    {
        float Time = 0.f;
        T Value{};
        // How the value moves from this key to the next one (unused on the last key).
        KeyInterpolationSpec Interpolation = KeyInterpolationSpec::Linear;

        bool operator==(const Keyframe&) const = default;
    };
}
