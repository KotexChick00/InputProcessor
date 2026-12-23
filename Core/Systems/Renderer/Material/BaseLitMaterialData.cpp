#include <Systems/Renderer/Material/BaseLitMaterialData.hpp>
#include <Systems/Renderer/Material/LitShaderUniforms.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>

namespace CoreEngine
{
    void BaseLitMaterialData::ApplyMaterial(IShader* shader) const
    {
        if (shader == nullptr)
        {
            return;
        }

        shader->SetUniform1f(LIT_UNIFORM_MATERIAL_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1i(LIT_UNIFORM_MATERIAL_DOUBLE_SIDED, DoubleSided ? 1 : 0);
        shader->SetUniform1i(LIT_UNIFORM_MATERIAL_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);
        shader->SetUniform1f(LIT_UNIFORM_MATERIAL_NORMAL_SCALE, NormalScale);
        SetOptionalTexture(
            *shader, LIT_UNIFORM_MATERIAL_HAS_NORMAL_TEXTURE, LIT_UNIFORM_MATERIAL_NORMAL_TEXTURE, NormalTexture
        );
        ApplyOwnMaterial(*shader);
    }

    void BaseLitMaterialData::ApplyShadowMaterial(IShader* shader) const
    {
        if (shader == nullptr || AlphaCutoff <= 0.f)
        {
            return;
        }

        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_BASE_ALPHA, GetBaseAlpha());
        shader->SetUniform1i(SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);
        SetOptionalTexture(
            *shader, SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE, SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE, GetBaseTexture()
        );
    }

    void BaseLitMaterialData::SetOptionalTexture(
        IShader& shader, const char* hasTextureName, const char* textureName, ITexture* texture
    )
    {
        shader.SetUniform1i(hasTextureName, texture != nullptr ? 1 : 0);
        if (texture != nullptr)
        {
            shader.SetUniformTexture(textureName, texture);
        }
    }

    bool BaseLitMaterialData::operator==(const BaseLitMaterialData& other) const
    {
        // Not "= default": that would need a == of IMaterialData, which would call any two materials equal. The binding
        // names every field, so one that is added doesn't compile until it is compared here.
        const auto& [alphaCutoff, doubleSided, useVertexColor, normalTexture, normalScale] = *this;
        return alphaCutoff == other.AlphaCutoff && doubleSided == other.DoubleSided &&
            useVertexColor == other.UseVertexColor && normalTexture == other.NormalTexture &&
            normalScale == other.NormalScale;
    }
}
