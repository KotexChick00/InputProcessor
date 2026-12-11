#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>

namespace CoreEngine
{
    // KeyInterpolationSpec::Linear: s' = s, constant speed.
    class CORE_API LinearInterpolation : public IKeyInterpolation
    {
    public:
        float Evaluate(float s) const override;
    };
}
