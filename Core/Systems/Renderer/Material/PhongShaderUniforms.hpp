#pragma once

namespace CoreEngine
{
    // Uniforms of the renderer's default Phong shader (Opengl/OpenglDefaultShaders.hpp).
    // The pipeline ones have defaults in the shader source, so they only need to be set to change them:
    // identity Model/View/Projection, view position (0, 0, 1), one directional light.
    inline constexpr const char* PHONG_UNIFORM_MODEL = "uModel";                    // mat4
    inline constexpr const char* PHONG_UNIFORM_VIEW = "uView";                      // mat4
    inline constexpr const char* PHONG_UNIFORM_PROJECTION = "uProjection";          // mat4
    inline constexpr const char* PHONG_UNIFORM_VIEW_POSITION = "uViewPosition";     // vec3, world space
    inline constexpr const char* PHONG_UNIFORM_LIGHT_DIRECTION = "uLightDirection"; // vec3, the direction the light travels
    inline constexpr const char* PHONG_UNIFORM_LIGHT_AMBIENT = "uLightAmbient";     // vec3
    inline constexpr const char* PHONG_UNIFORM_LIGHT_DIFFUSE = "uLightDiffuse";     // vec3
    inline constexpr const char* PHONG_UNIFORM_LIGHT_SPECULAR = "uLightSpecular";   // vec3

    // Material uniforms, set by PhongMaterialData::ApplyMaterial (no default in the shader).
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_AMBIENT = "uMaterial.Ambient";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE = "uMaterial.Diffuse";                         // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR = "uMaterial.Specular";                       // vec4
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SHININESS = "uMaterial.Shininess";                     // float
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_USE_VERTEX_COLOR = "uMaterial.UseVertexColor";         // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_DIFFUSE_TEXTURE = "uMaterial.HasDiffuseTexture";   // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_HAS_SPECULAR_TEXTURE = "uMaterial.HasSpecularTexture"; // bool
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_DIFFUSE_TEXTURE = "uMaterial.DiffuseTexture";          // sampler2D
    inline constexpr const char* PHONG_UNIFORM_MATERIAL_SPECULAR_TEXTURE = "uMaterial.SpecularTexture";        // sampler2D
}
