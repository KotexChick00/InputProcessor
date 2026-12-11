#pragma once
#include <pch.h>

namespace CoreEngine
{
    // Strategy of a KeyInterpolationSpec: reshapes the progress inside a segment between two keyframes.
    // The track then mixes the two values with AnimationValueTraits<T>::Lerp(a, b, Evaluate(s)).
    // Strategies have no state: one shared instance per spec (KeyInterpolationFactory::Get).
    class CORE_API IKeyInterpolation
    {
    public:
        virtual ~IKeyInterpolation() = default;

        // s is the progress in the segment, in [0, 1]; returns the eased progress s' (0 at s = 0, 1 at s = 1,
        // except Step which stays 0).
        virtual float Evaluate(float s) const = 0;
    };
}
