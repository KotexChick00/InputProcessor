#pragma once

namespace CoreEngine
{
    // Material uniforms of the renderer's default Phong shader (Opengl/OpenglDefaultShaders.hpp). The pipeline
    // uniforms (Model/View/Projection/view position) and the LightBlock are in ShaderUniforms.hpp, set by the
    // renderer.
    // Set by PhongMaterialData::ApplyMaterial (no default in the shader).
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_AMBIENT = "uMaterial.Ambient";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE = "uMaterial.Diffuse";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR = "uMaterial.Specular";                       // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SHININESS = "uMaterial.Shininess";                     // float
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_ALPHA_CUTOFF = "uMaterial.AlphaCutoff";                // float
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DOUBLE_SIDED = "uMaterial.DoubleSided";                // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_USE_VERTEX_COLOR = "uMaterial.UseVertexColor";         // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_DIFFUSE_TEXTURE = "uMaterial.HasDiffuseTexture";   // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_SPECULAR_TEXTURE = "uMaterial.HasSpecularTexture"; // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_NORMAL_TEXTURE = "uMaterial.HasNormalTexture";     // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_NORMAL_SCALE = "uMaterial.NormalScale";                // float
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE_TEXTURE = "uMaterial.DiffuseTexture";          // sampler2D
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR_TEXTURE = "uMaterial.SpecularTexture";        // sampler2D
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_NORMAL_TEXTURE = "uMaterial.NormalTexture";            // sampler2D
}
