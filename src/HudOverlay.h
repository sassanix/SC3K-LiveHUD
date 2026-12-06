#pragma once

#include "HudLayout.h"
#include "PluginSettings.h"

#include "cIGZWin.h"
#include "cRZAutoRefCount.h"
#include "cRZBaseString.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class cIGZCOM;
class cIGZString;
class cIGZUnknown;
class cISC3App;

namespace sc3k::hud
{

// Retail SC3KU cIGZFontSys interface (IID 0x00673960).
// IMPORTANT: Keep FontAcquire overloads in this exact declaration order so MSVC Win32
// places FontAcquire(const cIGZString&) at slot +20 and FontAcquire(type, size, style, color)
// at slot +24, matching retail SC3U.exe's vtable byte-for-byte.
class cIGZFontSys : public cIGZUnknown
{
public:
    virtual bool Init() = 0;
    virtual bool Shutdown() = 0;
    virtual cIGZUnknown* FontAcquire(int32_t type, uint32_t size, uint32_t style, uint32_t color) = 0;
    virtual cIGZUnknown* FontAcquire(const cIGZString& filename) = 0;
    virtual uint32_t FontRelease(cIGZUnknown* font) = 0;
    virtual uint8_t FontSetName(int32_t type, const cIGZString& name) = 0;
    virtual uint8_t FontGetName(int32_t type, cIGZString* name) = 0;
};

// Retail SC3KU WnLabelControl / cIGZWinText interface (IID 0x212cdc1f).
// IMPORTANT: Keep consecutive overload pairs in this exact declaration order so MSVC Win32
// generates the exact retail vtable layout for GZWIND WnLabel.
class cIGZWinText : public cIGZUnknown
{
public:
    virtual cIGZWin* GetWindow() = 0;
    virtual void SetCaption(const cIGZString& text) = 0;
    virtual bool Fit() = 0;
    virtual bool GetLabelFlag(int32_t mask) = 0;
    virtual bool SetLabelFlag(int32_t mask, bool enabled) = 0;
    virtual bool SetTextColor(uint32_t color) = 0;
    virtual bool SetTextColor(int32_t index, uint32_t color) = 0;
    virtual bool GetTextColor(uint32_t* color) = 0;
    virtual bool GetTextColor(int32_t index, uint32_t* color) const = 0;
    virtual bool ClearTextColor() = 0;
    virtual bool ClearTextColor(int32_t index) = 0;
    virtual bool SetBackground(bool enabled) = 0;
    virtual bool IsBackgroundOpaque() = 0;
    virtual bool SetFont(cIGZUnknown* font) = 0;
    virtual bool SetAlignment(uint32_t alignment) = 0;
    virtual bool SetGutters(int8_t horizontal, int8_t vertical) = 0;
    virtual bool GetGutters(int8_t* horizontal, int8_t* vertical) = 0;
    virtual bool SetTextOffsets(int8_t horizontal, int8_t vertical) = 0;
    virtual bool GetTextOffsets(int8_t* horizontal, int8_t* vertical) = 0;
};

// Renders a resolution-adaptive, auto-sized HUD natively inside SC3KU using
// SC3K's built-in WnLabel (0x00000592 / IID 0x212cdc1f) + FtFontSystem
// scalable TrueType outline fonts, with an automatic WnToolsWindow fallback.
// Also posts proactive News Ticker alerts and modal diagnostics dialogs.
class HudOverlay
{
public:
    static constexpr size_t kMaxLines = 4;

    HudOverlay();
    ~HudOverlay();

    bool EnsureAttached(cIGZCOM* com, const PluginSettings& settings);
    void Update(
        cIGZCOM* com,
        const std::vector<std::string>& lines,
        const std::array<float, 3>& rciBarWidths,
        const PluginSettings& settings);
    void KeepPainted();
    void OnCityChanged();
    void Hide();
    void Shutdown();

    bool IsAttached() const { return usingNativeLabels_ || (toolsWin_ != nullptr); }
    bool UsingNativeLabels() const { return usingNativeLabels_; }
    int32_t BarTargetWidthPx() const { return barWidthPx_; }
    int32_t ActiveFontSize() const { return activeFontSize_; }

    static bool PostNewsTicker(cISC3App* app, const std::string& text, bool isAlert = true);
    static void ShowDialog(const std::string& caption, const std::string& body, bool warning = false);

private:
    enum class RowVisualStyle : uint8_t
    {
        None = 0,
        Primary,
        Secondary,
        Warning,
    };

    // Primary renderer: native WnLabel rows + scalable FtFontSystem outline fonts
    bool AttachNativeLabels(cIGZCOM* com, cIGZWin* rootWin, const PluginSettings& settings);
    bool EnsureFontsForMetrics(const AdaptiveHudMetrics& metrics, cIGZWin* rootWin);
    void ReleaseManagedFonts();
    void UpdateNativeLabels(
        cIGZWin* rootWin,
        const std::vector<std::string>& lines,
        const PluginSettings& settings);
    void HideNativeLabels();
    void ShutdownNativeLabels();

    // Fallback renderer: GZTOOLSD WnToolsWindow with child-position hardening
    bool AttachToolsFallback(cIGZCOM* com, cIGZWin* rootWin, const PluginSettings& settings);
    void UpdateToolsFallback(
        cIGZWin* rootWin,
        const std::vector<std::string>& lines,
        const std::array<float, 3>& rciBarWidths,
        const PluginSettings& settings);
    void SyncToolsDisplayItems(size_t targetLineCount, bool wantBarGraph);
    void ApplyToolsFallbackLayout(
        cIGZWin* rootWin,
        const PluginSettings& settings,
        size_t lineCount,
        bool barActive);
    void DetachToolsItems();
    void ShutdownToolsFallback();

    // Native WnLabel state
    bool usingNativeLabels_ = false;
    cRZAutoRefCount<cIGZFontSys> fontSys_;
    cIGZUnknown* primaryFont_ = nullptr;
    cIGZUnknown* secondaryFont_ = nullptr;
    cIGZUnknown* warningFont_ = nullptr;
    std::array<cRZAutoRefCount<cIGZWinText>, kMaxLines> labelControls_;
    std::array<cIGZWin*, kMaxLines> labelWindows_{};
    std::array<std::string, kMaxLines> lastLabelText_;
    std::array<RowVisualStyle, kMaxLines> lastLabelStyle_{
        RowVisualStyle::None,
        RowVisualStyle::None,
        RowVisualStyle::None,
        RowVisualStyle::None
    };

    uint32_t primaryBgColor_ = 0;
    uint32_t secondaryBgColor_ = 0;
    uint32_t warningBgColor_ = 0;
    uint32_t primaryFgColor_ = 0;
    uint32_t secondaryFgColor_ = 0;
    uint32_t warningFgColor_ = 0;

    size_t activeVisibleRows_ = 0;
    int32_t activeFontSize_ = 0;
    int8_t activeGutterX_ = -1;
    int8_t activeGutterY_ = -1;
    int32_t stableCardW_ = 0;
    bool needsPullToFront_ = true;

    // Fallback WnToolsWindow state
    cRZAutoRefCount<cIGZWin> toolsWin_;
    std::array<cRZBaseString, kMaxLines> lineBuffers_;
    std::array<float, 3> rciBarValues_{ 0.0f, 0.0f, 0.0f };
    size_t attachedLineCount_ = 0;
    bool attachedBarGraph_ = false;

    // Shared layout state
    bool visible_ = false;
    HudMode lastMode_ = HudMode::Standard;
    HudPosition lastPos_ = HudPosition::TopLeft;
    int lastUserFontSize_ = 0;
    int lastOffsetX_ = 0;
    int lastOffsetY_ = 0;
    bool lastDraggable_ = false;
    int32_t lastScreenW_ = 0;
    int32_t lastScreenH_ = 0;
    int32_t barWidthPx_ = 540;
    bool layoutDirty_ = true;
};

} // namespace sc3k::hud
