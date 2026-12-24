#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfUri.hpp>

#include <glm/gtc/type_ptr.hpp>
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <limits>
#include <string_view>
#include <utility>

namespace Model {
	namespace {
		// Một object của JSON cùng đường dẫn tới nó, để lỗi nêu được "meshes[2].primitives[0].indices".
		// Các hàm Get*() của RapidJSON chỉ assert khi sai kiểu, nên mọi giá trị phải được đọc qua lớp này.
		class JsonObject {
		public:
			JsonObject(const rapidjson::Value& value, std::string path) : mValue(value), mPath(std::move(path)) {
				if (!mValue.IsObject()) throw GltfError((mPath.empty() ? "the JSON" : mPath) + " is not an object");
			}

			[[noreturn]] void Fail(const std::string& key, const std::string& reason) const {
				throw GltfError(PathOf(key) + " " + reason);
			}

			std::string PathOf(const std::string& key) const { return mPath.empty() ? key : mPath + "." + key; }

			const rapidjson::Value* Find(const char* key) const {
				const auto member = mValue.FindMember(key);
				return member == mValue.MemberEnd() ? nullptr : &member->value;
			}

			uint64_t GetUnsigned(const char* key, std::optional<uint64_t> fallback = std::nullopt) const {
				const rapidjson::Value* value = Find(key);
				if (!value) {
					if (!fallback) Fail(key, "is missing");
					return *fallback;
				}
				return ToUnsigned(*value, key);
			}

			// Chỉ số trong một mảng có count phần tử; -1 khi không có khoá này.
			int GetIndex(const char* key, size_t count) const {
				const rapidjson::Value* value = Find(key);
				return value ? ToIndex(*value, key, count) : -1;
			}

			int GetRequiredIndex(const char* key, size_t count) const {
				if (!Find(key)) Fail(key, "is missing");
				return GetIndex(key, count);
			}

			std::vector<int> GetIndices(const char* key, size_t count) const {
				std::vector<int> result;
				if (const rapidjson::Value* values = FindArray(key)) {
					result.reserve(values->Size());
					for (const rapidjson::Value& value : values->GetArray()) result.push_back(ToIndex(value, key, count));
				}
				return result;
			}

			int GetInt(const char* key, int fallback) const {
				const uint64_t value = GetUnsigned(key, static_cast<uint64_t>(fallback));
				if (value > static_cast<uint64_t>(std::numeric_limits<int>::max())) Fail(key, "is too large");
				return static_cast<int>(value);
			}

			float GetFloat(const char* key, float fallback) const {
				const rapidjson::Value* value = Find(key);
				return value ? ToFloat(*value, key) : fallback;
			}

			// Mảng có đúng N số; nullopt khi không có khoá này.
			template <size_t N>
			std::optional<std::array<float, N>> GetFloats(const char* key) const {
				const rapidjson::Value* values = FindArray(key);
				if (!values) return std::nullopt;
				if (values->Size() != N) Fail(key, std::format("does not have {} numbers", N));
				std::array<float, N> result{};
				for (rapidjson::SizeType i = 0; i < N; ++i) result[i] = ToFloat((*values)[i], key);
				return result;
			}

			// Giữ nguyên result khi không có khoá này.
			template <glm::length_t N>
			void ReadVector(const char* key, glm::vec<N, float>& result) const {
				const auto values = GetFloats<static_cast<size_t>(N)>(key);
				if (!values) return;
				for (glm::length_t i = 0; i < N; ++i) result[i] = (*values)[static_cast<size_t>(i)];
			}

			std::vector<double> GetDoubles(const char* key) const {
				std::vector<double> result;
				if (const rapidjson::Value* values = FindArray(key)) {
					for (const rapidjson::Value& value : values->GetArray()) {
						if (!value.IsNumber()) Fail(key, "is not an array of numbers");
						result.push_back(value.GetDouble());
					}
				}
				return result;
			}

			bool GetBool(const char* key, bool fallback) const {
				const rapidjson::Value* value = Find(key);
				if (!value) return fallback;
				if (!value->IsBool()) Fail(key, "is not true or false");
				return value->GetBool();
			}

			std::string GetString(const char* key) const {
				const rapidjson::Value* value = Find(key);
				return value ? ToString(*value, key) : std::string();
			}

			std::vector<std::string> GetStrings(const char* key) const {
				std::vector<std::string> result;
				if (const rapidjson::Value* values = FindArray(key)) {
					for (const rapidjson::Value& value : values->GetArray()) result.push_back(ToString(value, key));
				}
				return result;
			}

			std::optional<JsonObject> FindObject(const char* key) const {
				const rapidjson::Value* value = Find(key);
				if (!value) return std::nullopt;
				return JsonObject(*value, PathOf(key));
			}

			std::optional<JsonObject> FindExtension(const char* name) const {
				const std::optional<JsonObject> extensions = FindObject("extensions");
				return extensions ? extensions->FindObject(name) : std::nullopt;
			}

			// extras.InputProcessor. extras của chương trình khác có thể là bất cứ kiểu gì: không phải của ta thì bỏ qua.
			std::optional<JsonObject> FindOwnExtras() const {
				const rapidjson::Value* extras = Find("extras");
				if (!extras || !extras->IsObject()) return std::nullopt;
				const auto own = extras->FindMember("InputProcessor");
				if (own == extras->MemberEnd() || !own->value.IsObject()) return std::nullopt;
				return JsonObject(own->value, PathOf("extras.InputProcessor"));
			}

			size_t GetArraySize(const char* key) const {
				const rapidjson::Value* values = FindArray(key);
				return values ? values->Size() : 0;
			}

			// Đọc mảng object thành vector: read(JsonObject) trả về từng phần tử.
			template <typename TRead>
			auto ReadArray(const char* key, TRead read) const {
				std::vector<decltype(read(std::declval<const JsonObject&>()))> result;
				if (const rapidjson::Value* values = FindArray(key)) {
					result.reserve(values->Size());
					for (const rapidjson::Value& value : values->GetArray()) {
						result.push_back(read(JsonObject(value, std::format("{}[{}]", PathOf(key), result.size()))));
					}
				}
				return result;
			}

			template <typename TVisit>
			void VisitMembers(TVisit visit) const {
				for (const auto& member : mValue.GetObj()) visit(std::string(member.name.GetString(), member.name.GetStringLength()), member.value);
			}

			int ToIndex(const rapidjson::Value& value, const std::string& key, size_t count) const {
				const uint64_t index = ToUnsigned(value, key);
				if (index >= count || index > static_cast<uint64_t>(std::numeric_limits<int>::max())) {
					Fail(key, std::format("is {}, but there are only {}", index, count));
				}
				return static_cast<int>(index);
			}

		private:
			const rapidjson::Value* FindArray(const char* key) const {
				const rapidjson::Value* value = Find(key);
				if (value && !value->IsArray()) Fail(key, "is not an array");
				return value;
			}

			// JSON không phân biệt 2 và 2.0, nên số thực có giá trị nguyên cũng được nhận.
			uint64_t ToUnsigned(const rapidjson::Value& value, const std::string& key) const {
				if (value.IsUint64()) return value.GetUint64();
				constexpr double MaxExactInteger = 9007199254740992.0; // 2^53
				if (value.IsDouble()) {
					const double number = value.GetDouble();
					if (number >= 0.0 && number <= MaxExactInteger && std::floor(number) == number) return static_cast<uint64_t>(number);
				}
				Fail(key, "is not a non-negative integer");
			}

			float ToFloat(const rapidjson::Value& value, const std::string& key) const {
				if (!value.IsNumber()) Fail(key, "is not a number");
				const double number = value.GetDouble();
				if (std::abs(number) > static_cast<double>(std::numeric_limits<float>::max())) Fail(key, "is out of the range of a float");
				return static_cast<float>(number);
			}

			std::string ToString(const rapidjson::Value& value, const std::string& key) const {
				if (!value.IsString()) Fail(key, "is not a string");
				return { value.GetString(), value.GetStringLength() };
			}

			const rapidjson::Value& mValue;
			std::string mPath;
		};

		GltfComponentType ReadComponentType(const JsonObject& object) {
			const uint64_t type = object.GetUnsigned("componentType");
			switch (type) {
			case 5120:
			case 5121:
			case 5122:
			case 5123:
			case 5125:
			case 5126:
				return static_cast<GltfComponentType>(type);
			default:
				object.Fail("componentType", std::format("is {}, which glTF does not have", type));
			}
		}

		// Tìm chuỗi của khoá key trong names; vị trí tìm được là giá trị của enum.
		template <typename TEnum, size_t N>
		TEnum ReadEnum(const JsonObject& object, const char* key, const std::array<std::string_view, N>& names) {
			const std::string text = object.GetString(key);
			const auto found = std::find(names.begin(), names.end(), text);
			if (found == names.end()) object.Fail(key, "is '" + text + "', which glTF does not have");
			return static_cast<TEnum>(found - names.begin());
		}

		GltfScene ReadScene(const JsonObject& object, size_t nodeCount) {
			return { object.GetString("name"), object.GetIndices("nodes", nodeCount) };
		}

		GltfNode ReadNode(const JsonObject& object, size_t nodeCount, const GltfDocument& document) {
			GltfNode node;
			node.Name = object.GetString("name");
			node.Children = object.GetIndices("children", nodeCount);
			node.Mesh = object.GetIndex("mesh", document.Meshes.size());
			node.Camera = object.GetIndex("camera", document.Cameras.size());
			node.Skin = object.GetIndex("skin", document.Skins.size());
			if (const auto light = object.FindExtension("KHR_lights_punctual"))
				node.Light = light->GetRequiredIndex("light", document.Lights.size());

			if (const auto visibility = object.FindExtension("KHR_node_visibility")) {
				node.IsVisible = visibility->GetBool("visible", true);
			}

			if (const auto matrix = object.GetFloats<16>("matrix")) node.Matrix = glm::make_mat4(matrix->data()); // cả hai đều theo cột
			object.ReadVector("translation", node.Translation);
			object.ReadVector("scale", node.Scale);
			if (const auto rotation = object.GetFloats<4>("rotation")) node.Rotation = glm::quat((*rotation)[3], (*rotation)[0], (*rotation)[1], (*rotation)[2]);

			if (const auto extras = object.FindOwnExtras()) {
				if (const auto shadows = extras->FindObject("castShadows")) {
					if (shadows->Find("mesh")) node.CastMeshShadows = shadows->GetBool("mesh", true);
					if (shadows->Find("light")) node.CastLightShadows = shadows->GetBool("light", false);
				}
			}
			return node;
		}

		GltfPrimitive ReadPrimitive(const JsonObject& object, size_t accessorCount, size_t materialCount) {
			GltfPrimitive primitive;
			if (const auto attributes = object.FindObject("attributes")) {
				attributes->VisitMembers([&](const std::string& name, const rapidjson::Value& value) {
					primitive.Attributes[name] = attributes->ToIndex(value, name, accessorCount);
				});
			}
			primitive.Indices = object.GetIndex("indices", accessorCount);
			primitive.Material = object.GetIndex("material", materialCount);
			const uint64_t mode = object.GetUnsigned("mode", 4);
			if (mode > 6) object.Fail("mode", std::format("is {}, which glTF does not have", mode));
			primitive.Mode = static_cast<GltfPrimitiveMode>(mode);
			primitive.HasMorphTargets = object.GetArraySize("targets") > 0;
			return primitive;
		}

		GltfSkin ReadSkin(const JsonObject& object, size_t nodeCount, size_t accessorCount) {
			GltfSkin skin;
			skin.Name = object.GetString("name");
			skin.Joints = object.GetIndices("joints", nodeCount);
			if (skin.Joints.empty()) object.Fail("joints", "is empty");
			std::vector<int> sorted = skin.Joints;
			std::sort(sorted.begin(), sorted.end());
			if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end())
				object.Fail("joints", "lists a node twice");
			skin.InverseBindMatrices = object.GetIndex("inverseBindMatrices", accessorCount);
			skin.Skeleton = object.GetIndex("skeleton", nodeCount);
			return skin;
		}

		GltfAccessor ReadAccessor(const JsonObject& object, size_t bufferViewCount) {
			GltfAccessor accessor;
			accessor.BufferView = object.GetIndex("bufferView", bufferViewCount);
			accessor.ByteOffset = object.GetUnsigned("byteOffset", 0);
			accessor.ComponentType = ReadComponentType(object);
			accessor.Normalized = object.GetBool("normalized", false);
			accessor.Count = object.GetUnsigned("count");
			accessor.Type = ReadEnum<GltfAccessorType>(object, "type", std::to_array<std::string_view>({ "SCALAR", "VEC2", "VEC3", "VEC4", "MAT2", "MAT3", "MAT4" }));
			accessor.Min = object.GetDoubles("min");
			accessor.Max = object.GetDoubles("max");
			if (const auto sparse = object.FindObject("sparse")) {
				GltfSparse& result = accessor.Sparse.emplace();
				result.Count = sparse->GetUnsigned("count");
				const auto indices = sparse->FindObject("indices");
				if (!indices) sparse->Fail("indices", "is missing");
				result.IndicesBufferView = indices->GetRequiredIndex("bufferView", bufferViewCount);
				result.IndicesByteOffset = indices->GetUnsigned("byteOffset", 0);
				result.IndicesType = ReadComponentType(*indices);
				const auto values = sparse->FindObject("values");
				if (!values) sparse->Fail("values", "is missing");
				result.ValuesBufferView = values->GetRequiredIndex("bufferView", bufferViewCount);
				result.ValuesByteOffset = values->GetUnsigned("byteOffset", 0);
			}
			return accessor;
		}

		GltfBufferView ReadBufferView(const JsonObject& object, const std::vector<GltfBuffer>& buffers) {
			GltfBufferView view;
			view.Buffer = object.GetRequiredIndex("buffer", buffers.size());
			view.ByteOffset = object.GetUnsigned("byteOffset", 0);
			view.ByteLength = object.GetUnsigned("byteLength");
			view.ByteStride = object.GetUnsigned("byteStride", 0);
			view.Target = object.GetInt("target", 0);
			const uint64_t size = buffers[static_cast<size_t>(view.Buffer)].ByteLength;
			if (view.ByteOffset > size || view.ByteLength > size - view.ByteOffset) object.Fail("byteLength", "reaches past the end of its buffer");
			return view;
		}

		GltfTextureInfo ReadTextureInfo(const JsonObject& parent, const char* key, size_t textureCount, const char* scaleKey = "scale") {
			GltfTextureInfo info;
			const auto object = parent.FindObject(key);
			if (!object) return info;
			info.Index = object->GetRequiredIndex("index", textureCount);
			info.TexCoord = object->GetInt("texCoord", 0);
			info.Scale = object->GetFloat(scaleKey, 1.0f);
			if (const auto extension = object->FindExtension("KHR_texture_transform")) {
				GltfTextureTransform& transform = info.Transform.emplace();
				extension->ReadVector("offset", transform.Offset);
				transform.Rotation = extension->GetFloat("rotation", 0.0f);
				extension->ReadVector("scale", transform.Scale);
				if (extension->Find("texCoord")) transform.TexCoord = extension->GetInt("texCoord", 0);
			}
			return info;
		}

		GltfMaterial ReadMaterial(const JsonObject& object, size_t textureCount) {
			GltfMaterial material;
			material.Name = object.GetString("name");
			if (const auto pbr = object.FindObject("pbrMetallicRoughness")) {
				material.HasMetallicRoughness = true;
				pbr->ReadVector("baseColorFactor", material.BaseColorFactor);
				material.MetallicFactor = pbr->GetFloat("metallicFactor", 1.0f);
				material.RoughnessFactor = pbr->GetFloat("roughnessFactor", 1.0f);
				material.BaseColorTexture = ReadTextureInfo(*pbr, "baseColorTexture", textureCount);
				material.MetallicRoughnessTexture = ReadTextureInfo(*pbr, "metallicRoughnessTexture", textureCount);
			}
			material.NormalTexture = ReadTextureInfo(object, "normalTexture", textureCount);
			material.OcclusionTexture = ReadTextureInfo(object, "occlusionTexture", textureCount, "strength");
			material.EmissiveTexture = ReadTextureInfo(object, "emissiveTexture", textureCount);
			object.ReadVector("emissiveFactor", material.EmissiveFactor);
			if (const auto extension = object.FindExtension("KHR_materials_emissive_strength")) {
				material.EmissiveStrength = extension->GetFloat("emissiveStrength", 1.0f);
			}
			material.IsUnlit = object.FindExtension("KHR_materials_unlit").has_value();
			if (object.Find("alphaMode")) {
				material.Alpha = ReadEnum<GltfAlphaMode>(object, "alphaMode", std::to_array<std::string_view>({ "OPAQUE", "MASK", "BLEND" }));
			}
			material.AlphaCutoff = object.GetFloat("alphaCutoff", 0.5f);
			material.DoubleSided = object.GetBool("doubleSided", false);

			if (const auto extension = object.FindExtension("KHR_materials_pbrSpecularGlossiness")) {
				GltfSpecularGlossiness& result = material.SpecularGlossiness.emplace();
				extension->ReadVector("diffuseFactor", result.DiffuseFactor);
				extension->ReadVector("specularFactor", result.SpecularFactor);
				result.GlossinessFactor = extension->GetFloat("glossinessFactor", 1.0f);
				result.DiffuseTexture = ReadTextureInfo(*extension, "diffuseTexture", textureCount);
				result.SpecularGlossinessTexture = ReadTextureInfo(*extension, "specularGlossinessTexture", textureCount);
			}
			if (const auto extras = object.FindOwnExtras()) {
				GltfPhongExtras& result = material.Phong.emplace();
				extras->ReadVector("ambient", result.Ambient);
				extras->ReadVector("specular", result.Specular);
				result.Shininess = extras->GetFloat("shininess", result.Shininess);
				result.SpecularTexture = ReadTextureInfo(*extras, "specularTexture", textureCount);
				extras->ReadVector("emissive", result.Emissive);
				result.EmissiveTexture = ReadTextureInfo(*extras, "emissiveTexture", textureCount);
			}
			return material;
		}

		GltfSampler ReadSampler(const JsonObject& object) {
			GltfSampler sampler;
			sampler.MagFilter = object.GetInt("magFilter", sampler.MagFilter);
			sampler.MinFilter = object.GetInt("minFilter", sampler.MinFilter);
			sampler.WrapS = object.GetInt("wrapS", sampler.WrapS);
			sampler.WrapT = object.GetInt("wrapT", sampler.WrapT);
			return sampler;
		}

		GltfLight ReadLight(const JsonObject& object) {
			GltfLight light;
			light.Name = object.GetString("name");
			light.Type = ReadEnum<GltfLightType>(object, "type", std::to_array<std::string_view>({ "directional", "point", "spot" }));
			object.ReadVector("color", light.Color);
			light.Intensity = object.GetFloat("intensity", 1.0f);
			if (object.Find("range")) light.Range = object.GetFloat("range", 0.0f);
			if (const auto spot = object.FindObject("spot")) {
				light.InnerConeAngle = spot->GetFloat("innerConeAngle", light.InnerConeAngle);
				light.OuterConeAngle = spot->GetFloat("outerConeAngle", light.OuterConeAngle);
			}
			return light;
		}

		// Số thiếu thành 0: GltfSceneImporter bỏ camera không dùng được, model vẫn mở.
		GltfCamera ReadCamera(const JsonObject& object) {
			GltfCamera camera;
			camera.Name = object.GetString("name");
			camera.Type = ReadEnum<GltfCameraType>(
				object, "type", std::to_array<std::string_view>({ "perspective", "orthographic" })
			);
			const bool isPerspective = camera.Type == GltfCameraType::Perspective;
			if (const auto view = object.FindObject(isPerspective ? "perspective" : "orthographic")) {
				if (isPerspective) {
					camera.YFov = view->GetFloat("yfov", 0.0f);
					if (view->Find("aspectRatio")) camera.AspectRatio = view->GetFloat("aspectRatio", 1.0f);
				} else {
					camera.XMag = view->GetFloat("xmag", 0.0f);
					camera.YMag = view->GetFloat("ymag", 0.0f);
				}
				camera.ZNear = view->GetFloat("znear", 0.0f);
				if (view->Find("zfar")) camera.ZFar = view->GetFloat("zfar", 0.0f);
			}
			if (const auto extras = object.FindOwnExtras()) {
				camera.Exposure = extras->GetFloat("exposure", 0.0f);
				camera.HasFixedAspectRatio = extras->GetBool("fixedAspectRatio", false);
			}
			return camera;
		}

		GltfAnimation ReadAnimation(const JsonObject& object, size_t accessorCount, size_t nodeCount) {
			GltfAnimation animation;
			animation.Name = object.GetString("name");
			animation.Samplers = object.ReadArray("samplers", [&](const JsonObject& source) {
				GltfAnimationSampler sampler;
				sampler.Input = source.GetRequiredIndex("input", accessorCount);
				sampler.Output = source.GetRequiredIndex("output", accessorCount);
				if (source.Find("interpolation")) {
					sampler.Interpolation = ReadEnum<GltfInterpolation>(
						source, "interpolation", std::to_array<std::string_view>({ "LINEAR", "STEP", "CUBICSPLINE" })
					);
				}
				return sampler;
			});
			animation.Channels = object.ReadArray("channels", [&](const JsonObject& source) {
				GltfAnimationChannel channel;
				channel.Sampler = source.GetRequiredIndex("sampler", animation.Samplers.size());
				const auto target = source.FindObject("target");
				if (!target) source.Fail("target", "is missing");
				channel.Node = target->GetIndex("node", nodeCount);
				static constexpr auto Paths =
					std::to_array<std::string_view>({ "translation", "rotation", "scale", "weights" });
				const auto found = std::find(Paths.begin(), Paths.end(), target->GetString("path"));
				channel.Path = static_cast<GltfAnimationPath>(found - Paths.begin()); // không tìm thấy: Other
				return channel;
			});
			if (const auto extras = object.FindOwnExtras(); extras && extras->Find("wrapMode")) {
				animation.Wrap = ReadEnum<GltfAnimationWrap>(
					*extras, "wrapMode", std::to_array<std::string_view>({ "loop", "once", "pingPong" })
				);
			}
			return animation;
		}

		// size byte đầu của file. Chỉ mở file thường: "NUL", "CON"... là thiết bị của Windows, đọc có thể treo.
		std::vector<unsigned char> ReadFileBytes(const std::filesystem::path& file, const std::string& name, std::optional<uint64_t> size = std::nullopt) {
			std::error_code error;
			if (!std::filesystem::is_regular_file(file, error)) throw GltfError("'" + name + "' is not a file that can be read");
			const uint64_t fileSize = std::filesystem::file_size(file, error);
			if (error) throw GltfError("'" + name + "' can't be read");
			if (size && *size > fileSize) throw GltfError(std::format("'{}' has {} bytes, {} are needed", name, fileSize, *size));
			std::vector<unsigned char> bytes(static_cast<size_t>(size.value_or(fileSize)));
			std::ifstream stream(file, std::ios::binary);
			stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			if (!stream) throw GltfError("'" + name + "' can't be read");
			return bytes;
		}

		// binaryChunk: chunk BIN của file .glb, chỉ dành cho buffer đầu tiên khi nó không có uri.
		GltfBuffer ReadBuffer(const JsonObject& object, const std::filesystem::path& directory, std::span<const unsigned char> binaryChunk) {
			GltfBuffer buffer;
			buffer.Uri = object.GetString("uri");
			buffer.ByteLength = object.GetUnsigned("byteLength");
			if (buffer.Uri.empty()) {
				if (!binaryChunk.data()) return buffer; // dữ liệu có thể nằm trong một extension (EXT_meshopt_compression)
				if (buffer.ByteLength > binaryChunk.size()) object.Fail("byteLength", std::format("is {}, but the BIN chunk has {} bytes", buffer.ByteLength, binaryChunk.size()));
				buffer.Data.assign(binaryChunk.begin(), binaryChunk.begin() + static_cast<std::ptrdiff_t>(buffer.ByteLength));
			}
			else if (GltfUri::IsDataUri(buffer.Uri)) {
				buffer.Data = GltfUri::DecodeData(buffer.Uri);
				if (buffer.ByteLength > buffer.Data.size()) object.Fail("byteLength", std::format("is {}, but its data URI has {} bytes", buffer.ByteLength, buffer.Data.size()));
				buffer.Data.resize(static_cast<size_t>(buffer.ByteLength));
			}
			else {
				const auto path = GltfUri::ToRelativePath(buffer.Uri);
				if (!path) object.Fail("uri", "is '" + buffer.Uri + "'; only relative paths are read");
				buffer.Data = ReadFileBytes(directory / *path, buffer.Uri, buffer.ByteLength);
			}
			return buffer;
		}

		// Đặc tả: mỗi node có tối đa một cha, không có vòng, và node gốc của scene không có cha. Nhờ vậy các bước sau duyệt cây
		// mà không cần kiểm lại. Trả về các node không có cha.
		std::vector<int> CheckNodeTree(const GltfDocument& document) {
			const size_t count = document.Nodes.size();
			std::vector<int> parents(count, -1);
			for (size_t i = 0; i < count; ++i) {
				for (const int child : document.Nodes[i].Children) {
					if (parents[static_cast<size_t>(child)] != -1 || static_cast<size_t>(child) == i) {
						throw GltfError(std::format("node {} is the child of more than one node, or of itself", child));
					}
					parents[static_cast<size_t>(child)] = static_cast<int>(i);
				}
			}
			std::vector<int> roots;
			for (size_t i = 0; i < count; ++i) {
				if (parents[i] == -1) roots.push_back(static_cast<int>(i));
			}
			// Mỗi node có tối đa một cha, nên node không tới được từ một gốc nào phải nằm trong một vòng.
			std::vector<int> reached = roots;
			for (size_t i = 0; i < reached.size(); ++i) {
				const std::vector<int>& children = document.Nodes[static_cast<size_t>(reached[i])].Children;
				reached.insert(reached.end(), children.begin(), children.end());
			}
			if (reached.size() != count) throw GltfError("the children of the nodes form a cycle");

			for (const GltfScene& scene : document.Scenes) {
				std::vector<bool> used(count);
				for (const int node : scene.Nodes) {
					if (parents[static_cast<size_t>(node)] != -1) throw GltfError(std::format("node {} is a root of a scene but has a parent", node));
					if (used[static_cast<size_t>(node)]) throw GltfError(std::format("node {} is listed twice in a scene", node));
					used[static_cast<size_t>(node)] = true;
				}
			}
			return roots;
		}

		void CheckVersion(const JsonObject& root) {
			const auto asset = root.FindObject("asset");
			if (!asset) root.Fail("asset", "is missing");
			const std::string version = asset->GetString("version"), minVersion = asset->GetString("minVersion");
			if (!version.starts_with("2.")) asset->Fail("version", "is '" + version + "'; only glTF 2.0 is read");
			if (!minVersion.empty() && minVersion != "2.0") asset->Fail("minVersion", "is '" + minVersion + "'; only glTF 2.0 is read");
		}

		GltfDocument ReadJson(std::span<const unsigned char> json, const std::filesystem::path& directory, std::span<const unsigned char> binaryChunk) {
			// Iterative: file lồng hàng triệu cấp không làm tràn stack.
			constexpr unsigned ParseFlags = rapidjson::kParseIterativeFlag | rapidjson::kParseFullPrecisionFlag | rapidjson::kParseValidateEncodingFlag;
			constexpr std::array<unsigned char, 3> ByteOrderMark{ 0xEF, 0xBB, 0xBF };
			if (json.size() >= 3 && std::equal(ByteOrderMark.begin(), ByteOrderMark.end(), json.begin())) json = json.subspan(3);
			rapidjson::Document parsed;
			parsed.Parse<ParseFlags>(reinterpret_cast<const char*>(json.data()), json.size());
			if (parsed.HasParseError()) {
				throw GltfError(std::format("the JSON is broken at byte {}: {}", parsed.GetErrorOffset(), rapidjson::GetParseError_En(parsed.GetParseError())));
			}

			const JsonObject root(parsed, "");
			CheckVersion(root);
			GltfDocument document;
			document.ExtensionsUsed = root.GetStrings("extensionsUsed");
			document.ExtensionsRequired = root.GetStrings("extensionsRequired");

			// Mỗi phần cần số phần tử của phần nó trỏ tới, nên phần được trỏ tới đọc trước.
			document.Buffers = root.ReadArray("buffers", [&, first = true](const JsonObject& object) mutable {
				return ReadBuffer(object, directory, std::exchange(first, false) ? binaryChunk : std::span<const unsigned char>());
			});
			document.BufferViews = root.ReadArray("bufferViews", [&](const JsonObject& object) { return ReadBufferView(object, document.Buffers); });
			const size_t viewCount = document.BufferViews.size();
			document.Accessors = root.ReadArray("accessors", [&](const JsonObject& object) { return ReadAccessor(object, viewCount); });
			document.Images = root.ReadArray("images", [&](const JsonObject& object) {
				return GltfImage{ object.GetString("name"), object.GetString("uri"), object.GetString("mimeType"), object.GetIndex("bufferView", viewCount) };
			});
			document.Samplers = root.ReadArray("samplers", ReadSampler);
			document.Textures = root.ReadArray("textures", [&](const JsonObject& object) {
				return GltfTexture{ object.GetIndex("sampler", document.Samplers.size()), object.GetIndex("source", document.Images.size()) };
			});
			document.Materials = root.ReadArray("materials", [&](const JsonObject& object) { return ReadMaterial(object, document.Textures.size()); });
			document.Meshes = root.ReadArray("meshes", [&](const JsonObject& object) {
				return GltfMesh{ object.GetString("name"), object.ReadArray("primitives", [&](const JsonObject& primitive) {
					return ReadPrimitive(primitive, document.Accessors.size(), document.Materials.size());
				}) };
			});
			if (const auto extension = root.FindExtension("KHR_lights_punctual")) document.Lights = extension->ReadArray("lights", ReadLight);
			document.Cameras = root.ReadArray("cameras", ReadCamera);
			const size_t nodeCount = root.GetArraySize("nodes");
			document.Skins = root.ReadArray("skins", [&](const JsonObject& object) {
				return ReadSkin(object, nodeCount, document.Accessors.size());
			});
			document.Nodes = root.ReadArray("nodes", [&](const JsonObject& object) {
				return ReadNode(object, nodeCount, document);
			});
			document.Animations = root.ReadArray("animations", [&](const JsonObject& object) {
				return ReadAnimation(object, document.Accessors.size(), nodeCount);
			});
			document.Scenes = root.ReadArray("scenes", [&](const JsonObject& object) { return ReadScene(object, nodeCount); });
			document.Scene = root.GetIndex("scene", document.Scenes.size());

			const std::vector<int> roots = CheckNodeTree(document);
			if (document.Scenes.empty() && !roots.empty()) document.Scenes.push_back({ "", roots });
			if (document.Scene == -1 && !document.Scenes.empty()) document.Scene = 0;
			return document;
		}

		constexpr size_t GlbHeaderSize = 12;
		constexpr size_t GlbChunkHeaderSize = 8;
		constexpr uint32_t GlbMagic = 0x46546C67;     // "glTF"
		constexpr uint32_t GlbJsonChunk = 0x4E4F534A; // "JSON"
		constexpr uint32_t GlbBinaryChunk = 0x004E4942; // "BIN"

		uint32_t ReadWord(std::span<const unsigned char> bytes, size_t offset) {
			return static_cast<uint32_t>(bytes[offset]) | static_cast<uint32_t>(bytes[offset + 1]) << 8 | static_cast<uint32_t>(bytes[offset + 2]) << 16 |
				static_cast<uint32_t>(bytes[offset + 3]) << 24;
		}

		GltfDocument ReadGlb(std::span<const unsigned char> bytes, const std::filesystem::path& directory) {
			if (bytes.size() < GlbHeaderSize) throw GltfError("the .glb header is cut short");
			const uint32_t version = ReadWord(bytes, 4), length = ReadWord(bytes, 8);
			if (version != 2) throw GltfError(std::format("the .glb is version {}; only version 2 is read", version));
			if (length > bytes.size()) throw GltfError(std::format("the .glb should be longer: {} bytes instead of {}", length, bytes.size()));

			std::span<const unsigned char> json, binary;
			size_t offset = GlbHeaderSize;
			while (offset < length) {
				if (length - offset < GlbChunkHeaderSize) throw GltfError("a chunk header of the .glb is cut short");
				const uint32_t chunkLength = ReadWord(bytes, offset), type = ReadWord(bytes, offset + 4);
				offset += GlbChunkHeaderSize;
				if (chunkLength > length - offset) throw GltfError("a chunk of the .glb reaches past the end of the file");
				const auto chunk = bytes.subspan(offset, chunkLength);
				offset += chunkLength;
				if (!json.data()) {
					if (type != GlbJsonChunk) break;
					json = chunk;
				}
				else if (type == GlbBinaryChunk && !binary.data()) {
					binary = chunk;
				}
			}
			if (!json.data()) throw GltfError("the first chunk of the .glb is not JSON");
			return ReadJson(json, directory, binary);
		}
	}

	GltfDocument GltfReader::ReadFile(const std::filesystem::path& file) {
		const std::u8string name = file.filename().u8string();
		return Read(ReadFileBytes(file, std::string(name.begin(), name.end())), file.parent_path());
	}

	GltfDocument GltfReader::Read(std::span<const unsigned char> bytes, const std::filesystem::path& directory) {
		if (bytes.empty()) throw GltfError("the file is empty");
		if (bytes.size() >= 4 && ReadWord(bytes, 0) == GlbMagic) return ReadGlb(bytes, directory);
		return ReadJson(bytes, directory, {});
	}
}
