#include <Model/ModelNodeBuilder.hpp>
#include <glm/gtc/quaternion.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>

#include <algorithm>
#include <cmath>
#include <format>

namespace Model {
	using CoreEngine::ColorRGBA;
	using CoreEngine::Node;
	using CoreEngine::TransformComponent;

	namespace {
		// Tầm của đèn điểm/spot khi file không cho (đơn vị scene). Theo KHR_lights_punctual đèn đó chiếu xa vô hạn; engine cần
		// một số hữu hạn, đủ lớn để ở cách 100 đơn vị vẫn còn 99,9% ánh sáng.
		constexpr float UnlimitedLightRange = 1000.0f;

		void AddMesh(Node& node, const ImportedMesh& mesh) {
			node.AddComponent<CoreEngine::MeshComponent>(mesh.Data);

			auto material = std::make_unique<CoreEngine::PhongMaterialData>();
			material->Diffuse = ColorRGBA(mesh.Material.BaseColor.r, mesh.Material.BaseColor.g, mesh.Material.BaseColor.b, mesh.Material.BaseColor.a);
			material->Ambient = ColorRGBA(mesh.Material.Ambient.r, mesh.Material.Ambient.g, mesh.Material.Ambient.b);
			material->Specular = ColorRGBA(mesh.Material.Specular.r, mesh.Material.Specular.g, mesh.Material.Specular.b);
			material->Shininess = mesh.Material.Shininess;
			material->UseVertexColor = mesh.HasVertexColors;
			if (mesh.Material.Alpha == AlphaMode::Mask) material->AlphaCutoff = mesh.Material.AlphaCutoff;
			material->DoubleSided = mesh.Material.Sides == FaceSides::Double;
			material->DiffuseTexture = mesh.Material.DiffuseTexture;
			material->SpecularTexture = mesh.Material.SpecularTexture;
			material->NormalTexture = mesh.Material.NormalTexture;
			material->NormalScale = mesh.Material.NormalScale;
			Unique<CoreEngine::IMaterialData> materialData = std::move(material);
			node.AddComponent<CoreEngine::MeshMaterialComponent>(std::move(materialData));

			// Mesh không cần trạng thái riêng thì vẽ với trạng thái của renderer.
			const bool blend = mesh.Material.Alpha == AlphaMode::Blend;
			const bool cullBackFaces = mesh.Material.Sides == FaceSides::Single;
			if (!blend && !cullBackFaces && mesh.CastShadows) return;

			CoreEngine::MeshConfigComponent* config = node.AddComponent<CoreEngine::MeshConfigComponent>(CoreEngine::RendererConfiguration());
			config->DepthOptions.Enabled = true;
			config->DepthOptions.Operation = blend ? CoreEngine::DepthOperation::ReadOnly : CoreEngine::DepthOperation::ReadAndWrite;
			config->CullFaceOptions.Enabled = cullBackFaces;
			config->CastShadows = mesh.CastShadows;
			// Chỉ Blend mới blending; Opaque bỏ qua alpha, Mask do shader bỏ pixel (không cần blending).
			if (blend) {
				config->BlendOptions.Enabled = true;
				config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
				config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
				config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
				config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
			}
		}

		void AddLightComponent(Node& node, const ImportedLight& light) {
			// Màu đọc từ file có thể đã nhân cường độ: chuyển phần > 1 sang Intensity để Color vẫn nằm trong [0, 1].
			const float peak = std::max({ light.Color.r, light.Color.g, light.Color.b });
			const float excess = std::max(peak, 1.0f);
			const ColorRGBA color(light.Color.r / excess, light.Color.g / excess, light.Color.b / excess);
			const float intensity = light.Intensity * excess;
			const float range = light.Range > 0.0f ? light.Range : UnlimitedLightRange;

			switch (light.Type) {
			case LightType::Directional:
				node.AddComponent<CoreEngine::DirectionalLightComponent>(color, intensity)->CastShadows = light.CastShadows;
				break;
			case LightType::Point:
				node.AddComponent<CoreEngine::PointLightComponent>(color, intensity, range)->CastShadows = light.CastShadows;
				break;
			case LightType::Spot:
				node.AddComponent<CoreEngine::SpotLightComponent>(light.InnerConeAngle, light.OuterConeAngle, color, intensity, range)->CastShadows = light.CastShadows;
				break;
			}
		}

		// Đèn thẳng hàng với node: ở gốc node và (trừ đèn điểm) nhìn theo -Z, như quy ước của TransformComponent.
		bool IsAlignedWithNode(const ImportedLight& light) {
			if (glm::dot(light.Position, light.Position) > 1e-8f) return false;
			if (light.Type == LightType::Point) return true;
			const glm::vec3 direction = glm::normalize(light.Direction);
			return glm::dot(direction, glm::vec3(0.0f, 0.0f, -1.0f)) > 1.0f - 1e-4f;
		}

		void AddLights(Node& node, const ImportedNode& imported) {
			const bool attachToNode = imported.Lights.size() == 1 && IsAlignedWithNode(imported.Lights[0]);
			if (attachToNode) {
				AddLightComponent(node, imported.Lights[0]);
				return;
			}
			for (const ImportedLight& light : imported.Lights) {
				Node* child = node.CreateChild(light.Name.empty() ? "Light" : light.Name);
				TransformComponent* transform = child->AddComponent<TransformComponent>();
				transform->SetPosition(light.Position);
				if (light.Type != LightType::Point && glm::dot(light.Direction, light.Direction) > 1e-8f) {
					const glm::vec3 direction = glm::normalize(light.Direction);
					const glm::vec3 up = std::fabs(direction.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
					transform->SetRotation(glm::quatLookAt(direction, up));
				}
				AddLightComponent(*child, light);
			}
		}
	}

	Node* ModelNodeBuilder::Build(const ImportedScene& scene, Node& parent, const std::string& rootName) {
		if (scene.Nodes.empty()) return nullptr;

		std::vector<Node*> nodes(scene.Nodes.size(), nullptr);
		for (size_t i = 0; i < scene.Nodes.size(); i++) {
			const ImportedNode& imported = scene.Nodes[i];
			const std::string name = i == 0 && !rootName.empty() ? rootName : (imported.Name.empty() ? "Node" : imported.Name);

			// Node cha luôn đứng trước node con trong ImportedScene::Nodes.
			Node* owner = imported.Parent >= 0 ? nodes[static_cast<size_t>(imported.Parent)] : &parent;
			Node* node = owner->CreateChild(name);
			nodes[i] = node;

			if (scene.Flattened) {
				node->AddComponent<TransformComponent>(); // Đỉnh và đèn đã ở toạ độ thế giới
			} else {
				node->AddComponent<TransformComponent>(imported.Position, imported.Rotation, imported.Scale);
			}

			if (imported.Meshes.size() == 1) {
				AddMesh(*node, imported.Meshes[0]);
			} else {
				for (size_t m = 0; m < imported.Meshes.size(); m++) {
					const ImportedMesh& mesh = imported.Meshes[m];
					Node* child = node->CreateChild(mesh.Name.empty() ? std::format("{}_mesh{}", name, m) : mesh.Name);
					child->AddComponent<TransformComponent>();
					AddMesh(*child, mesh);
				}
			}
			AddLights(*node, imported);
		}
		return nodes[0];
	}
}
