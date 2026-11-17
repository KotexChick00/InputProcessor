#pragma once
#include <string>
#include <Systems/Renderer/Resource/ITexture.hpp>

namespace CoreEngine {
	class IRenderResourceFactory {
	public:
		virtual ~IRenderResourceFactory() = default;
		virtual ITexture* CreateTexture(const std::string& filePath) = 0;
	};
}