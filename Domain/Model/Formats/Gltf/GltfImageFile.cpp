#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfImageFile.hpp>
#include <Model/Utf8Path.hpp>

#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string_view>

namespace Model {
	namespace {
		using ByteVector = std::vector<unsigned char>;

		constexpr std::array<unsigned char, 8> PngSignature{ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
		constexpr std::array<unsigned char, 3> JpegSignature{ 0xFF, 0xD8, 0xFF };

		bool StartsWith(const ByteVector& bytes, std::span<const unsigned char> signature) {
			return bytes.size() >= signature.size() && std::equal(signature.begin(), signature.end(), bytes.begin());
		}

		ByteVector ConvertToPng(const ByteVector& bytes, const std::string& name) {
			int width = 0, height = 0, channels = 0;
			std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(nullptr, &stbi_image_free);
			if (!bytes.empty() && bytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
				stbi_set_flip_vertically_on_load(false); // biến toàn cục: OpenglTexture bật nó, và đặt lại trước mỗi lần nạp
				pixels.reset(stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 0));
			}
			if (!pixels) throw GltfError("the image '" + name + "' can't be read");
			ByteVector png;
			const auto append = [](void* target, void* data, int size) {
				const auto* begin = static_cast<const unsigned char*>(data);
				auto& bytes = *static_cast<ByteVector*>(target);
				bytes.insert(bytes.end(), begin, begin + size);
			};
			if (!stbi_write_png_to_func(append, &png, width, height, channels, pixels.get(), 0)) throw GltfError("the image '" + name + "' can't be converted to PNG");
			return png;
		}

		// Tên file không có đuôi. Nguồn của ảnh nhúng là một nhãn, có thể chứa ký tự mà tên file không được có.
		std::string GetStem(const ImportedTexture& texture) {
			if (!texture.EmbeddedBytes) return PathToUtf8(PathFromUtf8(texture.Source).stem());
			std::string stem = texture.Source;
			for (char& character : stem) {
				if (static_cast<unsigned char>(character) < 0x20 || std::string_view("<>:\"/\\|?*").find(character) != std::string_view::npos) character = '_';
			}
			return stem;
		}
	}

	GltfImageFile GltfImageFile::Load(const ImportedTexture& texture) {
		GltfImageFile result;
		result.Bytes = texture.EmbeddedBytes;
		if (!result.Bytes) {
			std::ifstream stream(PathFromUtf8(texture.Source), std::ios::binary);
			result.Bytes = std::make_shared<const ByteVector>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
		}
		result.Name = GetStem(texture);
		if (result.Name.empty()) result.Name = "image";
		if (StartsWith(*result.Bytes, JpegSignature)) {
			result.Name += ".jpg";
			result.MimeType = "image/jpeg";
			return result;
		}
		if (!StartsWith(*result.Bytes, PngSignature)) result.Bytes = std::make_shared<const ByteVector>(ConvertToPng(*result.Bytes, texture.Source));
		result.Name += ".png";
		result.MimeType = "image/png";
		return result;
	}
}
