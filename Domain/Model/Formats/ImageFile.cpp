#include <Model/Formats/ImageFile.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Utf8Path.hpp>

#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string_view>
#include <system_error>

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
				stbi_set_flip_vertically_on_load(
					false
				); // biến toàn cục: OpenglTexture bật nó, và đặt lại trước mỗi lần nạp
				pixels.reset(
					stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 0)
				);
			}
			if (!pixels) throw FileError("the image '" + name + "' can't be read");
			ByteVector png;
			const auto append = [](void* target, void* data, int size) {
				const auto* begin = static_cast<const unsigned char*>(data);
				auto& bytes = *static_cast<ByteVector*>(target);
				bytes.insert(bytes.end(), begin, begin + size);
			};
			if (!stbi_write_png_to_func(append, &png, width, height, channels, pixels.get(), 0))
				throw FileError("the image '" + name + "' can't be converted to PNG");
			return png;
		}

		// Tên file không có đuôi. Nguồn của ảnh nhúng là một nhãn, có thể chứa ký tự mà tên file không được có.
		std::string GetStem(const ImportedTexture& texture) {
			if (!texture.EmbeddedBytes) return PathToUtf8(PathFromUtf8(texture.Source).stem());
			std::string stem = texture.Source;
			for (char& character : stem) {
				if (static_cast<unsigned char>(character) < 0x20
					|| std::string_view("<>:\"/\\|?*").find(character) != std::string_view::npos)
					character = '_';
			}
			return stem;
		}

		// Hai tên file có thể là một trên Windows khi chuỗi này giống nhau. Hệ thống file so chữ hoa và thường của cả chữ ngoài
		// ASCII, nên mọi cụm chữ đó coi như giống nhau: tệ nhất là một tên được thêm số không cần thiết.
		std::string FoldFileName(const std::string& name) {
			std::string folded;
			for (const char character : name) {
				if (static_cast<unsigned char>(character) >= 0x80) {
					if (folded.empty() || folded.back() != '?') folded += '?';
				} else {
					folded +=
						character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
				}
			}
			return folded;
		}
	}

	std::optional<bool> ImageFile::IsGray(const std::vector<unsigned char>& bytes) {
		if (bytes.empty() || bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return std::nullopt;
		int width = 0, height = 0, channels = 0;
		const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
			stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 3),
			&stbi_image_free
		);
		if (!pixels) return std::nullopt;
		const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
		std::uint64_t spread = 0;
		for (size_t i = 0; i < count; ++i) {
			const stbi_uc* pixel = pixels.get() + i * 3;
			const auto [lowest, highest] = std::minmax({ pixel[0], pixel[1], pixel[2] });
			spread += static_cast<std::uint64_t>(highest - lowest);
		}
		return spread < 8 * static_cast<std::uint64_t>(count);
	}

	ImageFile ImageFile::Load(const ImportedTexture& texture) {
		ImageFile result;
		result.Bytes = texture.EmbeddedBytes;
		if (!result.Bytes) {
			std::ifstream stream(PathFromUtf8(texture.Source), std::ios::binary);
			result.Bytes = std::make_shared<const ByteVector>(
				std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()
			);
		}
		result.Name = GetStem(texture);
		if (result.Name.empty()) result.Name = "image";
		if (StartsWith(*result.Bytes, JpegSignature)) {
			result.Name += ".jpg";
			result.MimeType = "image/jpeg";
			return result;
		}
		if (!StartsWith(*result.Bytes, PngSignature))
			result.Bytes = std::make_shared<const ByteVector>(ConvertToPng(*result.Bytes, texture.Source));
		result.Name += ".png";
		result.MimeType = "image/png";
		return result;
	}

	ImageFolder::ImageFolder(const std::filesystem::path& folder, const std::vector<ImportedTexture>& textures) {
		if (folder.empty()) return;
		for (const ImportedTexture& texture : textures) {
			if (texture.EmbeddedBytes) continue;
			const std::filesystem::path source = PathFromUtf8(texture.Source);
			std::error_code error;
			if (std::filesystem::equivalent(source.parent_path(), folder, error))
				mSourcesInFolder.emplace_back(FoldFileName(PathToUtf8(source.filename())), texture.Source);
		}
	}

	int ImageFolder::Add(ImageFile image, const std::string& source) {
		for (size_t i = 0; i < mImages.size(); ++i) {
			if (*mImages[i].Bytes == *image.Bytes) return static_cast<int>(i);
		}
		const size_t dot = image.Name.rfind('.');
		const std::string stem = image.Name.substr(0, dot), extension = image.Name.substr(dot);
		const auto isTaken = [&] {
			const std::string name = FoldFileName(image.Name);
			return std::any_of(mImages.begin(), mImages.end(), [&](const ImageFile& other) {
				return FoldFileName(other.Name) == name;
			}) || std::any_of(mSourcesInFolder.begin(), mSourcesInFolder.end(), [&](const auto& other) {
				return other.first == name && other.second != source;
			});
		};
		for (int i = 1; isTaken(); ++i) image.Name = std::format("{}_{}{}", stem, i, extension);
		mImages.push_back(std::move(image));
		return static_cast<int>(mImages.size()) - 1;
	}
}
