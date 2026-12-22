#pragma once
#include <Model/ImportedScene.hpp>

namespace Model {
	class ISceneExporter {
	public:
		virtual ~ISceneExporter() = default;
		// Ghi scene ra file (đường dẫn UTF-8), đè lên file đã có. false, có log, khi không ghi được; khi đó file cũ còn nguyên.
		virtual bool ExportScene(const ImportedScene& scene, const char* file) = 0;
	};
}
