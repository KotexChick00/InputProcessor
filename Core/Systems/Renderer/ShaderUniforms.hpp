#pragma once

namespace CoreEngine
{
    // Pipeline uniforms the renderer sets on every mesh shader that declares them (IShader::HasUniform),
    // once per frame per shader. Without a camera, View/Projection are identity and the view position is
    // (0, 0, 1). Model is identity until meshes get a transform.
    inline constexpr const char* SHADER_UNIFORM_MODEL = "uModel";                // mat4
    inline constexpr const char* SHADER_UNIFORM_VIEW = "uView";                  // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_PROJECTION = "uProjection";      // mat4, from the main camera
    inline constexpr const char* SHADER_UNIFORM_VIEW_POSITION = "uViewPosition"; // vec3, the main camera's position
}
