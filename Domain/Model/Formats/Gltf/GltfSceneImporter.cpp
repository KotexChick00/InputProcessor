#include <Logger/Logger.hpp>
#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfAnimationReader.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfMeshReader.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Formats/Gltf/GltfUri.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

namespace Model {
	namespace {
		using CoreEngine::MagFilterMethod;
		using CoreEngine::MinFilterMethod;
		using CoreEngine::TextureColorSpace;
		using CoreEngine::TextureConfiguration;
		using CoreEngine::WrapMethod;

		// Các extension mà bỏ qua chỉ làm hình khác đi. Đặc tả đòi từ chối, nhưng mở được vẫn có ích hơn: có cảnh báo.
		bool IsIgnorable(std::string_view extension) {
			return extension.starts_with("KHR_materials_") || extension == "KHR_texture_transform"
				|| extension == "KHR_animation_pointer";
		}

		bool IsSupported(std::string_view extension) {
			return extension == "KHR_lights_punctual" || extension == "KHR_mesh_quantization"
				|| extension == "KHR_node_visibility" || extension == "KHR_materials_emissive_strength"
				|| extension == "KHR_materials_unlit";
		}

		WrapMethod ToWrapMethod(int value) {
			switch (value) {
			case 33071: return WrapMethod::ClampToEdge;
			case 33648: return WrapMethod::MirroedRepeat;
			default:    return WrapMethod::Repeat; // 10497
			}
		}

		TextureConfiguration ToTextureConfiguration(const GltfSampler& sampler) {
			TextureConfiguration result; // không nêu filter: của engine
			result.WrapSMethod = ToWrapMethod(sampler.WrapS);
			result.WrapTMethod = ToWrapMethod(sampler.WrapT);
			if (sampler.MagFilter == 9728) result.MagFilter = MagFilterMethod::Nearest;
			switch (sampler.MinFilter) {
			case 9728: result.MinFilter = MinFilterMethod::Nearest; break;
			case 9729: result.MinFilter = MinFilterMethod::BiLinear; break;
			case 9984: result.MinFilter = MinFilterMethod::NearestMimapNearest; break;
			case 9985: result.MinFilter = MinFilterMethod::BiLinearMimapNearest; break;
			case 9986: result.MinFilter = MinFilterMethod::NearestMimapBiLinear; break;
			default: break;
			}
			return result;
		}

		AnimationWrap ToWrap(GltfAnimationWrap wrap) {
			switch (wrap) {
			case GltfAnimationWrap::Once:     return AnimationWrap::Once;
			case GltfAnimationWrap::PingPong: return AnimationWrap::PingPong;
			default:                          return AnimationWrap::Loop;
			}
		}

		glm::mat4 Compose(const glm::vec3& position, const glm::quat& rotation, const glm::vec3& scale) {
			return glm::scale(glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(rotation), scale);
		}

		glm::quat NormalizeRotation(const glm::quat& rotation) {
			const float length = glm::length(rotation);
			return length > 0.0f && std::isfinite(length) ? rotation / length : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		}

		// Vector dài 1 vuông góc với axis (dài 1).
		glm::vec3 AnyPerpendicular(const glm::vec3& axis) {
			const glm::vec3 other = std::fabs(axis.x) < 0.5f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
			return glm::normalize(glm::cross(axis, other));
		}

		// Ba trục vuông góc (một phép xoay) gần các cột của matrix nhất: Gram-Schmidt, cột bằng 0 được dựng từ hai cột kia.
		glm::mat3 ToRotation(const glm::mat3& matrix, const glm::vec3& lengths) {
			// Trục dài nhất đứng trước, để cột bằng 0 không bao giờ là điểm bắt đầu.
			int first = 0;
			for (int i = 1; i < 3; ++i) if (std::fabs(lengths[i]) > std::fabs(lengths[first])) first = i;
			if (lengths[first] == 0.0f) return glm::mat3(1.0f);
			const int second = (first + 1) % 3, third = (first + 2) % 3;
			constexpr float MinSine = 1e-6f;
			glm::mat3 axes(1.0f);
			axes[first] = matrix[first] / lengths[first];
			const auto rejected = [&](int column) { // phần của cột vuông góc với trục thứ nhất
				if (lengths[column] == 0.0f) return glm::vec3(0.0f);
				const glm::vec3 axis = matrix[column] / lengths[column];
				return axis - axes[first] * glm::dot(axes[first], axis);
			};
			if (const glm::vec3 axis = rejected(second); glm::length(axis) > MinSine) axes[second] = glm::normalize(axis);
			else if (const glm::vec3 other = rejected(third); glm::length(other) > MinSine) axes[second] = glm::cross(glm::normalize(other), axes[first]);
			else axes[second] = AnyPerpendicular(axes[first]);
			axes[third] = glm::cross(axes[first], axes[second]);
			return axes;
		}

		// Tách ma trận thành TRS; HasShear khi ghép lại không ra ma trận cũ.
		void Decompose(const glm::mat4& matrix, ImportedNode& node) {
			const glm::mat3 linear(matrix);
			glm::vec3 scale(glm::length(linear[0]), glm::length(linear[1]), glm::length(linear[2]));
			if (glm::determinant(linear) < 0.0f) scale.x = -scale.x; // lật trục nào cũng được, phép xoay bù phần còn lại
			node.Position = glm::vec3(matrix[3]);
			node.Rotation = NormalizeRotation(glm::quat_cast(ToRotation(linear, scale)));
			node.Scale = scale;
			node.HasShear = IsShearDropped(matrix, Compose(node.Position, node.Rotation, node.Scale));
		}

		// Một lần đổi GltfDocument thành ImportedScene.
		class SceneBuilder {
		public:
			SceneBuilder(const GltfDocument& document, const std::filesystem::path& directory, CoreEngine::BaseResourceManager* resourceManager)
				: mDocument(document), mDirectory(directory), mResourceManager(resourceManager), mMaterials(document.Materials.size()) {}

			std::unique_ptr<ImportedScene> Build(size_t maxEntities) {
				CheckExtensions();
				ReportSkippedParts();
				const std::vector<int> roots = mDocument.Scene >= 0 ? mDocument.Scenes[static_cast<size_t>(mDocument.Scene)].Nodes : std::vector<int>();
				if (roots.empty()) throw GltfError("the scene has no nodes");
				AddNodes(roots);

				size_t entityCount = mResult->Nodes.size();
				for (const int source : mSources) {
					if (source < 0) continue;
					const GltfNode& node = mDocument.Nodes[static_cast<size_t>(source)];
					if (node.Mesh >= 0) entityCount += mDocument.Meshes[static_cast<size_t>(node.Mesh)].Primitives.size();
					if (node.Light >= 0) ++entityCount;
				}
				if (entityCount > maxEntities) {
					Warn(std::format("it needs up to {} entities (limit {}), so it is merged into one node", entityCount, maxEntities));
					AddFlattenedContent();
				}
				else {
					AddSkins();
					for (size_t i = 0; i < mSources.size(); ++i) {
						if (mSources[i] < 0) continue;
						const GltfNode& node = mDocument.Nodes[static_cast<size_t>(mSources[i])];
						AddContent(node, glm::mat4(1.0f), mResult->Nodes[i]);
						AddCamera(node, mResult->Nodes[i]);
					}
				}
				AddAnimations();
				return std::move(mResult);
			}

		private:
			void Warn(const std::string& message) { mResult->Warn(message); }

			void CheckExtensions() {
				for (const std::string& extension : mDocument.ExtensionsRequired) {
					if (IsSupported(extension)) continue;
					if (!IsIgnorable(extension)) throw GltfError("it requires the extension " + extension + ", which is not supported");
					Warn("it requires the extension " + extension + ", which is ignored: it may look different");
				}
			}

			void ReportSkippedParts() {
				if (mDocument.Scenes.size() > 1) Warn(std::format("only scene {} of {} is read", mDocument.Scene, mDocument.Scenes.size()));
			}

			// Thêm các node (chưa có mesh và đèn) theo chiều sâu: cha luôn đứng trước con. mSources[i]: node của file ứng với
			// Nodes[i], -1 cho node gốc thêm vào. GltfReader đã kiểm rằng cây không có vòng.
			void AddNodes(const std::vector<int>& roots) {
				int parentOfRoots = -1;
				if (roots.size() > 1) { // ModelNodeBuilder dựng model dưới đúng một node
					mResult->Nodes.emplace_back().Name = "ROOT";
					mSources.push_back(-1);
					mWorldMatrices.emplace_back(1.0f);
					parentOfRoots = 0;
				}
				std::vector<std::pair<int, int>> stack; // node của file, chỉ số node cha trong Nodes
				for (size_t i = roots.size(); i > 0; --i) stack.emplace_back(roots[i - 1], parentOfRoots);
				while (!stack.empty()) {
					const auto [source, parent] = stack.back();
					stack.pop_back();
					const GltfNode& node = mDocument.Nodes[static_cast<size_t>(source)];
					ImportedNode& imported = mResult->Nodes.emplace_back();
					imported.Name = node.Name.empty() ? std::format("nodes[{}]", source) : node.Name;
					imported.Parent = parent;
					imported.IsVisible = node.IsVisible;
					glm::mat4 local;
					if (node.Matrix) {
						local = *node.Matrix;
						Decompose(local, imported);
						if (imported.HasShear) Warn("node '" + imported.Name + "' has a shear, which is dropped");
					}
					else {
						imported.Position = node.Translation;
						imported.Rotation = NormalizeRotation(node.Rotation);
						imported.Scale = node.Scale;
						local = Compose(imported.Position, imported.Rotation, imported.Scale);
					}
					mSources.push_back(source);
					mWorldMatrices.push_back(parent >= 0 ? mWorldMatrices[static_cast<size_t>(parent)] * local : local);
					const int index = static_cast<int>(mResult->Nodes.size()) - 1;
					for (size_t i = node.Children.size(); i > 0; --i) stack.emplace_back(node.Children[i - 1], index);
				}
			}

			// Số của node trong mResult->Nodes theo số trong file, -1: ngoài scene.
			std::vector<int> ImportedIndices() const {
				std::vector<int> result(mDocument.Nodes.size(), -1);
				for (size_t i = 0; i < mSources.size(); ++i) {
					if (mSources[i] >= 0) result[static_cast<size_t>(mSources[i])] = static_cast<int>(i);
				}
				return result;
			}

			// Các skin mà một mesh của scene dùng. mSkins[i]: số trong mResult->Skins của skin i của file, -1 khi không đọc.
			void AddSkins() {
				mSkins.assign(mDocument.Skins.size(), -1);
				std::vector<bool> isUsed(mDocument.Skins.size());
				for (const int source : mSources) {
					if (source < 0) continue;
					const GltfNode& node = mDocument.Nodes[static_cast<size_t>(source)];
					if (node.Mesh >= 0 && node.Skin >= 0) isUsed[static_cast<size_t>(node.Skin)] = true;
				}
				const std::vector<int> importedNodes = ImportedIndices();
				for (size_t i = 0; i < mDocument.Skins.size(); ++i) {
					if (!isUsed[i]) continue;
					const GltfSkin& source = mDocument.Skins[i];
					ImportedSkin skin;
					skin.Name = source.Name.empty() ? std::format("skins[{}]", i) : source.Name;
					if (source.Joints.size() > CoreEngine::MAX_SKIN_JOINTS) {
						Warn(
							std::format(
								"skin '{}' has {} joints (limit {}), so its meshes stay in their bind pose",
								skin.Name,
								source.Joints.size(),
								CoreEngine::MAX_SKIN_JOINTS
							)
						);
						continue;
					}
					for (const int joint : source.Joints)
						skin.Joints.push_back(importedNodes[static_cast<size_t>(joint)]);
					if (std::find(skin.Joints.begin(), skin.Joints.end(), -1) != skin.Joints.end()) {
						Warn(
							"skin '" + skin.Name
							+ "' has joints outside the scene, so its meshes stay in their bind pose"
						);
						continue;
					}
					if (!ReadInverseBindMatrices(source, skin)) {
						Warn(
							"skin '" + skin.Name
							+ "' has an inverse bind matrix whose fourth row isn't 0 0 0 1, so its meshes stay in their "
							  "bind pose"
						);
						continue;
					}
					mSkins[i] = static_cast<int>(mResult->Skins.size());
					mResult->Skins.push_back(std::move(skin));
				}
			}

			// False khi một ma trận không affine: hàng thứ tư của glTF phải là 0 0 0 1. Sai số làm tròn thì được sửa.
			bool ReadInverseBindMatrices(const GltfSkin& source, ImportedSkin& skin) const {
				if (source.InverseBindMatrices < 0) {
					skin.InverseBindMatrices.assign(skin.Joints.size(), glm::mat4(1.0f));
					return true;
				}
				skin.InverseBindMatrices = GltfAccessorReader(mDocument).ReadMatrices(source.InverseBindMatrices);
				if (skin.InverseBindMatrices.size() < skin.Joints.size()) {
					throw GltfError(
						std::format(
							"accessors[{}]: {} matrices for {} joints",
							source.InverseBindMatrices,
							skin.InverseBindMatrices.size(),
							skin.Joints.size()
						)
					);
				}
				skin.InverseBindMatrices.resize(skin.Joints.size());
				for (glm::mat4& matrix : skin.InverseBindMatrices) {
					for (int column = 0; column < 4; ++column) {
						if (glm::any(glm::isnan(matrix[column])) || glm::any(glm::isinf(matrix[column]))) {
							throw GltfError(
								std::format(
									"accessors[{}]: an inverse bind matrix is not finite", source.InverseBindMatrices
								)
							);
						}
						const float expected = column == 3 ? 1.0f : 0.0f;
						if (std::abs(matrix[column][3] - expected) > 1e-4f) return false;
						matrix[column][3] = expected;
					}
				}
				return true;
			}

			void AddFlattenedContent() {
				const auto skinCount = std::count_if(mSources.begin(), mSources.end(), [&](int source) {
					return source >= 0 && mDocument.Nodes[static_cast<size_t>(source)].Skin >= 0;
				});
				if (skinCount > 0)
					Warn(std::format("{} skin(s) are not read, because the nodes are merged into one", skinCount));
				ImportedNode flat;
				flat.Name = mResult->Nodes[0].Name;
				std::vector<bool> isHidden(mSources.size());
				size_t hiddenCount = 0;
				for (size_t i = 0; i < mSources.size(); ++i) {
					const ImportedNode& imported = mResult->Nodes[i];
					isHidden[i] =
						!imported.IsVisible || (imported.Parent >= 0 && isHidden[static_cast<size_t>(imported.Parent)]);
					if (mSources[i] < 0) continue;
					const GltfNode& node = mDocument.Nodes[static_cast<size_t>(mSources[i])];
					if (!isHidden[i]) AddContent(node, mWorldMatrices[i], flat, imported.Name);
					else if (node.Mesh >= 0 || node.Light >= 0) ++hiddenCount;
				}
				if (hiddenCount > 0) {
					Warn(
						std::format(
							"{} hidden node(s) are not read, because the nodes are merged into one", hiddenCount
						)
					);
				}
				const auto cameraCount = std::count_if(mSources.begin(), mSources.end(), [&](int source) {
					return source >= 0 && mDocument.Nodes[static_cast<size_t>(source)].Camera >= 0;
				});
				if (cameraCount > 0) {
					Warn(std::format("{} camera(s) are not read, because the nodes are merged into one", cameraCount));
				}
				mResult->Nodes.clear();
				mResult->Nodes.push_back(std::move(flat));
				mResult->Flattened = true;
			}

			void AddAnimations() {
				if (mDocument.Animations.empty()) return;
				if (mResult->Flattened) {
					Warn(
						std::format(
							"{} animation(s) are not read, because the nodes are merged into one",
							mDocument.Animations.size()
						)
					);
					return;
				}
				const std::vector<int> importedNodes = ImportedIndices();
				for (size_t i = 0; i < mDocument.Animations.size(); ++i) {
					const GltfAnimation& source = mDocument.Animations[i];
					const std::string name = source.Name.empty() ? std::format("animations[{}]", i) : source.Name;
					try {
						ImportedAnimation animation{
							name, ToWrap(source.Wrap), ReadChannels(source, name, importedNodes)
						};
						if (!animation.Channels.empty()) mResult->Animations.push_back(std::move(animation));
					} catch (const GltfError& error) { // chuyển động hỏng thì model vẫn xem được
						Warn("animation '" + name + "' is not read: " + error.what());
					}
				}
			}

			std::vector<ImportedAnimationChannel> ReadChannels(
				const GltfAnimation& source, const std::string& name, const std::vector<int>& importedNodes
			) {
				std::vector<ImportedAnimationChannel> result;
				std::set<std::pair<int, AnimatedProperty>> animated;
				for (const GltfAnimationChannel& channel : source.Channels) {
					AnimatedProperty property = AnimatedProperty::Position;
					switch (channel.Path) {
					case GltfAnimationPath::Translation: property = AnimatedProperty::Position; break;
					case GltfAnimationPath::Rotation:    property = AnimatedProperty::Rotation; break;
					case GltfAnimationPath::Scale:       property = AnimatedProperty::Scale; break;
					case GltfAnimationPath::Weights:
						Warn("animation '" + name + "' changes the weights of morph targets, which is not read");
						continue;
					case GltfAnimationPath::Other:
						Warn(
							"animation '" + name
							+ "' changes something other than the position, rotation or scale of a node, which is not read"
						);
						continue;
					}
					const int node = channel.Node >= 0 ? importedNodes[static_cast<size_t>(channel.Node)] : -1;
					if (node < 0) {
						Warn("animation '" + name + "' moves a node that is not in the scene, which is not read");
						continue;
					}
					if (!animated.emplace(node, property).second)
						throw GltfError("it changes the same property of a node twice");
					ImportedAnimationChannel& imported = result.emplace_back(
						GltfAnimationReader::Read(
							mDocument, source.Samplers[static_cast<size_t>(channel.Sampler)], property
						)
					);
					imported.Node = node;
				}
				return result;
			}

			void AddContent(const GltfNode& node, const glm::mat4& transform, ImportedNode& target) { AddContent(node, transform, target, std::string(target.Name)); }

			void AddContent(const GltfNode& node, const glm::mat4& transform, ImportedNode& target, const std::string& nodeName) {
				if (node.Mesh >= 0) AddMeshes(node, transform, target);
				if (node.Light < 0) return;
				const GltfLight& source = mDocument.Lights[static_cast<size_t>(node.Light)];
				ImportedLight& light = target.Lights.emplace_back();
				light.Name = nodeName;
				switch (source.Type) {
				case GltfLightType::Directional: light.Type = LightType::Directional; break;
				case GltfLightType::Point:       light.Type = LightType::Point; break;
				case GltfLightType::Spot:        light.Type = LightType::Spot; break;
				}
				light.Position = glm::vec3(transform[3]);
				const glm::vec3 direction = -glm::vec3(transform[2]); // đèn của glTF chiếu theo -Z của node
				const float length = glm::length(direction);
				if (length > 0.0f && std::isfinite(length)) light.Direction = direction / length;
				light.Color = source.Color;
				light.Intensity = source.Intensity;
				light.Range = std::max(source.Range.value_or(0.0f), 0.0f);
				light.InnerConeAngle = source.InnerConeAngle;
				light.OuterConeAngle = source.OuterConeAngle;
				light.CastShadows = node.CastLightShadows.value_or(false);
			}

			void AddCamera(const GltfNode& node, ImportedNode& target) {
				if (node.Camera < 0) return;
				const GltfCamera& source = mDocument.Cameras[static_cast<size_t>(node.Camera)];
				ImportedCamera camera;
				if (source.Type == GltfCameraType::Perspective) {
					camera.Type = CameraType::Perspective;
					camera.FovY = source.YFov;
					camera.AspectRatio = source.AspectRatio.value_or(0.0f);
				} else {
					camera.Type = CameraType::Orthographic;
					camera.Height = 2.0f * source.YMag;
					camera.AspectRatio = source.XMag / source.YMag; // YMag bằng 0 thì IsValid từ chối
				}
				camera.NearClip = source.ZNear;
				camera.FarClip = source.ZFar.value_or(0.0f);
				camera.HasFixedAspectRatio = source.HasFixedAspectRatio;
				camera.Exposure = source.Exposure;
				const bool isEmpty = (source.ZFar && *source.ZFar <= source.ZNear)
					|| (source.AspectRatio && *source.AspectRatio == 0.0f);
				if (camera.IsValid() && !isEmpty) target.Camera = camera;
				else Warn("the camera of node '" + target.Name + "' has a view that can't be drawn and is not read");
			}

			void AddMeshes(const GltfNode& node, const glm::mat4& transform, ImportedNode& target) {
				const GltfMesh& mesh = mDocument.Meshes[static_cast<size_t>(node.Mesh)];
				const std::string meshName = mesh.Name.empty() ? std::format("meshes[{}]", node.Mesh) : mesh.Name;
				for (size_t i = 0; i < mesh.Primitives.size(); ++i) {
					const GltfPrimitive& primitive = mesh.Primitives[i];
					if (primitive.HasMorphTargets) Warn("mesh '" + meshName + "' has morph targets, which are not read");
					if (primitive.Mode < GltfPrimitiveMode::Triangles) {
						Warn("mesh '" + meshName + "' has points or lines, which are not drawn");
						continue;
					}
					ImportedMesh result;
					const int skin = node.Skin >= 0 && !mSkins.empty() ? mSkins[static_cast<size_t>(node.Skin)] : -1;
					const size_t jointCount = skin >= 0 ? mResult->Skins[static_cast<size_t>(skin)].Joints.size() : 0;
					GltfSkinIssues issues;
					result.Data = GltfMeshReader::Read(mDocument, primitive, transform, jointCount, &issues);
					if (issues.ExtraInfluences)
						Warn("a skin uses a second set of joints (JOINTS_1), only 4 joints per vertex are read");
					if (issues.ZeroWeights)
						Warn("some vertices have no skin weight, they follow the first joint of their skin");
					if (issues.BadWeights) Warn("some skin weights are negative or not numbers, they are taken as 0");
					if (result.Data.HasJoints()) result.Skin = skin;
					else if (skin >= 0 && !result.Data.IsEmpty())
						Warn("mesh '" + meshName + "' has a skin but no JOINTS_0, it stays in its bind pose");
					if (result.Data.IsEmpty()) {
						Warn("mesh '" + meshName + "' has a part without triangles, which is skipped");
						continue;
					}
					result.Name = mesh.Primitives.size() > 1 ? std::format("{}-{}", meshName, i) : meshName;
					result.HasVertexColors = !result.Data.Colors.empty();
					result.CastShadows = node.CastMeshShadows.value_or(true);
					result.Material = GetMaterial(primitive.Material);
					target.Meshes.push_back(std::move(result));
				}
			}

			const ImportedMaterial& GetMaterial(int index) {
				std::optional<ImportedMaterial>& material = index >= 0 ? mMaterials[static_cast<size_t>(index)] : mDefaultMaterial;
				if (!material) material = ReadMaterial(index >= 0 ? mDocument.Materials[static_cast<size_t>(index)] : GltfMaterial(), index);
				return *material;
			}

			ImportedMaterial ReadMaterial(const GltfMaterial& source, int index) {
				const std::string name = source.Name.empty() ? std::format("materials[{}]", index) : source.Name;
				ImportedMaterial result;
				result.BaseColor = source.BaseColorFactor;
				switch (source.Alpha) {
				case GltfAlphaMode::Opaque: result.Alpha = AlphaMode::Opaque; break;
				case GltfAlphaMode::Mask:   result.Alpha = AlphaMode::Mask; break;
				case GltfAlphaMode::Blend:  result.Alpha = AlphaMode::Blend; break;
				}
				result.AlphaCutoff = source.AlphaCutoff;
				result.Sides = source.DoubleSided ? FaceSides::Double : FaceSides::Single;
				result.NormalTexture = LoadTexture(source.NormalTexture, name, TextureColorSpace::Linear);
				result.NormalScale = source.NormalTexture.Scale;
				// Khối extras là dấu của vật liệu Phong do engine xuất. Vật liệu chỉ có specular-glossiness được vẽ gần đúng bằng Phong.
				const bool hasOnlyGloss = source.SpecularGlossiness && !source.HasMetallicRoughness && !source.IsUnlit;
				const bool isPhong = source.Phong || hasOnlyGloss;
				if (isPhong) ReadPhong(source, name, result);
				else ReadMetallicRoughness(source, name, result);
				return result;
			}

			void ReadMetallicRoughness(const GltfMaterial& source, const std::string& name, ImportedMaterial& result) {
				ImportedPbr& pbr = result.Shading.emplace<ImportedPbr>();
				pbr.Metallic = source.MetallicFactor;
				pbr.Roughness = source.RoughnessFactor;
				pbr.Emissive = source.EmissiveFactor;
				pbr.EmissiveStrength = source.EmissiveStrength;
				pbr.OcclusionStrength = source.OcclusionTexture.Scale;
				pbr.IsUnlit = source.IsUnlit;
				result.BaseColorTexture = LoadTexture(source.BaseColorTexture, name, TextureColorSpace::Srgb);
				pbr.MetallicRoughnessTexture =
					LoadTexture(source.MetallicRoughnessTexture, name, TextureColorSpace::Linear);
				pbr.OcclusionTexture = LoadTexture(source.OcclusionTexture, name, TextureColorSpace::Linear);
				pbr.EmissiveTexture = LoadTexture(source.EmissiveTexture, name, TextureColorSpace::Srgb);
			}

			// Shader Phong tính trên màu đã mã hóa, nên mọi texture của nó giữ nguyên số trong ảnh (Linear).
			void ReadPhong(const GltfMaterial& source, const std::string& name, ImportedMaterial& result) {
				ImportedPhong& phong = result.Shading.emplace<ImportedPhong>();
				const auto load = [&](const GltfTextureInfo& info) {
					return LoadTexture(info, name, TextureColorSpace::Linear);
				};
				result.BaseColorTexture = load(source.BaseColorTexture);
				if (source.SpecularGlossiness) {
					const GltfSpecularGlossiness& gloss = *source.SpecularGlossiness;
					if (!source.HasMetallicRoughness) result.BaseColor = gloss.DiffuseFactor;
					if (!result.BaseColorTexture) result.BaseColorTexture = load(gloss.DiffuseTexture);
					phong.SpecularTexture = load(gloss.SpecularGlossinessTexture);
				}
				if (!source.Phong) {
					// Emissive chuẩn của glTF là tuyến tính, của Phong đã mã hóa gamma.
					const glm::vec3 linear = glm::max(source.EmissiveFactor * source.EmissiveStrength, 0.0f);
					phong.Emissive = glm::pow(linear, glm::vec3(1.0f / 2.2f));
					phong.EmissiveTexture = load(source.EmissiveTexture);
					return;
				}
				phong.Ambient = source.Phong->Ambient;
				phong.Specular = source.Phong->Specular;
				phong.Shininess = source.Phong->Shininess;
				if (source.Phong->SpecularTexture.Index >= 0)
					phong.SpecularTexture = load(source.Phong->SpecularTexture);
				phong.Emissive = source.Phong->Emissive;
				phong.EmissiveTexture = load(source.Phong->EmissiveTexture);
			}

			// nullptr khi vật liệu không có texture này hoặc không nạp được ảnh.
			CoreEngine::ITexture* LoadTexture(
				const GltfTextureInfo& info, const std::string& materialName, TextureColorSpace colorSpace
			) {
				if (info.Index < 0 || !mResourceManager) return nullptr;
				const int coordinateSet = info.Transform && info.Transform->TexCoord ? *info.Transform->TexCoord : info.TexCoord;
				if (coordinateSet != 0) Warn(std::format("material '{}' has a texture on TEXCOORD_{}, drawn with TEXCOORD_0", materialName, coordinateSet));
				if (info.Transform && (info.Transform->Offset != glm::vec2(0.0f) || info.Transform->Rotation != 0.0f || info.Transform->Scale != glm::vec2(1.0f))) {
					Warn("material '" + materialName + "' has a texture moved by KHR_texture_transform, which is ignored");
				}

				const GltfTexture& texture = mDocument.Textures[static_cast<size_t>(info.Index)];
				if (texture.Source < 0) {
					Warn(std::format("material '{}': textures[{}] has no PNG or JPEG image", materialName, info.Index));
					return nullptr;
				}
				const TextureConfiguration sampler = texture.Sampler >= 0 ? ToTextureConfiguration(mDocument.Samplers[static_cast<size_t>(texture.Sampler)]) : TextureConfiguration();
				// Một ảnh có thể vừa là màu vừa là số đo: mỗi không gian màu là một texture riêng.
				auto [entry, isNew] = mTextures.try_emplace({ texture.Source, sampler, colorSpace });
				if (isNew) {
					try {
						entry->second = CreateTexture(texture.Source, sampler, colorSpace);
					}
					catch (const GltfError& error) {
						Warn(std::format("material '{}': {}", materialName, error.what()));
					}
					if (entry->second.Texture) Record(entry->second);
				}
				return entry->second.Texture;
			}

			// Ném GltfError khi không có ảnh.
			ImportedTexture CreateTexture(
				int imageIndex, const TextureConfiguration& sampler, TextureColorSpace colorSpace
			) {
				const GltfImage& image = mDocument.Images[static_cast<size_t>(imageIndex)];
				ImportedTexture result;
				result.Sampler = sampler;
				if (image.BufferView >= 0 || GltfUri::IsDataUri(image.Uri)) {
					result.Source = std::format("embedded image {}", imageIndex);
					result.EmbeddedBytes = GetEmbeddedBytes(imageIndex);
					const std::vector<unsigned char>& bytes = *result.EmbeddedBytes;
					if (!bytes.empty() && bytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
						result.Texture = mResourceManager->CreateTextureFromMemory(
							bytes.data(), static_cast<unsigned int>(bytes.size()), colorSpace, sampler
						);
					}
				} else {
					result.Source = FindImageFile(image.Uri);
					std::error_code error;
					if (!std::filesystem::is_regular_file(PathFromUtf8(result.Source), error))
						throw GltfError("the image '" + result.Source + "' does not exist");
					result.Texture = mResourceManager->CreateTexture(result.Source, colorSpace, sampler);
				}
				if (!result.Texture) throw GltfError("the image '" + result.Source + "' can't be read");
				return result;
			}

			std::shared_ptr<const std::vector<unsigned char>> GetEmbeddedBytes(int imageIndex) {
				auto& bytes = mEmbeddedImages[imageIndex];
				if (bytes) return bytes;
				const GltfImage& image = mDocument.Images[static_cast<size_t>(imageIndex)];
				if (image.BufferView >= 0) {
					const auto view = GltfAccessorReader(mDocument).ReadBytes(image.BufferView);
					bytes = std::make_shared<const std::vector<unsigned char>>(view.begin(), view.end());
				}
				else {
					bytes = std::make_shared<const std::vector<unsigned char>>(GltfUri::DecodeData(image.Uri));
				}
				return bytes;
			}

			// URI bị từ chối (đường dẫn mạng, tuyệt đối, http) không được mở: chỉ tìm tên file của nó cạnh model.
			std::string FindImageFile(const std::string& uri) const {
				if (uri.empty()) throw GltfError("an image has neither a uri nor a bufferView");
				auto path = GltfUri::ToRelativePath(uri);
				if (!path) path = GltfUri::ToRelativePath(std::string_view(uri).substr(uri.find_last_of("/\\:") + 1));
				if (!path) throw GltfError("the image '" + uri + "' is not a relative path");
				return TexturePathResolver::Resolve(mDirectory, PathToUtf8(*path));
			}

			void Record(const ImportedTexture& texture) {
				for (const ImportedTexture& known : mResult->Textures) if (known.Texture == texture.Texture) return;
				mResult->Textures.push_back(texture);
			}

			const GltfDocument& mDocument;
			const std::filesystem::path& mDirectory;
			CoreEngine::BaseResourceManager* mResourceManager;
			std::unique_ptr<ImportedScene> mResult = std::make_unique<ImportedScene>();
			std::vector<int> mSources;
			std::vector<int> mSkins; // rỗng khi gộp node hoặc chưa đọc skin
			std::vector<glm::mat4> mWorldMatrices; // cùng thứ tự với Nodes
			// Những gì đã đọc, để vật liệu và ảnh dùng chung chỉ được tạo một lần. Ảnh nạp lỗi cũng được nhớ (Texture là nullptr).
			std::vector<std::optional<ImportedMaterial>> mMaterials;
			std::optional<ImportedMaterial> mDefaultMaterial;
			std::map<std::tuple<int, TextureConfiguration, TextureColorSpace>, ImportedTexture> mTextures;
			std::map<int, std::shared_ptr<const std::vector<unsigned char>>> mEmbeddedImages;
		};
	}

	std::unique_ptr<ImportedScene> GltfSceneImporter::ImportScene(const char* file, size_t maxEntities) {
		if (!file || !*file) return nullptr;
		try {
			const std::filesystem::path path = PathFromUtf8(file);
			GltfDocument document = GltfReader::ReadFile(path);
			if (mChooseScene && document.Scenes.size() > 1) {
				std::vector<std::string> names;
				names.reserve(document.Scenes.size());
				for (const GltfScene& scene : document.Scenes) {
					names.push_back(scene.Name.empty() ? std::format("Scene {}", names.size()) : scene.Name);
				}
				const std::optional<size_t> chosen = mChooseScene(names, static_cast<size_t>(document.Scene));
				if (!chosen) {
					IP_ENGINE_DEBUG("GltfSceneImporter::ImportScene: No scene of '{}' was chosen", file);
					return nullptr;
				}
				if (*chosen >= names.size()) throw GltfError(std::format("it has no scene {}", *chosen));
				document.Scene = static_cast<int>(*chosen);
			}
			auto result = ImportDocument(document, path.parent_path(), maxEntities);
			for (const std::string& warning : result->Warnings) IP_ENGINE_WARN("GltfSceneImporter::ImportScene: '{}': {}", file, warning);
			IP_ENGINE_DEBUG("GltfSceneImporter::ImportScene: Read {} nodes, {} meshes from '{}'", result->Nodes.size(), result->CountMeshes(), file);
			return result;
		}
		// GltfError: file sai. Ngoại lệ khác: hết bộ nhớ, hoặc hệ thống file từ chối đường dẫn.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("GltfSceneImporter::ImportScene: Failed to load model '{}': {}", file, error.what());
			return nullptr;
		}
	}

	std::unique_ptr<ImportedScene> GltfSceneImporter::ImportDocument(const GltfDocument& document, const std::filesystem::path& directory, size_t maxEntities) {
		return SceneBuilder(document, directory, mResourceManager).Build(maxEntities);
	}
}
