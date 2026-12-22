#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>

namespace CoreEngine
{
    // KeyInterpolationSpec::EaseOut: s' = 1 - (1 - s)^3, starts fast and slows down.
    class CORE_API EaseOutInterpolation : public IKeyInterpolation
    {
    public:
        float Evaluate(float s) const override;
    };
}
