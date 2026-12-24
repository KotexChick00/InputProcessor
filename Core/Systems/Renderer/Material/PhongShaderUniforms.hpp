#pragma once

namespace CoreEngine
{
    // Material uniforms only the default Phong shader has (Opengl/OpenglDefaultShaders.hpp). The pipeline
    // uniforms (Model/View/Projection/view position) and the LightBlock are in ShaderUniforms.hpp, set by the
    // renderer.
    // Set by PhongMaterialData::ApplyOwnMaterial (no default in the shader).
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_AMBIENT = "uMaterial.Ambient";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE = "uMaterial.Diffuse";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR = "uMaterial.Specular";                       // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SHININESS = "uMaterial.Shininess";                     // float
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_EMISSIVE = "uMaterial.Emissive";                       // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_DIFFUSE_TEXTURE = "uMaterial.HasDiffuseTexture";   // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_SPECULAR_TEXTURE = "uMaterial.HasSpecularTexture"; // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_EMISSIVE_TEXTURE = "uMaterial.HasEmissiveTexture"; // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE_TEXTURE = "uMaterial.DiffuseTexture";          // sampler2D
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR_TEXTURE = "uMaterial.SpecularTexture";        // sampler2D
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_EMISSIVE_TEXTURE = "uMaterial.EmissiveTexture"; // sampler2D
}
