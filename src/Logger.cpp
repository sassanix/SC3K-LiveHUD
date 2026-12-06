#include "Logger.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace sc3k::hud
{

Logger& Logger::Get()
{
    static Logger instance;
    return instance;
}

bool Logger::Initialize(const std::filesystem::path& path)
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    if (path.has_parent_path())
    {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    stream_.open(path, std::ios::out | std::ios::trunc);
    return stream_.is_open();
}

void Logger::Shutdown()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open())
    {
        stream_.flush();
        stream_.close();
    }
}

void Logger::SetLevel(LogLevel level)
{
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

void Logger::Error(std::string_view msg) { Write("ERROR", msg, false); }
void Logger::Warning(std::string_view msg) { Write("WARN", msg, false); }
void Logger::Info(std::string_view msg) { Write("INFO", msg, false); }
void Logger::Verbose(std::string_view msg) { Write("DEBUG", msg, true); }

void Logger::Write(const char* tag, std::string_view msg, bool verboseOnly)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (level_ == LogLevel::Off || !stream_.is_open())
    {
        return;
    }
    if (verboseOnly && level_ != LogLevel::Verbose)
    {
        return;
    }

    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
#if defined(_WIN32)
    localtime_s(&localTm, &t);
#else
    localtime_r(&t, &localTm);
#endif

    std::ostringstream line;
    line << "[" << std::put_time(&localTm, "%H:%M:%S") << "][" << tag << "] " << msg << "\n";
    stream_ << line.str();
    stream_.flush();
}

} // namespace sc3k::hud
