#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Logger/Logger.hpp>
#include <cstring>

namespace CoreEngine
{
    ICubeMapLayoutHandler* ICubeMapLayoutHandler::SetNext(Unique<ICubeMapLayoutHandler> next)
    {
        mNext = std::move(next);
        return mNext.get();
    }

    ICubeMap* ICubeMapLayoutHandler::Handle(const CubeMapSourceImage& image, BaseResourceManager& resources) const
    {
        if (image.Pixels == nullptr || image.Width <= 0 || image.Height <= 0 || (image.Channels != 1 && image.Channels != 3 && image.Channels != 4))
        {
            IP_ENGINE_ERROR("Cubemap layout: invalid image ({}x{}, {} channels)", image.Width, image.Height, image.Channels);
            return nullptr;
        }

        if (CanHandle(image))
        {
            IP_ENGINE_TRACE("Cubemap layout: {}x{} image read as '{}'", image.Width, image.Height, GetName());
            return Create(image, resources);
        }
        // Not this layout: the next handler's turn
        return mNext != nullptr ? mNext->Handle(image, resources) : nullptr;
    }

    void ICubeMapLayoutHandler::CopyTile(const CubeMapSourceImage& image, int tileX, int tileY, int size, bool rotate180, std::vector<unsigned char>& face)
    {
        const size_t channels = static_cast<size_t>(image.Channels);
        const size_t rowBytes = static_cast<size_t>(size) * channels;
        face.resize(rowBytes * static_cast<size_t>(size));

        for (int row = 0; row < size; ++row)
        {
            const int sourceRow = tileY * size + (rotate180 ? size - 1 - row : row);
            const unsigned char* source = image.Pixels + (static_cast<size_t>(sourceRow) * static_cast<size_t>(image.Width) + static_cast<size_t>(tileX) * static_cast<size_t>(size)) * channels;
            unsigned char* destination = face.data() + static_cast<size_t>(row) * rowBytes;
            if (!rotate180)
            {
                std::memcpy(destination, source, rowBytes);
                continue;
            }
            for (int column = 0; column < size; ++column)
            {
                std::memcpy(destination + static_cast<size_t>(column) * channels, source + static_cast<size_t>(size - 1 - column) * channels, channels);
            }
        }
    }
}
