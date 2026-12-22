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
}
