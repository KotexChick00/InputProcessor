#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>

#include <system_error>

namespace Model {
	std::string TexturePathResolver::Resolve(const std::filesystem::path& directory, const std::string& name) {
		const std::filesystem::path original = directory / PathFromUtf8(name);
		std::error_code error;
		if (std::filesystem::exists(original, error)) return PathToUtf8(original);

		const size_t cut = name.find_last_of("/\\");
		const std::string fileName = cut == std::string::npos ? name : name.substr(cut + 1);
		for (const std::filesystem::path& candidate : { directory / PathFromUtf8(fileName), directory / "textures" / PathFromUtf8(fileName) }) {
			if (std::filesystem::exists(candidate, error)) return PathToUtf8(candidate);
		}
		return PathToUtf8(original);
	}
}
