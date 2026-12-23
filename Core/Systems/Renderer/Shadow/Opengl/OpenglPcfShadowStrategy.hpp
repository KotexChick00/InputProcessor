#pragma once
#include <Systems/Renderer/Shadow/ISoftShadowStrategy.hpp>

namespace CoreEngine
{
    // Percentage-closer filtering (Reeves, Salesin and Cook, "Rendering antialiased shadows with depth maps",
    // SIGGRAPH 1987): the average of several depth comparisons around the pixel, so the shadow edges are soft.
    // Directional/spot: a (2 * PcfKernelRadius + 1)^2 grid of texels. Point: 20 directions on a disk around
    // fragToLight, whose size PointPcfDiskRadius sets. Both are uniforms, so changing them doesn't recompile the shader.
    class OpenglPcfShadowStrategy : public ISoftShadowStrategy
    {
    public:
        const char* GetSampleShadowSource() const override;
        const char* GetSamplePointShadowSource() const override;

        void Configure(const ShadowSettings& settings) override;
        void ApplyUniforms(IShader* shader) const override;

    private:
        int mKernelRadius = 1;         // 1: 3x3 samples
        float mPointDiskRadius = .01f; // About radians: the disk's radius is sqrt(3) times this
    };
}
