#pragma once

#include "PluginSettings.h"

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>

namespace sc3k::hud
{

class Logger
{
public:
    static Logger& Get();

    bool Initialize(const std::filesystem::path& path);
    void Shutdown();
    void SetLevel(LogLevel level);

    void Error(std::string_view msg);
    void Warning(std::string_view msg);
    void Info(std::string_view msg);
    void Verbose(std::string_view msg);

private:
    Logger() = default;
    void Write(const char* tag, std::string_view msg, bool verboseOnly);

    mutable std::mutex mutex_;
    std::ofstream stream_;
    LogLevel level_ = LogLevel::Normal;
};

} // namespace sc3k::hud
