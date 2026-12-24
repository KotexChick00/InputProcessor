#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include "TestResources.hpp"
#include <Model/Importers/AssimpModelImporter/AssimpAnimationReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <assimp/scene.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <vector>

namespace
{
    // Một tam giác, và node "arm" đi từ (0, 0, 0) tới (0, 2, 0) trong một giây.
    const char* const AnimationDae = R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><unit meter="1"/><up_axis>Y_UP</up_axis></asset>
<library_geometries><geometry id="g"><mesh>
<source id="p"><float_array id="pa" count="9">0 0 0 1 0 0 0 1 0</float_array><technique_common>
<accessor source="#pa" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_animations><animation id="a" name="wave">
<source id="in"><float_array id="ina" count="2">0 1</float_array><technique_common><accessor source="#ina" count="2"><param name="TIME" type="float"/></accessor></technique_common></source>
<source id="out"><float_array id="outa" count="6">0 0 0 0 2 0</float_array><technique_common><accessor source="#outa" count="2" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<source id="ip"><Name_array id="ipa" count="2">LINEAR LINEAR</Name_array><technique_common><accessor source="#ipa" count="2"><param name="INTERPOLATION" type="name"/></accessor></technique_common></source>
<sampler id="sm"><input semantic="INPUT" source="#in"/><input semantic="OUTPUT" source="#out"/><input semantic="INTERPOLATION" source="#ip"/></sampler>
<channel source="#sm" target="arm/location"/>
</animation></library_animations>
<library_visual_scenes><visual_scene id="s">
<node id="tri" name="tri"><instance_geometry url="#g"/></node>
<node id="arm" name="arm"><translate sid="location">0 0 0</translate></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene>
</COLLADA>
)";

    std::unique_ptr<Model::ImportedScene> ImportText(const char* text, size_t maxEntities)
    {
        const auto root = WriteModelFiles("ip_assimp_animation", {{"wave.dae", text}});
        auto scene = Model::AssimpSceneImporter(nullptr).ImportScene((root / "wave.dae").string().c_str(), maxEntities);
        std::filesystem::remove_all(root);
        assert(scene);
        return scene;
    }

    // Channel của một thuộc tính; dừng test khi clip không có.
    const Model::ImportedAnimationChannel& Channel(
        const Model::ImportedAnimation& animation, int node, Model::AnimatedProperty property
    )
    {
        for (const Model::ImportedAnimationChannel& channel : animation.Channels)
        {
            if (channel.Node == node && channel.Property == property)
            {
                return channel;
            }
        }
        assert(false && "the animation has no such channel");
        std::abort();
    }

    aiNodeAnim* MoveChannel(const char* node, const std::vector<aiVectorKey>& keys)
    {
        auto* channel = new aiNodeAnim;
        channel->mNodeName.Set(node);
        channel->mNumPositionKeys = static_cast<unsigned int>(keys.size());
        channel->mPositionKeys = new aiVectorKey[keys.size()];
        std::ranges::copy(keys, channel->mPositionKeys);
        return channel;
    }

    aiAnimation* MakeAnimation(const char* name, double ticksPerSecond, const std::vector<aiNodeAnim*>& channels)
    {
        auto* animation = new aiAnimation;
        animation->mName.Set(name);
        animation->mTicksPerSecond = ticksPerSecond;
        animation->mNumChannels = static_cast<unsigned int>(channels.size());
        if (!channels.empty())
        {
            animation->mChannels = new aiNodeAnim*[channels.size()];
            std::ranges::copy(channels, animation->mChannels);
        }
        return animation;
    }

    // Đọc các animation vào một cảnh có đúng một node "arm". Nhận quyền sở hữu các animation.
    Model::ImportedScene ReadAnimations(const std::vector<aiAnimation*>& animations)
    {
        aiScene scene; // giải phóng các animation
        scene.mNumAnimations = static_cast<unsigned int>(animations.size());
        scene.mAnimations = new aiAnimation*[animations.size()];
        std::ranges::copy(animations, scene.mAnimations);
        Model::ImportedScene result;
        result.Nodes.emplace_back().Name = "arm";
        Model::AssimpAnimationReader::Read(scene, {{"arm", 0}}, result);
        return result;
    }

    // Channel vị trí của clip đọc từ một channel có các key đã cho.
    Model::ImportedAnimationChannel ReadMove(double ticksPerSecond, const std::vector<aiVectorKey>& keys)
    {
        const Model::ImportedScene scene =
            ReadAnimations({MakeAnimation("move", ticksPerSecond, {MoveChannel("arm", keys)})});
        assert(scene.Animations.size() == 1 && scene.Warnings.empty());
        return Channel(scene.Animations[0], 0, Model::AnimatedProperty::Position);
    }

    void TestSceneImportAnimationCollada()
    {
        std::cout << "[RUN] Reading the animation of a COLLADA file...\n";
        const auto scene = ImportText(AnimationDae, 1000);
        assert(scene->Animations.size() == 1 && scene->Animations[0].Wrap == Model::AnimationWrap::Loop);
        const auto& position = Channel(scene->Animations[0], IndexOf(*scene, "arm"), Model::AnimatedProperty::Position);
        assert(position.Times.size() == 2 && FloatEqual(position.Times[1], 1.0f));
        assert(Vec3Equal(glm::vec3(position.Values[1]), {0, 2, 0}));
        assert(!HasWarning(*scene, "animation"));
        std::cout << "  -> COLLADA animation PASS!\n";
    }

    void TestSceneImportAnimationKeys()
    {
        std::cout << "[RUN] Keys that Assimp can give...\n";
        const aiVector3D one(1, 0, 0), two(2, 0, 0), three(3, 0, 0);
        {
            const auto channel = ReadMove(30.0, {{0.0, one}, {15.0, two}});
            assert((channel.Times == std::vector<float>{0.0f, 0.5f}));
        }
        {
            const auto channel = ReadMove(0.0, {{25.0, one}});
            assert((channel.Times == std::vector<float>{1.0f}));
        }
        {
            const auto channel = ReadMove(10.0, {{-20.0, one}, {-10.0, two}, {10.0, three}});
            assert((channel.Times == std::vector<float>{0.0f, 1.0f}));
            assert(Vec3Equal(glm::vec3(channel.Values[0]), {2, 0, 0}));
        }
        {
            const auto channel = ReadMove(10.0, {{5.0, one}, {5.0, two}});
            assert(channel.Times.size() == 1 && channel.Values.size() == 1);
            assert(Vec3Equal(glm::vec3(channel.Values[0]), {2, 0, 0}));
        }
        {
            aiVectorKey first(0.0, one), second(1.0, two);
            first.mInterpolation = second.mInterpolation = aiAnimInterpolation_Step;
            assert(ReadMove(1.0, {first, second}).Interpolation == Model::AnimationInterpolation::Step);
            assert(ReadMove(1.0, {{0.0, one}, {1.0, two}}).Interpolation == Model::AnimationInterpolation::Linear);
        }
        {
            aiNodeAnim* turn = new aiNodeAnim;
            turn->mNodeName.Set("arm");
            turn->mNumRotationKeys = 1;
            turn->mRotationKeys = new aiQuatKey[1]{aiQuatKey(0.0, aiQuaternion(2.0f, 0.0f, 0.0f, 0.0f))};
            const Model::ImportedScene scene = ReadAnimations({MakeAnimation("turn", 1.0, {turn})});
            assert(scene.Animations.size() == 1 && scene.Animations[0].Channels.size() == 1);
            const auto& channel = Channel(scene.Animations[0], 0, Model::AnimatedProperty::Rotation);
            assert(channel.Values[0] == glm::vec4(0, 0, 0, 1));
        }
        {
            const aiVector3D broken(std::numeric_limits<float>::quiet_NaN(), 0, 0);
            const Model::ImportedScene scene =
                ReadAnimations({MakeAnimation("move", 1.0, {MoveChannel("arm", {{0.0, one}, {1.0, broken}})})});
            assert(scene.Animations.empty() && HasWarning(scene, "is not read"));
        }
        {
            const Model::ImportedScene scene =
                ReadAnimations({MakeAnimation("move", 1.0, {MoveChannel("nowhere", {{0.0, one}})})});
            assert(scene.Animations.empty());
            assert(HasWarning(scene, "moves a node that is not in the scene"));
        }
        {
            const Model::ImportedScene scene = ReadAnimations(
                {MakeAnimation("move", 1.0, {MoveChannel("arm", {{0.0, one}}), MoveChannel("arm", {{0.0, two}})})}
            );
            assert(scene.Animations.size() == 1 && scene.Animations[0].Channels.size() == 1);
            assert(Vec3Equal(glm::vec3(scene.Animations[0].Channels[0].Values[0]), {1, 0, 0}));
            assert(HasWarning(scene, "twice"));
        }
        {
            aiAnimation* morph = MakeAnimation("face", 1.0, {});
            morph->mNumMorphMeshChannels = 1;
            morph->mMorphMeshChannels = new aiMeshMorphAnim*[1]{new aiMeshMorphAnim};
            const Model::ImportedScene scene = ReadAnimations({morph});
            assert(scene.Animations.empty() && HasWarning(scene, "morph targets"));
        }
        {
            const Model::ImportedScene scene = ReadAnimations(
                {MakeAnimation("", 1.0, {MoveChannel("arm", {{0.0, one}})}),
                 MakeAnimation("", 1.0, {MoveChannel("arm", {{0.0, two}})})}
            );
            assert(scene.Animations.size() == 2);
            assert(scene.Animations[0].Name == "animations[0]" && scene.Animations[1].Name == "animations[1]");
        }
        std::cout << "  -> Animation keys PASS!\n";
    }

    void TestSceneImportAnimationBuild()
    {
        std::cout << "[RUN] Playing the animation of a COLLADA file...\n";
        {
            const auto scene = ImportText(AnimationDae, 1000);
            const Unique<CoreEngine::Node> root = CoreEngine::Node::Create("Scene");
            const CoreEngine::Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
            assert(model);
            const auto* animator = model->GetComponent<CoreEngine::AnimatorComponent>();
            assert(animator && !animator->IsPlayOnStart());
            PoseModel(*model, "wave", 1.0f);
            const CoreEngine::Node* arm = model->FindChild("arm", true);
            assert(arm);
            assert(Vec3Equal(arm->GetComponent<CoreEngine::TransformComponent>()->GetPosition(), {0, 2, 0}));
        }
        CoreEngine::ECS::Shutdown();
        std::cout << "  -> COLLADA animation playback PASS!\n";
    }

    // Hai node cùng tên: channel trỏ node đầu. Assimp đặt tên node của COLLADA theo id, nên hai node phải cùng id.
    void TestSceneImportAnimationDuplicateNames()
    {
        std::cout << "[RUN] An animation of a name that two nodes have...\n";
        std::string text = AnimationDae;
        const std::string end = "</visual_scene>";
        text.insert(text.find(end), R"(<node id="arm" name="arm"><translate sid="location">5 0 0</translate></node>)");
        const auto scene = ImportText(text.c_str(), 1000);
        assert(std::ranges::count(scene->Nodes, "arm", &Model::ImportedNode::Name) == 2);
        assert(scene->Animations.size() == 1);
        const int first = IndexOf(*scene, "arm");
        for (const Model::ImportedAnimationChannel& channel : scene->Animations[0].Channels)
        {
            assert(channel.Node == first);
        }
        assert(HasWarning(*scene, "two nodes are named"));

        // Không channel nào trỏ tới tên trùng thì không cảnh báo.
        text = AnimationDae;
        text.insert(text.find(end), R"(<node id="x" name="x"/><node id="x" name="x"/>)");
        assert(!HasWarning(*ImportText(text.c_str(), 1000), "two nodes are named"));
        std::cout << "  -> Duplicate names PASS!\n";
    }

    void TestSceneImportAnimationFlattened()
    {
        std::cout << "[RUN] Animations of a model merged into one node...\n";
        const auto scene = ImportText(AnimationDae, 1);
        assert(scene->Flattened && scene->Animations.empty());
        assert(HasWarning(*scene, "1 animation(s) are not read"));
        std::cout << "  -> Flattened animations PASS!\n";
    }

    // File FBX thật, đơn vị centimet: aiProcess_GlobalScale đổi cả key vị trí như đổi vị trí của node, nên clip một
    // khung hình của tư thế nghỉ đặt xương đúng chỗ của node.
    void TestSceneImportAnimationFbx()
    {
        std::cout << "[RUN] Reading the animations of an FBX file...\n";
        const std::filesystem::path file =
            std::filesystem::path(TEST_ASSET_DIR) / "models/fbx/Wolf_One_fbx7.4_binary.fbx";
        const auto scene = Model::AssimpSceneImporter(nullptr).ImportScene(file.string().c_str(), 100000);
        assert(scene && !scene->Animations.empty());
        for (const Model::ImportedAnimation& animation : scene->Animations)
        {
            for (const Model::ImportedAnimationChannel& channel : animation.Channels)
            {
                assert(channel.Times.size() == channel.Values.size() && !channel.Times.empty());
                assert(std::ranges::adjacent_find(channel.Times, std::greater_equal<>{}) == channel.Times.end());
            }
        }
        const auto rest = std::ranges::find(scene->Animations, "Wolf_Skeleton|000", &Model::ImportedAnimation::Name);
        assert(rest != scene->Animations.end());
        for (const Model::ImportedAnimationChannel& channel : rest->Channels)
        {
            if (channel.Property == Model::AnimatedProperty::Position)
            {
                assert(Vec3Equal(glm::vec3(channel.Values[0]), scene->Nodes[channel.Node].Position));
            }
        }
        std::cout << "  -> FBX animations PASS!\n";
    }
} // namespace

std::vector<TestCase> GetAssimpAnimationTests()
{
    return {
        {"SceneImportAnimationCollada", TestSceneImportAnimationCollada},
        {"SceneImportAnimationKeys", TestSceneImportAnimationKeys},
        {"SceneImportAnimationBuild", TestSceneImportAnimationBuild},
        {"SceneImportAnimationDuplicateNames", TestSceneImportAnimationDuplicateNames},
        {"SceneImportAnimationFlattened", TestSceneImportAnimationFlattened},
        {"SceneImportAnimationFbx", TestSceneImportAnimationFbx},
    };
}
