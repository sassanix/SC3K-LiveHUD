# SC3K-LiveHUD

Real-time, resolution-adaptive in-game telemetry HUD, exact numeric RCI demand & development-cap tracker, live cashflow/debt readout, proactive city-health alerts, and one-key City Diagnostics Report for **SimCity 3000 Unlimited** — built as a native 32-bit GZCOM DLL plugin (`SC3K-LiveHUD.dll`) on [`sc3k-gzcom-dll`](https://github.com/0xC0000054/sc3k-gzcom-dll).

Renders natively inside SC3K's own DirectDraw/GZWin renderer (`WnLabel` + `FtFontSystem` TrueType outline fonts, with an automatic `GZTOOLSD` fallback) with **zero external overlays or DirectX hooks**, so it works identically on **Windows 10/11** (fullscreen, windowed, `cnc-ddraw`, `ddraw-compat`, `dgVoodoo2`) and **Linux (Steam / Proton + Gamescope)**.

---

## Features

- **Resolution-Adaptive Native HUD (`v1.1.0+`):**
  - **Auto-scales typography & padding** to your live game resolution (`12px` at 600p, `14px` at 720p, `16px` at 1080p, `20px` at 1440p / `3440×1440` ultrawide, `26px` at 4K) — or pick any manual size (`10`–`36` px) live via `HudScale`.
  - **Auto-sized sleek dark-slate card** that fits tightly around your telemetry lines instead of spanning the whole screen, wraps cleanly on narrow resolutions (`800×600`), and uses sticky width hysteresis to prevent horizontal jitter as numbers tick.
  - **5 Viewport Anchors** (`top_left`, `top_center`, `top_right`, `bottom_left`, `bottom_center`) plus optional `offset_x`/`offset_y`, mathematically clamped inside the safe city viewport so the HUD **never clips off any edge** and **never overlaps SC3K's right vertical toolbar or bottom status/ticker bar**.
  - **Click-through & non-intrusive:** Forwards mouse clicks and wheel events directly to the city map, and stays cleanly behind opened dialogs (Budget, Advisors, City Diagnostics Report).
  - **Live Alert Highlighting:** Rows with active warnings automatically highlight in bold warm amber.
- **4 Live HUD Layouts** (switch instantly with `Alt+H` or `HudMode`):
  - **`compact` (1 line):** Treasury Funds, Projected Annual Net Cashflow, Population, Numeric RCI Demand, Mayor Approval, Active Warnings, FPS.
  - **`standard` (2 lines — default):** Adds Bond Debt, **exact R / C / I Development Cap %** (hidden in vanilla SC3K!), Workforce EQ & Life Expectancy, Average Land Value, Crime Index, Police/Fire Coverage %, Air/Water Pollution, and Abandoned Tile Count.
  - **`detailed` (4-line Mayor Dashboard):** Adds Date & Simulation Speed, R/C/I Jobs & Workforce %, School/College/Hospital/Jail occupancy vs. capacity, Free Landfill %, Uncollected Garbage, Active View, and System Status.
  - **`off`:** Hidden (while still allowing `Alt+J` Diagnostics Report and optional News Ticker alerts).
- **Proactive City-Health Alerts (HUD + Cooldown-Throttled News Ticker):**
  - Civic strikes (**Police, Fire, Schools, Colleges, Health**)
  - Projected annual **budget deficit**
  - **R / C / I development caps** nearing 100% (`>= 95%` default — tells you *before* growth silently stalls!)
  - **Uncollected garbage** or **critically low landfill space** (`<= 15%`)
  - **Jail overcrowding** or **criminals at large**
  - **Rising zone abandonment**
  - **Aging water treatment, incinerator, or recycling facilities**
- **One-Key City Diagnostics Report (`Alt+J` or `HudReport`):** Opens a clean, formatted multi-section breakdown of your city's economy, RCI demand/caps, civic capacities, environment, and active warnings.
- **Zero Hotkey Conflicts:** Uses only `Alt+H`, `Alt+Shift+H`, and `Alt+J` — completely conflict-free alongside [`SC3K-ModernCamera`](https://github.com/UncleUncleRj/SC3K-ModernCamera), [`SC3K-ModernHotkeys`](https://github.com/sassanix/SC3K-ModernHotkeys), [`SC3K-SmartMayor`](https://github.com/sassanix/SC3K-SmartMayor), and [`SC3K-CustomMusic`](https://github.com/sassanix/SC3K-CustomMusic).

---

## Example HUD Output

**Standard (2 lines):**
```text
Funds: $48,250 (+$4,800/yr) | Pop: 24,500 | RCI: R+1,450 C+620 I-180 | Cap: R:42% C:55% I:38% | 60 FPS
Appr: +72 | EQ: 118 LE: 82 | LV: 98 | Crime: 8 (Pol 91% Fire 94%) | Air: 14 H2O: 6 | Aband: 0
```

**Detailed (4 lines):**
```text
1924-06-15 [Cheetah] | Funds: $48,250 | Est: +$4,800/yr (+$400/mo) | YTD: +$2,400 | Debt: $0 | 60 FPS
R: 24,500 (Dem +1,450, Cap 42%) | C: 8,200 (+620, 55%) | I: 6,300 (-180, 38%) | Work: 56% | Undevel: 120 Aband: 0
Appr: +72 | EQ: 118 LE: 82 | Sch: 1100/1500 Col: 320/600 Hosp: 420/900 | Pol: 91% (Jail 12/60) Fire: 94%
LV: 98 | Crime: 8 | Air: 14 H2O: 6 | Landfill: 82% free (Uncoll: 0) | View: Surface | Status: OK
```

---

## Installation

### Prerequisites

`SC3K-LiveHUD.dll` is a standard GZCOM DLL plugin that requires `SC3U.exe` to load DLL plugins (e.g. via [`simcity-3000-modern-suite`](https://github.com/sassanix/simcity-3000-modern-suite) or [SimCity 3000 Modern Patch](https://github.com/sassanix/simcity-3000-modern-patch)).

### Windows 10 / 11

1. Download `SC3K-LiveHUD-win32.zip` from [Releases](https://github.com/sassanix/SC3K-LiveHUD/releases) and extract it.
2. Run the PowerShell installer (or copy `SC3K-LiveHUD.dll` directly into `<SC3KU>\Apps\`):
   ```powershell
   .\tools\install.ps1
   ```
   *(Pass `-GameDir "D:\Games\SimCity 3000 Unlimited"` for custom install paths, or `-Uninstall` to remove.)*

### Linux (Steam / Proton)

1. Download and extract `SC3K-LiveHUD-win32.zip` from [Releases](https://github.com/sassanix/SC3K-LiveHUD/releases).
2. Run the installer:
   ```bash
   ./tools/install.sh
   ```
   *(Pass `--game-dir "/path/to/SimCity 3000 Unlimited"` for custom Steam libraries, or `--uninstall` to remove.)*

---

## Controls & In-Game Commands

### Hotkeys
| Key | Action |
|---|---|
| `Alt+H` | Cycle HUD layout (`standard → detailed → compact → off`) |
| `Alt+Shift+H` | Quick toggle HUD On / Off |
| `Alt+J` | Open Full City Diagnostics Report dialog |

### Cheat Box Commands (`Ctrl+Alt+Shift+C`)
| Command | Description |
|---|---|
| `LiveHud` | Toggle HUD On / Off |
| `HudMode <compact\|standard\|detailed\|off>` | Switch HUD layout live |
| `HudPos <top_left\|top_center\|top_right\|bottom_left\|bottom_center>` | Anchor HUD cleanly inside the safe viewport (`tl`, `tc`, `tr`, `bl`, `bc`, `top`, `bottom` also work) |
| `HudScale <auto\|10-36>` | Switch between automatic resolution scaling (`auto`) or a custom pixel font size (`10`–`36`) |
| `HudAlerts` | Toggle proactive News Ticker alerts On / Off |
| `HudReport` | Open Full City Diagnostics Report dialog |
| `HudReload` | Hot-reload `SC3K-LiveHUD.ini` without restarting |
| `HudHelp` | Show quick reference, active resolution font size, and config path |

---

## Configuration (`SC3K-LiveHUD.ini`)

The plugin looks for its config file in this order:
1. `<SC3KU>\Apps\SC3K-LiveHUD.ini` *(portable, next to the DLL)*
2. `<Documents>\SimCity\SC3K-LiveHUD\SC3K-LiveHUD.ini` *(auto-created on first run)*

See [`config/SC3K-LiveHUD.ini.example`](config/SC3K-LiveHUD.ini.example) for all `[general]` and `[alerts]` options (adaptive `font_size`, 5 anchor positions, `offset_x`/`offset_y`, refresh interval, alert thresholds, and cooldown seconds).

---

## Building from Source

> **Important ABI note:** Retail `SC3U.exe` is a 32-bit MSVC x86 executable. Release DLLs **must** be built with **MSVC Win32 (`-A Win32`)** so x86 `__thiscall` and virtual method table layouts match `SC3U.exe`.

### Windows (MSVC Win32)

```powershell
cmake -B build -A Win32 -DSC3K_BUILD_PLUGIN=ON -DSC3K_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Output DLL: `build\Release\SC3K-LiveHUD.dll` (statically linked `/MT` — zero VC++ runtime DLL dependencies).

### Linux (Native C++ Unit Tests)

```bash
cmake -B build-linux -DSC3K_BUILD_PLUGIN=OFF -DSC3K_BUILD_TESTS=ON
cmake --build build-linux -j
ctest --test-dir build-linux --output-on-failure
```

---

## Credits & License

- `SC3K-LiveHUD` original source code is licensed under the **MIT License** ([`LICENSE`](LICENSE)).
- Uses [`0xC0000054/sc3k-gzcom-dll`](https://github.com/0xC0000054/sc3k-gzcom-dll) (LGPL-2.1-or-later) — see [`THIRD_PARTY_NOTICES.txt`](THIRD_PARTY_NOTICES.txt).
