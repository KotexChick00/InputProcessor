#include <Systems/Animation/Interpolation/KeyInterpolationFactory.hpp>
#include <Systems/Animation/Interpolation/StepInterpolation.hpp>
#include <Systems/Animation/Interpolation/LinearInterpolation.hpp>
#include <Systems/Animation/Interpolation/EaseInInterpolation.hpp>
#include <Systems/Animation/Interpolation/EaseOutInterpolation.hpp>
#include <Systems/Animation/Interpolation/EaseInOutInterpolation.hpp>

namespace CoreEngine
{
    const IKeyInterpolation& KeyInterpolationFactory::Get(KeyInterpolationSpec spec)
    {
        static const StepInterpolation sStep;
        static const LinearInterpolation sLinear;
        static const EaseInInterpolation sEaseIn;
        static const EaseOutInterpolation sEaseOut;
        static const EaseInOutInterpolation sEaseInOut;

        switch (spec)
        {
        case KeyInterpolationSpec::Step:
            return sStep;
        case KeyInterpolationSpec::Linear:
            return sLinear;
        case KeyInterpolationSpec::EaseIn:
            return sEaseIn;
        case KeyInterpolationSpec::EaseOut:
            return sEaseOut;
        case KeyInterpolationSpec::EaseInOut:
            return sEaseInOut;
        }
        return sLinear;
    }
}
