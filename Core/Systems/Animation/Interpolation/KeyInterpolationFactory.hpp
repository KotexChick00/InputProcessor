#pragma once
#include <Systems/Animation/Interpolation/IKeyInterpolation.hpp>
#include <Systems/Animation/Interpolation/KeyInterpolationSpec.hpp>

namespace CoreEngine
{
    // Gives the IKeyInterpolation strategy of a spec. A new interpolation is a new strategy plus a case here.
    class CORE_API KeyInterpolationFactory
    {
    public:
        // The shared instance of the spec (strategies have no state); Linear for an unknown value.
        static const IKeyInterpolation& Get(KeyInterpolationSpec spec);
    };
}
