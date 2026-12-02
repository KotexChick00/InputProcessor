#pragma once
#include <Systems/Renderer/Shadow/ISoftShadowStrategy.hpp>

namespace CoreEngine
{
    // Percentage-closer filtering, as in LearnOpenGL: the average of several depth comparisons around the pixel,
    // so the shadow edges are soft.
    // Directional/spot: a (2 * PcfKernelRadius + 1)^2 grid of texels. Point: 20 directions around fragToLight,
    // PointPcfDiskRadius away. Both are uniforms, so changing them doesn't recompile the shader.
    class OpenglPcfShadowStrategy : public ISoftShadowStrategy
    {
    public:
        const char* GetSampleShadowSource() const override;
        const char* GetSamplePointShadowSource() const override;

        void Configure(const ShadowSettings& settings) override;
        void ApplyUniforms(IShader* shader) const override;

    private:
        int mKernelRadius = 1;         // 1: 3x3 samples
        float mPointDiskRadius = .05f; // In the units of the cubemap's direction (fragToLight / range)
    };
}
