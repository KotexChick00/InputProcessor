#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PbrShaderUniforms.hpp>

namespace CoreEngine
{
    void PbrMaterialData::ApplyOwnMaterial(IShader& shader) const
    {
        shader.SetUniform4f(
            PBR_UNIFORM_MATERIAL_BASE_COLOR, BaseColor.Red, BaseColor.Green, BaseColor.Blue, BaseColor.Alpha
        );
        shader.SetUniform3f(
            PBR_UNIFORM_MATERIAL_EMISSIVE,
            Emissive.Red * EmissiveStrength,
            Emissive.Green * EmissiveStrength,
            Emissive.Blue * EmissiveStrength
        );
        shader.SetUniform1f(PBR_UNIFORM_MATERIAL_METALLIC, Metallic);
        shader.SetUniform1f(PBR_UNIFORM_MATERIAL_ROUGHNESS, Roughness);
        shader.SetUniform1f(PBR_UNIFORM_MATERIAL_OCCLUSION_STRENGTH, OcclusionStrength);
        shader.SetUniform1i(PBR_UNIFORM_MATERIAL_UNLIT, Unlit ? 1 : 0);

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
            shader, PBR_UNIFORM_MATERIAL_HAS_OCCLUSION_TEXTURE, PBR_UNIFORM_MATERIAL_OCCLUSION_TEXTURE, OcclusionTexture
        );
        SetOptionalTexture(
            shader, PBR_UNIFORM_MATERIAL_HAS_EMISSIVE_TEXTURE, PBR_UNIFORM_MATERIAL_EMISSIVE_TEXTURE, EmissiveTexture
        );
    }

    Unique<IMaterialData> PbrMaterialData::Clone() const
    {
        return std::make_unique<PbrMaterialData>(*this);
    }

    bool PbrMaterialData::IsSameAs(const IMaterialData& other) const
    {
        const auto* same = dynamic_cast<const PbrMaterialData*>(&other);
        return same != nullptr && *same == *this;
    }
}
