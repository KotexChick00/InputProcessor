#include <Systems/Renderer/Shadow/Opengl/OpenglPcfShadowStrategy.hpp>

namespace CoreEngine
{
    static constexpr const char* PCF_UNIFORM_KERNEL_RADIUS = "uPcfKernelRadius";
    static constexpr const char* PCF_UNIFORM_POINT_DISK_RADIUS = "uPcfPointDiskRadius";

    static constexpr const char* PCF_SAMPLE_SHADOW_SOURCE = R"(
uniform int uPcfKernelRadius = 1;
float SampleShadow(vec2 uv, float currentDepth, float bias, vec4 tile)
{
    float shadow = 0.0;
    for (int x = -uPcfKernelRadius; x <= uPcfKernelRadius; ++x)
    {
        for (int y = -uPcfKernelRadius; y <= uPcfKernelRadius; ++y)
        {
            float closestDepth = ShadowDepthAt(uv + vec2(x, y) * uShadowTexelSize, tile);
            shadow += currentDepth - bias > closestDepth ? 1.0 : 0.0;
        }
    }
    float side = float(2 * uPcfKernelRadius + 1);
    return shadow / (side * side);
}
)";

    // The 20 offset directions of LearnOpenGL's point shadow PCF (gridSamplingDisk).
    static constexpr const char* PCF_SAMPLE_POINT_SHADOW_SOURCE = R"(
uniform float uPcfPointDiskRadius = 0.05;
const vec3 PCF_SAMPLE_DIRECTIONS[20] = vec3[](
    vec3(1, 1, 1), vec3(1, -1, 1), vec3(-1, -1, 1), vec3(-1, 1, 1),
    vec3(1, 1, -1), vec3(1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1),
    vec3(1, 1, 0), vec3(1, -1, 0), vec3(-1, -1, 0), vec3(-1, 1, 0),
    vec3(1, 0, 1), vec3(-1, 0, 1), vec3(1, 0, -1), vec3(-1, 0, -1),
    vec3(0, 1, 1), vec3(0, -1, 1), vec3(0, -1, -1), vec3(0, 1, -1));
float SamplePointShadow(samplerCube map, vec3 fragToLight, float currentDepth, float bias)
{
    // Wider disk farther from the light, so the penumbra grows with the distance
    float diskRadius = uPcfPointDiskRadius * (1.0 + currentDepth);
    vec3 direction = normalize(fragToLight);
    float shadow = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        float closestDepth = texture(map, direction + PCF_SAMPLE_DIRECTIONS[i] * diskRadius).r;
        shadow += currentDepth - bias > closestDepth ? 1.0 : 0.0;
    }
    return shadow / 20.0;
}
)";

    const char* OpenglPcfShadowStrategy::GetSampleShadowSource() const
    {
        return PCF_SAMPLE_SHADOW_SOURCE;
    }

    const char* OpenglPcfShadowStrategy::GetSamplePointShadowSource() const
    {
        return PCF_SAMPLE_POINT_SHADOW_SOURCE;
    }

    void OpenglPcfShadowStrategy::Configure(const ShadowSettings& settings)
    {
        mKernelRadius = settings.PcfKernelRadius;
        mPointDiskRadius = settings.PointPcfDiskRadius;
    }

    void OpenglPcfShadowStrategy::ApplyUniforms(IShader* shader) const
    {
        if (shader->HasUniform(PCF_UNIFORM_KERNEL_RADIUS))
        {
            shader->SetUniform1i(PCF_UNIFORM_KERNEL_RADIUS, mKernelRadius);
        }
        if (shader->HasUniform(PCF_UNIFORM_POINT_DISK_RADIUS))
        {
            shader->SetUniform1f(PCF_UNIFORM_POINT_DISK_RADIUS, mPointDiskRadius);
        }
    }
}
