#pragma once
#include <pch.h>
#include <Logger/Logger.hpp>

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>

// SPDLOG_COMPILED_LIB comes from the build (the spdlog::spdlog target, msvc/InputProcessor.props), not from here:
// defining it again after spdlog.h only made the compiler warn (C4005, macro redefinition).
namespace CoreEngine
{
    class SpdLogLoggerAdapter : public ILoggerImplentation
    {
    public:
        SpdLogLoggerAdapter(const std::string& loggerName);

        void Log(
            LogLevel level,
            std::string_view message,
            const std::source_location& location);

    private:
        Unique<spdlog::logger> mLogger = nullptr;
    };
}