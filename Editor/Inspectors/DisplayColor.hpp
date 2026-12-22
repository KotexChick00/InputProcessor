#pragma once
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <algorithm>
#include <cmath>

namespace Editor
{
    // The colors of a PbrMaterialData are linear, those of a color picker gamma encoded. This is the encoding at the end of
    // the PBR shader, so the picker shows what an unlit surface of that color looks like in the viewport. The alpha stays.
    class DisplayColor
    {
    public:
        static CoreEngine::ColorRGBA FromLinear(const CoreEngine::ColorRGBA& color)
        {
            return Power(color, 1.0f / Gamma);
        }
        static CoreEngine::ColorRGBA ToLinear(const CoreEngine::ColorRGBA& color) { return Power(color, Gamma); }

    private:
        static constexpr float Gamma = 2.2f;

        static CoreEngine::ColorRGBA Power(const CoreEngine::ColorRGBA& color, float exponent)
        {
            const auto power = [exponent](float channel) {
                return std::pow(std::max(channel, 0.0f), exponent);
            };
            return CoreEngine::ColorRGBA(power(color.Red), power(color.Green), power(color.Blue), color.Alpha);
        }
    };
}
