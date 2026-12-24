#include <Logger/Logger.hpp>
#include <Model/Formats/Gltf/GltfDocument.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfImageFile.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfUri.hpp>
#include <Model/Formats/Gltf/GltfWriter.hpp>
#include <Model/Utf8Path.hpp>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <span>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace Model {
	namespace {
		int ToGltf(CoreEngine::WrapMethod method) {
			switch (method) {
			case CoreEngine::WrapMethod::MirroedRepeat: return 33648;
			case CoreEngine::WrapMethod::ClampToEdge:
			case CoreEngine::WrapMethod::ClampToBorder: return 33071; // glTF không có viền màu
			default:                                    return 10497;
			}
		}

		int ToGltf(CoreEngine::MinFilterMethod method) {
			switch (method) {
			case CoreEngine::MinFilterMethod::BiLinear:             return 9729;
			case CoreEngine::MinFilterMethod::Nearest:              return 9728;
			case CoreEngine::MinFilterMethod::BiLinearMimapNearest: return 9985;
			case CoreEngine::MinFilterMethod::NearestMimapBiLinear: return 9986;
			case CoreEngine::MinFilterMethod::NearestMimapNearest:  return 9984;
			default:                                                return 9987;
			}
		}

		GltfSampler ToGltf(const CoreEngine::TextureConfiguration& sampler) {
			return { sampler.MagFilter == CoreEngine::MagFilterMethod::Nearest ? 9728 : 9729, ToGltf(sampler.MinFilter), ToGltf(sampler.WrapSMethod), ToGltf(sampler.WrapTMethod) };
		}

		// Chỉ số của value trong values, thêm vào cuối khi chưa có.
		template <typename T>
		int FindOrAdd(std::vector<T>& values, const T& value) {
			// Không dùng std::find: bản của MSVC không biên dịch được bằng clang (clang-tidy) khi T dài 16 byte như GltfSampler.
			const auto found = std::find_if(values.begin(), values.end(), [&](const T& known) { return known == value; });
			const int index = static_cast<int>(found - values.begin());
			if (found == values.end()) values.push_back(value);
			return index;
		}

		// Hai tên file có thể là một trên Windows khi chuỗi này giống nhau. Hệ thống file so chữ hoa và thường của cả chữ ngoài
		// ASCII, nên mọi cụm chữ đó coi như giống nhau: tệ nhất là một tên được thêm số không cần thiết.
		std::string FoldFileName(const std::string& name) {
			std::string folded;
			for (const char character : name) {
				if (static_cast<unsigned char>(character) >= 0x80) {
					if (folded.empty() || folded.back() != '?') folded += '?';
				}
				else {
					folded += character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
				}
			}
			return folded;
		}

		// Đổi một ImportedScene thành GltfDocument cùng các ảnh của nó. Ném GltfError khi cảnh có thứ không ghi được.
		class DocumentBuilder {
		public:
			// textureFolder: thư mục ảnh, nằm cạnh file .gltf; rỗng thì ảnh được nhúng vào buffer.
			DocumentBuilder(const ImportedScene& scene, const std::filesystem::path& textureFolder) : mScene(scene), mTextureFolder(PathToUtf8(textureFolder.filename())) {
				if (textureFolder.empty()) return;
				for (const ImportedTexture& texture : scene.Textures) {
					if (texture.EmbeddedBytes) continue;
					const std::filesystem::path source = PathFromUtf8(texture.Source);
					std::error_code error;
					if (std::filesystem::equivalent(source.parent_path(), textureFolder, error)) mSourcesInFolder.emplace_back(FoldFileName(PathToUtf8(source.filename())), texture.Source);
				}
			}

			GltfDocument Build() {
				if (mScene.Nodes.empty()) throw GltfError("the scene has no nodes");
				mDocument.Buffers.resize(1);
				mDocument.Scene = 0;
				mDocument.Scenes.resize(1);
				mDocument.Nodes.resize(mScene.Nodes.size()); // node i của file là node i của cảnh; node thêm cho đèn đứng sau
				for (size_t i = 0; i < mScene.Nodes.size(); ++i) AddNode(mScene.Nodes[i], static_cast<int>(i));
				for (const ImportedAnimation& animation : mScene.Animations) AddAnimation(animation);

				GltfBuffer& buffer = mDocument.Buffers[0];
				buffer.ByteLength = buffer.Data.size();
				if (buffer.Data.empty()) mDocument.Buffers.clear();
				return std::move(mDocument);
			}

			const std::vector<GltfImageFile>& GetImages() const { return mImages; }

		private:
			[[noreturn]] void Fail(const std::string& reason) const { throw GltfError("node '" + mNodeName + "' " + reason); }

			void CheckFinite(std::span<const float> values, const char* what) const {
				for (const float value : values) {
					if (!std::isfinite(value)) Fail(std::string("has ") + what + " that is not a finite number");
				}
			}
			template <typename TVector>
			void CheckFinite(const TVector& vector, const char* what) const {
				CheckFinite(std::span<const float>(glm::value_ptr(vector), static_cast<size_t>(TVector::length())), what);
			}
			void CheckFinite(float value, const char* what) const { CheckFinite(std::span<const float>(&value, 1), what); }

			void AddNode(const ImportedNode& source, int index) {
				mNodeName = source.Name;
				if (source.Parent >= index) Fail("comes before its parent");
				GltfNode node;
				node.Name = source.Name;
				CheckFinite(source.Position, "a position");
				CheckFinite(source.Rotation, "a rotation");
				CheckFinite(source.Scale, "a scale");
				const float length = glm::length(source.Rotation);
				if (!(length > 0.0f) || !std::isfinite(length)) Fail("has a rotation of length zero");
				node.Translation = source.Position;
				node.Rotation = source.Rotation / length;
				node.Scale = source.Scale;
				node.IsVisible = source.IsVisible;
				AddMeshes(source, node);
				AddLights(source, node);
				AddCamera(source, node);

				// Cha đứng trước con nên node của cha đã có, kể cả các node đèn trong Children của nó.
				std::vector<int>& siblings = source.Parent >= 0 ? mDocument.Nodes[static_cast<size_t>(source.Parent)].Children : mDocument.Scenes[0].Nodes;
				siblings.push_back(index);
				mDocument.Nodes[static_cast<size_t>(index)] = std::move(node);
			}

			void AddMeshes(const ImportedNode& source, GltfNode& node) {
				GltfMesh result;
				bool castShadows = false;
				int skin = -1;
				for (const ImportedMesh& mesh : source.Meshes) {
					if (mesh.Data.GetIndexCount() < 3) continue; // không có tam giác nào: glTF không cho mảng rỗng
					// Skin của glTF thuộc node: mọi mesh của một node phải đi theo cùng một skin.
					if (!result.Primitives.empty() && mesh.Skin != skin) Fail("has meshes of different skins");
					skin = mesh.Skin;
					result.Primitives.push_back(ToPrimitive(mesh));
					result.Name = mesh.Name;
					castShadows = castShadows || mesh.CastShadows;
				}
				if (result.Primitives.empty()) return;
				if (result.Primitives.size() > 1) result.Name = source.Name;
				if (!castShadows) node.CastMeshShadows = false;
				// Mesh giống nhau nhưng khác tên vẫn ghi riêng để không mất tên; dữ liệu đỉnh của chúng thì đã dùng chung.
				node.Mesh = FindOrAdd(mDocument.Meshes, result);
				if (skin >= 0) node.Skin = AddSkin(skin);
			}

			int AddSkin(int index) {
				const ImportedSkin& source = mScene.Skins[static_cast<size_t>(index)];
				const bool areNodes = std::ranges::all_of(source.Joints, [&](int joint) {
					return joint >= 0 && static_cast<size_t>(joint) < mScene.Nodes.size();
				});
				if (!areNodes) Fail("has a skin with a joint that is no node");
				for (const glm::mat4& matrix : source.InverseBindMatrices) {
					CheckFinite(std::span<const float>(glm::value_ptr(matrix), 16), "an inverse bind matrix");
				}
				GltfSkin result;
				result.Name = source.Name;
				result.Joints = source.Joints;
				result.InverseBindMatrices = AddAccessor(
					"inverseBindMatrices",
					std::as_bytes(std::span(source.InverseBindMatrices)),
					source.InverseBindMatrices.size(),
					GltfAccessorType::Mat4,
					GltfComponentType::Float,
					0
				);
				return FindOrAdd(mDocument.Skins, result);
			}

			void AddJoints(const ImportedMesh& mesh, GltfPrimitive& primitive) {
				const CoreEngine::MeshData& data = mesh.Data;
				if (static_cast<size_t>(mesh.Skin) >= mScene.Skins.size()) Fail("has a skin that does not exist");
				const ImportedSkin& skin = mScene.Skins[static_cast<size_t>(mesh.Skin)];
				const size_t jointCount = skin.Joints.size();
				// JOINTS_0 được ghi bằng byte.
				const bool isWritable = data.HasJoints() && jointCount > 0 && jointCount <= 256
					&& skin.InverseBindMatrices.size() == jointCount;
				if (!isWritable) Fail("has a skin that does not fit its mesh");

				std::vector<std::array<uint8_t, 4>> joints(data.JointIndices.size());
				for (size_t i = 0; i < joints.size(); ++i) {
					CheckFinite(data.JointWeights[i], "a skin weight");
					for (int k = 0; k < 4; ++k) {
						const float joint = data.JointIndices[i][k];
						if (!(joint >= 0.0f && joint < static_cast<float>(jointCount)))
							Fail("has a vertex that follows a joint its skin does not have");
						joints[i][static_cast<size_t>(k)] = static_cast<uint8_t>(joint);
					}
				}
				primitive.Attributes["JOINTS_0"] = AddAccessor(
					"JOINTS_0",
					std::as_bytes(std::span(joints)),
					joints.size(),
					GltfAccessorType::Vec4,
					GltfComponentType::UnsignedByte,
					34962
				);
				AddAttribute(primitive, "WEIGHTS_0", data.JointWeights, GltfAccessorType::Vec4);
			}

			GltfPrimitive ToPrimitive(const ImportedMesh& mesh) {
				const CoreEngine::MeshData& data = mesh.Data;
				if (!data.IsValid()) Fail("has a mesh whose vertex data doesn't fit together");
				const size_t vertexCount = data.Positions.size();
				GltfPrimitive primitive;

				glm::vec3 min(data.Positions[0]), max(data.Positions[0]);
				for (const glm::vec3& position : data.Positions) {
					CheckFinite(position, "a vertex position");
					min = glm::min(min, position);
					max = glm::max(max, position);
				}
				AddAttribute(primitive, "POSITION", data.Positions, GltfAccessorType::Vec3);
				// Accessor này có thể đã có từ mesh khác; khi đó min và max của nó cũng là các số này.
				GltfAccessor& positions = mDocument.Accessors[static_cast<size_t>(primitive.Attributes["POSITION"])];
				positions.Min = { min.x, min.y, min.z };
				positions.Max = { max.x, max.y, max.z };

				if (!data.Normals.empty()) {
					std::vector<glm::vec3> normals(data.Normals);
					for (glm::vec3& normal : normals) {
						CheckFinite(normal, "a vertex normal");
						const float length = glm::length(normal);
						normal = length > 0.0f && std::isfinite(length) ? normal / length : glm::vec3(0.0f, 0.0f, 1.0f);
					}
					AddAttribute(primitive, "NORMAL", normals, GltfAccessorType::Vec3);
					AddTangents(data.Tangents, primitive);
				}
				if (!data.TextureCoordinates.empty()) {
					std::vector<glm::vec2> coordinates(data.TextureCoordinates);
					for (glm::vec2& coordinate : coordinates) {
						CheckFinite(coordinate, "a texture coordinate");
						coordinate.y = 1.0f - coordinate.y; // như GltfMeshReader: gốc ảnh của glTF ở trên-trái
					}
					AddAttribute(primitive, "TEXCOORD_0", coordinates, GltfAccessorType::Vec2);
				}
				// Màu đỉnh không được dùng thì không ghi: chương trình đọc glTF luôn nhân nó vào màu vật liệu.
				if (mesh.HasVertexColors && !data.Colors.empty()) {
					std::vector<glm::vec4> colors;
					colors.reserve(vertexCount);
					for (const CoreEngine::ColorRGBA& color : data.Colors) {
						const glm::vec4 value(color.Red, color.Green, color.Blue, color.Alpha);
						CheckFinite(value, "a vertex color");
						colors.push_back(glm::clamp(value, 0.0f, 1.0f));
					}
					AddAttribute(primitive, "COLOR_0", colors, GltfAccessorType::Vec4);
				}

				if (mesh.Skin >= 0) AddJoints(mesh, primitive);

				CoreEngine::MeshData indexed;
				const std::vector<unsigned int>* indices = &data.Indices;
				if (indices->empty()) {
					indexed.Positions.resize(vertexCount);
					indexed.FillDefaultIndices();
					indices = &indexed.Indices;
				}
				primitive.Indices = AddIndices(std::span(*indices).first(indices->size() / 3 * 3), vertexCount);
				primitive.Material = FindOrAdd(mDocument.Materials, ToMaterial(mesh.Material));
				return primitive;
			}

			// Một tangent hỏng thì bỏ hết: khi mở lại, importer tính lại cho cả mesh.
			void AddTangents(const std::vector<glm::vec4>& source, GltfPrimitive& primitive) {
				std::vector<glm::vec4> tangents;
				tangents.reserve(source.size());
				for (const glm::vec4& tangent : source) {
					const float length = glm::length(glm::vec3(tangent));
					if (!(length > 0.0f) || !std::isfinite(length)) return;
					tangents.emplace_back(glm::vec3(tangent) / length, tangent.w < 0.0f ? -1.0f : 1.0f);
				}
				if (!tangents.empty()) AddAttribute(primitive, "TANGENT", tangents, GltfAccessorType::Vec4);
			}

			template <typename TVector>
			void AddAttribute(
				GltfPrimitive& primitive,
				const std::string& name,
				const std::vector<TVector>& values,
				GltfAccessorType type
			) {
				static_assert(sizeof(TVector) == TVector::length() * sizeof(float));
				primitive.Attributes[name] = AddAccessor(
					name, std::as_bytes(std::span(values)), values.size(), type, GltfComponentType::Float, 34962
				);
			}

			int AddIndices(std::span<const unsigned int> indices, size_t vertexCount) {
				// Chỉ số lớn nhất của mỗi kiểu (65535) bị cấm: GPU coi nó là "bắt đầu dải mới".
				const auto add = [&](std::span<const std::byte> bytes, GltfComponentType type) {
					return AddAccessor("indices", bytes, indices.size(), GltfAccessorType::Scalar, type, 34963);
				};
				if (vertexCount > 65535) return add(std::as_bytes(indices), GltfComponentType::UnsignedInt);
				const std::vector<uint16_t> small(indices.begin(), indices.end());
				return add(std::as_bytes(std::span(small)), GltfComponentType::UnsignedShort);
			}

			// Trả về accessor đã ghi nếu nó cùng vai trò, cùng kiểu và giống từng byte.
			// role: tên thuộc tính của đỉnh, "indices", hoặc "times" và "values" của animation.
			int AddAccessor(
				const std::string& role,
				std::span<const std::byte> bytes,
				size_t count,
				GltfAccessorType type,
				GltfComponentType componentType,
				int target
			) {
				const std::string_view content(reinterpret_cast<const char*>(bytes.data()), bytes.size());
				const size_t hash = std::hash<std::string_view>()(content);
				const auto [first, last] = mWrittenAccessors.equal_range(hash);
				for (auto written = first; written != last; ++written) {
					const auto& [knownRole, index] = written->second;
					const GltfAccessor& known = mDocument.Accessors[static_cast<size_t>(index)];
					if (knownRole == role && known.Count == count && known.Type == type
						&& known.ComponentType == componentType && GetContent(known) == content) {
						return index;
					}
				}
				GltfAccessor accessor;
				accessor.BufferView = AddBufferView(bytes, target);
				accessor.Count = count;
				accessor.Type = type;
				accessor.ComponentType = componentType;
				mDocument.Accessors.push_back(std::move(accessor));
				const int index = static_cast<int>(mDocument.Accessors.size()) - 1;
				mWrittenAccessors.emplace(hash, std::pair(role, index));
				return index;
			}

			// Các byte của một accessor do AddAccessor ghi (nó chiếm trọn bufferView). Hết dùng được khi buffer được ghi tiếp.
			std::string_view GetContent(const GltfAccessor& accessor) const {
				const GltfBufferView& view = mDocument.BufferViews[static_cast<size_t>(accessor.BufferView)];
				return { reinterpret_cast<const char*>(mDocument.Buffers[0].Data.data()) + view.ByteOffset,
					static_cast<size_t>(view.ByteLength) };
			}

			int AddBufferView(std::span<const std::byte> bytes, int target) {
				std::vector<unsigned char>& data = mDocument.Buffers[0].Data;
				data.resize((data.size() + 3) / 4 * 4);
				const size_t offset = data.size();
				data.resize(offset + bytes.size());
				std::memcpy(data.data() + offset, bytes.data(), bytes.size());
				mDocument.BufferViews.push_back({ 0, offset, bytes.size(), 0, target });
				return static_cast<int>(mDocument.BufferViews.size()) - 1;
			}

			GltfMaterial ToMaterial(const ImportedMaterial& source) {
				CheckFinite(source.BaseColor, "a material color");
				CheckFinite(source.NormalScale, "a normal map scale");
				CheckFinite(source.AlphaCutoff, "an alpha cutoff");
				GltfMaterial result;
				result.HasMetallicRoughness = true;
				result.BaseColorFactor = glm::clamp(source.BaseColor, 0.0f, 1.0f);
				result.BaseColorTexture = GetTexture(source.BaseColorTexture);
				result.NormalTexture = GetTexture(source.NormalTexture);
				if (source.NormalTexture) result.NormalTexture.Scale = source.NormalScale;
				switch (source.Alpha) {
				case AlphaMode::Opaque: break;
				case AlphaMode::Mask:
					result.Alpha = GltfAlphaMode::Mask;
					result.AlphaCutoff = std::max(source.AlphaCutoff, 0.0f);
					break;
				case AlphaMode::Blend: result.Alpha = GltfAlphaMode::Blend; break;
				}
				result.DoubleSided = source.Sides != FaceSides::Single;
				if (const auto* phong = std::get_if<ImportedPhong>(&source.Shading)) AddPhong(*phong, result);
				else AddMetallicRoughness(std::get<ImportedPbr>(source.Shading), result);
				return result;
			}

			void AddMetallicRoughness(const ImportedPbr& source, GltfMaterial& result) {
				CheckFinite(source.Metallic, "a metallic factor");
				CheckFinite(source.Roughness, "a roughness factor");
				CheckFinite(source.Emissive, "an emissive color");
				CheckFinite(source.OcclusionStrength, "an occlusion strength");
				result.MetallicFactor = std::clamp(source.Metallic, 0.0f, 1.0f);
				result.RoughnessFactor = std::clamp(source.Roughness, 0.0f, 1.0f);
				result.MetallicRoughnessTexture = GetTexture(source.MetallicRoughnessTexture);
				result.OcclusionTexture = GetTexture(source.OcclusionTexture);
				if (source.OcclusionTexture)
					result.OcclusionTexture.Scale = std::clamp(source.OcclusionStrength, 0.0f, 1.0f);
				result.EmissiveTexture = GetTexture(source.EmissiveTexture);
				SetEmissive(source.Emissive, source.EmissiveStrength, result);
				result.IsUnlit = source.IsUnlit;
			}

			// color: tuyến tính. emissiveFactor không được quá 1: phần hơn chuyển sang KHR_materials_emissive_strength.
			void SetEmissive(const glm::vec3& color, float strength, GltfMaterial& result) {
				const glm::vec3 emissive = glm::max(color, 0.0f);
				const float excess = std::max({ emissive.r, emissive.g, emissive.b, 1.0f });
				result.EmissiveFactor = emissive / excess;
				result.EmissiveStrength = std::max(strength, 0.0f) * excess;
				CheckFinite(result.EmissiveStrength, "an emissive strength");
			}

			void AddPhong(const ImportedPhong& source, GltfMaterial& result) {
				CheckFinite(source.Ambient, "a material color");
				CheckFinite(source.Specular, "a material color");
				CheckFinite(source.Shininess, "a shininess");
				CheckFinite(source.Emissive, "an emissive color");
				result.MetallicFactor = 0.0f;
				// Blinn-Phong có số mũ n sáng gần giống GGX có alpha^2 = 2 / (n + 2), và alpha = roughness^2.
				result.RoughnessFactor = std::pow(2.0f / (std::max(source.Shininess, 0.0f) + 2.0f), 0.25f);
				// Luôn ghi, cả khi toàn giá trị mặc định: đây là dấu để importer mở lại thành Phong chứ không phải PBR.
				result.Phong = GltfPhongExtras{ source.Ambient,
					source.Specular,
					source.Shininess,
					GetTexture(source.SpecularTexture),
					source.Emissive,
					GetTexture(source.EmissiveTexture) };
				// Trường chuẩn (tuyến tính) cho trình xem khác; engine đọc lại từ khối extras.
				result.EmissiveTexture = result.Phong->EmissiveTexture;
				SetEmissive(glm::pow(glm::max(source.Emissive, 0.0f), glm::vec3(2.2f)), 1.0f, result);
			}

			GltfTextureInfo GetTexture(const CoreEngine::ITexture* texture) {
				GltfTextureInfo info;
				if (!texture) return info;
				const auto known = mTextures.find(texture);
				info.Index = known != mTextures.end() ? known->second : AddTexture(texture);
				mTextures[texture] = info.Index;
				return info;
			}

			int AddTexture(const CoreEngine::ITexture* texture) {
				const auto source = std::find_if(mScene.Textures.begin(), mScene.Textures.end(), [&](const ImportedTexture& known) { return known.Texture == texture; });
				if (source == mScene.Textures.end()) Fail("has a texture whose image is unknown");
				GltfTexture result;
				result.Source = AddImage(GltfImageFile::Load(*source), source->Source);
				const GltfSampler sampler = ToGltf(source->Sampler);
				// Cách lấy mẫu mặc định của engine cũng là của importer khi file không nêu sampler.
				if (sampler != ToGltf(CoreEngine::TextureConfiguration())) result.Sampler = FindOrAdd(mDocument.Samplers, sampler);
				return FindOrAdd(mDocument.Textures, result);
			}

			// source: ImportedTexture::Source của ảnh này.
			int AddImage(GltfImageFile image, const std::string& source) {
				for (size_t i = 0; i < mImages.size(); ++i) {
					if (*mImages[i].Bytes == *image.Bytes) return static_cast<int>(i);
				}
				const size_t dot = image.Name.rfind('.');
				const std::string stem = image.Name.substr(0, dot), extension = image.Name.substr(dot);
				const auto isTaken = [&] {
					const std::string name = FoldFileName(image.Name);
					return std::any_of(mImages.begin(), mImages.end(), [&](const GltfImageFile& other) { return FoldFileName(other.Name) == name; }) ||
						std::any_of(mSourcesInFolder.begin(), mSourcesInFolder.end(), [&](const auto& other) { return other.first == name && other.second != source; });
				};
				for (int i = 1; isTaken(); ++i) image.Name = std::format("{}_{}{}", stem, i, extension);

				GltfImage result;
				if (mTextureFolder.empty()) {
					result.Name = image.Name.substr(0, image.Name.rfind('.'));
					result.MimeType = image.MimeType;
					result.BufferView = AddBufferView(std::as_bytes(std::span(*image.Bytes)), 0);
				}
				else {
					result.Uri = GltfUri::Encode(mTextureFolder + "/" + image.Name);
				}
				mDocument.Images.push_back(std::move(result));
				mImages.push_back(std::move(image));
				return static_cast<int>(mImages.size()) - 1;
			}

			void AddAnimation(const ImportedAnimation& source) {
				const std::string label = "animation '" + source.Name + "' ";
				if (source.Channels.empty()) throw GltfError(label + "changes nothing");
				GltfAnimation result;
				result.Name = source.Name;
				switch (source.Wrap) {
				case AnimationWrap::Once:     result.Wrap = GltfAnimationWrap::Once; break;
				case AnimationWrap::Loop:     result.Wrap = GltfAnimationWrap::Loop; break;
				case AnimationWrap::PingPong: result.Wrap = GltfAnimationWrap::PingPong; break;
				}
				std::set<std::pair<int, AnimatedProperty>> animated;
				for (const ImportedAnimationChannel& channel : source.Channels) {
					if (channel.Node < 0 || static_cast<size_t>(channel.Node) >= mScene.Nodes.size())
						throw GltfError(label + "moves a node that does not exist");
					if (!animated.emplace(channel.Node, channel.Property).second)
						throw GltfError(label + "changes the same property of a node twice");
					GltfAnimationChannel target;
					target.Node = channel.Node;
					switch (channel.Property) {
					case AnimatedProperty::Position: target.Path = GltfAnimationPath::Translation; break;
					case AnimatedProperty::Rotation: target.Path = GltfAnimationPath::Rotation; break;
					case AnimatedProperty::Scale:    target.Path = GltfAnimationPath::Scale; break;
					}
					target.Sampler = FindOrAdd(result.Samplers, ToSampler(channel, label));
					result.Channels.push_back(target);
				}
				mDocument.Animations.push_back(std::move(result));
			}

			GltfAnimationSampler ToSampler(const ImportedAnimationChannel& channel, const std::string& label) {
				const std::vector<float>& times = channel.Times;
				bool valid = !times.empty() && times.size() == channel.Values.size() && times.front() >= 0.0f
					&& std::isfinite(times.back());
				for (size_t i = 1; valid && i < times.size(); ++i) valid = times[i] > times[i - 1]; // NaN cũng sai
				if (!valid) throw GltfError(label + "has keys whose times are not increasing from 0");

				std::vector<glm::vec3> vectors;
				std::vector<glm::vec4> rotations;
				const bool isRotation = channel.Property == AnimatedProperty::Rotation;
				for (const glm::vec4& value : channel.Values) {
					const float length = glm::length(value);
					if (!std::isfinite(length)) throw GltfError(label + "has a value that is not a finite number");
					if (isRotation && length == 0.0f) throw GltfError(label + "has a rotation of length zero");
					if (isRotation) rotations.push_back(value / length);
					else vectors.emplace_back(value);
				}

				GltfAnimationSampler result;
				if (channel.Interpolation == AnimationInterpolation::Step)
					result.Interpolation = GltfInterpolation::Step;
				result.Input = AddAccessor(
					"times",
					std::as_bytes(std::span(times)),
					times.size(),
					GltfAccessorType::Scalar,
					GltfComponentType::Float,
					0
				);
				GltfAccessor& input = mDocument.Accessors[static_cast<size_t>(result.Input)];
				input.Min = { times.front() }; // đặc tả bắt buộc có hai số này
				input.Max = { times.back() };
				result.Output = isRotation
					? AddAccessor(
						  "values",
						  std::as_bytes(std::span(rotations)),
						  rotations.size(),
						  GltfAccessorType::Vec4,
						  GltfComponentType::Float,
						  0
					  )
					: AddAccessor(
						  "values",
						  std::as_bytes(std::span(vectors)),
						  vectors.size(),
						  GltfAccessorType::Vec3,
						  GltfComponentType::Float,
						  0
					  );
				return result;
			}

			void AddCamera(const ImportedNode& source, GltfNode& node) {
				if (!source.Camera) return;
				const ImportedCamera& camera = *source.Camera;
				if (!camera.IsValid()) Fail("has a camera whose view can't be written");
				GltfCamera result;
				result.Name = source.Name;
				if (camera.Type == CameraType::Perspective) {
					result.Type = GltfCameraType::Perspective;
					result.YFov = camera.FovY;
					if (camera.AspectRatio > 0.0f) result.AspectRatio = camera.AspectRatio;
				} else {
					result.Type = GltfCameraType::Orthographic;
					result.YMag = camera.Height * 0.5f;
					result.XMag = result.YMag * camera.AspectRatio;
				}
				result.ZNear = camera.NearClip;
				if (camera.FarClip > 0.0f) result.ZFar = camera.FarClip;
				result.Exposure = camera.Exposure;
				result.HasFixedAspectRatio = camera.HasFixedAspectRatio;
				node.Camera = static_cast<int>(mDocument.Cameras.size());
				mDocument.Cameras.push_back(std::move(result));
			}

			void AddLights(const ImportedNode& source, GltfNode& node) {
				// Mỗi node của glTF mang tối đa một đèn, chiếu theo -Z từ gốc node. Đèn khác được đặt vào node con.
				if (source.Lights.size() == 1 && source.Lights[0].IsAlignedWithNode()) {
					AddLight(source.Lights[0], node);
					return;
				}
				for (const ImportedLight& light : source.Lights) {
					CheckFinite(light.Position, "a light position");
					CheckFinite(light.Direction, "a light direction");
					GltfNode child;
					child.Name = light.Name.empty() ? "Light" : light.Name;
					child.Translation = light.Position;
					child.Rotation = light.GetRotation();
					AddLight(light, child);
					node.Children.push_back(static_cast<int>(mDocument.Nodes.size()));
					mDocument.Nodes.push_back(std::move(child));
				}
			}

			void AddLight(const ImportedLight& source, GltfNode& node) {
				CheckFinite(source.Color, "a light color");
				CheckFinite(source.Intensity, "a light intensity");
				CheckFinite(glm::vec3(source.Range, source.InnerConeAngle, source.OuterConeAngle), "a light range or cone");
				GltfLight light;
				light.Name = source.Name;
				// Màu của glTF nằm trong [0, 1]; Assimp nhân sẵn cường độ vào màu nên nó có thể lớn hơn.
				const glm::vec3 color = glm::max(source.Color, 0.0f);
				const float excess = std::max({ color.r, color.g, color.b, 1.0f });
				light.Color = color / excess;
				light.Intensity = std::max(source.Intensity * excess, 0.0f);
				CheckFinite(light.Intensity, "a light intensity");
				switch (source.Type) {
				case LightType::Directional: light.Type = GltfLightType::Directional; break;
				case LightType::Point:       light.Type = GltfLightType::Point; break;
				case LightType::Spot:        light.Type = GltfLightType::Spot; break;
				}
				if (light.Type != GltfLightType::Directional && source.Range > 0.0f && source.Range < UnlimitedLightRange) light.Range = source.Range;
				if (light.Type == GltfLightType::Spot) {
					// Đặc tả: 0 <= trong < ngoài <= pi / 2. pi / 2 ở dạng float lớn hơn pi / 2 thật nên phải lùi một bậc.
					light.OuterConeAngle = std::clamp(source.OuterConeAngle, 1e-3f, std::nextafter(glm::half_pi<float>(), 0.0f));
					light.InnerConeAngle = std::clamp(source.InnerConeAngle, 0.0f, std::nextafter(light.OuterConeAngle, 0.0f));
				}
				if (source.CastShadows) node.CastLightShadows = true;
				node.Light = static_cast<int>(mDocument.Lights.size());
				mDocument.Lights.push_back(std::move(light));
			}

			const ImportedScene& mScene;
			std::string mTextureFolder; // tên của thư mục ảnh
			// Tên (qua FoldFileName) và đường dẫn các ảnh nguồn đang nằm trong thư mục ảnh. Ảnh khác không được ghi đè chúng: cảnh
			// vẫn đọc ảnh từ đó ở lần xuất sau.
			std::vector<std::pair<std::string, std::string>> mSourcesInFolder;
			GltfDocument mDocument;
			std::vector<GltfImageFile> mImages; // cùng thứ tự với GltfDocument::Images
			std::map<const CoreEngine::ITexture*, int> mTextures;
			// Mã băm của các byte -> vai trò (xem AddAccessor) và chỉ số của accessor giữ chúng.
			std::unordered_multimap<size_t, std::pair<std::string, int>> mWrittenAccessors;
			std::string mNodeName; // node đang được ghi, để lỗi nêu tên nó
		};

		// Tên chưa có file nào mang: file và suffix, thêm số khi cần.
		std::filesystem::path FindFreeName(const std::filesystem::path& file, const std::string& suffix) {
			std::error_code error;
			std::filesystem::path result = file;
			result += suffix;
			for (int i = 1; std::filesystem::exists(result, error); ++i) {
				result = file;
				result += std::format("{}{}", suffix, i);
			}
			return result;
		}

		// Các file được ghi ra tên tạm trước, rồi mới thay file cũ khi mọi file đã ghi xong. Ném GltfError khi không ghi được; khi
		// đó, hoặc khi không gọi Commit, mọi file cũ được trả lại như trước.
		class PendingFiles {
		public:
			PendingFiles() = default;
			PendingFiles(const PendingFiles&) = delete;
			PendingFiles& operator=(const PendingFiles&) = delete;

			~PendingFiles() {
				std::error_code error;
				for (const File& file : mFiles) {
					std::filesystem::remove(file.Temporary, error);
					if (mIsCommitted || !file.IsReplaced) {
						if (!file.Backup.empty()) std::filesystem::remove(file.Backup, error);
					}
					else if (file.Backup.empty()) {
						std::filesystem::remove(file.Target, error);
					}
					else {
						std::filesystem::rename(file.Backup, file.Target, error); // lỗi thì để lại bản sao: nó là dữ liệu của người dùng
					}
				}
				if (!mIsCommitted && !mNewFolder.empty()) std::filesystem::remove(mNewFolder, error); // chỉ xoá được khi còn rỗng
			}

			void CreateFolder(const std::filesystem::path& folder) {
				std::error_code error;
				if (std::filesystem::create_directory(folder, error)) mNewFolder = folder;
				if (error) throw GltfError("the folder '" + PathToUtf8(folder) + "' can't be created");
			}

			void Add(const std::filesystem::path& target, std::span<const std::byte> bytes) {
				if (std::filesystem::is_directory(target)) throw GltfError("'" + PathToUtf8(target) + "' is a folder");
				const std::filesystem::path temporary = FindFreeName(target, ".tmp");
				std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
				if (stream) mFiles.push_back({ temporary, target, {}, false });
				stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
				stream.close();
				if (!stream) throw GltfError("'" + PathToUtf8(target) + "' can't be written");
			}

			void Commit() {
				for (File& file : mFiles) {
					std::error_code error;
					// Thay file có thể hỏng (chương trình khác đang mở nó, file chỉ đọc). Sau file cuối không còn gì để hỏng, nên nó
					// không cần bản sao.
					if (&file != &mFiles.back() && std::filesystem::exists(file.Target, error)) {
						file.Backup = FindFreeName(file.Target, ".old");
						std::filesystem::copy_file(file.Target, file.Backup, error);
						if (error) throw GltfError("'" + PathToUtf8(file.Target) + "' can't be backed up");
					}
					std::filesystem::rename(file.Temporary, file.Target, error);
					if (error) throw GltfError("'" + PathToUtf8(file.Target) + "' can't be replaced");
					file.IsReplaced = true;
				}
				mIsCommitted = true;
			}

		private:
			struct File {
				std::filesystem::path Temporary;
				std::filesystem::path Target;
				std::filesystem::path Backup; // bản sao của file cũ; rỗng khi không có
				bool IsReplaced = false;
			};

			std::vector<File> mFiles;
			std::filesystem::path mNewFolder;
			bool mIsCommitted = false;
		};

		void Save(const ImportedScene& scene, const std::filesystem::path& file) {
			const std::string stem = PathToUtf8(file.stem());
			std::string extension = PathToUtf8(file.extension());
			std::transform(extension.begin(), extension.end(), extension.begin(), [](char character) { return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character; });
			const std::filesystem::path directory = file.parent_path();
			PendingFiles files;
			if (extension == ".glb") {
				const std::vector<unsigned char> glb = GltfWriter::WriteGlb(DocumentBuilder(scene, "").Build());
				files.Add(file, std::as_bytes(std::span(glb)));
				files.Commit();
				return;
			}

			const std::filesystem::path textureFolder = directory / PathFromUtf8(stem + "_textures");
			DocumentBuilder builder(scene, textureFolder);
			GltfDocument document = builder.Build();
			if (!builder.GetImages().empty()) files.CreateFolder(textureFolder);
			for (const GltfImageFile& image : builder.GetImages()) files.Add(textureFolder / PathFromUtf8(image.Name), std::as_bytes(std::span(*image.Bytes)));
			if (!document.Buffers.empty()) {
				document.Buffers[0].Uri = GltfUri::Encode(stem + ".bin");
				files.Add(directory / PathFromUtf8(stem + ".bin"), std::as_bytes(std::span(document.Buffers[0].Data)));
			}
			const std::string json = GltfWriter::WriteJson(document);
			files.Add(file, std::as_bytes(std::span(json))); // sau cùng: nó trỏ tới các file kia
			files.Commit();
		}
	}

	bool GltfSceneExporter::ExportScene(const ImportedScene& scene, const char* file) {
		if (!file || !*file) return false;
		try {
			Save(scene, PathFromUtf8(file));
			IP_ENGINE_DEBUG("GltfSceneExporter::ExportScene: Wrote {} nodes, {} meshes to '{}'", scene.Nodes.size(), scene.CountMeshes(), file);
			return true;
		}
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("GltfSceneExporter::ExportScene: Failed to write '{}': {}", file, error.what());
			return false;
		}
	}
}
