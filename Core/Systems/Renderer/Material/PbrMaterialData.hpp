#pragma once
#include <pch.h>
#include <Systems/Renderer/Material/BaseLitMaterialData.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    // Material of the renderer's default PBR shader (uniform names in PbrShaderUniforms.hpp and LitShaderUniforms.hpp):
    // the metallic-roughness model of glTF 2.0, whose defaults it has. Unlike a PhongMaterialData, it is lit in linear
    // light and only the result is gamma encoded, so its colors are linear and its color textures are created with
    // TextureColorSpace::Srgb, the others with TextureColorSpace::Linear.
    // Base color = BaseColor, times BaseColorTexture when set, times the vertex color (linear too) when UseVertexColor.
    // A mesh without normals is drawn unlit with its base color.
    // A pixel whose base color alpha is below AlphaCutoff is discarded (alpha test, no blending needed).
    // The textures are borrowed, owned by the resource manager.
    struct CORE_API PbrMaterialData : public BaseLitMaterialData
    {
        // What a dielectric scatters, or a metal mirrors. Its alpha is the output alpha.
        ColorRGBA BaseColor = ColorRGBA(1.f, 1.f, 1.f);
        ITexture* BaseColorTexture = nullptr; // Srgb
        float Metallic = 1.f;                 // 0 dielectric (plastic, wood, stone) .. 1 metal
        float Roughness = 1.f;                // 0 mirror .. 1 matte
        // Linear: green scales Roughness, blue scales Metallic.
        ITexture* MetallicRoughnessTexture = nullptr;
        // Added to the light the surface reflects, times EmissiveStrength. Its alpha isn't used.
        ColorRGBA Emissive = ColorRGBA(0.f, 0.f, 0.f);
        // No unit. Above 1 the color gets brighter than a screen shows without tone mapping.
        float EmissiveStrength = 1.f;
        ITexture* EmissiveTexture = nullptr; // Srgb, scales Emissive
        // Linear: red is how much of the ambient arrives. The lights aren't affected.
        ITexture* OcclusionTexture = nullptr;
        float OcclusionStrength = 1.f; // 0 = no occlusion .. 1 = as the texture says
        // The base color is shown as it is: no light, shadow, emissive, exposure or tone mapping changes it.
        bool Unlit = false;

        DefaultShaderType GetDefaultShaderType() const override { return DefaultShaderType::Pbr; }
        Unique<IMaterialData> Clone() const override;
        bool IsSameAs(const IMaterialData& other) const override;
        bool operator==(const PbrMaterialData&) const = default;

    protected:
        void ApplyOwnMaterial(IShader& shader) const override;
        float GetBaseAlpha() const override { return BaseColor.Alpha; }
        ITexture* GetBaseTexture() const override { return BaseColorTexture; }
    };
}
