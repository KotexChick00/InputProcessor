#include <Editor/Inspectors/CameraInspector.hpp>
#include <algorithm>

namespace Editor
{
    using CoreEngine::CameraComponent;
    using CoreEngine::CameraProjection;

    void CameraInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 200.0f);
    }

    void CameraInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const CameraComponent* camera = node.GetComponent<CameraComponent>();
        const bool perspective = camera->GetProjection() == CameraProjection::Perspective;
        builder.AddEnum("Projection", {"Perspective", "Orthographic"}, perspective ? 0 : 1);
        if (perspective)
        {
            builder.AddFloat("Field Of View", glm::degrees(camera->GetFovY()), 1.0, 1.0, 179.0);
        }
        else
        {
            builder.AddFloat("Size", camera->GetOrthographicHeight(), 0.5, 0.01, 10000.0);
        }
        builder.AddFloat("Near", camera->GetNearClip(), 0.05, 0.001, 10000.0);
        builder.AddFloat("Far", camera->GetFarClip(), 10.0, 0.01, 100000.0);
    }

    bool CameraInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        CameraComponent* camera = node.GetComponent<CameraComponent>();
        CameraProjection projection = camera->GetProjection();
        float fovY = camera->GetFovY();
        float height = camera->GetOrthographicHeight();
        float nearClip = camera->GetNearClip();
        float farClip = camera->GetFarClip();

        bool rebuild = false;
        if (change.Field == "Projection")
        {
            projection = PropertyReader::ReadEnum(*change.FieldProperty) == 0 ? CameraProjection::Perspective : CameraProjection::Orthographic;
            rebuild = true; // Field Of View <-> Size
        }
        else if (change.Field == "Field Of View")
        {
            fovY = glm::radians(PropertyReader::ReadFloat(*change.FieldProperty));
        }
        else if (change.Field == "Size")
        {
            height = PropertyReader::ReadFloat(*change.FieldProperty);
        }
        else if (change.Field == "Near")
        {
            nearClip = PropertyReader::ReadFloat(*change.FieldProperty);
        }
        else if (change.Field == "Far")
        {
            farClip = PropertyReader::ReadFloat(*change.FieldProperty);
        }
        farClip = std::max(farClip, nearClip + 0.001f);

        // Both setters keep the other projection's values, so switching back restores them.
        if (projection == CameraProjection::Perspective)
        {
            camera->SetOrthographic(height, nearClip, farClip);
            camera->SetPerspective(fovY, nearClip, farClip);
        }
        else
        {
            camera->SetPerspective(fovY, nearClip, farClip);
            camera->SetOrthographic(height, nearClip, farClip);
        }
        return rebuild;
    }
}
