#pragma once
#include <pch.h>
#include <Systems/Renderer/Material/IMaterialData.hpp>

namespace CoreEngine
{
    class ITexture;

    // What the materials of the built-in lit shaders (PhongMaterialData, PbrMaterialData) have in common: the alpha
    // test, the back faces, the vertex colors and the normal map, which both shaders read from the same uniforms
    // (LitShaderUniforms.hpp).
    struct CORE_API BaseLitMaterialData : public IMaterialData
    {
        float AlphaCutoff = 0.f; // 0 = no alpha test; > 0 discards the pixels with alpha < AlphaCutoff
        bool DoubleSided =
            false; // The back of a face is lit with its normal turned around (it doesn't turn culling off)
        bool UseVertexColor = false; // Only for meshes with colors (a missing color attribute reads black)
        // Linear. Normal map in tangent space (+X along U, +Y along V, as glTF and OpenGL tools write it): it bends the
        // normals that light the mesh, not its shape. Needs the mesh's Tangents, ignored without them. Borrowed, owned
        // by the resource manager.
        ITexture* NormalTexture = nullptr;
        float NormalScale = 1.f; // Strength of the normal map: scales its X and Y

        void ApplyMaterial(IShader* shader) const final;
        bool HasAlphaTest() const final { return AlphaCutoff > 0.f; }
        // The shadow depth shaders discard the pixels the lit shader discards (alpha below AlphaCutoff), so a MASK
        // object casts the shadow of its opaque part. A material without AlphaCutoff casts a full shadow.
        void ApplyShadowMaterial(IShader* shader) const final;

        // Only the fields above: IsSameAs compares two materials whose kind isn't known.
        bool operator==(const BaseLitMaterialData& other) const;

    protected:
        // Sets the uniforms only this kind of material has.
        virtual void ApplyOwnMaterial(IShader& shader) const = 0;
        // The alpha of the base color and the texture that scales it (null: none): what the alpha test reads.
        virtual float GetBaseAlpha() const = 0;
        virtual ITexture* GetBaseTexture() const = 0;

        // Sets a texture and whether there is one: the shader doesn't read the sampler otherwise.
        static void SetOptionalTexture(
            IShader& shader, const char* hasTextureName, const char* textureName, ITexture* texture
        );
    };
}
