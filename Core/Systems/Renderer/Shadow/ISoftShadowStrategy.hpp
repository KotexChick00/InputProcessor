#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IShader.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>

namespace CoreEngine
{
    // How the shadow maps are filtered (strategy pattern). Filtering runs per pixel in the lit shader, so a strategy
    // gives the shader functions that do it, in the platform's shading language: the RendererSystem puts them in
    // place of SHADER_SAMPLE_SHADOW_MARKER / SHADER_SAMPLE_POINT_SHADOW_MARKER when it compiles the lit shaders (Phong and PBR).
    // Created by IRendererPlatform::CreateSoftShadowStrategy (SoftShadowSpec), or given to
    // RendererSystem::SetSoftShadowStrategy.
    class CORE_API ISoftShadowStrategy
    {
    public:
        virtual ~ISoftShadowStrategy() = default;

        // Defines `float SampleShadow(vec2 uv, float currentDepth, float bias, vec4 tile)`: 0 lit .. 1 in shadow, for
        // a directional/spot shadow map. uv is in the light's map [0, 1], currentDepth the fragment's depth there.
        // It can call the lit shaders' `float ShadowDepthAt(vec2 uv, vec4 tile)` (depth stored in the map at uv)
        // and use `uShadowTexelSize` (vec2, one texel of the atlas in uv).
        virtual const char* GetSampleShadowSource() const = 0;
        // Defines `float SamplePointShadow(samplerCubeArray maps, float cube, vec3 fragToLight, vec3 normal, float
        // currentDepth, float bias)`: 0 lit .. 1 in shadow, for a point light's cubemap (the one numbered cube). It stores
        // the distance to the light divided by its range, as currentDepth; fragToLight is the direction to sample (from
        // the light to the fragment) and normal the surface's: a function that samples around fragToLight has to
        // allow for the depth of the surface changing there, the shader only offsets the lookup by a texel.
        virtual const char* GetSamplePointShadowSource() const = 0;

        // Takes its runtime parameters from the settings (called every frame before the draws).
        virtual void Configure(const ShadowSettings&) { }
        // Sets the uniforms its functions declare on a shader that uses them, and the lit shaders'
        // `uShadowFilterTexels` (how many atlas texels SampleShadow reads around uv, 0 by default: one sample): the
        // normal offset of the atlas lookups grows with it.
        virtual void ApplyUniforms(IShader*) const { }
    };
}
