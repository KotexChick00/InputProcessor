#pragma once
#include <pch.h>
#include <Systems/Renderer/Material/IMaterialData.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    class ITexture;

    // Material of the renderer's default Phong shader (uniform names in PhongShaderUniforms.hpp).
    // Base color = Diffuse, times DiffuseTexture when set, times the vertex color when UseVertexColor.
    // A mesh without normals is drawn unlit with its base color.
    // A pixel whose base color alpha is below AlphaCutoff is discarded (alpha test, no blending needed).
    struct CORE_API PhongMaterialData : public IMaterialData
    {
        ColorRGBA Ambient = ColorRGBA(1.f, 1.f, 1.f); // Scales the light's ambient, times the base color
        ColorRGBA Diffuse = ColorRGBA(1.f, 1.f, 1.f); // Its alpha is the output alpha
        ColorRGBA Specular = ColorRGBA(.5f, .5f, .5f);
        float Shininess = 32.f;
        float AlphaCutoff = 0.f;             // 0 = no alpha test; > 0 discards the pixels with alpha < AlphaCutoff
        bool DoubleSided = false;            // The back of a face is lit with its normal turned around (it doesn't turn culling off)
        bool UseVertexColor = false;         // Only for meshes with colors (a missing color attribute reads black)
        ITexture* DiffuseTexture = nullptr;  // Borrowed, owned by the resource manager
        ITexture* SpecularTexture = nullptr; // Borrowed, owned by the resource manager
        // Normal map in tangent space (+X along U, +Y along V, as glTF and OpenGL tools write it): it bends the normals that
        // light the mesh, not its shape. Needs the mesh's Tangents, ignored without them. Borrowed, owned by the resource manager.
        ITexture* NormalTexture = nullptr;
        float NormalScale = 1.f; // Strength of the normal map: scales its X and Y

        void ApplyMaterial(IShader* shader) const override;
        // The shadow depth shaders discard the pixels the lit shader discards (alpha below AlphaCutoff), so a MASK
        // object casts the shadow of its opaque part. A material without AlphaCutoff casts a full shadow.
        void ApplyShadowMaterial(IShader* shader) const override;
    };
}
