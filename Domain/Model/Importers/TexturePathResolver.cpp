#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>

#include <string>
#include <system_error>

namespace Model {
	namespace {
		// Windows ném lỗi khi name không phải UTF-8. Bảng mã ANSI của máy này không chắc là của máy đã ghi file, nên dùng
		// Latin-1: đúng cho chữ có dấu Tây Âu, và byte nào cũng đổi được.
		std::filesystem::path PathFromName(const std::string& name) {
			try {
				return PathFromUtf8(name);
			} catch (const std::system_error&) {
				std::u32string characters;
				for (const char byte : name) characters.push_back(static_cast<unsigned char>(byte));
				return characters;
			}
		}
	}

	std::string TexturePathResolver::Resolve(const std::filesystem::path& directory, const std::string& name) {
		const std::filesystem::path original = directory / PathFromName(name);
		std::error_code error;
		if (std::filesystem::exists(original, error)) return PathToUtf8(original);

		const size_t cut = name.find_last_of("/\\");
		const std::string fileName = cut == std::string::npos ? name : name.substr(cut + 1);
		for (const std::filesystem::path& candidate :
			{ directory / PathFromName(fileName), directory / "textures" / PathFromName(fileName) }) {
			if (std::filesystem::exists(candidate, error)) return PathToUtf8(candidate);
		}
		return PathToUtf8(original);
	}
}
