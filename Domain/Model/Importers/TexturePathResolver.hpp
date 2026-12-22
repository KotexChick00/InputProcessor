#pragma once
#include <filesystem>
#include <string>

namespace Model {
	// Tìm file ảnh mà một model trỏ tới; mọi scene importer dùng chung.
	class TexturePathResolver {
	public:
		// Đường dẫn texture trong file có thể gãy (FBX hay ghi đường dẫn tuyệt đối trên máy tác giả): thử đường dẫn
		// gốc (tương đối so với thư mục model), rồi chỉ tên file ngay cạnh model, rồi trong thư mục "textures".
		// Không file nào tồn tại thì trả về đường dẫn gốc để lời cảnh báo nêu đúng thứ file yêu cầu.
		// name và kết quả là UTF-8.
		static std::string Resolve(const std::filesystem::path& directory, const std::string& name);
	};
}
