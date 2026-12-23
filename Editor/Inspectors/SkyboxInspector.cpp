#include <Editor/Inspectors/SkyboxInspector.hpp>
#include <Editor/Assets/TextureLibrary.hpp>

namespace Editor
{
    using CoreEngine::CubemapTextureFiles;
    using CoreEngine::SkyboxComponent;

    namespace
    {
        const char* const ImageWildcard = "Images (*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.hdr)|*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.hdr|All files (*.*)|*.*";
        constexpr const char* SingleImageField = "Single Image";
        // Face fields, in the order shown
        constexpr const char* FaceFields[] = {"Right", "Left", "Top", "Bottom", "Front", "Back"};

        int CountChosen(const CubemapTextureFiles& faces)
        {
            int count = 0;
            for (const std::string* path : {&faces.Right, &faces.Left, &faces.Top, &faces.Bot, &faces.Front, &faces.Back})
            {
                count += path->empty() ? 0 : 1;
            }
            return count;
        }
    }

    void SkyboxInspector::Add(CoreEngine::Node& node)
    {
        mPendingFaces.erase(GetKey(node));
        node.AddComponent<SkyboxComponent>();
    }

    void SkyboxInspector::Remove(CoreEngine::Node& node)
    {
        mPendingFaces.erase(GetKey(node));
        ComponentInspector<SkyboxComponent>::Remove(node);
    }

    void SkyboxInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const SkyboxComponent* skybox = node.GetComponent<SkyboxComponent>();
        CubemapTextureFiles faces = GetFaces(node);
        const int chosen = CountChosen(faces);

        wxString status;
        if (skybox->CubeMap == nullptr)
        {
            status = "No cubemap: choose a single image or the 6 faces";
        }
        else if (!node.IsRoot())
        {
            status = "Not drawn: only the root node's skybox is drawn";
        }
        else
        {
            status = "Drawn (root node)";
        }
        if (mPendingFaces.contains(GetKey(node)))
        {
            status += wxString::Format(" - faces %d/6 chosen", chosen);
        }
        builder.AddReadOnly("Status", status);

        builder.AddFile(SingleImageField, mTextures.GetCubeMapImage(skybox->CubeMap), ImageWildcard);
        for (const char* field : FaceFields)
        {
            builder.AddFile(field, *GetFacePath(faces, field), ImageWildcard);
        }
    }

    bool SkyboxInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        SkyboxComponent* skybox = node.GetComponent<SkyboxComponent>();
        const std::string path = PropertyReader::ReadString(*change.FieldProperty);

        if (change.Field == SingleImageField)
        {
            // A file that can't be loaded leaves no cubemap; the rebuild shows what is actually used.
            mPendingFaces.erase(GetKey(node));
            skybox->CubeMap = mTextures.LoadCubeMap(path);
            return true;
        }

        CubemapTextureFiles faces = GetFaces(node);
        std::string* facePath = GetFacePath(faces, change.Field);
        if (facePath == nullptr)
        {
            return false;
        }
        *facePath = path;

        if (CountChosen(faces) == 6)
        {
            if (CoreEngine::ICubeMap* cubeMap = mTextures.LoadCubeMap(faces))
            {
                skybox->CubeMap = cubeMap;
                mPendingFaces.erase(GetKey(node));
                return true;
            }
        }
        mPendingFaces[GetKey(node)] = faces; // Waits for the other faces (or for a fix)
        return true;
    }

    SkyboxInspector::NodeKey SkyboxInspector::GetKey(const CoreEngine::Node& node)
    {
        return {node.GetEntityID(), node.GetActor().GetGeneration()};
    }

    CubemapTextureFiles SkyboxInspector::GetFaces(const CoreEngine::Node& node) const
    {
        const auto it = mPendingFaces.find(GetKey(node));
        if (it != mPendingFaces.end())
        {
            return it->second;
        }
        const SkyboxComponent* skybox = node.GetComponent<SkyboxComponent>();
        return skybox != nullptr ? mTextures.GetCubeMapFaces(skybox->CubeMap) : CubemapTextureFiles();
    }

    std::string* SkyboxInspector::GetFacePath(CubemapTextureFiles& faces, const std::string& field)
    {
        if (field == "Right") return &faces.Right;
        if (field == "Left") return &faces.Left;
        if (field == "Top") return &faces.Top;
        if (field == "Bottom") return &faces.Bot;
        if (field == "Front") return &faces.Front;
        if (field == "Back") return &faces.Back;
        return nullptr;
    }
}
