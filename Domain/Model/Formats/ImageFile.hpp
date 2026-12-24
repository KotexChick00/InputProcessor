#pragma once
#include <Model/ImportedScene.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Model {
	// Một ảnh ở dạng PNG hoặc JPEG.
	struct ImageFile {
		std::string Name; // tên file UTF-8, đuôi đúng với MimeType
		std::string MimeType;
		std::shared_ptr<const std::vector<unsigned char>> Bytes;

		// Đọc ảnh gốc của texture. PNG và JPEG giữ nguyên từng byte, loại khác đổi sang PNG. Ném FileError khi không đọc được.
		static ImageFile Load(const ImportedTexture& texture);

		// Ảnh xám: trung bình trên mọi điểm ảnh của (kênh lớn nhất - kênh nhỏ nhất) trong R, G, B nhỏ hơn 8. Rỗng khi
		// bytes không phải ảnh giải mã được.
		static std::optional<bool> IsGray(const std::vector<unsigned char>& bytes);
	};

	// Các ảnh sẽ ghi vào một thư mục texture (rỗng: ảnh được nhúng, không có ảnh nguồn nào phải giữ).
	class ImageFolder {
	public:
		ImageFolder(const std::filesystem::path& folder, const std::vector<ImportedTexture>& textures);

		// Ảnh trùng byte dùng lại; tên trùng (không phân biệt hoa thường), hoặc trùng ảnh nguồn khác đang ở trong thư mục,
		// được thêm _1, _2. Trả về chỉ số trong Images(). source: ImportedTexture::Source của ảnh.
		int Add(ImageFile image, const std::string& source);
		const std::vector<ImageFile>& Images() const { return mImages; }

	private:
		// Tên (qua FoldFileName) và đường dẫn các ảnh nguồn đang nằm trong thư mục ảnh. Ảnh khác không được ghi đè chúng: cảnh
		// vẫn đọc ảnh từ đó ở lần xuất sau.
		std::vector<std::pair<std::string, std::string>> mSourcesInFolder;
		std::vector<ImageFile> mImages;
	};
}
