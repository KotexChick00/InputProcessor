#include <Editor/Inspectors/MaterialInspector.hpp>
#include <Editor/Assets/TextureLibrary.hpp>

namespace Editor
{
    using CoreEngine::MeshMaterialComponent;
    using CoreEngine::PhongMaterialData;

    namespace
    {
        const char* const ImageWildcard = "Images (*.png;*.jpg;*.jpeg;*.bmp;*.tga)|*.png;*.jpg;*.jpeg;*.bmp;*.tga|All files (*.*)|*.*";
    }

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
        builder.AddFile("Diffuse Texture", mTextures.GetPath(material->DiffuseTexture), ImageWildcard);
        builder.AddFile("Specular Texture", mTextures.GetPath(material->SpecularTexture), ImageWildcard);
        builder.AddFile("Normal Texture", mTextures.GetPath(material->NormalTexture), ImageWildcard);
        builder.AddFloat("Normal Scale", material->NormalScale, 0.1, 0.0, 10.0);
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
        else if (change.Field == "Normal Scale")
        {
            material->NormalScale = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Diffuse Texture" || change.Field == "Specular Texture" || change.Field == "Normal Texture")
        {
            // A file that can't be loaded leaves no texture; the rebuild shows what is actually used.
            CoreEngine::ITexture* texture = mTextures.Load(PropertyReader::ReadString(property));
            if (change.Field == "Diffuse Texture")
            {
                material->DiffuseTexture = texture;
            }
            else if (change.Field == "Specular Texture")
            {
                material->SpecularTexture = texture;
            }
            else
            {
                material->NormalTexture = texture;
            }
            return true;
        }
        return false;
    }
}
