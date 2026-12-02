#pragma once
#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>

namespace CoreEngine
{
    // A 4:3 image of 4 x 3 square tiles laid out as a horizontal cross:
    //         [+Y]
    //   [-X]  [+Z]  [+X]  [-Z]
    //         [-Y]
    class CORE_API HorizontalCrossLayoutHandler : public ICubeMapLayoutHandler
    {
    public:
        const char* GetName() const override { return "Horizontal cross"; }

    protected:
        bool CanHandle(const CubeMapSourceImage& image) const override;
        ICubeMap* Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const override;

    private:
        // Side of a tile: the smaller of width / 4 and height / 3.
        static int GetTileSize(const CubeMapSourceImage& image);
    };
}
