#include <Editor/Inspectors/MaterialInspector.hpp>

namespace Editor
{
    using CoreEngine::MeshMaterialComponent;
    using CoreEngine::PhongMaterialData;

    void MaterialInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PhongMaterialData>().Diffuse = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f);
    }

    void MaterialInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const PhongMaterialData* material = node.GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        if (material == nullptr)
        {
            builder.AddReadOnly("Data", "Not a Phong material");
            return;
        }
        builder.AddColour("Diffuse", material->Diffuse);
        builder.AddFloat("Opacity", material->Diffuse.Alpha, 0.05, 0.0, 1.0);
        builder.AddColour("Ambient", material->Ambient);
        builder.AddColour("Specular", material->Specular);
        builder.AddFloat("Shininess", material->Shininess, 4.0, 1.0, 1024.0);
        builder.AddBool("Use Vertex Color", material->UseVertexColor);
    }

    bool MaterialInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        PhongMaterialData* material = node.GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        if (material == nullptr)
        {
            return false;
        }

        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Diffuse")
        {
            material->Diffuse = PropertyReader::ReadColour(property, material->Diffuse.Alpha);
        }
        else if (change.Field == "Opacity")
        {
            material->Diffuse.Alpha = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Ambient")
        {
            material->Ambient = PropertyReader::ReadColour(property, material->Ambient.Alpha);
        }
        else if (change.Field == "Specular")
        {
            material->Specular = PropertyReader::ReadColour(property, material->Specular.Alpha);
        }
        else if (change.Field == "Shininess")
        {
            material->Shininess = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Use Vertex Color")
        {
            material->UseVertexColor = PropertyReader::ReadBool(property);
        }
        return false;
    }
}
