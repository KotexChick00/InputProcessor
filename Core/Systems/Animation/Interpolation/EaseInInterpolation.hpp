#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>

namespace CoreEngine
{
    // KeyInterpolationSpec::EaseIn: s' = s^3, starts slowly and speeds up.
    class CORE_API EaseInInterpolation : public IKeyInterpolation
    {
    public:
        float Evaluate(float s) const override;
    };
}
