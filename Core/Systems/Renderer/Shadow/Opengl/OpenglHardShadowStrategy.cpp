#include <Systems/Renderer/Shadow/Opengl/OpenglHardShadowStrategy.hpp>

namespace CoreEngine
{
    static constexpr const char* HARD_SAMPLE_SHADOW_SOURCE = R"(
float SampleShadow(vec2 uv, float currentDepth, float bias, vec4 tile)
{
    return currentDepth - bias > ShadowDepthAt(uv, tile) ? 1.0 : 0.0;
}
)";

    static constexpr const char* HARD_SAMPLE_POINT_SHADOW_SOURCE = R"(
float SamplePointShadow(samplerCubeArray maps, float cube, vec3 fragToLight, vec3 normal, float currentDepth, float bias)
{
    return currentDepth - bias > texture(maps, vec4(fragToLight, cube)).r ? 1.0 : 0.0;
}
)";

    const char* OpenglHardShadowStrategy::GetSampleShadowSource() const
    {
        return HARD_SAMPLE_SHADOW_SOURCE;
    }

    const char* OpenglHardShadowStrategy::GetSamplePointShadowSource() const
    {
        return HARD_SAMPLE_POINT_SHADOW_SOURCE;
    }
}
