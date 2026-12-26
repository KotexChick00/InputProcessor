#include <Model/AnimationTrackReader.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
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
			// Renderer luôn vẽ mesh trong suốt với độ sâu chỉ đọc, nên giá trị ghi trong component không đổi gì.
			const bool isDepthWriteOff = !blend.Enabled && depth.Operation != CoreEngine::DepthOperation::ReadAndWrite;
			return !depth.Enabled || depth.PassFunc != CoreEngine::DepthPassFunc::Less || isDepthWriteOff || config.StencilOptions.Enabled || config.RenderOrder != 0 ||
				(blend.Enabled && !isAlphaBlending) || (config.CullFaceOptions.Enabled && config.CullFaceOptions.CullFaceMode != CoreEngine::CullFaceMode::Back);
		}

		AnimationWrap ToWrap(CoreEngine::AnimationWrapMode mode) {
			switch (mode) {
			case CoreEngine::AnimationWrapMode::Once:     return AnimationWrap::Once;
			case CoreEngine::AnimationWrapMode::PingPong: return AnimationWrap::PingPong;
			default:                                      return AnimationWrap::Loop;
			}
		}

		// Khác với máy trạng thái mà ModelNodeBuilder dựng khi mở lại file: mỗi clip một state, không có gì khác.
		bool HasOtherStates(
			const CoreEngine::AnimatorComponent& animator, const std::vector<const CoreEngine::AnimationClip*>& clips
		) {
			const CoreEngine::AnimatorController& controller = *animator.GetController();
			const std::vector<CoreEngine::AnimatorState>& states = controller.GetStates();
			if (animator.IsPlayOnStart() || animator.GetSpeed() != 1.0f || !controller.GetParameters().empty())
				return true;
			if (!controller.GetAnyStateTransitions().empty() || controller.GetDefaultState() != 0
				|| states.size() != clips.size())
				return true;
			for (size_t i = 0; i < states.size(); ++i) {
				if (states[i].Clip.get() != clips[i] || states[i].Name != clips[i]->GetName()) return true;
				if (states[i].Speed != 1.0f || !states[i].Transitions.empty()) return true;
			}
			return false;
		}

		class TreeReader {
		public:
			TreeReader(const NodeTreeReader::TextureLookup& findTexture, SkinExport skins)
				: mFindTexture(findTexture) {
				if (skins == SkinExport::Pose) mPose = CoreEngine::SkinPose::Collect();
			}

			// Gốc của cảnh thường là một node rỗng, chỉ để giữ các node khác. Nó chỉ thành một node của file khi mang thứ xuất được.
			void AddRoot(const Node& root) {
				FindHidden(root);
				if (root.HasComponent<CoreEngine::TransformComponent>()
					|| root.HasComponent<CoreEngine::MeshComponent>()
					|| root.HasComponent<CoreEngine::DirectionalLightComponent>()
					|| root.HasComponent<CoreEngine::PointLightComponent>()
					|| root.HasComponent<CoreEngine::SpotLightComponent>()
					|| root.HasComponent<CoreEngine::CameraComponent>()) {
					AddNode(root, -1, false, false);
					return;
				}
				ReportSkippedComponents(root);
				for (const auto& child : root.GetChildren()) AddNode(*child, -1, false, false);
			}

			// Một node không phải gốc của cảnh, xem NodeTreeReader::Read.
			void AddSingleNode(const Node& node) {
				std::vector<const Node*> ancestors;
				for (const Node* ancestor = node.GetParent(); ancestor; ancestor = ancestor->GetParent()) {
					ancestors.push_back(ancestor);
				}
				int parent = -1;
				for (auto ancestor = ancestors.rbegin(); ancestor != ancestors.rend(); ++ancestor) {
					const auto* animator = (*ancestor)->GetComponent<CoreEngine::AnimatorComponent>();
					if (animator && animator->IsEnabled()) {
						Warn(
							**ancestor,
							"its animator can move the exported node, but its clips are not exported with it"
						);
					}
					// Engine bỏ qua transform bị tắt của node cha, nên ở đây cũng vậy.
					const auto* transform = (*ancestor)->GetComponent<CoreEngine::TransformComponent>();
					const bool isMoving =
						transform && transform->IsEnabled() && transform->GetLocalMatrix() != glm::mat4(1.0f);
					if (!isMoving) continue;
					ImportedNode result;
					result.Name = (*ancestor)->GetName();
					result.Parent = parent;
					ReadTransform(*transform, result);
					parent = static_cast<int>(mResult.Nodes.size());
					mResult.Nodes.push_back(std::move(result));
				}
				FindHidden(node);
				AddNode(node, parent, parent >= 0, false);
			}

			// hasParentTransform: có node cha nào mang TransformComponent hay không. isParentHidden: node cha đã được ghi là ẩn.
			void AddNode(const Node& node, int parent, bool hasParentTransform, bool isParentHidden) {
				ReportSkippedComponents(node);
				ImportedNode result;
				result.Name = node.GetName();
				result.Parent = parent;
				const auto* transform = GetEnabled<CoreEngine::TransformComponent>(node, "transform");
				if (transform) ReadTransform(*transform, result);
				ImportedNode shown, disabled; // mesh và đèn đang bật cùng camera; mesh và đèn bị tắt
				AddMesh(node, shown, disabled);
				AddLights(node, shown, disabled);
				AddCamera(node, shown);
				// glTF ẩn cả cây con. Cây con không còn gì hiện thì ẩn ở node trên cùng; nếu còn thì thứ bị tắt ra một node riêng.
				const bool isHidden = isParentHidden || mHidden.contains(&node);
				result.IsVisible = isParentHidden || !isHidden;
				shown.Name = result.Name;
				shown.IsVisible = !isHidden;
				disabled.Name = result.Name + " (hidden)";
				disabled.IsVisible = false;
				if (isHidden) {
					shown.Meshes.swap(disabled.Meshes);
					shown.Lights.swap(disabled.Lights);
				}
				// Renderer vẽ thứ không có transform ở gốc toạ độ thế giới, không theo node cha: nó thành một node gốc riêng.
				const bool isAtWorldOrigin = !transform && hasParentTransform;
				if (!isAtWorldOrigin) {
					result.Meshes = std::move(shown.Meshes);
					result.Lights = std::move(shown.Lights);
					result.Camera = shown.Camera;
				}
				const int index = static_cast<int>(mResult.Nodes.size());
				mResult.Nodes.push_back(std::move(result));
				mIndices[&node] = index;
				if (isAtWorldOrigin) AddContentNode(std::move(shown), -1);
				AddContentNode(std::move(disabled), isAtWorldOrigin ? -1 : index);
				for (const auto& child : node.GetChildren())
					AddNode(*child, index, hasParentTransform || transform, isHidden);
			}

			// Node chỉ để mang mesh, đèn hoặc camera của một node khác; không thêm khi nó rỗng.
			void AddContentNode(ImportedNode&& content, int parent) {
				if (content.Meshes.empty() && content.Lights.empty() && !content.Camera) return;
				content.Parent = parent;
				mResult.Nodes.push_back(std::move(content));
			}

			struct Content {
				bool HasEnabled = false;
				bool HasDisabled = false;
			};

			// Ghi vào mHidden các node mà cây con của nó có mesh hoặc đèn, và tất cả đều bị tắt.
			Content FindHidden(const Node& node) {
				Content result;
				const auto add = [&](const CoreEngine::ECS::IComponent* component) {
					if (component) (component->IsEnabled() ? result.HasEnabled : result.HasDisabled) = true;
				};
				add(node.GetComponent<CoreEngine::MeshComponent>());
				add(node.GetComponent<CoreEngine::DirectionalLightComponent>());
				add(node.GetComponent<CoreEngine::PointLightComponent>());
				add(node.GetComponent<CoreEngine::SpotLightComponent>());
				for (const auto& child : node.GetChildren()) {
					const Content content = FindHidden(*child);
					result.HasEnabled = result.HasEnabled || content.HasEnabled;
					result.HasDisabled = result.HasDisabled || content.HasDisabled;
				}
				if (result.HasDisabled && !result.HasEnabled) mHidden.insert(&node);
				return result;
			}

			// Gọi sau khi mọi node đã được thêm: track của một animator trỏ tới các node con.
			void AddAnimations() {
				for (const auto& [node, animator] : mAnimators) {
					std::vector<const CoreEngine::AnimationClip*> clips;
					const bool isFirst = mResult.Animations.empty();
					if (animator->GetController()) {
						for (const auto& clip : animator->GetController()->GetClips()) {
							if (AddClip(*node, *clip)) clips.push_back(clip.get());
						}
					}
					if (clips.empty()) {
						Warn(*node, "its animator has no clip that can be exported");
						continue;
					}
					// Định dạng chỉ giữ hình khối không ghi clip nào, nên câu cho nó không nói về clip đã ghi.
					if (HasOtherStates(*animator, clips)) {
						Warn(
							*node,
							mPose
								? "its animator is not exported"
								: "the state machine and the settings of its animator are not exported, only the clips"
						);
					}
					if (!isFirst && !mPose) {
						Warn(
							*node,
							"its clips are exported next to those of another animator: opened again, a single animator has them all"
						);
					}
				}
			}

			// Gọi sau khi mọi node đã được thêm. Tới đây ImportedMesh::Skin là số trong mSkins; một skin chỉ được ghi khi mọi
			// khớp của nó nằm trong các node được xuất, và số của mesh được đổi sang số trong ImportedScene::Skins.
			void AddSkins() {
				if (mPose) {
					if (mHasPosedMesh)
						mResult.Warnings.emplace_back("a skinned mesh is written in the pose of its joints");
					return;
				}
				std::vector<std::vector<int>> joints(mSkins.size());
				for (size_t i = 0; i < mSkins.size(); ++i) joints[i].assign(mSkins[i]->InverseBindMatrices.size(), -1);
				ReadJoints(joints);

				std::vector<int> written(mSkins.size(), -1);
				for (size_t i = 0; i < mSkins.size(); ++i) {
					const bool isComplete = !joints[i].empty() && joints[i].size() <= CoreEngine::MAX_SKIN_JOINTS
						&& std::ranges::find(joints[i], -1) == joints[i].end();
					if (!isComplete) continue;
					written[i] = static_cast<int>(mResult.Skins.size());
					mResult.Skins.push_back({ mSkins[i]->Name, std::move(joints[i]), mSkins[i]->InverseBindMatrices });
				}
				JoinSkinTrees();
				for (ImportedNode& node : mResult.Nodes) {
					for (ImportedMesh& mesh : node.Meshes) {
						if (mesh.Skin < 0) continue;
						mesh.Skin = written[static_cast<size_t>(mesh.Skin)];
						if (mesh.Skin >= 0) continue;
						ClearJoints(mesh.Data);
						mResult.Warnings.push_back(
							"node '" + mesh.Name
							+ "': the skin of its mesh is not written: not all of its joints are among the exported nodes"
						);
					}
				}
			}

			ImportedScene TakeResult() { return std::move(mResult); }

		private:
			// glTF đòi các khớp của một skin có chung một node cha. Khớp bị kéo ra gốc cảnh (gốc cảnh không được ghi) thì
			// không có, nên các cây chứa khớp được đặt dưới một node rỗng. Node cha phải đứng trước node con trong Nodes, nên
			// node này được chèn vào đầu và mọi chỉ số tăng một.
			void JoinSkinTrees() {
				const auto topOf = [this](int node) {
					while (mResult.Nodes[static_cast<size_t>(node)].Parent >= 0) {
						node = mResult.Nodes[static_cast<size_t>(node)].Parent;
					}
					return node;
				};
				std::unordered_set<int> split;
				for (const ImportedSkin& skin : mResult.Skins) {
					std::unordered_set<int> tops;
					for (const int joint : skin.Joints) tops.insert(topOf(joint));
					if (tops.size() < 2) continue;
					split.insert(tops.begin(), tops.end());
					mResult.Warnings.push_back(
						"skin '" + skin.Name + "': its joints have no common parent, so an empty node is written above them"
					);
				}
				if (split.empty()) return;

				for (size_t i = 0; i < mResult.Nodes.size(); ++i) {
					int& parent = mResult.Nodes[i].Parent;
					if (parent >= 0) ++parent;
					else if (split.contains(static_cast<int>(i))) parent = 0;
				}
				for (ImportedSkin& skin : mResult.Skins) {
					for (int& joint : skin.Joints) ++joint;
				}
				for (auto& [node, index] : mIndices) ++index;
				ImportedNode joined;
				joined.Name = "skeleton";
				mResult.Nodes.insert(mResult.Nodes.begin(), std::move(joined));
			}

			static void ClearJoints(CoreEngine::MeshData& data) {
				data.JointIndices.clear();
				data.JointWeights.clear();
			}

			int AddSkin(const CoreEngine::Skin* skin) {
				const auto known = std::ranges::find(mSkins, skin);
				if (known != mSkins.end()) return static_cast<int>(known - mSkins.begin());
				mSkins.push_back(skin);
				return static_cast<int>(mSkins.size()) - 1;
			}

			// joints[i][k]: node của file làm khớp k của mSkins[i]. Khớp của một skin không mesh nào được xuất đi theo được
			// cảnh báo một lần cho mỗi skin.
			void ReadJoints(std::vector<std::vector<int>>& joints) {
				std::vector<std::pair<int, const Node*>> nodes;
				nodes.reserve(mIndices.size());
				for (const auto& [node, index] : mIndices) {
					nodes.emplace_back(index, node);
				}
				std::ranges::sort(nodes);
				std::unordered_set<const CoreEngine::Skin*> reported;
				for (const auto& [index, node] : nodes) {
					const auto* component = node->GetComponent<CoreEngine::JointComponent>();
					if (!component) continue;
					for (const CoreEngine::JointBinding& binding : component->GetBindings()) {
						if (!binding.Skin) continue;
						const auto known = std::ranges::find(mSkins, binding.Skin.get());
						if (known == mSkins.end()) {
							if (reported.insert(binding.Skin.get()).second) {
								Warn(
									*node,
									"it is a joint of a skin whose mesh is not exported, so the skin is not written"
								);
							}
							continue;
						}
						std::vector<int>& slots = joints[static_cast<size_t>(known - mSkins.begin())];
						if (binding.Index < slots.size()) slots[binding.Index] = index;
					}
				}
			}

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
				ReportSkipped<CoreEngine::SkyboxComponent>(node, "skybox");
				ReportSkipped<CoreEngine::ScriptComponent>(node, "scripts");
				if (const auto* animator = GetEnabled<CoreEngine::AnimatorComponent>(node, "animator"))
					mAnimators.emplace_back(&node, animator);
			}

			static void ReadTransform(const CoreEngine::TransformComponent& transform, ImportedNode& target) {
				target.Position = transform.GetPosition();
				target.Rotation = transform.GetRotation();
				target.Scale = transform.GetScale();
			}

			void AddCamera(const Node& node, ImportedNode& target) {
				const auto* source = GetEnabled<CoreEngine::CameraComponent>(node, "camera");
				if (!source) return;
				ImportedCamera camera;
				const bool isPerspective = source->GetProjection() == CoreEngine::CameraProjection::Perspective;
				camera.Type = isPerspective ? CameraType::Perspective : CameraType::Orthographic;
				camera.FovY = source->GetFovY();
				camera.Height = source->GetOrthographicHeight();
				camera.NearClip = source->GetNearClip();
				camera.FarClip =
					isPerspective && source->GetFarClip() == UnlimitedFarClip ? 0.0f : source->GetFarClip();
				camera.HasFixedAspectRatio = !source->IsAspectRatioFromViewport();
				// CameraComponent không nhớ tỉ lệ có được nêu hay không. 1 là số ban đầu của nó: camera theo khung nhìn mà còn
				// số đó thì coi như không nêu, để chương trình khác cũng vẽ theo khung nhìn của mình.
				const bool isRatioStated =
					!isPerspective || camera.HasFixedAspectRatio || source->GetAspectRatio() != 1.0f;
				camera.AspectRatio = isRatioStated ? source->GetAspectRatio() : 0.0f;
				camera.Exposure = source->GetExposure();
				const bool isEmpty = source->GetFarClip() <= source->GetNearClip();
				if (camera.IsValid() && !isEmpty) {
					target.Camera = camera;
					return;
				}
				Warn(
					node,
					"its camera has a field of view, size or clip plane that a file can't hold and is not exported"
				);
			}

			// false khi clip không có gì ghi được.
			bool AddClip(const Node& node, const CoreEngine::AnimationClip& clip) {
				ImportedAnimation result;
				result.Name = clip.GetName();
				result.Wrap = ToWrap(clip.GetWrapMode());
				const std::string clipLabel = "clip '" + clip.GetName() + "'";
				Node& root = *Node::FromEntity(node.GetEntityID()); // ResolveTarget không nhận const
				for (const auto& track : clip.GetTracks()) {
					if (track->GetKeyCount() == 0) continue;
					const std::string label = clipLabel + ": its track of " + track->GetProperty()->GetName() + " on '"
						+ track->GetTargetPath() + "' ";
					std::optional<ImportedAnimationChannel> channel =
						AnimationTrackReader::Read(*track, clip.GetLength());
					if (!channel) {
						Warn(node, label + "is not exported: a file only holds positions, rotations and scales");
						continue;
					}
					const Node* target = CoreEngine::AnimationClip::ResolveTarget(root, track->GetTargetPath());
					const auto* transform = target ? target->GetComponent<CoreEngine::TransformComponent>() : nullptr;
					if (!transform || !transform->IsEnabled()) {
						Warn(node, label + "has no node to move and is not exported");
						continue;
					}
					channel->Node = mIndices.at(target);
					// Rotation và RotationEuler cùng đổi góc xoay; khi phát, track đứng sau ghi đè.
					const auto overridden = std::find_if(
						result.Channels.begin(), result.Channels.end(), [&](const ImportedAnimationChannel& other) {
							return other.Node == channel->Node && other.Property == channel->Property;
						}
					);
					if (overridden != result.Channels.end()) {
						Warn(node, label + "replaces another track of the same rotation, which is not exported");
						*overridden = std::move(*channel);
						continue;
					}
					result.Channels.push_back(std::move(*channel));
				}
				if (result.Channels.empty()) {
					Warn(node, clipLabel + " has no keys that can be exported");
					return false;
				}
				mResult.Animations.push_back(std::move(result));
				return true;
			}

			void AddMesh(const Node& node, ImportedNode& shown, ImportedNode& disabled) {
				const auto* mesh = node.GetComponent<CoreEngine::MeshComponent>();
				if (!mesh) {
					ReportSkipped<CoreEngine::SkinnedMeshComponent>(node, "skin without a mesh");
					return;
				}
				ImportedNode& target = mesh->IsEnabled() ? shown : disabled;
				ImportedMesh result;
				result.Name = node.GetName();
				result.Data = mesh->GetMeshData();
				const auto* skinned = GetEnabled<CoreEngine::SkinnedMeshComponent>(node, "skin");
				std::optional<CoreEngine::SkinPalette> palette;
				if (mPose && mesh->IsEnabled()) palette = mPose->FindPalette(*mesh);
				if (palette) {
					ApplyPose(result.Data, *palette);
				} else if (!mPose && skinned && skinned->GetSkin() && result.Data.HasJoints()) {
					result.Skin = AddSkin(skinned->GetSkin().get());
				} else {
					ClearJoints(result.Data);
				}
				ReadMaterial(node, result);
				if (const auto* config = GetEnabled<CoreEngine::MeshConfigComponent>(node, "mesh configuration")) {
					if (HasOtherRenderStates(*config)) Warn(node, "some of its render states (depth, stencil, blending, culling or draw order) are not exported");
					if (config->BlendOptions.Enabled) {
						if (result.Material.Alpha == AlphaMode::Mask && !mPose)
							Warn(node, "it is transparent, so its alpha cutoff is not exported");
						result.Material.Alpha = AlphaMode::Blend;
					}
					if (config->CullFaceOptions.Enabled && config->CullFaceOptions.CullFaceMode == CoreEngine::CullFaceMode::Back) result.Material.Sides = FaceSides::Single;
					result.CastShadows = config->CastShadows;
				}
				if (!palette) {
					target.Meshes.push_back(std::move(result));
					return;
				}
				// Đỉnh đã theo toạ độ cảnh: không nằm dưới transform nào nữa.
				ImportedNode posed;
				posed.Name = result.Name;
				posed.Meshes.push_back(std::move(result));
				mResult.Nodes.push_back(std::move(posed));
				mHasPosedMesh = true;
			}

			// Đặt đỉnh và normal theo các khớp như vertex shader, rồi mesh thôi là mesh có skin.
			static void ApplyPose(CoreEngine::MeshData& data, const CoreEngine::SkinPalette& palette) {
				const bool hasNormals = data.Normals.size() == data.Positions.size();
				for (size_t vertex = 0; vertex < data.Positions.size(); ++vertex) {
					glm::mat4 matrix(0.0f);
					for (int i = 0; i < 4; ++i) {
						const float weight = data.JointWeights[vertex][i];
						const float index = data.JointIndices[vertex][i];
						if (weight == 0.0f) continue;
						if (!(index >= 0.0f && index < static_cast<float>(palette.JointMatrices.size()))) continue;
						matrix += palette.JointMatrices[static_cast<size_t>(index)] * weight;
					}
					data.Positions[vertex] = glm::vec3(matrix * glm::vec4(data.Positions[vertex], 1.0f));
					if (hasNormals) data.Normals[vertex] = TransformNormal(glm::mat3(matrix), data.Normals[vertex]);
				}
				if (palette.Mirrored) {
					data.FillDefaultIndices();
					for (size_t first = 0; first + 3 <= data.Indices.size(); first += 3) {
						std::swap(data.Indices[first + 1], data.Indices[first + 2]);
					}
				}
				ClearJoints(data);
			}

			void ReadMaterial(const Node& node, ImportedMesh& mesh) {
				mesh.HasVertexColors = !mesh.Data.Colors.empty(); // không có material: renderer vẽ bằng màu đỉnh
				const auto* component = GetEnabled<CoreEngine::MeshMaterialComponent>(node, "material");
				if (!component) return;
				const auto* phong = component->GetMaterialDataAs<CoreEngine::PhongMaterialData>();
				const auto* pbr = component->GetMaterialDataAs<CoreEngine::PbrMaterialData>();
				if (component->GetShader() || (!phong && !pbr))
					Warn(node, "its material has a shader of its own, which is not exported");
				if (const auto* lit = component->GetMaterialDataAs<CoreEngine::BaseLitMaterialData>())
					ReadCommonFields(node, *lit, mesh);
				if (phong) ReadPhong(node, *phong, mesh.Material);
				else if (pbr) ReadPbr(node, *pbr, mesh.Material);
			}

			void ReadCommonFields(const Node& node, const CoreEngine::BaseLitMaterialData& source, ImportedMesh& mesh) {
				ImportedMaterial& material = mesh.Material;
				mesh.HasVertexColors = mesh.HasVertexColors && source.UseVertexColor;
				if (source.AlphaCutoff > 0.0f) {
					material.Alpha = AlphaMode::Mask;
					material.AlphaCutoff = source.AlphaCutoff;
				}
				if (source.DoubleSided) material.Sides = FaceSides::Double;
				material.NormalTexture = ReadTexture(node, source.NormalTexture);
				material.NormalScale = source.NormalScale;
			}

			void ReadPhong(const Node& node, const CoreEngine::PhongMaterialData& source, ImportedMaterial& material) {
				ImportedPhong& phong = material.Shading.emplace<ImportedPhong>();
				material.BaseColor = glm::vec4(ToVector(source.Diffuse), source.Diffuse.Alpha);
				phong.Ambient = ToVector(source.Ambient);
				phong.Specular = ToVector(source.Specular);
				phong.Shininess = source.Shininess;
				material.BaseColorTexture = ReadTexture(node, source.DiffuseTexture);
				phong.SpecularTexture = ReadTexture(node, source.SpecularTexture);
				phong.Emissive = ToVector(source.Emissive);
				phong.EmissiveTexture = ReadTexture(node, source.EmissiveTexture);
			}

			void ReadPbr(const Node& node, const CoreEngine::PbrMaterialData& source, ImportedMaterial& material) {
				ImportedPbr& pbr = material.Shading.emplace<ImportedPbr>();
				material.BaseColor = glm::vec4(ToVector(source.BaseColor), source.BaseColor.Alpha);
				pbr.Metallic = source.Metallic;
				pbr.Roughness = source.Roughness;
				pbr.Emissive = ToVector(source.Emissive);
				pbr.EmissiveStrength = source.EmissiveStrength;
				pbr.OcclusionStrength = source.OcclusionStrength;
				pbr.IsUnlit = source.Unlit;
				material.BaseColorTexture = ReadTexture(node, source.BaseColorTexture);
				pbr.MetallicRoughnessTexture = ReadTexture(node, source.MetallicRoughnessTexture);
				pbr.OcclusionTexture = ReadTexture(node, source.OcclusionTexture);
				pbr.EmissiveTexture = ReadTexture(node, source.EmissiveTexture);
			}

			CoreEngine::ITexture* ReadTexture(const Node& node, CoreEngine::ITexture* texture) {
				if (!texture) return nullptr;
				std::vector<ImportedTexture>& textures = mResult.Textures;
				if (std::ranges::find(textures, texture, &ImportedTexture::Texture) != textures.end()) return texture;
				ImportedTexture found = mFindTexture(texture);
				if (found.Source.empty()) {
					Warn(node, "one of its textures came from no known image and is not exported");
					return nullptr;
				}
				found.Texture = texture;
				textures.push_back(std::move(found));
				return texture;
			}

			void AddLights(const Node& node, ImportedNode& shown, ImportedNode& disabled) {
				if (const auto* light = node.GetComponent<CoreEngine::DirectionalLightComponent>()) {
					AddLight(node, LightType::Directional, *light, light->IsEnabled() ? shown : disabled);
				}
				if (const auto* light = node.GetComponent<CoreEngine::PointLightComponent>()) {
					AddLight(node, LightType::Point, *light, light->IsEnabled() ? shown : disabled).Range =
						light->Range;
				}
				if (const auto* light = node.GetComponent<CoreEngine::SpotLightComponent>()) {
					ImportedLight& result =
						AddLight(node, LightType::Spot, *light, light->IsEnabled() ? shown : disabled);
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
			std::unordered_set<const Node*> mHidden; // xem FindHidden
			std::unordered_map<const Node*, int> mIndices; // chỉ số trong mResult.Nodes
			std::vector<std::pair<const Node*, const CoreEngine::AnimatorComponent*>> mAnimators;
			std::vector<const CoreEngine::Skin*> mSkins; // skin của các mesh đã đọc
			std::optional<CoreEngine::SkinPose> mPose; // có khi đọc theo SkinExport::Pose
			bool mHasPosedMesh = false;
			ImportedScene mResult;
		};
	}

	ImportedScene NodeTreeReader::Read(
		const CoreEngine::Node& root, const TextureLookup& findTexture, SkinExport skins
	) {
		TreeReader reader(findTexture, skins);
		if (root.IsRoot()) reader.AddRoot(root);
		else reader.AddSingleNode(root);
		reader.AddSkins();
		reader.AddAnimations();
		return reader.TakeResult();
	}
}
