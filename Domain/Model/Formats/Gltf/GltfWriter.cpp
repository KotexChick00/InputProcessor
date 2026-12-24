#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfWriter.hpp>

#include <glm/gtc/type_ptr.hpp>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <set>
#include <span>
#include <string_view>

namespace Model {
	namespace {
		// Mỗi byte không thuộc một ký tự UTF-8 hợp lệ thành U+FFFD: tên trong file FBX cũ có thể dùng bảng mã khác, còn JSON chỉ
		// nhận UTF-8.
		std::string ToValidUtf8(std::string_view text) {
			const auto byteAt = [&](size_t i) { return static_cast<unsigned char>(text[i]); };
			std::string result;
			result.reserve(text.size());
			for (size_t i = 0; i < text.size();) {
				const unsigned char lead = byteAt(i);
				size_t length = 0; // 0: byte này không bắt đầu một ký tự
				if (lead < 0x80) length = 1;
				else if (lead >= 0xC2 && lead < 0xE0) length = 2;
				else if (lead >= 0xE0 && lead < 0xF0) length = 3;
				else if (lead >= 0xF0 && lead < 0xF5) length = 4;
				bool valid = length > 0 && length <= text.size() - i;
				for (size_t k = 1; valid && k < length; ++k) valid = (byteAt(i + k) & 0xC0) == 0x80;
				if (valid && length > 2) { // dạng dài hơn cần thiết, surrogate, quá U+10FFFF
					const unsigned char second = byteAt(i + 1);
					valid = !(lead == 0xE0 && second < 0xA0) && !(lead == 0xED && second >= 0xA0) && !(lead == 0xF0 && second < 0x90) && !(lead == 0xF4 && second >= 0x90);
				}
				if (valid) result.append(text.substr(i, length));
				else result += "\xEF\xBF\xBD";
				i += valid ? length : 1;
			}
			return result;
		}

		// TWriter: rapidjson::Writer hoặc PrettyWriter (hai lớp này không có hàm ảo chung).
		template <typename TWriter>
		class DocumentWriter {
		public:
			DocumentWriter(TWriter& writer, const GltfDocument& document, bool binary) : mWriter(writer), mDocument(document), mBinary(binary) {}

			void Write() {
				mWriter.StartObject();
				Object("asset", [&] {
					Text("version", "2.0");
					Text("generator", "InputProcessor");
				});
				Strings("extensionsUsed", GetUsedExtensions());
				Strings("extensionsRequired", mDocument.ExtensionsRequired);
				Index("scene", mDocument.Scene);
				Array("scenes", mDocument.Scenes, [&](const GltfScene& scene) {
					Text("name", scene.Name);
					Integers("nodes", scene.Nodes);
				});
				Array("nodes", mDocument.Nodes, [&](const GltfNode& node) { WriteNode(node); });
				Array("meshes", mDocument.Meshes, [&](const GltfMesh& mesh) {
					Text("name", mesh.Name);
					Array("primitives", mesh.Primitives, [&](const GltfPrimitive& primitive) { WritePrimitive(primitive); });
				});
				Array("materials", mDocument.Materials, [&](const GltfMaterial& material) { WriteMaterial(material); });
				Array("textures", mDocument.Textures, [&](const GltfTexture& texture) {
					Index("sampler", texture.Sampler);
					Index("source", texture.Source);
				});
				Array("samplers", mDocument.Samplers, [&](const GltfSampler& sampler) {
					Integer("magFilter", sampler.MagFilter, 0);
					Integer("minFilter", sampler.MinFilter, 0);
					Integer("wrapS", sampler.WrapS, 10497);
					Integer("wrapT", sampler.WrapT, 10497);
				});
				Array("images", mDocument.Images, [&](const GltfImage& image) {
					Text("name", image.Name);
					Text("uri", image.Uri);
					Text("mimeType", image.MimeType);
					Index("bufferView", image.BufferView);
				});
				Array("skins", mDocument.Skins, [&](const GltfSkin& skin) {
					Text("name", skin.Name);
					Integers("joints", skin.Joints);
					Index("inverseBindMatrices", skin.InverseBindMatrices);
					Index("skeleton", skin.Skeleton);
				});
				Array("cameras", mDocument.Cameras, [&](const GltfCamera& camera) { WriteCamera(camera); });
				Array("animations", mDocument.Animations, [&](const GltfAnimation& animation) {
					WriteAnimation(animation);
				});
				Array("accessors", mDocument.Accessors, [&](const GltfAccessor& accessor) { WriteAccessor(accessor); });
				Array("bufferViews", mDocument.BufferViews, [&](const GltfBufferView& view) {
					Index("buffer", view.Buffer);
					Unsigned("byteOffset", view.ByteOffset);
					mWriter.Key("byteLength");
					mWriter.Uint64(view.ByteLength);
					Unsigned("byteStride", view.ByteStride);
					Integer("target", view.Target, 0);
				});
				Array("buffers", mDocument.Buffers, [&](const GltfBuffer& buffer) {
					const bool isBinaryChunk = mBinary && &buffer == mDocument.Buffers.data();
					if (!isBinaryChunk) Text("uri", buffer.Uri);
					mWriter.Key("byteLength");
					mWriter.Uint64(buffer.ByteLength);
				});
				if (!mDocument.Lights.empty()) {
					Extension("KHR_lights_punctual", [&] { Array("lights", mDocument.Lights, [&](const GltfLight& light) { WriteLight(light); }); });
				}
				mWriter.EndObject();
			}

		private:
			std::vector<std::string> GetUsedExtensions() const {
				std::set<std::string> used(mDocument.ExtensionsRequired.begin(), mDocument.ExtensionsRequired.end());
				if (!mDocument.Lights.empty()) used.insert("KHR_lights_punctual");
				for (const GltfNode& node : mDocument.Nodes) {
					if (!node.IsVisible) used.insert("KHR_node_visibility");
				}
				const auto addTransform = [&](std::initializer_list<const GltfTextureInfo*> textures) {
					for (const GltfTextureInfo* texture : textures) if (texture->Index >= 0 && texture->Transform) used.insert("KHR_texture_transform");
				};
				for (const GltfMaterial& material : mDocument.Materials) {
					addTransform({ &material.BaseColorTexture, &material.MetallicRoughnessTexture, &material.NormalTexture, &material.OcclusionTexture, &material.EmissiveTexture });
					if (material.Phong)
						addTransform({ &material.Phong->SpecularTexture, &material.Phong->EmissiveTexture });
					if (material.EmissiveStrength != 1.0f) used.insert("KHR_materials_emissive_strength");
					if (material.IsUnlit) used.insert("KHR_materials_unlit");
					if (!material.SpecularGlossiness) continue;
					used.insert("KHR_materials_pbrSpecularGlossiness");
					addTransform({ &material.SpecularGlossiness->DiffuseTexture, &material.SpecularGlossiness->SpecularGlossinessTexture });
				}
				return { used.begin(), used.end() };
			}

			void WriteNode(const GltfNode& node) {
				Text("name", node.Name);
				Integers("children", node.Children);
				Index("mesh", node.Mesh);
				Index("camera", node.Camera);
				Index("skin", node.Skin);
				if (node.Matrix) Floats("matrix", { glm::value_ptr(*node.Matrix), 16 });
				if (node.Translation != glm::vec3(0.0f)) Vector("translation", node.Translation);
				if (node.Rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) Vector("rotation", glm::vec4(node.Rotation.x, node.Rotation.y, node.Rotation.z, node.Rotation.w));
				if (node.Scale != glm::vec3(1.0f)) Vector("scale", node.Scale);
				if (node.Light >= 0 || !node.IsVisible) {
					Object("extensions", [&] {
						if (node.Light >= 0) Object("KHR_lights_punctual", [&] { Index("light", node.Light); });
						if (!node.IsVisible) Object("KHR_node_visibility", [&] { Bool("visible", false); });
					});
				}
				if (node.CastMeshShadows || node.CastLightShadows) {
					OwnExtras([&] {
						Object("castShadows", [&] {
							if (node.CastMeshShadows) Bool("mesh", *node.CastMeshShadows);
							if (node.CastLightShadows) Bool("light", *node.CastLightShadows);
						});
					});
				}
			}

			void WritePrimitive(const GltfPrimitive& primitive) {
				Object("attributes", [&] {
					for (const auto& [name, accessor] : primitive.Attributes) Index(name.c_str(), accessor);
				});
				Index("indices", primitive.Indices);
				Index("material", primitive.Material);
				Integer("mode", static_cast<int>(primitive.Mode), static_cast<int>(GltfPrimitiveMode::Triangles));
			}

			void WriteAccessor(const GltfAccessor& accessor) {
				static constexpr std::array<const char*, 7> Types{ "SCALAR", "VEC2", "VEC3", "VEC4", "MAT2", "MAT3", "MAT4" };
				Index("bufferView", accessor.BufferView);
				Unsigned("byteOffset", accessor.ByteOffset);
				Integer("componentType", static_cast<int>(accessor.ComponentType), 0);
				if (accessor.Normalized) Bool("normalized", true);
				mWriter.Key("count");
				mWriter.Uint64(accessor.Count);
				Text("type", Types.at(static_cast<size_t>(accessor.Type)));
				if (!accessor.Min.empty()) Floats("min", std::span<const double>(accessor.Min));
				if (!accessor.Max.empty()) Floats("max", std::span<const double>(accessor.Max));
			}

			void WriteTexture(const char* key, const GltfTextureInfo& info, const char* scaleKey = "scale") {
				if (info.Index < 0) return;
				Object(key, [&] {
					Index("index", info.Index);
					Integer("texCoord", info.TexCoord, 0);
					Float(scaleKey, info.Scale, 1.0f);
					if (!info.Transform) return;
					Extension("KHR_texture_transform", [&] {
						if (info.Transform->Offset != glm::vec2(0.0f)) Vector("offset", info.Transform->Offset);
						Float("rotation", info.Transform->Rotation, 0.0f);
						if (info.Transform->Scale != glm::vec2(1.0f)) Vector("scale", info.Transform->Scale);
						if (info.Transform->TexCoord) Index("texCoord", *info.Transform->TexCoord);
					});
				});
			}

			void WriteMaterial(const GltfMaterial& material) {
				static constexpr std::array<const char*, 3> AlphaModes{ "OPAQUE", "MASK", "BLEND" };
				Text("name", material.Name);
				if (material.HasMetallicRoughness) {
					Object("pbrMetallicRoughness", [&] {
						if (material.BaseColorFactor != glm::vec4(1.0f)) Vector("baseColorFactor", material.BaseColorFactor);
						WriteTexture("baseColorTexture", material.BaseColorTexture);
						Float("metallicFactor", material.MetallicFactor, 1.0f);
						Float("roughnessFactor", material.RoughnessFactor, 1.0f);
						WriteTexture("metallicRoughnessTexture", material.MetallicRoughnessTexture);
					});
				}
				WriteTexture("normalTexture", material.NormalTexture);
				WriteTexture("occlusionTexture", material.OcclusionTexture, "strength");
				WriteTexture("emissiveTexture", material.EmissiveTexture);
				if (material.EmissiveFactor != glm::vec3(0.0f)) Vector("emissiveFactor", material.EmissiveFactor);
				if (material.Alpha != GltfAlphaMode::Opaque) Text("alphaMode", AlphaModes.at(static_cast<size_t>(material.Alpha)));
				Float("alphaCutoff", material.AlphaCutoff, 0.5f);
				if (material.DoubleSided) Bool("doubleSided", true);
				WriteMaterialExtensions(material);
				if (material.Phong) {
					// Ghi cả giá trị mặc định: mặc định này là của engine, không phải của đặc tả, nên có thể đổi sau này.
					OwnExtras([&] {
						Vector("ambient", material.Phong->Ambient);
						Vector("specular", material.Phong->Specular);
						mWriter.Key("shininess");
						Number(material.Phong->Shininess);
						WriteTexture("specularTexture", material.Phong->SpecularTexture);
						Vector("emissive", material.Phong->Emissive);
						WriteTexture("emissiveTexture", material.Phong->EmissiveTexture);
					});
				}
			}

			// Mọi extension của một vật liệu nằm trong cùng một khối.
			void WriteMaterialExtensions(const GltfMaterial& material) {
				if (material.EmissiveStrength == 1.0f && !material.IsUnlit && !material.SpecularGlossiness) return;
				Object("extensions", [&] {
					if (material.EmissiveStrength != 1.0f) {
						Object("KHR_materials_emissive_strength", [&] {
							Float("emissiveStrength", material.EmissiveStrength);
						});
					}
					if (material.IsUnlit) Object("KHR_materials_unlit", [] {});
					if (!material.SpecularGlossiness) return;
					const GltfSpecularGlossiness& source = *material.SpecularGlossiness;
					Object("KHR_materials_pbrSpecularGlossiness", [&] {
						if (source.DiffuseFactor != glm::vec4(1.0f)) Vector("diffuseFactor", source.DiffuseFactor);
						WriteTexture("diffuseTexture", source.DiffuseTexture);
						if (source.SpecularFactor != glm::vec3(1.0f)) Vector("specularFactor", source.SpecularFactor);
						Float("glossinessFactor", source.GlossinessFactor, 1.0f);
						WriteTexture("specularGlossinessTexture", source.SpecularGlossinessTexture);
					});
				});
			}

			void WriteCamera(const GltfCamera& camera) {
				const bool isPerspective = camera.Type == GltfCameraType::Perspective;
				const char* type = isPerspective ? "perspective" : "orthographic";
				Text("name", camera.Name);
				Text("type", type);
				Object(type, [&] {
					if (isPerspective) {
						if (camera.AspectRatio) Float("aspectRatio", *camera.AspectRatio);
						Float("yfov", camera.YFov);
					} else {
						Float("xmag", camera.XMag);
						Float("ymag", camera.YMag);
					}
					if (camera.ZFar) Float("zfar", *camera.ZFar);
					Float("znear", camera.ZNear);
				});
				if (camera.Exposure == 0.0f && !camera.HasFixedAspectRatio) return;
				OwnExtras([&] {
					Float("exposure", camera.Exposure, 0.0f);
					if (camera.HasFixedAspectRatio) Bool("fixedAspectRatio", true);
				});
			}

			void WriteAnimation(const GltfAnimation& animation) {
				static constexpr std::array<const char*, 3> Interpolations{ "LINEAR", "STEP", "CUBICSPLINE" };
				static constexpr std::array<const char*, 5> Paths{
					"translation", "rotation", "scale", "weights", "pointer"
				};
				static constexpr std::array<const char*, 3> WrapModes{ "loop", "once", "pingPong" };
				Text("name", animation.Name);
				Array("channels", animation.Channels, [&](const GltfAnimationChannel& channel) {
					Index("sampler", channel.Sampler);
					Object("target", [&] {
						Index("node", channel.Node);
						Text("path", Paths.at(static_cast<size_t>(channel.Path)));
					});
				});
				Array("samplers", animation.Samplers, [&](const GltfAnimationSampler& sampler) {
					Index("input", sampler.Input);
					Index("output", sampler.Output);
					if (sampler.Interpolation != GltfInterpolation::Linear) {
						Text("interpolation", Interpolations.at(static_cast<size_t>(sampler.Interpolation)));
					}
				});
				if (animation.Wrap != GltfAnimationWrap::Loop) {
					OwnExtras([&] { Text("wrapMode", WrapModes.at(static_cast<size_t>(animation.Wrap))); });
				}
			}

			void WriteLight(const GltfLight& light) {
				static constexpr std::array<const char*, 3> Types{ "directional", "point", "spot" };
				Text("name", light.Name);
				Text("type", Types.at(static_cast<size_t>(light.Type)));
				if (light.Color != glm::vec3(1.0f)) Vector("color", light.Color);
				Float("intensity", light.Intensity, 1.0f);
				if (light.Range) {
					mWriter.Key("range");
					Number(*light.Range);
				}
				if (light.Type != GltfLightType::Spot) return;
				Object("spot", [&] { // bắt buộc có với đèn spot, dù rỗng
					Float("innerConeAngle", light.InnerConeAngle, GltfLight().InnerConeAngle);
					Float("outerConeAngle", light.OuterConeAngle, GltfLight().OuterConeAngle);
				});
			}

			// --- Các kiểu giá trị ---

			// Dạng ngắn nhất đọc lại ra đúng số đó, không phụ thuộc locale.
			template <typename T>
			void Number(T value) {
				std::array<char, 32> text{};
				const auto end = std::to_chars(text.data(), text.data() + text.size(), value).ptr;
				mWriter.RawValue(text.data(), static_cast<size_t>(end - text.data()), rapidjson::kNumberType);
			}

			void String(std::string_view text) {
				const std::string valid = ToValidUtf8(text);
				mWriter.String(valid.data(), static_cast<rapidjson::SizeType>(valid.size()));
			}

			template <typename T>
			void Floats(const char* key, std::span<const T> values) {
				mWriter.Key(key);
				mWriter.StartArray();
				for (const T value : values) Number(value);
				mWriter.EndArray();
			}
			void Floats(const char* key, std::span<const float> values) { Floats<float>(key, values); }

			template <typename TVector>
			void Vector(const char* key, const TVector& vector) { Floats(key, { glm::value_ptr(vector), static_cast<size_t>(TVector::length()) }); }

			void Float(const char* key, float value) {
				mWriter.Key(key);
				Number(value);
			}
			void Float(const char* key, float value, float defaultValue) {
				if (value != defaultValue) Float(key, value);
			}

			void Integer(const char* key, int value, int defaultValue) {
				if (value == defaultValue) return;
				mWriter.Key(key);
				mWriter.Int(value);
			}

			void Index(const char* key, int value) { Integer(key, value, -1); }

			void Unsigned(const char* key, uint64_t value) {
				if (value == 0) return;
				mWriter.Key(key);
				mWriter.Uint64(value);
			}

			void Bool(const char* key, bool value) {
				mWriter.Key(key);
				mWriter.Bool(value);
			}

			void Text(const char* key, std::string_view text) {
				if (text.empty()) return;
				mWriter.Key(key);
				String(text);
			}

			void Integers(const char* key, const std::vector<int>& values) {
				if (values.empty()) return;
				mWriter.Key(key);
				mWriter.StartArray();
				for (const int value : values) mWriter.Int(value);
				mWriter.EndArray();
			}

			void Strings(const char* key, const std::vector<std::string>& values) {
				if (values.empty()) return;
				mWriter.Key(key);
				mWriter.StartArray();
				for (const std::string& value : values) String(value);
				mWriter.EndArray();
			}

			// Mảng object; mảng rỗng thì không ghi (đặc tả cấm).
			template <typename T, typename TWrite>
			void Array(const char* key, const std::vector<T>& values, TWrite write) {
				if (values.empty()) return;
				mWriter.Key(key);
				mWriter.StartArray();
				for (const T& value : values) {
					mWriter.StartObject();
					write(value);
					mWriter.EndObject();
				}
				mWriter.EndArray();
			}

			template <typename TWrite>
			void Object(const char* key, TWrite write) {
				mWriter.Key(key);
				mWriter.StartObject();
				write();
				mWriter.EndObject();
			}

			template <typename TWrite>
			void Extension(const char* name, TWrite write) {
				Object("extensions", [&] { Object(name, write); });
			}

			template <typename TWrite>
			void OwnExtras(TWrite write) {
				Object("extras", [&] { Object("InputProcessor", write); });
			}

			TWriter& mWriter;
			const GltfDocument& mDocument;
			bool mBinary;
		};

		void AppendWord(std::vector<unsigned char>& bytes, uint32_t word) {
			for (int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<unsigned char>(word >> shift));
		}

		size_t AlignToWord(size_t size) { return (size + 3) / 4 * 4; }
	}

	std::string GltfWriter::WriteJson(const GltfDocument& document) {
		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.SetIndent('\t', 1);
		writer.SetFormatOptions(rapidjson::kFormatSingleLineArray);
		DocumentWriter(writer, document, false).Write();
		return { buffer.GetString(), buffer.GetSize() };
	}

	std::vector<unsigned char> GltfWriter::WriteGlb(const GltfDocument& document) {
		rapidjson::StringBuffer json;
		rapidjson::Writer<rapidjson::StringBuffer> writer(json);
		DocumentWriter(writer, document, true).Write();

		constexpr size_t HeaderSize = 12, ChunkHeaderSize = 8;
		const std::span<const unsigned char> binary = document.Buffers.empty() ? std::span<const unsigned char>() : std::span(document.Buffers[0].Data);
		const size_t jsonSize = AlignToWord(json.GetSize()), binarySize = AlignToWord(binary.size());
		const size_t size = HeaderSize + ChunkHeaderSize + jsonSize + (binary.empty() ? 0 : ChunkHeaderSize + binarySize);
		if (size > std::numeric_limits<uint32_t>::max()) throw GltfError("it needs more than 4 GB, the most a .glb can hold");

		std::vector<unsigned char> bytes;
		bytes.reserve(size);
		AppendWord(bytes, 0x46546C67); // "glTF"
		AppendWord(bytes, 2);
		AppendWord(bytes, static_cast<uint32_t>(size));
		AppendWord(bytes, static_cast<uint32_t>(jsonSize));
		AppendWord(bytes, 0x4E4F534A); // "JSON"
		bytes.insert(bytes.end(), json.GetString(), json.GetString() + json.GetSize());
		bytes.resize(HeaderSize + ChunkHeaderSize + jsonSize, ' ');
		if (!binary.empty()) {
			AppendWord(bytes, static_cast<uint32_t>(binarySize));
			AppendWord(bytes, 0x004E4942); // "BIN"
			bytes.insert(bytes.end(), binary.begin(), binary.end());
			bytes.resize(size, 0);
		}
		return bytes;
	}
}
