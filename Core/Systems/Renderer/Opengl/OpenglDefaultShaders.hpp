#pragma once

namespace CoreEngine
{
    // Shader of the meshes without a MeshMaterialComponent: vertex color (attribute 3, RGBA), transformed by
    // the pipeline matrices (ShaderUniforms.hpp, identity until set).
    inline constexpr const char* DEFAULT_VERTEX_COLOR_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 aColor;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);
out vec4 vColor;
void main()
{
    vColor = aColor;
    gl_Position = uProjection * uView * uModel * vec4(aPosition, 1.0);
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

    // Shader of the meshes whose MeshMaterialComponent has no shader: Phong shading with the scene ambient and
    // every light of the LightBlock (LightData.hpp, filled by the LightManager); uniform names in
    // ShaderUniforms.hpp and Material/PhongShaderUniforms.hpp, material set by PhongMaterialData.
    // Attribute locations match MeshData: 0 position, 1 normal, 2 texture coordinate, 3 color, 4 tangent.
    // The pipeline uniforms default to identity matrices; the renderer sets Model/NormalMatrix from the
    // TransformComponent and View/Projection from the main camera.
    inline constexpr const char* DEFAULT_PHONG_VERTEX_SHADER = R"(#version 410 core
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
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    vFragPosition = worldPosition.xyz;
    vNormal = uNormalMatrix * aNormal; // Zero when the mesh has no normals
    // Zero when the mesh has no tangents. The bitangent is built in the mesh's space, then transformed like the normal
    // (the normal map bends the mesh's own surface): a mirrored model matrix keeps it on the right side.
    vTangent = uNormalMatrix * aTangent.xyz;
    vBitangent = uNormalMatrix * (cross(aNormal, aTangent.xyz) * aTangent.w);
    vTextureCoordinate = aTextureCoordinate;
    vColor = aColor;
    gl_Position = uProjection * uView * worldPosition;
}
)";

    inline constexpr const char* DEFAULT_PHONG_FRAGMENT_SHADER = R"(#version 410 core
struct Material
{
    vec4 Ambient;
    vec4 Diffuse;
    vec4 Specular;
    float Shininess;
    float AlphaCutoff;
    bool DoubleSided;
    bool UseVertexColor;
    bool HasDiffuseTexture;
    bool HasSpecularTexture;
    bool HasNormalTexture;
    float NormalScale;
    sampler2D DiffuseTexture;
    sampler2D SpecularTexture;
    sampler2D NormalTexture;
};

uniform Material uMaterial;

uniform vec3 uViewPosition = vec3(0.0, 0.0, 1.0);
uniform float uExposure = 1.0; // Factor, from the camera's EV
uniform int uToneMapping = 0;  // ToneMappingSpec: 0 none, 1 Reinhard

// Lights (LightData.hpp, std140): colors are premultiplied by the intensity.
// The array sizes must match MAX_DIRECTIONAL_LIGHTS, MAX_POINT_LIGHTS, MAX_SPOT_LIGHTS and MAX_SHADOW_MAPS.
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
    DirectionalLight uDirectionalLights[4];
    PointLight uPointLights[16];
    SpotLight uSpotLights[8];
    mat4 uShadowMatrices[12];
    vec4 uShadowTiles[12];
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

// 0 lit .. 1 in shadow, for a light with a tile of the atlas (shadow: its LightData Shadow), looked up at position.
// currentDepth: the position's depth as the tile stores it, or < 0 for the light's projected depth (directional,
// orthographic).
float AtlasShadowFactor(vec4 shadow, vec3 position, float currentDepth, float bias)
{
    int slot = int(shadow.x);
    vec4 lightSpace = uShadowMatrices[slot] * vec4(position, 1.0);
    vec3 projected = lightSpace.xyz / lightSpace.w * 0.5 + 0.5;
    // Outside the light's map (or beyond its far plane): lit
    if (projected.z > 1.0 || any(lessThan(projected.xy, vec2(0.0))) || any(greaterThan(projected.xy, vec2(1.0))))
    {
        return 0.0;
    }
    float depth = currentDepth >= 0.0 ? currentDepth : projected.z;
    return SampleShadow(projected.xy, depth, bias, uShadowTiles[slot]);
}

// Directional: its orthographic projection changes uv and depth linearly in world space, by the lengths of the
// matrix's rows (x for uv, z for depth; clip space is twice the [0, 1] range). Its bias is in meters.
float ShadowFactor(vec4 shadow, vec3 normal, vec3 lightDirection)
{
    int slot = int(shadow.x);
    mat4 lightSpace = uShadowMatrices[slot];
    float uvPerMeter = 0.5 * length(vec3(lightSpace[0][0], lightSpace[1][0], lightSpace[2][0]));
    float depthPerMeter = 0.5 * length(vec3(lightSpace[0][2], lightSpace[1][2], lightSpace[2][2]));
    float tileTexels = uShadowTiles[slot].z / uShadowTexelSize.x;
    float footprint = (uShadowFilterTexels + 1.0) / (tileTexels * max(uvPerMeter, 1e-6));

    vec3 position = NormalOffsetPosition(footprint, normal, lightDirection);
    return AtlasShadowFactor(shadow, position, -1.0, shadow.y * depthPerMeter);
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
    float currentDepth = length(position - lightPosition) / max(range, 1e-4);
    return AtlasShadowFactor(shadow, position, currentDepth, currentDepth * shadow.y);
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

// Diffuse + specular of one light: lightDirection points from the fragment to the light.
vec3 Shade(vec3 lightDirection, vec3 radiance, vec3 normal, vec3 viewDirection, vec3 baseColor, vec3 specularColor)
{
    float diffuseFactor = max(dot(normal, lightDirection), 0.0);
    float specularFactor = 0.0;
    if (diffuseFactor > 0.0)
    {
        vec3 reflectDirection = reflect(-lightDirection, normal);
        specularFactor = pow(max(dot(viewDirection, reflectDirection), 0.0), max(uMaterial.Shininess, 1.0));
    }
    return radiance * (diffuseFactor * baseColor + specularFactor * specularColor);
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

void main()
{
    // Points to the side of the face the camera sees, whatever the winding or a mirrored model matrix. Taken before
    // the discard: derivatives (texture() uses them too) are undefined after it.
    vec3 seenSide = cross(dFdx(vFragPosition), dFdy(vFragPosition));
    vec3 mappedNormal = vec3(0.0, 0.0, 1.0); // Tangent space
    if (uMaterial.HasNormalTexture)
    {
        mappedNormal = texture(uMaterial.NormalTexture, vTextureCoordinate).xyz * 2.0 - 1.0;
        mappedNormal.xy *= uMaterial.NormalScale;
    }

    vec4 baseColor = uMaterial.Diffuse;
    if (uMaterial.UseVertexColor)
    {
        baseColor *= vColor;
    }
    if (uMaterial.HasDiffuseTexture)
    {
        baseColor *= texture(uMaterial.DiffuseTexture, vTextureCoordinate);
    }

    // Alpha test: 0 (the default) never discards
    if (baseColor.a < uMaterial.AlphaCutoff)
    {
        discard;
    }

    // No normals: unlit
    if (dot(vNormal, vNormal) < 1e-8)
    {
        FragColor = baseColor;
        return;
    }

    vec3 specularColor = uMaterial.Specular.rgb;
    if (uMaterial.HasSpecularTexture)
    {
        specularColor *= texture(uMaterial.SpecularTexture, vTextureCoordinate).rgb;
    }

    // surfaceNormal: of the mesh itself. normal: what lights it, bent by the normal map (not without tangents). The
    // vectors are used as interpolated, not normalized one by one: MikkTSpace bakes the normal maps for that.
    vec3 surfaceNormal = normalize(vNormal);
    vec3 normal = surfaceNormal;
    if (uMaterial.HasNormalTexture && dot(vTangent, vTangent) > 0.0)
    {
        normal = normalize(mat3(vTangent, vBitangent, vNormal) * mappedNormal);
    }
    if (uMaterial.DoubleSided && dot(surfaceNormal, seenSide) < 0.0)
    {
        // The back of a double-sided face, its bumps seen from behind
        surfaceNormal = -surfaceNormal;
        normal = -normal;
    }
    vec3 viewDirection = normalize(uViewPosition - vFragPosition);
    vec3 color = uAmbient.rgb * uMaterial.Ambient.rgb * baseColor.rgb;

    for (int i = 0; i < min(uLightCounts.x, 4); ++i)
    {
        vec3 lightDirection = normalize(-uDirectionalLights[i].Direction.xyz);
        float lit = uDirectionalLights[i].Shadow.x >= 0.0 ? 1.0 - ShadowFactor(uDirectionalLights[i].Shadow, surfaceNormal, lightDirection) : 1.0;
        color += lit * Shade(lightDirection, uDirectionalLights[i].Color.rgb, normal, viewDirection, baseColor.rgb, specularColor);
    }

    for (int i = 0; i < min(uLightCounts.y, 16); ++i)
    {
        vec3 toLight = uPointLights[i].PositionRange.xyz - vFragPosition;
        float lightDistance = length(toLight);
        float attenuation = Attenuation(lightDistance, uPointLights[i].PositionRange.w);
        if (attenuation > 0.0)
        {
            vec3 lightDirection = toLight / max(lightDistance, 1e-4);
            if (uPointLights[i].Shadow.x >= 0.0)
            {
                attenuation *= 1.0 - PointShadowFactor(uPointLights[i].Shadow, uPointLights[i].PositionRange.xyz, uPointLights[i].PositionRange.w, surfaceNormal, lightDirection);
            }
            color += attenuation * Shade(lightDirection, uPointLights[i].Color.rgb, normal, viewDirection, baseColor.rgb, specularColor);
        }
    }

    for (int i = 0; i < min(uLightCounts.z, 8); ++i)
    {
        vec3 toLight = uSpotLights[i].PositionRange.xyz - vFragPosition;
        float lightDistance = length(toLight);
        vec3 lightDirection = toLight / max(lightDistance, 1e-4);
        float theta = dot(-lightDirection, uSpotLights[i].DirectionCosOuter.xyz);
        float cone = ConeAttenuation(theta, uSpotLights[i].ColorCosInner.w, uSpotLights[i].DirectionCosOuter.w);
        float attenuation = cone * Attenuation(lightDistance, uSpotLights[i].PositionRange.w);
        if (attenuation > 0.0 && uSpotLights[i].Shadow.x >= 0.0)
        {
            attenuation *= 1.0 - SpotShadowFactor(uSpotLights[i].Shadow, uSpotLights[i].PositionRange.xyz, uSpotLights[i].PositionRange.w, uSpotLights[i].DirectionCosOuter.w, surfaceNormal, lightDirection);
        }
        if (attenuation > 0.0)
        {
            color += attenuation * Shade(lightDirection, uSpotLights[i].ColorCosInner.rgb, normal, viewDirection, baseColor.rgb, specularColor);
        }
    }

    FragColor = vec4(ToDisplay(color), baseColor.a);
}
)";

    // Depth pass of a directional/spot shadow map (Shadow/ShadowRenderer): only the depth seen by the light.
    // Alpha test: a material with uAlphaCutoff > 0 (PhongMaterialData::ApplyShadowMaterial) doesn't cast a shadow where
    // its base color alpha (the lit shader's: Diffuse, vertex color, diffuse texture) is below the cutoff. The same
    // uniforms and test are in DEFAULT_POINT_SHADOW_DEPTH_FRAGMENT_SHADER.
    inline constexpr const char* DEFAULT_SHADOW_DEPTH_VERTEX_SHADER = R"(#version 330 core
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
    gl_Position = uLightSpace * uModel * vec4(aPosition, 1.0);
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
    inline constexpr const char* DEFAULT_POINT_SHADOW_DEPTH_VERTEX_SHADER = R"(#version 330 core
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
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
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
out vec4 FragColor;
void main()
{
    // Cubemap images are left-handed, the world right-handed: sample at the mirror through the XY plane
    // (GetCubeMapDirection in Resource/CubeMapLayout/CubeMapImageTypes.hpp)
    FragColor = vec4(texture(uSkybox, vec3(vDirection.xy, -vDirection.z)).rgb, 1.0);
}
)";
}
