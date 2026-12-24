#include "MetallicRoughnessPacker.hpp"

// Phần hiện thực của stb_image ở OpenglTexture.cpp, của stb_image_write ở GltfImageFile.cpp.
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <limits>

namespace Model {
	namespace {
		using ByteVector = std::vector<unsigned char>;

		struct GrayImage {
			std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> Pixels{ nullptr, &stbi_image_free };
			int Width = 0, Height = 0;

			// Pixel gần (x, y) nhất khi ảnh này được kéo ra width x height; 255 khi không có ảnh.
			unsigned char Sample(int x, int y, int width, int height) const {
				if (!Pixels) return 255;
				const size_t column = (2 * static_cast<size_t>(x) + 1) * Width / (2 * static_cast<size_t>(width));
				const size_t row = (2 * static_cast<size_t>(y) + 1) * Height / (2 * static_cast<size_t>(height));
				return Pixels.get()[row * Width + column];
			}
		};

		GrayImage Decode(const ByteVector* bytes) {
			GrayImage image;
			if (!bytes || bytes->empty() || bytes->size() > static_cast<size_t>(std::numeric_limits<int>::max()))
				return image;
			int channels = 0;
			// Biến toàn cục: OpenglTexture bật nó, và đặt lại trước mỗi lần nạp.
			stbi_set_flip_vertically_on_load(false);
			image.Pixels.reset(stbi_load_from_memory(
				bytes->data(), static_cast<int>(bytes->size()), &image.Width, &image.Height, &channels, 1
			));
			return image;
		}
	}

	bool MetallicRoughnessPacker::CanRead(const std::vector<unsigned char>& bytes) {
		return Decode(&bytes).Pixels != nullptr;
	}

	std::shared_ptr<const std::vector<unsigned char>> MetallicRoughnessPacker::Pack(
		const std::vector<unsigned char>* metallic, const std::vector<unsigned char>* roughness
	) {
		const GrayImage metal = Decode(metallic), rough = Decode(roughness);
		if ((metallic && !metal.Pixels) || (roughness && !rough.Pixels) || (!metallic && !roughness)) return nullptr;

		const int width = std::max(metal.Width, rough.Width);
		const int height = std::max(metal.Height, rough.Height);
		if (width > MaxSize || height > MaxSize) return nullptr; // trước mọi cấp phát cho ảnh ghép
		ByteVector pixels;
		pixels.reserve(static_cast<size_t>(width) * height * 3);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				pixels.push_back(255);
				pixels.push_back(rough.Sample(x, y, width, height));
				pixels.push_back(metal.Sample(x, y, width, height));
			}
		}

		auto png = std::make_shared<ByteVector>();
		const auto append = [](void* target, void* data, int size) {
			const auto* begin = static_cast<const unsigned char*>(data);
			auto& bytes = *static_cast<ByteVector*>(target);
			bytes.insert(bytes.end(), begin, begin + size);
		};
		if (!stbi_write_png_to_func(append, png.get(), width, height, 3, pixels.data(), width * 3)) return nullptr;
		return png;
	}
}
