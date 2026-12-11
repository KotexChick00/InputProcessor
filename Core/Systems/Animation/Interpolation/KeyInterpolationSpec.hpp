#pragma once
#include <pch.h>

namespace CoreEngine
{
    // How the value moves from a keyframe to the next one (Keyframe::Interpolation). Each spec is an
    // IKeyInterpolation strategy, obtained through KeyInterpolationFactory.
    enum class KeyInterpolationSpec
    {
        Step,     // Keeps the value of the key until the next key
        Linear,   // Constant speed
        EaseIn,   // Starts slowly, speeds up (cubic)
        EaseOut,  // Starts fast, slows down (cubic)
        EaseInOut // Slow at both ends, fastest in the middle (cubic)
    };
}
