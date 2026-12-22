#include <Systems/Renderer/Shadow/Opengl/OpenglPcfShadowStrategy.hpp>

namespace CoreEngine
{
    static constexpr const char* PCF_UNIFORM_KERNEL_RADIUS = "uPcfKernelRadius";
    static constexpr const char* PCF_UNIFORM_POINT_DISK_RADIUS = "uPcfPointDiskRadius";
    // The Phong shader's reach of the samples, which its bias of the spot/point shadows grows with
    static constexpr const char* UNIFORM_SHADOW_FILTER_TEXELS = "uShadowFilterTexels";
    static constexpr const char* UNIFORM_POINT_SHADOW_FILTER_ANGLE = "uPointShadowFilterAngle";
    // Longest offset of PCF_SAMPLE_DIRECTIONS across fragToLight, in disk radii
    static constexpr float POINT_DISK_REACH = 1.7320508f;

    static constexpr const char* PCF_SAMPLE_SHADOW_SOURCE = R"(
uniform int uPcfKernelRadius = 1;
float SampleShadow(vec2 uv, float currentDepth, float bias, vec4 tile)
{
    vec2 texel = uShadowTexelSize / tile.zw; // uv covers the light's tile, not the whole atlas
    float shadow = 0.0;
    for (int x = -uPcfKernelRadius; x <= uPcfKernelRadius; ++x)
    {
        for (int y = -uPcfKernelRadius; y <= uPcfKernelRadius; ++y)
        {
            float closestDepth = ShadowDepthAt(uv + vec2(x, y) * texel, tile);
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
float SamplePointShadow(samplerCubeArray maps, float cube, vec3 fragToLight, float currentDepth, float bias)
{
    // An angle: the penumbra already grows with the distance to the light
    float diskRadius = uPcfPointDiskRadius;
    vec3 direction = normalize(fragToLight);
    float shadow = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        float closestDepth = texture(maps, vec4(direction + PCF_SAMPLE_DIRECTIONS[i] * diskRadius, cube)).r;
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
        if (shader->HasUniform(UNIFORM_SHADOW_FILTER_TEXELS))
        {
            shader->SetUniform1f(UNIFORM_SHADOW_FILTER_TEXELS, static_cast<float>(mKernelRadius));
        }
        if (shader->HasUniform(UNIFORM_POINT_SHADOW_FILTER_ANGLE))
        {
            shader->SetUniform1f(UNIFORM_POINT_SHADOW_FILTER_ANGLE, mPointDiskRadius * POINT_DISK_REACH);
        }
    }
}
