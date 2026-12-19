# PSP XMB Menu

A native Geometry Dash recreation of the Sony PSP **XrossMediaBar (XMB)**, built with the
Geode SDK. No PSP firmware code is executed or embedded: every firmware-derived file lives
outside the mod package in Geode's config directory and is loaded at runtime. Every external
asset is optional and has a procedural / built-in fallback.

- **Mod ID:** `itzapril28.playstation-ui` (kept from the project's existing `mod.json`)
- **Target:** Geometry Dash **2.2091**, Geode SDK **6.0.0**
- **Entry modes:** a **PSP** button on the main menu (default), replacing the main menu, or
  disabled — selectable in Geode mod settings
- **Asset root:** `<Geometry Dash>/geode/config/itzapril28.playstation-ui/psp_xmb/`

> The project directory already contained `EBOOT.PBP`, `mod.json`, and the template mod files, so
> I used that existing mod ID and target versions instead of the bracketed placeholders in the
> brief. If you change the ID in `mod.json`, the config folder name changes to match.

---

## 0. What was verified about the supplied `EBOOT.PBP`

The file at the project root was inspected without executing or modifying it:

| Check | Result |
|---|---|
| Size | `32,580,549` bytes (~31.1 MiB) |
| PBP magic | `00 50 42 50` (`\0PBP`) |
| PBP version | `1.0` (`0x00010000`) |
| `PARAM.SFO` | `TITLE = PSP™ Update ver 6.61`, `DISC_ID = MSTKUPDATE`, `CATEGORY = MG` |
| `DATA.PSAR` offset | `0x577635` (magic `PSAR`) |

So this is an official **PSP firmware updater for 6.61**. The checklist below is written for this
exact file. The extraction only decrypts/unpacks static data and never boots the updater.

---

## 1. Extraction and conversion checklist for `EBOOT.PBP`

### Tools used

| Purpose | Tool | Notes |
|---|---|---|
| Unpack PBP/PSAR (firmware updater) | **pspdecrypt 1.0** (John-K) | CLI; takes PBP or PSAR directly. Windows zip is published on its GitHub releases. |
| Alternative firmware unpacker | **PPSSPPHeadless** | `--unpack-updater` flag; build the `PPSSPPHeadless` target from PPSSPP or use a recent build that includes it. |
| Dump RCO XML + images/sounds | **RCOMage 1.1.1** | Handles PSP RCOs; bundles/uses GimConv for GIM conversion. GUI also available. |
| Older RCO fallback | **RCO Editor 1.15c** | Good for previewing icons and GIM↔BMP export if RCOMage/GimConv misbehaves on one RCO. |
| GIM → PNG (if raw GIMs are exported) | RCOMage's bundled GimConv, or RCO Editor BMP export | If the dump already contains PNGs, no extra step is needed. |
| BMP → PNG, image checks | **ImageMagick 7** (`magick`) | `magick`, `magick identify`. |
| VAG → WAV | **vgmstream-cli** | `vgmstream-cli -i -o out.wav in.vag`; `-i` ignores loop points. RCOMage may already export WAV. |
| TTF → BMFont (optional font) | **fontbm** | Text-format `.fnt` + `_0.png` pages. |

Useful references: [PPSSPP's PSAR format notes](https://github.com/hrydgard/ppsspp/blob/master/docs/PsarFileFormat.md),
[pspdecrypt 1.0 release](https://github.com/John-K/pspdecrypt/releases), [RCOMage on GameBrew](https://www.gamebrew.org/wiki/RCOMage_PSP),
[vgmstream usage](https://github.com/vgmstream/vgmstream/blob/master/doc/USAGE.md), [fontbm](https://github.com/tinic/fontbm).

### Step 1 — Unpack the firmware resources (do not run the updater)

Work in a scratch folder (for example `psp_work\`). Keep it outside the mod's `resources/`
folder and outside any `.geode` package.

**Primary method — pspdecrypt 1.0 (Windows):**

```powershell
# Run from the project root. Adjust tool paths to where you installed them.
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$work    = "$project\psp_work"
$extract = "$work\extract"
New-Item -ItemType Directory -Force $extract | Out-Null

# --psar-only skips the updater executable and unpacks only the PSAR data.
& "C:\Tools\pspdecrypt\pspdecrypt.exe" --psar-only --outdir="$extract" "$project\EBOOT.PBP"
```

If the Windows build of pspdecrypt is missing runtime DLLs, keep the whole extracted release
folder together (do not copy only the `.exe`).

**Alternative — PPSSPPHeadless (if you have/build it):**

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$extract = "$project\psp_work\extract"
# 01g = PSP-1000. Choose the model list that matches your own PSP if you want
# model-specific files; 01g is normally sufficient for the XMB resources used here.
& "C:\Tools\PPSSPPHeadless\PPSSPPHeadless.exe" --unpack-updater="$extract" --unpack-updater-model=01g "$project\EBOOT.PBP"
```

PPSSPP's `PPSSPPHeadless` supports PBP, bare PSAR (`PSAR` magic) and `DATA.BIN` disc updaters.
See the [PSAR format documentation](https://github.com/hrydgard/ppsspp/blob/master/docs/PsarFileFormat.md)
for details and for naming differences between firmware generations. Recent PPSSPP GUI builds may
also offer to unpack an updater when you open it; that writes into PPSSPP's own NAND directory.

**Verify that the files we need are present:**

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$extract = "$project\psp_work\extract"
$required = @(
    "flash0\vsh\resource\topmenu_icon.rco",
    "flash0\vsh\resource\topmenu_plugin.rco",
    "flash0\vsh\resource\system_plugin.rco",
    "flash0\vsh\resource\system_plugin_fg.rco",
    "flash0\vsh\resource\01-12.bmp",
    "flash0\font\ltn0.pgf"
)
foreach ($rel in $required) {
    "{0,-6} {1}" -f (Test-Path (Join-Path $extract $rel)), $rel
}
```

Every line should read `True`. If the filenames have a different prefix (for example no `flash0\`),
search for them:

```powershell
Get-ChildItem $extract -Recurse -File -Include topmenu_icon.rco,topmenu_plugin.rco,system_plugin.rco,01-12.bmp,ltn0.pgf |
    Select-Object FullName
```

If pspdecrypt reports an error, try the same file with PPSSPPHeadless. If you already have a
pre-extracted `flash0` tree on disk, set `$extract` to that tree's parent.

### Step 2 — Dump the RCO files (icons, sounds, XML layout data)

`topmenu_icon.rco` holds the category-row images. `topmenu_plugin.rco` holds the XMB text and
page/object data (including positions/spacing you can use in `layout.json`). `system_plugin.rco`
holds system sounds and other UI resources.

**RCOMage (recommended, GUI or CLI):**

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$work    = "$project\psp_work"
$extract = "$work\extract"
$rco     = "$work\rco"
New-Item -ItemType Directory -Force "$rco\icon", "$rco\plugin", "$rco\system" | Out-Null

# Run RCOMage from its own folder so it finds its GimConv files. The second
# argument is the XML output; --resdir is the resource output folder.
Push-Location "C:\Tools\rcomage"
.\rcomage.exe dump "$extract\flash0\vsh\resource\topmenu_icon.rco"   "$rco\icon\topmenu_icon.xml"     --resdir "$rco\icon\resources"
.\rcomage.exe dump "$extract\flash0\vsh\resource\topmenu_plugin.rco" "$rco\plugin\topmenu_plugin.xml" --resdir "$rco\plugin\resources"
.\rcomage.exe dump "$extract\flash0\vsh\resource\system_plugin.rco"  "$rco\system\system_plugin.xml"  --resdir "$rco\system\resources"
Pop-Location
```

In the GUI, open the **Dump** tab, select the RCO, choose an XML destination and resource folder,
then click **Dump**. RCOMage runs GimConv per image, so allow some time; converting one RCO at a
time avoids GimConv timeouts. Output filenames are listed in the XML as `src="Images\..."` (or in
the resource folder) — use those rather than guessing.

**RCO Editor fallback:** open an RCO, preview the image resources, and export the icons you need
as BMP (it can also extract the RCO data). RCO Editor is older than RCOMage; prefer RCOMage for
6.61, and use RCO Editor only if an image fails to convert.

**Layout XML:** inspect `topmenu_plugin.xml` for page/object coordinates and scale values. XMB XML
values are not all absolute screen positions; resolve offsets to a final 480×272 top-left position
before putting them into `layout.json` (see §5). The XML is also useful merely as a reference for
spacing, highlight sizes and icon sizes.

### Step 3 — Produce the four main category icons

The mod deliberately chooses its own themed category names, so map the extracted category-row
images by role and rename them. RCOMage/GimConv usually exports PNGs directly; if the dump gives
raw `.gim` files, convert them with GimConv (RCOMage's `extract`/GUI conversion) or open the RCO
in RCO Editor and export BMPs.

| Destination in `psp_xmb/icons/` | Pick this kind of PSP icon | Notes |
|---|---|---|
| `play.png` | **Game** category icon (UMD/gamepad/play symbol) | Represents Official Levels, Search, Creator Hub, Icon Garage. |
| `profile.png` | **Profile / Friends / user** category icon | Represents My Profile and Player Info. |
| `theme.png` | **Theme / Photo / colour** category icon | Represents the theme presets. |
| `system.png` | **Settings / toolbox / gear** category icon | Represents Game Options, Reload, About, Exit. |

Optional submenu icons are looked up as `icons/sub_<item-id>.png`. Any that are missing are simply
not drawn (there is no broken placeholder). The available IDs are:

`official-levels`, `search-online`, `creator-hub`, `icon-garage`, `my-profile`, `player-info`,
`monthly`, `classic-blue`, `midnight`, `ruby-red`, `emerald`, `sunset-gold`, `game-options`,
`reload-assets`, `about`, `exit`.

For example, a small icon for "Official Levels" would be `icons/sub_official-levels.png`.
Recommended source size for category icons is the original 48×48 category-row art; the mod scales
icons to fit and keeps their aspect ratio.

If you get BMPs with alpha from RCO Editor, convert them with a forced 32-bit RGBA PNG:

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$pspXmb  = "$project\psp_work\psp_xmb"
New-Item -ItemType Directory -Force "$pspXmb\icons" | Out-Null
magick "$project\psp_work\bmp\game.bmp"    PNG32:"$pspXmb\icons\play.png"
magick "$project\psp_work\bmp\profile.bmp" PNG32:"$pspXmb\icons\profile.png"
magick "$project\psp_work\bmp\theme.bmp"   PNG32:"$pspXmb\icons\theme.png"
magick "$project\psp_work\bmp\system.bmp"  PNG32:"$pspXmb\icons\system.png"

# If RCOMage already produced PNGs, Copy-Item is all that is needed.
```

Check dimensions and alpha channels:

```powershell
Get-ChildItem "$pspXmb\icons\*.png" | ForEach-Object {
    magick identify -format "%f  %wx%h  %[channels]  %[bit-depth]-bit`n" $_.FullName
}
```

Expect `srgba` (or another alpha channel). A quick visual alpha check:

```powershell
magick "$pspXmb\icons\play.png" -background Magenta -alpha remove -alpha off "$project\psp_work\play.alpha-check.png"
```

If the transparent background turns black instead of magenta, the alpha channel was lost during
export. Fix that before using the icon; see the troubleshooting table.

### Step 4 — Sound effects: `move.wav`, `confirm.wav`, `cancel.wav`, `option.wav`

RCOMage's `system_plugin.rco` dump will contain sound resources. Some builds write WAVs directly;
others write `.vag`. Audition the extracted cues (RCOMage/RCO Editor preview, or any player) and
pick the four that feel like a cursor move tick, a confirm chime, a cancel/back blip and an option
toggle. Copy/rename the chosen files:

- `sfx/move.wav` — category/item navigation
- `sfx/confirm.wav` — Enter/Space/confirm action, scene change
- `sfx/cancel.wav` — Esc/Backspace/back, Exit, cancel cues
- `sfx/option.wav` — changing a theme

If a resource is a raw `.vag`, convert it to PCM WAV:

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$work    = "$project\psp_work"
$pspXmb  = "$work\psp_xmb"
$sound   = "$work\rco\system\resources"
New-Item -ItemType Directory -Force "$pspXmb\sfx" | Out-Null
# -i ignores loop points. vgmstream-cli supports Sony PS-ADPCM/VAG.
vgmstream-cli -i -o "$pspXmb\sfx\move.wav"    "$sound\<cursor-move>.vag"
vgmstream-cli -i -o "$pspXmb\sfx\confirm.wav" "$sound\<confirm>.vag"
vgmstream-cli -i -o "$pspXmb\sfx\cancel.wav"  "$sound\<cancel>.vag"
vgmstream-cli -i -o "$pspXmb\sfx\option.wav"  "$sound\<option>.vag"
```

Verify the result is a RIFF/WAVE file, not a renamed VAG:

```powershell
Format-Hex -Path "$pspXmb\sfx\move.wav" -Count 12
# Expected: 52 49 46 46 ... 57 41 56 45 ("RIFF" ... "WAVE")
```

If your dump produced WAVs already, just copy and rename them. `sfx/` is entirely optional; missing
files are silent. The mod stages a content-hashed copy into its Geode temp directory before
playing it with `FMODAudioEngine`, which is what makes "Reload Local Assets" able to replace WAVs
without restarting GD.

### Step 5 — Monthly colour swatches: `01-12.bmp` → `theme/01-12.png`

```powershell
$project = "C:\Users\josht\computer stuff\geode mods\Playstation UI"
$pspXmb  = "$project\psp_work\psp_xmb"
$extract = "$project\psp_work\extract"
New-Item -ItemType Directory -Force "$pspXmb\theme" | Out-Null
magick "$extract\flash0\vsh\resource\01-12.bmp" -alpha off PNG24:"$pspXmb\theme\01-12.png"
magick identify "$pspXmb\theme\01-12.png"
```

The mod accepts **either** one row of 12 swatches (left → right = January → December) **or** one
column of 12 swatches (top → bottom = January → December). It detects the orientation from the
image aspect ratio and samples the centre pixel of the entry for the current local calendar month
(`tm_mon`, 0–11). Keep all 12 swatches opaque and equal-sized. If your BMP is some other grid
(such as 4×3), reflow it to a 12×1 horizontal strip first; arbitrary grids are intentionally not
guessed. Missing/invalid `01-12.png` falls back to a built-in 12-colour palette.

### Step 6 — Optional font (`font/xmb.fnt` + `font/xmb_0.png`)

**Read this before spending time on the PGF file.** `ltn0.pgf` is a Sony PSP **raster** glyph store
(4bpp glyph bitmaps + metrics), not a TrueType outline font. Common PGF tooling goes in the other
direction:

- `pgftool`: `ttf_pgf input.ttf output.pgf` converts TTF → PGF; `dump_pgf -h ltn0.pgf` and
  `dump_pgf -c ltn0.pgf` inspect the PGF (glyph metrics / character list).
- There is no maintained, trustworthy one-command `ltn0.pgf → TTF` converter. A "PGF to TTF"
  download should be treated as suspect.

Therefore the practical, supported route is one of:

1. **Use the built-in fallback (recommended).** Do nothing. The mod uses `chatFont.fnt`; all
   labels remain clean and validated.
2. **Generate a BMFont from a TTF you are licensed to use.** The UI only needs the final BMFont;
   the "TTF" intermediate is not required by the mod. For example:

   ```powershell
   $pspXmb = "C:\Users\josht\computer stuff\geode mods\Playstation UI\psp_work\psp_xmb"
   New-Item -ItemType Directory -Force "$pspXmb\font" | Out-Null
   fontbm --font-file ".\your-font.ttf" --output ".\xmb" --font-size 32 --chars 32-126 --data-format txt --padding-up 2 --padding-right 2 --padding-down 2 --padding-left 2
   Copy-Item ".\xmb.fnt"   "$pspXmb\font\xmb.fnt"
   Copy-Item ".\xmb_0.png" "$pspXmb\font\xmb_0.png"
   ```

   The `.fnt` **must** be the text format (not XML) and every `file="..."` page it references must
   exist in `psp_xmb/font/`. The loader validates pages, requires a `char id=` line, makes a
   content-hash-named staging copy, and probes a test label; if anything fails it silently uses
   `chatFont.fnt`.
3. **For true PGF-derived glyphs** you would need to rasterize glyphs with a PGF renderer, build a
   glyph atlas PNG, and author a BMFont descriptor yourself. That is a rasterization project, not a
   font-format conversion, and is intentionally not automated here.

The font is optional. A missing/corrupt font never causes placeholder boxes or a crash.

### Step 7 — Optional `ui/` overrides and `layout.json`

Create these only if you want them:

- `ui/bg.png` — wallpaper, aspect-filled, slightly dimmed over the theme gradient.
- `ui/focus_glow.png` — soft glow behind the active category icon. Use a **neutral/white radial
  glow**; the mod tints it with the theme accent and scales it with the active icon. If missing, a
  procedural additive glow is drawn.
- `ui/battery.png` — a static battery glyph for the top-right HUD, scaled to HUD height. If
  present, it replaces the procedural battery (the procedural fallback on Windows shows the real
  battery level from `GetSystemPowerStatus`).
- `layout.json` — optional exact 480×272 layout overrides (see §5).

### Step 8 — Install the asset folder

After the mod has run once it creates the folder tree itself. Otherwise create it manually:

```powershell
$work = "C:\Users\josht\computer stuff\geode mods\Playstation UI\psp_work"
$cfg  = "<Geometry Dash>\geode\config\itzapril28.playstation-ui\psp_xmb"
New-Item -ItemType Directory -Force "$cfg\icons", "$cfg\sfx", "$cfg\theme", "$cfg\ui", "$cfg\font" | Out-Null
Copy-Item "$work\psp_xmb\*" $cfg -Recurse -Force
```

Never copy these files into the mod's source `resources/` directory, and do not add them to
`mod.json`'s `resources`. They must stay local. `.gitignore` already excludes `EBOOT.PBP`,
`psp_extract/`, `psp_661/`, `rco_*/` and similar scratch folders.

---

## 2. Folder layout

### Mod source project

```text
Playstation UI/
├── CMakeLists.txt
├── mod.json
├── .gitignore
├── .github/workflows/build.yml
├── README.md
├── EBOOT.PBP                      ← your local firmware file; ignored by git, never packaged
└── src/
    ├── main.cpp                   ← MenuLayer hook, PSP button, replace-main-menu mode
    ├── XMBAssetLoader.hpp/.cpp    ← config-dir loader, PNG decode, monthly swatch, SFX/font staging, layout.json
    ├── XMBWaveNode.hpp/.cpp       ← dual-ribbon triangle-mesh backdrop
    └── PSPXMBMenu.hpp/.cpp        ← XMB scene, animation, input, audio, HUD, GD actions
```

No `resources/` directory is used and no firmware-derived file is part of the build. The generated
`.geode` therefore contains only the mod binary and `mod.json`.

### Local runtime assets

```text
<Geometry Dash>/geode/config/itzapril28.playstation-ui/psp_xmb/
├── layout.json                    ← optional (480x272 top-left layout overrides)
├── icons/
│   ├── play.png                   ← optional; Game category
│   ├── profile.png                ← optional; Profile category
│   ├── theme.png                  ← optional; Theme category
│   ├── system.png                 ← optional; System category
│   └── sub_<item-id>.png          ← optional submenu icons
├── sfx/
│   ├── move.wav
│   ├── confirm.wav
│   ├── cancel.wav
│   └── option.wav
├── theme/
│   └── 01-12.png                  ← optional 12-swatch current-month palette
├── ui/
│   ├── bg.png                     ← optional wallpaper
│   ├── focus_glow.png             ← optional neutral radial glow
│   └── battery.png                ← optional static battery glyph
└── font/
    ├── xmb.fnt                    ← optional, text-format BMFont
    └── xmb_0.png                  ← any pages referenced by xmb.fnt
```

If a file is absent or fails validation, the menu falls back immediately (procedural vector
category icons, built-in `chatFont.fnt`, generated theme colors, silent audio, no glow image, no
wallpaper, no battery image). There is no "broken image" state.

---

## 3. Build and install

### Requirements

- Geometry Dash **2.2091** with Geode **6.0.0** installed and run once.
- A Geode SDK checkout with the `GEODE_SDK` environment variable pointing at it.
- CMake ≥ 3.21, Ninja, and Clang (or MSVC) with C++23 support. The local builds on this machine
  use LLVM/Clang 22.
- `geode.node-ids` ≥ v1.23.3 (auto-installed as a dependency of this mod).

**Important C++ standard note:** the brief requested C++20, but **Geode 6.0.0 enforces C++23** via a
`static_assert` in `Geode/platform/platform.hpp` (`GEODE_CXX_STANDARD >= 202302L`). `CMakeLists.txt`
therefore sets `CMAKE_CXX_STANDARD 23`. On an older Geode SDK that still accepts C++20, change it
back to 20.

### Build with CMake

```powershell
# From the mod project root, with GEODE_SDK set:
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

`setup_geode_mod` builds the shared library and, unless `GEODE_DONT_INSTALL_MODS` is set, stages
the `.geode` package into your Geode mods folder. The first configure downloads Geode dependencies
through CPM, so it needs network access.

### Build with the Geode CLI

```powershell
geode build
```

or use the existing GitHub Actions workflow in `.github/workflows/build.yml`.

### First-run smoke test

1. Launch GD and open the main menu. The default entry mode adds a **PSP** button under the
   existing Play/Create column and/or opens the PSP scene from it.
2. Press Enter on **Game → Official Levels**; confirm `LevelSelectLayer` opens. Return and repeat
   the other destinations with Esc/Back.
3. Press arrow keys/WASD and click unfocused icons/rows; confirm focus changes, the active
   category label appears, and the active row sits in the highlight pill while earlier rows sit
   above the icon bar and later rows stack below.
4. Open **Theme** and select each preset; confirm the backdrop gradient, waves, highlight and
   active-theme `*` marker change. Restart GD and confirm the saved preset persists.
5. Put a known PNG/WAV/font/layout into the config tree, choose **System → Reload Local Assets**,
   and confirm the UI updates without restarting (and returns to the System category).
6. Open **System → Game Options** and confirm the dropdown opens and receives input; press Esc
   there and then use the PSP menu again. Confirm "My Profile" shows a Not Logged In alert when
   `GJAccountManager::m_accountID <= 0`.

### Verification performed while creating this project

- All four translation units compile cleanly with Clang 22 in C++23 mode against the local
  Geode 6.0.0 headers and GD 2.2091 bindings.
- The resulting objects link into a Windows test DLL against the local Geode/Cocos libraries and
  a Geode bindings library.
- The supplied `EBOOT.PBP` header, title and PSAR offset were verified as listed in §0.

The full CMake/Ninja configure could not be run in this agent's restricted Windows sandbox
(Ninja hangs there even for a minimal project), so compilation was verified with a direct
Clang invocation. The project was **not** launched inside Geometry Dash in this environment;
the in-game smoke test above is still required on a machine with GD installed.

---

## 4. Settings and behavior

`mod.json` exposes:

```json
{
  "entry-mode": {
    "type": "string",
    "default": "PSP Button",
    "one-of": ["PSP Button", "Replace Main Menu", "Disabled"]
  },
  "clock-24h": { "type": "bool", "default": false },
  "play-sfx": { "type": "bool", "default": true }
}
```

- **PSP Button** — adds a `psp-xmb-button` item to the `main-menu` CCMenu using the `play-button` /
  `editor-button` positions from `geode.node-ids` (it continues the vertical column spacing below
  Create). If node IDs are missing, it falls back to a self-contained CCMenu.
- **Replace Main Menu** — `MenuLayer::init` schedules a one-shot redirect into the XMB. Choosing
  **Exit PSP Menu** sets a one-shot bypass so the freshly-created menu is not redirected straight
  back; the next time GD creates `MenuLayer` after a scene, Replace mode applies again.
- **Disabled** — neither button nor redirect; the mod remains installed.
- **24-Hour Clock** — else 12-hour clock with AM/PM.
- **Play Sound Cues** — master switch for all FMOD cues.
- **Theme persistence** — `Mod::get()->setSavedValue<std::string>("selected-theme", id)`; default
  `"monthly"`. Valid IDs: `monthly`, `classic`, `midnight`, `ruby`, `emerald`, `sunset`.

### Destinations

| Category | Item | Destination |
|---|---|---|
| Game | Official Levels | `LevelSelectLayer::scene(0)` |
| Game | Search Online | `LevelSearchLayer::scene(0)` |
| Game | Creator Hub | `CreatorLayer::scene()` |
| Game | Icon Garage | `GJGarageLayer::scene()` |
| Profile | My Profile | Checks `GJAccountManager::sharedState()->m_accountID > 0`; opens `ProfilePage::create(accountID, true)->show()`, else shows a Not Logged In alert |
| Profile | Player Info | `FLAlertLayer` with `GameManager::m_playerName`, player user ID, account ID/login state |
| Theme | PSP Monthly + 5 presets | `applyThemeSelection()`, saved, recolors gradient/waves/highlight |
| System | Game Options | `OptionsLayer::create()` shown as a modal layer; PSP input is suspended until it closes |
| System | Reload Local Assets | Reloads layout, monthly swatch, SFX staging, BMFont validation, then rebuilds the visuals |
| System | About Mod | `FLAlertLayer` with version, current theme and the local asset path |
| System | Exit PSP Menu | Returns to `MenuLayer::scene(false)` with a fade |

### Input

- `Left/Right` or `A/D`: category. `Up/Down` or `W/S`: submenu item. `Enter/Space`: activate.
  `Esc/Backspace`: back (returns to the Geometry Dash main menu).
- Keyboard uses the GD 2.2x signature
  `void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;` — see troubleshooting.
- Mouse/touch: clicking an unfocused category focuses it; clicking an unfocused row focuses that
  row; clicking the active row activates it. Taps with more than a small drag are ignored.
- Android back uses `keyBackClicked()` and leaves the PSP menu.

### Visual details

- Background: `CCLayerGradient` theme gradient + optional `ui/bg.png` + dual-ribbon additive/alpha
  triangle mesh. Both ribbons are generated as smooth per-vertex-coloured quads (two triangles per
  quad, 64–128 longitudinal samples), not line segments, and rendered through a VBO with
  `ShaderPositionColor`.
- Category bar: icons move horizontally with exponential smoothing; active icon grows from
  `inactiveIconSize` to `activeIconSize` and its label fades in near the centre. Inactive labels are
  hidden.
- Submenu: rows before the active index occupy `aboveFirstY`, `aboveFirstY - aboveSpacing`, …;
  the active row eases into the fixed translucent pill at `activeItemY`; upcoming rows occupy
  `upcomingFirstY + n * upcomingSpacing`. The active row's subtitle is shown underneath. Per-row
  exponential easing is applied to targets and visibility.
- HUD: username from `GameManager::m_playerName`, live local clock, minimalist battery, top/bottom
  hairlines and a bottom-right control legend. The procedural battery uses real Windows battery
  data via `GetSystemPowerStatus`; other platforms show a static decorative level.
- Fallback icons: `CCDrawNode` vector play ring/triangle, profile bust, colour-wheel, gear; theme
  rows also get small colour dots as submenu-icon fallbacks.

---

## 5. Layout scaling and `layout.json`

All values are in **native PSP coordinates**: 480×272, origin **top-left** (X right, Y down). They
are converted with one uniform fit scale:

```text
fit   = min(winWidth / 480, winHeight / 272)
scale = fit * globalScale
originX = (winWidth  - 480 * scale) / 2
originY = (winHeight - 272 * scale) / 2

pspToScreen(x, y) = (originX + x * scale, originY + (272 - y) * scale)
```

`PSPXMBMenu::pspToScreen(pspX, pspY)` implements exactly this and is public, so the same conversion
is used for every vector element and font position. Vector art lives in a node placed at
`(originX, originY)` and scaled by `scale`; BMFont labels are positioned separately in screen
pixels (so text stays crisp rather than being rasterised inside a scaled parent).

Create `psp_xmb/layout.json` with any subset of these keys; omitted keys keep their defaults. The
defaults reproduce the built-in 480×272 layout:

```json
{
  "focusX": 240,
  "categorySpacing": 68,
  "iconBarY": 112,
  "activeIconSize": 54,
  "inactiveIconSize": 28,
  "categoryLabelY": 146,
  "categoryLabelHeight": 12,
  "aboveFirstY": 73,
  "aboveSpacing": 18,
  "maxAboveItems": 3,
  "activeItemY": 180,
  "highlightWidth": 204,
  "highlightHeight": 26,
  "itemLabelHeight": 11,
  "subtitleY": 199,
  "subtitleHeight": 8.5,
  "upcomingFirstY": 219,
  "upcomingSpacing": 18,
  "maxBelowItems": 2,
  "itemIconSize": 12,
  "hudY": 15,
  "hudRight": 456,
  "hudLabelHeight": 8.5,
  "hudClockHeight": 10,
  "hairlineTopY": 30,
  "hairlineBottomY": 253,
  "hairlineLeftX": 24,
  "hairlineRightX": 456,
  "legendY": 263.5,
  "legendHeight": 7.5,
  "globalScale": 1.0
}
```

- `categoryLabelY`, `iconBarY`, etc. are absolute native screen positions, not deltas. If
  `topmenu_plugin.xml` gives offsets inside a page object, add the page offset first.
- `activeIconSize` / `inactiveIconSize` are the display bounding boxes in native units. The active
  icon is 1.93× the inactive size by default.
- `aboveFirstY` must be smaller than `iconBarY`; `upcomingFirstY` larger than `activeItemY`.
- Sizes and counts are clamped to safe ranges after parsing, so a typo cannot produce a giant
  highlight or hundreds of rows.
- Edit `layout.json`, then choose **System → Reload Local Assets** (no restart needed).

---

## 6. Asset fallback matrix

| Missing / invalid resource | Fallback |
|---|---|
| `icons/play.png`, `profile.png`, `theme.png`, `system.png` | Procedural `CCDrawNode` vector icons |
| `icons/sub_<id>.png` | No submenu icon (theme rows use a procedural colour dot from their theme base colour) |
| `sfx/move.wav`, `confirm.wav`, `cancel.wav`, `option.wav` | Silent; no error UI |
| `theme/01-12.png` | Built-in 12-colour monthly palette |
| `ui/bg.png` | Theme gradient only |
| `ui/focus_glow.png` | Procedural additive radial glow |
| `ui/battery.png` | Procedural battery outline/fill |
| `font/xmb.fnt` / missing page / invalid XML FNT / failed probe | `chatFont.fnt` (per-label fallback too) |
| `layout.json` missing or malformed | Built-in native layout defaults shown in §5 |

No asset path is ever constructed from network data, no external asset is compiled into the
binary, and no `.gim`, `.vag`, `.pgf`, `.rco`, `.bmp` or firmware file is read directly by the
mod at runtime. Only the converted PNG/WAV/FNT/JSON files in the config folder are read.

---

## 7. Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| `keyDown` compile error / `marked 'override' ... does not override` | Your GD/Cocos headers expect the older one-argument `keyDown(enumKeyCodes)` signature (or a different SDK generation). | GD 2.2091 uses `keyDown(enumKeyCodes, double)`. If building for a different GD target, edit `PSPXMBMenu.hpp` + `.cpp` to the signature reported by that SDK's bindings header. Do not overload both. |
| `static_assert ... Geode requires C++23 support` | Project or compiler still in C++20 mode. | Keep `set(CMAKE_CXX_STANDARD 23)`; update compiler/SDK. The brief's C++20 request conflicts with Geode 6.0.0. |
| Mod loads but there is no PSP button | `entry-mode` set to `Replace Main Menu` or `Disabled`; or `geode.node-ids` is missing. | Set Entry Mode to **PSP Button** and enable/install `geode.node-ids`. The code still falls back to its own CCMenu when `main-menu` is missing, but `Replace`/`Disabled` intentionally add nothing. |
| `geode.node-ids` missing | Dependency not installed or disabled. | Ensure `dependencies."geode.node-ids"` is resolved (network needed on first install), or manually install NodeIDs ≥ 1.23.3. |
| Crashes when selecting Game Options or opening an alert | Version-specific modal/animation order. | The code calls `showLayer(false)` then only adds the layer if `!getParent()`. If your GD build's `GJDropDownLayer::showLayer` expects an already-parented layer, swap `openOptions()` to `addChild(layer, 100)` before `showLayer(false)` (the tradeoff is explained in a source comment). |
| Labels are blank / show as boxes | Custom BMFont is XML, references missing page PNGs, or is not a text BMFont; a custom font may also lack a used ASCII glyph. | Use `fontbm --data-format txt`; keep all referenced pages in `font/`; check the Geode log for `using custom BMFont` vs `using chatFont.fnt`. Missing glyph labels fall back individually to `chatFont.fnt`. |
| Icons are blurry or have black boxes instead of transparency | Image exported without alpha (e.g., screenshot or 24-bit BMP), or an upscaled low-res icon. | Export 32-bit art from RCO Editor/RCOMage; convert with `magick in.bmp PNG32:out.png`; verify `srgba` with `magick identify`; use original 48×48 art or larger. The loader premultiplies alpha via `CCTexture2D::initWithImage`. |
| Sound files are silent | WAV not PCM/RIFF (renamed VAG), `play-sfx` off, or you changed a WAV and are still hitting FMOD's cached path. | Check `Format-Hex -Count 12` for `RIFF....WAVE`; convert with `vgmstream-cli -i -o out.wav in.vag`; enable **Play Sound Cues**; use **Reload Local Assets** (staged content-hashed filenames avoid FMOD's old-path cache) or restart if you replaced files externally. |
| WAV converted from VAG loops or is cut off | VAG has a loop flag / vgmstream loop default. | Use `vgmstream-cli -i -o out.wav in.vag` (`-i` ignores loop points); if it is still wrong, use a short one-shot cue or trim it. |
| "My Profile" shows **Not Logged In** even though GD shows an account | `GJAccountManager::sharedState()->m_accountID` is 0 (local/offline profile). | Log into a Geometry Dash account from the main menu. The check is intentionally against `GJAccountManager`, not just the local player name/ID. |
| Profile opens but is blank or unexpected | `ProfilePage::create(accountID, true)`/`show()` behavior differs on the target GD build. | Verify against your GD version's bindings; as a temporary fallback, replace the body of `openProfile()` with `GameLevelManager`/account checks or an `FLAlertLayer`. |
| Theme colors do not change | `theme/01-12.png` missing, transparent samples, unusual grid, or you are using another theme. | Confirm the file is opaque, 12 swatches in one row or one column, and select **Theme → PSP Monthly**; then Reload. Other presets intentionally ignore the swatch file. |
| Backdrop/fullscreen UI looks offset on ultrawide or mobile | Fit-scale centers the 480×272 canvas and leaves the wave fullscreen. | Tune `layout.json`; `globalScale` multiplies the fit scale. Check `pspToScreen()` for the exact mapping. |
| `gimconv` (inside RCOMage) freezes or RCO dump reports bad checksum | RCO image conversion quirk. | Dump one RCO at a time, use `--no-decomp-warn` on command-line dump if offered, or fall back to RCO Editor for that RCO. |
| CMake cannot find the SDK / `dependencies` fetch fails | `GEODE_SDK` not set, no network, or CMake picks the wrong target. | Set `GEODE_SDK` to the SDK root (contains `CMakeLists.txt`, `loader/`, etc.) and use CMake ≥ 3.21; first configure needs network. On Windows use a Clang/MSVC toolchain with C++23. |
| CMake configure hangs at "Detecting C/CXX compiler ABI info" | Ninja cannot spawn compiler pipes in the environment (observed only inside this agent's sandbox, not normal Windows shells). | Build outside sandbox restrictions, or verify compilation with a different environment; do not set Ninja-related workarounds in the project. |

---

## 8. Legal / scope notes

- `EBOOT.PBP` remains untouched at the project root for local inspection. The mod never copies,
  extracts, runs, or packages it.
- Only static resources you convert from your own legally obtained firmware are loaded, and only
  from the local Geode config tree. The source tree contains no Sony-derived icons, fonts, sounds,
  images or executable code.
- Do not distribute converted Sony assets (icons, fonts, sounds) with the `.geode` package or in a
  public repository; `.gitignore` excludes the local working folders for that reason.
- The mod does not contain or link against any PSP emulator or firmware execution component.
