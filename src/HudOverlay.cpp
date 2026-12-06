#include "HudOverlay.h"

#include "Logger.h"

#include "cGZMessage.h"
#include "cIGZCOM.h"
#include "cIGZMessageServer.h"
#include "cIGZRealtimeDebugDisplay.h"
#include "cIGZWinMgr.h"
#include "cISC3App.h"
#include "GZServPtrs.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>

namespace sc3k::hud
{

namespace
{

// Verified retail SC3KU GZTOOLSD window class ID (WnToolsWindow / GZWinDebugDisplayMarkII).
constexpr uint32_t kWnToolsWindowClassId = 0xc414bae9;
constexpr uint32_t kLiveHudWindowId = 0x5C3B0101;

// Verified retail GZWin flags.
constexpr uint32_t kWnFlagDraggable = 0x00000100;
constexpr uint32_t kWnFlagReorderable = 0x00000800;

// Verified retail ApNewscast notification message ID.
constexpr uint32_t kApMsgCreateNotificationWithTickerInfo = 0xa460ed02;

constexpr int32_t kLineHeightPx = 15;
constexpr int32_t kBarHeightPx = 4;

struct SC3NewsMessage
{
    uint32_t result = 0;
    uint32_t group = 0;
    uint32_t instance = 0;
    cIGZString* text = nullptr;
    cGZMessage message = cGZMessage(0, 0, 0, 0);
};

struct SC3TickerInfo
{
    uint8_t priority = 2;
    uint8_t flags = 0;
    uint16_t padding = 0;
    uint32_t fontColor = 0xFFFF;
    uint32_t backgroundColor = 0;
    uint32_t maxRepeat = 1;
};

static_assert(sizeof(SC3TickerInfo) == 16, "SC3TickerInfo must be 16 bytes");
static_assert(sizeof(cGZMessage) == 16, "cGZMessage must be 16 bytes");

} // namespace

bool HudOverlay::EnsureAttached(cIGZCOM* com, const PluginSettings& settings)
{
    if (toolsWin_)
    {
        return true;
    }

    if (!com)
    {
        return false;
    }

    cIGZWinMgrPtr winMgr;
    if (!winMgr)
    {
        return false;
    }

    cIGZWin* const rootWin = winMgr->GetMainWindow();
    if (!rootWin)
    {
        return false;
    }

    cIGZRealtimeDebugDisplayPtr display;
    if (!display)
    {
        Logger::Get().Warning("cIGZRealtimeDebugDisplay service unavailable.");
        return false;
    }

    if (!com->GetClassObject(kWnToolsWindowClassId, GZIID_cIGZWin, toolsWin_.AsPPVoid()) || !toolsWin_)
    {
        Logger::Get().Error("Failed to instantiate GZTOOLSD WnToolsWindow (0xc414bae9).");
        return false;
    }

    toolsWin_->SetID(kLiveHudWindowId);

    const int32_t screenW = std::max<int32_t>(800, rootWin->GetW());
    const int32_t screenH = std::max<int32_t>(600, rootWin->GetH());
    barWidthPx_ = std::max<int32_t>(320, screenW - 260);
    lastScreenW_ = screenW;
    lastScreenH_ = screenH;

    // WnToolsWindow expands upward from its initial bottom edge during asynchronous ReconcileItems(),
    // so initialize its anchor at y = 6 + expectedHeight (top) or screenH - 104 (bottom).
    const int32_t startX = 136;
    const int32_t initLines = (settings.mode == HudMode::Detailed) ? 4
        : (settings.mode == HudMode::Compact ? 1 : 2);
    const int32_t initH = initLines * kLineHeightPx + (settings.showRciBar ? kBarHeightPx : 0);
    const int32_t anchorBottomY = (settings.position == HudPosition::Bottom)
        ? std::max<int32_t>(8 + initH, screenH - 104)
        : (6 + initH);
    toolsWin_->SetArea(startX, anchorBottomY, startX + barWidthPx_, anchorBottomY);

    if (!rootWin->ChildAdd(toolsWin_))
    {
        Logger::Get().Error("Failed to attach WnToolsWindow to SC3K main window.");
        toolsWin_.Reset();
        return false;
    }

    toolsWin_->SetFlag(kWnFlagDraggable, settings.draggable);
    toolsWin_->SetFlag(kWnFlagReorderable, settings.draggable);
    toolsWin_->HideWindow();

    lastPos_ = settings.position;
    lastDraggable_ = settings.draggable;
    layoutDirty_ = true;

    Logger::Get().Info(
        "Attached SC3K-LiveHUD overlay to main window ("
        + std::to_string(screenW) + "x" + std::to_string(screenH) + ").");
    return true;
}

void HudOverlay::SyncDisplayItems(size_t targetLineCount, bool wantBarGraph)
{
    cIGZRealtimeDebugDisplayPtr display;
    if (!display)
    {
        return;
    }

    targetLineCount = std::min<size_t>(targetLineCount, kMaxLines);

    // If the bar graph toggles or line count changes while bar graph is active, rebuild cleanly
    // so the bar graph always sits at the bottom of the HUD lines.
    const bool lineCountChanged = (targetLineCount != attachedLineCount_);
    const bool barChanged = (wantBarGraph != attachedBarGraph_);

    if (!lineCountChanged && !barChanged)
    {
        return;
    }

    if (attachedBarGraph_ && (barChanged || lineCountChanged))
    {
        display->RemoveBarGraph(rciBarValues_.data());
        attachedBarGraph_ = false;
    }

    while (attachedLineCount_ > targetLineCount)
    {
        --attachedLineCount_;
        display->RemoveLine(&lineBuffers_[attachedLineCount_]);
    }

    while (attachedLineCount_ < targetLineCount)
    {
        display->AddLine(&lineBuffers_[attachedLineCount_]);
        ++attachedLineCount_;
    }

    if (wantBarGraph && !attachedBarGraph_ && targetLineCount > 0)
    {
        display->AddBarGraph(rciBarValues_.data(), static_cast<uint32_t>(rciBarValues_.size()));
        attachedBarGraph_ = true;
    }

    layoutDirty_ = true;
}

void HudOverlay::ApplyWindowLayout(const PluginSettings& settings, size_t lineCount, bool barActive)
{
    if (!toolsWin_)
    {
        return;
    }

    cIGZWinMgrPtr winMgr;
    cIGZWin* const rootWin = winMgr ? winMgr->GetMainWindow() : nullptr;
    const int32_t screenW = rootWin ? std::max<int32_t>(800, rootWin->GetW()) : lastScreenW_;
    const int32_t screenH = rootWin ? std::max<int32_t>(600, rootWin->GetH()) : lastScreenH_;

    if (screenW != lastScreenW_ || screenH != lastScreenH_ ||
        settings.position != lastPos_ || settings.draggable != lastDraggable_)
    {
        lastScreenW_ = screenW;
        lastScreenH_ = screenH;
        barWidthPx_ = std::max<int32_t>(320, screenW - 260);
        lastPos_ = settings.position;
        lastDraggable_ = settings.draggable;
        toolsWin_->SetFlag(kWnFlagDraggable, settings.draggable);
        toolsWin_->SetFlag(kWnFlagReorderable, settings.draggable);
        layoutDirty_ = true;
    }

    const int32_t expectedH = static_cast<int32_t>(lineCount) * kLineHeightPx + (barActive ? kBarHeightPx : 0);
    const int32_t actualH = toolsWin_->GetH();
    const int32_t effectiveH = (actualH > 0) ? actualH : expectedH;

    const int32_t targetX = 136;
    const int32_t targetY = (settings.position == HudPosition::Bottom)
        ? std::max<int32_t>(8, screenH - 104 - effectiveH)
        : 6;

    // When locked (draggable=false), always re-pin if asynchronous ReconcileItems shifted top edge
    // or screen dimensions changed. When draggable=true, only reposition on explicit layout changes.
    const bool drifted = !settings.draggable && (toolsWin_->GetL() != targetX || toolsWin_->GetT() != targetY);
    if (!layoutDirty_ && !drifted)
    {
        return;
    }

    toolsWin_->GZWinMoveTo(targetX, targetY);
    if (actualH >= expectedH)
    {
        layoutDirty_ = false;
    }
}

void HudOverlay::Update(
    cIGZCOM* com,
    const std::vector<std::string>& lines,
    const std::array<float, 3>& rciBarWidths,
    const PluginSettings& settings)
{
    if (lines.empty())
    {
        Hide();
        return;
    }

    if (!EnsureAttached(com, settings))
    {
        return;
    }

    const size_t count = std::min<size_t>(lines.size(), kMaxLines);
    for (size_t i = 0; i < count; ++i)
    {
        lineBuffers_[i].FromChar(lines[i].c_str(), static_cast<uint32_t>(lines[i].size()));
    }

    rciBarValues_ = rciBarWidths;

    const bool wantBar = settings.showRciBar && (rciBarValues_[0] + rciBarValues_[1] + rciBarValues_[2] > 0.5f);
    SyncDisplayItems(count, wantBar);

    cIGZRealtimeDebugDisplayPtr display;
    if (display && (!visible_ || !display->IsVisible()))
    {
        display->Show();
        visible_ = true;
        layoutDirty_ = true;
    }

    ApplyWindowLayout(settings, count, attachedBarGraph_);
}

void HudOverlay::Hide()
{
    if (!visible_)
    {
        return;
    }

    cIGZRealtimeDebugDisplayPtr display;
    if (display && display->IsVisible())
    {
        display->Hide();
    }
    if (toolsWin_)
    {
        toolsWin_->HideWindow();
    }
    visible_ = false;
}

void HudOverlay::DetachAllItems()
{
    cIGZRealtimeDebugDisplayPtr display;
    if (display)
    {
        if (attachedBarGraph_)
        {
            display->RemoveBarGraph(rciBarValues_.data());
            attachedBarGraph_ = false;
        }
        while (attachedLineCount_ > 0)
        {
            --attachedLineCount_;
            display->RemoveLine(&lineBuffers_[attachedLineCount_]);
        }
        if (display->IsVisible())
        {
            display->Hide();
        }
    }
    attachedLineCount_ = 0;
    attachedBarGraph_ = false;
    visible_ = false;
}

void HudOverlay::Shutdown()
{
    DetachAllItems();

    if (toolsWin_)
    {
        cIGZWinMgrPtr winMgr;
        if (winMgr)
        {
            if (cIGZWin* const rootWin = winMgr->GetMainWindow())
            {
                rootWin->ChildRemove(toolsWin_);
            }
        }
        toolsWin_.Reset();
    }
}

bool HudOverlay::PostNewsTicker(cISC3App* app, const std::string& text, bool isAlert)
{
    if (!app || text.empty() || !app->GetCity())
    {
        return false;
    }

    cIGZMessageServerPtr msgServer;
    if (!msgServer)
    {
        return false;
    }

    uint32_t fgColor = isAlert ? 0xFFE0 : 0x5FE0;
    uint32_t bgColor = 0x0000;
    cIGZWinMgrPtr winMgr;
    if (winMgr)
    {
        if (cIGZWin* const mainWin = winMgr->GetMainWindow())
        {
            fgColor = isAlert
                ? mainWin->MakeFillColor(255, 215, 70)
                : mainWin->MakeFillColor(125, 235, 255);
            bgColor = mainWin->MakeFillColor(0, 0, 0);
        }
    }

    const cRZBaseString gzText(text.data(), text.size());
    SC3NewsMessage newsMsg{};
    newsMsg.result = 0;
    newsMsg.group = 0;
    newsMsg.instance = 0;
    newsMsg.text = const_cast<cRZBaseString*>(&gzText);
    newsMsg.message = cGZMessage(0, 0, 0, 0);

    SC3TickerInfo tickerInfo{};
    tickerInfo.priority = isAlert ? 1 : 2;
    tickerInfo.flags = 0;
    tickerInfo.fontColor = fgColor;
    tickerInfo.backgroundColor = bgColor;
    tickerInfo.maxRepeat = 1;

    const cGZMessage postMsg(
        kApMsgCreateNotificationWithTickerInfo,
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&newsMsg)),
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&tickerInfo)),
        0);

    return msgServer->MessageSend(postMsg);
}

void HudOverlay::ShowDialog(const std::string& caption, const std::string& body, bool warning)
{
    cIGZWinMgrPtr winMgr;
    if (winMgr)
    {
        const cRZBaseString gzBody(body.data(), body.size());
        const cRZBaseString gzCaption(caption.data(), caption.size());
        winMgr->GZMsgBox(gzBody, gzCaption, 0, false, 0);
        return;
    }

    MessageBoxA(
        GetForegroundWindow(),
        body.c_str(),
        caption.c_str(),
        MB_OK | (warning ? MB_ICONWARNING : MB_ICONINFORMATION) | MB_SETFOREGROUND);
}

} // namespace sc3k::hud
