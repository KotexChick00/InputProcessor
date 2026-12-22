#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/Material/PhongShaderUniforms.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>

namespace CoreEngine
{
    static void SetColorUniform(IShader* shader, const char* name, const ColorRGBA& color)
    {
        shader->SetUniform4f(name, color.Red, color.Green, color.Blue, color.Alpha);
    }

    void PhongMaterialData::ApplyMaterial(IShader* shader) const
    {
        if (shader == nullptr)
        {
            return;
        }

        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_AMBIENT, Ambient);
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_DIFFUSE, Diffuse);
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_SPECULAR, Specular);
        shader->SetUniform1f(PHONG_UNIFORM_MATERIAL_SHININESS, Shininess);
        shader->SetUniform1f(PHONG_UNIFORM_MATERIAL_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1i(PHONG_UNIFORM_MATERIAL_DOUBLE_SIDED, DoubleSided ? 1 : 0);
        shader->SetUniform1i(PHONG_UNIFORM_MATERIAL_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);

        shader->SetUniform1i(PHONG_UNIFORM_MATERIAL_HAS_DIFFUSE_TEXTURE, DiffuseTexture != nullptr ? 1 : 0);
        if (DiffuseTexture != nullptr)
        {
            shader->SetUniformTexture(PHONG_UNIFORM_MATERIAL_DIFFUSE_TEXTURE, DiffuseTexture);
        }

        shader->SetUniform1i(PHONG_UNIFORM_MATERIAL_HAS_SPECULAR_TEXTURE, SpecularTexture != nullptr ? 1 : 0);
        if (SpecularTexture != nullptr)
        {
            shader->SetUniformTexture(PHONG_UNIFORM_MATERIAL_SPECULAR_TEXTURE, SpecularTexture);
        }

        shader->SetUniform1i(PHONG_UNIFORM_MATERIAL_HAS_NORMAL_TEXTURE, NormalTexture != nullptr ? 1 : 0);
        if (NormalTexture != nullptr)
        {
            shader->SetUniform1f(PHONG_UNIFORM_MATERIAL_NORMAL_SCALE, NormalScale);
            shader->SetUniformTexture(PHONG_UNIFORM_MATERIAL_NORMAL_TEXTURE, NormalTexture);
        }
    }

    void PhongMaterialData::ApplyShadowMaterial(IShader* shader) const
    {
        if (shader == nullptr || AlphaCutoff <= 0.f)
        {
            return;
        }

        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF, AlphaCutoff);
        shader->SetUniform1f(SHADER_UNIFORM_SHADOW_BASE_ALPHA, Diffuse.Alpha);
        shader->SetUniform1i(SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR, UseVertexColor ? 1 : 0);
        shader->SetUniform1i(SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE, DiffuseTexture != nullptr ? 1 : 0);
        if (DiffuseTexture != nullptr)
        {
            shader->SetUniformTexture(SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE, DiffuseTexture);
        }
    }
}
