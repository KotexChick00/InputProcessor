#pragma once
#include <pch.h>
#include <Systems/Renderer/Material/BaseLitMaterialData.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    // Material of the renderer's default Phong shader (uniform names in PhongShaderUniforms.hpp and
    // LitShaderUniforms.hpp).
    // Base color = Diffuse, times DiffuseTexture when set, times the vertex color when UseVertexColor.
    // A mesh without normals is drawn unlit with its base color.
    // Emissive, times EmissiveTexture when set, is added to either, whatever the lights are.
    // A pixel whose base color alpha is below AlphaCutoff is discarded (alpha test, no blending needed).
    struct CORE_API PhongMaterialData : public BaseLitMaterialData
    {
        ColorRGBA Ambient = ColorRGBA(1.f, 1.f, 1.f); // Scales the light's ambient, times the base color
        ColorRGBA Diffuse = ColorRGBA(1.f, 1.f, 1.f); // Its alpha is the output alpha
        ColorRGBA Specular = ColorRGBA(.5f, .5f, .5f);
        float Shininess = 32.f;
        // Gamma encoded, like the other colors. A component may be above 1. Its alpha isn't used.
        ColorRGBA Emissive = ColorRGBA(0.f, 0.f, 0.f);
        ITexture* DiffuseTexture = nullptr;  // Borrowed, owned by the resource manager
        ITexture* SpecularTexture = nullptr; // Borrowed, owned by the resource manager
        ITexture* EmissiveTexture = nullptr; // Borrowed, Linear, scales Emissive

        Unique<IMaterialData> Clone() const override;
        bool IsSameAs(const IMaterialData& other) const override;
        bool operator==(const PhongMaterialData&) const = default;

    protected:
        void ApplyOwnMaterial(IShader& shader) const override;
        float GetBaseAlpha() const override { return Diffuse.Alpha; }
        ITexture* GetBaseTexture() const override { return DiffuseTexture; }
    };
}
