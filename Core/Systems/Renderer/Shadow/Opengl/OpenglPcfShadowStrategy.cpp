#include <Systems/Renderer/Shadow/Opengl/OpenglPcfShadowStrategy.hpp>

namespace CoreEngine
{
    static constexpr const char* PCF_UNIFORM_KERNEL_RADIUS = "uPcfKernelRadius";
    static constexpr const char* PCF_UNIFORM_POINT_DISK_RADIUS = "uPcfPointDiskRadius";
    // The Phong shader's reach of the atlas samples, which its normal offset grows with
    static constexpr const char* UNIFORM_SHADOW_FILTER_TEXELS = "uShadowFilterTexels";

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
// Every sample is compared with where its own ray meets the plane of the surface, so the slope of the surface takes no
// bias and the edge of the shadow stays where one sample would put it, however wide the disk is.
// Next to something standing on the surface, that alone would also darken the side the light shines on: the disk reaches
// past the foot of a lit wall. So a hit low over the surface for its distance counts only as much as the fragment
// itself is in shadow.
float SamplePointShadow(samplerCubeArray maps, float cube, vec3 fragToLight, vec3 normal, float currentDepth, float bias)
{
    const float FARTHEST_PLANE = 4.0; // A ray along the surface meets its plane very far, or never
    const float STANDING_SLOPE = 1.5; // Above 1 for walls the light doesn't shine straight at
    const float SMALLEST_SINE = 0.05;

    // Lengths are fractions of the distance from the light to the fragment
    float depthScale = 1.0 / max(currentDepth, 1e-6);
    vec3 direction = normalize(fragToLight);
    float facing = dot(direction, normal);
    float cosTheta = min(abs(facing), 1.0);
    // Foot of a wall straight ahead: seen from the fragment, its hits are at most this steep over the surface
    float standingSlope = STANDING_SLOPE * cosTheta / max(sqrt(1.0 - cosTheta * cosTheta), SMALLEST_SINE);
    float ownShadow = currentDepth - bias > texture(maps, vec4(direction, cube)).r ? 1.0 : 0.0;

    // The disk's radius is an angle: the penumbra already grows with the distance to the light
    float shadow = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        vec3 sampleDirection = normalize(direction + PCF_SAMPLE_DIRECTIONS[i] * uPcfPointDiskRadius);
        float sampleFacing = dot(sampleDirection, normal);
        float planeDistance = facing * sampleFacing > 0.0 ? min(facing / sampleFacing, FARTHEST_PLANE) : FARTHEST_PLANE;
        float hitDistance = texture(maps, vec4(sampleDirection, cube)).r * depthScale;
        if (planeDistance * (1.0 - bias * depthScale) > hitDistance)
        {
            float height = (planeDistance - hitDistance) * abs(sampleFacing);
            float reach = length(sampleDirection * planeDistance - direction);
            shadow += height > standingSlope * reach ? 1.0 : ownShadow;
        }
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
    }
}
