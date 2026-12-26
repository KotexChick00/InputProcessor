#pragma once
#include "../../ActiveAssert.hpp"
#include "ShadowApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Environment/BrdfLut.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Resource/ICubeMap.hpp>
#include <glm/glm.hpp>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// Environment lighting: the float cubemap of an HDR image, the linear light read back from a cubemap, and the
// cubemap filtered with the specular lobe.
class EnvironmentApplication : public CoreEngine::Application
{
public:
    explicit EnvironmentApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::BaseResourceManager& GetResources()
    {
        return *CoreEngine::ECS::SystemManager::GetInstance()
                    .GetSystem<CoreEngine::RendererSystem>()
                    ->GetResourceManager();
    }

    // A Radiance .hdr panorama of one color, written without run length encoding.
    static std::string WritePanorama(int width, int height, const glm::vec3& color)
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "inputprocessor_environment.hdr";
        std::ofstream file(path, std::ios::binary);
        file << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " << height << " +X " << width << "\n";
        int exponent = 0;
        static_cast<void>(std::frexp(std::max(color.r, std::max(color.g, color.b)), &exponent));
        const float scale = std::ldexp(1.f, 8 - exponent);
        const unsigned char texel[4] = {
            static_cast<unsigned char>(color.r * scale),
            static_cast<unsigned char>(color.g * scale),
            static_cast<unsigned char>(color.b * scale),
            static_cast<unsigned char>(exponent + 128)};
        for (int index = 0; index < width * height; ++index)
        {
            file.write(reinterpret_cast<const char*>(texel), sizeof(texel));
        }
        return path.string();
    }

    static CoreEngine::CubeMapHdrFaces CreateFaces(int size, const glm::vec3& color)
    {
        CoreEngine::CubeMapHdrFaces faces;
        faces.Size = size;
        for (std::vector<float>& face : faces.Faces)
        {
            for (int texel = 0; texel < size * size; ++texel)
            {
                face.insert(face.end(), {color.r, color.g, color.b});
            }
        }
        return faces;
    }

    static glm::vec3 GetTexel(const CoreEngine::CubeMapHdrFaces& faces, size_t face, int column, int row)
    {
        const size_t index = static_cast<size_t>(row * faces.Size + column) * 3;
        return {faces.Faces[face][index], faces.Faces[face][index + 1], faces.Faces[face][index + 2]};
    }

    // Every texel of the level read with maxSize has the color, within 1 %.
    static void CheckColor(const CoreEngine::ICubeMap& cubeMap, unsigned int maxSize, const glm::vec3& color)
    {
        CoreEngine::CubeMapHdrFaces faces;
        const bool isRead = cubeMap.ReadFaces(maxSize, faces);
        assert(isRead && faces.IsValid() && faces.Size <= static_cast<int>(maxSize));
        float largestError = 0.f;
        for (const std::vector<float>& face : faces.Faces)
        {
            for (size_t index = 0; index < face.size(); ++index)
            {
                const float expected = color[static_cast<int>(index % 3)];
                largestError = std::max(largestError, std::abs(face[index] - expected) / std::max(expected, 0.01f));
            }
        }
        std::cout << "  environment: " << faces.Size << " texel faces, largest error " << largestError << "\n";
        assert(largestError <= 0.01f);
    }

    void CheckHdrImage()
    {
        const glm::vec3 color(3.f, 1.f, 0.5f); // Above 1: kept by a float cubemap only
        const std::string file = WritePanorama(64, 32, color);
        const CoreEngine::ICubeMap* cubeMap = GetResources().CreateCubeMapFromFile(file);
        std::remove(file.c_str());
        assert(cubeMap != nullptr && cubeMap->IsLinear());
        CheckColor(*cubeMap, 64, color);
        CheckColor(*cubeMap, 4, color); // A mip level
    }

    void CheckDisplayedColors()
    {
        CoreEngine::CubeMapFaceImages faces;
        faces.Size = 16;
        faces.Channels = 3;
        for (std::vector<unsigned char>& face : faces.Faces)
        {
            for (int texel = 0; texel < faces.Size * faces.Size; ++texel)
            {
                face.insert(face.end(), {128, 64, 255});
            }
        }
        CoreEngine::ICubeMap* cubeMap = GetResources().CreateCubeMapFromFaces(faces);
        assert(cubeMap != nullptr && !cubeMap->IsLinear());
        const glm::vec3 linear = glm::pow(glm::vec3(128.f, 64.f, 255.f) / 255.f, glm::vec3(2.2f));
        CheckColor(*cubeMap, 16, linear);

        // Its filtered cubemap holds linear light: the same color decoded, at every roughness
        const CoreEngine::ICubeMap* filtered = GetResources().CreatePrefilteredCubeMap(*cubeMap);
        assert(filtered != nullptr && filtered->IsLinear());
        CheckColor(*filtered, 128, linear);
        CheckColor(*filtered, 8, linear);
    }

    // Light from the +X face only: the mirror level shows it where it is, the roughest one spreads it over the
    // directions around, never to the opposite side.
    void CheckSpread()
    {
        CoreEngine::CubeMapHdrFaces faces = CreateFaces(128, glm::vec3(0.f));
        faces.Faces[0] = CreateFaces(128, glm::vec3(4.f)).Faces[0];
        CoreEngine::ICubeMap* source = GetResources().CreateCubeMapFromHdrFaces(faces);
        assert(source != nullptr);
        const CoreEngine::ICubeMap* filtered = GetResources().CreatePrefilteredCubeMap(*source);
        assert(filtered != nullptr);

        CoreEngine::CubeMapHdrFaces mirror;
        CoreEngine::CubeMapHdrFaces rough;
        const bool isRead = filtered->ReadFaces(128, mirror) && filtered->ReadFaces(8, rough);
        assert(isRead);
        const int middle = mirror.Size / 2;
        const float mirrorLit = GetTexel(mirror, 0, middle, middle).r;
        const float mirrorSide = GetTexel(mirror, 2, middle, middle).r;
        const float roughLit = GetTexel(rough, 0, rough.Size / 2, rough.Size / 2).r;
        const float roughSide = GetTexel(rough, 2, rough.Size / 2, rough.Size / 2).r;
        const float roughBack = GetTexel(rough, 1, rough.Size / 2, rough.Size / 2).r;
        std::cout << "  environment: mirror " << mirrorLit << " lit, " << mirrorSide << " side; rough " << roughLit
                  << " lit, " << roughSide << " side, " << roughBack << " back\n"
                  << std::flush;
        assert(std::abs(mirrorLit - 4.f) < 0.05f && mirrorSide < 0.01f);
        assert(roughLit > 1.f && roughLit < 4.f);
        assert(roughSide > 0.2f && roughSide < roughLit);
        assert(roughBack < 0.05f);
    }

    static CoreEngine::RendererSystem* GetRenderer()
    {
        return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
    }

    // A plane filling the view of a camera that looks straight down at it, lit by nothing but the sky.
    void CreateScene()
    {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        auto* viewerTransform = viewer.AddComponent<CoreEngine::TransformComponent>();
        viewerTransform->SetPosition(glm::vec3(0, 12, 0));
        viewerTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        mCamera = viewer.AddComponent<CoreEngine::CameraComponent>();
        mCamera->SetOrthographic(4.0f, 0.1f, 100.0f);
        mPlane = ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        mPlane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.TextureCoordinates.assign(data.Positions.size(), glm::vec2(0.5f));
        });
        mSky = CoreEngine::Node::Create("Sky");
        mSky->AddComponent<CoreEngine::SkyboxComponent>();
        // A light that gives nothing: a scene without any gets a default one
        mLamp = CoreEngine::ECS::CreateActor();
        auto* lampTransform = mLamp.AddComponent<CoreEngine::TransformComponent>();
        lampTransform->SetPosition(glm::vec3(0, 1, 0));
        lampTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        mLamp.AddComponent<CoreEngine::DirectionalLightComponent>()->Intensity = 0.f;
    }

    void SetSky(CoreEngine::ICubeMap* cubeMap) { mSky->GetComponent<CoreEngine::SkyboxComponent>()->CubeMap = cubeMap; }

    void SetPlane(const glm::vec3& normal, const glm::vec3& color, float metallic, float roughness)
    {
        mPlane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([&](CoreEngine::MeshData& data) {
            data.Normals.assign(data.Positions.size(), glm::normalize(normal));
        });
        auto& material =
            mPlane.GetComponent<CoreEngine::MeshMaterialComponent>()
                ->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        material.BaseColor = CoreEngine::ColorRGBA(color.r, color.g, color.b, 1.f);
        material.Metallic = metallic;
        material.Roughness = roughness;
    }

    static glm::ivec3 RenderAndRead()
    {
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(viewport.Width / 2),
            static_cast<GLint>(viewport.Height / 2),
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return {pixel[0], pixel[1], pixel[2]};
    }

    static glm::ivec3 Encode(const glm::vec3& light)
    {
        return glm::ivec3(glm::round(glm::pow(glm::clamp(light, 0.f, 1.f), glm::vec3(1 / 2.2f)) * 255.f));
    }

    void Check(const char* name, const glm::ivec3& pixel, const glm::ivec3& expected)
    {
        const glm::ivec3 difference = glm::abs(pixel - expected);
        const bool matches = std::max({difference.r, difference.g, difference.b}) <= 3;
        std::cout << "  environment, " << name << ": " << pixel.r << " " << pixel.g << " " << pixel.b << ", expected "
                  << expected.r << " " << expected.g << " " << expected.b << (matches ? "" : "  <- WRONG") << "\n";
        mAllMatch = mAllMatch && matches;
    }

    // A sky of one color lights like the flat ambient: the split-sum is exact for it (10.5.2).
    void CheckUniformSky()
    {
        const glm::vec3 sky(0.5f, 0.25f, 0.125f);
        SetSky(GetResources().CreateCubeMapFromHdrFaces(CreateFaces(32, sky)));
        const glm::vec3 up(0, 1, 0);
        const glm::vec3 base(0.2f, 0.6f, 1.f);

        SetPlane(up, glm::vec3(1.f), 0.f, 1.f);
        Check("uniform sky, white", RenderAndRead(), Encode(sky));
        const glm::vec2 rough = CoreEngine::IntegrateBrdf(1.f, 0.8f, 2048);
        const float reflected = 0.04f * rough.x + rough.y;
        SetPlane(up, base, 0.f, 0.8f);
        Check("uniform sky, dielectric", RenderAndRead(), Encode(sky * (base * (1.f - reflected) + reflected)));
        const glm::vec2 smooth = CoreEngine::IntegrateBrdf(1.f, 0.3f, 2048);
        SetPlane(up, base, 1.f, 0.3f);
        Check("uniform sky, metal", RenderAndRead(), Encode(sky * (base * smooth.x + smooth.y)));

        CoreEngine::LightManager& lights = CoreEngine::LightManager::GetInstance();
        lights.SetEnvironmentSettings({true, 0.5f});
        SetPlane(up, glm::vec3(1.f), 0.f, 1.f);
        Check("half intensity", RenderAndRead(), Encode(sky * 0.5f));
        lights.SetEnvironmentSettings({false, 1.f});
        Check("off: the black ambient", RenderAndRead(), glm::ivec3(0));
        lights.SetEnvironmentSettings({});

        // An ordinary image lights with its displayed colors, and a change of the sky is followed
        CoreEngine::CubeMapFaceImages faces;
        faces.Size = 16;
        faces.Channels = 3;
        for (std::vector<unsigned char>& face : faces.Faces)
        {
            face.assign(static_cast<size_t>(faces.Size) * faces.Size * 3, 128);
        }
        SetSky(GetResources().CreateCubeMapFromFaces(faces));
        Check("another sky, 8 bit", RenderAndRead(), glm::ivec3(128));

        // Phong stays as it is
        mPlane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        Check("Phong, no light", RenderAndRead(), glm::ivec3(0));
    }

    // Light from one side of the world only: toward +Z and +X of the world, whichever face of the cubemap that is.
    void CheckDirections()
    {
        const glm::vec3 toward[] = {{0.f, 0.f, 1.f}, {1.f, 0.f, 0.f}};
        const size_t faces[] = {5, 0}; // GetCubeMapDirection: world +Z is the cubemap's -Z
        for (int side = 0; side < 2; ++side)
        {
            CoreEngine::CubeMapHdrFaces sky = CreateFaces(64, glm::vec3(0.f));
            sky.Faces[faces[side]] = CreateFaces(64, glm::vec3(0.5f)).Faces[0];
            SetSky(GetResources().CreateCubeMapFromHdrFaces(sky));
            const glm::vec3 up(0, 1, 0);

            // A mirror tilted by 45 degrees shows the camera that side
            SetPlane(up + toward[side], glm::vec3(1.f), 1.f, 0.05f);
            Check("mirror toward the light", RenderAndRead(), Encode(glm::vec3(0.5f)));
            SetPlane(up - toward[side], glm::vec3(1.f), 1.f, 0.05f);
            Check("mirror away from it", RenderAndRead(), glm::ivec3(0));

            // A matte surface gets more of it the more it faces it
            SetPlane(up + toward[side], glm::vec3(1.f), 0.f, 1.f);
            const int facing = RenderAndRead().r;
            SetPlane(up - toward[side], glm::vec3(1.f), 0.f, 1.f);
            const int turned = RenderAndRead().r;
            std::cout << "  environment, matte facing " << facing << ", turned away " << turned << "\n";
            assert(facing > turned + 40);
        }
    }

    // The default light stands in for lights the scene lacks. A sky that lights the PBR materials is one of them, so
    // they get no default light on top of it; Phong, which the sky does not light, keeps it.
    void CheckDefaultLight()
    {
        const glm::vec3 sky(0.25f);
        SetSky(GetResources().CreateCubeMapFromHdrFaces(CreateFaces(32, sky)));
        SetPlane(glm::vec3(0, 1, 0), glm::vec3(1.f), 0.f, 1.f);
        const auto removeLamp = [this] {
            mLamp.RemoveComponent<CoreEngine::DirectionalLightComponent>();
        };
        const auto addLamp = [this] {
            auto* lamp = mLamp.AddComponent<CoreEngine::DirectionalLightComponent>();
            lamp->Intensity = 0.f;
            return lamp;
        };

        removeLamp();
        Check("no light in the scene: the sky alone", RenderAndRead(), Encode(sky));

        CoreEngine::LightManager& lights = CoreEngine::LightManager::GetInstance();
        lights.SetEnvironmentSettings({false, 1.f});
        const int withoutSky = RenderAndRead().r;
        auto* lamp = addLamp();
        lamp->SetEnabled(false);
        const int lampOff = RenderAndRead().r;
        lights.SetEnvironmentSettings({});

        lamp->SetEnabled(true);
        lamp->Intensity = 0.5f;
        const int withLamp = RenderAndRead().r;

        removeLamp();
        mPlane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        const glm::ivec3 phongUnderSky = RenderAndRead();
        SetSky(nullptr);
        const glm::ivec3 phongWithoutSky = RenderAndRead();
        addLamp();

        std::cout << "  environment, default light: PBR without sky lighting " << withoutSky << ", its lamp off "
                  << lampOff << ", with a lamp " << withLamp << ", Phong " << phongUnderSky.r << " under the sky, "
                  << phongWithoutSky.r << " without\n"
                  << std::flush;
        assert(withoutSky > 100);              // PBR keeps the default light when no sky lights it
        assert(lampOff < withoutSky - 30);     // A light that is off keeps the default one away
        assert(withLamp > Encode(sky).r + 30); // A light of the scene adds to the sky
        assert(phongUnderSky == phongWithoutSky && phongUnderSky.r > 100);
    }

    // An HDR sky is exposed and tone mapped like the surfaces in front of it.
    void CheckSkyDisplay()
    {
        SetSky(GetResources().CreateCubeMapFromHdrFaces(CreateFaces(32, glm::vec3(0.5f))));
        mPlane.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        Check("sky", RenderAndRead(), Encode(glm::vec3(0.5f)));
        mCamera->SetExposure(-1.f);
        Check("sky at -1 EV", RenderAndRead(), Encode(glm::vec3(0.25f)));
        mCamera->SetExposure(0.f);
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::Reinhard);
        Check("sky, Reinhard", RenderAndRead(), Encode(glm::vec3(1.f / 3.f)));
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::None);
    }

    void OnLoopClient() override
    {
        CheckHdrImage();
        CheckDisplayedColors();
        CheckSpread();
        CreateScene();
        CoreEngine::LightManager& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ColorRGBA ambient = lights.GetAmbient();
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
        CheckUniformSky();
        CheckDirections();
        CheckDefaultLight();
        CheckSkyDisplay();
        lights.SetAmbient(ambient);
        mSky.reset();
        std::cout << std::flush;
        assert(mAllMatch);
        assert(glGetError() == GL_NO_ERROR);
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::CameraComponent* mCamera = nullptr;
    CoreEngine::ECS::Actor mPlane;
    CoreEngine::ECS::Actor mLamp;
    Unique<CoreEngine::Node> mSky;
    bool mAllMatch = true;
};
