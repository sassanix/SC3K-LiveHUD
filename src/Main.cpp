#include "AlertEngine.h"
#include "CitySnapshot.h"
#include "CityTelemetryReader.h"
#include "HudFormatter.h"
#include "HudOverlay.h"
#include "Logger.h"
#include "PluginPaths.h"
#include "PluginSettings.h"

#include "cGZMessage.h"
#include "cGZWndProcHookData.h"
#include "cIGZApp.h"
#include "cIGZCheatCodeManager.h"
#include "cIGZCOM.h"
#include "cIGZFrameWork.h"
#include "cIGZMessageServer.h"
#include "cIGZMessageTarget.h"
#include "cIGZString.h"
#include "cIGZSystemService.h"
#include "cIGZWinMgr.h"
#include "cISC3App.h"
#include "cISC3City.h"
#include "cRZAutoRefCount.h"
#include "cRZBaseString.h"
#include "cRZCOMDllDirector.h"
#include "GZServPtrs.h"

#include <windows.h>

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace sc3k::hud
{

namespace
{

// Unique 32-bit GZCOM Director & SystemService IDs for SC3K-LiveHUD.
constexpr uint32_t kLiveHudDirectorID = 0xF19D4C82;
constexpr uint32_t kLiveHudServiceID = 0xD28A5B91;
constexpr uint32_t kMessageCheatIssued = 0x230E27AC;
constexpr std::string_view kPluginVersion = "1.1.0";

// Unique Cheat IDs
constexpr uint32_t kCheatLiveHudToggle = 0x9D530301;
constexpr uint32_t kCheatHudMode = 0x9D530302;
constexpr uint32_t kCheatHudPos = 0x9D530303;
constexpr uint32_t kCheatHudAlerts = 0x9D530304;
constexpr uint32_t kCheatHudReport = 0x9D530305;
constexpr uint32_t kCheatHudReload = 0x9D530306;
constexpr uint32_t kCheatHudHelp = 0x9D530307;
constexpr uint32_t kCheatHudScale = 0x9D530308;

const std::array<std::pair<uint32_t, std::string_view>, 8> kCheatRegistrations = {
    std::pair(kCheatLiveHudToggle, std::string_view("LiveHud")),
    std::pair(kCheatHudMode, std::string_view("HudMode")),
    std::pair(kCheatHudPos, std::string_view("HudPos")),
    std::pair(kCheatHudScale, std::string_view("HudScale")),
    std::pair(kCheatHudAlerts, std::string_view("HudAlerts")),
    std::pair(kCheatHudReport, std::string_view("HudReport")),
    std::pair(kCheatHudReload, std::string_view("HudReload")),
    std::pair(kCheatHudHelp, std::string_view("HudHelp")),
};

std::string Trim(std::string_view sv)
{
    const size_t first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
    {
        return {};
    }
    const size_t last = sv.find_last_not_of(" \t\r\n");
    return std::string(sv.substr(first, last - first + 1));
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
        {
            return false;
        }
    }
    return true;
}

uint32_t ResolveCheatID(const cGZMessage& msg)
{
    const auto* cheatStr = reinterpret_cast<const cIGZString*>(static_cast<uintptr_t>(msg.dwData2));
    if (cheatStr && cheatStr->ToChar())
    {
        const std::string_view entered(cheatStr->ToChar(), cheatStr->Strlen());
        const size_t sep = entered.find_first_of(" \t\r\n");
        const std::string_view cmd = entered.substr(0, sep);
        for (const auto& [id, name] : kCheatRegistrations)
        {
            if (EqualsIgnoreCase(cmd, name))
            {
                return id;
            }
        }
    }
    return msg.dwData1;
}

std::string GetCheatArguments(const cGZMessage& msg)
{
    const auto* cheatStr = reinterpret_cast<const cIGZString*>(static_cast<uintptr_t>(msg.dwData2));
    if (!cheatStr || !cheatStr->ToChar())
    {
        return {};
    }
    const std::string_view entered(cheatStr->ToChar(), cheatStr->Strlen());
    const size_t sep = entered.find_first_of(" \t\r\n");
    return (sep == std::string_view::npos) ? std::string() : Trim(entered.substr(sep + 1));
}

bool IsForegroundCurrentProcess()
{
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    return foregroundPid == GetCurrentProcessId();
}

class LiveHudDirector;
LiveHudDirector* gActiveDirector = nullptr;
UINT_PTR gRefreshTimerId = 0;

void CALLBACK HudBackupTimerProc(HWND, UINT, UINT_PTR timerId, DWORD);

class LiveHudDirector final
    : public cRZCOMDllDirector
    , public cIGZMessageTarget
    , public cIGZSystemService
{
public:
    uint32_t GetDirectorID() const override
    {
        return kLiveHudDirectorID;
    }

    bool QueryInterface(uint32_t riid, void** ppvObj) override
    {
        if (!ppvObj)
        {
            return false;
        }
        if (riid == GZIID_cIGZMessageTarget)
        {
            *ppvObj = static_cast<cIGZMessageTarget*>(this);
            AddRef();
            return true;
        }
        if (riid == GZIID_cIGZSystemService)
        {
            *ppvObj = static_cast<cIGZSystemService*>(this);
            AddRef();
            return true;
        }
        return cRZCOMDllDirector::QueryInterface(riid, ppvObj);
    }

    uint32_t AddRef() override { return cRZCOMDllDirector::AddRef(); }
    uint32_t Release() override { return cRZCOMDllDirector::Release(); }

    // cIGZSystemService implementation
    uint32_t GetServiceID() override { return serviceId_; }
    void SetServiceID(uint32_t id) override { serviceId_ = id; }
    int32_t GetServicePriority() override { return 0; }
    bool IsServiceRunning() override { return serviceRunning_; }
    void SetServiceRunning(bool running) override { serviceRunning_ = running; }
    bool Init() override { serviceRunning_ = true; return true; }
    bool Shutdown() override { serviceRunning_ = false; return true; }
    bool OnInstall() override { return true; }

    bool OnTick(uint32_t) override
    {
        const uint64_t nowMs = GetTickCount64();
        RecordFrameTick(nowMs);
        MaybeRefreshHud(nowMs, false);
        overlay_.KeepPainted();
        return true;
    }

    bool OnIdle(uint32_t) override
    {
        return true;
    }

    // cRZCOMDllDirector lifecycle
    bool OnStart(cIGZCOM* com) override
    {
        PluginPaths::Initialize();
        Logger::Get().Initialize(PluginPaths::LogFile());
        Logger::Get().Info(std::string("SC3K-LiveHUD v") + std::string(kPluginVersion) + " starting.");

        cIGZFrameWork* const framework = com ? com->FrameWork() : nullptr;
        if (!framework || !framework->AddHook(this))
        {
            Logger::Get().Error("Failed to register GZCOM framework hook.");
            return false;
        }
        hookRegistered_ = true;
        return true;
    }

    bool PostAppInit() override
    {
        cIGZApp* const rawApp = mpFrameWork ? mpFrameWork->Application() : nullptr;
        if (!rawApp || !rawApp->QueryInterface(GZIID_cISC3App, app_.AsPPVoid()))
        {
            Logger::Get().Error("Could not acquire cISC3App interface.");
            return true;
        }

        std::error_code ec;
        if (!std::filesystem::exists(PluginPaths::SettingsFile(), ec))
        {
            settings_.Save(PluginPaths::SettingsFile());
            Logger::Get().Info("Created default settings file at: " + PluginPaths::SettingsFile().string());
        }
        else
        {
            settings_.Load(PluginPaths::SettingsFile());
        }

        Logger::Get().SetLevel(settings_.logLevel);

        if (mpFrameWork)
        {
            if (mpFrameWork->AddSystemService(this))
            {
                serviceRegistered_ = true;
            }
            if (mpFrameWork->AddToTick(this))
            {
                tickRegistered_ = true;
            }
        }

        RegisterCheats();
        RegisterWndProcHook();

        gActiveDirector = this;
        gRefreshTimerId = SetTimer(nullptr, 0, 500, HudBackupTimerProc);

        Logger::Get().Info(
            "SC3K-LiveHUD initialized (mode=" + PluginSettings::ModeToString(settings_.mode)
            + ", pos=" + PluginSettings::PositionToString(settings_.position)
            + ", font=" + (settings_.fontSize == 0 ? std::string("auto") : std::to_string(settings_.fontSize) + "px")
            + ", alerts=" + (settings_.tickerAlerts ? "on" : "off") + ").");
        return true;
    }

    bool PreAppShutdown() override { ShutdownPlugin(); return true; }
    bool PostAppShutdown() override { ShutdownPlugin(); return true; }
    bool AbortiveQuit() override { ShutdownPlugin(); return true; }

    void OnBackupTimer()
    {
        if (shutdownComplete_)
        {
            return;
        }
        MaybeRefreshHud(GetTickCount64(), false);
    }

    bool DoMessage(cGZMessage& message) override
    {
        if (message.dwMessageType == kGZMessageWndProcHook)
        {
            HandleWndProc(message);
            return true;
        }

        if (message.dwMessageType == kMessageCheatIssued)
        {
            HandleCheat(message);
            return true;
        }

        return true;
    }

private:
    void RecordFrameTick(uint64_t nowMs)
    {
        if (fpsWindowStartMs_ == 0)
        {
            fpsWindowStartMs_ = nowMs;
        }
        ++fpsFrameCount_;
        const uint64_t elapsed = nowMs - fpsWindowStartMs_;
        if (elapsed >= 500)
        {
            measuredFps_ = static_cast<int32_t>((static_cast<uint64_t>(fpsFrameCount_) * 1000ULL) / elapsed);
            fpsFrameCount_ = 0;
            fpsWindowStartMs_ = nowMs;
        }
    }

    void MaybeRefreshHud(uint64_t nowMs, bool force)
    {
        if (shutdownComplete_ || !app_)
        {
            return;
        }

        if (!force && lastRefreshMs_ != 0 &&
            nowMs >= lastRefreshMs_ &&
            (nowMs - lastRefreshMs_) < static_cast<uint64_t>(settings_.refreshIntervalMs))
        {
            return;
        }
        lastRefreshMs_ = nowMs;

        cISC3City* const city = app_->GetCity();
        if (!city)
        {
            if (lastCityPtr_ != nullptr)
            {
                lastCityPtr_ = nullptr;
                alerts_.Reset();
            }
            overlay_.Hide();
            return;
        }

        if (city != lastCityPtr_)
        {
            lastCityPtr_ = city;
            alerts_.Reset();
            overlay_.OnCityChanged();
        }

        const CitySnapshot snap = CityTelemetryReader::Sample(app_, measuredFps_);
        const AlertEvaluation eval = alerts_.Evaluate(snap, settings_, nowMs);

        // Post any newly triggered proactive city health alerts to the News Ticker.
        if (settings_.enabled && settings_.tickerAlerts)
        {
            for (const std::string& tickerMsg : eval.tickerNotifications)
            {
                HudOverlay::PostNewsTicker(app_, tickerMsg, true);
            }
        }

        if (!settings_.enabled || settings_.mode == HudMode::Off)
        {
            overlay_.Hide();
            return;
        }

        const auto lines = HudFormatter::FormatHudLines(snap, eval, settings_);
        const auto bars = HudFormatter::ComputeRciBarWidths(
            snap,
            static_cast<float>(overlay_.BarTargetWidthPx()));
        overlay_.Update(mpCOM, lines, bars, settings_);
    }

    void ShowCityReportDialog()
    {
        if (!app_ || !app_->GetCity())
        {
            HudOverlay::ShowDialog("SC3K Live HUD - City Report", "Load or start a city to view the City Diagnostics Report.");
            return;
        }

        const CitySnapshot snap = CityTelemetryReader::Sample(app_, measuredFps_);
        PluginSettings reportEvalSettings = settings_;
        reportEvalSettings.tickerAlerts = false; // Report view shouldn't trigger ticker alerts
        AlertEngine tempAlerts;
        const AlertEvaluation eval = tempAlerts.Evaluate(snap, reportEvalSettings, GetTickCount64());
        HudOverlay::ShowDialog("SC3K Live HUD - City Diagnostics Report", HudFormatter::FormatCityReport(snap, eval));
    }

    void RegisterCheats()
    {
        cIGZCheatCodeManager* const ccm = app_ ? app_->GetCheatCodeManager() : nullptr;
        if (!ccm)
        {
            Logger::Get().Warning("CheatCodeManager unavailable; in-game LiveHUD commands not registered.");
            return;
        }
        for (const auto& [id, name] : kCheatRegistrations)
        {
            const cRZBaseString gzName(name.data(), name.size());
            ccm->RegisterCheatCode(id, gzName);
            ccm->AddNotification(this, id);
        }
        cheatsRegistered_ = true;
    }

    void UnregisterCheats()
    {
        if (!cheatsRegistered_ || !app_)
        {
            return;
        }
        if (cIGZCheatCodeManager* const ccm = app_->GetCheatCodeManager())
        {
            for (const auto& [id, _] : kCheatRegistrations)
            {
                ccm->RemoveNotification(this, id);
                ccm->UnregisterCheatCode(id);
            }
        }
        cheatsRegistered_ = false;
    }

    void RegisterWndProcHook()
    {
        cIGZMessageServerPtr msgServer;
        if (msgServer && msgServer->AddNotification(this, kGZMessageWndProcHook))
        {
            wndProcRegistered_ = true;
            Logger::Get().Info("Installed WndProc hotkey handler (Alt+H, Alt+Shift+H, Alt+J).");
        }
    }

    void UnregisterWndProcHook()
    {
        if (!wndProcRegistered_)
        {
            return;
        }
        cIGZMessageServerPtr msgServer;
        if (msgServer)
        {
            msgServer->RemoveNotification(this, kGZMessageWndProcHook);
        }
        wndProcRegistered_ = false;
    }

    void HandleWndProc(cGZMessage& message)
    {
        auto* hook = reinterpret_cast<cGZWndProcHookData*>(static_cast<uintptr_t>(message.dwData1));
        if (!hook || hook->handled || !settings_.hotkeysEnabled)
        {
            return;
        }

        if (hook->msg != WM_SYSKEYDOWN)
        {
            return;
        }

        const bool isRepeat = (hook->lParam & (1 << 30)) != 0;
        const bool altHeld = (GetKeyState(VK_MENU) & 0x8000) != 0;
        const bool ctrlHeld = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shiftHeld = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

        if (!altHeld || ctrlHeld || !app_ || !app_->GetCity() || !IsForegroundCurrentProcess())
        {
            return;
        }

        cIGZWinMgrPtr winMgr;
        if (winMgr && winMgr->IsModal())
        {
            return;
        }

        if (hook->wParam == 'H')
        {
            if (!isRepeat)
            {
                if (shiftHeld)
                {
                    settings_.enabled = !settings_.enabled;
                    if (settings_.enabled && settings_.mode == HudMode::Off)
                    {
                        settings_.mode = HudMode::Standard;
                    }
                    settings_.Save(PluginPaths::SettingsFile());
                    MaybeRefreshHud(GetTickCount64(), true);
                    HudOverlay::PostNewsTicker(
                        app_,
                        std::string("SC3K Live HUD: ") + (settings_.enabled ? "Enabled" : "Hidden"),
                        false);
                }
                else
                {
                    settings_.enabled = true;
                    settings_.mode = PluginSettings::CycleNextMode(settings_.mode);
                    settings_.Save(PluginPaths::SettingsFile());
                    MaybeRefreshHud(GetTickCount64(), true);
                    HudOverlay::PostNewsTicker(
                        app_,
                        "SC3K Live HUD mode: " + PluginSettings::ModeToString(settings_.mode),
                        false);
                }
            }
            hook->handled = TRUE;
            return;
        }

        if (hook->wParam == 'J' && !shiftHeld)
        {
            if (!isRepeat)
            {
                ShowCityReportDialog();
            }
            hook->handled = TRUE;
            return;
        }
    }

    void ApplyAndSaveSettings()
    {
        Logger::Get().SetLevel(settings_.logLevel);
        settings_.Save(PluginPaths::SettingsFile());
        MaybeRefreshHud(GetTickCount64(), true);
    }

    void HandleCheat(const cGZMessage& message)
    {
        const uint32_t id = ResolveCheatID(message);
        const std::string args = GetCheatArguments(message);

        switch (id)
        {
        case kCheatLiveHudToggle:
            settings_.enabled = !settings_.enabled;
            if (settings_.enabled && settings_.mode == HudMode::Off)
            {
                settings_.mode = HudMode::Standard;
            }
            ApplyAndSaveSettings();
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                std::string("SC3K-LiveHUD is now ") + (settings_.enabled ? "ENABLED (" + PluginSettings::ModeToString(settings_.mode) + ")." : "DISABLED."));
            break;

        case kCheatHudMode:
        {
            if (args.empty())
            {
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Current mode: " + PluginSettings::ModeToString(settings_.mode)
                        + "\n\nUsage: HudMode <compact|standard|detailed|off>");
                break;
            }
            HudMode newMode = settings_.mode;
            if (!PluginSettings::ParseMode(args, newMode))
            {
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Unknown HUD mode: " + args + "\n\nValid modes: compact, standard, detailed, off",
                    true);
                break;
            }
            settings_.mode = newMode;
            settings_.enabled = (newMode != HudMode::Off);
            ApplyAndSaveSettings();
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                "HUD layout set to: " + PluginSettings::ModeToString(settings_.mode));
            break;
        }

        case kCheatHudPos:
        {
            if (args.empty())
            {
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Current position: " + PluginSettings::PositionToString(settings_.position)
                        + "\n\nUsage: HudPos <top_left|top_center|top_right|bottom_left|bottom_center>");
                break;
            }
            HudPosition newPos = settings_.position;
            if (!PluginSettings::ParsePosition(args, newPos))
            {
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Unknown position: " + args
                        + "\n\nValid positions: top_left, top_center, top_right, bottom_left, bottom_center"
                        + "\n(Short aliases: tl, tc, tr, bl, bc, top, bottom)",
                    true);
                break;
            }
            settings_.position = newPos;
            ApplyAndSaveSettings();
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                "HUD position set to: " + PluginSettings::PositionToString(settings_.position));
            break;
        }

        case kCheatHudScale:
        {
            if (args.empty())
            {
                std::string current = (settings_.fontSize == 0)
                    ? ("auto" + (overlay_.ActiveFontSize() > 0 ? (" (" + std::to_string(overlay_.ActiveFontSize()) + "px)") : std::string()))
                    : (std::to_string(settings_.fontSize) + "px");
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Current font size: " + current
                        + "\n\nUsage: HudScale <auto|10-36>\n"
                        + "Examples: HudScale auto, HudScale 16, HudScale 22");
                break;
            }
            if (EqualsIgnoreCase(args, "auto") || args == "0")
            {
                settings_.fontSize = 0;
                ApplyAndSaveSettings();
                const std::string resolved = (overlay_.ActiveFontSize() > 0)
                    ? (" (" + std::to_string(overlay_.ActiveFontSize()) + "px for current resolution)")
                    : std::string();
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "HUD font scaling set to: auto" + resolved + ".");
                break;
            }
            char* end = nullptr;
            const long parsed = std::strtol(args.c_str(), &end, 10);
            if (!end || end != args.c_str() + args.size() || parsed < 10 || parsed > 36)
            {
                HudOverlay::ShowDialog(
                    "SC3K Live HUD",
                    "Invalid font size: " + args + "\n\nValid values: auto, or an integer from 10 to 36 (pixels).",
                    true);
                break;
            }
            settings_.fontSize = static_cast<int>(parsed);
            ApplyAndSaveSettings();
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                "HUD font size set to: " + std::to_string(settings_.fontSize) + "px.");
            break;
        }

        case kCheatHudAlerts:
            settings_.tickerAlerts = !settings_.tickerAlerts;
            ApplyAndSaveSettings();
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                std::string("Proactive News Ticker alerts: ")
                    + (settings_.tickerAlerts ? "ENABLED." : "DISABLED."));
            break;

        case kCheatHudReport:
            ShowCityReportDialog();
            break;

        case kCheatHudReload:
        {
            const bool loaded = settings_.Load(PluginPaths::SettingsFile());
            Logger::Get().SetLevel(settings_.logLevel);
            MaybeRefreshHud(GetTickCount64(), true);
            const std::string fontLabel = (settings_.fontSize == 0)
                ? ("auto" + (overlay_.ActiveFontSize() > 0 ? ("/" + std::to_string(overlay_.ActiveFontSize()) + "px") : std::string()))
                : (std::to_string(settings_.fontSize) + "px");
            HudOverlay::ShowDialog(
                "SC3K Live HUD",
                loaded
                    ? ("Reloaded settings from:\n" + PluginPaths::SettingsFile().string()
                       + "\nMode: " + PluginSettings::ModeToString(settings_.mode)
                       + " | Pos: " + PluginSettings::PositionToString(settings_.position)
                       + " | Font: " + fontLabel)
                    : ("Could not read settings file:\n" + PluginPaths::SettingsFile().string()),
                !loaded);
            break;
        }

        case kCheatHudHelp:
        {
            const std::string fontLabel = (settings_.fontSize == 0)
                ? ("auto" + (overlay_.ActiveFontSize() > 0 ? (" (" + std::to_string(overlay_.ActiveFontSize()) + "px)") : std::string()))
                : (std::to_string(settings_.fontSize) + "px");
            std::ostringstream ss;
            ss << "SC3K-LiveHUD v" << kPluginVersion << "\n"
               << "Mode: " << PluginSettings::ModeToString(settings_.mode)
               << "  |  Pos: " << PluginSettings::PositionToString(settings_.position)
               << "  |  Font: " << fontLabel
               << "  |  Alerts: " << (settings_.tickerAlerts ? "On" : "Off") << "\n\n"
               << "Hotkeys (zero conflict with ModernCamera, ModernHotkeys, CustomMusic):\n"
               << "  Alt+H        : Cycle layout (standard -> detailed -> compact -> off)\n"
               << "  Alt+Shift+H  : Toggle HUD On / Off\n"
               << "  Alt+J        : Open Full City Diagnostics Report\n\n"
               << "Cheat Commands (Ctrl+Alt+Shift+C):\n"
               << "  LiveHud, HudMode <compact|standard|detailed|off>\n"
               << "  HudPos <top_left|top_center|top_right|bottom_left|bottom_center>\n"
               << "  HudScale <auto|10-36>, HudAlerts, HudReport, HudReload\n\n"
               << "Config file:\n" << PluginPaths::SettingsFile().string();
            HudOverlay::ShowDialog("SC3K Live HUD - Help", ss.str());
            break;
        }
        }
    }

    void ShutdownPlugin()
    {
        if (shutdownComplete_)
        {
            return;
        }
        shutdownComplete_ = true;

        if (gRefreshTimerId != 0)
        {
            KillTimer(nullptr, gRefreshTimerId);
            gRefreshTimerId = 0;
        }
        if (gActiveDirector == this)
        {
            gActiveDirector = nullptr;
        }

        UnregisterWndProcHook();
        UnregisterCheats();

        if (tickRegistered_ && mpFrameWork)
        {
            mpFrameWork->RemoveFromTick(this);
            tickRegistered_ = false;
        }
        if (serviceRegistered_)
        {
            serviceRunning_ = false;
            serviceRegistered_ = false;
        }

        overlay_.Shutdown();
        alerts_.Reset();
        app_.Reset();

        if (hookRegistered_ && mpFrameWork)
        {
            mpFrameWork->RemoveHook(this);
            hookRegistered_ = false;
        }

        Logger::Get().Info("SC3K-LiveHUD shut down cleanly.");
        Logger::Get().Shutdown();
    }

    cRZAutoRefCount<cISC3App> app_;
    PluginSettings settings_;
    AlertEngine alerts_;
    HudOverlay overlay_;

    uint32_t serviceId_ = kLiveHudServiceID;
    bool serviceRunning_ = false;
    bool serviceRegistered_ = false;
    bool tickRegistered_ = false;
    bool hookRegistered_ = false;
    bool cheatsRegistered_ = false;
    bool wndProcRegistered_ = false;
    bool shutdownComplete_ = false;

    cISC3City* lastCityPtr_ = nullptr;
    uint64_t lastRefreshMs_ = 0;
    uint64_t fpsWindowStartMs_ = 0;
    uint32_t fpsFrameCount_ = 0;
    int32_t measuredFps_ = 0;
};

void CALLBACK HudBackupTimerProc(HWND, UINT, UINT_PTR timerId, DWORD)
{
    if (timerId == gRefreshTimerId && gActiveDirector)
    {
        gActiveDirector->OnBackupTimer();
    }
}

} // namespace

} // namespace sc3k::hud

cRZCOMDllDirector* RZGetCOMDllDirector()
{
    static sc3k::hud::LiveHudDirector director;
    return &director;
}
