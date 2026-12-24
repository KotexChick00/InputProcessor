#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace Model {
	// Trên Windows, path(std::string) dùng bảng mã ANSI: đổi qua lại bằng UTF-8 để tên có tiếng Việt không bị sai.
	// Chuỗi không phải UTF-8 thì ném std::system_error. Windows ném ngay khi tạo path; POSIX giữ nguyên byte và chỉ ném
	// khi đổi bảng mã, nên đổi thử để hai bên như nhau.
	inline std::filesystem::path PathFromUtf8(std::string_view text) {
		std::filesystem::path path(std::u8string(text.begin(), text.end()));
		static_cast<void>(path.u32string());
		return path;
	}

	// Dấu ngăn thư mục là "/".
	inline std::string PathToUtf8(const std::filesystem::path& path) {
		const std::u8string text = path.generic_u8string();
		return std::string(text.begin(), text.end());
	}
}
