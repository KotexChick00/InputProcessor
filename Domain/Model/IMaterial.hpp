#pragma once
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <Systems/Renderer/Resource/IShader.hpp>

namespace Model {
	class IMaterial {
	public:
		virtual ~IMaterial() = default;
		virtual void Apply(CoreEngine::IShader* shader) = 0;
	};
}