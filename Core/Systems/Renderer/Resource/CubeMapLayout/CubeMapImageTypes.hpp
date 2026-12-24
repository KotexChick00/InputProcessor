#pragma once
#include <pch.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <vector>

namespace CoreEngine
{
    // Faces of a cubemap, in the order the graphics APIs upload them.
    enum class CORE_API CubeMapFace
    {
        PositiveX = 0, // Right
        NegativeX = 1, // Left
        PositiveY = 2, // Top
        NegativeY = 3, // Bottom
        PositiveZ = 4, // Front
        NegativeZ = 5  // Back
    };

    inline constexpr size_t CUBE_MAP_FACE_COUNT = 6;

    // Cubemap images (a cross, six face files) follow the graphics APIs' cubemap convention, which is left-handed:
    // seen from inside, Right (+X) is on the right of Front (+Z). The engine is right-handed and looks down -Z, so a
    // world direction samples the cubemap at its mirror through the XY plane: Front shows ahead (-Z), Right on the
    // right (+X), and neighboring faces join without seams. The skybox shader mirrors the same way
    // (Opengl/OpenglDefaultShaders.hpp); the mirror is its own inverse (cubemap direction -> world direction too).
    inline glm::vec3 GetCubeMapDirection(const glm::vec3& worldDirection)
    {
        return glm::vec3(worldDirection.x, worldDirection.y, -worldDirection.z);
    }

    // One decoded image (8 bits per channel, rows from the top), borrowed from whoever loaded it.
    struct CORE_API CubeMapSourceImage
    {
        const unsigned char* Pixels = nullptr;
        int Width = 0;
        int Height = 0;
        int Channels = 0; // 1, 3 or 4
    };

    // The six square faces of a cubemap, each Size x Size pixels of Channels bytes (rows from the top),
    // indexed by CubeMapFace.
    struct CORE_API CubeMapFaceImages
    {
        int Size = 0;
        int Channels = 0;
        std::array<std::vector<unsigned char>, CUBE_MAP_FACE_COUNT> Faces;

        CORE_FORCE_INLINE std::vector<unsigned char>& GetFace(CubeMapFace face) { return Faces[static_cast<size_t>(face)]; }
        CORE_FORCE_INLINE const std::vector<unsigned char>& GetFace(CubeMapFace face) const { return Faces[static_cast<size_t>(face)]; }

        // Every face has Size * Size * Channels bytes, with a supported channel count.
        bool IsValid() const
        {
            if (Size <= 0 || (Channels != 1 && Channels != 3 && Channels != 4))
            {
                return false;
            }
            const size_t faceSize = static_cast<size_t>(Size) * static_cast<size_t>(Size) * static_cast<size_t>(Channels);
            for (const std::vector<unsigned char>& face : Faces)
            {
                if (face.size() != faceSize)
                {
                    return false;
                }
            }
            return true;
        }
    };

    // The six faces in linear light, three floats (red, green, blue) per texel, rows from the top, indexed by CubeMapFace.
    struct CORE_API CubeMapHdrFaces
    {
        int Size = 0;
        std::array<std::vector<float>, CUBE_MAP_FACE_COUNT> Faces;

        // Every face has Size * Size * 3 floats.
        bool IsValid() const
        {
            const size_t faceSize = static_cast<size_t>(Size) * static_cast<size_t>(Size) * 3;
            return Size > 0 && std::all_of(Faces.begin(), Faces.end(), [faceSize](const auto& face) {
                       return face.size() == faceSize;
                   });
        }
    };
}
