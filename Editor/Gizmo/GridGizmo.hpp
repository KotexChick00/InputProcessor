#pragma once
#include <ECS/ECS.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    class CameraComponent;
}

namespace Editor
{
    // Ground grid on the y = 0 plane: minor lines every 1 unit, major lines every 10 and 100, the X axis in red and
    // the Z axis in blue. One quad drawn with the grid shader (GridShader.hpp), which finds the lines per pixel:
    // anti-aliased, the same width on screen at any distance, levels that fade out as their cells get too small,
    // and a fade with the distance. The quad follows the camera on the ground and spans its far clip.
    // Blended, depth tested (the scene hides it) and drawn first among the blended meshes (RenderOrder -1), so the
    // transform handles stay on top. An editor actor outside the scene tree: never picked, saved or listed.
    class GridGizmo
    {
    public:
        // Needs the RendererSystem (its resource manager creates the shader); without it the grid stays hidden.
        void Create(const CoreEngine::RendererConfiguration& rendererConfiguration);
        // Every frame.
        void Update(const CoreEngine::CameraComponent& camera);

        CORE_FORCE_INLINE void SetVisible(bool visible) { mVisible = visible; }
        CORE_FORCE_INLINE bool IsVisible() const { return mVisible; }

    private:
        CoreEngine::ECS::Actor mActor;
        bool mVisible = true;
        bool mHasShader = false;
    };
}
