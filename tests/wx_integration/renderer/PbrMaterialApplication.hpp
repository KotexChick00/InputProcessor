#pragma once
#include "../../ActiveAssert.hpp"
#include "GltfMaterialApplication.hpp"
#include "ShadowApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// PBR materials drawn by the real renderer: a plane seen from straight above, whose normal, light and material change. The
// expected pixels come from the formulas of the glTF specification (appendix B) written out in full here, times pi: the
// engine's 1 lx shows a white surface as white (DirectionalLightComponent.hpp). The shader uses their simplified forms.
class PbrMaterialApplication : public CoreEngine::Application
{
public:
    explicit PbrMaterialApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return GltfMaterialApplication::GetRenderer(); }

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        auto* viewerTransform = viewer.AddComponent<CoreEngine::TransformComponent>();
        viewerTransform->SetPosition(glm::vec3(0, 12, 0));
        viewerTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera = viewer.AddComponent<CoreEngine::CameraComponent>();
        camera->SetOrthographic(4.0f, 0.1f, 100.0f);

        plane = ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.TextureCoordinates.assign(data.Positions.size(), glm::vec2(0.5f));
            data.Colors.assign(data.Positions.size(), CoreEngine::ColorRGBA(0.25f, 0.5f, 1.0f));
        });

        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        sunTransform = lamp.AddComponent<CoreEngine::TransformComponent>();
        sun = lamp.AddComponent<CoreEngine::DirectionalLightComponent>();
        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    // A new material on the plane: a rough white dielectric.
    CoreEngine::PbrMaterialData& ResetMaterial()
    {
        auto& material =
            plane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        material.Metallic = 0.0f;
        return material;
    }

    void SetNormal(const glm::vec3& normal)
    {
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([&](CoreEngine::MeshData& data) {
            data.Normals.assign(data.Positions.size(), normal);
        });
    }

    void SetSun(const glm::vec3& toLight, float intensity)
    {
        sunTransform->SetForward(-toLight, std::abs(toLight.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
        sun->Intensity = intensity;
    }

    glm::ivec3 RenderAndRead(const glm::vec3& world = glm::vec3(0)) const
    {
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const glm::vec3 screen = glm::project(
            world,
            camera->GetViewMatrix(),
            camera->GetProjectionMatrix(),
            glm::vec4(0, 0, viewport.Width, viewport.Height)
        );
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return {pixel[0], pixel[1], pixel[2]};
    }

    static glm::ivec3 Encode(const glm::vec3& light)
    {
        return glm::ivec3(glm::round(glm::pow(glm::clamp(light, 0.0f, 1.0f), glm::vec3(1 / 2.2f)) * 255.0f));
    }

    static float DecodeSrgb(int value)
    {
        const float encoded = static_cast<float>(value) / 255.0f;
        return encoded <= 0.04045f ? encoded / 12.92f : std::pow((encoded + 0.055f) / 1.055f, 2.4f);
    }

    // The light the surface sends to the camera (straight above) from a light of 1 lx.
    static glm::vec3 Reflect(
        const glm::vec3& base, float metallic, float roughness, const glm::vec3& normal, const glm::vec3& toLight
    )
    {
        const float pi = glm::pi<float>();
        const glm::vec3 view(0, 1, 0), half = glm::normalize(toLight + view);
        const float cosLight = glm::dot(normal, toLight), cosView = glm::dot(normal, view);
        const float alpha2 = std::pow(roughness, 4.0f);

        const float cosHalf = glm::dot(normal, half);
        const float distribution = alpha2 / (pi * std::pow(cosHalf * cosHalf * (alpha2 - 1.0f) + 1.0f, 2.0f));
        const auto lambda = [&](float cosine) {
            return (std::sqrt(1.0f + alpha2 * (1.0f - cosine * cosine) / (cosine * cosine)) - 1.0f) / 2.0f;
        };
        const float masking = 1.0f / (1.0f + lambda(cosLight) + lambda(cosView));
        const glm::vec3 specular(distribution * masking / (4.0f * cosLight * cosView));

        const float grazing = std::pow(1.0f - glm::dot(view, half), 5.0f);
        const glm::vec3 dielectric = glm::mix(base / pi, specular, 0.04f + 0.96f * grazing);
        const glm::vec3 metal = specular * (base + (1.0f - base) * grazing);
        return pi * cosLight * glm::mix(dielectric, metal, metallic);
    }

    void Check(const std::string& name, const glm::ivec3& pixel, const glm::ivec3& expected)
    {
        const glm::ivec3 difference = glm::abs(pixel - expected);
        const bool matches = std::max({difference.r, difference.g, difference.b}) <= 2;
        std::cout << "  " << name << ": " << pixel.r << " " << pixel.g << " " << pixel.b << ", expected " << expected.r
                  << " " << expected.g << " " << expected.b << (matches ? "" : "  <- WRONG") << "\n";
        allMatch = allMatch && matches;
    }

    // Values computed by hand, with the light, the camera and the normal in one line: D * pi = 1 / alpha^2, G2 = 1.
    void CheckByHand()
    {
        const glm::vec3 up(0, 1, 0);
        SetNormal(up);
        SetSun(up, 1.0f);
        ResetMaterial(); // 0.96 * 1 + 0.04 * 1 / 4 = 0.97
        Check("white dielectric, 1 lx", RenderAndRead(), glm::ivec3(251));
        CoreEngine::PbrMaterialData& black = ResetMaterial(); // 0.04 * 16 / 4 = 0.16
        black.BaseColor = CoreEngine::ColorRGBA(0, 0, 0);
        black.Roughness = 0.5f;
        Check("black dielectric, roughness 0.5", RenderAndRead(), glm::ivec3(111));
        CoreEngine::PbrMaterialData& metal = ResetMaterial(); // 0.5 * 1 / 4 = 0.125
        metal.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.5f, 0.5f);
        metal.Metallic = 1.0f;
        Check("grey metal, roughness 1", RenderAndRead(), glm::ivec3(99));
    }

    // A Phong material that reflects nothing shows its emissive color as it is (gamma encoded), times the texture, also on
    // a mesh without normals.
    void CheckPhongEmissive()
    {
        const glm::vec3 up(0, 1, 0);
        SetNormal(up);
        SetSun(up, 1.0f);
        auto& material =
            plane.GetComponent<CoreEngine::MeshMaterialComponent>()
                ->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        material.Diffuse = CoreEngine::ColorRGBA(0, 0, 0);
        material.Specular = CoreEngine::ColorRGBA(0, 0, 0);
        material.Emissive = CoreEngine::ColorRGBA(0.5f, 0.25f, 0.0f);
        Check("phong emissive", RenderAndRead(), {128, 64, 0});
        material.EmissiveTexture = CreateTexture({128, 255, 40, 255}, CoreEngine::TextureColorSpace::Linear);
        material.Emissive = CoreEngine::ColorRGBA(1.0f, 0.5f, 1.0f);
        Check("phong emissive texture", RenderAndRead(), {128, 128, 40});
        material.EmissiveTexture = nullptr;
        material.Emissive = CoreEngine::ColorRGBA(0, 0, 0);
        Check("phong without emissive", RenderAndRead(), {0, 0, 0});
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.Normals.clear();
        });
        material.Emissive = CoreEngine::ColorRGBA(0.5f, 0.0f, 0.0f);
        Check("phong emissive, no normals", RenderAndRead(), {128, 0, 0});
        SetNormal(up);
    }

    void CheckReflection()
    {
        const glm::vec3 base(0.8f, 0.3f, 0.1f);
        struct Case
        {
            const char* Name;
            glm::vec3 Normal, ToLight;
        };
        const Case cases[] = {
            {"straight", {0, 1, 0}, {0, 1, 0}},
            {"light at 60 degrees", {0, 1, 0}, glm::normalize(glm::vec3(std::sqrt(3.0f), 1, 0))},
            {"seen at 45 degrees", glm::normalize(glm::vec3(1, 1, 0)), glm::normalize(glm::vec3(2, 0.3f, 0.5f))},
            {"grazing", glm::normalize(glm::vec3(3, 0.6f, 0)), glm::normalize(glm::vec3(1, -0.9f, 0))}};
        for (const Case& test : cases)
        {
            SetNormal(test.Normal);
            for (const float metallic : {0.0f, 0.5f, 1.0f})
            {
                for (const float roughness : {0.1f, 0.3f, 0.6f, 1.0f})
                {
                    // As strong a light as it takes for the brightest channel to be 0.5
                    const glm::vec3 reflected = Reflect(base, metallic, roughness, test.Normal, test.ToLight);
                    const float intensity = 0.5f / std::max({reflected.r, reflected.g, reflected.b});
                    SetSun(test.ToLight, intensity);
                    CoreEngine::PbrMaterialData& material = ResetMaterial();
                    material.BaseColor = CoreEngine::ColorRGBA(base.r, base.g, base.b);
                    material.Metallic = metallic;
                    material.Roughness = roughness;
                    std::ostringstream name;
                    name << test.Name << ", metallic " << metallic << ", roughness " << roughness;
                    Check(name.str(), RenderAndRead(), Encode(reflected * intensity));
                }
            }
        }
        SetNormal(glm::vec3(0, 1, 0));
    }

    // A texture of one pixel, from an uncompressed TGA image.
    static CoreEngine::ITexture* CreateTexture(const glm::ivec4& color, CoreEngine::TextureColorSpace colorSpace)
    {
        std::vector<unsigned char> image(18, 0);
        image[2] = 2;                  // True color
        image[12] = image[14] = 1;     // Width and height
        image[16] = 32, image[17] = 8; // Bits per pixel, and how many of them are alpha
        for (const int channel : {color.b, color.g, color.r, color.a})
        {
            image.push_back(static_cast<unsigned char>(channel));
        }
        CoreEngine::ITexture* texture = GetRenderer()->GetResourceManager()->CreateTextureFromMemory(
            image.data(), static_cast<unsigned int>(image.size()), colorSpace
        );
        assert(texture);
        return texture;
    }

    void CheckTextures()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        SetSun(up, 1.0f);

        CoreEngine::PbrMaterialData& colored = ResetMaterial();
        colored.BaseColor = CoreEngine::ColorRGBA(1.0f, 0.5f, 1.0f);
        colored.BaseColorTexture = CreateTexture({128, 200, 60, 255}, TextureColorSpace::Srgb);
        const glm::vec3 base(DecodeSrgb(128), 0.5f * DecodeSrgb(200), DecodeSrgb(60));
        Check("base color texture", RenderAndRead(), Encode(Reflect(base, 0.0f, 1.0f, up, up)));
        colored.UseVertexColor = true;
        const glm::vec3 vertexColored = base * glm::vec3(0.25f, 0.5f, 1.0f);
        Check("and vertex color", RenderAndRead(), Encode(Reflect(vertexColored, 0.0f, 1.0f, up, up)));

        // Roughness in green and metallic in blue, each times its factor; red isn't used
        CoreEngine::PbrMaterialData& mapped = ResetMaterial();
        mapped.BaseColor = CoreEngine::ColorRGBA(0.6f, 0.2f, 0.1f);
        mapped.Metallic = 0.5f;
        mapped.Roughness = 0.8f;
        mapped.MetallicRoughnessTexture = CreateTexture({10, 204, 153, 255}, TextureColorSpace::Linear);
        sun->Intensity = 0.5f;
        const glm::vec3 reflected = Reflect({0.6f, 0.2f, 0.1f}, 0.5f * 0.6f, 0.8f * 0.8f, up, up);
        Check("metallic roughness texture", RenderAndRead(), Encode(0.5f * reflected));

        // (0.48, 0.6, 0.64) in tangent space, U along +X and V along -Z; the scale halves X and Y
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.Tangents.assign(data.Positions.size(), glm::vec4(1, 0, 0, 1));
        });
        CoreEngine::PbrMaterialData& bumped = ResetMaterial();
        bumped.NormalTexture = CreateTexture({189, 204, 209, 255}, TextureColorSpace::Linear);
        bumped.NormalScale = 0.5f;
        sun->Intensity = 1.0f;
        const glm::vec3 stored = glm::vec3(189, 204, 209) / 255.0f * 2.0f - 1.0f;
        const glm::vec3 bent = glm::normalize(glm::vec3(0.5f * stored.x, stored.z, -0.5f * stored.y));
        Check("normal texture", RenderAndRead(), Encode(Reflect(glm::vec3(1), 0.0f, 1.0f, bent, up)));
    }

    // The ambient is a light of one color from everywhere (stored gamma encoded, as the Editor shows it): a white surface
    // shows that color, a metal its own color times it. The occlusion texture (red) only takes away the ambient.
    void CheckAmbientAndEmissive()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        auto& lights = CoreEngine::LightManager::GetInstance();
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));
        const glm::vec3 ambient = glm::pow(glm::vec3(0.5f, 0.25f, 1.0f), glm::vec3(2.2f));
        SetSun(up, 0.0f);

        CoreEngine::PbrMaterialData& white = ResetMaterial();
        Check("white in the ambient", RenderAndRead(), glm::ivec3(128, 64, 255));
        white.OcclusionTexture = CreateTexture({51, 255, 255, 255}, TextureColorSpace::Linear);
        Check("occlusion", RenderAndRead(), Encode(0.2f * ambient));
        white.OcclusionStrength = 0.5f;
        Check("half the occlusion", RenderAndRead(), Encode(0.6f * ambient));
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
        SetSun(up, 1.0f);
        Check("occlusion leaves the light alone", RenderAndRead(), glm::ivec3(251));
        SetSun(up, 0.0f);
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));

        CoreEngine::PbrMaterialData& metal = ResetMaterial();
        metal.BaseColor = CoreEngine::ColorRGBA(0.9f, 0.5f, 0.2f);
        metal.Metallic = 1.0f;
        metal.Roughness = 0.2f;
        Check("metal in the ambient", RenderAndRead(), Encode(glm::vec3(0.9f, 0.5f, 0.2f) * ambient));
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));

        CoreEngine::PbrMaterialData& glowing = ResetMaterial();
        glowing.Emissive = CoreEngine::ColorRGBA(0.5f, 0.2f, 1.0f);
        Check("emissive", RenderAndRead(), Encode({0.5f, 0.2f, 1.0f}));
        glowing.EmissiveStrength = 0.5f;
        Check("half the emissive strength", RenderAndRead(), Encode({0.25f, 0.1f, 0.5f}));
        glowing.EmissiveStrength = 1.0f;
        glowing.EmissiveTexture = CreateTexture({128, 255, 40, 255}, TextureColorSpace::Srgb);
        Check("emissive texture", RenderAndRead(), Encode({0.5f * DecodeSrgb(128), 0.2f, DecodeSrgb(40)}));
    }

    // Exposure (x 2^EV) and Reinhard (x / (1 + x)) work on the light, before it is encoded.
    void CheckDisplay()
    {
        ResetMaterial();
        SetSun(glm::vec3(0, 1, 0), 1.0f);
        camera->SetExposure(-1.0f);
        Check("-1 EV", RenderAndRead(), Encode(glm::vec3(0.97f / 2.0f)));
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::Reinhard);
        camera->SetExposure(0.0f);
        Check("Reinhard", RenderAndRead(), Encode(glm::vec3(0.97f / 1.97f)));
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::None);
    }

    void CheckSurface()
    {
        const glm::vec3 up(0, 1, 0);
        SetSun(up, 1.0f);
        CoreEngine::PbrMaterialData& material = ResetMaterial();

        // The normal of the back of a face points away from the camera: only a double-sided material turns it around
        SetNormal(-up);
        Check("back of a single-sided face", RenderAndRead(), glm::ivec3(0));
        material.DoubleSided = true;
        Check("back of a double-sided face", RenderAndRead(), glm::ivec3(251));

        // Without normals: the base color, unlit
        material.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.2f, 0.1f, 0.4f);
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.Normals.clear();
        });
        Check("no normals", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        material.AlphaCutoff = 0.3f;
        Check("alpha above the cutoff", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        material.AlphaCutoff = 0.5f;
        Check("alpha below the cutoff", RenderAndRead(), glm::ivec3(0));
        SetNormal(up);
    }

    // Unlit: the base color as it is, whatever the lights, the exposure and the other factors are.
    void CheckUnlit()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        auto& lights = CoreEngine::LightManager::GetInstance();
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));
        camera->SetExposure(-1.0f);
        SetSun(up, 5.0f);

        CoreEngine::PbrMaterialData& material = ResetMaterial();
        material.Unlit = true;
        material.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.2f, 0.1f, 0.4f);
        material.Metallic = 1.0f;
        material.Emissive = CoreEngine::ColorRGBA(1, 1, 1);
        Check("unlit", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        SetNormal(-up);
        Check("unlit, back of a face", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        SetNormal(up);

        material.BaseColorTexture = CreateTexture({128, 200, 60, 255}, TextureColorSpace::Srgb);
        material.UseVertexColor = true;
        const glm::vec3 base = glm::vec3(0.5f, 0.2f, 0.1f) * glm::vec3(0.25f, 0.5f, 1.0f) *
            glm::vec3(DecodeSrgb(128), DecodeSrgb(200), DecodeSrgb(60));
        Check("unlit texture and vertex color", RenderAndRead(), Encode(base));
        material.AlphaCutoff = 0.5f;
        Check("unlit alpha below the cutoff", RenderAndRead(), glm::ivec3(0));

        camera->SetExposure(0.0f);
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    // A cube above the plane and a light at 45 degrees: its shadow is around (2, 0, 0). It darkens the PBR plane with every
    // filter, and a cube below its alpha cutoff casts none.
    void CheckShadows()
    {
        using CoreEngine::SoftShadowSpec;
        const glm::vec3 inShadow(2, 0, 0);
        ResetMaterial();
        CoreEngine::ECS::Actor cube =
            ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));
        auto& material =
            cube.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        SetSun(glm::normalize(glm::vec3(-1, 1, 0)), 1.0f);
        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();
        const int lit = RenderAndRead(inShadow).r;
        sun->CastShadows = true;

        const auto check = [&](const std::string& name, bool shadowed) {
            const int red = RenderAndRead(inShadow).r;
            const bool matches = lit > 60 && (shadowed ? red == 0 : red == lit);
            std::cout << "  " << name << ": " << red << ", lit " << lit << (matches ? "" : "  <- WRONG") << "\n";
            allMatch = allMatch && matches;
        };
        for (const SoftShadowSpec spec : {SoftShadowSpec::Hard, SoftShadowSpec::PCF, SoftShadowSpec::Hard})
        {
            CoreEngine::ShadowSettings settings = before;
            settings.SoftShadow = spec;
            lights.SetShadowSettings(settings);
            check(spec == SoftShadowSpec::Hard ? "shadow, Hard" : "shadow, PCF", true);
        }
        GetRenderer()->SetSoftShadowStrategy(
            GetRenderer()->GetPlatform()->CreateSoftShadowStrategy(SoftShadowSpec::PCF)
        );
        check("shadow, a strategy of the client", true);
        GetRenderer()->SetSoftShadowStrategy(nullptr);
        lights.SetShadowSettings(before);

        material.AlphaCutoff = 0.5f;
        check("shadow of a cube above its alpha cutoff", true);
        material.BaseColor.Alpha = 0.2f;
        check("shadow of a cube below its alpha cutoff", false);
        material.BaseColor.Alpha = 1.0f;
        material.BaseColorTexture = CreateTexture({255, 255, 255, 60}, CoreEngine::TextureColorSpace::Srgb);
        cube.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.TextureCoordinates.assign(data.Positions.size(), glm::vec2(0.5f));
        });
        check("shadow of a cube whose texture is below its alpha cutoff", false);
        sun->CastShadows = false;
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    void OnLoopClient() override
    {
        if (checked) return;
        CheckByHand();
        CheckPhongEmissive();
        CheckReflection();
        CheckTextures();
        CheckAmbientAndEmissive();
        CheckDisplay();
        CheckSurface();
        CheckUnlit();
        CheckShadows();
        std::cout.flush(); // The table above, even when the assert ends the program
        assert(allMatch);
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::CameraComponent* camera = nullptr;
    CoreEngine::ECS::Actor plane;
    CoreEngine::TransformComponent* sunTransform = nullptr;
    CoreEngine::DirectionalLightComponent* sun = nullptr;
    bool allMatch = true;
};
