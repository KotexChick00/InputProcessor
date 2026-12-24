#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

// Nội dung một file glTF 2.0, đúng theo cấu trúc JSON của đặc tả và không biết gì về engine.
// Chỉ số trỏ tới phần tử khác là int, -1 nghĩa là file không nêu. Giá trị khởi tạo là mặc định của đặc tả.
namespace Model {
	enum class GltfComponentType {
		Byte = 5120,
		UnsignedByte = 5121,
		Short = 5122,
		UnsignedShort = 5123,
		UnsignedInt = 5125,
		Float = 5126
	};

	enum class GltfAccessorType { Scalar, Vec2, Vec3, Vec4, Mat2, Mat3, Mat4 };

	enum class GltfPrimitiveMode { Points, Lines, LineLoop, LineStrip, Triangles, TriangleStrip, TriangleFan };

	enum class GltfAlphaMode { Opaque, Mask, Blend };

	enum class GltfLightType { Directional, Point, Spot };

	struct GltfScene {
		std::string Name;
		std::vector<int> Nodes; // các node gốc

		bool operator==(const GltfScene&) const = default;
	};

	struct GltfNode {
		std::string Name;
		std::vector<int> Children;
		int Mesh = -1;
		int Light = -1;                  // KHR_lights_punctual
		int Camera = -1;
		int Skin = -1;
		bool IsVisible = true;           // KHR_node_visibility; false ẩn cả các node con
		std::optional<glm::mat4> Matrix; // có thì thay cho Translation, Rotation, Scale
		glm::vec3 Translation{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 Scale{ 1.0f };
		// extras.InputProcessor.castShadows
		std::optional<bool> CastMeshShadows;
		std::optional<bool> CastLightShadows;

		bool operator==(const GltfNode&) const = default;
	};

	struct GltfSkin {
		std::string Name;
		std::vector<int> Joints;      // các node làm khớp, không trùng nhau
		int InverseBindMatrices = -1; // accessor MAT4; không có: mọi ma trận là đơn vị
		int Skeleton = -1;            // node gốc của khung xương

		bool operator==(const GltfSkin&) const = default;
	};

	struct GltfPrimitive {
		std::map<std::string, int> Attributes; // tên (POSITION, NORMAL...) -> accessor
		int Indices = -1;
		int Material = -1;
		GltfPrimitiveMode Mode = GltfPrimitiveMode::Triangles;
		bool HasMorphTargets = false;

		bool operator==(const GltfPrimitive&) const = default;
	};

	struct GltfMesh {
		std::string Name;
		std::vector<GltfPrimitive> Primitives;

		bool operator==(const GltfMesh&) const = default;
	};

	// Các phần tử của accessor được thay giá trị: Count chỉ số tăng dần và Count giá trị, mỗi loại ở một bufferView.
	struct GltfSparse {
		uint64_t Count = 0;
		int IndicesBufferView = -1;
		uint64_t IndicesByteOffset = 0;
		GltfComponentType IndicesType = GltfComponentType::UnsignedInt;
		int ValuesBufferView = -1;
		uint64_t ValuesByteOffset = 0;

		bool operator==(const GltfSparse&) const = default;
	};

	struct GltfAccessor {
		int BufferView = -1; // không có: mọi phần tử bằng 0
		uint64_t ByteOffset = 0;
		GltfComponentType ComponentType = GltfComponentType::Float;
		bool Normalized = false;
		uint64_t Count = 0;
		GltfAccessorType Type = GltfAccessorType::Scalar;
		std::optional<GltfSparse> Sparse;
		std::vector<double> Min, Max;

		bool operator==(const GltfAccessor&) const = default;
	};

	struct GltfBufferView {
		int Buffer = -1;
		uint64_t ByteOffset = 0;
		uint64_t ByteLength = 0;
		uint64_t ByteStride = 0; // 0: các phần tử nằm sát nhau
		int Target = 0;          // 34962 đỉnh, 34963 chỉ số, 0 không nêu

		bool operator==(const GltfBufferView&) const = default;
	};

	struct GltfBuffer {
		std::string Uri;
		uint64_t ByteLength = 0;
		std::vector<unsigned char> Data; // ByteLength byte; rỗng khi file không nói dữ liệu nằm ở đâu

		bool operator==(const GltfBuffer&) const = default;
	};

	// KHR_texture_transform
	struct GltfTextureTransform {
		glm::vec2 Offset{ 0.0f };
		float Rotation = 0.0f; // radian
		glm::vec2 Scale{ 1.0f };
		std::optional<int> TexCoord; // thay cho TexCoord của GltfTextureInfo

		bool operator==(const GltfTextureTransform&) const = default;
	};

	struct GltfTextureInfo {
		int Index = -1;
		int TexCoord = 0;
		float Scale = 1.0f; // scale của normalTexture, strength của occlusionTexture
		std::optional<GltfTextureTransform> Transform;

		bool operator==(const GltfTextureInfo&) const = default;
	};

	// KHR_materials_pbrSpecularGlossiness
	struct GltfSpecularGlossiness {
		glm::vec4 DiffuseFactor{ 1.0f };
		glm::vec3 SpecularFactor{ 1.0f };
		float GlossinessFactor = 1.0f;
		GltfTextureInfo DiffuseTexture;
		GltfTextureInfo SpecularGlossinessTexture;

		bool operator==(const GltfSpecularGlossiness&) const = default;
	};

	// extras.InputProcessor của material: các giá trị Phong mà glTF không có chỗ chứa. Mặc định như ImportedMaterial.
	// Vật liệu có khối này là vật liệu Phong của engine; metallic và roughness của nó chỉ để trình xem khác dùng.
	struct GltfPhongExtras {
		glm::vec3 Ambient{ 1.0f };
		glm::vec3 Specular{ 0.3f };
		float Shininess = 32.0f;
		GltfTextureInfo SpecularTexture;
		glm::vec3 Emissive{ 0.0f }; // đã mã hóa gamma như PhongMaterialData
		GltfTextureInfo EmissiveTexture;

		bool operator==(const GltfPhongExtras&) const = default;
	};

	struct GltfMaterial {
		std::string Name;
		bool HasMetallicRoughness = false; // file có khối pbrMetallicRoughness
		glm::vec4 BaseColorFactor{ 1.0f };
		float MetallicFactor = 1.0f;
		float RoughnessFactor = 1.0f;
		GltfTextureInfo BaseColorTexture;
		GltfTextureInfo MetallicRoughnessTexture;
		GltfTextureInfo NormalTexture;
		GltfTextureInfo OcclusionTexture;
		GltfTextureInfo EmissiveTexture;
		glm::vec3 EmissiveFactor{ 0.0f };
		float EmissiveStrength = 1.0f; // KHR_materials_emissive_strength: nhân với EmissiveFactor
		bool IsUnlit = false; // KHR_materials_unlit
		GltfAlphaMode Alpha = GltfAlphaMode::Opaque;
		float AlphaCutoff = 0.5f;
		bool DoubleSided = false;
		std::optional<GltfSpecularGlossiness> SpecularGlossiness;
		std::optional<GltfPhongExtras> Phong;

		bool operator==(const GltfMaterial&) const = default;
	};

	struct GltfTexture {
		int Sampler = -1;
		int Source = -1; // ảnh; -1 khi ảnh chỉ có trong một extension

		bool operator==(const GltfTexture&) const = default;
	};

	// Các giá trị là hằng số OpenGL như trong file.
	struct GltfSampler {
		int MagFilter = 0; // 0: file không nêu
		int MinFilter = 0;
		int WrapS = 10497; // REPEAT
		int WrapT = 10497;

		bool operator==(const GltfSampler&) const = default;
	};

	struct GltfImage {
		std::string Name;
		std::string Uri; // rỗng khi ảnh nằm trong BufferView
		std::string MimeType;
		int BufferView = -1;

		bool operator==(const GltfImage&) const = default;
	};

	// KHR_lights_punctual: candela cho point và spot, lux cho directional; mét; radian (nửa góc).
	struct GltfLight {
		std::string Name;
		GltfLightType Type = GltfLightType::Directional;
		glm::vec3 Color{ 1.0f };
		float Intensity = 1.0f;
		std::optional<float> Range; // không có: không giới hạn
		float InnerConeAngle = 0.0f;
		float OuterConeAngle = 0.785398163f; // pi / 4

		bool operator==(const GltfLight&) const = default;
	};

	enum class GltfCameraType {
		Perspective,
		Orthographic
	};

	struct GltfCamera {
		std::string Name;
		GltfCameraType Type = GltfCameraType::Perspective;
		float YFov = 0.0f; // góc nhìn dọc (radian), chỉ Perspective
		std::optional<float> AspectRatio; // rộng / cao, chỉ Perspective
		float XMag = 0.0f; // nửa chiều rộng và nửa chiều cao (mét), chỉ Orthographic
		float YMag = 0.0f;
		float ZNear = 0.0f; // mét
		std::optional<float> ZFar; // mét; Perspective không có: xa vô hạn
		// extras.InputProcessor
		float Exposure = 0.0f; // EV
		bool HasFixedAspectRatio = false;

		bool operator==(const GltfCamera&) const = default;
	};

	enum class GltfInterpolation {
		Linear,
		Step,
		CubicSpline
	};

	// Other: chuỗi chỉ một extension mới hiểu ("pointer" của KHR_animation_pointer).
	enum class GltfAnimationPath {
		Translation,
		Rotation,
		Scale,
		Weights,
		Other
	};

	struct GltfAnimationSampler {
		int Input = -1;  // accessor thời gian (giây)
		int Output = -1; // accessor giá trị
		GltfInterpolation Interpolation = GltfInterpolation::Linear;

		bool operator==(const GltfAnimationSampler&) const = default;
	};

	struct GltfAnimationChannel {
		int Sampler = -1; // trong Samplers của cùng animation
		int Node = -1;
		GltfAnimationPath Path = GltfAnimationPath::Translation;

		bool operator==(const GltfAnimationChannel&) const = default;
	};

	// extras.InputProcessor.wrapMode: glTF để chương trình phát tự chọn.
	enum class GltfAnimationWrap {
		Loop,
		Once,
		PingPong
	};

	struct GltfAnimation {
		std::string Name;
		GltfAnimationWrap Wrap = GltfAnimationWrap::Loop;
		std::vector<GltfAnimationChannel> Channels;
		std::vector<GltfAnimationSampler> Samplers;

		bool operator==(const GltfAnimation&) const = default;
	};

	struct GltfDocument {
		int Scene = -1; // -1 chỉ khi file không có node nào
		std::vector<GltfScene> Scenes;
		std::vector<GltfNode> Nodes;
		std::vector<GltfMesh> Meshes;
		std::vector<GltfAccessor> Accessors;
		std::vector<GltfBufferView> BufferViews;
		std::vector<GltfBuffer> Buffers;
		std::vector<GltfMaterial> Materials;
		std::vector<GltfTexture> Textures;
		std::vector<GltfSampler> Samplers;
		std::vector<GltfImage> Images;
		std::vector<GltfLight> Lights;
		std::vector<GltfCamera> Cameras;
		std::vector<GltfAnimation> Animations;
		std::vector<GltfSkin> Skins;
		std::vector<std::string> ExtensionsUsed;
		std::vector<std::string> ExtensionsRequired;

		bool operator==(const GltfDocument&) const = default;
	};
}
