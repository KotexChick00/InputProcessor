#include <Systems/Animation/Interpolation/EaseInInterpolation.hpp>

namespace CoreEngine
{
    float EaseInInterpolation::Evaluate(float s) const
    {
        return s * s * s;
    }
}
