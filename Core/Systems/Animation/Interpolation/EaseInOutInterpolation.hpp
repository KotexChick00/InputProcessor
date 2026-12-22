#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>

namespace CoreEngine
{
    // KeyInterpolationSpec::EaseInOut (cubic in-out): s' = 4s^3 for s < 0.5, else 1 - (2 - 2s)^3 / 2.
    // EaseIn squeezed into the first half and EaseOut into the second; both halves meet at (0.5, 0.5) with the
    // same slope (3), so the motion has no jolt.
    class CORE_API EaseInOutInterpolation : public IKeyInterpolation
    {
    public:
        float Evaluate(float s) const override;
    };
}
