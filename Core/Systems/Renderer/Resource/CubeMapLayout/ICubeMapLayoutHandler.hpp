#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapImageTypes.hpp>

namespace CoreEngine
{
    class ICubeMap;
    class BaseResourceManager;

    // One link of the chain of responsibility that turns a single image into a cubemap: each handler knows one
    // layout of the six faces in an image (cross, panorama, ...). Handle gives the image to the first handler of the
    // chain that recognizes it. Build the default chain with CubeMapLayoutChain::CreateDefault().
    class CORE_API ICubeMapLayoutHandler
    {
    public:
        virtual ~ICubeMapLayoutHandler() = default;

        // Appends next after this handler (owned by it) and returns it, so a chain reads
        // first->SetNext(...)->SetNext(...). Replaces the previous next handler.
        ICubeMapLayoutHandler* SetNext(Unique<ICubeMapLayoutHandler> next);
        CORE_FORCE_INLINE ICubeMapLayoutHandler* GetNext() const { return mNext.get(); }

        // The cubemap made by the first handler (this one, then the next ones) that recognizes the image, owned by
        // resources; null when no handler recognizes it, the image is empty or the cubemap can't be created.
        ICubeMap* Handle(const CubeMapSourceImage& image, BaseResourceManager& resources) const;

        // Layout name, for the logs ("Horizontal cross", ...).
        virtual const char* GetName() const = 0;

    protected:
        // True when the image has this handler's layout (usually from its aspect ratio).
        virtual bool CanHandle(const CubeMapSourceImage& image) const = 0;
        // Builds the six faces from the image (CanHandle was true) and creates the cubemap with
        // resources.CreateCubeMapFromFaces; null when it fails.
        virtual ICubeMap* Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const = 0;

        // Copies the size x size tile at (tileX, tileY) (in tiles) of the image into face, turned by 180 degrees
        // when rotate180. The tile must be inside the image.
        static void CopyTile(const CubeMapSourceImage& image, int tileX, int tileY, int size, bool rotate180, std::vector<unsigned char>& face);

    private:
        Unique<ICubeMapLayoutHandler> mNext;
    };
}
