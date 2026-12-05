#include <Systems/Renderer/Resource/CubeMapLayout/VerticalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <algorithm>
#include <cstdlib>

namespace CoreEngine
{
    int VerticalCrossLayoutHandler::GetTileSize(const CubeMapSourceImage& image)
    {
        return std::min(image.Width / 3, image.Height / 4);
    }

    bool VerticalCrossLayoutHandler::CanHandle(const CubeMapSourceImage& image) const
    {
        // 3:4, allowing a few pixels of rounding
        return GetTileSize(image) > 0 && std::abs(4 * image.Width - 3 * image.Height) <= 4;
    }

    ICubeMap* VerticalCrossLayoutHandler::Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const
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
        CopyTile(image, 1, 3, size, true, faces.GetFace(CubeMapFace::NegativeZ));
        return resources.CreateCubeMapFromFaces(faces);
    }
}
