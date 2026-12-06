#include "PluginPaths.h"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <iterator>
#include <system_error>

namespace sc3k::hud
{

namespace
{

std::filesystem::path dllDirectory;
std::filesystem::path dataDirectory;
std::filesystem::path settingsFile;
std::filesystem::path logFile;

void ResolveDllDirectory()
{
    HMODULE selfModule = nullptr;
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&ResolveDllDirectory),
            &selfModule) && selfModule)
    {
        wchar_t pathBuf[MAX_PATH * 4] = {};
        const DWORD len = GetModuleFileNameW(selfModule, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
        if (len > 0)
        {
            dllDirectory = std::filesystem::path(pathBuf, pathBuf + len).parent_path();
        }
    }
}

} // namespace

bool PluginPaths::Initialize()
{
    ResolveDllDirectory();

    std::error_code ec;
    PWSTR documentsPath = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &documentsPath);
    if (SUCCEEDED(hr) && documentsPath)
    {
        dataDirectory = std::filesystem::path(documentsPath) / L"SimCity" / L"SC3K-LiveHUD";
        CoTaskMemFree(documentsPath);
    }
    else
    {
        if (documentsPath)
        {
            CoTaskMemFree(documentsPath);
        }
        dataDirectory = dllDirectory / L"SC3K-LiveHUD";
    }

    std::filesystem::create_directories(dataDirectory, ec);

    const std::filesystem::path portableIni = dllDirectory / L"SC3K-LiveHUD.ini";
    if (!dllDirectory.empty() && std::filesystem::exists(portableIni, ec))
    {
        settingsFile = portableIni;
    }
    else
    {
        settingsFile = dataDirectory / L"SC3K-LiveHUD.ini";
    }

    logFile = dataDirectory / L"SC3K-LiveHUD.log";
    return true;
}

const std::filesystem::path& PluginPaths::DllDirectory() { return dllDirectory; }
const std::filesystem::path& PluginPaths::DataDirectory() { return dataDirectory; }
const std::filesystem::path& PluginPaths::SettingsFile() { return settingsFile; }
const std::filesystem::path& PluginPaths::LogFile() { return logFile; }

} // namespace sc3k::hud
