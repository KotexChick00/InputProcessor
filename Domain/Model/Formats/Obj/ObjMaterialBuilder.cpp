#include <Model/Formats/ImageFile.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjMaterialBuilder.hpp>
#include <Model/Formats/Obj/ObjText.hpp>
#include <Model/Formats/ReadFileBytes.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <algorithm>
#include <format>
#include <iterator>
#include <system_error>

namespace Model {
	namespace {
		bool IsFile(const std::filesystem::path& path) {
			std::error_code error;
			return std::filesystem::is_regular_file(path, error);
		}

		// Hai đường dẫn chỉ cùng một file, dù viết khác (trên Windows: "MR.png" và "mr.png").
		bool IsSameFile(const std::string& first, const std::string& second) {
			std::error_code error;
			return first == second || std::filesystem::equivalent(PathFromUtf8(first), PathFromUtf8(second), error);
		}

		// Các từ của một dòng mtllib; phần trong cặp dấu nháy kép là một từ, dù có dấu cách.
		std::vector<std::string> SplitLibraryLine(std::string_view line) {
			std::vector<std::string> words;
			for (std::string_view rest = TrimObjText(line); !rest.empty(); rest = TrimObjText(rest)) {
				const size_t quote = rest.front() == '"' ? rest.find('"', 1) : std::string_view::npos;
				if (quote != std::string_view::npos && (quote + 1 == rest.size() || IsObjSpace(rest[quote + 1]))) {
					words.emplace_back(rest.substr(0, quote + 1));
					rest.remove_prefix(quote + 1);
				} else {
					words.emplace_back(NextObjWord(rest));
				}
			}
			return words;
		}

		// File mà name (như file OBJ hay MTL ghi) chỉ tới. Tên trong dấu nháy được tìm không nháy khi không có file mang
		// đúng tên đã ghi.
		std::filesystem::path FindFile(const std::filesystem::path& directory, const std::string& name) {
			std::filesystem::path file = PathFromUtf8(TexturePathResolver::Resolve(directory, name));
			if (const auto unquoted = UnquoteObjText(name); unquoted && !IsFile(file)) {
				file = PathFromUtf8(TexturePathResolver::Resolve(directory, std::string(*unquoted)));
			}
			return file;
		}

		// Windows bỏ "x/.." mà không xét x: thư mục đứng trước mỗi ".." của name phải có thật.
		bool HasRealParents(const std::filesystem::path& directory, const std::filesystem::path& name) {
			std::filesystem::path before = directory;
			std::error_code error;
			for (const std::filesystem::path& part : name) {
				if (part == ".." && !std::filesystem::is_directory(before, error)) return false;
				before /= part;
			}
			return true;
		}

		// Đuôi ".mtl", không phân biệt hoa thường.
		bool IsLibraryName(std::string_view word) {
			word = UnquoteObjText(word).value_or(word);
			constexpr std::string_view Extension = ".mtl";
			return word.size() >= Extension.size()
				&& std::ranges::equal(
					word.substr(word.size() - Extension.size()), Extension, [](char left, char right) {
						return (left >= 'A' && left <= 'Z' ? left - 'A' + 'a' : left) == right;
					}
				);
		}
	}

	ObjMaterialBuilder::ObjMaterialBuilder(
		const ObjDocument& document,
		std::filesystem::path directory,
		const std::string& stem,
		CoreEngine::BaseResourceManager* resources,
		ImportedScene& result
	)
		: mDocument(document)
		, mDirectory(std::move(directory))
		, mResources(resources)
		, mResult(result)
		, mMaterials(document.Materials.size()) {
		ReadLibraries(stem);
		for (size_t i = 0; i < mLibrary.size(); ++i) mByName.emplace(mLibrary[i].Name, i);
	}

	const ImportedMaterial& ObjMaterialBuilder::Get(std::uint32_t index) {
		std::optional<ImportedMaterial>& material = mMaterials[index];
		if (!material) material = Build(mDocument.Materials[index]);
		return *material;
	}

	void ObjMaterialBuilder::AppendWarnings() {
		mWarned.insert(mResult.Warnings.begin(), mResult.Warnings.end()); // ObjReader có thể đã nêu cùng câu
		for (std::string& warning : mLibraryWarnings) Warn(std::move(warning));
		std::ranges::move(mWarnings, std::back_inserter(mResult.Warnings));
	}

	void ObjMaterialBuilder::Warn(std::string message) {
		if (mWarned.insert(message).second) mWarnings.push_back(std::move(message));
	}

	void ObjMaterialBuilder::WarnUnreadable(const std::string& material, const std::string& path) {
		Warn(std::format("material '{}': the image '{}' can't be read", material, path));
	}

	void ObjMaterialBuilder::ReadLibraries(const std::string& stem) {
		bool isMissing = false;
		std::unordered_set<std::string> names;
		for (const std::string& line : mDocument.Libraries) {
			for (const std::string& name : LibraryNames(line)) {
				if (!names.insert(name).second || ReadLibrary(name)) continue;
				Warn(std::format("the material library '{}' is not found", NameToUtf8(name)));
				isMissing = true;
			}
		}
		// Như Assimp: file đổi tên thường vẫn có thư viện cùng tên nằm cạnh.
		if (isMissing) ReadLibrary(stem + ".mtl");
	}

	std::vector<std::string> ObjMaterialBuilder::LibraryNames(const std::string& line) const {
		std::vector<std::string> words = SplitLibraryLine(line);
		const std::filesystem::path whole = PathFromUtf8(NameToUtf8(line));
		const bool hasRealParents = HasRealParents(mDirectory, whole);
		// Có file mang đúng tên là cả dòng trong thư mục của file OBJ.
		if (words.size() <= 1 || (hasRealParents && IsFile(mDirectory / whole))) return { line };
		// Đường dẫn gãy được tìm theo tên file cuối dòng: dòng nhiều tên mà coi là một thì các tên trước mất mà
		// không có cảnh báo. Nên chỉ coi là một khi không quá một từ mang đuôi ".mtl".
		if (hasRealParents && std::ranges::count_if(words, IsLibraryName) <= 1
			&& IsFile(PathFromUtf8(TexturePathResolver::Resolve(mDirectory, line)))) {
			return { line };
		}
		return words;
	}

	bool ObjMaterialBuilder::ReadLibrary(const std::string& name) {
		const std::filesystem::path file = FindFile(mDirectory, name);
		if (!IsFile(file)) return false;
		std::error_code error;
		// Đường dẫn thật: "a.mtl", "./a.mtl" và "A.MTL" trên Windows là một file.
		const std::filesystem::path real = std::filesystem::canonical(file, error);
		if (!mReadFiles.insert(PathToUtf8(error ? file : real)).second) return true;
		std::vector<std::byte> bytes;
		try {
			bytes = ReadFileBytes(file);
		} catch (const FileError&) {
			return false;
		}
		MtlReader::Read(bytes, mLibrary, mLibraryWarnings);
		mFolders.resize(mLibrary.size(), file.parent_path());
		return true;
	}

	ImportedMaterial ObjMaterialBuilder::Build(const std::string& usedName) {
		if (usedName.empty()) return {}; // mặt không có usemtl
		const auto found = mByName.find(usedName);
		if (found == mByName.end()) {
			Warn(
				std::format(
					"the material '{}' is not in a material library, so it is the default one", NameToUtf8(usedName)
				)
			);
			return {};
		}
		const ObjMaterial& source = mLibrary[found->second];
		const std::filesystem::path& folder = mFolders[found->second];
		const std::string name = NameToUtf8(usedName);
		const bool isPbr = source.Metallic || source.MetallicMap || source.RoughnessMap;
		// PBR chiếu sáng màu tuyến tính nên ảnh màu của nó là sRGB; Phong chiếu sáng màu đã mã hóa gamma.
		const auto colorSpace = isPbr ? CoreEngine::TextureColorSpace::Srgb : CoreEngine::TextureColorSpace::Linear;

		ImportedMaterial result;
		const float transparency = source.Transparency.value_or(0.0f);
		const float alpha = std::clamp(source.Dissolve.value_or(1.0f - transparency), 0.0f, 1.0f);
		result.BaseColor = glm::vec4(source.Diffuse.value_or(glm::vec3(1.0f)), alpha);
		if (alpha < 1.0f) result.Alpha = AlphaMode::Blend;
		result.BaseColorTexture = Load(Find(source.DiffuseMap, folder), colorSpace, name);
		ReadNormalMap(source, folder, name, result);

		CoreEngine::ITexture* emissiveMap = Load(Find(source.EmissiveMap, folder), colorSpace, name);
		// Màu đen mà có map thì lấy trắng: nhân với đen thì map không còn tác dụng.
		glm::vec3 emissive = source.Emissive.value_or(glm::vec3(0.0f));
		if (emissiveMap && emissive == glm::vec3(0.0f)) emissive = glm::vec3(1.0f);

		if (isPbr) {
			ImportedPbr pbr;
			pbr.Metallic = source.Metallic.value_or(0.0f);
			pbr.Roughness = source.Roughness.value_or(1.0f);
			pbr.Emissive = emissive;
			pbr.EmissiveTexture = emissiveMap;
			ReadMetallicRoughness(source, folder, name, pbr);
			if (source.Specular || source.Shininess) {
				Warn("'Ks' and 'Ns' of a metallic-roughness material are not used");
			}
			if (mResources && source.SpecularMap) {
				Warn(std::format("material '{}' has a specular map, which is not read", name));
			}
			result.Shading = pbr;
		} else {
			ImportedPhong phong;
			phong.Emissive = emissive;
			phong.EmissiveTexture = emissiveMap;
			ReadHighlight(source, folder, name, phong);
			if (source.Roughness) {
				Warn(
					std::format(
						"material '{}' has 'Pr' but no metallic value or map, so it is a Phong material and 'Pr' is not "
						"used",
						name
					)
				);
			}
			result.Shading = phong;
		}
		return result;
	}

	void ObjMaterialBuilder::ReadHighlight(
		const ObjMaterial& source, const std::filesystem::path& folder, const std::string& name, ImportedPhong& phong
	) {
		phong.SpecularTexture = Load(Find(source.SpecularMap, folder), CoreEngine::TextureColorSpace::Linear, name);
		if (source.Specular.has_value() != source.Shininess.has_value()) {
			Warn("a material with only one of 'Ks' and 'Ns' keeps the default highlight");
		}
		if (!source.Specular || !source.Shininess) return;
		// Màu đen mà có map: file chỉ ghi map_Ks. Nhân với màu đen thì map không còn tác dụng.
		const bool isOnlyMap = phong.SpecularTexture && *source.Specular == glm::vec3(0.0f);
		if (!isOnlyMap) phong.Specular = *source.Specular;
		if (*source.Shininess > 0.0f) phong.Shininess = *source.Shininess; // 0: vệt sáng rộng khắp mặt
	}

	void ObjMaterialBuilder::ReadNormalMap(
		const ObjMaterial& source,
		const std::filesystem::path& folder,
		const std::string& name,
		ImportedMaterial& result
	) {
		std::optional<Map> normal = Find(source.NormalMap, folder);
		const std::optional<Map> bump = Find(source.BumpMap, folder);
		if (normal) {
			if (bump && bump->Path != normal->Path) {
				Warn(std::format("material '{}' has a bump map beside its normal map, which is not used", name));
			}
		} else if (bump) {
			const std::optional<bool> isGray = IsGray(bump->Path);
			if (!isGray) WarnUnreadable(name, bump->Path);
			else if (*isGray) {
				Warn(std::format("material '{}' has a bump map of heights (a gray image), which is not used", name));
			} else {
				normal = bump;
			}
		}
		result.NormalTexture = Load(normal, CoreEngine::TextureColorSpace::Linear, name);
		if (normal && result.NormalTexture) result.NormalScale = normal->BumpScale;
	}

	void ObjMaterialBuilder::ReadMetallicRoughness(
		const ObjMaterial& source, const std::filesystem::path& folder, const std::string& name, ImportedPbr& pbr
	) {
		std::optional<Map> metallic = Find(source.MetallicMap, folder);
		std::optional<Map> roughness = Find(source.RoughnessMap, folder);
		// Hai map khác cách lấy mẫu mà chỉ thành một texture.
		const auto warnSamplers = [&] {
			if (metallic && roughness && !(metallic->Sampler == roughness->Sampler)) {
				Warn(
					std::format(
						"material '{}': its metallic and roughness maps differ in '-clamp', so the one of the metallic map "
						"is used for both",
						name
					)
				);
			}
		};
		if (metallic && roughness && IsSameFile(metallic->Path, roughness->Path)) {
			// Cùng một ảnh: coi là đã ghép sẵn (roughness ở G, metallic ở B).
			warnSamplers();
			pbr.MetallicRoughnessTexture = Load(metallic, CoreEngine::TextureColorSpace::Linear, name);
			if (pbr.MetallicRoughnessTexture) pbr.Metallic = pbr.Roughness = 1.0f;
			return;
		}
		if (!metallic && !roughness) return;
		const PackedImage* packed = &Pack(metallic, roughness);
		if (packed->IsMetallicUnreadable || packed->IsRoughnessUnreadable) {
			// Bỏ ảnh không giải mã được, ghép phần còn lại.
			if (metallic && packed->IsMetallicUnreadable) {
				WarnUnreadable(name, metallic->Path);
				metallic.reset();
			}
			if (roughness && packed->IsRoughnessUnreadable) {
				WarnUnreadable(name, roughness->Path);
				roughness.reset();
			}
			if (!metallic && !roughness) return;
			packed = &Pack(metallic, roughness);
		}
		warnSamplers();
		if (!packed->Texture) {
			if (!packed->Label.empty()) {
				WarnUnreadable(name, packed->Label);
			} else { // quá lớn, hoặc không ghi được
				Warn(
					std::format(
						"material '{}': its metallic and roughness maps can't be combined into one image of at most {} "
						"pixels on a side, so they are not used",
						name,
						MetallicRoughnessPacker::MaxSize
					)
				);
			}
			return;
		}
		pbr.MetallicRoughnessTexture = packed->Texture;
		if (metallic) pbr.Metallic = 1.0f;
		if (roughness) pbr.Roughness = 1.0f;
	}

	const ObjMaterialBuilder::PackedImage& ObjMaterialBuilder::Pack(
		const std::optional<Map>& metallic, const std::optional<Map>& roughness
	) {
		const CoreEngine::TextureConfiguration sampler =
			metallic ? metallic->Sampler : roughness.value_or(Map()).Sampler;
		const auto [entry, isNew] = mPacked.try_emplace(
			{ metallic ? metallic->Path : std::string(), roughness ? roughness->Path : std::string(), sampler }
		);
		PackedImage& image = entry->second;
		if (!isNew) return image;

		const auto packed = MetallicRoughnessPacker::Pack(
			metallic ? &Bytes(metallic->Path) : nullptr, roughness ? &Bytes(roughness->Path) : nullptr
		);
		if (!packed) {
			// Chỉ giải mã lại khi ghép không được, để biết ảnh nào hỏng.
			image.IsMetallicUnreadable = metallic && !MetallicRoughnessPacker::CanRead(Bytes(metallic->Path));
			image.IsRoughnessUnreadable = roughness && !MetallicRoughnessPacker::CanRead(Bytes(roughness->Path));
			return image;
		}
		image.Label = std::format("metallic roughness image {}", mPackedCount++);
		image.Texture = mResources->CreateTextureFromMemory(
			packed->data(), static_cast<unsigned int>(packed->size()), CoreEngine::TextureColorSpace::Linear, sampler
		);
		if (image.Texture) Record(image.Texture, image.Label, packed, sampler);
		return image;
	} // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks): mResult.Textures còn giữ packed (shared_ptr)

	std::optional<ObjMaterialBuilder::Map> ObjMaterialBuilder::Find(
		const std::optional<ObjTexture>& texture, const std::filesystem::path& folder
	) const {
		if (!texture || !mResources) return std::nullopt;
		Map map;
		// Gọn "./" và "..", để một ảnh chỉ có một đường dẫn.
		map.Path = PathToUtf8(FindFile(folder, texture->File).lexically_normal());
		if (texture->Clamp) {
			map.Sampler.WrapSMethod = map.Sampler.WrapTMethod = CoreEngine::WrapMethod::ClampToEdge;
		}
		map.BumpScale = texture->BumpScale;
		return map;
	}

	CoreEngine::ITexture* ObjMaterialBuilder::Load(
		const std::optional<Map>& map, CoreEngine::TextureColorSpace colorSpace, const std::string& material
	) {
		if (!map) return nullptr;
		const auto [entry, isNew] = mLoaded.try_emplace({ map->Path, colorSpace, map->Sampler }, nullptr);
		std::error_code error;
		// Thư mục mang tên ảnh: như không có ảnh.
		if (isNew && !std::filesystem::is_directory(PathFromUtf8(map->Path), error)) {
			entry->second = mResources->CreateTexture(map->Path, colorSpace, map->Sampler);
			if (entry->second) Record(entry->second, map->Path, nullptr, map->Sampler);
		}
		if (!entry->second) WarnUnreadable(material, map->Path);
		return entry->second;
	}

	void ObjMaterialBuilder::Record(
		CoreEngine::ITexture* texture,
		const std::string& source,
		std::shared_ptr<const std::vector<unsigned char>> bytes,
		const CoreEngine::TextureConfiguration& sampler
	) {
		if (mRecorded.insert(texture).second) {
			mResult.Textures.push_back({ texture, source, std::move(bytes), sampler });
		}
	}

	const std::vector<unsigned char>& ObjMaterialBuilder::Bytes(const std::string& path) {
		const auto [entry, isNew] = mBytes.try_emplace(path);
		// Đọc một thư mục như đọc file thì trên Linux ra cỡ khổng lồ.
		if (isNew && IsFile(PathFromUtf8(path))) {
			try {
				const std::vector<std::byte> bytes = ReadFileBytes(PathFromUtf8(path));
				const auto* begin = reinterpret_cast<const unsigned char*>(bytes.data());
				entry->second.assign(begin, begin + bytes.size());
			} catch (const FileError&) {
				entry->second.clear(); // như ảnh hỏng: người gọi cảnh báo
			}
		}
		return entry->second;
	}

	std::optional<bool> ObjMaterialBuilder::IsGray(const std::string& path) {
		const auto [entry, isNew] = mIsGray.try_emplace(path);
		if (isNew) entry->second = ImageFile::IsGray(Bytes(path));
		return entry->second;
	}
}
