#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfUri.hpp>
#include <Model/Formats/Gltf/GltfWriter.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

using namespace CoreEngine;
using namespace Model;

namespace
{
// URI trong file glTF là dữ liệu không tin cậy: chỉ nhận đường dẫn tương đối và data URI. Đường dẫn mạng bị từ chối vì
// Windows gửi thông tin đăng nhập tới máy đó khi mở nó.
void TestGltfUri() {
    std::cout << "[RUN] Testing glTF URIs...\n";
    for (const char* refused : { "http://a/b.png", "file:///c:/a.png", "C:/a.png", "C:a.png", "/etc/a", "//host/s/a.png", "\\\\host\\s\\a.png",
                                 "%5C%5Chost%5Cs%5Ca.png", "%2F%2Fhost/a.png", "a.png:stream", "a%00.png", "%FF.png", "" }) {
        assert(!GltfUri::ToRelativePath(refused));
    }
    assert(GltfUri::ToRelativePath("../textures/a%20b.png") == std::filesystem::path("../textures/a b.png"));
    assert(GltfUri::ToRelativePath("textures\\a.png") == std::filesystem::path("textures/a.png"));
    assert(GltfUri::ToRelativePath("100%.png") == std::filesystem::path("100%.png")); // dấu % không theo sau bởi hai chữ số hex
    assert(GltfUri::ToRelativePath("\xE1\xBA\xA3nh.png") == std::filesystem::path(u8"\u1ea3nh.png"));
    assert(GltfUri::ToRelativePath(GltfUri::Encode("\xE1\xBA\xA3nh g%20.png")) == std::filesystem::path(u8"\u1ea3nh g%20.png"));
    assert(GltfUri::Encode("a b/c#1.png") == "a%20b/c%231.png");

    assert(GltfUri::IsDataUri("data:image/png;base64,AA==") && !GltfUri::IsDataUri("data.bin"));
    using Bytes = std::vector<unsigned char>;
    assert(GltfUri::DecodeData("data:application/octet-stream;base64,AAEC") == (Bytes{ 0, 1, 2 }));
    assert(GltfUri::DecodeData("data:;base64,+/8=") == (Bytes{ 0xFB, 0xFF }));
    assert(GltfUri::DecodeData("data:;base64,+/8") == (Bytes{ 0xFB, 0xFF })); // thiếu dấu =
    assert(GltfUri::DecodeData("data:;base64,").empty());
    for (const char* broken : { "data:;base64,A", "data:;base64,A*==", "data:;base64,AA=A", "data:text/plain,abc", "data:;base64" }) {
        bool refused = false;
        try { GltfUri::DecodeData(broken); } catch (const GltfError&) { refused = true; }
        assert(refused);
    }
    std::cout << "  -> glTF URIs PASS!\n";
}

void TestGltfReaderReadsFixtures() {
    std::cout << "[RUN] Reading glTF documents...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;

    const GltfDocument lights = GltfReader::ReadFile(assets / "features/gltf/lights.gltf");
    assert(lights.Nodes.size() == 5 && lights.Scene == 0 && lights.Scenes[0].Nodes.size() == 4);
    assert(lights.Buffers.size() == 1 && lights.Buffers[0].Data.size() == 68);
    assert(lights.Lights.size() == 3);
    assert(lights.Lights[0].Type == GltfLightType::Directional && lights.Lights[0].Intensity == 3.0f && Vec3Equal(lights.Lights[0].Color, { 1, 1, 0.9f }));
    assert(lights.Lights[1].Type == GltfLightType::Point && lights.Lights[1].Range == 8.0f);
    assert(lights.Lights[2].Type == GltfLightType::Spot && !lights.Lights[2].Range);
    assert(FloatEqual(lights.Lights[2].InnerConeAngle, 0.2f) && FloatEqual(lights.Lights[2].OuterConeAngle, 0.5f));

    const GltfDocument embedded = GltfReader::ReadFile(assets / "features/glb/embedded.glb");
    assert(embedded.Images.size() == 1 && embedded.Images[0].BufferView == 3 && embedded.Images[0].MimeType == "image/png");
    const GltfBufferView& image = embedded.BufferViews[3];
    assert(embedded.Buffers[0].Data.size() >= image.ByteOffset + image.ByteLength);
    assert(embedded.Buffers[0].Data[image.ByteOffset] == 0x89 && embedded.Buffers[0].Data[image.ByteOffset + 1] == 'P');

    const GltfDocument fox = GltfReader::ReadFile(assets / "models/gltf/Fox.gltf"); // .bin nằm ở file riêng
    assert(fox.Skins.size() == 1 && fox.Animations.size() == 3 && fox.Cameras.empty());
    assert(fox.Meshes[0].Primitives[0].Attributes.contains("JOINTS_0") && !fox.Buffers[0].Data.empty());

    const GltfDocument masked = GltfReader::ReadFile(assets / "features/gltf/alpha_modes_mask.gltf");
    assert(masked.Materials[0].Alpha == GltfAlphaMode::Opaque);
    assert(masked.Materials[2].Alpha == GltfAlphaMode::Mask && FloatEqual(masked.Materials[2].AlphaCutoff, 0.3f));
    std::cout << "  -> glTF documents PASS!\n";
}

// Các khoá không có trong file nhận giá trị mặc định của đặc tả, và những cách viết hợp lệ nhưng ít gặp vẫn đọc được.
void TestGltfReaderValues() {
    std::cout << "[RUN] Reading glTF values...\n";
    const auto read = [](const std::string& members) { return GltfReader::Read(AsBytes(GltfJson(members)), {}); };

    const GltfDocument defaults = read(R"("nodes":[{}],"materials":[{"pbrMetallicRoughness":{}},{}],"samplers":[{}],
        "extensions":{"KHR_lights_punctual":{"lights":[{"type":"spot"}]}})");
    assert(defaults.Nodes[0].Scale == glm::vec3(1) && defaults.Nodes[0].Rotation == glm::quat(1, 0, 0, 0) && !defaults.Nodes[0].Matrix);
    assert(defaults.Nodes[0].Mesh == -1 && defaults.Nodes[0].Light == -1);
    const GltfMaterial& material = defaults.Materials[0];
    assert(material.HasMetallicRoughness && !defaults.Materials[1].HasMetallicRoughness);
    assert(material.BaseColorFactor == glm::vec4(1) && material.MetallicFactor == 1 && material.RoughnessFactor == 1 && material.EmissiveFactor == glm::vec3(0));
    assert(material.Alpha == GltfAlphaMode::Opaque && material.AlphaCutoff == 0.5f && !material.DoubleSided && material.BaseColorTexture.Index == -1);
    assert(defaults.Samplers[0].WrapS == 10497 && defaults.Samplers[0].WrapT == 10497 && defaults.Samplers[0].MinFilter == 0);
    const GltfLight& light = defaults.Lights[0];
    assert(light.Color == glm::vec3(1) && light.Intensity == 1 && !light.Range && light.InnerConeAngle == 0 && FloatEqual(light.OuterConeAngle, 0.785398f));

    // Không có scene: mọi node không có cha là gốc. Có scene nhưng không nêu cái nào: lấy cái đầu.
    const GltfDocument noScene = read(R"("nodes":[{"children":[1]},{},{}])");
    assert(noScene.Scene == 0 && noScene.Scenes[0].Nodes == (std::vector<int>{ 0, 2 }));
    assert(read(R"("nodes":[{},{}],"scenes":[{"nodes":[1]},{"nodes":[0]}])").Scene == 0);
    assert(read(R"("nodes":[{},{}],"scenes":[{"nodes":[1]},{"nodes":[0]}],"scene":1)").Scene == 1);

    // Số nguyên viết như số thực; matrix theo cột; quaternion trong file là x, y, z, w.
    const GltfDocument numbers = read(R"("nodes":[{"mesh":0.0,"matrix":[1,0,0,0, 0,1,0,0, 0,0,1,0, 5,6,7,1]},{"rotation":[0,1,0,0]}],
        "meshes":[{"primitives":[{"attributes":{}}]}])");
    assert(numbers.Nodes[0].Mesh == 0 && numbers.Nodes[0].Matrix && (*numbers.Nodes[0].Matrix)[3] == glm::vec4(5, 6, 7, 1));
    assert(numbers.Nodes[1].Rotation == glm::quat(0, 0, 1, 0));
    assert(numbers.Meshes[0].Primitives[0].Mode == GltfPrimitiveMode::Triangles);

    const GltfDocument extended = read(R"("textures":[{"source":0}],"images":[{"uri":"a.png"}],"materials":[{
        "extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0,0,0.5],"diffuseTexture":{"index":0}}},
        "normalTexture":{"index":0,"scale":0.5,"texCoord":1,"extensions":{"KHR_texture_transform":{"offset":[0.25,0],"texCoord":0}}},
        "occlusionTexture":{"index":0,"strength":0.75},
        "extras":{"InputProcessor":{"ambient":[0.1,0.2,0.3],"specular":[0.5,0.5,0.5],"shininess":64,"specularTexture":{"index":0}}}},
        {"extras":"text"},{"extras":{"InputProcessor":7}}],
        "nodes":[{"extras":{"InputProcessor":{"castShadows":{"mesh":false,"light":true}}}},{"extras":[1]}])");
    const GltfMaterial& phong = extended.Materials[0];
    assert(phong.SpecularGlossiness && phong.SpecularGlossiness->DiffuseFactor == glm::vec4(1, 0, 0, 0.5f) && phong.SpecularGlossiness->DiffuseTexture.Index == 0);
    assert(phong.NormalTexture.Scale == 0.5f && phong.NormalTexture.TexCoord == 1);
    const auto& transform = phong.NormalTexture.Transform;
    assert(transform && transform->Offset == glm::vec2(0.25f, 0) && transform->TexCoord == 0);
    assert(phong.OcclusionTexture.Scale == 0.75f);
    assert(phong.Phong && Vec3Equal(phong.Phong->Ambient, { 0.1f, 0.2f, 0.3f }) && phong.Phong->Shininess == 64 && phong.Phong->SpecularTexture.Index == 0);
    assert(!extended.Materials[1].Phong && !extended.Materials[2].Phong); // extras của chương trình khác
    assert(extended.Nodes[0].CastMeshShadows == false && extended.Nodes[0].CastLightShadows == true && !extended.Nodes[1].CastMeshShadows);

    // BOM ở đầu file; chunk lạ trong .glb được bỏ qua; BIN dài hơn byteLength vì phần đệm.
    assert(GltfReader::Read(AsBytes("\xEF\xBB\xBF" + GltfJson(R"("nodes":[{}])")), {}).Nodes.size() == 1);
    const std::string json = GltfJson(R"("buffers":[{"byteLength":2}])");
    const GltfDocument glb = GltfReader::Read(AsBytes(GlbBytes({ { GlbJsonChunk, json }, { GlbBinChunk, "abcd" }, { 0x12345678, "????" } })), {});
    assert(glb.Buffers[0].Data == (std::vector<unsigned char>{ 'a', 'b' }));
    std::cout << "  -> glTF values PASS!\n";
}

// File hỏng bị từ chối với thông báo nêu đúng chỗ sai, không đọc ra ngoài vùng nhớ.
void TestGltfReaderRejects() {
    std::cout << "[RUN] Refusing broken glTF files...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto root = WriteModelFiles("ip_gltf_rejects", { { "short.bin", "abc" } });
    const auto refuse = [&](const std::string& bytes, const std::string& reason) {
        try {
            GltfReader::Read(AsBytes(bytes), root);
        } catch (const GltfError& error) {
            if (std::string(error.what()).find(reason) != std::string::npos) return;
            std::cerr << "Expected '" << reason << "', got '" << error.what() << "'\n";
            assert(false);
        }
        std::cerr << "Not refused: " << reason << "\n";
        assert(false);
    };
    refuse(ReadFileBytes(assets / "features/gltf/invalid.gltf"), "JSON");
    refuse("", "empty");
    // Lồng quá sâu không được làm tràn stack, kể cả khi JSON hợp lệ.
    refuse(std::string(1000000, '['), "JSON");
    const std::string nested = GltfJson("\"extras\":" + std::string(1000000, '[') + std::string(1000000, ']'));
    assert(GltfReader::Read(AsBytes(nested), root).Nodes.empty());
    refuse("[]", "object");
    refuse(R"({"asset":{"version":"1.0"}})", "1.0");
    refuse(R"({"asset":{"version":"2.1","minVersion":"2.1"}})", "2.1");
    refuse("{}", "asset");
    refuse(GltfJson(R"("nodes":{})"), "nodes");
    refuse(GltfJson(R"("nodes":[{"mesh":99}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":"a"}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":-1}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":0.5}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"scale":[1,1]}])"), "nodes[0].scale");
    refuse(GltfJson(R"("nodes":[{"scale":[1,1,1e300]}])"), "nodes[0].scale");
    refuse(GltfJson(R"("nodes":[{"children":[0]}])"), "node 0");
    refuse(GltfJson(R"("nodes":[{"children":[1]},{"children":[0]}])"), "cycle");
    refuse(GltfJson(R"("nodes":[{"children":[2]},{"children":[2]},{}])"), "node 2");
    refuse(GltfJson(R"("nodes":[{"children":[1]},{}],"scenes":[{"nodes":[1]}])"), "node 1");
    refuse(GltfJson(R"("nodes":[{}],"scenes":[{"nodes":[0,0]}])"), "node 0");
    refuse(GltfJson(R"("scene":3)"), "scene");
    refuse(GltfJson(R"("meshes":[{"primitives":[{"attributes":{"POSITION":7}}]}])"), "meshes[0].primitives[0].attributes.POSITION");
    refuse(GltfJson(R"("meshes":[{"primitives":[{"attributes":{},"mode":7}]}])"), "meshes[0].primitives[0].mode");
    refuse(GltfJson(R"("materials":[{"normalTexture":{"index":0}}])"), "materials[0].normalTexture.index");
    refuse(GltfJson(R"("materials":[{"normalTexture":{}}])"), "materials[0].normalTexture.index");
    refuse(GltfJson(R"("materials":[{"alphaMode":"GLASS"}])"), "materials[0].alphaMode");
    refuse(GltfJson(R"("accessors":[{"componentType":5124,"count":1,"type":"SCALAR"}])"), "accessors[0].componentType");
    refuse(GltfJson(R"("accessors":[{"componentType":5126,"type":"SCALAR"}])"), "accessors[0].count");
    // Offset và độ dài gần 2^64 không được cộng tràn thành số nhỏ.
    const std::string buffer = R"("buffers":[{"byteLength":3,"uri":"short.bin"}],)";
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteLength":4}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteOffset":3,"byteLength":1}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteOffset":18446744073709551615,"byteLength":2}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":1,"byteLength":1}])"), "bufferViews[0].buffer");
    refuse(GltfJson(R"("buffers":[{"byteLength":4,"uri":"short.bin"}])"), "short.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":4,"uri":"missing.bin"}])"), "missing.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"../ip_gltf_rejects"}])"), "ip_gltf_rejects"); // một thư mục
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"NUL"}])"), "NUL");                               // một thiết bị của Windows
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"//host/a.bin"}])"), "//host/a.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":9,"uri":"data:;base64,AAEC"}])"), "buffers[0]");

    const std::string json = GltfJson("");
    refuse(GlbBytes({ { GlbJsonChunk, json } }, 2, 1), "longer");
    refuse(GlbBytes({ { GlbJsonChunk, json } }, 3), "version 3");
    refuse(GlbBytes({ { GlbBinChunk, "abcd" }, { GlbJsonChunk, json } }), "JSON");
    refuse(GlbBytes({}), "JSON");
    refuse("glTF", "header");
    std::string longChunk = GlbBytes({ { GlbJsonChunk, json } });
    longChunk[15] = '\x7F'; // độ dài chunk vượt file
    refuse(longChunk, "chunk");
    refuse(GlbBytes({ { GlbJsonChunk, GltfJson(R"("buffers":[{"byteLength":5}])") }, { GlbBinChunk, "abcd" } }), "buffers[0]");
    std::filesystem::remove_all(root);
    std::cout << "  -> Broken glTF files PASS!\n";
}

// Thêm một accessor cùng buffer và bufferView riêng chứa đúng các giá trị đã cho; trả về chỉ số của accessor.
template <typename T>
int AddGltfAccessor(GltfDocument& document, const std::vector<T>& values, GltfComponentType componentType, GltfAccessorType type, uint64_t count) {
    GltfBuffer buffer;
    buffer.ByteLength = values.size() * sizeof(T);
    buffer.Data.resize(static_cast<size_t>(buffer.ByteLength));
    if (!values.empty()) std::memcpy(buffer.Data.data(), values.data(), buffer.Data.size());
    GltfBufferView view;
    view.Buffer = static_cast<int>(document.Buffers.size());
    view.ByteLength = buffer.ByteLength;
    GltfAccessor accessor;
    accessor.BufferView = static_cast<int>(document.BufferViews.size());
    accessor.ComponentType = componentType;
    accessor.Type = type;
    accessor.Count = count;
    document.Buffers.push_back(std::move(buffer));
    document.BufferViews.push_back(view);
    document.Accessors.push_back(accessor);
    return static_cast<int>(document.Accessors.size()) - 1;
}

// Thay giá trị của các phần tử indices trong accessor bằng values.
void MakeGltfSparse(GltfDocument& document, int accessor, const std::vector<uint16_t>& indices, const std::vector<float>& values) {
    const int indexAccessor = AddGltfAccessor(document, indices, GltfComponentType::UnsignedShort, GltfAccessorType::Scalar, indices.size());
    const int valueAccessor = AddGltfAccessor(document, values, GltfComponentType::Float, GltfAccessorType::Scalar, values.size());
    GltfSparse sparse;
    sparse.Count = indices.size();
    sparse.IndicesType = GltfComponentType::UnsignedShort;
    sparse.IndicesBufferView = document.Accessors[indexAccessor].BufferView;
    sparse.ValuesBufferView = document.Accessors[valueAccessor].BufferView;
    document.Accessors[accessor].Sparse = sparse;
}

void TestGltfAccessorValues() {
    std::cout << "[RUN] Reading glTF accessors...\n";
    using Floats = std::vector<float>;
    using Type = GltfComponentType;
    const auto readScalars = [](const auto& values, Type componentType, bool normalized) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, values, componentType, GltfAccessorType::Scalar, values.size());
        document.Accessors[accessor].Normalized = normalized;
        return GltfAccessorReader(document).ReadFloats(accessor, GltfAccessorType::Scalar);
    };
    assert(readScalars(std::vector<uint8_t>{ 0, 255 }, Type::UnsignedByte, true) == (Floats{ 0, 1 }));
    assert(readScalars(std::vector<int8_t>{ -128, -127, 127 }, Type::Byte, true) == (Floats{ -1, -1, 1 }));
    assert(readScalars(std::vector<uint16_t>{ 65535 }, Type::UnsignedShort, true) == (Floats{ 1 }));
    assert(readScalars(std::vector<int16_t>{ -32768, 32767 }, Type::Short, true) == (Floats{ -1, 1 }));
    assert(readScalars(std::vector<int16_t>{ -5 }, Type::Short, false) == (Floats{ -5 }));
    assert(readScalars(std::vector<uint32_t>{ 70000 }, Type::UnsignedInt, false) == (Floats{ 70000 }));

    // Mỗi phần tử VEC3 chiếm 16 byte: số thứ tư là phần đệm, phần tử cuối không cần có đệm.
    GltfDocument strided;
    const int padded = AddGltfAccessor(strided, Floats{ -1, 1, 2, 3, 99, 4, 5, 6 }, Type::Float, GltfAccessorType::Vec3, 2);
    strided.Accessors[padded].ByteOffset = 4;
    strided.BufferViews[0].ByteStride = 16;
    assert(GltfAccessorReader(strided).ReadFloats(padded, GltfAccessorType::Vec3) == (Floats{ 1, 2, 3, 4, 5, 6 }));

    GltfDocument sparse;
    const int replaced = AddGltfAccessor(sparse, Floats{ 1, 2, 3 }, Type::Float, GltfAccessorType::Scalar, 3);
    MakeGltfSparse(sparse, replaced, { 1 }, { 9 });
    assert(GltfAccessorReader(sparse).ReadFloats(replaced, GltfAccessorType::Scalar) == (Floats{ 1, 9, 3 }));
    const int zeros = AddGltfAccessor(sparse, Floats{}, Type::Float, GltfAccessorType::Scalar, 3);
    sparse.Accessors[zeros].BufferView = -1;
    assert(GltfAccessorReader(sparse).ReadFloats(zeros, GltfAccessorType::Scalar) == (Floats{ 0, 0, 0 }));
    MakeGltfSparse(sparse, zeros, { 2 }, { 7 });
    assert(GltfAccessorReader(sparse).ReadFloats(zeros, GltfAccessorType::Scalar) == (Floats{ 0, 0, 7 }));

    GltfDocument indices;
    const int bytes = AddGltfAccessor(indices, std::vector<uint8_t>{ 0, 255 }, Type::UnsignedByte, GltfAccessorType::Scalar, 2);
    const int words = AddGltfAccessor(indices, std::vector<uint32_t>{ 4294967295u, 16777217u }, Type::UnsignedInt, GltfAccessorType::Scalar, 2);
    assert(GltfAccessorReader(indices).ReadIndices(bytes) == (std::vector<unsigned int>{ 0, 255 }));
    assert(GltfAccessorReader(indices).ReadIndices(words) == (std::vector<unsigned int>{ 4294967295u, 16777217u })); // float không giữ được
    assert(GltfAccessorReader(indices).ReadBytes(indices.Accessors[bytes].BufferView).size() == 2);
    std::cout << "  -> glTF accessors PASS!\n";
}

void TestGltfAccessorBounds() {
    std::cout << "[RUN] Refusing glTF accessors that reach outside their data...\n";
    using Type = GltfComponentType;
    // change sửa một accessor đúng (4 số thực, sparse ở phần tử 1 và 2) thành sai.
    const auto refuse = [](auto change, const std::string& reason, GltfAccessorType expected = GltfAccessorType::Scalar) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, std::vector<float>{ 1, 2, 3, 4 }, Type::Float, GltfAccessorType::Scalar, 4);
        MakeGltfSparse(document, accessor, { 1, 2 }, { 8, 9 });
        assert(GltfAccessorReader(document).ReadFloats(accessor, GltfAccessorType::Scalar) == (std::vector<float>{ 1, 8, 9, 4 }));
        change(document, document.Accessors[accessor]);
        try {
            GltfAccessorReader(document).ReadFloats(accessor, expected);
        } catch (const GltfError& error) {
            if (std::string(error.what()).find(reason) != std::string::npos) return;
            std::cerr << "Expected '" << reason << "', got '" << error.what() << "'\n";
            assert(false);
        }
        std::cerr << "Not refused: " << reason << "\n";
        assert(false);
    };
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 5; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.ByteOffset = 1; }, "past the end"); // vượt đúng 1 byte
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.ByteOffset = UINT64_MAX; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 1ull << 62; }, "past the end"); // Count * 4 tràn thành 0
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = (1ull << 62) + 1; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 0; }, "no elements");
    refuse([](GltfDocument& document, GltfAccessor&) { document.BufferViews[0].ByteStride = 2; }, "byteStride");
    refuse([](GltfDocument& document, GltfAccessor&) { document.BufferViews[0].ByteStride = UINT64_MAX; }, "past the end");
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[0].Data.clear(); }, "no data");
    refuse([](GltfDocument&, GltfAccessor&) {}, "VEC2", GltfAccessorType::Vec2);
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.BufferView = -1; accessor.Count = (1u << 24) + 1; }, "elements");
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 1, 0, 4, 0 }; }, "sparse"); // chỉ số bằng Count
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 2, 0, 1, 0 }; }, "sparse"); // không tăng dần
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 1, 0, 1, 0 }; }, "sparse");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->Count = 3; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->Count = 5; }, "sparse");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->IndicesType = Type::Float; }, "sparse");

    // Chỉ số tam giác: SCALAR, số nguyên không dấu, không normalized.
    const auto refuseIndices = [](Type componentType, GltfAccessorType type, bool normalized) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, std::vector<uint32_t>{ 0, 1, 2, 3 }, componentType, type, 2);
        document.Accessors[accessor].Normalized = normalized;
        try { GltfAccessorReader(document).ReadIndices(accessor); } catch (const GltfError&) { return true; }
        return false;
    };
    assert(!refuseIndices(Type::UnsignedInt, GltfAccessorType::Scalar, false));
    assert(refuseIndices(Type::Float, GltfAccessorType::Scalar, false) && refuseIndices(Type::Short, GltfAccessorType::Scalar, false));
    assert(refuseIndices(Type::UnsignedInt, GltfAccessorType::Vec2, false) && refuseIndices(Type::UnsignedInt, GltfAccessorType::Scalar, true));
    std::cout << "  -> glTF accessor bounds PASS!\n";
}

// Ghi rồi đọc lại phải ra đúng document cũ, ở cả hai dạng file.
// A document that uses every part the writer has.
static GltfDocument MakeFullGltfDocument()
{
    GltfDocument document;
    document.Scenes = { { "main", { 0, 2 } } };
    document.Scene = 0;
    document.Nodes.resize(3);
    document.Nodes[0].Name = "\xE1\xBA\xA3nh \"g\xE1\xBB\x97\"\n"; // ảnh "gỗ" và một dấu xuống dòng
    document.Nodes[0].Children = { 1 };
    document.Nodes[0].Translation = { 0.1f, -2.5f, 1e-20f };
    document.Nodes[0].Rotation = glm::quat(0.5f, -0.5f, 0.5f, 0.5f);
    document.Nodes[0].Scale = { 1, -1, 3e10f };
    document.Nodes[0].Mesh = 0;
    document.Nodes[0].CastMeshShadows = false;
    document.Nodes[1].Matrix = glm::translate(glm::mat4(1), { 1, 2, 3 });
    document.Nodes[2].Light = 1;
    document.Nodes[2].Camera = 1;
    document.Nodes[2].IsVisible = false;
    document.Cameras = {
        {"near", Model::GltfCameraType::Perspective, 0.7f, 1.5f, 0, 0, 0.01f, 100.0f, -1.5f, true},
        {"", Model::GltfCameraType::Orthographic, 0, {}, 2, 1.5f, 0, 20.0f, 0, false},
        {"endless", Model::GltfCameraType::Perspective, 1, {}, 0, 0, 0.1f, {}, 0, false},
    };
    document.Nodes[2].CastLightShadows = true;
    GltfPrimitive primitive;
    primitive.Attributes = { { "POSITION", 0 }, { "_CUSTOM", 0 } };
    primitive.Indices = 1;
    primitive.Material = 0;
    primitive.Mode = Model::GltfPrimitiveMode::TriangleStrip;
    document.Meshes = { { "shape", { primitive, GltfPrimitive{ { { "POSITION", 0 } } } } } };
    document.Buffers = { { "data:application/octet-stream;base64,AAECAwQFBgcICQoLAQI=", 14, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 1, 2 } } };
    document.BufferViews = { { 0, 0, 12, 12, 34962 }, { 0, 12, 2, 0, 0 } };
    document.Accessors.resize(2);
    document.Accessors[0].BufferView = 0;
    document.Accessors[0].Count = 1;
    document.Accessors[0].Type = GltfAccessorType::Vec3;
    document.Accessors[0].Min = { static_cast<double>(0.1f), -1, 0 };
    document.Accessors[0].Max = { 1e30, 2, 0 };
    document.Accessors[1].BufferView = 1;
    document.Accessors[1].ByteOffset = 1;
    document.Accessors[1].Count = 1;
    document.Accessors[1].ComponentType = GltfComponentType::UnsignedByte;
    document.Accessors[1].Normalized = true;

    document.Materials.resize(2);
    GltfMaterial& material = document.Materials[0];
    material.Name = "all";
    material.HasMetallicRoughness = true;
    material.BaseColorFactor = { 0.1f, 0.2f, 0.3f, 0.4f };
    material.MetallicFactor = 0.0f;
    material.RoughnessFactor = 0.25f;
    material.BaseColorTexture = { 0, 1, 1.0f, Model::GltfTextureTransform{ { 0.5f, 0.25f }, 1.5f, { 2, 3 }, 0 } };
    material.MetallicRoughnessTexture.Index = 1;
    material.NormalTexture = { 1, 0, 0.5f, {} };
    material.OcclusionTexture = { 0, 0, 0.75f, {} };
    material.EmissiveTexture.Index = 0;
    material.EmissiveFactor = { 1, 0.5f, 0 };
    material.Alpha = Model::GltfAlphaMode::Mask;
    material.AlphaCutoff = 0.3f;
    material.DoubleSided = true;
    material.SpecularGlossiness = { { 1, 0, 0, 0.5f }, { 0.5f, 0.5f, 0.5f }, 0.125f, { 0 }, { 1 } };
    material.Phong = { { 0.1f, 0.2f, 0.3f }, { 1, 1, 1 }, 64.0f, { 1 } };
    document.Textures = { { 0, 0 }, { -1, 1 } };
    document.Samplers = { { 9728, 9986, 33071, 33648 } };
    document.Images = { { "wood", "wood%201.png", "", -1 }, { "", "", "image/png", 1 } };
    document.Lights.resize(2);
    document.Lights[0].Name = "sun";
    document.Lights[0].Intensity = 0.8f;
    document.Lights[1] = { "lamp", Model::GltfLightType::Spot, { 1, 0.96f, 0.9f }, 5.0f, 12.5f, 0.1f, 0.2f };
    document.Animations.resize(2);
    document.Animations[0] = {
        "all",
        Model::GltfAnimationWrap::PingPong,
        {{1, 0, Model::GltfAnimationPath::Rotation}, {0, 2, Model::GltfAnimationPath::Weights}},
        {{0, 1, Model::GltfInterpolation::Step}, {1, 0, Model::GltfInterpolation::CubicSpline}}};
    document.Animations[1] = {"", Model::GltfAnimationWrap::Loop, {{0, 1, Model::GltfAnimationPath::Scale}}, {{0, 0}}};
    document.ExtensionsUsed = {
        "KHR_lights_punctual", "KHR_materials_pbrSpecularGlossiness", "KHR_node_visibility", "KHR_texture_transform"};
    return document;
}

void TestGltfWriterRoundTrip()
{
    std::cout << "[RUN] Writing glTF documents...\n";
    using Model::GltfWriter;
    const GltfDocument document = MakeFullGltfDocument();

    const std::string json = GltfWriter::WriteJson(document);
    assert(GltfReader::Read(AsBytes(json), {}) == document);
    assert(json.find("\"translation\": [0.1, -2.5, 1e-20]") != std::string::npos); // dạng ngắn nhất đọc lại đúng
    assert(json.find('\n') != std::string::npos);
    std::cout << "  -> glTF writer JSON PASS!\n";
}

void TestGltfWriterRoundTripGlb()
{
    using Model::GltfWriter;
    const GltfDocument document = MakeFullGltfDocument();

    const std::vector<unsigned char> glb = GltfWriter::WriteGlb(document);
    GltfDocument embedded = document;
    embedded.Buffers[0].Uri.clear(); // dữ liệu nằm trong chunk BIN
    assert(GltfReader::Read(glb, {}) == embedded);
    const auto word = [&](size_t offset) { return glb[offset] | glb[offset + 1] << 8 | glb[offset + 2] << 16 | glb[offset + 3] << 24; };
    assert(glb.size() % 4 == 0 && word(4) == 2 && static_cast<size_t>(word(8)) == glb.size());
    const size_t jsonLength = static_cast<size_t>(word(12)), binary = 20 + jsonLength;
    assert(jsonLength % 4 == 0 && word(binary) == 16 && word(binary + 4) == 0x004E4942);
    assert(glb[glb.size() - 1] == 0 && glb[glb.size() - 2] == 0 && glb[glb.size() - 3] == 2); // BIN đệm bằng 0
    // Chunk JSON đệm bằng dấu cách: tên dài thêm từng ký tự thì đi qua mọi phần dư.
    for (int i = 0; i < 4; ++i) {
        embedded.Nodes[1].Name += 'x';
        const std::vector<unsigned char> bytes = GltfWriter::WriteGlb(embedded);
        const size_t length = bytes[12] | bytes[13] << 8;
        const size_t end = std::string(bytes.begin() + 20, bytes.begin() + 20 + static_cast<std::ptrdiff_t>(length)).find_last_of('}');
        for (size_t k = end + 1; k < length; ++k) assert(bytes[20 + k] == ' ');
        assert(length % 4 == 0 && GltfReader::Read(bytes, {}) == embedded);
    }
    std::cout << "  -> glTF writer GLB PASS!\n";
}

void TestGltfWriterSmallDocument()
{
    using Model::GltfWriter;
    // Đặc tả cấm mảng rỗng, và giá trị mặc định không cần ghi.
    GltfDocument small;
    small.Nodes.resize(1);
    small.Scenes = { { "", { 0 } } };
    small.Scene = 0;
    const std::string smallJson = GltfWriter::WriteJson(small);
    for (const char* key : { "materials", "meshes", "buffers", "extensionsUsed", "translation", "children", "name" }) assert(smallJson.find(key) == std::string::npos);
    assert(GltfReader::Read(AsBytes(smallJson), {}) == small && GltfReader::Read(GltfWriter::WriteGlb(small), {}) == small);
    // Tên không phải UTF-8 (FBX cũ) không được làm file thành thứ không đọc lại được.
    small.Nodes[0].Name = "a\xFFz\xE1\xBA";
    assert(GltfReader::Read(AsBytes(GltfWriter::WriteJson(small)), {}).Nodes[0].Name == "a\xEF\xBF\xBDz\xEF\xBF\xBD\xEF\xBF\xBD");
    std::cout << "  -> glTF writer PASS!\n";
}

// Buffer chỉ giữ đúng byteLength byte (file .bin thường dài hơn vì phần đệm), và chunk BIN chỉ thuộc về buffer đầu tiên.
void TestGltfReaderBufferLengths()
{
    std::cout << "[RUN] Reading buffers that hold more than they declare...\n";
    using Bytes = std::vector<unsigned char>;
    const auto root = WriteModelFiles("ip_gltf_buffers", {{"my data.bin", "abcdef"}});
    const std::string members =
        R"("buffers":[{"byteLength":3,"uri":"my%20data.bin"},)"
        R"({"byteLength":2,"uri":"data:;base64,AAECAwQ="},{"byteLength":0,"uri":"my%20data.bin"}])";
    const GltfDocument files = GltfReader::Read(AsBytes(GltfJson(members)), root);
    assert(files.Buffers.size() == 3);
    assert(files.Buffers[0].Data == (Bytes{'a', 'b', 'c'}));
    assert(files.Buffers[1].Data == (Bytes{0, 1}) && files.Buffers[2].Data.empty());

    // Buffer thứ hai không có uri không được lấy chunk BIN, nên đọc qua nó bị từ chối thay vì đọc nhầm dữ liệu.
    const std::string json =
        GltfJson(R"("buffers":[{"byteLength":2},{"byteLength":2}],"bufferViews":[{"buffer":1,"byteLength":2}])");
    const GltfDocument glb = GltfReader::Read(AsBytes(GlbBytes({{GlbJsonChunk, json}, {GlbBinChunk, "abcd"}})), {});
    assert(glb.Buffers[0].Data == (Bytes{'a', 'b'}) && glb.Buffers[1].Data.empty());
    bool refused = false;
    try
    {
        GltfAccessorReader(glb).ReadBytes(0);
    }
    catch (const GltfError&)
    {
        refused = true;
    }
    assert(refused);
    std::filesystem::remove_all(root);
    std::cout << "  -> Buffer lengths PASS!\n";
}
}

std::vector<TestCase> GetGltfFileTests()
{
    return {
        {"GltfUri", TestGltfUri},
        {"GltfReaderReadsFixtures", TestGltfReaderReadsFixtures},
        {"GltfReaderValues", TestGltfReaderValues},
        {"GltfReaderRejects", TestGltfReaderRejects},
        {"GltfAccessorValues", TestGltfAccessorValues},
        {"GltfAccessorBounds", TestGltfAccessorBounds},
        {"GltfWriterRoundTrip", TestGltfWriterRoundTrip},
        {"GltfWriterRoundTripGlb", TestGltfWriterRoundTripGlb},
        {"GltfWriterSmallDocument", TestGltfWriterSmallDocument},
        {"GltfReaderBufferLengths", TestGltfReaderBufferLengths},
    };
}
