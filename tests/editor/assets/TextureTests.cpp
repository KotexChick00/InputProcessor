#include "../EditorTests.hpp"
#include "../EditorTestHelpers.hpp"

using namespace CoreEngine;
using namespace Editor;

static void TestTextureLibrary()
{
    TextureLibrary textures;
    CHECK(textures.Load("") == nullptr);
    CHECK(textures.GetPath(nullptr).empty());
    CHECK(textures.GetResourceManager() == nullptr); // no renderer in this headless test
    textures.Clear();
}

// A texture made elsewhere (the model importer asks the resource manager itself) is found by GetPath once registered.
static void TestTextureLibraryRegister()
{
    TextureLibrary textures;
    FakeTexture first;
    FakeTexture second;

    CHECK(textures.GetPath(&first).empty());
    textures.Register(&first, {.Source = "D:/models/wood.png"});
    CHECK(textures.GetPath(&first) == "D:/models/wood.png");
    CHECK(textures.GetPath(&second).empty());

    // The source it already knows stays; a null texture or an empty source is ignored
    textures.Register(&first, {.Source = "other.png"});
    CHECK(textures.GetPath(&first) == "D:/models/wood.png");
    textures.Register(nullptr, {.Source = "none.png"});
    textures.Register(&second, {});
    CHECK(textures.GetPath(&second).empty());

    textures.Clear();
    CHECK(textures.GetPath(&first).empty());
}

// The library also keeps what an export needs and a texture can't give back: the bytes of an embedded image, the sampler.
static void TestTextureLibraryOrigin()
{
    TextureLibrary textures;
    FakeTexture known;
    FakeTexture unknown;
    TextureOrigin origin;
    origin.Source = "embedded image 0";
    origin.EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(std::vector<unsigned char>{1, 2, 3});
    origin.Sampler.WrapSMethod = WrapMethod::ClampToEdge;

    textures.Register(&known, origin);
    CHECK(textures.GetPath(&known) == "embedded image 0");
    CHECK(textures.GetOrigin(&known).EmbeddedBytes == origin.EmbeddedBytes);
    CHECK(textures.GetOrigin(&known).Sampler.WrapSMethod == WrapMethod::ClampToEdge);
    for (const ITexture* texture : {static_cast<const ITexture*>(&unknown), static_cast<const ITexture*>(nullptr)})
    {
        CHECK(textures.GetOrigin(texture).EmbeddedBytes == nullptr);
        CHECK(textures.GetOrigin(texture).Sampler.WrapSMethod == TextureConfiguration().WrapSMethod);
    }

    // What it already knows stays, as with the source
    textures.Register(&known, {.Source = "other.png"});
    CHECK(
        textures.GetPath(&known) == "embedded image 0" &&
        textures.GetOrigin(&known).EmbeddedBytes == origin.EmbeddedBytes
    );

    textures.Clear();
    CHECK(textures.GetOrigin(&known).EmbeddedBytes == nullptr);
}

// The colors of a PBR material are linear: the color picker shows them as the PBR shader encodes them.
static void TestDisplayColor()
{
    const ColorRGBA shown = DisplayColor::FromLinear(ColorRGBA(1.0f, 0.2176376f, 0.0f, 0.3f));
    CHECK(
        NearlyEqual(shown.Red, 1.0f) && NearlyEqual(shown.Green, 0.5f) && NearlyEqual(shown.Blue, 0.0f) &&
        shown.Alpha == 0.3f
    );
    const ColorRGBA linear = DisplayColor::ToLinear(ColorRGBA(1.0f, 0.5f, 0.0f, 0.3f));
    CHECK(
        NearlyEqual(linear.Red, 1.0f) && NearlyEqual(linear.Green, 0.2176376f) && NearlyEqual(linear.Blue, 0.0f) &&
        linear.Alpha == 0.3f
    );

    // The picker holds bytes: a picked color comes back as it was
    int changed = 0;
    for (int byte = 0; byte < 256; ++byte)
    {
        const float picked = static_cast<float>(byte) / 255.0f;
        const ColorRGBA back = DisplayColor::FromLinear(DisplayColor::ToLinear(ColorRGBA(picked, picked, picked)));
        changed += std::lround(back.Red * 255.0f) == byte ? 0 : 1;
    }
    CHECK(changed == 0);

    // Animations may bring a color below zero, which has no power
    CHECK(DisplayColor::FromLinear(ColorRGBA(-1.0f, 0.0f, 0.0f)).Red == 0.0f);
}

std::vector<TestCase> GetTextureTests()
{
    return {
        {"TextureLibrary", TestTextureLibrary},
        {"TextureLibraryRegister", TestTextureLibraryRegister},
        {"TextureLibraryOrigin", TestTextureLibraryOrigin},
        {"DisplayColor", TestDisplayColor},
    };
}
