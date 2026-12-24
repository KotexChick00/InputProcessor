#include <Editor/History/ComponentRecorders.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>

namespace Editor
{
    using CoreEngine::AnimatorComponent;
    using CoreEngine::AnimatorController;
    using CoreEngine::CameraComponent;
    using CoreEngine::CameraProjection;
    using CoreEngine::ColorRGBA;
    using CoreEngine::DirectionalLightComponent;
    using CoreEngine::ICubeMap;
    using CoreEngine::IMaterialData;
    using CoreEngine::IShader;
    using CoreEngine::JointBinding;
    using CoreEngine::JointComponent;
    using CoreEngine::MeshComponent;
    using CoreEngine::MeshConfigComponent;
    using CoreEngine::MeshData;
    using CoreEngine::MeshMaterialComponent;
    using CoreEngine::Node;
    using CoreEngine::PointLightComponent;
    using CoreEngine::Skin;
    using CoreEngine::SkinnedMeshComponent;
    using CoreEngine::SkyboxComponent;
    using CoreEngine::SpotLightComponent;
    using CoreEngine::TransformComponent;

    namespace
    {
        // The common part: TValues holds every field of a TComponent the user can edit, and compares with ==.
        template <typename TComponent, typename TValues>
        class BaseComponentRecorder : public IComponentRecorder
        {
        public:
            Shared<const IComponentRecord> Capture(const Node& node) const final
            {
                const TComponent* component = node.GetComponent<TComponent>();
                return component != nullptr
                    ? std::make_shared<Record>(component->IsEnabled(), Read(*component))
                    : nullptr;
            }

            bool Matches(const Node& node, const IComponentRecord* record) const final
            {
                const TComponent* component = node.GetComponent<TComponent>();
                if (component == nullptr || record == nullptr)
                {
                    return component == nullptr && record == nullptr;
                }
                const auto& known = static_cast<const Record&>(*record);
                return component->IsEnabled() == known.Enabled && Read(*component) == known.Values;
            }

            void Apply(Node& node, const IComponentRecord* record) const final
            {
                if (record == nullptr)
                {
                    node.RemoveComponent<TComponent>();
                    return;
                }
                TComponent* component = node.GetComponent<TComponent>();
                if (component == nullptr)
                {
                    component = node.AddComponent<TComponent>();
                }
                const auto& known = static_cast<const Record&>(*record);
                Write(*component, known.Values);
                component->SetEnabled(known.Enabled);
            }

        protected:
            virtual TValues Read(const TComponent& component) const = 0;
            virtual void Write(TComponent& component, const TValues& values) const = 0;

        private:
            struct Record : IComponentRecord
            {
                Record(bool enabled, TValues values)
                    : Enabled(enabled)
                    , Values(std::move(values))
                { }

                bool Enabled;
                TValues Values;
            };
        };

        struct TransformValues
        {
            glm::vec3 Position;
            glm::quat Rotation;
            glm::vec3 RotationEuler; // Says what the rotation can't: 0 and 360 degrees are one quaternion
            glm::vec3 Scale;

            bool operator==(const TransformValues& other) const
            {
                return Position == other.Position && Scale == other.Scale && IsSameRotation(Rotation, other.Rotation) &&
                    IsSameAngles(RotationEuler, other.RotationEuler);
            }

        private:
            // A real edit of an angle changes the rotation, so this only has to tell other angles of one rotation
            // apart, which differ by far more than the tolerance (radians).
            static bool IsSameAngles(const glm::vec3& a, const glm::vec3& b)
            {
                constexpr float Tolerance = 1e-3f;
                return glm::all(glm::lessThan(glm::abs(a - b), glm::vec3(Tolerance)));
            }

            // SetRotation normalizes what it gets, so a rotation given back differs in its last digits. A quaternion
            // and its negative are the same rotation.
            static bool IsSameRotation(const glm::quat& a, const glm::quat& b)
            {
                // Of each component: 0.0001 to 0.0002 degrees, below the 0.001 the Inspector shows
                constexpr float Tolerance = 1e-6f;
                const float sign = glm::dot(a, b) < 0.0f ? -1.0f : 1.0f;
                return std::abs(a.x - sign * b.x) < Tolerance && std::abs(a.y - sign * b.y) < Tolerance &&
                    std::abs(a.z - sign * b.z) < Tolerance && std::abs(a.w - sign * b.w) < Tolerance;
            }
        };

        class TransformRecorder : public BaseComponentRecorder<TransformComponent, TransformValues>
        {
        public:
            const char* GetName() const override { return "Transform"; }

        protected:
            TransformValues Read(const TransformComponent& transform) const override
            {
                return {
                    transform.GetPosition(),
                    transform.GetRotation(),
                    transform.GetRotationEuler(),
                    transform.GetScale()};
            }

            void Write(TransformComponent& transform, const TransformValues& values) const override
            {
                transform.SetPosition(values.Position);
                transform.SetRotationEuler(values.RotationEuler); // First: SetRotation gives the exact quaternion back
                transform.SetRotation(values.Rotation);
                transform.SetScale(values.Scale);
            }
        };

        // The vertices are shared with the component and compared by address: an edit makes others.
        struct MeshValues
        {
            Shared<const MeshData> Data;
            bool HasDefaultIndices;

            bool operator==(const MeshValues&) const = default;
        };

        class MeshRecorder : public BaseComponentRecorder<MeshComponent, MeshValues>
        {
        public:
            const char* GetName() const override { return "Mesh"; }

        protected:
            MeshValues Read(const MeshComponent& mesh) const override
            {
                return {mesh.ShareMeshData(), mesh.HasDefaultIndices()};
            }

            void Write(MeshComponent& mesh, const MeshValues& values) const override
            {
                mesh.SetSharedMeshData(values.Data, values.HasDefaultIndices);
            }
        };

        struct MaterialValues
        {
            IShader* Shader;
            Shared<const IMaterialData> Data; // A copy that nobody edits, null when the material has none

            bool operator==(const MaterialValues& other) const
            {
                if (Data == nullptr || other.Data == nullptr)
                {
                    return Shader == other.Shader && Data == other.Data;
                }
                return Shader == other.Shader && Data->IsSameAs(*other.Data);
            }
        };

        class MaterialRecorder : public BaseComponentRecorder<MeshMaterialComponent, MaterialValues>
        {
        public:
            const char* GetName() const override { return "Material"; }

        protected:
            MaterialValues Read(const MeshMaterialComponent& material) const override
            {
                const IMaterialData* data = material.GetMaterialData();
                return {material.GetShader(), data != nullptr ? data->Clone() : nullptr};
            }

            void Write(MeshMaterialComponent& material, const MaterialValues& values) const override
            {
                material.SetShader(values.Shader);
                material.SetMaterialData(values.Data != nullptr ? values.Data->Clone() : nullptr);
            }
        };

        struct MeshConfigValues
        {
            CoreEngine::DepthOptions DepthOptions;
            CoreEngine::StencilOptions StencilOptions;
            CoreEngine::BlendOptions BlendOptions;
            CoreEngine::CullFaceOptions CullFaceOptions;
            int RenderOrder;
            bool CastShadows;

            bool operator==(const MeshConfigValues&) const = default;
        };

        class MeshConfigRecorder : public BaseComponentRecorder<MeshConfigComponent, MeshConfigValues>
        {
        public:
            const char* GetName() const override { return "Render States"; }

        protected:
            MeshConfigValues Read(const MeshConfigComponent& config) const override
            {
                return {
                    config.DepthOptions,
                    config.StencilOptions,
                    config.BlendOptions,
                    config.CullFaceOptions,
                    config.RenderOrder,
                    config.CastShadows};
            }

            void Write(MeshConfigComponent& config, const MeshConfigValues& values) const override
            {
                config.DepthOptions = values.DepthOptions;
                config.StencilOptions = values.StencilOptions;
                config.BlendOptions = values.BlendOptions;
                config.CullFaceOptions = values.CullFaceOptions;
                config.RenderOrder = values.RenderOrder;
                config.CastShadows = values.CastShadows;
            }
        };

        struct DirectionalLightValues
        {
            ColorRGBA Color;
            float Intensity;
            bool CastShadows;
            float ShadowBias;

            bool operator==(const DirectionalLightValues&) const = default;
        };

        class DirectionalLightRecorder : public BaseComponentRecorder<DirectionalLightComponent, DirectionalLightValues>
        {
        public:
            const char* GetName() const override { return "Directional Light"; }

        protected:
            DirectionalLightValues Read(const DirectionalLightComponent& light) const override
            {
                return {light.Color, light.Intensity, light.CastShadows, light.ShadowBias};
            }

            void Write(DirectionalLightComponent& light, const DirectionalLightValues& values) const override
            {
                light.Color = values.Color;
                light.Intensity = values.Intensity;
                light.CastShadows = values.CastShadows;
                light.ShadowBias = values.ShadowBias;
            }
        };

        struct PointLightValues
        {
            ColorRGBA Color;
            float Intensity;
            float Range;
            bool CastShadows;
            float ShadowBias;

            bool operator==(const PointLightValues&) const = default;
        };

        class PointLightRecorder : public BaseComponentRecorder<PointLightComponent, PointLightValues>
        {
        public:
            const char* GetName() const override { return "Point Light"; }

        protected:
            PointLightValues Read(const PointLightComponent& light) const override
            {
                return {light.Color, light.Intensity, light.Range, light.CastShadows, light.ShadowBias};
            }

            void Write(PointLightComponent& light, const PointLightValues& values) const override
            {
                light.Color = values.Color;
                light.Intensity = values.Intensity;
                light.Range = values.Range;
                light.CastShadows = values.CastShadows;
                light.ShadowBias = values.ShadowBias;
            }
        };

        struct SpotLightValues
        {
            ColorRGBA Color;
            float Intensity;
            float Range;
            float InnerConeAngle;
            float OuterConeAngle;
            bool CastShadows;
            float ShadowBias;

            bool operator==(const SpotLightValues&) const = default;
        };

        class SpotLightRecorder : public BaseComponentRecorder<SpotLightComponent, SpotLightValues>
        {
        public:
            const char* GetName() const override { return "Spot Light"; }

        protected:
            SpotLightValues Read(const SpotLightComponent& light) const override
            {
                return {
                    light.Color,
                    light.Intensity,
                    light.Range,
                    light.InnerConeAngle,
                    light.OuterConeAngle,
                    light.CastShadows,
                    light.ShadowBias};
            }

            void Write(SpotLightComponent& light, const SpotLightValues& values) const override
            {
                light.Color = values.Color;
                light.Intensity = values.Intensity;
                light.Range = values.Range;
                light.InnerConeAngle = values.InnerConeAngle;
                light.OuterConeAngle = values.OuterConeAngle;
                light.CastShadows = values.CastShadows;
                light.ShadowBias = values.ShadowBias;
            }
        };

        struct CameraValues
        {
            CameraProjection Projection;
            float FovY;
            float OrthographicHeight;
            float NearClip;
            float FarClip;
            float Exposure;
            // Empty: the renderer sets it from the viewport, so it isn't a value of the user's
            std::optional<float> AspectRatio;

            bool operator==(const CameraValues&) const = default;
        };

        class CameraRecorder : public BaseComponentRecorder<CameraComponent, CameraValues>
        {
        public:
            const char* GetName() const override { return "Camera"; }

        protected:
            CameraValues Read(const CameraComponent& camera) const override
            {
                return {
                    camera.GetProjection(),
                    camera.GetFovY(),
                    camera.GetOrthographicHeight(),
                    camera.GetNearClip(),
                    camera.GetFarClip(),
                    camera.GetExposure(),
                    camera.IsAspectRatioFromViewport() ? std::nullopt : std::optional(camera.GetAspectRatio())};
            }

            void Write(CameraComponent& camera, const CameraValues& values) const override
            {
                // Each of the two also chooses its projection: the one in use goes last
                camera.SetOrthographic(values.OrthographicHeight, values.NearClip, values.FarClip);
                camera.SetPerspective(values.FovY, values.NearClip, values.FarClip);
                if (values.Projection == CameraProjection::Orthographic)
                {
                    camera.SetOrthographic(values.OrthographicHeight, values.NearClip, values.FarClip);
                }
                camera.SetExposure(values.Exposure);
                camera.SetAspectRatioFromViewport(!values.AspectRatio.has_value());
                if (values.AspectRatio.has_value())
                {
                    camera.SetAspectRatio(*values.AspectRatio);
                }
            }
        };

        class SkyboxRecorder : public BaseComponentRecorder<SkyboxComponent, ICubeMap*>
        {
        public:
            const char* GetName() const override { return "Skybox"; }

        protected:
            ICubeMap* Read(const SkyboxComponent& skybox) const override { return skybox.CubeMap; }
            void Write(SkyboxComponent& skybox, ICubeMap* const& cubeMap) const override { skybox.CubeMap = cubeMap; }
        };

        // A Skin is never edited: it is compared by address.
        class SkinnedMeshRecorder : public BaseComponentRecorder<SkinnedMeshComponent, Shared<const Skin>>
        {
        public:
            const char* GetName() const override { return "Skinned Mesh"; }

        protected:
            Shared<const Skin> Read(const SkinnedMeshComponent& mesh) const override { return mesh.GetSkin(); }
            void Write(SkinnedMeshComponent& mesh, const Shared<const Skin>& skin) const override
            {
                mesh.SetSkin(skin);
            }
        };

        class JointRecorder : public BaseComponentRecorder<JointComponent, std::vector<JointBinding>>
        {
        public:
            const char* GetName() const override { return "Joint"; }

        protected:
            std::vector<JointBinding> Read(const JointComponent& joint) const override { return joint.GetBindings(); }

            void Write(JointComponent& joint, const std::vector<JointBinding>& bindings) const override
            {
                joint.SetBindings(bindings);
            }
        };

        // What the controller holds is recorded apart, because several animators may share it.
        struct AnimatorValues
        {
            Shared<AnimatorController> Controller;
            float Speed;
            bool PlayOnStart;

            bool operator==(const AnimatorValues&) const = default;
        };

        class AnimatorRecorder : public BaseComponentRecorder<AnimatorComponent, AnimatorValues>
        {
        public:
            const char* GetName() const override { return "Animator"; }

        protected:
            AnimatorValues Read(const AnimatorComponent& animator) const override
            {
                return {animator.GetController(), animator.GetSpeed(), animator.IsPlayOnStart()};
            }

            void Write(AnimatorComponent& animator, const AnimatorValues& values) const override
            {
                if (animator.GetController() != values.Controller) // It would start again
                {
                    animator.SetController(values.Controller);
                }
                animator.SetSpeed(values.Speed);
                animator.SetPlayOnStart(values.PlayOnStart);
                animator.Stop(); // A component made anew would obey Play On Start in the next frame
            }
        };
    }

    const std::vector<Unique<IComponentRecorder>>& ComponentRecorders::GetAll()
    {
        static const std::vector<Unique<IComponentRecorder>> All = []() {
            std::vector<Unique<IComponentRecorder>> recorders;
            recorders.push_back(std::make_unique<TransformRecorder>());
            recorders.push_back(std::make_unique<MeshRecorder>());
            recorders.push_back(std::make_unique<MaterialRecorder>());
            recorders.push_back(std::make_unique<MeshConfigRecorder>());
            recorders.push_back(std::make_unique<DirectionalLightRecorder>());
            recorders.push_back(std::make_unique<PointLightRecorder>());
            recorders.push_back(std::make_unique<SpotLightRecorder>());
            recorders.push_back(std::make_unique<CameraRecorder>());
            recorders.push_back(std::make_unique<SkyboxRecorder>());
            recorders.push_back(std::make_unique<AnimatorRecorder>());
            recorders.push_back(std::make_unique<SkinnedMeshRecorder>());
            recorders.push_back(std::make_unique<JointRecorder>());
            return recorders;
        }();
        return All;
    }

    const IComponentRecorder* ComponentRecorders::Find(std::string_view name)
    {
        const auto found = std::ranges::find(GetAll(), name, &IComponentRecorder::GetName);
        return found != GetAll().end() ? found->get() : nullptr;
    }
}
