#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Model {
	// URI của buffer và ảnh trong file glTF. File là dữ liệu không tin cậy, nên chỉ nhận data URI và đường dẫn tương đối.
	class GltfUri {
	public:
		static bool IsDataUri(std::string_view uri);
		// Nội dung của một data URI base64. Ném GltfError khi sai định dạng.
		static std::vector<unsigned char> DecodeData(std::string_view uri);
		// Đường dẫn tương đối (đã giải mã %xx, "\" thành "/"; được phép có ".."). nullopt khi URI có scheme hoặc ổ đĩa, là
		// đường dẫn tuyệt đối hay đường dẫn mạng (Windows gửi thông tin đăng nhập khi mở "\\máy\..."), hoặc không hợp lệ.
		static std::optional<std::filesystem::path> ToRelativePath(std::string_view uri);
		// Mã hoá một đường dẫn tương đối UTF-8 (dấu "/") thành URI.
		static std::string Encode(std::string_view utf8Path);
	};
}
