#pragma once

namespace CoreEngine
{
    // Built-in shaders of the RendererSystem; each platform provides their sources in its shading language.
    enum class DefaultShaderType
    {
        VertexColor,     // Meshes without a MeshMaterialComponent
        Phong, // Lit: PhongMaterialData (uniforms in Material/LitShaderUniforms.hpp and PhongShaderUniforms.hpp)
        Pbr,   // Lit: PbrMaterialData (uniforms in Material/LitShaderUniforms.hpp and PbrShaderUniforms.hpp)
        Skybox,          // The scene's SkyboxComponent (samplerCube SHADER_UNIFORM_SKYBOX)
        ShadowDepth,     // Depth pass of a directional/spot shadow map (uLightSpace)
        PointShadowDepth // Depth pass of a point shadow cubemap face (distance to uLightPosition / uFarPlane)
    };
}
