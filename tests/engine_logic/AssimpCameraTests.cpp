#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include <Model/Importers/AssimpModelImporter/AssimpCameraReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <assimp/commonMetaData.h>
#include <assimp/scene.h>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    // Camera "eye" ở (0, 0, 5) nhìn theo -Z, và một tam giác.
    const char* const CameraDae = R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><unit meter="1"/><up_axis>Y_UP</up_axis></asset>
<library_cameras><camera id="cam" name="cam"><optics><technique_common><perspective>
<xfov>90</xfov><aspect_ratio>2</aspect_ratio><znear>0.5</znear><zfar>50</zfar>
</perspective></technique_common></optics></camera></library_cameras>
<library_geometries><geometry id="g"><mesh>
<source id="p"><float_array id="pa" count="9">0 0 0 1 0 0 0 1 0</float_array><technique_common>
<accessor source="#pa" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s">
<node id="eye" name="eye"><translate>0 0 5</translate><instance_camera url="#cam"/></node>
<node id="tri" name="tri"><instance_geometry url="#g"/></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene>
</COLLADA>
)";

    // Như trên bằng FBX, đơn vị centimet. Camera của FBX nhìn theo +X của node.
    const char* const CameraFbx = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  { FBXVersion: 7400 }
GlobalSettings:  { Properties70:  { P: "UnitScaleFactor", "double", "Number", "",1 } }
Objects:  {
	NodeAttribute: 100, "NodeAttribute::eye", "Camera" {
		Properties70:  {
			P: "FieldOfView", "FieldOfView", "", "A",90
			P: "AspectWidth", "double", "Number", "",200
			P: "AspectHeight", "double", "Number", "",100
			P: "NearPlane", "double", "Number", "",50
			P: "FarPlane", "double", "Number", "",5000
		}
		TypeFlags: "Camera"
	}
	Model: 200, "Model::eye", "Camera" { Properties70:  { P: "Lcl Translation", "Lcl Translation", "", "A",0,0,500 } }
	Geometry: 300, "Geometry::tri", "Mesh" {
		Vertices: *9 { a: 0,0,0,100,0,0,0,100,0 }
		PolygonVertexIndex: *3 { a: 0,1,-3 }
	}
	Model: 400, "Model::tri", "Mesh" { }
}
Connections:  { C: "OO",200,0
	C: "OO",100,200
	C: "OO",400,0
	C: "OO",300,400 }
)";

    const Model::ImportedNode& Find(const Model::ImportedScene& scene, const std::string& name)
    {
        return scene.Nodes[IndexOf(scene, name)];
    }

    // Camera của node; dừng test khi node không có camera.
    const Model::ImportedCamera& CameraOf(const Model::ImportedNode& node)
    {
        if (!node.Camera)
        {
            assert(false && "the node has no camera");
            std::abort();
        }
        return *node.Camera;
    }

    std::unique_ptr<Model::ImportedScene> ImportText(const std::string& name, const char* text, size_t maxEntities)
    {
        const auto root = WriteModelFiles("ip_assimp_camera", {{name, text}});
        auto scene = Model::AssimpSceneImporter(nullptr).ImportScene((root / name).string().c_str(), maxEntities);
        std::filesystem::remove_all(root);
        assert(scene);
        return scene;
    }

    void TestSceneImportCameraCollada()
    {
        std::cout << "[RUN] Reading the camera of a COLLADA file...\n";
        const auto scene = ImportText("cam.dae", CameraDae, 1000);
        const Model::ImportedCamera& camera = CameraOf(Find(*scene, "eye"));
        assert(FloatEqual(camera.FovY, 0.92730f, 1e-3f));
        assert(FloatEqual(camera.NearClip, 0.5f) && FloatEqual(camera.FarClip, 50.0f));
        assert(!camera.HasFixedAspectRatio && !HasWarning(*scene, "camera"));
        std::cout << "  -> COLLADA camera PASS!\n";
    }

    // <unit meter> của COLLADA đổi mặt cắt của camera sang mét, dù trục nào của file hướng lên.
    void TestSceneImportCameraColladaUnit()
    {
        std::cout << "[RUN] Clip planes of a COLLADA camera in meters...\n";
        for (const char* up : {"Y_UP", "Z_UP"})
        {
            std::string text = CameraDae;
            const auto replace = [&text](const std::string& from, const std::string& to) {
                const size_t at = text.find(from);
                assert(at != std::string::npos);
                text.replace(at, from.size(), to);
            };
            replace("meter=\"1\"", "meter=\"0.01\"");
            replace("Y_UP", up);
            replace("<znear>0.5</znear><zfar>50</zfar>", "<znear>50</znear><zfar>5000</zfar>");
            const auto scene = ImportText("cam.dae", text.c_str(), 1000);
            const Model::ImportedCamera& camera = CameraOf(Find(*scene, "eye"));
            assert(FloatEqual(camera.NearClip, 0.5f) && FloatEqual(camera.FarClip, 50.0f));
        }
        std::cout << "  -> COLLADA camera units PASS!\n";
    }

    void TestSceneImportCameraFbx()
    {
        std::cout << "[RUN] Reading the camera of an FBX file...\n";
        const auto scene = ImportText("cam.fbx", CameraFbx, 1000);
        const int eye = IndexOf(*scene, "eye");
        assert(!scene->Nodes[eye].Camera);
        const auto child = std::ranges::find_if(scene->Nodes, [&](const Model::ImportedNode& node) {
            return node.Parent == eye && node.Camera;
        });
        assert(child != scene->Nodes.end());
        assert(Vec3Equal(child->Position, {0, 0, 0}));
        assert(Vec3Equal(child->Rotation * glm::vec3(0, 0, -1), {1, 0, 0}));
        const Model::ImportedCamera& camera = CameraOf(*child);
        assert(FloatEqual(camera.FovY, 0.92730f, 1e-3f));
        assert(FloatEqual(camera.NearClip, 0.5f) && FloatEqual(camera.FarClip, 50.0f));
        assert(Vec3Equal(scene->Nodes[eye].Position, {0, 0, 5}));
        std::cout << "  -> FBX camera PASS!\n";
    }

    // Camera của một file không phải FBX, ở gốc node và nhìn theo -Z.
    aiCamera MakeCamera(const char* name)
    {
        aiCamera camera;
        camera.mName.Set(name);
        camera.mLookAt = aiVector3D(0.0f, 0.0f, -1.0f);
        camera.mHorizontalFOV = glm::half_pi<float>();
        camera.mClipPlaneNear = 0.5f;
        camera.mClipPlaneFar = 50.0f;
        return camera;
    }

    // Đọc các camera vào một cảnh có đúng một node "eye".
    Model::ImportedScene ReadCameras(const std::vector<aiCamera>& cameras)
    {
        aiScene scene; // giải phóng các camera
        scene.mNumCameras = static_cast<unsigned int>(cameras.size());
        scene.mCameras = new aiCamera*[cameras.size()];
        for (size_t i = 0; i < cameras.size(); ++i)
        {
            scene.mCameras[i] = new aiCamera(cameras[i]);
        }
        Model::ImportedScene result;
        result.Nodes.emplace_back().Name = "eye";
        Model::AssimpCameraReader::Read(scene, {{"eye", 0}}, result);
        return result;
    }

    void TestSceneImportCameraCases()
    {
        std::cout << "[RUN] Cameras that Assimp can give...\n";
        {
            const Model::ImportedScene scene = ReadCameras({MakeCamera("eye")});
            const Model::ImportedCamera& camera = CameraOf(scene.Nodes[0]);
            assert(scene.Nodes.size() == 1 && scene.Warnings.empty());
            assert(FloatEqual(camera.FovY, 2.0f * std::atan(1.0f / (16.0f / 9.0f))));
            assert(camera.AspectRatio == 0.0f);
        }
        {
            aiCamera flat = MakeCamera("eye");
            flat.mClipPlaneFar = flat.mClipPlaneNear;
            aiCamera empty = MakeCamera("eye");
            empty.mClipPlaneFar = 0.0f; // ImportedCamera coi 0 là không giới hạn, còn Assimp thì không
            aiCamera narrow = MakeCamera("eye");
            narrow.mHorizontalFOV = 0.01f;
            for (const aiCamera& camera : {flat, empty, narrow})
            {
                const Model::ImportedScene scene = ReadCameras({camera});
                assert(scene.Nodes.size() == 1 && !scene.Nodes[0].Camera);
                assert(HasWarning(scene, "view that can't be drawn"));
            }
        }
        {
            const Model::ImportedScene scene = ReadCameras({MakeCamera("nowhere")});
            assert(scene.Nodes.size() == 1 && !scene.Nodes[0].Camera);
            assert(HasWarning(scene, "is not on any node"));
        }
        {
            aiCamera second = MakeCamera("eye");
            second.mClipPlaneNear = 1.0f;
            const Model::ImportedScene scene = ReadCameras({MakeCamera("eye"), second});
            assert(scene.Nodes.size() == 1);
            assert(FloatEqual(CameraOf(scene.Nodes[0]).NearClip, 0.5f));
            assert(HasWarning(scene, "more than one camera"));
        }
        std::cout << "  -> Camera cases PASS!\n";
    }

    // Chỉ COLLADA để đơn vị của file ở transform của node gốc: scale ở gốc của file khác không đổi mặt cắt.
    void TestSceneImportCameraRootScale()
    {
        std::cout << "[RUN] A scaled root node and the clip planes...\n";
        const auto nearClipUnderScaledRoot = [](const char* format) {
            aiScene scene; // giải phóng camera, node và metadata
            scene.mRootNode = new aiNode("root");
            aiMatrix4x4::Scaling(aiVector3D(0.01f, 0.01f, 0.01f), scene.mRootNode->mTransformation);
            scene.mMetaData = aiMetadata::Alloc(1);
            scene.mMetaData->Set(0, AI_METADATA_SOURCE_FORMAT, aiString(format));
            scene.mNumCameras = 1;
            scene.mCameras = new aiCamera*[1]{new aiCamera(MakeCamera("eye"))};
            scene.mCameras[0]->mHorizontalFOV = glm::quarter_pi<float>(); // FBX đọc là nửa góc: π/2 thì không vẽ được
            Model::ImportedScene result;
            result.Nodes.emplace_back().Name = "eye";
            Model::AssimpCameraReader::Read(scene, {{"eye", 0}}, result);
            return CameraOf(result.Nodes[0]).NearClip;
        };
        assert(FloatEqual(nearClipUnderScaledRoot("Collada Importer"), 0.005f));
        assert(FloatEqual(nearClipUnderScaledRoot("Autodesk FBX Importer"), 0.5f));
        assert(FloatEqual(nearClipUnderScaledRoot("Blender 3D Studio Scene Importer"), 0.5f));
        std::cout << "  -> Scaled root PASS!\n";
    }

    // Một chunk của file 3DS: mã 2 byte, độ dài cả chunk 4 byte, rồi nội dung (little-endian).
    std::string Chunk(std::uint16_t id, const std::string& body)
    {
        const auto length = static_cast<std::uint32_t>(body.size() + 6);
        std::string chunk(reinterpret_cast<const char*>(&id), sizeof(id));
        chunk.append(reinterpret_cast<const char*>(&length), sizeof(length));
        return chunk + body;
    }

    template <typename T>
    std::string Raw(std::initializer_list<T> values)
    {
        return {reinterpret_cast<const char*>(values.begin()), values.size() * sizeof(T)};
    }

    // Assimp đưa vị trí camera của 3DS vào cả node lẫn mPosition, và mặt cắt gần là 0 khi file không ghi: không đọc
    // camera nào của định dạng này.
    void TestSceneImportCamera3ds()
    {
        std::cout << "[RUN] Refusing the cameras of a 3DS file...\n";
        const std::string mesh = Chunk(
            0x4100,
            Chunk(0x4110, Raw<std::uint16_t>({3}) + Raw<float>({0, 0, 0, 1, 0, 0, 0, 1, 0})) +
                Chunk(0x4120, Raw<std::uint16_t>({1, 0, 1, 2, 0}))
        );
        // Vị trí, điểm nhìn, góc nghiêng, tiêu cự; chunk 0x4720 là hai mặt cắt.
        const std::string view = Raw<float>({0, 0, 5, 0, 0, 0, 0, 35});
        const std::string objects = Chunk(0x4000, std::string("tri") + '\0' + mesh) +
            Chunk(0x4000, std::string("bare") + '\0' + Chunk(0x4700, view)) +
            Chunk(0x4000, std::string("ranged") + '\0' + Chunk(0x4700, view + Chunk(0x4720, Raw<float>({1, 100}))));
        const auto root = WriteModelFiles("ip_assimp_camera_3ds", {});
        {
            const std::string file = Chunk(0x4D4D, Chunk(0x3D3D, objects));
            std::ofstream stream(root / "cam.3ds", std::ios::binary);
            stream.write(file.data(), static_cast<std::streamsize>(file.size()));
        }
        const auto scene = Model::AssimpSceneImporter(nullptr).ImportScene((root / "cam.3ds").string().c_str(), 1000);
        std::filesystem::remove_all(root);
        assert(scene && scene->CountMeshes() == 1);
        assert(std::ranges::none_of(scene->Nodes, [](const Model::ImportedNode& node) { return !!node.Camera; }));
        assert(HasWarning(*scene, "camera 'bare' is not read: the cameras of a 3DS file are not read"));
        assert(HasWarning(*scene, "camera 'ranged' is not read: the cameras of a 3DS file are not read"));
        assert(!HasWarning(*scene, "can't be drawn"));
        std::cout << "  -> 3DS cameras PASS!\n";
    }

    void TestSceneImportCameraFlattened()
    {
        std::cout << "[RUN] Cameras of a model merged into one node...\n";
        const auto scene = ImportText("cam.dae", CameraDae, 1);
        assert(scene->Flattened && scene->Nodes.size() == 1 && !scene->Nodes[0].Camera);
        assert(HasWarning(*scene, "1 camera(s) are not read"));
        std::cout << "  -> Flattened cameras PASS!\n";
    }
} // namespace

std::vector<TestCase> GetAssimpCameraTests()
{
    return {
        {"SceneImportCameraCollada", TestSceneImportCameraCollada},
        {"SceneImportCameraColladaUnit", TestSceneImportCameraColladaUnit},
        {"SceneImportCameraFbx", TestSceneImportCameraFbx},
        {"SceneImportCameraCases", TestSceneImportCameraCases},
        {"SceneImportCameraRootScale", TestSceneImportCameraRootScale},
        {"SceneImportCamera3ds", TestSceneImportCamera3ds},
        {"SceneImportCameraFlattened", TestSceneImportCameraFlattened},
    };
}
