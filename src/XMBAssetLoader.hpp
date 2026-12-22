#pragma once

// PSP XMB Menu - asset loader (bundled resources + optional local overrides).
//
// Bundled assets live in the mod's packaged resources directory (declared in
// mod.json). Optional local overrides can be placed in
//     <Geode config dir>/<mod id>/psp_xmb/
// When a file is missing, corrupt, or cannot be decoded, the loader simply
// returns nullptr / an empty string and the menu falls back to procedural art,
// GD's built-in fonts, and silent audio.

#include <Geode/Geode.hpp>
#include <cocos2d.h>

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pspxmb {

// Native PSP coordinates: 480 x 272 canvas with origin at TOP-LEFT (X right, Y
// down). The JSON keys match the member names below; every key is optional.
struct XMBLayout {
  float focusX = 108.0f; // Left-shifted X focal axis (like real PSP XMB)
  float categorySpacing = 82.0f; // Horizontal spacing between category icons
  float iconBarY = 74.0f;        // Center Y of the category icon bar

  float activeIconSize = 46.0f;   // Selected icon bounding box
  float inactiveIconSize = 34.0f; // Unselected icon bounding box

  float categoryLabelY = 107.0f; // Label directly under selected category icon
  float categoryLabelHeight = 12.5f;

  float aboveFirstY = 35.0f; // Nearest item ABOVE the icon bar
  float aboveSpacing = 18.0f;
  int maxAboveItems = 1;

  float activeItemY = 136.0f; // Active item title (above the white underline)
  float highlightWidth = 326.0f; // Hit-box width for submenu rows
  float highlightHeight = 28.0f;
  float itemLabelHeight = 14.5f;

  float subtitleY = 160.0f; // Subtitle directly beneath the underline
  float subtitleHeight = 10.0f;

  float upcomingFirstY = 194.0f; // First item BELOW the subtitle
  float upcomingSpacing = 26.0f;
  int maxBelowItems = 3;

  float itemIconSize = 24.0f; // Submenu icon left of the active row

  float hudY = 16.0f;           // Top-right date/time + battery center line
  float hudRight = 466.0f;      // Right edge of HUD
  float hudLabelHeight = 8.0f;  // Subtle bottom-left username height
  float hudClockHeight = 11.5f; // Top-right date/time height

  float hairlineTopY = 30.0f; // Kept for layout.json compatibility (unused)
  float hairlineBottomY = 253.0f;
  float hairlineLeftX = 14.0f;
  float hairlineRightX = 468.0f;

  float legendY = 263.0f; // Subtle bottom-right control legend
  float legendHeight = 7.0f;

  float globalScale = 1.0f; // Extra multiplier on top of fit scale
};

struct ThemeColors {
  cocos2d::ccColor3B top{};
  cocos2d::ccColor3B bottom{};
  cocos2d::ccColor3B base{};
  cocos2d::ccColor3B waveA{};
  cocos2d::ccColor3B waveB{};
  cocos2d::ccColor3B accent{};
  bool monthlyFromImage = false;
};

class XMBAssetLoader final {
public:
  static XMBAssetLoader &get();

  void initialize();
  void reload();

  asp::fs::Path const &root() const { return m_root; }
  asp::fs::Path path(std::string_view relative) const;
  bool fileExists(std::string_view relative) const;
  XMBLayout const &layout() const { return m_layout; }

  cocos2d::CCSprite *createSprite(std::string_view relative) const;
  cocos2d::CCSprite *createIcon(std::string_view name) const;
  cocos2d::CCSprite *createUiSprite(std::string_view name) const;

  bool readMonthlySwatch(int monthIndex, cocos2d::ccColor3B &out) const;
  cocos2d::ccColor3B monthlyFallbackColor(int monthIndex) const;
  int currentMonthIndex() const;
  cocos2d::ccColor3B monthlyBaseColor() const { return m_monthlyColor; }
  bool monthlyColorFromImage() const { return m_monthlyFromImage; }
  bool monthlySwatchExists() const;

  std::string sfxPath(std::string_view name) const;

  std::string const &fontName() const { return m_fontName; }
  bool customFontAvailable() const { return m_fontAvailable; }

private:
  XMBAssetLoader() = default;
  XMBAssetLoader(XMBAssetLoader const &) = delete;
  XMBAssetLoader &operator=(XMBAssetLoader const &) = delete;

  void loadLayout();
  void recomputeMonthlyColor();
  void stageSfx();
  bool stageAndValidateFont();

  // Loads and decodes an image from an explicit file path (local override or
  // packaged mod resource). Returns nullptr if the file is missing/corrupt.
  cocos2d::CCSprite *createSpriteFromFile(asp::fs::Path const &filePath,
                                          std::string_view label) const;

  asp::fs::Path m_root;
  asp::fs::Path m_fontDir;
  asp::fs::Path m_stagedFontDir;
  asp::fs::Path m_stagedSfxDir;
  XMBLayout m_layout;
  cocos2d::ccColor3B m_monthlyColor{0, 88, 186};
  bool m_monthlyFromImage = false;
  bool m_initialized = false;
  bool m_fontSearchPathAdded = false;
  bool m_fontAvailable = false;
  std::string m_fontName = "chatFont.fnt";
  std::unordered_map<std::string, std::string> m_sfxPaths;
};

} // namespace pspxmb
