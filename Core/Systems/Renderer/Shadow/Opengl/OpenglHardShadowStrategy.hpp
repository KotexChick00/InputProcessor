#pragma once
#include <Systems/Renderer/Shadow/ISoftShadowStrategy.hpp>

namespace CoreEngine
{
    // No filtering: one depth comparison per pixel, so the shadow edges are sharp and aliased.
    class OpenglHardShadowStrategy : public ISoftShadowStrategy
    {
    public:
        const char* GetSampleShadowSource() const override;
        const char* GetSamplePointShadowSource() const override;
    };
}
