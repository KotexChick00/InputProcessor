#include <Systems/Renderer/Resource/CubeMapLayout/HorizontalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <algorithm>
#include <cstdlib>

namespace CoreEngine
{
    int HorizontalCrossLayoutHandler::GetTileSize(const CubeMapSourceImage& image)
    {
        return std::min(image.Width / 4, image.Height / 3);
    }

    bool HorizontalCrossLayoutHandler::CanHandle(const CubeMapSourceImage& image) const
    {
        // 4:3, allowing a few pixels of rounding
        return GetTileSize(image) > 0 && std::abs(3 * image.Width - 4 * image.Height) <= 4;
    }

    ICubeMap* HorizontalCrossLayoutHandler::Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const
    {
        const int size = GetTileSize(image);
        CubeMapFaceImages faces;
        faces.Size = size;
        faces.Channels = image.Channels;
        CopyTile(image, 2, 1, size, false, faces.GetFace(CubeMapFace::PositiveX));
        CopyTile(image, 0, 1, size, false, faces.GetFace(CubeMapFace::NegativeX));
        CopyTile(image, 1, 0, size, false, faces.GetFace(CubeMapFace::PositiveY));
        CopyTile(image, 1, 2, size, false, faces.GetFace(CubeMapFace::NegativeY));
        CopyTile(image, 1, 1, size, false, faces.GetFace(CubeMapFace::PositiveZ));
        CopyTile(image, 3, 1, size, false, faces.GetFace(CubeMapFace::NegativeZ));
        return resources.CreateCubeMapFromFaces(faces);
    }
}
