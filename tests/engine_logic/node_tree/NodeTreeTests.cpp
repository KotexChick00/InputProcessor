#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>

using namespace CoreEngine;
using namespace Model;

namespace
{
    static MeshData RoundTripTriangle()
    {
        return MakeTriangleScene().Nodes[0].Meshes[0].Data;
    }

    // A tree with a mesh of each kind of material and state, and each kind of light.
    static Unique<Node> MakeNodeTreeToExport(CoreEngine::ITexture* texture)
    {
        const MeshData triangle = RoundTripTriangle();
        Unique<Node> scene = Node::Create("Scene");
        Node* box = scene->CreateChild("box");
        box->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.7f, glm::normalize(glm::vec3(1, 1, 0))), glm::vec3(1, 2, 0.5f));
        box->AddComponent<MeshComponent>(triangle);
        auto& phong = box->AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PhongMaterialData>();
        phong.Diffuse = ColorRGBA(0.2f, 0.4f, 0.6f, 1.0f);
        phong.Specular = ColorRGBA(0.5f, 0.5f, 0.5f);
        phong.Shininess = 64;
        phong.DiffuseTexture = texture;
        Node* group = box->CreateChild("group"); // không có transform: con của nó theo box
        Node* mirrored = group->CreateChild("mirrored");
        mirrored->AddComponent<TransformComponent>(glm::vec3(0, 1, 0), glm::quat(1, 0, 0, 0), glm::vec3(-1, 1, 1));
        mirrored->AddComponent<MeshComponent>(triangle);
        mirrored->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->Diffuse.Alpha = 0.5f;
        auto* blending = mirrored->AddComponent<MeshConfigComponent>();
        blending->DepthOptions.Enabled = true;
        blending->BlendOptions.Enabled = true;
        blending->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        blending->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        blending->CullFaceOptions.Enabled = true;
        Node* quiet = scene->CreateChild("quiet"); // không có material: vẽ bằng màu đỉnh
        quiet->AddComponent<TransformComponent>();
        MeshData colored = triangle;
        colored.Colors.assign(3, ColorRGBA(1, 0, 0));
        quiet->AddComponent<MeshComponent>(colored);
        auto* opaque = quiet->AddComponent<MeshConfigComponent>();
        opaque->DepthOptions.Enabled = true;
        opaque->DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        opaque->CastShadows = false;
        Node* origin = box->CreateChild("origin"); // mesh không có transform được vẽ ở gốc toạ độ, không theo box
        origin->AddComponent<MeshComponent>(triangle);
        Node* sun = scene->CreateChild("sun");
        sun->AddComponent<TransformComponent>()->SetForward({ 1, -2, 0.5f });
        sun->AddComponent<DirectionalLightComponent>(ColorRGBA(1, 0.96f, 0.9f), 0.8f)->CastShadows = true;
        Node* lamps = box->CreateChild("lamps");
        lamps->AddComponent<TransformComponent>(glm::vec3(0, 3, 0), glm::angleAxis(1.2f, glm::vec3(1, 0, 0)));
        lamps->AddComponent<SpotLightComponent>(0.2f, 0.4f, ColorRGBA(0, 1, 0), 7.0f, 1000.0f);
        Node* bulb = scene->CreateChild("bulb");
        bulb->AddComponent<TransformComponent>(glm::vec3(5, 0, 0));
        bulb->AddComponent<PointLightComponent>(ColorRGBA(1, 1, 1), 3.0f, 12.0f);
        return scene;
    }

    // The tree read, written to file and built again.
    static Unique<Node> OpenExported(
        Node& scene, CoreEngine::ITexture* texture, ExportResources& resources, const std::string& file
    )
    {
        const Model::ImportedScene read = Model::NodeTreeReader::Read(scene, [&](CoreEngine::ITexture* wanted) {
            assert(wanted == texture);
            return Model::ImportedTexture{ wanted, (std::filesystem::path(TEST_ASSET_DIR) / "features/textures/texture.png").string(), nullptr, {} };
        });
        assert(read.Warnings.empty() && read.Textures.size() == 1 && read.Nodes[0].Name == "box" && read.Nodes[0].Parent == -1);
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto imported = Model::GltfSceneImporter(&resources).ImportScene(file.c_str(), 1000);
        assert(imported && imported->Warnings.empty());
        Unique<Node> again = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*imported, *again, "opened"));
        return again;
    }

    void TestNodeTreeRoundTrip()
    {
        std::cout << "[RUN] Exporting a Node tree and building it again...\n";
        const auto root = WriteModelFiles("ip_gltf_export", {});
        {
            ExportResources resources;
            CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
            const Unique<Node> scene = MakeNodeTreeToExport(texture);
            const Unique<Node> again = OpenExported(*scene, texture, resources, (root / "scene.glb").string());
            const auto find = [&](const char* name) {
                Node* node = again->FindChild(name, true);
                assert(node);
                return node;
            };

            const auto sameWorld = [&](const Node* node) {
                const glm::mat4 a = node->GetComponent<TransformComponent>()->GetModelMatrix(),
                                b = find(node->GetName().c_str())->GetComponent<TransformComponent>()->GetModelMatrix();
                for (int i = 0; i < 16; ++i)
                    if (!FloatEqual(a[i / 4][i % 4], b[i / 4][i % 4], 1e-5f)) return false;
                return true;
            };
            for (const char* name : {"box", "mirrored", "quiet", "sun", "lamps", "bulb"})
                assert(sameWorld(scene->FindChild(name, true)));
            // "origin" có hai node: node rỗng ở chỗ cũ và node mang mesh ở gốc toạ độ thế giới.
            size_t meshesAtOrigin = 0;
            static_cast<const Node&>(*again).Traverse([&](const Node& node) {
                if (node.GetName() == "origin" && node.HasComponent<MeshComponent>() &&
                    node.GetComponent<TransformComponent>()->GetModelMatrix() == glm::mat4(1))
                    ++meshesAtOrigin;
            });
            assert(meshesAtOrigin == 1);
        }
        std::filesystem::remove_all(root);
        std::cout << "  -> Node tree round trip PASS!\n";
    }

    void TestNodeTreeRoundTripMaterials()
    {
        const auto root = WriteModelFiles("ip_gltf_export", {});
        {
            ExportResources resources;
            CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
            const Unique<Node> scene = MakeNodeTreeToExport(texture);
            const Unique<Node> again = OpenExported(*scene, texture, resources, (root / "scene.glb").string());
            const auto find = [&](const char* name) {
                Node* node = again->FindChild(name, true);
                assert(node);
                return node;
            };

            const auto materialOf = [&](const char* name) {
                return find(name)->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
            };
            const auto configOf = [&](const char* name) {
                return find(name)->GetComponent<MeshConfigComponent>();
            };
            const PhongMaterialData* boxMaterial = materialOf("box");
            assert(
                boxMaterial->Specular.Red == 0.5f && boxMaterial->Shininess == 64 &&
                boxMaterial->Diffuse.Green == 0.4f && boxMaterial->DiffuseTexture && boxMaterial->DoubleSided &&
                !configOf("box")
            );
            assert(
                find("box")->GetComponent<MeshComponent>()->GetMeshData().Positions == RoundTripTriangle().Positions
            );
            assert(
                configOf("mirrored") && configOf("mirrored")->BlendOptions.Enabled &&
                configOf("mirrored")->CullFaceOptions.Enabled && materialOf("mirrored")->Diffuse.Alpha == 0.5f
            );
            assert(
                configOf("quiet") && !configOf("quiet")->CastShadows && !configOf("quiet")->BlendOptions.Enabled &&
                materialOf("quiet")->UseVertexColor
            );
        }
        std::filesystem::remove_all(root);
        std::cout << "  -> Node tree materials PASS!\n";
    }

    void TestNodeTreeRoundTripLights()
    {
        const auto root = WriteModelFiles("ip_gltf_export", {});
        {
            ExportResources resources;
            CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
            const Unique<Node> scene = MakeNodeTreeToExport(texture);
            const Unique<Node> again = OpenExported(*scene, texture, resources, (root / "scene.glb").string());
            const auto find = [&](const char* name) {
                Node* node = again->FindChild(name, true);
                assert(node);
                return node;
            };

            const auto* sunLight = find("sun")->GetComponent<DirectionalLightComponent>();
            assert(
                sunLight && sunLight->Intensity == 0.8f && sunLight->Color.Green == 0.96f &&
                sunLight->Color.Blue == 0.9f && sunLight->CastShadows
            );
            const auto* spotLight = find("lamps")->GetComponent<SpotLightComponent>();
            assert(
                spotLight && spotLight->Range == 1000 && spotLight->Intensity == 7 &&
                spotLight->InnerConeAngle == 0.2f && spotLight->OuterConeAngle == 0.4f && !spotLight->CastShadows
            );
            const auto* pointLight = find("bulb")->GetComponent<PointLightComponent>();
            assert(pointLight && pointLight->Range == 12 && pointLight->Intensity == 3);
        }
        std::filesystem::remove_all(root);
        std::cout << "  -> Node tree lights PASS!\n";
    }

void TestNodeTreeReaderWarnings() {
    std::cout << "[RUN] Reporting what a Node tree export leaves out...\n";
    ConfiguredTexture unknown;
    const Unique<Node> scene = Node::Create("Scene");
    Node* eye = scene->CreateChild("eye");
    eye->AddComponent<CameraComponent>();
    eye->GetActor().DisableComponent<CameraComponent>();
    scene->CreateChild("sky")->AddComponent<SkyboxComponent>();
    scene->CreateChild("logic")->AddComponent<ScriptComponent>();
    scene->CreateChild("actor")->AddComponent<AnimatorComponent>();
    Node* hidden = scene->CreateChild("hidden");
    hidden->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
    hidden->GetActor().DisableComponent<MeshComponent>();
    Node* dark = scene->CreateChild("dark");
    dark->AddComponent<PointLightComponent>();
    dark->GetActor().DisableComponent<PointLightComponent>();
    Node* painted = scene->CreateChild("painted");
    painted->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
    painted->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->DiffuseTexture = &unknown;

    const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    assert(read.Nodes.size() == 7 && read.CountMeshes() == 2 && read.Warnings.size() == 5);
    for (const char* name : {"'eye'", "'sky'", "'logic'", "'actor'", "'painted'"}) assert(HasWarning(read, name));
    assert(
        !read.Nodes[4].IsVisible && !read.Nodes[5].IsVisible && read.Nodes[6].IsVisible
    ); // hidden, dark: ghi là node ẩn
    assert(
        !read.Nodes[0].Camera && read.Nodes[5].Lights.size() == 1 && read.Textures.empty() &&
        !read.Nodes[6].Meshes[0].Material.BaseColorTexture
    );
    std::cout << "  -> Node tree warnings PASS!\n";
}

// Node gốc thường rỗng và không được xuất. Có thứ gì trên nó thì không được mất trong im lặng.
void TestNodeTreeReaderRoot() {
    std::cout << "[RUN] Reading what the root Node itself carries...\n";
    const auto read = [](const Node& root) { return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); }); };
    const Unique<Node> scene = Node::Create("Scene");
    scene->CreateChild("child")->AddComponent<TransformComponent>(glm::vec3(1, 0, 0));
    assert(read(*scene).Nodes.size() == 1 && read(*scene).Warnings.empty());

    scene->AddComponent<SkyboxComponent>();
    assert(read(*scene).Nodes.size() == 1 && read(*scene).Warnings.size() == 1 && HasWarning(read(*scene), "'Scene'"));

    // Transform của gốc dời mọi node con, nên gốc phải thành một node của file.
    scene->AddComponent<TransformComponent>(glm::vec3(0, 5, 0));
    scene->AddComponent<PointLightComponent>();
    const Model::ImportedScene moved = read(*scene);
    assert(moved.Nodes.size() == 2 && moved.Nodes[0].Name == "Scene" && moved.Nodes[0].Position.y == 5 && moved.Nodes[0].Lights.size() == 1);
    assert(moved.Nodes[1].Name == "child" && moved.Nodes[1].Parent == 0 && moved.Warnings.size() == 1);
    std::cout << "  -> Root Node PASS!\n";
}

// Component bị tắt được ghi là ẩn. glTF ẩn cả node con còn engine thì không, nên có khi nó phải ra một node riêng.
void TestNodeTreeVisibility()
{
    std::cout << "[RUN] Exporting disabled components as hidden nodes...\n";
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const MeshData triangle = MakeTriangleScene().Nodes[0].Meshes[0].Data;
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const auto addMesh = [&](Node& parent, const char* name, bool isEnabled) {
        Node* node = parent.CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3));
        node->AddComponent<MeshComponent>(triangle);
        if (!isEnabled) node->GetActor().DisableComponent<MeshComponent>();
        return node;
    };
    const auto addLamp = [&](Node* node) { // một đèn bị tắt
        node->AddComponent<PointLightComponent>();
        node->GetActor().DisableComponent<PointLightComponent>();
    };
    const Unique<Node> scene = Node::Create("Scene");
    addMesh(*addMesh(*scene, "gone", false), "goneChild", false);  // cả cây con bị ẩn: cờ nằm ở node trên cùng
    addMesh(*addMesh(*scene, "mixed", false), "mixedChild", true); // node con còn hiện
    addLamp(addMesh(*scene, "lit", true));                         // mesh còn hiện, đèn bị tắt
    Node* both = addMesh(*scene, "both", false);
    addLamp(both);
    Node* origin = both->CreateChild("origin"); // không có transform: nằm ở gốc toạ độ, không theo "both"
    origin->AddComponent<MeshComponent>(triangle);
    origin->GetActor().DisableComponent<MeshComponent>();

    const Model::ImportedScene source = read(*scene);
    assert(source.Warnings.empty() && source.CountMeshes() == 7 && source.Nodes.size() == 10);
    const auto isHidden = [&](size_t index) { // của node hoặc của một node cha
        for (int i = static_cast<int>(index); i >= 0; i = source.Nodes[static_cast<size_t>(i)].Parent)
            if (!source.Nodes[static_cast<size_t>(i)].IsVisible) return true;
        return false;
    };
    size_t shown = 0, flags = 0;
    for (size_t i = 0; i < source.Nodes.size(); ++i)
    {
        if (!isHidden(i)) shown += source.Nodes[i].Meshes.size() + source.Nodes[i].Lights.size();
        flags += source.Nodes[i].IsVisible ? 0 : 1;
    }
    assert(shown == 2 && flags == 5); // gone, phần ẩn của mixed và của lit, both, origin

    const std::string file = (folder / "hidden.glb").string();
    assert(Model::GltfSceneExporter().ExportScene(source, file.c_str()));
    const GltfDocument document = GltfReader::ReadFile(file);
    assert(document.ExtensionsRequired.empty());
    const std::vector<std::string>& used = document.ExtensionsUsed;
    assert(std::find(used.begin(), used.end(), "KHR_node_visibility") != used.end());
    assert(std::find(used.begin(), used.end(), "KHR_lights_punctual") != used.end());
    const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(opened && opened->Warnings.empty());
    const Unique<Node> copyRoot = Node::Create("Copy");
    const Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
    std::vector<std::pair<bool, glm::vec3>> before, after; // mỗi mesh và đèn: bật hay tắt, và chỗ của nó
    const auto collect = [](const Node& tree, std::vector<std::pair<bool, glm::vec3>>& result) {
        tree.Traverse([&](const Node& node) {
            const auto* transform = node.GetComponent<TransformComponent>();
            const glm::vec3 position = transform ? transform->GetWorldPosition() : glm::vec3(0);
            if (const auto* mesh = node.GetComponent<MeshComponent>()) result.emplace_back(mesh->IsEnabled(), position);
            if (const auto* lamp = node.GetComponent<PointLightComponent>())
                result.emplace_back(lamp->IsEnabled(), position);
        });
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return a.first != b.first ? a.first < b.first : a.second.x < b.second.x;
        });
    };
    collect(*scene, before);
    collect(*copy, after);
    assert(before.size() == 9 && before == after);
    const Model::ImportedScene again = read(*copyRoot); // xuất lại không thêm node nào nữa ("ROOT" là của importer)
    assert(again.Warnings.empty() && again.Nodes.size() == source.Nodes.size() + 1);
    ECS::Shutdown();
    std::cout << "  -> Disabled components PASS!\n";
}

// Trạng thái vẽ mà glTF không ghi được phải được báo.
void TestNodeTreeReaderRenderStates() {
    std::cout << "[RUN] Reporting the render states a Node tree export leaves out...\n";
    const auto countWarnings = [](const std::function<void(MeshConfigComponent&, PhongMaterialData&)>& change) {
        const Unique<Node> scene = Node::Create("Scene");
        Node* node = scene->CreateChild("glass");
        node->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
        auto* config = node->AddComponent<MeshConfigComponent>();
        config->DepthOptions.Enabled = true;
        config->DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        change(*config, *node->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>());
        const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
        assert(read.Warnings.empty() || HasWarning(read, "'glass'"));
        return read.Warnings.size();
    };
    const auto blend = [](MeshConfigComponent& config) {
        config.BlendOptions.Enabled = true;
        config.BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config.BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadOnly;
    };
    // Đúng những trạng thái ModelNodeBuilder đặt khi mở lại file.
    const size_t asOpened = countWarnings([](auto&, auto&) {});
    const size_t transparent = countWarnings([&](auto& config, auto&) { blend(config); });
    const size_t culled = countWarnings([](auto& config, auto& material) { config.CullFaceOptions.Enabled = true; config.CastShadows = false; material.AlphaCutoff = 0.5f; });

    const size_t noDepthTest = countWarnings([](auto& config, auto&) { config.DepthOptions.Enabled = false; });
    const size_t noDepthWrite = countWarnings([](auto& config, auto&) { config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadOnly; });
    const size_t otherDepthFunction = countWarnings([](auto& config, auto&) { config.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Always; });
    const size_t stencil = countWarnings([](auto& config, auto&) { config.StencilOptions.Enabled = true; });
    const size_t drawOrder = countWarnings([](auto& config, auto&) { config.RenderOrder = 2; });
    const size_t frontCulled = countWarnings([](auto& config, auto&) { config.CullFaceOptions.Enabled = true; config.CullFaceOptions.CullFaceMode = CoreEngine::CullFaceMode::Front; });
    const size_t additive = countWarnings([&](auto& config, auto&) { blend(config); config.BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::One; });
    const size_t cutoffAndBlend = countWarnings([&](auto& config, auto& material) { blend(config); material.AlphaCutoff = 0.5f; });

    assert(asOpened == 0);
    assert(transparent == 0);
    assert(culled == 0);
    assert(noDepthTest == 1);
    assert(noDepthWrite == 1);
    assert(otherDepthFunction == 1);
    assert(stencil == 1);
    assert(drawOrder == 1);
    assert(frontCulled == 1);
    assert(additive == 1);
    assert(cutoffAndBlend == 1);
    std::cout << "  -> Render states PASS!\n";
}

// Chỉ một node: nó giữ đúng chỗ trong cảnh, còn node anh em và nội dung của node cha không được xuất.
void TestNodeTreeSingleNode()
{
    std::cout << "[RUN] Reading a single node of a Node tree...\n";
    const auto readNode = [](const Node& node) {
        return Model::NodeTreeReader::Read(node, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const MeshData triangle = MakeTriangleScene().Nodes[0].Meshes[0].Data;
    const auto addMesh = [&](Node& parent, const char* name) {
        Node* node = parent.CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.4f, glm::vec3(0, 0, 1)));
        node->AddComponent<MeshComponent>(triangle);
        return node;
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* model = scene->CreateChild("model"); // transform đơn vị: không cần có trong file
    model->AddComponent<TransformComponent>();
    Node* rig = addMesh(*model, "rig");
    rig->GetComponent<TransformComponent>()->SetScale(glm::vec3(1, 3, 1)); // làm xiên các node con đã xoay
    Node* group = rig->CreateChild("group");                               // không có transform
    Node* arm = addMesh(*group, "arm");
    addMesh(*arm, "hand");
    addMesh(*group, "sibling");
    const auto controller = std::make_shared<AnimatorController>("arm");
    const auto clip = controller->CreateClip("wave");
    clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {4, 5, 6}); // so với rig, không phải với cảnh
    controller->AddState("wave", clip);
    arm->AddComponent<AnimatorComponent>(controller)->SetPlayOnStart(false);

    const Model::ImportedScene read = readNode(*arm);
    assert(read.Warnings.empty() && read.Nodes.size() == 3 && read.CountMeshes() == 2);
    assert(read.Nodes[0].Name == "rig" && read.Nodes[0].Parent == -1 && read.Nodes[0].Meshes.empty());
    assert(read.Nodes[1].Name == "arm" && read.Nodes[1].Parent == 0 && read.Nodes[2].Parent == 1);
    assert(read.Animations.size() == 1 && read.Animations[0].Channels[0].Node == 1);
    const Unique<Node> copyRoot = Node::Create("Copy");
    const Node* copy = Model::ModelNodeBuilder::Build(read, *copyRoot);
    const auto sameWorld = [&](const char* name) {
        const glm::mat4 a = scene->FindChild(name, true)->GetComponent<TransformComponent>()->GetModelMatrix();
        const glm::mat4 b = copyRoot->FindChild(name, true)->GetComponent<TransformComponent>()->GetModelMatrix();
        for (int column = 0; column < 4; ++column)
        {
            if (glm::length(a[column] - b[column]) > 1e-5f) return false;
        }
        return true;
    };
    assert(sameWorld("arm") && sameWorld("hand"));
    PoseModel(*arm, "wave", 0);
    PoseModel(*copy, "wave", 0);
    assert(sameWorld("arm") && sameWorld("hand"));

    // Clip của node cha cũng làm node này chuyển động, nhưng không được xuất cùng.
    const auto parentController = std::make_shared<AnimatorController>("rig");
    rig->AddComponent<AnimatorComponent>(parentController);
    const Model::ImportedScene moved = readNode(*arm);
    assert(moved.Nodes.size() == 3 && moved.Warnings.size() == 1 && HasWarning(moved, "'rig'"));

    // Node không có transform: con của nó theo rig, còn mesh của chính nó ở gốc toạ độ.
    group->AddComponent<MeshComponent>(triangle);
    const Model::ImportedScene grouped = readNode(*group);
    assert(grouped.Nodes.size() == 6 && grouped.CountMeshes() == 4 && grouped.Nodes[2].Parent == -1);
    assert(grouped.Nodes[1].Meshes.empty() && grouped.Nodes[2].Meshes.size() == 1);

    assert(readNode(*scene).Nodes.size() == 7 && readNode(*scene).Nodes[0].Name == "model");
    ECS::Shutdown();
    std::cout << "  -> Single node PASS!\n";
}
}

std::vector<TestCase> GetNodeTreeTests()
{
    return {
        {"NodeTreeRoundTrip", TestNodeTreeRoundTrip},
        {"NodeTreeRoundTripMaterials", TestNodeTreeRoundTripMaterials},
        {"NodeTreeRoundTripLights", TestNodeTreeRoundTripLights},
        {"NodeTreeReaderWarnings", TestNodeTreeReaderWarnings},
        {"NodeTreeReaderRoot", TestNodeTreeReaderRoot},
        {"NodeTreeVisibility", TestNodeTreeVisibility},
        {"NodeTreeReaderRenderStates", TestNodeTreeReaderRenderStates},
        {"NodeTreeSingleNode", TestNodeTreeSingleNode},
    };
}
