#pragma once

namespace CoreEngine
{
    // Material uniforms only the default PBR shader has (Opengl/OpenglDefaultShaders.hpp). The pipeline uniforms
    // (Model/View/Projection/view position) and the LightBlock are in ShaderUniforms.hpp, set by the renderer.
    // Set by PbrMaterialData::ApplyOwnMaterial (no default in the shader).
    inline constexpr const char* PBR_UNIFORM_MATERIAL_BASE_COLOR = "uMaterial.BaseColor";     // vec4, linear
    inline constexpr const char* PBR_UNIFORM_MATERIAL_EMISSIVE = "uMaterial.Emissive";        // vec3, linear
    inline constexpr const char* PBR_UNIFORM_MATERIAL_METALLIC = "uMaterial.Metallic";        // float
    inline constexpr const char* PBR_UNIFORM_MATERIAL_ROUGHNESS = "uMaterial.Roughness";      // float
    inline constexpr const char* PBR_UNIFORM_MATERIAL_OCCLUSION_STRENGTH = "uMaterial.OcclusionStrength";       // float
    inline constexpr const char* PBR_UNIFORM_MATERIAL_UNLIT = "uMaterial.Unlit";                                // bool
    inline constexpr const char* PBR_UNIFORM_MATERIAL_HAS_BASE_COLOR_TEXTURE = "uMaterial.HasBaseColorTexture"; // bool
    inline constexpr const char* PBR_UNIFORM_MATERIAL_HAS_METALLIC_ROUGHNESS_TEXTURE =
        "uMaterial.HasMetallicRoughnessTexture";                                                               // bool
    inline constexpr const char* PBR_UNIFORM_MATERIAL_HAS_OCCLUSION_TEXTURE = "uMaterial.HasOcclusionTexture"; // bool
    inline constexpr const char* PBR_UNIFORM_MATERIAL_HAS_EMISSIVE_TEXTURE = "uMaterial.HasEmissiveTexture";   // bool
    inline constexpr const char* PBR_UNIFORM_MATERIAL_BASE_COLOR_TEXTURE = "uMaterial.BaseColorTexture"; // sampler2D
    inline constexpr const char* PBR_UNIFORM_MATERIAL_METALLIC_ROUGHNESS_TEXTURE =
        "uMaterial.MetallicRoughnessTexture";                                                           // sampler2D
    inline constexpr const char* PBR_UNIFORM_MATERIAL_OCCLUSION_TEXTURE = "uMaterial.OcclusionTexture"; // sampler2D
    inline constexpr const char* PBR_UNIFORM_MATERIAL_EMISSIVE_TEXTURE = "uMaterial.EmissiveTexture";   // sampler2D
}
