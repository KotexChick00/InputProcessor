#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Editor/Gizmo/GizmoMeshes.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Editor
{
    using CoreEngine::ColorRGBA;
    using CoreEngine::MeshComponent;
    using CoreEngine::TransformComponent;

    namespace
    {
        constexpr float HitDistance = 9.0f;     // Pixels from a handle
        constexpr float CenterHitDistance = 12.0f;
        constexpr float GizmoScreenFraction = 0.2f; // Arrow length / half the view height
        const ColorRGBA AxisColors[3] = {ColorRGBA(0.95f, 0.25f, 0.25f), ColorRGBA(0.35f, 0.9f, 0.3f), ColorRGBA(0.3f, 0.5f, 1.0f)};
        const ColorRGBA HighlightColor = ColorRGBA(1.0f, 0.85f, 0.1f);
        const ColorRGBA CenterColor = ColorRGBA(0.85f, 0.85f, 0.85f);
        const glm::vec3 WorldAxes[3] = {glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)};

        // Turns the +X handle meshes onto each axis.
        glm::quat GetAxisRotation(int axis)
        {
            switch (axis)
            {
            case 1:  return glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1));  // X -> Y
            case 2:  return glm::angleAxis(-glm::half_pi<float>(), glm::vec3(0, 1, 0)); // X -> Z
            default: return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            }
        }

        float DistanceToSegment(const glm::vec2& point, const glm::vec2& a, const glm::vec2& b)
        {
            const glm::vec2 ab = b - a;
            const float lengthSquared = glm::dot(ab, ab);
            const float t = lengthSquared > 0.0f ? std::clamp(glm::dot(point - a, ab) / lengthSquared, 0.0f, 1.0f) : 0.0f;
            return glm::length(point - (a + ab * t));
        }

        TransformComponent* GetTransform(CoreEngine::Node* node)
        {
            TransformComponent* transform = node != nullptr ? node->GetComponent<TransformComponent>() : nullptr;
            return transform != nullptr && transform->IsEnabled() ? transform : nullptr;
        }
    }

    void TransformGizmo::Create(const CoreEngine::RendererConfiguration& rendererConfiguration)
    {
        mRendererConfiguration = rendererConfiguration;
        for (int axis = 0; axis < 3; ++axis)
        {
            mArrows[axis] = {CreateActor(GizmoMeshes::MakeArrow(AxisColors[axis])), AxisColors[axis]};
            mScaleArrows[axis] = {CreateActor(GizmoMeshes::MakeCubeArrow(AxisColors[axis])), AxisColors[axis]};
            mRings[axis] = {CreateActor(GizmoMeshes::MakeRing(AxisColors[axis])), AxisColors[axis]};
        }
        mCenter = {CreateActor(GizmoMeshes::MakeCenterCube(CenterColor)), CenterColor};
    }

    CoreEngine::ECS::Actor TransformGizmo::CreateActor(CoreEngine::MeshData mesh) const
    {
        CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
        actor.AddComponent<TransformComponent>();
        actor.AddComponent<MeshComponent>(std::move(mesh))->SetEnabled(false);

        // Blending puts the handles in the renderer's second group (after the scene), and without depth test they
        // are drawn over it.
        CoreEngine::MeshConfigComponent* config = actor.AddComponent<CoreEngine::MeshConfigComponent>(mRendererConfiguration);
        config->DepthOptions.Enabled = false;
        config->CullFaceOptions.Enabled = false;
        config->BlendOptions.Enabled = true;
        config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
        config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
        return actor;
    }

    void TransformGizmo::SetMode(GizmoMode mode)
    {
        if (!IsDragging())
        {
            mMode = mode;
        }
    }

    float TransformGizmo::GetScreenScale(const CoreEngine::CameraComponent& camera, const glm::vec3& point)
    {
        if (camera.GetProjection() == CoreEngine::CameraProjection::Orthographic)
        {
            return camera.GetOrthographicHeight() * 0.5f * GizmoScreenFraction;
        }
        const float distance = std::max(0.01f, glm::dot(point - camera.GetPosition(), camera.GetForward()));
        return distance * std::tan(camera.GetFovY() * 0.5f) * GizmoScreenFraction;
    }

    void TransformGizmo::Update(CoreEngine::Node* node, const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize)
    {
        mCamera = &camera;
        mViewportSize = viewportSize;
        if (IsDragging() && node != mDragNode)
        {
            EndDrag(); // The node was deleted or the selection changed
        }

        TransformComponent* transform = GetTransform(node);
        mNode = transform != nullptr ? node : nullptr;
        if (mNode == nullptr)
        {
            mHovered = Handle::None;
            HideAll();
            return;
        }

        mOrigin = transform->GetWorldPosition();
        mSize = GetScreenScale(camera, mOrigin);
        const glm::quat worldRotation = transform->GetWorldRotation();
        for (int axis = 0; axis < 3; ++axis)
        {
            mAxes[axis] = mMode == GizmoMode::Scale ? glm::normalize(worldRotation * WorldAxes[axis]) : WorldAxes[axis];
        }
        mHovered = IsDragging() ? mDragHandle : HitTest(mouse);

        for (int axis = 0; axis < 3; ++axis)
        {
            const Handle handle = static_cast<Handle>(static_cast<int>(Handle::X) + axis);
            const glm::quat axisRotation = GetAxisRotation(axis);
            ShowActor(mArrows[axis], mMode == GizmoMode::Translate, mOrigin, axisRotation, mSize);
            ShowActor(mRings[axis], mMode == GizmoMode::Rotate, mOrigin, axisRotation, mSize);
            ShowActor(mScaleArrows[axis], mMode == GizmoMode::Scale, mOrigin, worldRotation * axisRotation, mSize);
            Highlight(mArrows[axis], mHovered == handle);
            Highlight(mRings[axis], mHovered == handle);
            Highlight(mScaleArrows[axis], mHovered == handle);
        }
        ShowActor(mCenter, mMode == GizmoMode::Scale, mOrigin, worldRotation, mSize);
        Highlight(mCenter, mHovered == Handle::Uniform);
    }

    void TransformGizmo::ShowActor(HandleActor& handle, bool visible, const glm::vec3& position, const glm::quat& rotation, float scale)
    {
        if (MeshComponent* mesh = handle.Actor.GetComponent<MeshComponent>())
        {
            mesh->SetEnabled(visible);
        }
        if (!visible)
        {
            return;
        }
        if (TransformComponent* transform = handle.Actor.GetComponent<TransformComponent>())
        {
            transform->SetPosition(position);
            transform->SetRotation(rotation);
            transform->SetScale(scale);
        }
    }

    void TransformGizmo::Highlight(HandleActor& handle, bool highlighted)
    {
        if (handle.Highlighted == highlighted)
        {
            return;
        }
        handle.Highlighted = highlighted;
        if (MeshComponent* mesh = handle.Actor.GetComponent<MeshComponent>())
        {
            const ColorRGBA color = highlighted ? HighlightColor : handle.Color;
            mesh->EditMeshData([&](CoreEngine::MeshData& data) { GizmoMeshes::SetColor(data, color); });
        }
    }

    void TransformGizmo::HideAll()
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            for (HandleActor* handle : {&mArrows[axis], &mScaleArrows[axis], &mRings[axis]})
            {
                ShowActor(*handle, false, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f);
            }
        }
        ShowActor(mCenter, false, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f);
    }

    TransformGizmo::Handle TransformGizmo::HitTest(const glm::vec2& mouse) const
    {
        glm::vec2 center;
        if (mCamera == nullptr || !ViewportPicker::WorldToScreen(*mCamera, mOrigin, mViewportSize, center))
        {
            return Handle::None;
        }
        if (mMode == GizmoMode::Scale && glm::length(mouse - center) <= CenterHitDistance)
        {
            return Handle::Uniform;
        }

        Handle best = Handle::None;
        float bestDistance = HitDistance;
        for (int axis = 0; axis < 3; ++axis)
        {
            float distance = std::numeric_limits<float>::max();
            if (mMode == GizmoMode::Rotate)
            {
                // The ring as a polyline on screen
                const glm::vec3 u = glm::normalize(glm::cross(mAxes[axis], std::abs(mAxes[axis].y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
                const glm::vec3 v = glm::cross(mAxes[axis], u);
                constexpr int Samples = 48;
                glm::vec2 previous;
                bool hasPrevious = false;
                for (int sample = 0; sample <= Samples; ++sample)
                {
                    const float angle = static_cast<float>(sample) / Samples * glm::two_pi<float>();
                    glm::vec2 point;
                    if (!ViewportPicker::WorldToScreen(*mCamera, mOrigin + (u * std::cos(angle) + v * std::sin(angle)) * mSize, mViewportSize, point))
                    {
                        hasPrevious = false;
                        continue;
                    }
                    if (hasPrevious)
                    {
                        distance = std::min(distance, DistanceToSegment(mouse, previous, point));
                    }
                    previous = point;
                    hasPrevious = true;
                }
            }
            else
            {
                glm::vec2 tip;
                if (!ViewportPicker::WorldToScreen(*mCamera, mOrigin + mAxes[axis] * mSize, mViewportSize, tip) || glm::length(tip - center) < 8.0f)
                {
                    continue; // Behind the camera, or pointing at it: can't be dragged along
                }
                distance = DistanceToSegment(mouse, center, tip);
            }

            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = static_cast<Handle>(static_cast<int>(Handle::X) + axis);
            }
        }
        return best;
    }

    bool TransformGizmo::GetAxisParameter(const glm::vec2& mouse, float& parameter) const
    {
        glm::vec3 rayOrigin;
        glm::vec3 rayDirection;
        if (mCamera == nullptr || !ViewportPicker::GetMouseRay(*mCamera, mouse, mViewportSize, rayOrigin, rayDirection))
        {
            return false;
        }
        // Closest points of the axis line (mOrigin + axis * t) and the ray.
        const glm::vec3 axis = mAxes[ToAxisIndex(mDragHandle)];
        const glm::vec3 offset = mOrigin - rayOrigin;
        const float b = glm::dot(axis, rayDirection);
        const float denominator = 1.0f - b * b;
        if (std::abs(denominator) < 1e-5f)
        {
            return false;
        }
        parameter = (b * glm::dot(rayDirection, offset) - glm::dot(axis, offset)) / denominator;
        return true;
    }

    bool TransformGizmo::GetPlaneVector(const glm::vec2& mouse, glm::vec3& vector) const
    {
        glm::vec3 rayOrigin;
        glm::vec3 rayDirection;
        if (mCamera == nullptr || !ViewportPicker::GetMouseRay(*mCamera, mouse, mViewportSize, rayOrigin, rayDirection))
        {
            return false;
        }
        const glm::vec3 normal = mAxes[ToAxisIndex(mDragHandle)];
        const float denominator = glm::dot(rayDirection, normal);
        if (std::abs(denominator) < 1e-4f)
        {
            return false;
        }
        const float distance = glm::dot(mOrigin - rayOrigin, normal) / denominator;
        const glm::vec3 offset = rayOrigin + rayDirection * distance - mOrigin;
        if (glm::length(offset) < 1e-5f)
        {
            return false;
        }
        vector = glm::normalize(offset);
        return true;
    }

    bool TransformGizmo::BeginDrag(const glm::vec2& mouse)
    {
        TransformComponent* transform = GetTransform(mNode);
        if (transform == nullptr || mHovered == Handle::None)
        {
            return false;
        }

        mDragHandle = mHovered;
        mDragNode = mNode;
        mStartMouse = mouse;
        mStartPosition = transform->GetWorldPosition();
        mStartRotation = transform->GetWorldRotation();
        mStartScale = transform->GetScale();

        bool started = true;
        if (mDragHandle != Handle::Uniform)
        {
            started = mMode == GizmoMode::Rotate ? GetPlaneVector(mouse, mStartVector) : GetAxisParameter(mouse, mStartParameter);
            if (mMode == GizmoMode::Scale && std::abs(mStartParameter) < 1e-4f)
            {
                started = false;
            }
        }
        if (!started)
        {
            mDragHandle = Handle::None;
            mDragNode = nullptr;
        }
        return started;
    }

    void TransformGizmo::Drag(const glm::vec2& mouse, bool snap)
    {
        TransformComponent* transform = GetTransform(mDragNode);
        if (transform == nullptr || !IsDragging())
        {
            EndDrag();
            return;
        }

        auto snapTo = [snap](float value, float step)
        {
            return snap ? std::round(value / step) * step : value;
        };

        if (mDragHandle == Handle::Uniform)
        {
            const float factor = std::max(0.01f, snapTo(1.0f + (mouse.x - mStartMouse.x) * 0.01f, 0.1f));
            transform->SetScale(mStartScale * factor);
            return;
        }

        const int axis = ToAxisIndex(mDragHandle);
        if (mMode == GizmoMode::Translate)
        {
            float parameter;
            if (GetAxisParameter(mouse, parameter))
            {
                // mOrigin follows the node, so measure from the start position.
                const float moved = glm::dot(mOrigin - mStartPosition, mAxes[axis]) + parameter - mStartParameter;
                transform->SetWorldPosition(mStartPosition + mAxes[axis] * snapTo(moved, 0.25f));
            }
        }
        else if (mMode == GizmoMode::Scale)
        {
            float parameter;
            if (GetAxisParameter(mouse, parameter))
            {
                glm::vec3 scale = mStartScale;
                scale[axis] = mStartScale[axis] * std::max(0.01f, snapTo(parameter / mStartParameter, 0.1f));
                transform->SetScale(scale);
            }
        }
        else
        {
            glm::vec3 vector;
            if (GetPlaneVector(mouse, vector))
            {
                const glm::vec3 normal = mAxes[axis];
                float angle = std::atan2(glm::dot(glm::cross(mStartVector, vector), normal), glm::dot(mStartVector, vector));
                angle = snapTo(angle, glm::radians(15.0f));
                transform->SetWorldRotation(glm::angleAxis(angle, normal) * mStartRotation);
            }
        }
    }

    void TransformGizmo::EndDrag()
    {
        mDragHandle = Handle::None;
        mDragNode = nullptr;
    }
}
