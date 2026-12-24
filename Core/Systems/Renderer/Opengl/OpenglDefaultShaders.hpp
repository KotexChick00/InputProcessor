#pragma once

namespace CoreEngine
{
    // What the vertex shaders of meshes share, put between their #version and MAX_SKIN_JOINTS and the shader itself
    // (OpenglRendererPlatform): a skinned mesh's vertex follows up to four joints.
    inline constexpr const char* SKINNING_VERTEX_INPUTS = R"(
layout(location = 5) in vec4 aJoints;
layout(location = 6) in vec4 aWeights;
layout(std140) uniform JointBlock
{
    mat4 uJoints[MAX_SKIN_JOINTS];
};
uniform bool uSkinned = false;

mat4 JointMatrix(float joint)
{
    return uJoints[clamp(int(joint), 0, MAX_SKIN_JOINTS - 1)];
}

// The identity for a mesh that isn't skinned.
mat4 SkinMatrix()
{
    if (!uSkinned)
    {
        return mat4(1.0);
    }
    return aWeights.x * JointMatrix(aJoints.x) + aWeights.y * JointMatrix(aJoints.y)
         + aWeights.z * JointMatrix(aJoints.z) + aWeights.w * JointMatrix(aJoints.w);
}

// The cofactor matrix times the sign of the determinant: it turns a normal like the inverse transpose does, without a
// division, so it exists for a joint scaled to nothing too.
mat3 SkinNormalMatrix(mat3 m)
{
    mat3 cofactor = mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1]));
    return dot(m[0], cofactor[0]) < 0.0 ? -cofactor : cofactor;
}

// Unit length, so that joints of different scales weigh the same between the vertices; zero stays zero.
vec3 SkinDirection(mat3 m, vec3 direction)
{
    vec3 turned = m * direction;
    float size = length(turned);
    return size > 0.0 ? turned / size : turned;
}
)";

    // Shader of the meshes without a MeshMaterialComponent: vertex color (attribute 3, RGBA), transformed by
    // the pipeline matrices (ShaderUniforms.hpp, identity until set).
    inline constexpr const char* DEFAULT_VERTEX_COLOR_VERTEX_SHADER = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 aColor;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);
out vec4 vColor;
void main()
{
    vColor = aColor;
    gl_Position = uProjection * uView * uModel * (SkinMatrix() * vec4(aPosition, 1.0));
}
)";

    inline constexpr const char* DEFAULT_VERTEX_COLOR_FRAGMENT_SHADER = R"(#version 330 core
in vec4 vColor;
out vec4 FragColor;
void main()
{
    FragColor = vColor;
}
)";

    // Shaders of the meshes whose MeshMaterialComponent has no shader: Phong or metallic-roughness PBR, as their
    // IMaterialData asks (GetDefaultShaderType), with the scene ambient and every light of the LightBlock (LightData.hpp,
    // filled by the LightManager); uniform names in ShaderUniforms.hpp and in Material/ (LitShaderUniforms.hpp,
    // PhongShaderUniforms.hpp and PbrShaderUniforms.hpp), material set by PhongMaterialData and PbrMaterialData.
    // They share the vertex shader. Attribute locations match MeshData: 0 position, 1 normal, 2 texture coordinate,
    // 3 color, 4 tangent.
    // The pipeline uniforms default to identity matrices; the renderer sets Model/NormalMatrix from the
    // TransformComponent and View/Projection from the main camera.
    inline constexpr const char* LIT_VERTEX_SHADER = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTextureCoordinate;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec4 aTangent;

uniform mat4 uModel = mat4(1.0);
uniform mat3 uNormalMatrix = mat3(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);

out vec3 vFragPosition;
out vec3 vNormal;
out vec3 vTangent;
out vec3 vBitangent;
out vec2 vTextureCoordinate;
out vec4 vColor;

void main()
{
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    vec3 bitangent = cross(aNormal, aTangent.xyz) * aTangent.w;
    mat4 skin = SkinMatrix();
    if (uSkinned)
    {
        mat3 normalMatrix = SkinNormalMatrix(mat3(skin));
        normal = SkinDirection(normalMatrix, normal);
        tangent = SkinDirection(normalMatrix, tangent);
        bitangent = SkinDirection(normalMatrix, bitangent);
    }
    vec4 worldPosition = uModel * (skin * vec4(aPosition, 1.0));
    vFragPosition = worldPosition.xyz;
    vNormal = uNormalMatrix * normal; // Zero when the mesh has no normals
    // Zero when the mesh has no tangents. The bitangent is built in the mesh's space, then transformed like the normal
    // (the normal map bends the mesh's own surface): a mirrored model matrix keeps it on the right side.
    vTangent = uNormalMatrix * tangent;
    vBitangent = uNormalMatrix * bitangent;
    vTextureCoordinate = aTextureCoordinate;
    vColor = aColor;
    gl_Position = uProjection * uView * worldPosition;
}
)";

    // The lit fragment shaders (Phong, Pbr) only differ in their material and in how it reflects a light. Each one is put
    // together (GetDefaultShaderSources of the OpenglRendererPlatform) from the GLSL version, the MAX_* constants of
    // LightData.hpp as macros, and four parts:
    //   1. LIT_FRAGMENT_INPUTS: the camera, the lights, their shadows and attenuation.
    //   2. Its own material: `uniform Material uMaterial` (with DoubleSided, HasNormalTexture, NormalTexture and
    //      NormalScale, which part 3 reads), `struct Surface` (with Normal, the rest is its own) and
    //      `vec3 Shade(vec3 lightDirection, vec3 radiance, Surface surface)`: the light the surface sends to the camera
    //      from one light. lightDirection points from the fragment to the light.
    //   3. LIT_FRAGMENT_LIGHTING: the normals of the fragment and the sum of the lights.
    //   4. Its own main().
    inline constexpr const char* LIT_FRAGMENT_INPUTS = R"(
uniform vec3 uViewPosition = vec3(0.0, 0.0, 1.0);
uniform vec3 uViewDirection = vec3(0.0); // Toward an orthographic camera, zero for a perspective one
uniform float uExposure = 1.0; // Factor, from the camera's EV
uniform int uToneMapping = 0;  // ToneMappingSpec: 0 none, 1 Reinhard

// Lights (LightData.hpp, std140): colors are premultiplied by the intensity.
// Shadow: x: slot of the light's shadow map (< 0: none), y: depth bias.
struct DirectionalLight
{
    vec4 Direction;
    vec4 Color;
    vec4 Shadow;
};

struct PointLight
{
    vec4 PositionRange;
    vec4 Color;
    vec4 Shadow;
};

struct SpotLight
{
    vec4 PositionRange;
    vec4 DirectionCosOuter;
    vec4 ColorCosInner;
    vec4 Shadow;
};

layout(std140) uniform LightBlock
{
    vec4 uAmbient;
    ivec4 uLightCounts;
    DirectionalLight uDirectionalLights[MAX_DIRECTIONAL_LIGHTS];
    PointLight uPointLights[MAX_POINT_LIGHTS];
    SpotLight uSpotLights[MAX_SPOT_LIGHTS];
    mat4 uShadowMatrices[MAX_SHADOW_MAPS];
    vec4 uShadowTiles[MAX_SHADOW_MAPS];
};

// Shadows (Shadow/ShadowRenderer): the directional/spot maps share the tiles of one atlas, each point light has a
// cubemap of the array storing its distance divided by its range.
uniform sampler2D uShadowAtlas;
uniform vec2 uShadowTexelSize = vec2(1.0 / 4096.0);
uniform samplerCubeArray uPointShadowMaps;
// How far SampleShadow of the ISoftShadowStrategy samples around the looked-up point, in atlas texels (set by its
// ApplyUniforms, 0 for one sample). The normal offset of the atlas lookups grows with it.
uniform float uShadowFilterTexels = 0.0;

in vec3 vFragPosition;
in vec3 vNormal;
in vec3 vTangent;
in vec3 vBitangent;
in vec2 vTextureCoordinate;
in vec4 vColor;

out vec4 FragColor;

// Unit direction from a point of the scene to the viewer. An orthographic camera's view lines are parallel.
vec3 ViewDirection(vec3 position)
{
    return dot(uViewDirection, uViewDirection) > 0.0 ? uViewDirection : normalize(uViewPosition - position);
}

// Depth stored at uv (0..1 in the light's map) of the atlas tile (xy offset, zw scale), clamped half a texel inside
// the tile so the filtering never reads a neighbor tile.
float ShadowDepthAt(vec2 uv, vec4 tile)
{
    vec2 halfTexel = 0.5 * uShadowTexelSize / tile.zw;
    return texture(uShadowAtlas, tile.xy + clamp(uv, halfTexel, 1.0 - halfTexel) * tile.zw).r;
}

// SampleShadow / SamplePointShadow, given by the ISoftShadowStrategy
// @SAMPLE_SHADOW
// @SAMPLE_POINT_SHADOW

// Lookup position of a shadow map, against shadow acne without detaching the shadows. normal: the mesh's own, not
// bent by a normal map (the shadow map only knows the real surface). footprint: how wide (in meters, around the
// fragment, across the light's direction) the samples reach; across it a surface seen at an angle theta moves by
// about footprint * tan(theta) along the light. The fragment is moved along its normal by
// footprint * sin(theta) (NORMAL_OFFSET_SCALE for margin), which puts it that much nearer to the light than the
// surface behind it, at every sample. Unlike a depth bias, the point stays just above the surface: a caster
// standing on it still blocks it, so its shadow starts at its foot.
const float NORMAL_OFFSET_SCALE = 1.5;
vec3 NormalOffsetPosition(float footprint, vec3 normal, vec3 lightDirection)
{
    float cosTheta = clamp(dot(normal, lightDirection), 0.0, 1.0);
    float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
    return vFragPosition + normal * (footprint * sinTheta * NORMAL_OFFSET_SCALE);
}

// 0 lit .. 1 in shadow by one cascade of a directional light (the tile of slot), or -1 when the fragment is outside its
// map (or beyond its far plane). edge: how far inside the map's border the lookup is, as a fraction of the map.
// The orthographic projection changes uv and depth linearly in world space, by the lengths of the matrix's rows (x for
// uv, z for depth; clip space is twice the [0, 1] range). The bias is in meters.
float CascadeShadow(int slot, float bias, vec3 normal, vec3 lightDirection, out float edge)
{
    mat4 lightSpace = uShadowMatrices[slot];
    float uvPerMeter = 0.5 * length(vec3(lightSpace[0][0], lightSpace[1][0], lightSpace[2][0]));
    float depthPerMeter = 0.5 * length(vec3(lightSpace[0][2], lightSpace[1][2], lightSpace[2][2]));
    float tileTexels = uShadowTiles[slot].z / uShadowTexelSize.x;
    float footprint = (uShadowFilterTexels + 1.0) / (tileTexels * max(uvPerMeter, 1e-6));

    vec3 position = NormalOffsetPosition(footprint, normal, lightDirection);
    vec4 clip = lightSpace * vec4(position, 1.0);
    vec3 projected = clip.xyz / clip.w * 0.5 + 0.5;
    edge = min(min(projected.x, 1.0 - projected.x), min(projected.y, 1.0 - projected.y));
    if (projected.z > 1.0 || edge < 0.0)
    {
        return -1.0;
    }
    return SampleShadow(projected.xy, projected.z, bias * depthPerMeter, uShadowTiles[slot]);
}

// Width of the band along a cascade's border over which it fades into the next one, as a fraction of its map.
const float CASCADE_BLEND = 0.1;

// Directional: the first cascade whose map holds the fragment, the sharpest one there is for it (shadow: its LightData
// Shadow, x the first cascade's slot, z their count). Beyond the last one: lit.
float ShadowFactor(vec4 shadow, vec3 normal, vec3 lightDirection)
{
    int first = int(shadow.x);
    int count = int(shadow.z);
    for (int cascade = 0; cascade < count; ++cascade)
    {
        float edge;
        float factor = CascadeShadow(first + cascade, shadow.y, normal, lightDirection, edge);
        if (factor < 0.0)
        {
            continue;
        }
        if (edge < CASCADE_BLEND && cascade + 1 < count)
        {
            float nextEdge;
            float next = CascadeShadow(first + cascade + 1, shadow.y, normal, lightDirection, nextEdge);
            if (next >= 0.0)
            {
                factor = mix(next, factor, edge / CASCADE_BLEND);
            }
        }
        return factor;
    }
    return 0.0;
}

// Spot: its tile stores the distance to the light divided by its range, like a point light's cubemap.
float SpotShadowFactor(vec4 shadow, vec3 lightPosition, float range, float cosOuter, vec3 normal, vec3 lightDirection)
{
    // Angle covered by one texel of the tile: the projection spans 2 * tan(outer angle) over the tile's texels
    float tileTexels = uShadowTiles[int(shadow.x)].z / uShadowTexelSize.x;
    float cosine = max(cosOuter, 1e-3);
    float texelAngle = 2.0 * sqrt(max(1.0 - cosine * cosine, 0.0)) / cosine / tileTexels;
    float footprint = (uShadowFilterTexels + 1.0) * texelAngle; // Radians

    vec3 position = NormalOffsetPosition(length(lightPosition - vFragPosition) * footprint, normal, lightDirection);
    int slot = int(shadow.x);
    vec4 clip = uShadowMatrices[slot] * vec4(position, 1.0);
    vec3 projected = clip.xyz / clip.w * 0.5 + 0.5;
    // Outside the light's map (or beyond its far plane): lit
    if (projected.z > 1.0 || any(lessThan(projected.xy, vec2(0.0))) || any(greaterThan(projected.xy, vec2(1.0))))
    {
        return 0.0;
    }
    float currentDepth = length(position - lightPosition) / max(range, 1e-4);
    return SampleShadow(projected.xy, currentDepth, currentDepth * shadow.y, uShadowTiles[slot]);
}

// 0 lit .. 1 in shadow, for a point light with a cubemap.
float PointShadowFactor(vec4 shadow, vec3 lightPosition, float range, vec3 normal, vec3 lightDirection)
{
    // A face spans 90 degrees (2 units of direction) over its texels. The offset only covers one texel, not the reach of
    // the filter: it moves the lookup away from the light, so the edge of the shadow would move with a wider filter.
    float texelAngle = 2.0 / float(textureSize(uPointShadowMaps, 0).x);

    vec3 position = NormalOffsetPosition(length(lightPosition - vFragPosition) * texelAngle, normal, lightDirection);
    vec3 fragToLight = position - lightPosition;
    float currentDepth = length(fragToLight) / max(range, 1e-4);
    if (currentDepth > 1.0)
    {
        return 0.0;
    }
    float bias = currentDepth * shadow.y;
    return SamplePointShadow(uPointShadowMaps, shadow.x, fragToLight, normal, currentDepth, bias);
}

// Inverse square falloff (distances in meters, as KHR_lights_punctual), smoothly windowed to reach 0 at range. Closer
// than 1 cm it stays at the value of 1 cm, instead of growing to infinity.
float Attenuation(float lightDistance, float range)
{
    float ratio = lightDistance / max(range, 1e-4);
    float window = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
    return window * window / max(lightDistance * lightDistance, 1e-4);
}

// Fade between the cones of a spot light, 1 inside the inner one and 0 outside the outer one: the reference code of
// KHR_lights_punctual (steep at the inner cone, leveling off towards the outer one). With both cones the same it is a
// sharp edge. cosAngle: cosine of the angle between the light's axis and the fragment.
float ConeAttenuation(float cosAngle, float cosInner, float cosOuter)
{
    float fade = clamp((cosAngle - cosOuter) / max(cosInner - cosOuter, 0.001), 0.0, 1.0);
    return fade * fade;
}
)";

    inline constexpr const char* LIT_FRAGMENT_LIGHTING = R"(
// Set by the RendererSystem for a material with an alpha cutoff when the scene is multisampled.
uniform bool uAlphaToCoverage = false;

// The alpha test: discards below the cutoff (0 never discards) and returns the output alpha. With uAlphaToCoverage that
// is the part of the pixel above the cutoff, which Opengl turns into covered samples, so the cut edge is smoothed.
float AlphaTest(float alpha, float cutoff)
{
    if (!uAlphaToCoverage || cutoff <= 0.0)
    {
        if (alpha < cutoff)
        {
            discard;
        }
        return alpha;
    }
    float coverage = clamp((alpha - cutoff) / max(fwidth(alpha), 1e-4) + 0.5, 0.0, 1.0);
    if (coverage == 0.0)
    {
        discard;
    }
    return coverage;
}

// Mesh: the normal of the mesh itself. Shading: what lights it, bent by the normal map (not without tangents).
struct Normals
{
    vec3 Mesh;
    vec3 Shading;
};

// Only meaningful when the mesh has normals. Call it before a discard: derivatives (texture() uses them too) are
// undefined after it.
Normals ReadNormals()
{
    // Points to the side of the face the camera sees, whatever the winding or a mirrored model matrix
    vec3 seenSide = cross(dFdx(vFragPosition), dFdy(vFragPosition));

    Normals normals;
    normals.Mesh = normalize(vNormal);
    normals.Shading = normals.Mesh;
    if (uMaterial.HasNormalTexture)
    {
        vec3 mappedNormal = texture(uMaterial.NormalTexture, vTextureCoordinate).xyz * 2.0 - 1.0; // Tangent space
        mappedNormal.xy *= uMaterial.NormalScale;
        if (dot(vTangent, vTangent) > 0.0)
        {
            // The vectors as interpolated, not normalized one by one: MikkTSpace bakes the normal maps for that
            normals.Shading = normalize(mat3(vTangent, vBitangent, vNormal) * mappedNormal);
        }
    }
    if (uMaterial.DoubleSided && dot(normals.Mesh, seenSide) < 0.0)
    {
        // The back of a double-sided face, its bumps seen from behind
        normals.Mesh = -normals.Mesh;
        normals.Shading = -normals.Shading;
    }
    return normals;
}

// What the surface reflects of every light of the LightBlock, shadows included, without the ambient.
vec3 ShadeLights(Surface surface, vec3 meshNormal)
{
    vec3 color = vec3(0.0);
    for (int i = 0; i < min(uLightCounts.x, MAX_DIRECTIONAL_LIGHTS); ++i)
    {
        vec3 lightDirection = normalize(-uDirectionalLights[i].Direction.xyz);
        float lit = uDirectionalLights[i].Shadow.x >= 0.0 ? 1.0 - ShadowFactor(uDirectionalLights[i].Shadow, meshNormal, lightDirection) : 1.0;
        color += lit * Shade(lightDirection, uDirectionalLights[i].Color.rgb, surface);
    }

    for (int i = 0; i < min(uLightCounts.y, MAX_POINT_LIGHTS); ++i)
    {
        vec3 toLight = uPointLights[i].PositionRange.xyz - vFragPosition;
        float lightDistance = length(toLight);
        float attenuation = Attenuation(lightDistance, uPointLights[i].PositionRange.w);
        if (attenuation > 0.0)
        {
            vec3 lightDirection = toLight / max(lightDistance, 1e-4);
            if (uPointLights[i].Shadow.x >= 0.0)
            {
                attenuation *= 1.0 - PointShadowFactor(uPointLights[i].Shadow, uPointLights[i].PositionRange.xyz, uPointLights[i].PositionRange.w, meshNormal, lightDirection);
            }
            color += attenuation * Shade(lightDirection, uPointLights[i].Color.rgb, surface);
        }
    }

    for (int i = 0; i < min(uLightCounts.z, MAX_SPOT_LIGHTS); ++i)
    {
        vec3 toLight = uSpotLights[i].PositionRange.xyz - vFragPosition;
        float lightDistance = length(toLight);
        vec3 lightDirection = toLight / max(lightDistance, 1e-4);
        float theta = dot(-lightDirection, uSpotLights[i].DirectionCosOuter.xyz);
        float cone = ConeAttenuation(theta, uSpotLights[i].ColorCosInner.w, uSpotLights[i].DirectionCosOuter.w);
        float attenuation = cone * Attenuation(lightDistance, uSpotLights[i].PositionRange.w);
        if (attenuation > 0.0 && uSpotLights[i].Shadow.x >= 0.0)
        {
            attenuation *= 1.0 - SpotShadowFactor(uSpotLights[i].Shadow, uSpotLights[i].PositionRange.xyz, uSpotLights[i].PositionRange.w, uSpotLights[i].DirectionCosOuter.w, meshNormal, lightDirection);
        }
        if (attenuation > 0.0)
        {
            color += attenuation * Shade(lightDirection, uSpotLights[i].ColorCosInner.rgb, surface);
        }
    }
    return color;
}
)";

    inline constexpr const char* PHONG_FRAGMENT_MATERIAL = R"(
struct Material
{
    vec4 Ambient;
    vec4 Diffuse;
    vec4 Specular;
    vec4 Emissive;
    float Shininess;
    float AlphaCutoff;
    bool DoubleSided;
    bool UseVertexColor;
    bool HasDiffuseTexture;
    bool HasSpecularTexture;
    bool HasEmissiveTexture;
    bool HasNormalTexture;
    float NormalScale;
    sampler2D DiffuseTexture;
    sampler2D SpecularTexture;
    sampler2D EmissiveTexture;
    sampler2D NormalTexture;
};

uniform Material uMaterial;

struct Surface
{
    vec3 Normal;
    vec3 ViewDirection;
    vec3 BaseColor;
    vec3 SpecularColor;
};

vec3 Shade(vec3 lightDirection, vec3 radiance, Surface surface)
{
    float diffuseFactor = max(dot(surface.Normal, lightDirection), 0.0);
    float specularFactor = 0.0;
    if (diffuseFactor > 0.0)
    {
        vec3 reflectDirection = reflect(-lightDirection, surface.Normal);
        specularFactor = pow(max(dot(surface.ViewDirection, reflectDirection), 0.0), max(uMaterial.Shininess, 1.0));
    }
    return radiance * (diffuseFactor * surface.BaseColor + specularFactor * surface.SpecularColor);
}

// From the sum of the lights to the displayed color. This shader lights gamma encoded colors, while exposure and tone
// mapping work on linear light: decoded, mapped, encoded again. By default the color stays as it is (cut at 1).
vec3 ToDisplay(vec3 color)
{
    if (uToneMapping == 0 && uExposure == 1.0)
    {
        return color;
    }
    vec3 light = pow(max(color, vec3(0.0)), vec3(2.2)) * uExposure;
    if (uToneMapping == 1)
    {
        light = light / (1.0 + light);
    }
    return pow(light, vec3(1.0 / 2.2));
}
)";

    inline constexpr const char* PHONG_FRAGMENT_MAIN = R"(
void main()
{
    Normals normals = ReadNormals();
    vec4 baseColor = uMaterial.Diffuse;
    if (uMaterial.UseVertexColor)
    {
        baseColor *= vColor;
    }
    if (uMaterial.HasDiffuseTexture)
    {
        baseColor *= texture(uMaterial.DiffuseTexture, vTextureCoordinate);
    }

    vec3 emissive = uMaterial.Emissive.rgb;
    if (uMaterial.HasEmissiveTexture)
    {
        emissive *= texture(uMaterial.EmissiveTexture, vTextureCoordinate).rgb;
    }

    float alpha = AlphaTest(baseColor.a, uMaterial.AlphaCutoff);

    // No normals: unlit
    if (dot(vNormal, vNormal) < 1e-8)
    {
        FragColor = vec4(baseColor.rgb + emissive, alpha);
        return;
    }

    vec3 specularColor = uMaterial.Specular.rgb;
    if (uMaterial.HasSpecularTexture)
    {
        specularColor *= texture(uMaterial.SpecularTexture, vTextureCoordinate).rgb;
    }

    Surface surface = Surface(normals.Shading, ViewDirection(vFragPosition), baseColor.rgb, specularColor);
    vec3 color = uAmbient.rgb * uMaterial.Ambient.rgb * baseColor.rgb;
    color += ShadeLights(surface, normals.Mesh);
    color += emissive;
    FragColor = vec4(ToDisplay(color), alpha);
}
)";

    // Metallic-roughness material of glTF 2.0 (specification, appendix B), lit in linear light. The numbers of the formulas
    // are those of Real-Time Rendering, 4th edition. The whole BRDF is multiplied by pi, as Phong's is: a light of 1 lx
    // facing a white surface shows it as white, not as 1 / pi.
    inline constexpr const char* PBR_FRAGMENT_MATERIAL = R"(
struct Material
{
    vec4 BaseColor;
    vec3 Emissive;
    float Metallic;
    float Roughness;
    float AlphaCutoff;
    float NormalScale;
    float OcclusionStrength;
    bool DoubleSided;
    bool UseVertexColor;
    bool Unlit;
    bool HasBaseColorTexture;
    bool HasMetallicRoughnessTexture;
    bool HasNormalTexture;
    bool HasOcclusionTexture;
    bool HasEmissiveTexture;
    sampler2D BaseColorTexture;
    sampler2D MetallicRoughnessTexture;
    sampler2D NormalTexture;
    sampler2D OcclusionTexture;
    sampler2D EmissiveTexture;
};

uniform Material uMaterial;

struct Surface
{
    vec3 Normal;
    vec3 ViewDirection;
    vec3 BaseColor;
    float Metallic;
    float Roughness;
};

// What a dielectric with a refractive index of 1.5 reflects when seen straight on (9.17)
const float DIELECTRIC_F0 = 0.04;
// Smoother than this, the highlight of a light without a size is too small to see, and the squares of its alpha get too
// small for the floats
const float MIN_ROUGHNESS = 0.045;

vec3 Shade(vec3 lightDirection, vec3 radiance, Surface surface)
{
    float cosLight = dot(surface.Normal, lightDirection);
    if (cosLight <= 0.0)
    {
        return vec3(0.0);
    }
    // At the edges of a smooth mesh, or with a normal map, the normal may point away from the camera
    float cosView = max(dot(surface.Normal, surface.ViewDirection), 1e-4);
    vec3 halfVector = lightDirection + surface.ViewDirection;
    halfVector /= max(length(halfVector), 1e-4);
    float cosHalf = clamp(dot(surface.Normal, halfVector), 0.0, 1.0);
    float cosViewHalf = clamp(dot(surface.ViewDirection, halfVector), 0.0, 1.0);

    float alpha = surface.Roughness * surface.Roughness;
    float alpha2 = alpha * alpha;
    // GGX distribution of the microfacets' normals (9.41), times pi
    float spread = cosHalf * cosHalf * (alpha2 - 1.0) + 1.0;
    float distribution = alpha2 / (spread * spread);
    // Smith height-correlated masking and shadowing, divided by 4 (n.l) (n.v) (9.43)
    float visibility = 0.5 / (cosLight * sqrt(alpha2 + cosView * cosView * (1.0 - alpha2)) + cosView * sqrt(alpha2 + cosLight * cosLight * (1.0 - alpha2)));
    float specular = distribution * visibility;

    // Fresnel reflectance: F0 + (1 - F0) * grazing (Schlick, 9.16)
    float grazing = pow(1.0 - cosViewHalf, 5.0);
    vec3 dielectric = mix(surface.BaseColor, vec3(specular), mix(DIELECTRIC_F0, 1.0, grazing));
    vec3 metal = specular * mix(surface.BaseColor, vec3(1.0), grazing);
    return radiance * cosLight * mix(dielectric, metal, surface.Metallic);
}

// The ambient, a light of the same color from every direction: a white surface reflects all of it. The mirror image a
// surface shows of it is that color too, times the Fresnel reflectance; the rougher the surface, the less it grows at
// the edges (9.18, with F90 = 1 - roughness, never below F0).
vec3 ShadeAmbient(vec3 light, Surface surface)
{
    float grazing = pow(1.0 - clamp(dot(surface.Normal, surface.ViewDirection), 0.0, 1.0), 5.0);
    float smoothness = 1.0 - surface.Roughness;
    float dielectricReflectance = mix(DIELECTRIC_F0, max(smoothness, DIELECTRIC_F0), grazing);
    vec3 dielectric = mix(surface.BaseColor, vec3(1.0), dielectricReflectance);
    vec3 metal = mix(surface.BaseColor, max(vec3(smoothness), surface.BaseColor), grazing);
    return light * mix(dielectric, metal, surface.Metallic);
}

// Image-based lighting from the scene's skybox (Real-Time Rendering 4, 10.5.2 and 10.6.1), in place of the ambient
uniform bool uEnvironment = false;
uniform float uEnvironmentIntensity = 1.0;
uniform vec3 uIrradiance[9]; // Spherical harmonics of the irradiance / pi (IrradianceSH.hpp)
uniform samplerCube uPrefilteredMap;
uniform float uPrefilteredMaxLevel = 0.0;
uniform sampler2D uBrdfLut; // Scale (r) and bias (g) of F0 at (cos of the view angle, roughness)

// Cubemaps are left-handed, the world right-handed: they are read at the mirrored direction (GetCubeMapDirection)
vec3 ShadeEnvironment(Surface surface)
{
    vec3 n = vec3(surface.Normal.xy, -surface.Normal.z);
    vec3 irradiance = uIrradiance[0] + uIrradiance[1] * n.y + uIrradiance[2] * n.z + uIrradiance[3] * n.x +
        uIrradiance[4] * (n.x * n.y) + uIrradiance[5] * (n.y * n.z) + uIrradiance[6] * (3.0 * n.z * n.z - 1.0) +
        uIrradiance[7] * (n.x * n.z) + uIrradiance[8] * (n.x * n.x - n.y * n.y);
    irradiance = max(irradiance, vec3(0.0));

    // The split sum: the light of the lobe around the reflection, times the BRDF integrated over it
    vec3 reflected = reflect(-surface.ViewDirection, surface.Normal);
    vec3 prefiltered = textureLod(uPrefilteredMap, vec3(reflected.xy, -reflected.z),
        surface.Roughness * uPrefilteredMaxLevel).rgb;
    float cosView = clamp(dot(surface.Normal, surface.ViewDirection), 0.0, 1.0);
    vec2 brdf = texture(uBrdfLut, vec2(cosView, surface.Roughness)).rg;

    float reflectance = DIELECTRIC_F0 * brdf.x + brdf.y;
    vec3 dielectric = surface.BaseColor * irradiance * (1.0 - reflectance) + prefiltered * reflectance;
    vec3 metal = prefiltered * (surface.BaseColor * brdf.x + brdf.y);
    return mix(dielectric, metal, surface.Metallic) * uEnvironmentIntensity;
}

// Linear light to the gamma encoded color the framebuffer holds, and back.
vec3 Encode(vec3 light)
{
    return pow(max(light, vec3(0.0)), vec3(1.0 / 2.2));
}

vec3 Decode(vec3 color)
{
    return pow(max(color, vec3(0.0)), vec3(2.2));
}

// From the sum of the lights to the displayed color.
vec3 ToDisplay(vec3 light)
{
    light *= uExposure;
    if (uToneMapping == 1)
    {
        light = light / (1.0 + light);
    }
    return Encode(light);
}
)";

    inline constexpr const char* PBR_FRAGMENT_MAIN = R"(
void main()
{
    // Every texture is read before the discard: derivatives are undefined after it
    Normals normals = ReadNormals();
    vec4 baseColor = uMaterial.BaseColor;
    if (uMaterial.UseVertexColor)
    {
        baseColor *= vColor;
    }
    if (uMaterial.HasBaseColorTexture)
    {
        baseColor *= texture(uMaterial.BaseColorTexture, vTextureCoordinate);
    }
    float metallic = uMaterial.Metallic;
    float roughness = uMaterial.Roughness;
    if (uMaterial.HasMetallicRoughnessTexture)
    {
        vec4 stored = texture(uMaterial.MetallicRoughnessTexture, vTextureCoordinate);
        roughness *= stored.g;
        metallic *= stored.b;
    }
    float occlusion = 1.0;
    if (uMaterial.HasOcclusionTexture)
    {
        occlusion += uMaterial.OcclusionStrength * (texture(uMaterial.OcclusionTexture, vTextureCoordinate).r - 1.0);
    }
    vec3 emissive = uMaterial.Emissive;
    if (uMaterial.HasEmissiveTexture)
    {
        emissive *= texture(uMaterial.EmissiveTexture, vTextureCoordinate).rgb;
    }

    float alpha = AlphaTest(baseColor.a, uMaterial.AlphaCutoff);

    // A mesh without normals can't be lit either
    if (uMaterial.Unlit || dot(vNormal, vNormal) < 1e-8)
    {
        FragColor = vec4(Encode(baseColor.rgb), alpha);
        return;
    }

    Surface surface = Surface(normals.Shading, ViewDirection(vFragPosition), baseColor.rgb,
        clamp(metallic, 0.0, 1.0), clamp(roughness, MIN_ROUGHNESS, 1.0));
    // The sky when the scene has one, else its ambient, a displayed color unlike the lights
    vec3 indirect = uEnvironment ? ShadeEnvironment(surface) : ShadeAmbient(Decode(uAmbient.rgb), surface);
    vec3 light = occlusion * indirect;
    // The default light stands in for lights the scene lacks, and a sky that lights the surface is one
    if (!(uEnvironment && uAmbient.a > 0.5))
    {
        light += ShadeLights(surface, normals.Mesh);
    }
    light += emissive;
    FragColor = vec4(ToDisplay(light), alpha);
}
)";

    // Depth pass of a directional/spot shadow map (Shadow/ShadowRenderer): only the depth seen by the light.
    // Alpha test: a material with uAlphaCutoff > 0 (BaseLitMaterialData::ApplyShadowMaterial) doesn't cast a shadow
    // where its base color alpha (the lit shader's: Diffuse, vertex color, diffuse texture) is below the cutoff. The
    // same uniforms and test are in DEFAULT_POINT_SHADOW_DEPTH_FRAGMENT_SHADER.
    inline constexpr const char* DEFAULT_SHADOW_DEPTH_VERTEX_SHADER = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec2 aTextureCoordinate;
layout(location = 3) in vec4 aColor;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uLightSpace = mat4(1.0);
out vec2 vTextureCoordinate;
out vec4 vColor;
void main()
{
    vTextureCoordinate = aTextureCoordinate;
    vColor = aColor;
    gl_Position = uLightSpace * uModel * (SkinMatrix() * vec4(aPosition, 1.0));
}
)";

    inline constexpr const char* DEFAULT_SHADOW_DEPTH_FRAGMENT_SHADER = R"(#version 330 core
in vec2 vTextureCoordinate;
in vec4 vColor;
uniform float uAlphaCutoff = 0.0;
uniform float uBaseAlpha = 1.0;
uniform bool uAlphaUseVertexColor = false;
uniform bool uAlphaHasTexture = false;
uniform sampler2D uAlphaTexture;
void main()
{
    if (uAlphaCutoff > 0.0)
    {
        float alpha = uBaseAlpha;
        if (uAlphaUseVertexColor)
        {
            alpha *= vColor.a;
        }
        if (uAlphaHasTexture)
        {
            alpha *= texture(uAlphaTexture, vTextureCoordinate).a;
        }
        if (alpha < uAlphaCutoff)
        {
            discard;
        }
    }
}
)";

    // Depth pass of one face of a point light's shadow cubemap: stores the distance to the light divided by its range
    // (uFarPlane), which the lit shader compares the same way in every direction.
    inline constexpr const char* DEFAULT_POINT_SHADOW_DEPTH_VERTEX_SHADER = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec2 aTextureCoordinate;
layout(location = 3) in vec4 aColor;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uLightSpace = mat4(1.0);
out vec3 vWorldPosition;
out vec2 vTextureCoordinate;
out vec4 vColor;
void main()
{
    vec4 worldPosition = uModel * (SkinMatrix() * vec4(aPosition, 1.0));
    vWorldPosition = worldPosition.xyz;
    vTextureCoordinate = aTextureCoordinate;
    vColor = aColor;
    gl_Position = uLightSpace * worldPosition;
}
)";

    inline constexpr const char* DEFAULT_POINT_SHADOW_DEPTH_FRAGMENT_SHADER = R"(#version 330 core
in vec3 vWorldPosition;
in vec2 vTextureCoordinate;
in vec4 vColor;
uniform vec3 uLightPosition;
uniform float uFarPlane = 1.0;
uniform float uAlphaCutoff = 0.0;
uniform float uBaseAlpha = 1.0;
uniform bool uAlphaUseVertexColor = false;
uniform bool uAlphaHasTexture = false;
uniform sampler2D uAlphaTexture;
void main()
{
    if (uAlphaCutoff > 0.0)
    {
        float alpha = uBaseAlpha;
        if (uAlphaUseVertexColor)
        {
            alpha *= vColor.a;
        }
        if (uAlphaHasTexture)
        {
            alpha *= texture(uAlphaTexture, vTextureCoordinate).a;
        }
        if (alpha < uAlphaCutoff)
        {
            discard;
        }
    }
    gl_FragDepth = length(vWorldPosition - uLightPosition) / uFarPlane;
}
)";

    // Shader of the scene's skybox (SkyboxComponent): a unit cube around the camera, its position as the cubemap
    // direction. The view's translation is dropped so the sky never moves with the camera, and z = w puts it on the
    // far plane (never clipped by the near plane).
    inline constexpr const char* DEFAULT_SKYBOX_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);
out vec3 vDirection;
void main()
{
    vDirection = aPosition;
    vec4 position = uProjection * mat4(mat3(uView)) * vec4(aPosition, 1.0);
    gl_Position = position.xyww;
}
)";

    inline constexpr const char* DEFAULT_SKYBOX_FRAGMENT_SHADER = R"(#version 330 core
in vec3 vDirection;
uniform samplerCube uSkybox;
uniform bool uSkyboxLinear = false; // An HDR sky: linear light, displayed like the lit surfaces
uniform float uExposure = 1.0;
uniform int uToneMapping = 0;
out vec4 FragColor;
void main()
{
    // Cubemap images are left-handed, the world right-handed: sample at the mirror through the XY plane
    // (GetCubeMapDirection in Resource/CubeMapLayout/CubeMapImageTypes.hpp)
    vec3 color = texture(uSkybox, vec3(vDirection.xy, -vDirection.z)).rgb;
    if (uSkyboxLinear)
    {
        color *= uExposure;
        if (uToneMapping == 1)
        {
            color = color / (1.0 + color);
        }
        color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    }
    FragColor = vec4(color, 1.0);
}
)";

    // The GGX prefiltering of an environment (OpenglCubeMap::CreatePrefiltered): a triangle covering one face of one mip
    // level of the destination cubemap.
    inline constexpr const char* DEFAULT_ENVIRONMENT_FILTER_VERTEX_SHADER = R"(#version 410 core
out vec2 vPosition; // -1..1 over the face
void main()
{
    vPosition = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(vPosition, 0.0, 1.0);
}
)";

    // Real-Time Rendering 4, 10.5.1: the light of the lobe around a direction, taken as normal and view direction, with
    // GGX importance sampling (Karis, "Real Shading in Unreal Engine 4", 2013). Each sample reads the mip level of the
    // source whose texels cover the solid angle the sample stands for, against noise (Krivanek and Colbert).
    inline constexpr const char* DEFAULT_ENVIRONMENT_FILTER_FRAGMENT_SHADER = R"(#version 410 core
in vec2 vPosition;
uniform samplerCube uSource;
uniform bool uSourceLinear = true;
uniform float uSourceSize = 128.0; // Width of a face of mip level 0, in texels
uniform int uFace = 0;
uniform float uRoughness = 0.0;
uniform float uMirrorLevel = 0.0;  // Level of the source for roughness 0
uniform int uSampleCount = 512;
out vec4 FragColor;

const float PI = 3.14159265359;

// The direction through the point (u, v) of the face, v growing with the rows of the texture
vec3 FaceDirection(float u, float v)
{
    if (uFace == 0) return vec3(1.0, -v, -u);
    if (uFace == 1) return vec3(-1.0, -v, u);
    if (uFace == 2) return vec3(u, 1.0, v);
    if (uFace == 3) return vec3(u, -1.0, -v);
    if (uFace == 4) return vec3(u, -v, 1.0);
    return vec3(-u, -v, -1.0);
}

float RadicalInverse(uint bits)
{
    return float(bitfieldReverse(bits)) * 2.3283064365386963e-10;
}

// Linear light. An ordinary image holds displayed colors.
vec3 ReadSource(vec3 direction, float level)
{
    vec3 color = textureLod(uSource, direction, level).rgb;
    return uSourceLinear ? color : pow(max(color, vec3(0.0)), vec3(2.2));
}

void main()
{
    vec3 normal = normalize(FaceDirection(vPosition.x, vPosition.y));
    if (uRoughness <= 0.0)
    {
        FragColor = vec4(ReadSource(normal, uMirrorLevel), 1.0);
        return;
    }

    vec3 up = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, normal));
    vec3 bitangent = cross(normal, tangent);
    float alpha = uRoughness * uRoughness;
    float alpha2 = alpha * alpha;
    float texelAngle = 4.0 * PI / (6.0 * uSourceSize * uSourceSize);

    vec3 sum = vec3(0.0);
    float weight = 0.0;
    for (int i = 0; i < uSampleCount; ++i)
    {
        float phi = 2.0 * PI * (float(i) + 0.5) / float(uSampleCount);
        float v = RadicalInverse(uint(i));
        float cosHalf = sqrt((1.0 - v) / (1.0 + (alpha2 - 1.0) * v));
        float sinHalf = sqrt(max(0.0, 1.0 - cosHalf * cosHalf));
        vec3 halfVector = sinHalf * cos(phi) * tangent + sinHalf * sin(phi) * bitangent + cosHalf * normal;
        vec3 light = 2.0 * cosHalf * halfVector - normal;
        float cosLight = dot(normal, light);
        if (cosLight <= 0.0)
        {
            continue;
        }
        float spread = cosHalf * cosHalf * (alpha2 - 1.0) + 1.0;
        float density = alpha2 / (PI * spread * spread) * 0.25; // Of the light directions: D / 4 when n = v
        float level = 0.5 * log2(1.0 / (float(uSampleCount) * density * texelAngle));
        sum += ReadSource(light, max(level, uMirrorLevel)) * cosLight;
        weight += cosLight;
    }
    FragColor = vec4(sum / max(weight, 1e-4), 1.0);
}
)";
}
