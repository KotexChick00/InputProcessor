#pragma once

namespace CoreEngine
{
    // Material uniforms that both built-in lit shaders have (Opengl/OpenglDefaultShaders.hpp). The ones of one shader
    // only are in PhongShaderUniforms.hpp and PbrShaderUniforms.hpp.
    // Set by BaseLitMaterialData::ApplyMaterial (no default in the shader).
    inline constexpr const char* LIT_UNIFORM_MATERIAL_ALPHA_CUTOFF = "uMaterial.AlphaCutoff";            // float
    inline constexpr const char* LIT_UNIFORM_MATERIAL_DOUBLE_SIDED = "uMaterial.DoubleSided";            // bool
    inline constexpr const char* LIT_UNIFORM_MATERIAL_USE_VERTEX_COLOR = "uMaterial.UseVertexColor";     // bool
    inline constexpr const char* LIT_UNIFORM_MATERIAL_HAS_NORMAL_TEXTURE = "uMaterial.HasNormalTexture"; // bool
    inline constexpr const char* LIT_UNIFORM_MATERIAL_NORMAL_SCALE = "uMaterial.NormalScale";            // float
    inline constexpr const char* LIT_UNIFORM_MATERIAL_NORMAL_TEXTURE = "uMaterial.NormalTexture";        // sampler2D
}
