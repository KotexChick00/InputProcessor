#include "MetallicRoughnessPacker.hpp"

// Phần hiện thực của stb_image ở OpenglTexture.cpp, của stb_image_write ở ImageFile.cpp.
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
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

		// nullptr khi không ghi được.
		std::shared_ptr<const ByteVector> EncodePng(int width, int height, int channels, const ByteVector& pixels) {
			auto png = std::make_shared<ByteVector>();
			const auto append = [](void* target, void* data, int size) {
				const auto* begin = static_cast<const unsigned char*>(data);
				auto& bytes = *static_cast<ByteVector*>(target);
				bytes.insert(bytes.end(), begin, begin + size);
			};
			if (!stbi_write_png_to_func(append, png.get(), width, height, channels, pixels.data(), width * channels))
				return nullptr;
			return png;
		}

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
		return EncodePng(width, height, 3, pixels);
	}

	std::optional<MetallicRoughnessPacker::Maps> MetallicRoughnessPacker::Split(
		const std::vector<unsigned char>& packed, float metallic, float roughness
	) {
		if (packed.empty() || packed.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return std::nullopt;
		const int length = static_cast<int>(packed.size());
		int width = 0, height = 0, channels = 0;
		// Cỡ được xem trước khi giải mã, để ảnh quá lớn không được cấp phát.
		if (!stbi_info_from_memory(packed.data(), length, &width, &height, &channels) || width > MaxSize
			|| height > MaxSize)
			return std::nullopt;
		stbi_set_flip_vertically_on_load(false); // như Decode
		const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
			stbi_load_from_memory(packed.data(), length, &width, &height, &channels, 3), &stbi_image_free
		);
		if (!pixels) return std::nullopt;

		const auto extract = [&](int channel, float factor) {
			// NaN thành 0.
			const float scale = factor > 0.0f ? std::min(factor, 1.0f) : 0.0f;
			ByteVector gray(static_cast<size_t>(width) * static_cast<size_t>(height));
			for (size_t i = 0; i < gray.size(); ++i) {
				const float value = static_cast<float>(pixels.get()[i * 3 + static_cast<size_t>(channel)]) * scale;
				gray[i] = static_cast<unsigned char>(std::lround(value));
			}
			return EncodePng(width, height, 1, gray);
		};
		Maps maps{ extract(2, metallic), extract(1, roughness) };
		if (!maps.Metallic || !maps.Roughness) return std::nullopt;
		return maps;
	}
}
