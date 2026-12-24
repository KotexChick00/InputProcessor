#pragma once
#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // A 2:1 equirectangular (latitude / longitude) panorama in world directions: x is the angle around the Y axis (the
    // image center looks down +X, +Z on its right, so Front (-Z) is at a quarter of the width), y goes from straight
    // up (top row) to straight down. The faces are made for GetCubeMapDirection, like the ones of a cross. Every face is
    // width / 4 pixels wide and sampled bilinearly from the panorama.
    class CORE_API EquirectangularLayoutHandler : public ICubeMapLayoutHandler
    {
    public:
        const char* GetName() const override { return "Equirectangular panorama"; }

        // Direction (not normalized) through the texel center (column, row) of a size x size face, rows from the
        // top, in the cubemap convention of the graphics APIs.
        static glm::vec3 GetFaceDirection(CubeMapFace face, int column, int row, int size);

        // The faces of a panorama in linear light (three floats per pixel, rows from the top), laid out and sampled like
        // the ones of an 8 bit panorama. Invalid (IsValid) when pixels is null or the size isn't 2:1.
        static CubeMapHdrFaces CreateHdrFaces(const float* pixels, int width, int height);

    protected:
        bool CanHandle(const CubeMapSourceImage& image) const override;
        ICubeMap* Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const override;

    private:
        // Bilinear sample of a width x height panorama at direction, written as channels values to output.
        template <typename Value>
        static void Sample(
            const Value* pixels, int width, int height, int channels, const glm::vec3& direction, Value* output
        );
    };
}
