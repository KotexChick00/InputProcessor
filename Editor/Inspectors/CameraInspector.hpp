#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>

namespace Editor
{
    // Projection of a scene camera: Perspective (field of view in degrees) or Orthographic (visible height),
    // near / far clip. The viewport always draws with the editor camera; scene cameras are data.
    class CameraInspector : public ComponentInspector<CoreEngine::CameraComponent>
    {
    public:
        const char* GetName() const override { return "Camera"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
