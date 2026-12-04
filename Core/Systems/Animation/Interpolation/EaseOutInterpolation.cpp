#include <Systems/Animation/Interpolation/EaseOutInterpolation.hpp>

namespace CoreEngine
{
    float EaseOutInterpolation::Evaluate(float s) const
    {
        const float inverse = 1.f - s;
        return 1.f - inverse * inverse * inverse;
    }
}
