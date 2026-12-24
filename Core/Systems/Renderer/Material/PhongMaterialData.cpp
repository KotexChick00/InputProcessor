#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/Material/PhongShaderUniforms.hpp>

namespace CoreEngine
{
    static void SetColorUniform(IShader& shader, const char* name, const ColorRGBA& color)
    {
        shader.SetUniform4f(name, color.Red, color.Green, color.Blue, color.Alpha);
    }

    void PhongMaterialData::ApplyOwnMaterial(IShader& shader) const
    {
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_AMBIENT, Ambient);
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_DIFFUSE, Diffuse);
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_SPECULAR, Specular);
        shader.SetUniform1f(PHONG_UNIFORM_MATERIAL_SHININESS, Shininess);
        SetColorUniform(shader, PHONG_UNIFORM_MATERIAL_EMISSIVE, Emissive);
        SetOptionalTexture(
            shader, PHONG_UNIFORM_MATERIAL_HAS_DIFFUSE_TEXTURE, PHONG_UNIFORM_MATERIAL_DIFFUSE_TEXTURE, DiffuseTexture
        );
        SetOptionalTexture(
            shader,
            PHONG_UNIFORM_MATERIAL_HAS_SPECULAR_TEXTURE,
            PHONG_UNIFORM_MATERIAL_SPECULAR_TEXTURE,
            SpecularTexture
        );
        SetOptionalTexture(
            shader,
            PHONG_UNIFORM_MATERIAL_HAS_EMISSIVE_TEXTURE,
            PHONG_UNIFORM_MATERIAL_EMISSIVE_TEXTURE,
            EmissiveTexture
        );
    }

    Unique<IMaterialData> PhongMaterialData::Clone() const
    {
        return std::make_unique<PhongMaterialData>(*this);
    }

    bool PhongMaterialData::IsSameAs(const IMaterialData& other) const
    {
        const auto* same = dynamic_cast<const PhongMaterialData*>(&other);
        return same != nullptr && *same == *this;
    }
}
