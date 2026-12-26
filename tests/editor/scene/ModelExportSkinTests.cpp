#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"
#include <Model/NodeTreeReader.hpp>

using namespace CoreEngine;
using namespace Editor;

// -----------------------------------------------------------------------------
// ModelExport (File > Export Scene)
// -----------------------------------------------------------------------------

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

std::vector<TestCase> GetModelExportSkinTests()
{
    return {
        {"ModelExportStlSkin", TestModelExportStlSkin},
        {"ModelExportSkinNormals", TestModelExportSkinNormals},
        {"ModelExportSkinNormalsMirrored", TestModelExportSkinNormalsMirrored},
        {"ModelExportSkinNormalsStretched", TestModelExportSkinNormalsStretched},
        {"ModelExportSkinNormalsFlatJoint", TestModelExportSkinNormalsFlatJoint},
        {"ModelExportSkinNormalsBlended", TestModelExportSkinNormalsBlended},
        {"ModelExportSkinNormalsMissingJoint", TestModelExportSkinNormalsMissingJoint},
        {"ModelExportSkinNormalsDisabledSkin", TestModelExportSkinNormalsDisabledSkin},
        {"ModelExportSkinWithoutNormals", TestModelExportSkinWithoutNormals},
    };
}
