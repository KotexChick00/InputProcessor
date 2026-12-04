#include <Systems/Animation/Interpolation/EaseInOutInterpolation.hpp>

namespace CoreEngine
{
    float EaseInOutInterpolation::Evaluate(float s) const
    {
        if (s < 0.5f)
        {
            return 4.f * s * s * s;
        }
        const float inverse = 2.f - 2.f * s;
        return 1.f - inverse * inverse * inverse * 0.5f;
    }
}
