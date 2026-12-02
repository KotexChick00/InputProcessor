#pragma once
#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>

namespace CoreEngine
{
    // A 3:4 image of 3 x 4 square tiles laid out as a vertical cross; the -Z tile at the bottom is upside down:
    //         [+Y]
    //   [-X]  [+Z]  [+X]
    //         [-Y]
    //         [-Z]
    class CORE_API VerticalCrossLayoutHandler : public ICubeMapLayoutHandler
    {
    public:
        const char* GetName() const override { return "Vertical cross"; }

    protected:
        bool CanHandle(const CubeMapSourceImage& image) const override;
        ICubeMap* Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const override;

    private:
        // Side of a tile: the smaller of width / 3 and height / 4.
        static int GetTileSize(const CubeMapSourceImage& image);
    };
}
