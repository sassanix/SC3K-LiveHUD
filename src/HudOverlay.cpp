#include "HudOverlay.h"

#include "Logger.h"

#include "cGZMessage.h"
#include "cIGZCOM.h"
#include "cIGZFrameWork.h"
#include "cIGZMessageServer.h"
#include "cIGZRealtimeDebugDisplay.h"
#include "cIGZString.h"
#include "cIGZUnknown.h"
#include "cIGZWinMgr.h"
#include "cISC3App.h"
#include "GZServPtrs.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace sc3k::hud
{

namespace
{

// Verified retail SC3KU GZCOM class, service, and interface IDs.
constexpr uint32_t kWnLabelClassId = 0x00000592;
constexpr uint32_t kIIDWnLabelControl = 0x212cdc1f;
constexpr uint32_t kFtAppFontServiceId = 0x3a0add8c;
constexpr uint32_t kFtFontSystemServiceId = 0x20673960;
constexpr uint32_t kIIDFtFontSystem = 0x00673960;

// Verified retail SC3KU GZTOOLSD fallback window class ID.
constexpr uint32_t kWnToolsWindowClassId = 0xc414bae9;

// Unique window IDs owned by SC3K-LiveHUD.
constexpr uint32_t kLiveHudToolsWindowId = 0x5C3B0101;
constexpr uint32_t kLiveHudLabelBaseId = 0x5C3B0200;

// Verified retail GZWin flags.
constexpr uint32_t kWnFlagEnabled = 0x00000002;
constexpr uint32_t kWnFlagDraggable = 0x00000100;
constexpr uint32_t kWnFlagReorderable = 0x00000800;

// Verified retail WnLabel flags & alignment.
constexpr int32_t kWnLabelForwardMessages = 0x00000001;
constexpr int32_t kWnLabelWrapText = 0x00000002;
constexpr int32_t kWnLabelUseFontColors = 0x00010000;
constexpr uint32_t kWnLabelLeftMiddle = 1;

// Verified retail FtFontSystem font types & styles.
constexpr int32_t kFtTypeVariableSans = 1;
constexpr int32_t kFtTypeFixedSerif = 2;
constexpr int32_t kFtTypeFixedSans = 3;
constexpr uint32_t kFtStyleBold = 1;

// Verified retail ApNewscast notification message ID.
constexpr uint32_t kApMsgCreateNotificationWithTickerInfo = 0xa460ed02;

constexpr int32_t kToolsLineHeightPx = 15;
constexpr int32_t kToolsBarHeightPx = 4;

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

bool IsWarningLine(std::string_view line)
{
    return line.find("WARN:") != std::string_view::npos ||
           line.find("DEFICIT") != std::string_view::npos ||
           line.find("STRIKE") != std::string_view::npos ||
           line.find("GARBAGE:") != std::string_view::npos ||
           line.find("JAIL FULL") != std::string_view::npos ||
           line.find("CRIMINALS:") != std::string_view::npos ||
           line.find("CAP:") != std::string_view::npos ||
           line.find("ABAND:") != std::string_view::npos ||
           line.find("AGING:") != std::string_view::npos ||
           line.find("DISASTER") != std::string_view::npos;
}

cIGZUnknown* AcquireOutlineFont(
    cIGZFontSys* fontSys,
    uint32_t fontSize,
    uint32_t style,
    uint32_t nativeColor)
{
    if (!fontSys)
    {
        return nullptr;
    }

    // Prefer VariableSans (clean proportional TrueType), falling back cleanly if unavailable.
    if (cIGZUnknown* f = fontSys->FontAcquire(kFtTypeVariableSans, fontSize, style, nativeColor))
    {
        return f;
    }
    if (cIGZUnknown* f = fontSys->FontAcquire(kFtTypeFixedSans, fontSize, style, nativeColor))
    {
        return f;
    }
    return fontSys->FontAcquire(kFtTypeFixedSerif, fontSize, style, nativeColor);
}

struct ToolsChildList
{
    std::array<cIGZWin*, 8> children{};
    size_t count = 0;
};

bool CollectToolsChild(cIGZWin*, uint32_t, void* childPtr, void* context)
{
    auto* list = static_cast<ToolsChildList*>(context);
    auto* child = static_cast<cIGZWin*>(childPtr);
    if (list && child && list->count < list->children.size())
    {
        list->children[list->count++] = child;
    }
    return true;
}

} // namespace

HudOverlay::HudOverlay() = default;

HudOverlay::~HudOverlay()
{
    Shutdown();
}

bool HudOverlay::EnsureAttached(cIGZCOM* com, const PluginSettings& settings)
{
    if (IsAttached())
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

    if (AttachNativeLabels(com, rootWin, settings))
    {
        return true;
    }

    Logger::Get().Warning("Native WnLabel/FtFontSystem HUD unavailable; falling back to GZTOOLSD overlay.");
    return AttachToolsFallback(com, rootWin, settings);
}

bool HudOverlay::AttachNativeLabels(cIGZCOM* com, cIGZWin* rootWin, const PluginSettings& settings)
{
    cIGZFrameWork* const framework = com ? com->FrameWork() : nullptr;
    if (!framework)
    {
        return false;
    }

    // Acquire retail FtFontSystem service (AppFontService preferred, FontSystemService fallback).
    if (!framework->GetSystemService(kFtAppFontServiceId, kIIDFtFontSystem, fontSys_.AsPPVoid()) || !fontSys_)
    {
        if (!framework->GetSystemService(kFtFontSystemServiceId, kIIDFtFontSystem, fontSys_.AsPPVoid()) || !fontSys_)
        {
            return false;
        }
    }

    const int32_t screenW = std::max<int32_t>(640, rootWin->GetW());
    const int32_t screenH = std::max<int32_t>(480, rootWin->GetH());
    const AdaptiveHudMetrics metrics = HudLayout::ComputeMetrics(screenW, screenH, settings.fontSize);

    // Precompute native 16-bit RGB565 colors for the sleek dark-slate HUD card.
    primaryBgColor_ = rootWin->MakeFillColor(16, 26, 40);
    secondaryBgColor_ = rootWin->MakeFillColor(10, 18, 28);
    warningBgColor_ = rootWin->MakeFillColor(46, 24, 8);
    primaryFgColor_ = rootWin->MakeFillColor(255, 255, 255);
    secondaryFgColor_ = rootWin->MakeFillColor(210, 232, 252);
    warningFgColor_ = rootWin->MakeFillColor(255, 220, 88);

    if (!EnsureFontsForMetrics(metrics, rootWin))
    {
        fontSys_.Reset();
        return false;
    }

    for (size_t i = 0; i < kMaxLines; ++i)
    {
        if (!com->GetClassObject(kWnLabelClassId, kIIDWnLabelControl, labelControls_[i].AsPPVoid()) || !labelControls_[i])
        {
            ShutdownNativeLabels();
            return false;
        }

        cIGZWin* const win = labelControls_[i]->GetWindow();
        if (!win)
        {
            ShutdownNativeLabels();
            return false;
        }

        win->SetID(kLiveHudLabelBaseId + static_cast<uint32_t>(i));
        win->SetFlag(kWnFlagEnabled, false);
        win->SetFlag(kWnFlagDraggable, false);
        win->SetFlag(kWnFlagReorderable, false);

        labelControls_[i]->SetLabelFlag(kWnLabelForwardMessages, true);
        labelControls_[i]->SetLabelFlag(kWnLabelWrapText, false);
        labelControls_[i]->SetBackground(true);
        labelControls_[i]->SetAlignment(kWnLabelLeftMiddle);
        labelControls_[i]->SetGutters(metrics.gutterX, metrics.gutterY);
        labelControls_[i]->SetFont(i == 0 ? primaryFont_ : secondaryFont_);
        labelControls_[i]->SetLabelFlag(kWnLabelUseFontColors, true);
        win->SetFillColor(i == 0 ? primaryBgColor_ : secondaryBgColor_);
        win->SetArea(metrics.marginPx, metrics.marginPx, metrics.marginPx + 64, metrics.marginPx + 20);

        if (!rootWin->ChildAdd(win))
        {
            ShutdownNativeLabels();
            return false;
        }

        win->HideWindow();
        labelWindows_[i] = win;
        lastLabelText_[i].clear();
        lastLabelStyle_[i] = (i == 0) ? RowVisualStyle::Primary : RowVisualStyle::Secondary;
    }

    usingNativeLabels_ = true;
    activeGutterX_ = metrics.gutterX;
    activeGutterY_ = metrics.gutterY;
    lastScreenW_ = screenW;
    lastScreenH_ = screenH;
    lastMode_ = settings.mode;
    lastPos_ = settings.position;
    lastUserFontSize_ = settings.fontSize;
    lastOffsetX_ = settings.offsetX;
    lastOffsetY_ = settings.offsetY;
    barWidthPx_ = metrics.maxCardWidthPx;
    stableCardW_ = 0;
    activeVisibleRows_ = 0;
    visible_ = false;
    needsPullToFront_ = true;
    layoutDirty_ = true;

    Logger::Get().Info(
        "Attached adaptive native WnLabel HUD ("
        + std::to_string(screenW) + "x" + std::to_string(screenH)
        + ", font=" + std::to_string(metrics.fontSize) + "px, anchor="
        + PluginSettings::PositionToString(settings.position) + ").");
    return true;
}

bool HudOverlay::EnsureFontsForMetrics(const AdaptiveHudMetrics& metrics, cIGZWin* rootWin)
{
    if (!fontSys_)
    {
        return false;
    }

    if (primaryFont_ && secondaryFont_ && warningFont_ && activeFontSize_ == metrics.fontSize)
    {
        return true;
    }

    if (rootWin)
    {
        primaryFgColor_ = rootWin->MakeFillColor(255, 255, 255);
        secondaryFgColor_ = rootWin->MakeFillColor(210, 232, 252);
        warningFgColor_ = rootWin->MakeFillColor(255, 220, 88);
    }

    // Use Bold weight without FtStyle::Shadow on the dark opaque HUD panel:
    // - Bold guarantees solid >=2px glyph stems under both Windows GDI and Wine/Proton FreeType
    //   (preventing thin 1px stems from dropping out under GDI chroma-key thresholding).
    // - Omitting FtStyle::Shadow avoids SC3K's (x+1, y+1) black shadow pixels overwriting
    //   adjacent strokes inside glyphs on an already dark background.
    const uint32_t sz = static_cast<uint32_t>(metrics.fontSize);
    cIGZUnknown* newPrimary = AcquireOutlineFont(fontSys_, sz, kFtStyleBold, primaryFgColor_);
    if (!newPrimary)
    {
        return false;
    }

    cIGZUnknown* newSecondary = AcquireOutlineFont(fontSys_, sz, kFtStyleBold, secondaryFgColor_);
    if (!newSecondary)
    {
        newSecondary = newPrimary;
        newSecondary->AddRef();
    }

    cIGZUnknown* newWarning = AcquireOutlineFont(fontSys_, sz, kFtStyleBold, warningFgColor_);
    if (!newWarning)
    {
        newWarning = newPrimary;
        newWarning->AddRef();
    }

    cIGZUnknown* const oldPrimary = primaryFont_;
    cIGZUnknown* const oldSecondary = secondaryFont_;
    cIGZUnknown* const oldWarning = warningFont_;

    primaryFont_ = newPrimary;
    secondaryFont_ = newSecondary;
    warningFont_ = newWarning;
    activeFontSize_ = metrics.fontSize;

    // Rebind all existing labels to the new fonts BEFORE releasing old fonts so
    // FontRelease drops the final refcount cleanly and evicts stale cache entries.
    for (size_t i = 0; i < kMaxLines; ++i)
    {
        if (labelControls_[i])
        {
            cIGZUnknown* targetFont = primaryFont_;
            if (lastLabelStyle_[i] == RowVisualStyle::Secondary)
            {
                targetFont = secondaryFont_;
            }
            else if (lastLabelStyle_[i] == RowVisualStyle::Warning)
            {
                targetFont = warningFont_;
            }
            labelControls_[i]->SetFont(targetFont);
            labelControls_[i]->SetLabelFlag(kWnLabelUseFontColors, true);
        }
    }

    if (oldPrimary)
    {
        fontSys_->FontRelease(oldPrimary);
    }
    if (oldSecondary)
    {
        fontSys_->FontRelease(oldSecondary);
    }
    if (oldWarning)
    {
        fontSys_->FontRelease(oldWarning);
    }

    stableCardW_ = 0;
    return true;
}

void HudOverlay::ReleaseManagedFonts()
{
    for (size_t i = 0; i < kMaxLines; ++i)
    {
        if (labelControls_[i])
        {
            labelControls_[i]->SetFont(nullptr);
        }
    }

    if (fontSys_)
    {
        if (primaryFont_)
        {
            fontSys_->FontRelease(primaryFont_);
        }
        if (secondaryFont_)
        {
            fontSys_->FontRelease(secondaryFont_);
        }
        if (warningFont_)
        {
            fontSys_->FontRelease(warningFont_);
        }
    }
    else
    {
        if (primaryFont_)
        {
            primaryFont_->Release();
        }
        if (secondaryFont_)
        {
            secondaryFont_->Release();
        }
        if (warningFont_)
        {
            warningFont_->Release();
        }
    }

    primaryFont_ = nullptr;
    secondaryFont_ = nullptr;
    warningFont_ = nullptr;
    activeFontSize_ = 0;
}

void HudOverlay::UpdateNativeLabels(
    cIGZWin* rootWin,
    const std::vector<std::string>& lines,
    const PluginSettings& settings)
{
    const size_t count = std::min<size_t>(lines.size(), kMaxLines);
    const int32_t screenW = rootWin ? std::max<int32_t>(640, rootWin->GetW()) : std::max<int32_t>(640, lastScreenW_);
    const int32_t screenH = rootWin ? std::max<int32_t>(480, rootWin->GetH()) : std::max<int32_t>(480, lastScreenH_);
    const AdaptiveHudMetrics metrics = HudLayout::ComputeMetrics(screenW, screenH, settings.fontSize);

    const bool envChanged =
        screenW != lastScreenW_ ||
        screenH != lastScreenH_ ||
        settings.mode != lastMode_ ||
        settings.position != lastPos_ ||
        settings.fontSize != lastUserFontSize_ ||
        settings.offsetX != lastOffsetX_ ||
        settings.offsetY != lastOffsetY_;

    if (envChanged)
    {
        if (screenW != lastScreenW_ || screenH != lastScreenH_)
        {
            Logger::Get().Info(
                "HUD viewport resized to " + std::to_string(screenW) + "x" + std::to_string(screenH)
                + " (font=" + std::to_string(metrics.fontSize) + "px).");
        }
        lastScreenW_ = screenW;
        lastScreenH_ = screenH;
        lastMode_ = settings.mode;
        lastPos_ = settings.position;
        lastUserFontSize_ = settings.fontSize;
        lastOffsetX_ = settings.offsetX;
        lastOffsetY_ = settings.offsetY;
        barWidthPx_ = metrics.maxCardWidthPx;
        stableCardW_ = 0;
        needsPullToFront_ = true;
    }

    if (metrics.fontSize != activeFontSize_)
    {
        EnsureFontsForMetrics(metrics, rootWin);
    }

    if (metrics.gutterX != activeGutterX_ || metrics.gutterY != activeGutterY_)
    {
        for (size_t i = 0; i < kMaxLines; ++i)
        {
            if (labelControls_[i])
            {
                labelControls_[i]->SetGutters(metrics.gutterX, metrics.gutterY);
            }
        }
        activeGutterX_ = metrics.gutterX;
        activeGutterY_ = metrics.gutterY;
        stableCardW_ = 0;
    }

    std::array<int32_t, kMaxLines> rowWidths{};
    std::array<int32_t, kMaxLines> rowHeights{};
    int32_t maxMeasuredW = 32;
    int32_t totalH = 0;

    for (size_t i = 0; i < count; ++i)
    {
        cIGZWinText* const label = labelControls_[i];
        cIGZWin* const win = labelWindows_[i];
        if (!label || !win)
        {
            continue;
        }

        const RowVisualStyle desiredStyle = IsWarningLine(lines[i])
            ? RowVisualStyle::Warning
            : (i == 0 ? RowVisualStyle::Primary : RowVisualStyle::Secondary);

        if (desiredStyle != lastLabelStyle_[i])
        {
            cIGZUnknown* targetFont = primaryFont_;
            uint32_t targetBg = primaryBgColor_;
            if (desiredStyle == RowVisualStyle::Secondary)
            {
                targetFont = secondaryFont_;
                targetBg = secondaryBgColor_;
            }
            else if (desiredStyle == RowVisualStyle::Warning)
            {
                targetFont = warningFont_;
                targetBg = warningBgColor_;
            }
            label->SetFont(targetFont);
            label->SetLabelFlag(kWnLabelUseFontColors, true);
            win->SetFillColor(targetBg);
            lastLabelStyle_[i] = desiredStyle;
        }

        // Measure unwrapped text bounds first; wrap gracefully only if wider than safe viewport.
        if (label->GetLabelFlag(kWnLabelWrapText))
        {
            label->SetLabelFlag(kWnLabelWrapText, false);
        }

        const cRZBaseString gzText(lines[i].data(), lines[i].size());
        label->SetCaption(gzText);
        lastLabelText_[i] = lines[i];
        label->Fit();

        int32_t fitW = win->GetW();
        int32_t fitH = win->GetH();
        if (fitW > metrics.maxCardWidthPx)
        {
            win->SetW(metrics.maxCardWidthPx);
            label->SetLabelFlag(kWnLabelWrapText, true);
            label->Fit();
            fitW = std::min<int32_t>(win->GetW(), metrics.maxCardWidthPx);
            fitH = win->GetH();
        }

        const int32_t minRowH = metrics.fontSize + (2 * static_cast<int32_t>(metrics.gutterY));
        rowWidths[i] = std::clamp<int32_t>(fitW, 32, metrics.maxCardWidthPx);
        rowHeights[i] = std::max<int32_t>(minRowH, fitH);
        maxMeasuredW = std::max<int32_t>(maxMeasuredW, rowWidths[i]);
        totalH += rowHeights[i];
    }

    // Sticky card width hysteresis prevents horizontal micro-jitter when numeric digits change.
    const int32_t bucketW = std::min<int32_t>(
        metrics.maxCardWidthPx,
        ((maxMeasuredW + 23) / 24) * 24);
    if (stableCardW_ <= 0 || maxMeasuredW > stableCardW_ || (stableCardW_ - maxMeasuredW) > 72)
    {
        stableCardW_ = std::max<int32_t>(maxMeasuredW, bucketW);
    }
    const int32_t cardW = std::clamp<int32_t>(stableCardW_, maxMeasuredW, metrics.maxCardWidthPx);

    const HudRect card = HudLayout::ComputeCardRect(
        screenW,
        screenH,
        cardW,
        std::max<int32_t>(1, totalH),
        settings.position,
        metrics,
        settings.offsetX,
        settings.offsetY);

    int32_t curY = card.y;
    for (size_t i = 0; i < count; ++i)
    {
        cIGZWin* const win = labelWindows_[i];
        if (!win)
        {
            continue;
        }
        win->SetArea(card.x, curY, card.x + card.width, curY + rowHeights[i]);
        curY += rowHeights[i];
        if (!win->IsVisible())
        {
            win->ShowWindow();
        }
        win->InvalidateSelf();
    }

    bool hidAnyRow = false;
    for (size_t i = count; i < kMaxLines; ++i)
    {
        if (labelWindows_[i] && labelWindows_[i]->IsVisible())
        {
            labelWindows_[i]->HideWindow();
            hidAnyRow = true;
        }
    }

    if ((envChanged || hidAnyRow) && rootWin)
    {
        rootWin->InvalidateSelf();
    }

    cIGZWinMgrPtr winMgr;
    const bool isModal = winMgr && winMgr->IsModal();
    if ((!visible_ || needsPullToFront_) && !isModal)
    {
        for (size_t i = count; i > 0; --i)
        {
            if (labelWindows_[i - 1])
            {
                labelWindows_[i - 1]->PullToFront();
            }
        }
        needsPullToFront_ = false;
    }

    activeVisibleRows_ = count;
    visible_ = true;
}

void HudOverlay::HideNativeLabels()
{
    bool hidAny = false;
    for (size_t i = 0; i < kMaxLines; ++i)
    {
        if (labelWindows_[i] && labelWindows_[i]->IsVisible())
        {
            labelWindows_[i]->HideWindow();
            hidAny = true;
        }
    }
    if (hidAny)
    {
        cIGZWinMgrPtr winMgr;
        if (winMgr)
        {
            if (cIGZWin* const rootWin = winMgr->GetMainWindow())
            {
                rootWin->InvalidateSelf();
            }
        }
    }
    activeVisibleRows_ = 0;
    visible_ = false;
    needsPullToFront_ = true;
}

void HudOverlay::ShutdownNativeLabels()
{
    HideNativeLabels();
    ReleaseManagedFonts();

    cIGZWinMgrPtr winMgr;
    cIGZWin* const rootWin = winMgr ? winMgr->GetMainWindow() : nullptr;

    for (size_t i = 0; i < kMaxLines; ++i)
    {
        if (labelWindows_[i])
        {
            if (rootWin)
            {
                rootWin->ChildRemove(labelWindows_[i]);
            }
            labelWindows_[i]->Shutdown();
            labelWindows_[i] = nullptr;
        }
        labelControls_[i].Reset();
        lastLabelText_[i].clear();
        lastLabelStyle_[i] = RowVisualStyle::None;
    }

    fontSys_.Reset();
    usingNativeLabels_ = false;
    activeGutterX_ = -1;
    activeGutterY_ = -1;
    stableCardW_ = 0;
}

bool HudOverlay::AttachToolsFallback(cIGZCOM* com, cIGZWin* rootWin, const PluginSettings& settings)
{
    cIGZRealtimeDebugDisplayPtr display;
    if (!display)
    {
        Logger::Get().Warning("cIGZRealtimeDebugDisplay fallback service unavailable.");
        return false;
    }

    if (!com->GetClassObject(kWnToolsWindowClassId, GZIID_cIGZWin, toolsWin_.AsPPVoid()) || !toolsWin_)
    {
        Logger::Get().Error("Failed to instantiate GZTOOLSD WnToolsWindow fallback (0xc414bae9).");
        return false;
    }

    toolsWin_->SetID(kLiveHudToolsWindowId);

    const int32_t screenW = std::max<int32_t>(640, rootWin->GetW());
    const int32_t screenH = std::max<int32_t>(480, rootWin->GetH());
    const AdaptiveHudMetrics metrics = HudLayout::ComputeMetrics(screenW, screenH, settings.fontSize);
    barWidthPx_ = std::max<int32_t>(320, screenW - 260);
    lastScreenW_ = screenW;
    lastScreenH_ = screenH;

    const int32_t initLines = (settings.mode == HudMode::Detailed) ? 4
        : (settings.mode == HudMode::Compact ? 1 : 2);
    const int32_t initH = initLines * kToolsLineHeightPx + (settings.showRciBar ? kToolsBarHeightPx : 0);
    const HudRect rect = HudLayout::ComputeCardRect(
        screenW,
        screenH,
        barWidthPx_,
        initH,
        settings.position,
        metrics,
        settings.offsetX,
        settings.offsetY);
    toolsWin_->SetArea(rect.x, rect.y + initH, rect.x + rect.width, rect.y + initH);

    if (!rootWin->ChildAdd(toolsWin_))
    {
        Logger::Get().Error("Failed to attach fallback WnToolsWindow to SC3K main window.");
        toolsWin_.Reset();
        return false;
    }

    toolsWin_->SetFlag(kWnFlagDraggable, settings.draggable);
    toolsWin_->SetFlag(kWnFlagReorderable, settings.draggable);
    toolsWin_->HideWindow();

    lastPos_ = settings.position;
    lastDraggable_ = settings.draggable;
    lastOffsetX_ = settings.offsetX;
    lastOffsetY_ = settings.offsetY;
    layoutDirty_ = true;

    Logger::Get().Info(
        "Attached fallback GZTOOLSD HUD (" + std::to_string(screenW) + "x" + std::to_string(screenH) + ").");
    return true;
}

void HudOverlay::SyncToolsDisplayItems(size_t targetLineCount, bool wantBarGraph)
{
    cIGZRealtimeDebugDisplayPtr display;
    if (!display)
    {
        return;
    }

    targetLineCount = std::min<size_t>(targetLineCount, kMaxLines);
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

void HudOverlay::ApplyToolsFallbackLayout(
    cIGZWin* rootWin,
    const PluginSettings& settings,
    size_t lineCount,
    bool barActive)
{
    if (!toolsWin_)
    {
        return;
    }

    const int32_t screenW = rootWin ? std::max<int32_t>(640, rootWin->GetW()) : lastScreenW_;
    const int32_t screenH = rootWin ? std::max<int32_t>(480, rootWin->GetH()) : lastScreenH_;
    const AdaptiveHudMetrics metrics = HudLayout::ComputeMetrics(screenW, screenH, settings.fontSize);

    if (screenW != lastScreenW_ || screenH != lastScreenH_ ||
        settings.position != lastPos_ || settings.draggable != lastDraggable_ ||
        settings.offsetX != lastOffsetX_ || settings.offsetY != lastOffsetY_)
    {
        lastScreenW_ = screenW;
        lastScreenH_ = screenH;
        barWidthPx_ = std::max<int32_t>(320, screenW - 260);
        lastPos_ = settings.position;
        lastDraggable_ = settings.draggable;
        lastOffsetX_ = settings.offsetX;
        lastOffsetY_ = settings.offsetY;
        toolsWin_->SetFlag(kWnFlagDraggable, settings.draggable);
        toolsWin_->SetFlag(kWnFlagReorderable, settings.draggable);
        layoutDirty_ = true;
    }

    const int32_t expectedH = static_cast<int32_t>(lineCount) * kToolsLineHeightPx
        + (barActive ? kToolsBarHeightPx : 0);
    const int32_t actualH = toolsWin_->GetH();
    const int32_t effectiveH = (actualH > 0) ? actualH : expectedH;

    const HudRect rect = HudLayout::ComputeCardRect(
        screenW,
        screenH,
        std::min<int32_t>(barWidthPx_, metrics.maxCardWidthPx),
        effectiveH,
        settings.position,
        metrics,
        settings.offsetX,
        settings.offsetY);

    const bool drifted = !settings.draggable && (toolsWin_->GetL() != rect.x || toolsWin_->GetT() != rect.y);
    if (!layoutDirty_ && !drifted)
    {
        return;
    }

    toolsWin_->SetArea(rect.x, rect.y, rect.x + rect.width, rect.y + effectiveH);

    // Explicitly reposition child WnToolsLineWindow instances inside the safe rect so
    // upward expansion in WnToolsWindow::ReconcileItems() can never clip lines above y=0.
    ToolsChildList list;
    toolsWin_->EnumChildren(GZIID_cIGZWin, CollectToolsChild, &list);
    int32_t curY = rect.y;
    for (size_t i = list.count; i > 0; --i)
    {
        cIGZWin* const child = list.children[i - 1];
        const int32_t childH = (child->GetH() > 0) ? child->GetH() : kToolsLineHeightPx;
        child->GZWinMoveTo(rect.x, curY);
        curY += childH;
    }

    if (actualH >= expectedH && list.count >= lineCount)
    {
        layoutDirty_ = false;
    }
}

void HudOverlay::UpdateToolsFallback(
    cIGZWin* rootWin,
    const std::vector<std::string>& lines,
    const std::array<float, 3>& rciBarWidths,
    const PluginSettings& settings)
{
    const size_t count = std::min<size_t>(lines.size(), kMaxLines);
    for (size_t i = 0; i < count; ++i)
    {
        lineBuffers_[i].FromChar(lines[i].c_str(), static_cast<uint32_t>(lines[i].size()));
    }

    rciBarValues_ = rciBarWidths;

    const bool wantBar = settings.showRciBar && (rciBarValues_[0] + rciBarValues_[1] + rciBarValues_[2] > 0.5f);
    SyncToolsDisplayItems(count, wantBar);

    cIGZRealtimeDebugDisplayPtr display;
    if (display && (!visible_ || !display->IsVisible()))
    {
        display->Show();
        visible_ = true;
        layoutDirty_ = true;
    }

    ApplyToolsFallbackLayout(rootWin, settings, count, attachedBarGraph_);
}

void HudOverlay::DetachToolsItems()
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

void HudOverlay::ShutdownToolsFallback()
{
    DetachToolsItems();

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

    cIGZWinMgrPtr winMgr;
    cIGZWin* const rootWin = winMgr ? winMgr->GetMainWindow() : nullptr;

    if (usingNativeLabels_)
    {
        UpdateNativeLabels(rootWin, lines, settings);
    }
    else
    {
        UpdateToolsFallback(rootWin, lines, rciBarWidths, settings);
    }
}

void HudOverlay::KeepPainted()
{
    if (!visible_ || !usingNativeLabels_)
    {
        return;
    }

    for (size_t i = 0; i < activeVisibleRows_; ++i)
    {
        if (labelWindows_[i] && labelWindows_[i]->IsVisible())
        {
            labelWindows_[i]->InvalidateSelf();
        }
    }
}

void HudOverlay::OnCityChanged()
{
    stableCardW_ = 0;
    needsPullToFront_ = true;
    layoutDirty_ = true;
}

void HudOverlay::Hide()
{
    if (!visible_)
    {
        return;
    }

    if (usingNativeLabels_)
    {
        HideNativeLabels();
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

void HudOverlay::Shutdown()
{
    if (usingNativeLabels_)
    {
        ShutdownNativeLabels();
    }
    ShutdownToolsFallback();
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
