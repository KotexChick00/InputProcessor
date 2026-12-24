#pragma once
#include <pch.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace CoreEngine
{
    // The most joints one skin can have: the size of the shaders' JointBlock, 16 KB, what every OpenGL 4.1 guarantees for a
    // uniform block. A skin with more is drawn in its bind pose.
    inline constexpr size_t MAX_SKIN_JOINTS = 256;

    // What a skinned mesh and its joints share: per joint, the matrix that takes a vertex from the mesh's space into the
    // joint's space in the bind pose. The joints themselves are the nodes whose JointComponent points here.
    struct CORE_API Skin
    {
        std::string Name;
        std::vector<glm::mat4> InverseBindMatrices;
    };
}
