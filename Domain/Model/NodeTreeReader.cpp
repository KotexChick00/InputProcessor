#include <Model/NodeTreeReader.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>

#include <algorithm>
#include <utility>

namespace Model {
	namespace {
		using CoreEngine::Node;

		glm::vec3 ToVector(const CoreEngine::ColorRGBA& color) { return { color.Red, color.Green, color.Blue }; }

		// Khác trạng thái mà ModelNodeBuilder đặt khi mở lại file: glTF chỉ ghi được trong suốt, vẽ một hay hai mặt.
		bool HasOtherRenderStates(const CoreEngine::MeshConfigComponent& config) {
			const CoreEngine::BlendOptions& blend = config.BlendOptions;
			const CoreEngine::DepthOptions& depth = config.DepthOptions;
			const bool isAlphaBlending = blend.SourceFactorRGBFunc == CoreEngine::BlendRGBFactorFunc::SourceAlpha && blend.DestinationFactorRGBFunc == CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
			const auto depthOperation = blend.Enabled ? CoreEngine::DepthOperation::ReadOnly : CoreEngine::DepthOperation::ReadAndWrite;
			return !depth.Enabled || depth.PassFunc != CoreEngine::DepthPassFunc::Less || depth.Operation != depthOperation || config.StencilOptions.Enabled || config.RenderOrder != 0 ||
				(blend.Enabled && !isAlphaBlending) || (config.CullFaceOptions.Enabled && config.CullFaceOptions.CullFaceMode != CoreEngine::CullFaceMode::Back);
		}

		class TreeReader {
		public:
			explicit TreeReader(const NodeTreeReader::TextureLookup& findTexture) : mFindTexture(findTexture) {}

			// Gốc của cảnh thường là một node rỗng, chỉ để giữ các node khác. Nó chỉ thành một node của file khi mang thứ xuất được.
			void AddRoot(const Node& root) {
				if (root.HasComponent<CoreEngine::TransformComponent>() || root.HasComponent<CoreEngine::MeshComponent>() || root.HasComponent<CoreEngine::DirectionalLightComponent>() ||
					root.HasComponent<CoreEngine::PointLightComponent>() || root.HasComponent<CoreEngine::SpotLightComponent>()) {
					AddNode(root, -1, false);
					return;
				}
				ReportSkippedComponents(root);
				for (const auto& child : root.GetChildren()) AddNode(*child, -1, false);
			}

			// hasParentTransform: có node cha nào mang TransformComponent hay không.
			void AddNode(const Node& node, int parent, bool hasParentTransform) {
				ReportSkippedComponents(node);
				ImportedNode result;
				result.Name = node.GetName();
				result.Parent = parent;
				const auto* transform = GetEnabled<CoreEngine::TransformComponent>(node, "transform");
				if (transform) {
					result.Position = transform->GetPosition();
					result.Rotation = transform->GetRotation();
					result.Scale = transform->GetScale();
				}
				ImportedNode content;
				content.Name = result.Name;
				AddMesh(node, content);
				AddLights(node, content);
				// Renderer vẽ thứ không có transform ở gốc toạ độ thế giới, không theo node cha: nó thành một node gốc riêng.
				const bool isAtWorldOrigin = !transform && hasParentTransform && (!content.Meshes.empty() || !content.Lights.empty());
				if (!isAtWorldOrigin) {
					result.Meshes = std::move(content.Meshes);
					result.Lights = std::move(content.Lights);
				}
				const int index = static_cast<int>(mResult.Nodes.size());
				mResult.Nodes.push_back(std::move(result));
				if (isAtWorldOrigin) mResult.Nodes.push_back(std::move(content));
				for (const auto& child : node.GetChildren()) AddNode(*child, index, hasParentTransform || transform);
			}

			ImportedScene TakeResult() { return std::move(mResult); }

		private:
			void Warn(const Node& node, const std::string& message) { mResult.Warnings.push_back("node '" + node.GetName() + "': " + message); }

			// nullptr khi node không có component này hoặc nó bị tắt.
			template <typename T>
			const T* GetEnabled(const Node& node, const std::string& what) {
				const T* component = node.GetComponent<T>();
				if (!component || component->IsEnabled()) return component;
				Warn(node, "its " + what + " is disabled and is not exported");
				return nullptr;
			}

			template <typename T>
			void ReportSkipped(const Node& node, const std::string& what) {
				if (node.HasComponent<T>()) Warn(node, "its " + what + " is not exported");
			}

			void ReportSkippedComponents(const Node& node) {
				ReportSkipped<CoreEngine::CameraComponent>(node, "camera");
				ReportSkipped<CoreEngine::SkyboxComponent>(node, "skybox");
				ReportSkipped<CoreEngine::ScriptComponent>(node, "scripts");
				ReportSkipped<CoreEngine::AnimatorComponent>(node, "animator");
			}

			void AddMesh(const Node& node, ImportedNode& target) {
				const auto* mesh = GetEnabled<CoreEngine::MeshComponent>(node, "mesh");
				if (!mesh) return;
				ImportedMesh result;
				result.Name = node.GetName();
				result.Data = mesh->GetMeshData();
				ReadMaterial(node, result);
				if (const auto* config = GetEnabled<CoreEngine::MeshConfigComponent>(node, "mesh configuration")) {
					if (HasOtherRenderStates(*config)) Warn(node, "some of its render states (depth, stencil, blending, culling or draw order) are not exported");
					if (config->BlendOptions.Enabled) {
						if (result.Material.Alpha == AlphaMode::Mask) Warn(node, "it is transparent, so its alpha cutoff is not exported");
						result.Material.Alpha = AlphaMode::Blend;
					}
					if (config->CullFaceOptions.Enabled && config->CullFaceOptions.CullFaceMode == CoreEngine::CullFaceMode::Back) result.Material.Sides = FaceSides::Single;
					result.CastShadows = config->CastShadows;
				}
				target.Meshes.push_back(std::move(result));
			}

			void ReadMaterial(const Node& node, ImportedMesh& mesh) {
				mesh.HasVertexColors = !mesh.Data.Colors.empty(); // không có material: renderer vẽ bằng màu đỉnh
				const auto* component = GetEnabled<CoreEngine::MeshMaterialComponent>(node, "material");
				if (!component) return;
				const auto* source = component->GetMaterialDataAs<CoreEngine::PhongMaterialData>();
				if (component->GetShader() || !source) Warn(node, "its material has a shader of its own, which is not exported");
				if (!source) return;
				ImportedMaterial& material = mesh.Material;
				mesh.HasVertexColors = mesh.HasVertexColors && source->UseVertexColor;
				material.BaseColor = glm::vec4(ToVector(source->Diffuse), source->Diffuse.Alpha);
				material.Ambient = ToVector(source->Ambient);
				material.Specular = ToVector(source->Specular);
				material.Shininess = source->Shininess;
				if (source->AlphaCutoff > 0.0f) {
					material.Alpha = AlphaMode::Mask;
					material.AlphaCutoff = source->AlphaCutoff;
				}
				if (source->DoubleSided) material.Sides = FaceSides::Double;
				material.DiffuseTexture = ReadTexture(node, source->DiffuseTexture, material.DiffuseTextureSource);
				material.SpecularTexture = ReadTexture(node, source->SpecularTexture, material.SpecularTextureSource);
				material.NormalTexture = ReadTexture(node, source->NormalTexture, material.NormalTextureSource);
				material.NormalScale = source->NormalScale;
			}

			CoreEngine::ITexture* ReadTexture(const Node& node, CoreEngine::ITexture* texture, std::string& source) {
				if (!texture) return nullptr;
				auto known = std::find_if(mResult.Textures.begin(), mResult.Textures.end(), [&](const ImportedTexture& other) { return other.Texture == texture; });
				if (known == mResult.Textures.end()) {
					ImportedTexture found = mFindTexture(texture);
					if (found.Source.empty()) {
						Warn(node, "one of its textures came from no known image and is not exported");
						return nullptr;
					}
					found.Texture = texture;
					known = mResult.Textures.insert(known, std::move(found));
				}
				source = known->Source;
				return texture;
			}

			void AddLights(const Node& node, ImportedNode& target) {
				if (const auto* light = GetEnabled<CoreEngine::DirectionalLightComponent>(node, "directional light")) AddLight(node, LightType::Directional, *light, target);
				if (const auto* light = GetEnabled<CoreEngine::PointLightComponent>(node, "point light")) AddLight(node, LightType::Point, *light, target).Range = light->Range;
				if (const auto* light = GetEnabled<CoreEngine::SpotLightComponent>(node, "spot light")) {
					ImportedLight& result = AddLight(node, LightType::Spot, *light, target);
					result.Range = light->Range;
					result.InnerConeAngle = light->InnerConeAngle;
					result.OuterConeAngle = light->OuterConeAngle;
				}
			}

			// Hướng và vị trí để mặc định: component đèn chiếu theo -Z từ gốc node.
			template <typename T>
			static ImportedLight& AddLight(const Node& node, LightType type, const T& light, ImportedNode& target) {
				ImportedLight& result = target.Lights.emplace_back();
				result.Name = node.GetName();
				result.Type = type;
				result.Color = ToVector(light.Color);
				result.Intensity = light.Intensity;
				result.CastShadows = light.CastShadows;
				return result;
			}

			const NodeTreeReader::TextureLookup& mFindTexture;
			ImportedScene mResult;
		};
	}

	ImportedScene NodeTreeReader::Read(const CoreEngine::Node& root, const TextureLookup& findTexture) {
		TreeReader reader(findTexture);
		reader.AddRoot(root);
		return reader.TakeResult();
	}
}
