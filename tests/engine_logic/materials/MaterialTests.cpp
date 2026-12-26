#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestResources.hpp"
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <iostream>
#include <map>
#include <string>

using namespace CoreEngine;

namespace
{
// Shader ghi lại uniform nó nhận, để kiểm vật liệu mà không cần GL.
class RecordingShader : public CoreEngine::IShader
{
public:
    std::map<std::string, std::vector<float>> Values;
    std::map<std::string, CoreEngine::ITexture*> Textures;

    void SetUniformMatrix4fv(const std::string&, const float*) override { }
    void SetUniformMatrix3fv(const std::string&, const float*) override { }
    void SetUniform1i(const std::string& name, int value) override { Values[name] = {static_cast<float>(value)}; }
    void SetUniform1f(const std::string& name, float value) override { Values[name] = {value}; }
    void SetUniform2f(const std::string& name, float v0, float v1) override { Values[name] = {v0, v1}; }
    void SetUniform3f(const std::string& name, float v0, float v1, float v2) override { Values[name] = {v0, v1, v2}; }
    void SetUniform4f(const std::string& name, float v0, float v1, float v2, float v3) override
    {
        Values[name] = {v0, v1, v2, v3};
    }
    void SetUniformBuffer(const std::string&, unsigned int) override { }
    void SetUniformTexture(const std::string& name, CoreEngine::ITexture* texture) override
    {
        Textures[name] = texture;
    }
    bool HasUniform(const std::string&) const override { return true; }
    bool HasUniformBlock(const std::string&) const override { return true; }
    void Use() override { }
    void Unuse() override { }
    CoreEngine::ShaderID GetShaderId() const override { return 1; }
};

// Hai loại vật liệu gửi các trường chung (alpha cutoff, hai mặt, màu đỉnh, normal map) bằng cùng uniform, và bóng của cả
// hai bị khoét theo alpha của màu nền.
template <typename TMaterialData>
void CheckMaterialUniforms(
    CoreEngine::ColorRGBA TMaterialData::* baseColor,
    CoreEngine::ITexture* TMaterialData::* baseTexture,
    const std::string& baseName
)
{
    using Values = std::vector<float>;
    TestTexture base, normal;
    TMaterialData material;
    {
        RecordingShader shader;
        material.ApplyMaterial(&shader);
        assert(shader.Values.at("uMaterial.AlphaCutoff") == Values{0.0f});
        assert(shader.Values.at("uMaterial.DoubleSided") == Values{0.0f});
        assert(shader.Values.at("uMaterial.UseVertexColor") == Values{0.0f});
        assert(shader.Values.at("uMaterial.HasNormalTexture") == Values{0.0f});
        assert(shader.Values.at("uMaterial.Has" + baseName + "Texture") == Values{0.0f});
        assert(shader.Textures.empty());

        RecordingShader shadow;
        material.ApplyShadowMaterial(&shadow); // không có alpha cutoff: bóng đặc, không gán gì
        assert(shadow.Values.empty() && shadow.Textures.empty());
    }

    material.AlphaCutoff = 0.25f;
    material.DoubleSided = true;
    material.UseVertexColor = true;
    material.NormalTexture = &normal;
    material.NormalScale = 0.5f;
    material.*baseColor = CoreEngine::ColorRGBA(0.1f, 0.2f, 0.3f, 0.75f);
    material.*baseTexture = &base;
    RecordingShader shader;
    material.ApplyMaterial(&shader);
    assert(shader.Values.at("uMaterial.AlphaCutoff") == Values{0.25f});
    assert(shader.Values.at("uMaterial.DoubleSided") == Values{1.0f});
    assert(shader.Values.at("uMaterial.UseVertexColor") == Values{1.0f});
    assert(shader.Values.at("uMaterial.HasNormalTexture") == Values{1.0f});
    assert(shader.Values.at("uMaterial.NormalScale") == Values{0.5f});
    assert((shader.Values.at("uMaterial." + baseName) == Values{0.1f, 0.2f, 0.3f, 0.75f}));
    assert(shader.Values.at("uMaterial.Has" + baseName + "Texture") == Values{1.0f});
    assert(shader.Textures.size() == 2);
    assert(shader.Textures.at("uMaterial.NormalTexture") == &normal);
    assert(shader.Textures.at("uMaterial." + baseName + "Texture") == &base);

    RecordingShader shadow;
    material.ApplyShadowMaterial(&shadow);
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF) == Values{0.25f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_BASE_ALPHA) == Values{0.75f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR) == Values{1.0f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE) == Values{1.0f});
    assert(shadow.Textures.size() == 1 && shadow.Textures.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE) == &base);

    material.ApplyMaterial(nullptr);
    material.ApplyShadowMaterial(nullptr);
}

void TestMaterialUniforms()
{
    std::cout << "[RUN] Uniforms of the Phong and PBR materials...\n";
    using CoreEngine::PbrMaterialData, CoreEngine::PhongMaterialData;
    CheckMaterialUniforms(&PhongMaterialData::Diffuse, &PhongMaterialData::DiffuseTexture, "Diffuse");
    CheckMaterialUniforms(&PbrMaterialData::BaseColor, &PbrMaterialData::BaseColorTexture, "BaseColor");
    std::cout << "  -> Material uniforms PASS!\n";
}
}

std::vector<TestCase> GetMaterialTests()
{
    return {
        {"MaterialUniforms", TestMaterialUniforms},
    };
}
