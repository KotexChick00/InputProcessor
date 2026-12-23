#pragma once
#include <pch.h>
#include <Systems/Renderer/DefaultShaderType.hpp>
#include <Systems/Renderer/Resource/IShader.hpp>

namespace CoreEngine
{
    // Material parameters of a mesh, applied to the shader it is drawn with.
    // Each kind of material (PhongMaterialData, ...) sets the uniforms its own shader source declares,
    // so a MeshMaterialComponent pairs a shader with the MaterialData that matches it.
    class CORE_API IMaterialData
    {
    public:
        virtual ~IMaterialData() = default;

        // The built-in lit shader (Phong or Pbr) that declares the uniforms ApplyMaterial sets: what a MeshMaterialComponent
        // without a shader of its own is drawn with.
        virtual DefaultShaderType GetDefaultShaderType() const { return DefaultShaderType::Phong; }

        // Sets the material uniforms on a shader that is already in use (IShader::Use()).
        virtual void ApplyMaterial(IShader* shader) const = 0;

        // Whether the pixels below some alpha are cut out (with multisampling the renderer smooths that edge).
        virtual bool HasAlphaTest() const { return false; }

        // Sets the alpha test uniforms (SHADER_UNIFORM_SHADOW_ALPHA_* in ShaderUniforms.hpp) on a shadow depth shader
        // that is in use, so the mesh doesn't cast a shadow where the material is see-through. The ShadowRenderer has
        // reset the cutoff to 0 (no alpha test) before the call: the default does nothing, an opaque shadow caster.
        virtual void ApplyShadowMaterial(IShader* shader) const { (void)shader; }

        // A material of the same kind with the same fields. The textures are borrowed by both.
        virtual Unique<IMaterialData> Clone() const = 0;
        // Whether other is of the same kind and every field is equal.
        virtual bool IsSameAs(const IMaterialData& other) const = 0;
    };
}
