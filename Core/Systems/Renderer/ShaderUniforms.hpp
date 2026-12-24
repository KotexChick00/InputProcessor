#pragma once

namespace CoreEngine
{
    // Pipeline uniforms the renderer sets on every mesh shader that declares them (IShader::HasUniform).
    // Model/NormalMatrix: per mesh, from the entity's TransformComponent (identity without one).
    // View/Projection/view position and direction: once per frame per shader, from the main camera (identity,
    // (0, 0, 1) and (0, 0, 0) without one).
    inline constexpr const char* SHADER_UNIFORM_MODEL = "uModel";                // mat4
    inline constexpr const char* SHADER_UNIFORM_NORMAL_MATRIX = "uNormalMatrix"; // mat3, transpose(inverse(mat3(Model)))
    inline constexpr const char* SHADER_UNIFORM_VIEW = "uView";                  // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_PROJECTION = "uProjection";      // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_VIEW_POSITION = "uViewPosition"; // vec3, the main camera's position
    // vec3, toward an orthographic camera, the same from every point (its view lines are parallel). (0, 0, 0) for a
    // perspective camera: the direction is then the one to uViewPosition.
    inline constexpr const char* SHADER_UNIFORM_VIEW_DIRECTION = "uViewDirection";

    // From lit to displayed color, once per frame per shader: the main camera's exposure as a factor (2^EV, 1 without a
    // camera) and the scene's ToneMappingSpec.
    inline constexpr const char* SHADER_UNIFORM_EXPOSURE = "uExposure";        // float
    inline constexpr const char* SHADER_UNIFORM_TONE_MAPPING = "uToneMapping"; // int, the ToneMappingSpec

    // Uniform block of the lights (LightData.hpp, std140), filled by the LightManager and uploaded once per frame
    // to a uniform buffer bound at LIGHT_BLOCK_BINDING_POINT. A shader that declares it gets bound to it.
    inline constexpr const char* SHADER_UNIFORM_LIGHT_BLOCK = "LightBlock";
    inline constexpr unsigned int LIGHT_BLOCK_BINDING_POINT = 0;

    // Uniform block of a skinned mesh's joint matrices (std140, mat4[MAX_SKIN_JOINTS]), one buffer per skin, filled once
    // per frame (Skinning/SkinBuffers) and bound at JOINT_BLOCK_BINDING_POINT. A shader that declares it has a buffer
    // there for every draw. uSkinned is set for every mesh whose shader declares it.
    inline constexpr const char* SHADER_UNIFORM_JOINT_BLOCK = "JointBlock";
    inline constexpr unsigned int JOINT_BLOCK_BINDING_POINT = 1;
    inline constexpr const char* SHADER_UNIFORM_SKINNED = "uSkinned"; // bool

    // samplerCube of the skybox shader, bound to SKYBOX_TEXTURE_UNIT.
    inline constexpr const char* SHADER_UNIFORM_SKYBOX = "uSkybox";
    inline constexpr unsigned int SKYBOX_TEXTURE_UNIT = 0;
    inline constexpr const char* SHADER_UNIFORM_SKYBOX_LINEAR = "uSkyboxLinear"; // bool

    // Set for every mesh whose shader declares it: the output alpha then covers the samples of a cutout's edge
    // (lit shaders, BaseRendererCommand::SetAlphaToCoverage).
    inline constexpr const char* SHADER_UNIFORM_ALPHA_TO_COVERAGE = "uAlphaToCoverage"; // bool

    // Shadows (Shadow/ShadowRenderer). Depth pass shaders: uModel, the light's uLightSpace (mat4, world to its clip
    // space), and for a point light uLightPosition (vec3) and uFarPlane (float, its range).
    inline constexpr const char* SHADER_UNIFORM_LIGHT_SPACE = "uLightSpace";
    inline constexpr const char* SHADER_UNIFORM_LIGHT_POSITION = "uLightPosition";
    inline constexpr const char* SHADER_UNIFORM_FAR_PLANE = "uFarPlane";
    // Alpha test of the depth pass shaders: set per mesh by the ShadowRenderer (the cutoff is reset to 0 first), then by
    // IMaterialData::ApplyShadowMaterial. A mesh whose alpha (uBaseAlpha, times the vertex color's when
    // uAlphaUseVertexColor, times uAlphaTexture's when uAlphaHasTexture) is below uAlphaCutoff > 0 casts no shadow there.
    inline constexpr const char* SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF = "uAlphaCutoff";                   // float, 0 = no alpha test
    inline constexpr const char* SHADER_UNIFORM_SHADOW_BASE_ALPHA = "uBaseAlpha";                       // float
    inline constexpr const char* SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR = "uAlphaUseVertexColor"; // bool
    inline constexpr const char* SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE = "uAlphaHasTexture";          // bool
    inline constexpr const char* SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE = "uAlphaTexture";                 // sampler2D
    // Lit shaders: the directional/spot shadow atlas (sampler2D) and one of its texels in uv (vec2), the point light
    // cubemaps (samplerCubeArray, a cubemap per slot). The samplers always point at their own texture unit, so they never share
    // one with a sampler of another type; material textures stay below FIRST_RESERVED_TEXTURE_UNIT.
    inline constexpr const char* SHADER_UNIFORM_SHADOW_ATLAS = "uShadowAtlas";
    inline constexpr const char* SHADER_UNIFORM_SHADOW_TEXEL_SIZE = "uShadowTexelSize";
    inline constexpr const char* SHADER_UNIFORM_POINT_SHADOW_MAPS = "uPointShadowMaps";
    inline constexpr unsigned int POINT_SHADOW_TEXTURE_UNIT = 14;
    inline constexpr unsigned int SHADOW_ATLAS_TEXTURE_UNIT = 15;
    inline constexpr unsigned int FIRST_SHADOW_TEXTURE_UNIT = POINT_SHADOW_TEXTURE_UNIT;
    // Environment lighting of the PBR shader: the filtered cubemap and the BRDF table. The material textures take the
    // units below them.
    inline constexpr unsigned int PREFILTERED_TEXTURE_UNIT = 12;
    inline constexpr unsigned int BRDF_LUT_TEXTURE_UNIT = 13;
    inline constexpr unsigned int FIRST_RESERVED_TEXTURE_UNIT = PREFILTERED_TEXTURE_UNIT;

    inline constexpr const char* SHADER_UNIFORM_ENVIRONMENT = "uEnvironment"; // bool
    inline constexpr const char* SHADER_UNIFORM_ENVIRONMENT_INTENSITY = "uEnvironmentIntensity";
    inline constexpr const char* SHADER_UNIFORM_IRRADIANCE = "uIrradiance"; // vec3[9]
    inline constexpr const char* SHADER_UNIFORM_PREFILTERED_MAP = "uPrefilteredMap";
    inline constexpr const char* SHADER_UNIFORM_PREFILTERED_MAX_LEVEL = "uPrefilteredMaxLevel";
    inline constexpr const char* SHADER_UNIFORM_BRDF_LUT = "uBrdfLut";
    inline constexpr int PREFILTERED_LEVEL_COUNT = 5; // Mip levels of the filtered environment, roughness 0 to 1

    // Lines of the built-in lit shaders replaced by the ISoftShadowStrategy's functions when it is compiled.
    inline constexpr const char* SHADER_SAMPLE_SHADOW_MARKER = "// @SAMPLE_SHADOW";
    inline constexpr const char* SHADER_SAMPLE_POINT_SHADOW_MARKER = "// @SAMPLE_POINT_SHADOW";
}
