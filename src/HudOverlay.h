#pragma once

#include "PluginSettings.h"

#include "cIGZWin.h"
#include "cRZAutoRefCount.h"
#include "cRZBaseString.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

class cIGZCOM;
class cISC3App;

namespace sc3k::hud
{

// Renders live HUD rows natively inside SC3KU using the built-in GZTOOLSD
// cIGZRealtimeDebugDisplay service + WnToolsWindow child widget, plus posts
// News Ticker alerts and modal diagnostics dialogs.
class HudOverlay
{
public:
    static constexpr size_t kMaxLines = 4;

    bool EnsureAttached(cIGZCOM* com, const PluginSettings& settings);
    void Update(
        cIGZCOM* com,
        const std::vector<std::string>& lines,
        const std::array<float, 3>& rciBarWidths,
        const PluginSettings& settings);
    void Hide();
    void Shutdown();

    bool IsAttached() const { return toolsWin_ != nullptr; }
    int32_t BarTargetWidthPx() const { return barWidthPx_; }

    static bool PostNewsTicker(cISC3App* app, const std::string& text, bool isAlert = true);
    static void ShowDialog(const std::string& caption, const std::string& body, bool warning = false);

private:
    void ApplyWindowLayout(const PluginSettings& settings, size_t lineCount, bool barActive);
    void SyncDisplayItems(size_t targetLineCount, bool wantBarGraph);
    void DetachAllItems();

    cRZAutoRefCount<cIGZWin> toolsWin_;
    std::array<cRZBaseString, kMaxLines> lineBuffers_;
    std::array<float, 3> rciBarValues_{ 0.0f, 0.0f, 0.0f };

    size_t attachedLineCount_ = 0;
    bool attachedBarGraph_ = false;
    bool visible_ = false;

    HudPosition lastPos_ = HudPosition::Top;
    bool lastDraggable_ = false;
    int32_t lastScreenW_ = 0;
    int32_t lastScreenH_ = 0;
    int32_t barWidthPx_ = 540;
    bool layoutDirty_ = true;
};

} // namespace sc3k::hud
