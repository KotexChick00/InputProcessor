#include <Model/ModelNodeBuilder.hpp>
#include <glm/gtc/quaternion.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_map>
#include <unordered_set>

namespace Model {
	using CoreEngine::ColorRGBA;
	using CoreEngine::Node;
	using CoreEngine::TransformComponent;

	namespace {
		ColorRGBA ToColor(const glm::vec4& color) {
			return ColorRGBA(color.r, color.g, color.b, color.a);
		}
		ColorRGBA ToColor(const glm::vec3& color) {
			return ColorRGBA(color.r, color.g, color.b);
		}

		Unique<CoreEngine::BaseLitMaterialData> CreatePhong(
			const ImportedMaterial& source, const ImportedPhong& phong
		) {
			auto result = std::make_unique<CoreEngine::PhongMaterialData>();
			result->Diffuse = ToColor(source.BaseColor);
			result->DiffuseTexture = source.BaseColorTexture;
			result->Ambient = ToColor(phong.Ambient);
			result->Specular = ToColor(phong.Specular);
			result->Shininess = phong.Shininess;
			result->SpecularTexture = phong.SpecularTexture;
			result->Emissive = ToColor(phong.Emissive);
			result->EmissiveTexture = phong.EmissiveTexture;
			return result;
		}

		Unique<CoreEngine::BaseLitMaterialData> CreatePbr(const ImportedMaterial& source, const ImportedPbr& pbr) {
			auto result = std::make_unique<CoreEngine::PbrMaterialData>();
			result->BaseColor = ToColor(source.BaseColor);
			result->BaseColorTexture = source.BaseColorTexture;
			result->Metallic = pbr.Metallic;
			result->Roughness = pbr.Roughness;
			result->MetallicRoughnessTexture = pbr.MetallicRoughnessTexture;
			result->Emissive = ToColor(pbr.Emissive);
			result->EmissiveStrength = pbr.EmissiveStrength;
			result->EmissiveTexture = pbr.EmissiveTexture;
			result->OcclusionTexture = pbr.OcclusionTexture;
			result->OcclusionStrength = pbr.OcclusionStrength;
			result->Unlit = pbr.IsUnlit;
			return result;
		}

		Unique<CoreEngine::IMaterialData> CreateMaterial(const ImportedMesh& mesh) {
			const ImportedMaterial& source = mesh.Material;
			const auto* pbr = std::get_if<ImportedPbr>(&source.Shading);
			Unique<CoreEngine::BaseLitMaterialData> result =
				pbr ? CreatePbr(source, *pbr) : CreatePhong(source, std::get<ImportedPhong>(source.Shading));
			result->UseVertexColor = mesh.HasVertexColors;
			if (source.Alpha == AlphaMode::Mask) result->AlphaCutoff = source.AlphaCutoff;
			result->DoubleSided = source.Sides == FaceSides::Double;
			result->NormalTexture = source.NormalTexture;
			result->NormalScale = source.NormalScale;
			return result;
		}

		using Skins = std::vector<Shared<const CoreEngine::Skin>>;

		void AddMesh(Node& node, const ImportedMesh& mesh, const Skins& skins) {
			node.AddComponent<CoreEngine::MeshComponent>(mesh.Data);
			if (mesh.Skin >= 0)
				node.AddComponent<CoreEngine::SkinnedMeshComponent>(skins[static_cast<size_t>(mesh.Skin)]);
			node.AddComponent<CoreEngine::MeshMaterialComponent>(CreateMaterial(mesh));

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

		void AddLights(Node& node, const ImportedNode& imported) {
			const bool attachToNode = imported.Lights.size() == 1 && imported.Lights[0].IsAlignedWithNode();
			if (attachToNode) {
				AddLightComponent(node, imported.Lights[0]);
				return;
			}
			for (const ImportedLight& light : imported.Lights) {
				Node* child = node.CreateChild(light.Name.empty() ? "Light" : light.Name);
				TransformComponent* transform = child->AddComponent<TransformComponent>();
				transform->SetPosition(light.Position);
				transform->SetRotation(light.GetRotation());
				AddLightComponent(*child, light);
			}
		}

		void AddCamera(Node& node, const ImportedCamera& source) {
			auto* camera = node.AddComponent<CoreEngine::CameraComponent>();
			if (source.Type == CameraType::Perspective) {
				const float farClip = source.FarClip > 0.0f ? source.FarClip : UnlimitedFarClip;
				camera->SetPerspective(source.FovY, source.NearClip, farClip);
			} else {
				camera->SetOrthographic(source.Height, source.NearClip, source.FarClip);
			}
			if (source.AspectRatio > 0.0f) camera->SetAspectRatio(source.AspectRatio);
			camera->SetAspectRatioFromViewport(!source.HasFixedAspectRatio);
			camera->SetExposure(source.Exposure);
		}

		// Tắt mesh và đèn của node và của các node con mà ModelNodeBuilder vừa thêm cho nó. Camera và transform không bị ẩn.
		void HideContent(Node& node) {
			node.Traverse([](Node& current) {
				CoreEngine::ECS::Actor actor = current.GetActor();
				actor.DisableComponent<CoreEngine::MeshComponent>();
				actor.DisableComponent<CoreEngine::DirectionalLightComponent>();
				actor.DisableComponent<CoreEngine::PointLightComponent>();
				actor.DisableComponent<CoreEngine::SpotLightComponent>();
			});
		}

		// Track tìm node theo tên và lấy node anh em đầu tiên có tên đó, nên các node con trong targets phải có tên riêng, không
		// có dấu '/' (dấu ngăn cách của đường dẫn). Node khác giữ nguyên tên.
		void MakeNamesFindable(const Node& parent, const std::unordered_set<const Node*>& targets) {
			std::unordered_set<std::string> names, seen;
			std::unordered_map<std::string, int> suffixes;
			for (const auto& child : parent.GetChildren()) names.insert(child->GetName());
			for (const auto& child : parent.GetChildren()) {
				std::string base = child->GetName();
				const bool isFirst = seen.insert(base).second;
				if (!targets.contains(child.get()) || (isFirst && base.find('/') == std::string::npos)) continue;
				std::replace(base.begin(), base.end(), '/', '_');
				std::string name = base;
				while (!names.insert(name).second) name = std::format("{} ({})", base, ++suffixes[base]);
				child->SetName(name);
			}
		}

		// Đường dẫn của track từ root tới node.
		std::string GetTargetPath(const Node& root, const Node& node) {
			std::string path;
			for (const Node* current = &node; current != &root; current = current->GetParent()) {
				path.insert(0, path.empty() ? "" : "/");
				path.insert(0, current->GetName());
			}
			return path;
		}

		template <typename T, typename TConvert>
		void AddKeys(
			CoreEngine::AnimationClip& clip,
			const std::string& path,
			const char* property,
			const ImportedAnimationChannel& channel,
			TConvert convert
		) {
			CoreEngine::AnimationTrack<T>* track = clip.AddTrack<T>(path, property);
			const auto interpolation = channel.Interpolation == AnimationInterpolation::Step
				? CoreEngine::KeyInterpolationSpec::Step
				: CoreEngine::KeyInterpolationSpec::Linear;
			// AddKey gộp hai key cách nhau không quá 0,0001 s. Hai key sát nhau thường là một bước nhảy: lùi key trước lại khi còn
			// chỗ, để giữ được cả hai giá trị.
			constexpr float MinKeySpacing = 0.0002f;
			float earliest = 0.0f;
			for (size_t i = 0; i < channel.Times.size(); ++i) {
				float time = channel.Times[i];
				if (i + 1 < channel.Times.size()) {
					const float latest = channel.Times[i + 1] - MinKeySpacing;
					if (time > latest && latest >= earliest) time = latest;
				}
				track->AddKey(time, convert(channel.Values[i]), interpolation);
				earliest = time + MinKeySpacing;
			}
		}

		CoreEngine::AnimationWrapMode ToWrapMode(AnimationWrap wrap) {
			switch (wrap) {
			case AnimationWrap::Once:     return CoreEngine::AnimationWrapMode::Once;
			case AnimationWrap::PingPong: return CoreEngine::AnimationWrapMode::PingPong;
			default:                      return CoreEngine::AnimationWrapMode::Loop;
			}
		}

		// Node nào làm khớp số mấy của skin nào. Một node có thể là khớp của nhiều skin.
		void AddJoints(const ImportedScene& scene, const std::vector<Node*>& nodes, const Skins& skins) {
			for (size_t i = 0; i < scene.Skins.size(); ++i) {
				const std::vector<int>& joints = scene.Skins[i].Joints;
				for (size_t index = 0; index < joints.size(); ++index) {
					Node& node = *nodes[static_cast<size_t>(joints[index])];
					CoreEngine::JointComponent* joint = node.GetComponent<CoreEngine::JointComponent>();
					if (!joint) joint = node.AddComponent<CoreEngine::JointComponent>();
					joint->AddBinding({ skins[i], static_cast<unsigned int>(index) });
				}
			}
		}

		// Mỗi animation thành một clip và một state của cùng một AnimatorController; state đầu là mặc định.
		void AddAnimations(const ImportedScene& scene, const std::vector<Node*>& nodes) {
			if (scene.Animations.empty()) return;
			Node& root = *nodes[0];
			std::unordered_set<const Node*> targets, parents;
			for (const ImportedAnimation& animation : scene.Animations) {
				for (const ImportedAnimationChannel& channel : animation.Channels) {
					for (const Node* node = nodes[static_cast<size_t>(channel.Node)];
						node != &root && targets.insert(node).second;
						node = node->GetParent())
						parents.insert(node->GetParent());
				}
			}
			for (const Node* node : nodes) {
				if (parents.contains(node)) MakeNamesFindable(*node, targets);
			}

			const auto controller = std::make_shared<CoreEngine::AnimatorController>(root.GetName());
			for (const ImportedAnimation& animation : scene.Animations) {
				std::string name = animation.Name;
				for (int i = 1; controller->FindClip(name); ++i) name = std::format("{} ({})", animation.Name, i);
				const auto clip = controller->CreateClip(name, ToWrapMode(animation.Wrap));
				for (const ImportedAnimationChannel& channel : animation.Channels) {
					const std::string path = GetTargetPath(root, *nodes[static_cast<size_t>(channel.Node)]);
					switch (channel.Property) {
					case AnimatedProperty::Position:
						AddKeys<glm::vec3>(*clip, path, "Transform.Position", channel, [](const glm::vec4& value) {
							return glm::vec3(value);
						});
						break;
					case AnimatedProperty::Rotation:
						AddKeys<glm::quat>(*clip, path, "Transform.Rotation", channel, [](const glm::vec4& value) {
							return glm::quat(value.w, value.x, value.y, value.z);
						});
						break;
					case AnimatedProperty::Scale:
						AddKeys<glm::vec3>(*clip, path, "Transform.Scale", channel, [](const glm::vec4& value) {
							return glm::vec3(value);
						});
						break;
					}
				}
				controller->AddState(name, clip);
			}
			root.AddComponent<CoreEngine::AnimatorComponent>(controller)->SetPlayOnStart(false); // người dùng bấm Play
		}
	}

	Node* ModelNodeBuilder::Build(const ImportedScene& scene, Node& parent, const std::string& rootName) {
		if (scene.Nodes.empty()) return nullptr;

		std::vector<Node*> nodes(scene.Nodes.size(), nullptr);
		Skins skins;
		for (const ImportedSkin& imported : scene.Skins) {
			skins.push_back(
				std::make_shared<CoreEngine::Skin>(CoreEngine::Skin{ imported.Name, imported.InverseBindMatrices })
			);
		}
		std::vector<bool> isHidden(scene.Nodes.size()); // ẩn vì chính nó hoặc vì một node cha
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
				AddMesh(*node, imported.Meshes[0], skins);
			} else {
				for (size_t m = 0; m < imported.Meshes.size(); m++) {
					const ImportedMesh& mesh = imported.Meshes[m];
					Node* child = node->CreateChild(mesh.Name.empty() ? std::format("{}_mesh{}", name, m) : mesh.Name);
					child->AddComponent<TransformComponent>();
					AddMesh(*child, mesh, skins);
				}
			}
			AddLights(*node, imported);
			if (imported.Camera) AddCamera(*node, *imported.Camera);

			isHidden[i] =
				!imported.IsVisible || (imported.Parent >= 0 && isHidden[static_cast<size_t>(imported.Parent)]);
			if (isHidden[i]) HideContent(*node); // các node con của file chưa được thêm
		}
		AddJoints(scene, nodes, skins);
		AddAnimations(scene, nodes);
		return nodes[0];
	}
}
