#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IShader.hpp>

namespace CoreEngine
{
    // Material parameters of a mesh, applied to the shader it is drawn with.
    // Each kind of material (PhongMaterialData, ...) sets the uniforms its own shader source declares,
    // so a MeshMaterialComponent pairs a shader with the MaterialData that matches it.
    class CORE_API IMaterialData
    {
    public:
        virtual ~IMaterialData() = default;

        // Sets the material uniforms on a shader that is already in use (IShader::Use()).
        virtual void ApplyMaterial(IShader* shader) const = 0;
    };
}
