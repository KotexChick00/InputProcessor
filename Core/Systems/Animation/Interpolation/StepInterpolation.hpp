#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>

namespace CoreEngine
{
    // KeyInterpolationSpec::Step: keeps the value of the first key for the whole segment.
    class CORE_API StepInterpolation : public IKeyInterpolation
    {
    public:
        float Evaluate(float s) const override;
    };
}
