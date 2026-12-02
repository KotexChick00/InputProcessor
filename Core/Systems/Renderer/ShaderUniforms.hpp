#pragma once

namespace CoreEngine
{
    // Pipeline uniforms the renderer sets on every mesh shader that declares them (IShader::HasUniform).
    // Model/NormalMatrix: per mesh, from the entity's TransformComponent (identity without one).
    // View/Projection/view position: once per frame per shader, from the main camera (identity and (0, 0, 1)
    // without one).
    inline constexpr const char* SHADER_UNIFORM_MODEL = "uModel";                // mat4
    inline constexpr const char* SHADER_UNIFORM_NORMAL_MATRIX = "uNormalMatrix"; // mat3, transpose(inverse(mat3(Model)))
    inline constexpr const char* SHADER_UNIFORM_VIEW = "uView";                  // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_PROJECTION = "uProjection";      // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_VIEW_POSITION = "uViewPosition"; // vec3, the main camera's position

    // Uniform block of the lights (LightData.hpp, std140), filled by the LightManager and uploaded once per frame
    // to a uniform buffer bound at LIGHT_BLOCK_BINDING_POINT. A shader that declares it gets bound to it.
    inline constexpr const char* SHADER_UNIFORM_LIGHT_BLOCK = "LightBlock";
    inline constexpr unsigned int LIGHT_BLOCK_BINDING_POINT = 0;

    // samplerCube of the skybox shader, bound to SKYBOX_TEXTURE_UNIT.
    inline constexpr const char* SHADER_UNIFORM_SKYBOX = "uSkybox";
    inline constexpr unsigned int SKYBOX_TEXTURE_UNIT = 0;
}
