#include "EditorTests.hpp"
#include "EditorTestHelpers.hpp"
#include <Model/NodeTreeReader.hpp>

using namespace CoreEngine;
using namespace Editor;

// -----------------------------------------------------------------------------
// ModelExport (File > Export Scene)
// -----------------------------------------------------------------------------

// Hands out a new texture for every image.
class SeparateTextures : public FakeResources
{
public:
    std::vector<std::unique_ptr<FakeTexture>> Textures;

    ITexture* CreateTexture(const std::string&, TextureColorSpace, const TextureConfiguration&) override
    {
        return Textures.emplace_back(std::make_unique<FakeTexture>()).get();
    }
    ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, TextureColorSpace, const TextureConfiguration&
    ) override
    {
        return Textures.emplace_back(std::make_unique<FakeTexture>()).get();
    }
};

static void TestModelExportScene()
{
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    using Bytes = std::vector<unsigned char>;
    // The bytes of the image each texture of an imported model came from
    const auto readImages = [](const ModelImportResult& model) {
        std::vector<Bytes> images;
        for (const auto& [texture, origin] : model.Textures)
        {
            if (origin.EmbeddedBytes != nullptr)
            {
                images.push_back(*origin.EmbeddedBytes);
                continue;
            }
            std::ifstream stream(origin.Source, std::ios::binary);
            images.emplace_back(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        }
        return images;
    };
    {
        SeparateTextures resources;
        TextureLibrary library;
        const Unique<Node> root = Node::Create("Scene");
        std::vector<Bytes> images;
        size_t nodeCount = 0;
        size_t meshCount = 0;
        size_t vertexCount = 0;
        for (const char* file : {"features/glb/embedded.glb", "features/gltf/textured.gltf"})
        {
            const ModelImportResult model = ModelImport::Load((assets / file).string(), *root, "", &resources, 1000);
            CHECK(model.Root != nullptr && model.Textures.size() == 1);
            if (model.Textures.size() != 1)
            {
                return;
            }
            library.Register(model.Textures[0].Texture, model.Textures[0].Origin);
            images.push_back(readImages(model)[0]);
            CHECK(!images.back().empty());
            nodeCount += model.NodeCount;
            meshCount += model.MeshCount;
            vertexCount += model.VertexCount;
        }

        for (const char* name : {"scene.glb", "scene.gltf"})
        {
            const std::string path = (folder / name).string();
            const ModelExportResult saved = ModelExport::Save(path, *root, library);
            CHECK(saved.Succeeded && saved.Warnings.empty());
            CHECK(saved.NodeCount == nodeCount && saved.MeshCount == meshCount);

            const Unique<Node> again = Node::Create("Again");
            const ModelImportResult opened = ModelImport::Load(path, *again, "", &resources, 1000);
            CHECK(opened.Root != nullptr && opened.Warnings.empty());
            CHECK(opened.NodeCount == nodeCount + 1); // the two models get one node above them
            CHECK(opened.MeshCount == meshCount && opened.VertexCount == vertexCount);
            // Both models hold the same image, or each its own: the export writes an image once
            const std::vector<Bytes> openedImages = readImages(opened);
            for (const Bytes& image : images)
            {
                CHECK(std::find(openedImages.begin(), openedImages.end(), image) != openedImages.end());
            }
        }

        CHECK(!ModelExport::Save((folder / "missing" / "scene.glb").string(), *root, library).Succeeded);
        CHECK(!ModelExport::Save("", *root, library).Succeeded);
        const Unique<Node> empty = Node::Create("Empty");
        CHECK(!ModelExport::Save((folder / "empty.glb").string(), *empty, library).Succeeded);

        // Textures the library knows nothing about are left out, with a warning each
        const ModelExportResult untextured =
            ModelExport::Save((folder / "untextured.glb").string(), *root, TextureLibrary());
        CHECK(untextured.Succeeded && untextured.Warnings.size() == 2);
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

static void TestModelExportAddExtension()
{
    CHECK(ModelExport::AddExtension("D:/scene", ".glb") == "D:/scene.glb");
    CHECK(ModelExport::AddExtension("D:/scene.v2", ".gltf") == "D:/scene.v2.gltf");
    CHECK(ModelExport::AddExtension("D:/scene.gltf", ".glb") == "D:/scene.gltf");
    CHECK(ModelExport::AddExtension("D:/SCENE.GLB", ".gltf") == "D:/SCENE.GLB");
    CHECK(ModelExport::AddExtension("D:/a.glb/scene", ".glb") == "D:/a.glb/scene.glb");
    CHECK(ModelExport::AddExtension("D:/c\xE1\xBA\xA3nh 1", ".glb") == "D:/c\xE1\xBA\xA3nh 1.glb");
}

static void TestModelExportNode()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_node";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* table = root->CreateChild("table");
        NodePresets::Apply(*table, NodePreset::Cube);
        TransformComponent* tableTransform = table->GetComponent<TransformComponent>();
        tableTransform->SetPosition(glm::vec3(10.0f, 0.0f, -4.0f));
        tableTransform->SetRotationEuler(glm::vec3(0.0f, 0.7f, 0.0f));
        tableTransform->SetScale(glm::vec3(2.0f));
        Node* lamp = table->CreateChild("lamp");
        NodePresets::Apply(*lamp, NodePreset::Sphere);
        lamp->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 1.0f, 0.5f));
        NodePresets::Apply(*table->CreateChild("vase"), NodePreset::Cylinder);

        for (const char* name : {"lamp.glb", "lamp.gltf"})
        {
            const std::string path = (folder / name).string();
            const ModelExportResult saved = ModelExport::Save(path, *lamp, TextureLibrary());
            CHECK(saved.Succeeded && saved.Warnings.empty());
            CHECK(saved.NodeCount == 2 && saved.MeshCount == 1); // the parent only gives its transform

            const Unique<Node> again = Node::Create("Again");
            CHECK(ModelImport::Load(path, *again, "opened", nullptr, 1000).MeshCount == 1);
            const Node* copy = again->FindChild("lamp", true);
            CHECK(copy != nullptr && again->FindChild("vase", true) == nullptr);
            if (copy != nullptr)
            {
                const glm::mat4 expected = lamp->GetComponent<TransformComponent>()->GetModelMatrix();
                const glm::mat4 actual = copy->GetComponent<TransformComponent>()->GetModelMatrix();
                for (int column = 0; column < 4; ++column)
                {
                    CHECK(NearlyEqual(glm::vec3(expected[column]), glm::vec3(actual[column])));
                }
            }
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

static void TestModelExportFileName()
{
    CHECK(ModelExport::GetFileName("lamp") == "lamp");
    CHECK(ModelExport::GetFileName("wrist/hand") == "wrist_hand");
    CHECK(ModelExport::GetFileName("a<b>c:d\"e\\f|g?h*i\nj") == "a_b_c_d_e_f_g_h_i_j");
    CHECK(ModelExport::GetFileName("c\xE1\xBA\xA3nh 1") == "c\xE1\xBA\xA3nh 1");
    CHECK(ModelExport::GetFileName("arm. ") == "arm"); // Windows drops them at the end of a file name
    CHECK(ModelExport::GetFileName("") == "node" && ModelExport::GetFileName(" .") == "node");
}

static void TestModelExportAddExtensionStl()
{
    CHECK(ModelExport::AddExtension("D:/scene", ".stl") == "D:/scene.stl");
    CHECK(ModelExport::AddExtension("D:/a.STL", ".glb") == "D:/a.STL");
}

static void TestModelExportStl()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_stl";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* table = root->CreateChild("table");
        NodePresets::Apply(*table, NodePreset::Cube);
        table->GetComponent<TransformComponent>()->SetPosition(glm::vec3(10.0f, 0.0f, -4.0f));
        Node* lamp = table->CreateChild("lamp");
        NodePresets::Apply(*lamp, NodePreset::Cube);
        lamp->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 2.0f, 0.5f));

        const std::string path = (folder / "lamp.stl").string();
        const ModelExportResult saved = ModelExport::Save(path, *lamp, TextureLibrary());
        CHECK(saved.Succeeded && saved.MeshCount == 1);
        CHECK(std::ranges::count(saved.Warnings, "STL holds no materials or textures") == 1);

        const Unique<Node> again = Node::Create("Again");
        const ModelImportResult opened = ModelImport::Load(path, *again, "", nullptr, 1000);
        CHECK(opened.Root != nullptr && opened.MeshCount == 1);
        glm::vec3 minimum, maximum, openedMinimum, openedMaximum;
        CHECK(NodeBounds::GetWorldBounds(*lamp, minimum, maximum));
        if (opened.Root != nullptr && NodeBounds::GetWorldBounds(*opened.Root, openedMinimum, openedMaximum))
        {
            CHECK(NearlyEqual(minimum, openedMinimum));
            CHECK(NearlyEqual(maximum, openedMaximum));
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// A skinned mesh exported alone to STL is written where its joints, which are not below it, put it.
static void TestModelExportStlSkin()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_stl_skin";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeSkinnedStrip(*root);
        strip.Joint1->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 1.0f, 5.0f));

        const std::string path = (folder / "strip.stl").string();
        const ModelExportResult saved = ModelExport::Save(path, *strip.Mesh, TextureLibrary());
        CHECK(saved.Succeeded && !saved.HoldsScene);
        CHECK(std::ranges::count(saved.Warnings, "a skinned mesh is written in the pose of its joints") == 1);
        CHECK(std::ranges::none_of(saved.Warnings, [](const std::string& warning) {
            return warning.find("not all of its joints") != std::string::npos;
        }));

        const Unique<Node> again = Node::Create("Again");
        const ModelImportResult opened = ModelImport::Load(path, *again, "", nullptr, 1000);
        CHECK(opened.Root != nullptr);
        glm::vec3 minimum, maximum;
        if (opened.Root != nullptr && NodeBounds::GetWorldBounds(*opened.Root, minimum, maximum))
        {
            CHECK(NearlyEqual(minimum, glm::vec3(-0.5f, 0.0f, 0.0f)));
            CHECK(NearlyEqual(maximum, glm::vec3(0.5f, 3.0f, 5.0f)));
        }

        // glTF holds the scene; its skin needs the joints in the file, so this one is written without it.
        CHECK(ModelExport::Save((folder / "strip.glb").string(), *strip.Mesh, TextureLibrary()).HoldsScene);
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// PLY and OBJ write the normals of a skinned mesh in the pose of its joints, like its positions.
static void TestModelExportSkinNormals()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_skin_normals";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeSkinnedStrip(*root);
        MeshData data = strip.Mesh->GetComponent<MeshComponent>()->GetMeshData();
        data.Normals.assign(data.Positions.size(), glm::vec3(0.0f, 0.0f, 1.0f));
        strip.Mesh->GetComponent<MeshComponent>()->SetMeshData(std::move(data));
        // The whole model is turned about X and the upper joint about Y, so the two halves face different ways.
        const float quarter = glm::half_pi<float>();
        strip.Model->GetComponent<TransformComponent>()->SetRotation(glm::angleAxis(quarter, glm::vec3(1, 0, 0)));
        strip.Joint1->GetComponent<TransformComponent>()->SetRotation(glm::angleAxis(quarter, glm::vec3(0, 1, 0)));
        const glm::vec3 lower(0.0f, -1.0f, 0.0f), upper(1.0f, 0.0f, 0.0f);

        for (const char* name : {"strip.ply", "strip.obj"})
        {
            const std::string path = (folder / name).string();
            CHECK(ModelExport::Save(path, *root, TextureLibrary()).Succeeded);
            const Unique<Node> again = Node::Create("Again");
            const ModelImportResult opened = ModelImport::Load(path, *again, "", nullptr, 1000);
            std::vector<const MeshComponent*> meshes;
            const std::function<void(const Node&)> collect = [&](const Node& node) {
                if (const auto* mesh = node.GetComponent<MeshComponent>())
                {
                    meshes.push_back(mesh);
                }
                for (const auto& child : node.GetChildren())
                {
                    collect(*child);
                }
            };
            if (opened.Root != nullptr)
            {
                collect(*opened.Root);
            }
            size_t lowerCount = 0, upperCount = 0;
            for (const MeshComponent* mesh : meshes)
            {
                for (const glm::vec3& normal : mesh->GetMeshData().Normals)
                {
                    lowerCount += NearlyEqual(normal, lower) ? 1 : 0;
                    upperCount += NearlyEqual(normal, upper) ? 1 : 0;
                }
            }
            CHECK(lowerCount == 4);
            CHECK(upperCount == 4);
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// The strip of MakeSkinnedStrip with the same normal on its 8 vertices: 0-3 follow Joint0, 4-7 Joint1.
static SkinnedStrip MakeStripWithNormals(Node& root, const glm::vec3& normal)
{
    const SkinnedStrip strip = MakeSkinnedStrip(root);
    MeshData data = strip.Mesh->GetComponent<MeshComponent>()->GetMeshData();
    data.Normals.assign(data.Positions.size(), normal);
    strip.Mesh->GetComponent<MeshComponent>()->SetMeshData(std::move(data));
    return strip;
}

// The one mesh a geometry-only export reads from the scene.
static Model::ImportedMesh ReadPosedMesh(const Node& root)
{
    const Model::ImportedScene scene =
        Model::NodeTreeReader::Read(root, [](ITexture*) { return Model::ImportedTexture{}; }, Model::SkinExport::Pose);
    for (const Model::ImportedNode& node : scene.Nodes)
    {
        if (!node.Meshes.empty())
        {
            return node.Meshes.front();
        }
    }
    return {};
}

static bool HasNormals(const Model::ImportedMesh& mesh, const glm::vec3& lower, const glm::vec3& upper)
{
    if (mesh.Data.Normals.size() != 8)
    {
        return false;
    }
    for (size_t vertex = 0; vertex < 8; ++vertex)
    {
        if (!NearlyEqual(mesh.Data.Normals[vertex], vertex < 4 ? lower : upper))
        {
            return false;
        }
    }
    return true;
}

// A mirrored skeleton turns the normals with it, and the triangles still wind to the side the normals point to.
static void TestModelExportSkinNormalsMirrored()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeStripWithNormals(*root, glm::normalize(glm::vec3(1, 0, 1)));
        strip.Model->GetComponent<TransformComponent>()->SetScale(glm::vec3(-1.0f, 1.0f, 1.0f));

        const Model::ImportedMesh mesh = ReadPosedMesh(*root);
        const glm::vec3 expected = glm::normalize(glm::vec3(-1, 0, 1));
        CHECK(HasNormals(mesh, expected, expected));
        const std::vector<unsigned int>& indices = mesh.Data.Indices;
        CHECK(indices.size() == 12);
        for (size_t first = 0; first + 3 <= indices.size(); first += 3)
        {
            const glm::vec3 origin = mesh.Data.Positions[indices[first]];
            const glm::vec3 face = glm::cross(
                mesh.Data.Positions[indices[first + 1]] - origin, mesh.Data.Positions[indices[first + 2]] - origin
            );
            CHECK(face.z > 0.0f);
        }
    }
    ECS::Shutdown();
}

// A stretched joint tilts a normal the other way than a position (inverse transpose).
static void TestModelExportSkinNormalsStretched()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const glm::vec3 normal = glm::normalize(glm::vec3(0, 1, 1));
        const SkinnedStrip strip = MakeStripWithNormals(*root, normal);
        strip.Joint1->GetComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, 1.0f, 4.0f));

        CHECK(HasNormals(ReadPosedMesh(*root), normal, glm::normalize(glm::vec3(0.0f, 1.0f, 0.25f))));
    }
    ECS::Shutdown();
}

// A joint scaled flat along the normals' plane: the renderer still draws that plane's normal (SkinNormalMatrix).
static void TestModelExportSkinNormalsFlatJoint()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const glm::vec3 normal = glm::normalize(glm::vec3(0, 1, 1));
        const SkinnedStrip strip = MakeStripWithNormals(*root, normal);
        strip.Joint1->GetComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, 1.0f, 0.0f));

        CHECK(HasNormals(ReadPosedMesh(*root), normal, glm::vec3(0.0f, 0.0f, 1.0f)));
    }
    ECS::Shutdown();
}

// Vertices that follow two joints turn by the blend of the two.
static void TestModelExportSkinNormalsBlended()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeStripWithNormals(*root, glm::vec3(0, 0, 1));
        MeshData data = strip.Mesh->GetComponent<MeshComponent>()->GetMeshData();
        data.JointIndices.assign(data.Positions.size(), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
        data.JointWeights.assign(data.Positions.size(), glm::vec4(0.5f, 0.5f, 0.0f, 0.0f));
        strip.Mesh->GetComponent<MeshComponent>()->SetMeshData(std::move(data));
        strip.Joint1->GetComponent<TransformComponent>()->SetRotation(
            glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 1, 0))
        );

        const glm::vec3 halfway = glm::normalize(glm::vec3(1, 0, 1));
        CHECK(HasNormals(ReadPosedMesh(*root), halfway, halfway));
    }
    ECS::Shutdown();
}

// A joint no node is leaves its vertices where the mesh's own node puts them, normals too.
static void TestModelExportSkinNormalsMissingJoint()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeStripWithNormals(*root, glm::vec3(0, 0, 1));
        strip.Joint1->RemoveComponent<JointComponent>();
        strip.Mesh->GetComponent<TransformComponent>()->SetRotation(
            glm::angleAxis(glm::half_pi<float>(), glm::vec3(1, 0, 0))
        );

        CHECK(HasNormals(ReadPosedMesh(*root), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)));
    }
    ECS::Shutdown();
}

// With its skin turned off the mesh is drawn in the bind pose by its node, so the joints change nothing in it.
static void TestModelExportSkinNormalsDisabledSkin()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeStripWithNormals(*root, glm::vec3(0, 0, 1));
        strip.Mesh->GetComponent<SkinnedMeshComponent>()->SetEnabled(false);
        strip.Joint1->GetComponent<TransformComponent>()->SetRotation(
            glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 1, 0))
        );

        const Model::ImportedMesh mesh = ReadPosedMesh(*root);
        CHECK(HasNormals(mesh, glm::vec3(0, 0, 1), glm::vec3(0, 0, 1)));
        CHECK(mesh.Data.Positions.size() == 8 && NearlyEqual(mesh.Data.Positions[4], glm::vec3(-0.5f, 2.0f, 0.0f)));
    }
    ECS::Shutdown();
}

// A skinned mesh without normals is still posed, and gets none made up.
static void TestModelExportSkinWithoutNormals()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        const SkinnedStrip strip = MakeSkinnedStrip(*root);
        strip.Joint1->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 1.0f, 5.0f));

        const Model::ImportedMesh mesh = ReadPosedMesh(*root);
        CHECK(mesh.Data.Normals.empty());
        CHECK(mesh.Data.Positions.size() == 8 && NearlyEqual(mesh.Data.Positions[4], glm::vec3(-0.5f, 2.0f, 5.0f)));
    }
    ECS::Shutdown();
}

// A format that keeps only the shape reports the meshes it wrote, and says nothing about clips it writes none of.
static void TestModelExportShapeOnlyReport()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_shape_report";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* cube = root->CreateChild("cube");
        NodePresets::Apply(*cube, NodePreset::Cube);
        Node* sphere = root->CreateChild("sphere");
        NodePresets::Apply(*sphere, NodePreset::Sphere);
        sphere->GetComponent<MeshComponent>()->SetEnabled(false);
        AnimationEditing::AddDefaultAnimator(*cube)
            ->GetController()
            ->GetClips()
            .front()
            ->AddTrack<glm::vec3>("", "Transform.Position")
            ->AddKey(0.0f, glm::vec3(1.0f, 0.0f, 0.0f));
        cube->GetComponent<AnimatorComponent>()->SetSpeed(2.0f); // a setting a file can't hold

        const auto hasWarning = [](const ModelExportResult& result, std::string_view text) {
            return std::ranges::any_of(result.Warnings, [&](const std::string& warning) {
                return warning.find(text) != std::string::npos;
            });
        };
        const ModelExportResult stl = ModelExport::Save((folder / "a.stl").string(), *root, TextureLibrary());
        CHECK(stl.Succeeded && stl.MeshCount == 1);
        CHECK(!hasWarning(stl, "only the clips"));
        CHECK(hasWarning(stl, "its animator is not exported"));
        const ModelExportResult glb = ModelExport::Save((folder / "a.glb").string(), *root, TextureLibrary());
        CHECK(glb.Succeeded && glb.MeshCount == 2);
        CHECK(hasWarning(glb, "only the clips"));
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

static void TestModelExportPly()
{
    CHECK(ModelExport::AddExtension("D:/scene", ".ply") == "D:/scene.ply");
    CHECK(ModelExport::AddExtension("D:/a.PLY", ".glb") == "D:/a.PLY");

    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_ply";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* cube = root->CreateChild("cube");
        NodePresets::Apply(*cube, NodePreset::Cube);
        cube->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 2.0f, 0.0f));
        glm::vec3 minimum, maximum;
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));

        const Model::MeshExportOptions metersYUp{Model::LengthUnit::Meter, Model::UpAxis::Y};
        for (const Model::MeshExportOptions& options : {Model::MeshExportOptions{}, metersYUp})
        {
            const std::string path = (folder / "cube.ply").string();
            const ModelExportResult saved = ModelExport::Save(path, *cube, TextureLibrary(), options);
            CHECK(saved.Succeeded && !saved.HoldsScene && saved.MeshCount == 1);

            const Unique<Node> again = Node::Create("Again");
            const ModelImportResult opened = ModelImport::Load(path, *again, "", nullptr, 1000);
            CHECK(opened.Root != nullptr && opened.MeshCount == 1 && opened.TriangleCount == 12);
            glm::vec3 openedMinimum, openedMaximum;
            if (opened.Root != nullptr && NodeBounds::GetWorldBounds(*opened.Root, openedMinimum, openedMaximum))
            {
                CHECK(NearlyEqual(minimum, openedMinimum));
                CHECK(NearlyEqual(maximum, openedMaximum));
            }
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// What the export dialog gives: the chosen path and the index of the chosen file type.
static void TestModelExportDialogChoice()
{
    const auto isMeters = [](const ModelExport::Target& target) {
        return target.Mesh.Unit == Model::LengthUnit::Meter && target.Mesh.Up == Model::UpAxis::Y;
    };
    const auto isForPrinting = [](const ModelExport::Target& target) {
        return target.Mesh.Unit == Model::LengthUnit::Millimeter && target.Mesh.Up == Model::UpAxis::Z;
    };
    // The order of the dialog: .glb, .gltf, STL mm, STL m, PLY m, PLY mm, OBJ m.
    CHECK(ModelExport::Resolve("D:/scene", 0).File == "D:/scene.glb");
    CHECK(ModelExport::Resolve("D:/scene", 2).File == "D:/scene.stl");
    CHECK(isForPrinting(ModelExport::Resolve("D:/scene", 2)));
    CHECK(isMeters(ModelExport::Resolve("D:/scene", 3)));
    CHECK(ModelExport::Resolve("D:/scene", 4).File == "D:/scene.ply");
    CHECK(isMeters(ModelExport::Resolve("D:/scene", 4)));
    CHECK(isForPrinting(ModelExport::Resolve("D:/scene", 5)));
    // An extension typed under another file type takes the unit of the first type with that extension.
    CHECK(ModelExport::Resolve("D:/scene.ply", 0).File == "D:/scene.ply");
    CHECK(isMeters(ModelExport::Resolve("D:/scene.ply", 0)));
    CHECK(isMeters(ModelExport::Resolve("D:/scene.PLY", 2)));
    CHECK(isForPrinting(ModelExport::Resolve("D:/scene.stl", 0)));
    CHECK(isForPrinting(ModelExport::Resolve("D:/scene.stl", 4)));
    // No file type chosen, or one out of range.
    CHECK(ModelExport::Resolve("D:/scene", -1).File == "D:/scene.glb");
    // OBJ is the last file type; an index past the end chooses it, and a typed .obj keeps its extension.
    CHECK(ModelExport::Resolve("D:/scene", 6).File == "D:/scene.obj");
    CHECK(ModelExport::Resolve("D:/scene", 99).File == "D:/scene.obj");
    CHECK(ModelExport::Resolve("D:/scene.obj", 0).File == "D:/scene.obj");
}

// An OBJ export writes the node in its place in the scene, and the file reads back with the same bounds.
static void TestModelExportObj()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_obj";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* cube = root->CreateChild("cube");
        NodePresets::Apply(*cube, NodePreset::Cube);
        cube->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 2.0f, 0.0f));
        glm::vec3 minimum, maximum;
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));

        const std::string path = (folder / "cube.obj").string();
        const ModelExportResult saved = ModelExport::Save(path, *cube, TextureLibrary());
        CHECK(saved.Succeeded && !saved.HoldsScene && saved.MeshCount == 1);

        const Unique<Node> again = Node::Create("Again");
        const ModelImportResult opened = ModelImport::Load(path, *again, "", nullptr, 1000);
        CHECK(opened.Root != nullptr && opened.MeshCount == 1 && opened.TriangleCount == 12);
        glm::vec3 openedMinimum, openedMaximum;
        if (opened.Root != nullptr && NodeBounds::GetWorldBounds(*opened.Root, openedMinimum, openedMaximum))
        {
            CHECK(NearlyEqual(minimum, openedMinimum));
            CHECK(NearlyEqual(maximum, openedMaximum));
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// The files an export would replace without the file dialog having asked about them.
static void TestModelExportReplaced()
{
    using Names = std::vector<std::string>;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_replaced";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const auto touch = [&](const char* name) {
        std::ofstream(folder / name) << "old";
    };
    const auto replaced = [&](const char* name) {
        return ModelExport::FindReplaced((folder / name).string());
    };

    CHECK(replaced("car.obj").empty());
    touch("car.mtl");
    std::filesystem::create_directory(folder / "car_textures");
    // The model is new, so the library and the images beside it are another program's.
    CHECK((replaced("car.obj") == Names{"car.mtl", "car_textures"}));
    touch("car.obj");
    CHECK(replaced("car.obj").empty()); // Exporting over its own file again

    // The name of the library doesn't come from the name of the model, so it may be another model's.
    touch("#a.obj");
    touch("_a.mtl");
    CHECK((replaced("#a.obj") == Names{"_a.mtl"}));

    touch("car.bin");
    CHECK((replaced("car.gltf") == Names{"car.bin", "car_textures"}));
    touch("car.gltf");
    CHECK(replaced("car.gltf").empty());
    for (const char* name : {"car.glb", "car.stl", "car.ply"})
    {
        CHECK(replaced(name).empty());
    }
    std::filesystem::remove_all(folder);
}

// The two glTF file types of the export dialog.
static void TestModelExportDialogChoiceGltf()
{
    CHECK(ModelExport::Resolve("D:/scene", 1).File == "D:/scene.gltf");
    CHECK(ModelExport::Resolve("D:/scene.gltf", 0).File == "D:/scene.gltf");
    CHECK(ModelExport::Resolve("D:/scene.glb", 1).File == "D:/scene.glb");
    CHECK(ModelExport::Resolve("D:/scene.gltf", 6).File == "D:/scene.gltf");
}

// A scene with nothing to show can't become a shape file: the export fails and the older file stays.
static void TestModelExportNothingToShow()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_nothing";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* cube = root->CreateChild("cube");
        NodePresets::Apply(*cube, NodePreset::Cube);
        cube->GetComponent<MeshComponent>()->SetEnabled(false);

        for (const char* name : {"model.stl", "model.ply", "model.obj"})
        {
            std::ofstream(folder / name, std::ios::binary) << "old";
            const ModelExportResult saved = ModelExport::Save((folder / name).string(), *root, TextureLibrary());
            CHECK(!saved.Succeeded && saved.MeshCount == 0);
            CHECK(std::filesystem::file_size(folder / name) == 3);
        }
        // Nothing is left beside the three old files.
        CHECK(std::distance(std::filesystem::directory_iterator(folder), std::filesystem::directory_iterator()) == 3);
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// A hidden mesh is not written to a shape file and is not counted.
static void TestModelExportHiddenMesh()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_hidden";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        NodePresets::Apply(*root->CreateChild("shown"), NodePreset::Cube);
        Node* hidden = root->CreateChild("hidden");
        NodePresets::Apply(*hidden, NodePreset::Cube);
        hidden->GetComponent<TransformComponent>()->SetPosition(glm::vec3(10.0f, 0.0f, 0.0f));
        hidden->GetComponent<MeshComponent>()->SetEnabled(false);

        for (const char* name : {"model.stl", "model.ply", "model.obj"})
        {
            const std::string path = (folder / name).string();
            const ModelExportResult saved = ModelExport::Save(path, *root, TextureLibrary());
            CHECK(saved.Succeeded && saved.MeshCount == 1);
            const Unique<Node> again = Node::Create("Again");
            CHECK(ModelImport::Load(path, *again, "", nullptr, 1000).TriangleCount == 12);
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

// A Vietnamese folder and file name work for every shape format.
static void TestModelExportUnicodePath()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / u8"ip_xu\u1EA5t m\u1EABu";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        NodePresets::Apply(*root->CreateChild("cube"), NodePreset::Cube);

        for (const char8_t* name : {u8"kh\u1ED1i.stl", u8"kh\u1ED1i.ply", u8"kh\u1ED1i.obj"})
        {
            const std::u8string wide = (folder / name).u8string();
            const std::string path(wide.begin(), wide.end());
            CHECK(ModelExport::Save(path, *root, TextureLibrary()).Succeeded);
            CHECK(std::filesystem::exists(folder / name));
            const Unique<Node> again = Node::Create("Again");
            CHECK(ModelImport::Load(path, *again, "", nullptr, 1000).TriangleCount == 12);
        }
        CHECK(std::filesystem::exists(folder / u8"kh\u1ED1i.mtl"));
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

std::vector<TestCase> GetModelExportTests()
{
    return {
        {"ModelExportNothingToShow", TestModelExportNothingToShow},
        {"ModelExportHiddenMesh", TestModelExportHiddenMesh},
        {"ModelExportUnicodePath", TestModelExportUnicodePath},
        {"ModelExportScene", TestModelExportScene},
        {"ModelExportNode", TestModelExportNode},
        {"ModelExportFileName", TestModelExportFileName},
        {"ModelExportAddExtension", TestModelExportAddExtension},
        {"ModelExportAddExtensionStl", TestModelExportAddExtensionStl},
        {"ModelExportStl", TestModelExportStl},
        {"ModelExportStlSkin", TestModelExportStlSkin},
        {"ModelExportSkinNormals", TestModelExportSkinNormals},
        {"ModelExportSkinNormalsMirrored", TestModelExportSkinNormalsMirrored},
        {"ModelExportSkinNormalsStretched", TestModelExportSkinNormalsStretched},
        {"ModelExportSkinNormalsFlatJoint", TestModelExportSkinNormalsFlatJoint},
        {"ModelExportSkinNormalsBlended", TestModelExportSkinNormalsBlended},
        {"ModelExportSkinNormalsMissingJoint", TestModelExportSkinNormalsMissingJoint},
        {"ModelExportSkinNormalsDisabledSkin", TestModelExportSkinNormalsDisabledSkin},
        {"ModelExportSkinWithoutNormals", TestModelExportSkinWithoutNormals},
        {"ModelExportShapeOnlyReport", TestModelExportShapeOnlyReport},
        {"ModelExportPly", TestModelExportPly},
        {"ModelExportDialogChoice", TestModelExportDialogChoice},
        {"ModelExportObj", TestModelExportObj},
        {"ModelExportReplaced", TestModelExportReplaced},
        {"ModelExportDialogChoiceGltf", TestModelExportDialogChoiceGltf},
    };
}
