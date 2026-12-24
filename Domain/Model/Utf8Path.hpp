#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace Model {
	// Trên Windows, path(std::string) dùng bảng mã ANSI: đổi qua lại bằng UTF-8 để tên có tiếng Việt không bị sai.
	inline std::filesystem::path PathFromUtf8(std::string_view text) {
		return std::filesystem::path(std::u8string(text.begin(), text.end()));
	}

	// Dấu ngăn thư mục là "/".
	inline std::string PathToUtf8(const std::filesystem::path& path) {
		const std::u8string text = path.generic_u8string();
		return std::string(text.begin(), text.end());
	}

	// Tên lấy từ trong một file cũ có thể không phải UTF-8: khi đó đọc theo Latin-1 (mỗi byte một ký tự).
	inline std::string NameToUtf8(std::string_view name) {
		bool isUtf8 = true;
		for (size_t i = 0; isUtf8 && i < name.size();) {
			const auto first = static_cast<unsigned char>(name[i]);
			const size_t length = first < 0x80 ? 1 : first >= 0xC2 && first <= 0xDF ? 2
				: first >= 0xE0 && first <= 0xEF ? 3 : first >= 0xF0 && first <= 0xF4 ? 4 : 0;
			isUtf8 = length != 0 && i + length <= name.size();
			for (size_t next = 1; isUtf8 && next < length; ++next) {
				const auto byte = static_cast<unsigned char>(name[i + next]);
				// Byte thứ hai có khoảng hẹp hơn sau E0, ED, F0, F4: dạng dài thừa, surrogate, quá U+10FFFF.
				const unsigned char low = next == 1 && first == 0xE0 ? 0xA0 : next == 1 && first == 0xF0 ? 0x90 : 0x80;
				const unsigned char high = next == 1 && first == 0xED ? 0x9F : next == 1 && first == 0xF4 ? 0x8F : 0xBF;
				isUtf8 = byte >= low && byte <= high;
			}
			i += length;
		}
		if (isUtf8) return std::string(name);

		std::string result;
		for (const char character : name) {
			const auto byte = static_cast<unsigned char>(character);
			if (byte < 0x80) {
				result += character;
			} else {
				result += static_cast<char>(0xC0 | (byte >> 6));
				result += static_cast<char>(0x80 | (byte & 0x3F));
			}
		}
		return result;
	}
}
