#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PbrShaderUniforms.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>

namespace CoreEngine
{
    // Sets a texture and whether there is one: the shader doesn't read the sampler otherwise.
    static void SetOptionalTexture(
        IShader* shader, const char* hasTextureName, const char* textureName, ITexture* texture
    )
    {
        shader->SetUniform1i(hasTextureName, texture != nullptr ? 1 : 0);
        if (texture != nullptr)
        {
            shader->SetUniformTexture(textureName, texture);
        }
    }

    void PbrMaterialData::ApplyMaterial(IShader* shader) const
    {
        if (shader == nullptr)
        {
            return;
        }

        shader->SetUniform4f(
            PBR_UNIFORM_MATERIAL_BASE_COLOR, BaseColor.Red, BaseColor.Green, BaseColor.Blue, BaseColor.Alpha
        );
        shader->SetUniform3f(
            PBR_UNIFORM_MATERIAL_EMISSIVE,
            Emissive.Red * EmissiveStrength,
            Emissive.Green * EmissiveStrength,
            Emissive.Blue * EmissiveStrength
        );
        shader->SetUniform1f(PBR_UNIFORM_MATERIAL_METALLIC, Metallic);
        shader->SetUniform1f(PBR_UNIFORM_MATERIAL_ROUGHNESS, Roughness);
        shader->SetUniform1f(PBR_UNIFORM_MATERIAL_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1f(PBR_UNIFORM_MATERIAL_NORMAL_SCALE, NormalScale);
        shader->SetUniform1f(PBR_UNIFORM_MATERIAL_OCCLUSION_STRENGTH, OcclusionStrength);
        shader->SetUniform1i(PBR_UNIFORM_MATERIAL_DOUBLE_SIDED, DoubleSided ? 1 : 0);
        shader->SetUniform1i(PBR_UNIFORM_MATERIAL_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);
        shader->SetUniform1i(PBR_UNIFORM_MATERIAL_UNLIT, Unlit ? 1 : 0);

        SetOptionalTexture(
            shader,
            PBR_UNIFORM_MATERIAL_HAS_BASE_COLOR_TEXTURE,
            PBR_UNIFORM_MATERIAL_BASE_COLOR_TEXTURE,
            BaseColorTexture
        );
        SetOptionalTexture(
            shader,
            PBR_UNIFORM_MATERIAL_HAS_METALLIC_ROUGHNESS_TEXTURE,
            PBR_UNIFORM_MATERIAL_METALLIC_ROUGHNESS_TEXTURE,
            MetallicRoughnessTexture
        );
        SetOptionalTexture(
            shader, PBR_UNIFORM_MATERIAL_HAS_NORMAL_TEXTURE, PBR_UNIFORM_MATERIAL_NORMAL_TEXTURE, NormalTexture
        );
        SetOptionalTexture(
            shader, PBR_UNIFORM_MATERIAL_HAS_OCCLUSION_TEXTURE, PBR_UNIFORM_MATERIAL_OCCLUSION_TEXTURE, OcclusionTexture
        );
        SetOptionalTexture(
            shader, PBR_UNIFORM_MATERIAL_HAS_EMISSIVE_TEXTURE, PBR_UNIFORM_MATERIAL_EMISSIVE_TEXTURE, EmissiveTexture
        );
    }

    void PbrMaterialData::ApplyShadowMaterial(IShader* shader) const
    {
        if (shader == nullptr || AlphaCutoff <= 0.f)
        {
            return;
        }

        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_BASE_ALPHA, BaseColor.Alpha);
        shader->SetUniform1i(SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);
        SetOptionalTexture(
            shader, SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE, SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE, BaseColorTexture
        );
    }
}
