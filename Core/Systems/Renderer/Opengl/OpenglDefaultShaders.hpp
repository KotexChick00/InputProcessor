#pragma once

namespace CoreEngine
{
    // Shader of the meshes without a MeshMaterialComponent: vertex color (attribute 3, RGBA), transformed by
    // the pipeline matrices (ShaderUniforms.hpp, identity until set).
    inline constexpr const char* DEFAULT_VERTEX_COLOR_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 aColor;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);
out vec4 vColor;
void main()
{
    vColor = aColor;
    gl_Position = uProjection * uView * uModel * vec4(aPosition, 1.0);
}
)";

    inline constexpr const char* DEFAULT_VERTEX_COLOR_FRAGMENT_SHADER = R"(#version 330 core
in vec4 vColor;
out vec4 FragColor;
void main()
{
    FragColor = vColor;
}
)";

    // Shader of the meshes whose MeshMaterialComponent has no shader: Phong shading with one directional
    // light (uniform names in ShaderUniforms.hpp and Material/PhongShaderUniforms.hpp, material set by
    // PhongMaterialData).
    // Attribute locations match MeshData: 0 position, 1 normal, 2 texture coordinate, 3 color.
    // The pipeline uniforms default to identity matrices; the renderer sets View/Projection from the main camera.
    inline constexpr const char* DEFAULT_PHONG_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTextureCoordinate;
layout(location = 3) in vec4 aColor;

uniform mat4 uModel = mat4(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);

out vec3 vFragPosition;
out vec3 vNormal;
out vec2 vTextureCoordinate;
out vec4 vColor;

void main()
{
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    vFragPosition = worldPosition.xyz;
    vNormal = mat3(transpose(inverse(uModel))) * aNormal; // Zero when the mesh has no normals
    vTextureCoordinate = aTextureCoordinate;
    vColor = aColor;
    gl_Position = uProjection * uView * worldPosition;
}
)";

    inline constexpr const char* DEFAULT_PHONG_FRAGMENT_SHADER = R"(#version 330 core
struct Material
{
    vec4 Ambient;
    vec4 Diffuse;
    vec4 Specular;
    float Shininess;
    bool UseVertexColor;
    bool HasDiffuseTexture;
    bool HasSpecularTexture;
    sampler2D DiffuseTexture;
    sampler2D SpecularTexture;
};

uniform Material uMaterial;

uniform vec3 uViewPosition = vec3(0.0, 0.0, 1.0);
uniform vec3 uLightDirection = vec3(-0.2, -1.0, -0.3);
uniform vec3 uLightAmbient = vec3(0.2);
uniform vec3 uLightDiffuse = vec3(0.8);
uniform vec3 uLightSpecular = vec3(1.0);

in vec3 vFragPosition;
in vec3 vNormal;
in vec2 vTextureCoordinate;
in vec4 vColor;

out vec4 FragColor;

void main()
{
    vec4 baseColor = uMaterial.Diffuse;
    if (uMaterial.UseVertexColor)
    {
        baseColor *= vColor;
    }
    if (uMaterial.HasDiffuseTexture)
    {
        baseColor *= texture(uMaterial.DiffuseTexture, vTextureCoordinate);
    }

    // No normals: unlit
    if (dot(vNormal, vNormal) < 1e-8)
    {
        FragColor = baseColor;
        return;
    }

    vec3 specularColor = uMaterial.Specular.rgb;
    if (uMaterial.HasSpecularTexture)
    {
        specularColor *= texture(uMaterial.SpecularTexture, vTextureCoordinate).rgb;
    }

    vec3 normal = normalize(vNormal);
    vec3 lightDirection = normalize(-uLightDirection);
    vec3 viewDirection = normalize(uViewPosition - vFragPosition);
    vec3 reflectDirection = reflect(-lightDirection, normal);

    vec3 ambient = uLightAmbient * uMaterial.Ambient.rgb * baseColor.rgb;
    vec3 diffuse = uLightDiffuse * max(dot(normal, lightDirection), 0.0) * baseColor.rgb;
    vec3 specular = uLightSpecular * pow(max(dot(viewDirection, reflectDirection), 0.0), max(uMaterial.Shininess, 1.0)) * specularColor;

    FragColor = vec4(ambient + diffuse + specular, baseColor.a);
}
)";
}
