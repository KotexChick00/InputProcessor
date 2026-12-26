#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

// World positions of the mesh of a node.
static std::vector<glm::vec3> GetWorldPositions(const Node& node)
{
    std::vector<glm::vec3> result;
    const MeshComponent* mesh = node.GetComponent<MeshComponent>();
    const TransformComponent* transform = node.GetComponent<TransformComponent>();
    if (mesh == nullptr || transform == nullptr)
    {
        return result;
    }
    for (const glm::vec3& position : mesh->GetMeshData().Positions)
    {
        result.push_back(glm::vec3(transform->GetModelMatrix() * glm::vec4(position, 1.0f)));
    }
    return result;
}

static void TestModelImport()
{
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    const std::string lights = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/lights.gltf").string();

    // The name of a model comes from its file name, also with non-ASCII characters.
    CHECK(ModelImport::GetModelName("D:/models/hero.glb") == "hero");
    CHECK(ModelImport::GetModelName("hero.final.fbx") == "hero.final");
    CHECK(ModelImport::GetModelName("D:/models/m\xC3\xB4 h\xC3\xACnh.obj") == "m\xC3\xB4 h\xC3\xACnh");
    CHECK(ModelImport::GetModelName("") == "Model");

    {
        Unique<Node> root = Node::Create("Scene");
        const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();

        // A model goes under the parent with the given name (or the file's name).
        const ModelImportResult first = ModelImport::Load(file, *root, "hero", nullptr, 1000);
        CHECK(first.Root != nullptr && first.Root->GetName() == "hero" && first.Root->GetParent() == root.get());
        CHECK(first.MeshCount == 1 && first.NodeCount >= 1 && !first.Flattened);
        CHECK(first.VertexCount == 3 && first.TriangleCount == 1); // triangle.gltf: one triangle
        CHECK(ECS::EntityManager::GetInstance().GetAliveCount() >= alive + first.NodeCount);
        const ModelImportResult second = ModelImport::Load(file, *root, "", nullptr, 1000);
        CHECK(second.Root != nullptr && second.Root->GetName() == "triangle");
        CHECK(second.VertexCount == 3 && second.TriangleCount == 1);
        CHECK(root->GetChildCount() == 2); // Models add up: a character plus what is around it

        // The imported meshes are in the scene: the editor can frame them.
        glm::vec3 minimum;
        glm::vec3 maximum;
        CHECK(NodeBounds::GetWorldBounds(*first.Root, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(2.0f, 3.0f, 4.0f)) && NearlyEqual(maximum, glm::vec3(4.0f, 5.0f, 4.0f)));

        // Too many entities for the limit: one merged node.
        const ModelImportResult merged = ModelImport::Load(lights, *root, "merged", nullptr, 2);
        CHECK(merged.Root != nullptr && merged.Flattened && merged.NodeCount == 1 + merged.Root->GetChildCount());
        CHECK(root->GetChildCount() == 3);

        // Files that can't be read leave the scene as it was.
        const size_t children = root->GetChildCount();
        const size_t entities = ECS::EntityManager::GetInstance().GetAliveCount();
        CHECK(
            ModelImport::Load(
                (std::filesystem::path(TEST_ASSET_DIR) / "features/glb/missing.glb").string(), *root, "x", nullptr, 1000
            )
                .Root == nullptr
        );
        CHECK(
            ModelImport::Load(
                (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/invalid.gltf").string(),
                *root,
                "x",
                nullptr,
                1000
            )
                .Root == nullptr
        );
        CHECK(ModelImport::Load("", *root, "x", nullptr, 1000).Root == nullptr);
        CHECK(root->GetChildCount() == children && ECS::EntityManager::GetInstance().GetAliveCount() == entities);

        // Deleting the model removes its whole tree.
        root->DestroyChild(first.Root);
        CHECK(root->GetChildCount() == 2);
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// ModelImport: one sample file per format (tests/assets/models/<format>/)
// -----------------------------------------------------------------------------

static void TestModelImportFormats()
{
    struct Sample
    {
        const char* File;
        size_t Nodes;
        size_t Meshes;
        size_t Vertices;
        size_t Triangles;
    };

    // Counts of the node tree the importer builds for each file; a change here means the import of that format changed.
    const Sample samples[] = {
        {"glb/TestCharacter.glb", 18, 15, 384, 192},
        {"gltf/Fox.gltf", 27, 1, 1728, 576},
        {"fbx/Wolf_One_fbx7.4_binary.fbx",
         71,
         5,
         23792,
         11776}, // 23552 in the file: MeshTangentGenerator splits 240 on mirrored texture seams
        {"fbx/spider.fbx", 23, 19, 4104, 1368}, // 1 node for its camera
        {"fbx/cubes_with_mirroring_and_pivot.fbx", 12, 4, 840, 420},
        {"obj/spider.obj", 20, 19, 1174, 1368}, // vertices shared, then split on mirrored texture seams
        {"dae/cube_with_2UVs.DAE", 3, 1, 36, 12},
        {"3ds/fels.3ds", 2, 1, 2304, 768},
        {"3ds/cube_with_diffuse_texture.3DS", 2, 1, 36, 12},
        {"stl/Spider_binary.stl", 1, 1, 4104, 1368},
        {"ply/cube_uv.ply", 1, 1, 24, 12},
    };

    Unique<Node> root = Node::Create("Scene");
    const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();
    for (const Sample& sample : samples)
    {
        const std::string path = (std::filesystem::path(TEST_ASSET_DIR) / "models" / sample.File).string();
        const ModelImportResult result = ModelImport::Load(path, *root, "", nullptr, 100000);
        CHECK(result.Root != nullptr);
        CHECK(!result.Flattened);
        CHECK(result.NodeCount == sample.Nodes);
        CHECK(result.MeshCount == sample.Meshes);
        CHECK(result.VertexCount == sample.Vertices);
        CHECK(result.TriangleCount == sample.Triangles);
        CHECK(result.LoadMilliseconds > 0.0);
    }

    // The same spider in three formats has the same triangles (OBJ and FBX keep its 19 meshes, STL has no materials).
    // Only the engine's OBJ importer merges the corners that share a vertex.
    const auto spider = [&root](const char* file) {
        return ModelImport::Load(
            (std::filesystem::path(TEST_ASSET_DIR) / "models" / file).string(), *root, "", nullptr, 100000
        );
    };
    const ModelImportResult fbx = spider("fbx/spider.fbx");
    const ModelImportResult obj = spider("obj/spider.obj");
    const ModelImportResult stl = spider("stl/Spider_binary.stl");
    CHECK(fbx.VertexCount == stl.VertexCount && obj.VertexCount < fbx.VertexCount);
    CHECK(fbx.TriangleCount == obj.TriangleCount && obj.TriangleCount == stl.TriangleCount);
    CHECK(fbx.MeshCount == obj.MeshCount && stl.MeshCount == 1);

    CHECK(root->GetChildCount() == std::size(samples) + 3);
    CHECK(ECS::EntityManager::GetInstance().GetAliveCount() > alive);
    root.reset();
    ECS::Shutdown();
}

// The normal map of a material is reported too, so the Inspector shows its file.
static void TestModelImportNormalTexture()
{
    {
        Unique<Node> root = Node::Create("Scene");
        FakeResources resources;
        const ModelImportResult result = ModelImport::Load(
            (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/normal_map.gltf").string(),
            *root,
            "",
            &resources,
            1000
        );
        CHECK(result.Root != nullptr && result.Textures.size() == 1);
        if (result.Textures.size() == 1)
        {
            CHECK(result.Textures[0].Texture == &resources.Texture);
            CHECK(std::filesystem::path(result.Textures[0].Origin.Source).filename() == "normal_tilt.png");
        }
    }
    ECS::Shutdown();
}

// File > Open Model reports the textures of the materials and where each came from (shown by the Inspector).
static void TestModelImportTextures()
{
    const auto asset = [](const char* name) {
        return (std::filesystem::path(TEST_ASSET_DIR) / name).string();
    };
    {
        Unique<Node> root = Node::Create("Scene");
        FakeResources resources;

        // A texture file next to the model: the path it was loaded from
        const ModelImportResult textured =
            ModelImport::Load(asset("features/gltf/textured.gltf"), *root, "", &resources, 1000);
        CHECK(textured.Root != nullptr && textured.Textures.size() == 1);
        if (textured.Textures.size() == 1)
        {
            CHECK(textured.Textures[0].Texture == &resources.Texture);
            CHECK(std::filesystem::path(textured.Textures[0].Origin.Source).filename() == "texture.png");
            CHECK(std::filesystem::exists(std::filesystem::path(textured.Textures[0].Origin.Source)));
            CHECK(resources.Files.size() == 1 && resources.Files[0] == textured.Textures[0].Origin.Source);
        }

        // An image embedded in the model: a label ("embedded image 0"), not a file
        const ModelImportResult embedded =
            ModelImport::Load(asset("features/glb/embedded.glb"), *root, "", &resources, 1000);
        CHECK(embedded.Root != nullptr && embedded.Textures.size() == 1 && resources.FromMemoryCount == 1);
        if (embedded.Textures.size() == 1)
        {
            CHECK(embedded.Textures[0].Texture == &resources.Texture);
            const std::string& label = embedded.Textures[0].Origin.Source;
            CHECK(label == "embedded image 0");
            // No character a file name can't have: the file field of the property grid refuses them
            CHECK(label.find_first_of("\\/:*?\"<>|") == std::string::npos);
        }

        // Materials sharing a texture list it once
        const ModelImportResult shared =
            ModelImport::Load(asset("features/glb/shared-image.glb"), *root, "", &resources, 1000);
        CHECK(shared.Root != nullptr && shared.Textures.size() == 1);

        // Nothing to report without textures, or without a resource manager (they are skipped)
        CHECK(ModelImport::Load(asset("features/gltf/triangle.gltf"), *root, "", &resources, 1000).Textures.empty());
        const ModelImportResult skipped =
            ModelImport::Load(asset("features/gltf/textured.gltf"), *root, "", nullptr, 1000);
        CHECK(skipped.Root != nullptr && skipped.Textures.empty());

        // The registered sources are what the material inspector shows
        TextureLibrary library;
        for (const auto& [texture, origin] : textured.Textures)
        {
            library.Register(texture, origin);
        }
        Node* meshNode = nullptr;
        textured.Root->Traverse([&](Node& node) {
            if (meshNode == nullptr && node.HasComponent<MeshMaterialComponent>())
            {
                meshNode = &node;
            }
        });
        CHECK(meshNode != nullptr);
        if (meshNode != nullptr)
        {
            const PbrMaterialData* material =
                meshNode->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
            CHECK(material != nullptr && material->BaseColorTexture == &resources.Texture);
            CHECK(
                material != nullptr &&
                std::filesystem::path(library.GetPath(material->BaseColorTexture)).filename() == "texture.png"
            );
        }
    }
    ECS::Shutdown();
}

static void TestModelImportWarnings()
{
    Unique<Node> root = Node::Create("Scene");
    const auto load = [&root](const char* file) {
        return ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / file).string(), *root, "", nullptr, 100000);
    };
    const std::vector<std::string> warnings = load("models/gltf/Fox.gltf").Warnings;
    CHECK(warnings.empty()); // its skin is read
    CHECK(load("features/gltf/triangle.gltf").Warnings.empty());
}

// -----------------------------------------------------------------------------
// The editor tools on a model imported as a Node tree
// -----------------------------------------------------------------------------

static void TestEditorToolsOnImportedModel()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    Model::AssimpSceneImporter importer(nullptr);
    std::unique_ptr<Model::ImportedScene> scene = importer.ImportScene(file.c_str(), 1000);
    CHECK(scene != nullptr);
    if (scene == nullptr)
    {
        return;
    }

    {
        Unique<Node> root = Node::Create("Scene");
        Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "triangle");
        CHECK(model != nullptr && model->GetParent() == root.get());

        Node* meshNode = nullptr;
        model->Traverse([&](Node& node) {
            if (meshNode == nullptr && node.HasComponent<MeshComponent>())
            {
                meshNode = &node;
            }
        });
        CHECK(
            meshNode != nullptr && meshNode->HasComponent<TransformComponent>() &&
            meshNode->HasComponent<MeshMaterialComponent>()
        );
        if (meshNode == nullptr)
        {
            return;
        }

        // Look at the triangle from the front (it lies in the plane z = 4, between (2,3) and (4,5)).
        const std::vector<glm::vec3> corners = GetWorldPositions(*meshNode);
        CHECK(corners.size() == 3);
        const glm::vec3 centroid = (corners[0] + corners[1] + corners[2]) / 3.0f;
        const Node* cameraNode = MakeCamera(*root, centroid + glm::vec3(0, 0, 16), centroid, 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        // Picking finds the mesh node, not the model root, and misses the empty space around it.
        CHECK(ViewportPicker::Pick(*root, camera, ToScreen(camera, centroid, viewport), viewport) == meshNode);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);

        // The bounds of the model root cover the mesh below it; a mesh node has its own.
        SelectionBoundsGizmo bounds;
        bounds.Create(RendererConfiguration());
        const MeshComponent& boundsMesh = *GetEditorMeshes().front();
        bounds.Update(model, camera, viewport);
        CHECK(boundsMesh.IsEnabled() && boundsMesh.GetVertexCount() > 0 && boundsMesh.GetVertexCount() % 8 == 0);
        bounds.Update(meshNode, camera, viewport);
        CHECK(boundsMesh.IsEnabled());

        // The handles follow a node inside the imported tree; dragging moves it in world space.
        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        TransformComponent* transform = meshNode->GetComponent<TransformComponent>();
        const glm::vec3 start = transform->GetWorldPosition();
        const float size = TransformGizmo::GetScreenScale(camera, start);
        const glm::vec2 grab =
            (ToScreen(camera, start, viewport) + ToScreen(camera, start + glm::vec3(size, 0, 0), viewport)) * 0.5f;
        gizmo.Update(meshNode, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab));
        gizmo.Drag(ToScreen(camera, start + glm::vec3(2.0f, 0, 0), viewport), false);
        CHECK(NearlyEqual(transform->GetWorldPosition(), start + glm::vec3(2.0f - size * 0.5f, 0, 0), 5e-3f));
        gizmo.EndDrag();

        // Deleting the model leaves no entity of its own behind (only the editor actors stay).
        const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();
        root->DestroyChild(model);
        CHECK(ECS::EntityManager::GetInstance().GetAliveCount() < alive);
        gizmo.Update(nullptr, camera, grab, viewport);
        CHECK(CountEnabledEditorMeshes() == 1); // Only the selection box (it isn't updated here)
    }
    ECS::Shutdown();
}

static void TestModelImportChooseScene()
{
    const Unique<Node> root = Node::Create("Scene");
    const std::string path = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/scenes.gltf").string();
    const auto wait = std::chrono::milliseconds(400);
    const ModelImportResult chosen =
        ModelImport::Load(path, *root, "", nullptr, 1000, [&](const std::vector<std::string>& names, size_t) {
            std::this_thread::sleep_for(wait);
            return std::optional<size_t>(names.size() - 1);
        });
    CHECK(chosen.Root != nullptr && chosen.MeshCount == 3 && !chosen.Cancelled);
    CHECK(chosen.LoadMilliseconds < static_cast<double>(wait.count())); // the time the user takes isn't load time

    const size_t before = root->GetChildren().size();
    const ModelImportResult cancelled = ModelImport::Load(
        path, *root, "", nullptr, 1000, [](const std::vector<std::string>&, size_t) { return std::optional<size_t>(); }
    );
    CHECK(cancelled.Root == nullptr && cancelled.Cancelled && root->GetChildren().size() == before);
    CHECK(ModelImport::Load(path, *root, "", nullptr, 1000).MeshCount == 2); // nobody to ask: the file's default scene
    CHECK(!ModelImport::Load("missing.gltf", *root, "", nullptr, 1000).Cancelled);
}

// Each model opened has its own skin: the joints of one move nothing of the other.
static void TestModelImportSkin()
{
    const std::string fox = (std::filesystem::path(TEST_ASSET_DIR) / "features/khronos/Fox/Fox.glb").string();
    {
        const Unique<Node> root = Node::Create("Scene");
        const ModelImportResult first = ModelImport::Load(fox, *root, "first", nullptr, 10000);
        const ModelImportResult second = ModelImport::Load(fox, *root, "second", nullptr, 10000);
        CHECK(first.Root != nullptr && second.Root != nullptr);
        if (first.Root == nullptr || second.Root == nullptr)
        {
            return;
        }

        const auto findSkin = [](Node& model) {
            const Skin* found = nullptr;
            model.Traverse([&found](const Node& node) {
                if (const SkinnedMeshComponent* mesh = node.GetComponent<SkinnedMeshComponent>())
                {
                    found = mesh->GetSkin().get();
                }
            });
            return found;
        };
        CHECK(findSkin(*first.Root) != nullptr && findSkin(*second.Root) != nullptr);
        CHECK(findSkin(*first.Root) != findSkin(*second.Root));

        glm::vec3 firstLow;
        glm::vec3 firstHigh;
        glm::vec3 secondLow;
        glm::vec3 secondHigh;
        CHECK(NodeBounds::GetWorldBounds(*first.Root, firstLow, firstHigh));
        CHECK(NodeBounds::GetWorldBounds(*second.Root, secondLow, secondHigh));

        // The joint highest in the first model, twice as large
        Node* joint = nullptr;
        first.Root->Traverse([&joint](Node& node) {
            if (joint == nullptr && node.HasComponent<JointComponent>())
            {
                joint = &node;
            }
        });
        CHECK(joint != nullptr);
        if (joint == nullptr)
        {
            return;
        }
        joint->GetComponent<TransformComponent>()->SetScale(glm::vec3(2));

        glm::vec3 low;
        glm::vec3 high;
        CHECK(NodeBounds::GetWorldBounds(*first.Root, low, high));
        CHECK(!NearlyEqual(high - low, firstHigh - firstLow));
        CHECK(NodeBounds::GetWorldBounds(*second.Root, low, high));
        CHECK(NearlyEqual(low, secondLow) && NearlyEqual(high, secondHigh));
    }
    ECS::Shutdown();
}

std::vector<TestCase> GetModelImportTests()
{
    return {
        {"ModelImport", TestModelImport},
        {"ModelImportFormats", TestModelImportFormats},
        {"ModelImportTextures", TestModelImportTextures},
        {"ModelImportNormalTexture", TestModelImportNormalTexture},
        {"ModelImportWarnings", TestModelImportWarnings},
        {"ModelImportChooseScene", TestModelImportChooseScene},
        {"EditorToolsOnImportedModel", TestEditorToolsOnImportedModel},
        {"ModelImportSkin", TestModelImportSkin},
    };
}
