#pragma once
#include <Model/ImportedScene.hpp>

#include <string>
#include <vector>

namespace Model {
	class ISceneExporter {
	public:
		virtual ~ISceneExporter() = default;
		// Ghi scene ra file (đường dẫn UTF-8), đè lên file đã có. false, có log, khi không ghi được; khi đó file cũ còn nguyên.
		virtual bool ExportScene(const ImportedScene& scene, const char* file) = 0;
		// Tên (UTF-8) các file và thư mục mà ExportScene ghi, hoặc có thể ghi, cạnh file (không kể file).
		virtual std::vector<std::string> GetCompanionNames(const char* /*file*/) const { return {}; }
		// Những thứ trong scene mà định dạng này không giữ được, mỗi loại một câu.
		// false: định dạng chỉ giữ hình khối (không cây node, không skin), nên file không thay được cho cảnh.
		virtual bool HoldsScene() const { return true; }
		virtual std::vector<std::string> FindDropped(const ImportedScene& /*scene*/) const { return {}; }
	};
}
