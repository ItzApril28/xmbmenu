#include "PSPXMBMenu.hpp"

#include <Geode/binding/CreatorLayer.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/GJGarageLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/binding/LevelSearchLayer.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/binding/OptionsLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/ProfilePage.hpp>

#include <Geode/cocos/include/ccMacros.h>
#include <Geode/cocos/platform/CCGL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace pspxmb {
namespace {

constexpr float kPspWidth = 480.0f;
constexpr float kPspHeight = 272.0f;
constexpr float kPi = 3.14159265358979323846f;
constexpr int kModalTag = 0x50584D42; // 'PXMB'
constexpr int kOnlinePageSize = 10;
constexpr float kOnlineTimeoutSeconds = 15.0f;
constexpr auto kOnlineCacheTTL = std::chrono::seconds(60);

constexpr char const *kFallbackFont = "chatFont.fnt";
constexpr char const *kThemeIdMonthly = "monthly";
constexpr char const *kThemeIdClassic = "classic";
constexpr char const *kThemeIdMidnight = "midnight";
constexpr char const *kThemeIdRuby = "ruby";
constexpr char const *kThemeIdEmerald = "emerald";
constexpr char const *kThemeIdSunset = "sunset";

constexpr char const *kThemeIds[] = {
    kThemeIdMonthly, kThemeIdClassic, kThemeIdMidnight,
    kThemeIdRuby,    kThemeIdEmerald, kThemeIdSunset,
};

constexpr char const *kThemeLabels[] = {
    "PSP Monthly (01-12.png)",
    "Classic Blue",
    "Midnight",
    "Ruby Red",
    "Emerald",
    "Sunset Gold",
};

constexpr int kThemeCount =
    static_cast<int>(sizeof(kThemeIds) / sizeof(kThemeIds[0]));

struct OfficialLevelInfo {
  int id;
  char const *name;
};

constexpr OfficialLevelInfo kOfficialLevels[] = {
    {1, "Stereo Madness"},
    {2, "Back On Track"},
    {3, "Polargeist"},
    {4, "Dry Out"},
    {5, "Base After Base"},
    {6, "Can't Let Go"},
    {7, "Jumper"},
    {8, "Time Machine"},
    {9, "Cycles"},
    {10, "xStep"},
    {11, "Clutterfunk"},
    {12, "Theory of Everything"},
    {13, "Electroman Adventures"},
    {14, "Clubstep"},
    {15, "Electrodynamix"},
    {16, "Hexagon Force"},
    {17, "Blast Processing"},
    {18, "Theory of Everything 2"},
    {19, "Geometrical Dominator"},
    {20, "Deadlocked"},
    {21, "Fingerdash"},
    {22, "Dash"},
};

bool s_suppressNextMainMenuRedirect = false;
bool s_coldBootPending = false;

float smoothstep(float edge0, float edge1, float x) {
  if (edge1 <= edge0)
    return x >= edge1 ? 1.0f : 0.0f;
  float const t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

int themeIndexFromId(std::string_view id) {
  for (int i = 0; i < kThemeCount; ++i) {
    if (id == kThemeIds[i])
      return i;
  }
  return -1;
}

bool isValidThemeId(std::string_view id) { return themeIndexFromId(id) >= 0; }

std::tm getLocalTime() {
  std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef GEODE_IS_WINDOWS
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return local;
}

cocos2d::ccColor3B mixRgb(cocos2d::ccColor3B a, cocos2d::ccColor3B b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto mixChannel = [t](int x, int y) {
    long value =
        std::lround(static_cast<float>(x) +
                    (static_cast<float>(y) - static_cast<float>(x)) * t);
    return static_cast<GLubyte>(std::clamp<long>(value, 0, 255));
  };
  return cocos2d::ccColor3B{
      mixChannel(a.r, b.r),
      mixChannel(a.g, b.g),
      mixChannel(a.b, b.b),
  };
}

cocos2d::ccColor4F toColor4F(cocos2d::ccColor3B color, float alpha = 1.0f) {
  return cocos2d::ccColor4F{
      static_cast<float>(color.r) / 255.0f,
      static_cast<float>(color.g) / 255.0f,
      static_cast<float>(color.b) / 255.0f,
      alpha,
  };
}

std::string formatPspDateTime(bool use24Hour) {
  std::tm local = getLocalTime();
  int const month = local.tm_mon + 1;
  int const day = local.tm_mday;
  char buffer[32]{};
  if (use24Hour) {
    std::snprintf(buffer, sizeof(buffer), "%d/%d %02d:%02d", month, day,
                  local.tm_hour, local.tm_min);
  } else {
    int hour12 = local.tm_hour % 12;
    if (hour12 == 0)
      hour12 = 12;
    char const *suffix = local.tm_hour >= 12 ? "PM" : "AM";
    std::snprintf(buffer, sizeof(buffer), "%d/%d %d:%02d%s", month, day, hour12,
                  local.tm_min, suffix);
  }
  return std::string(buffer);
}

void enableStandardAlpha(cocos2d::CCDrawNode *draw) {
  if (draw) {
    draw->setBlendFunc(
        cocos2d::ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
  }
}

bool sceneTransitionActive() {
  auto *director = cocos2d::CCDirector::sharedDirector();
  if (!director)
    return false;
  auto *scene = director->getRunningScene();
  return scene && typeinfo_cast<cocos2d::CCTransitionScene *>(scene) != nullptr;
}

std::string formatExactCount(int value) {
  long long n = static_cast<long long>(value);
  bool const negative = n < 0;
  if (negative) {
    n = -n;
  }
  std::string digits = std::to_string(n);
  std::string out;
  out.reserve(digits.size() + digits.size() / 3 + 1);
  if (negative) {
    out.push_back('-');
  }
  std::size_t const len = digits.size();
  for (std::size_t i = 0; i < len; ++i) {
    if (i > 0 && (len - i) % 3 == 0) {
      out.push_back(',');
    }
    out.push_back(digits[i]);
  }
  return out;
}

std::string formatCompactCount(int value) {
  long long n = static_cast<long long>(value);
  bool const negative = n < 0;
  if (negative) {
    n = -n;
  }
  char buf[32]{};
  if (n >= 1000000000LL) {
    double const scaled = static_cast<double>(n) / 1000000000.0;
    std::snprintf(buf, sizeof(buf), "%.1fB", scaled);
  } else if (n >= 1000000LL) {
    double const scaled = static_cast<double>(n) / 1000000.0;
    std::snprintf(buf, sizeof(buf), "%.1fM", scaled);
  } else if (n >= 1000LL) {
    double const scaled = static_cast<double>(n) / 1000.0;
    std::snprintf(buf, sizeof(buf), scaled >= 100.0 ? "%.0fK" : "%.1fK",
                  scaled);
  } else {
    std::snprintf(buf, sizeof(buf), "%lld", n);
  }
  std::string out = buf;
  auto const dotZero = out.find(".0");
  if (dotZero != std::string::npos && dotZero + 2 < out.size()) {
    char const suffix = out[dotZero + 2];
    if (suffix == 'K' || suffix == 'M' || suffix == 'B') {
      out.erase(dotZero, 2);
    }
  }
  if (negative) {
    out.insert(out.begin(), '-');
  }
  return out;
}

char const *levelLengthLabel(int length) {
  switch (length) {
  case 0:
    return "Tiny";
  case 1:
    return "Short";
  case 2:
    return "Medium";
  case 3:
    return "Long";
  case 4:
    return "XL";
  case 5:
    return "Plat.";
  default:
    return "Unknown";
  }
}

int resolveLevelPercent(GJGameLevel *level, int levelId,
                        GameLevelManager *glm) {
  int percent = level ? static_cast<int>(level->m_normalPercent) : 0;
  if (glm && levelId > 0) {
    if (auto *saved = glm->getSavedLevel(levelId)) {
      int const savedPercent = static_cast<int>(saved->m_normalPercent);
      if (savedPercent > percent) {
        percent = savedPercent;
      }
    }
  }
  return std::clamp(percent, 0, 100);
}

bool parsePageInfoString(std::string const &info, int &outTotal,
                         int &outOffset, int &outAmount) {
  std::size_t const firstColon = info.find(':');
  if (firstColon == std::string::npos)
    return false;
  std::size_t const secondColon = info.find(':', firstColon + 1);
  if (secondColon == std::string::npos)
    return false;

  auto parsePart = [](std::string const &part, int &out) -> bool {
    if (part.empty())
      return false;
    char *endPtr = nullptr;
    long const val = std::strtol(part.c_str(), &endPtr, 10);
    if (endPtr == part.c_str() || *endPtr != '\0')
      return false;
    out = static_cast<int>(val);
    return true;
  };

  int total = 0;
  int offset = 0;
  int amount = 0;
  if (!parsePart(info.substr(0, firstColon), total) ||
      !parsePart(info.substr(firstColon + 1, secondColon - firstColon - 1),
                 offset) ||
      !parsePart(info.substr(secondColon + 1), amount)) {
    return false;
  }
  if (total < 0 || offset < 0)
    return false;
  outTotal = total;
  outOffset = offset;
  outAmount = amount > 0 ? amount : kOnlinePageSize;
  return true;
}

bool hasLevelData(GJGameLevel *level) {
  return level && !level->m_levelString.empty();
}

template <typename GLM>
bool invokeDownloadLevel(GLM *glm, int levelId) {
  if constexpr (requires { glm->downloadLevel(levelId, false); }) {
    glm->downloadLevel(levelId, false);
    return true;
  } else if constexpr (requires { glm->downloadLevel(levelId, false, 0); }) {
    glm->downloadLevel(levelId, false, 0);
    return true;
  } else {
    return false;
  }
}

} // namespace

void suppressNextMainMenuRedirect() { s_suppressNextMainMenuRedirect = true; }

bool consumeMainMenuRedirectSuppression() {
  bool const value = s_suppressNextMainMenuRedirect;
  s_suppressNextMainMenuRedirect = false;
  return value;
}

void markColdBootPending() { s_coldBootPending = true; }

bool consumeColdBootPending() {
  bool const value = s_coldBootPending;
  s_coldBootPending = false;
  return value;
}

bool isColdBootPending() { return s_coldBootPending; }

// --- ShadowedLabel ----------------------------------------------------------

void PSPXMBMenu::ShadowedLabel::setAnchorPoint(cocos2d::CCPoint const &anchor) {
  if (fg)
    fg->setAnchorPoint(anchor);
  if (shadow)
    shadow->setAnchorPoint(anchor);
}

void PSPXMBMenu::ShadowedLabel::setPosition(cocos2d::CCPoint const &pos) {
  if (fg)
    fg->setPosition(pos);
  if (shadow)
    shadow->setPosition(
        cocos2d::CCPoint(pos.x + shadowOffsetPx, pos.y - shadowOffsetPx));
}

void PSPXMBMenu::ShadowedLabel::setColor(cocos2d::ccColor3B const &color) {
  if (fg)
    fg->setColor(color);
  if (shadow)
    shadow->setColor(cocos2d::ccColor3B{0, 0, 0});
}

void PSPXMBMenu::ShadowedLabel::setOpacity(GLubyte opacity) {
  if (fg)
    fg->setOpacity(opacity);
  if (shadow)
    shadow->setOpacity(
        static_cast<GLubyte>(std::lround(static_cast<float>(opacity) * 0.48f)));
}

void PSPXMBMenu::ShadowedLabel::setVisible(bool visible) {
  if (fg)
    fg->setVisible(visible);
  if (shadow)
    shadow->setVisible(visible);
}

float PSPXMBMenu::ShadowedLabel::widthPx() const {
  if (!fg)
    return 0.0f;
  return fg->getContentSize().width * fg->getScale();
}

// --- Scene lifecycle --------------------------------------------------------

cocos2d::CCScene *PSPXMBMenu::scene(bool playBoot) {
  auto *scene = cocos2d::CCScene::create();
  if (!scene)
    return nullptr;
  auto *layer = PSPXMBMenu::create(playBoot);
  if (!layer)
    return nullptr;
  scene->addChild(layer);
  return scene;
}

PSPXMBMenu *PSPXMBMenu::create(bool playBoot) {
  auto *layer = new PSPXMBMenu();
  if (layer && layer->initWithBoot(playBoot)) {
    layer->autorelease();
    return layer;
  }
  delete layer;
  return nullptr;
}

PSPXMBMenu::~PSPXMBMenu() {
  cancelOnlineRequest();
  cancelLevelDownload();
}

bool PSPXMBMenu::init() { return initWithBoot(false); }

bool PSPXMBMenu::initWithBoot(bool playBoot) {
  if (!cocos2d::CCLayer::init())
    return false;

  m_loader = &XMBAssetLoader::get();
  m_loader->initialize();
  m_loader->reload();

  buildDefinitions();
  loadThemeSelection();

  m_itemIndexByCategory.assign(m_categories.size(), 0);
  int const themeIndex = themeIndexFromId(m_themeId);
  for (std::size_t c = 0; c < m_categories.size(); ++c) {
    if (m_categories[c].id != "theme" || themeIndex < 0)
      continue;
    int const themeItemCount = static_cast<int>(m_categories[c].items.size());
    m_itemIndexByCategory[c] =
        std::clamp(themeIndex, 0, std::max(0, themeItemCount - 1));
  }

  auto const winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  this->setContentSize(winSize);
  this->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));

  m_activeCategory = 0;
  m_activeItem = m_itemIndexByCategory.empty() ? 0 : m_itemIndexByCategory[0];
  m_displayCategory = static_cast<float>(m_activeCategory);
  m_themeColors = computeThemeColors();

  this->setTouchEnabled(true);
  this->setTouchMode(cocos2d::kCCTouchesOneByOne);
  this->setTouchPriority(-500);
  this->setKeyboardEnabled(true);
  this->setKeypadEnabled(true);

  rebuildAll();

  if (playBoot) {
    startColdBoot();
  }

  this->scheduleUpdate();
  return true;
}

void PSPXMBMenu::onEnter() {
  cocos2d::CCLayer::onEnter();
  if (auto *engine = FMODAudioEngine::sharedEngine()) {
    engine->stopAllMusic(true);
  }
  if (!m_modalInputSuspended) {
    this->setKeyboardEnabled(true);
    this->setKeypadEnabled(true);
  }
}

void PSPXMBMenu::onExit() {
  cancelOnlineRequest();
  cancelLevelDownload();
  this->setKeyboardEnabled(false);
  this->setKeypadEnabled(false);
  cocos2d::CCLayer::onExit();
}

void PSPXMBMenu::buildDefinitions() {
  m_categories.clear();
  m_gameSubmenu = GameSubmenu::None;

  CategoryDef game;
  game.id = "game";
  game.label = "Game";
  game.iconName = "play";
  game.items = {
      {"official-levels", "Official Levels",
       "Browse the official Geometry Dash levels", "", Action::OfficialLevels},
      {"search-online", "Search Online",
       "Find levels, players and lists online", "", Action::SearchOnline},
      {"creator-hub", "Creator Hub",
       "Create levels and manage your online levels", "", Action::CreatorHub},
      {"icon-garage", "Icon Garage", "Customize your icon, colors and trail",
       "", Action::IconGarage},
  };

  m_gameItems = game.items;

  m_officialLevelItems.clear();
  m_officialLevelItems.reserve(24);
  m_officialLevelItems.push_back({"back-to-game", "Back",
                                  "Return to the Game menu", "",
                                  Action::BackToGame});
  for (auto const &def : kOfficialLevels) {
    std::string const id = std::to_string(def.id);
    m_officialLevelItems.push_back({"main-level-" + id, def.name,
                                    "Official Level " + id, id,
                                    Action::LaunchOfficialLevel});
  }

  m_searchOnlineItems = {
      {"back-to-game", "Back", "Return to the Game menu", "",
       Action::BackToGame},
      {"search-downloads", "Downloads", "Browse the most downloaded levels",
       "downloads", Action::OpenSearchOption},
      {"search-likes", "Likes", "Browse the most liked levels", "likes",
       Action::OpenSearchOption},
      {"search-trending", "Trending", "Browse trending online levels",
       "trending", Action::OpenSearchOption},
      {"search-recent", "Recent", "Browse recently uploaded levels", "recent",
       Action::OpenSearchOption},
      {"search-magic", "Magic", "Browse magic-tab levels", "magic",
       Action::OpenSearchOption},
      {"search-awarded", "Awarded", "Browse star-rated levels", "awarded",
       Action::OpenSearchOption},
      {"search-followed", "Followed", "Browse levels from followed creators",
       "followed", Action::OpenSearchOption},
      {"search-friends", "Friends", "Browse levels from your friends",
       "friends", Action::OpenSearchOption},
      {"search-levels", "Search Levels",
       "Enter a level, user, ID or use filters", "levels",
       Action::OpenSearchOption},
      {"search-lists", "Search Lists", "Open the online level lists search",
       "lists", Action::OpenSearchOption},
  };

  CategoryDef profile;
  profile.id = "profile";
  profile.label = "Profile";
  profile.iconName = "profile";
  profile.items = {
      {"my-profile", "My Profile", "Open your Geometry Dash profile page", "",
       Action::OpenProfile},
      {"player-info", "Player Info", "Show player and account details", "",
       Action::PlayerInfo},
  };

  CategoryDef theme;
  theme.id = "theme";
  theme.label = "Theme";
  theme.iconName = "theme";
  theme.items = {
      {"monthly", "PSP Monthly (01-12.png)",
       "Automatic color from theme/01-12.png", kThemeIdMonthly,
       Action::SetTheme},
      {"classic-blue", "Classic Blue", "Signature PlayStation Portable blue",
       kThemeIdClassic, Action::SetTheme},
      {"midnight", "Midnight", "Deep indigo night", kThemeIdMidnight,
       Action::SetTheme},
      {"ruby-red", "Ruby Red", "Luminous crimson wave", kThemeIdRuby,
       Action::SetTheme},
      {"emerald", "Emerald", "Bright teal-green silk", kThemeIdEmerald,
       Action::SetTheme},
      {"sunset-gold", "Sunset Gold", "Warm amber horizon", kThemeIdSunset,
       Action::SetTheme},
  };

  CategoryDef system;
  system.id = "system";
  system.label = "System";
  system.iconName = "system";
  system.items = {
      {"game-options", "Game Options", "Open the Geometry Dash options menu",
       "", Action::GameOptions},
      {"reload-assets", "Reload Local Assets",
       "Hot-reload PNGs, WAVs, font and layout.json", "", Action::ReloadAssets},
      {"replay-startup", "Replay Startup",
       "Replay the PSP coldboot startup sequence", "", Action::ReplayStartup},
      {"about", "About Mod", "About PSP XMB Menu", "", Action::About},
      {"exit", "Exit PSP Menu", "Return to the Geometry Dash main menu", "",
       Action::ExitMenu},
  };

  m_categories.push_back(std::move(game));
  m_categories.push_back(std::move(profile));
  m_categories.push_back(std::move(theme));
  m_categories.push_back(std::move(system));
}

void PSPXMBMenu::loadThemeSelection() {
  std::string saved =
      Mod::get()->getSavedValue<std::string>("selected-theme", kThemeIdClassic);
  if (!isValidThemeId(saved))
    saved = kThemeIdClassic;
  m_themeId = std::move(saved);
}

cocos2d::CCPoint PSPXMBMenu::pspToScreen(float pspX, float pspY) const {
  return cocos2d::CCPoint(m_originX + pspX * m_scale,
                          m_originY + (kPspHeight - pspY) * m_scale);
}

cocos2d::CCPoint PSPXMBMenu::pspToNativePoint(float pspX, float pspY) const {
  return cocos2d::CCPoint(pspX, kPspHeight - pspY);
}

float PSPXMBMenu::submenuTextXNative() const {
  return m_loader ? (m_loader->layout().focusX + 32.0f) : 140.0f;
}

void PSPXMBMenu::refreshTransform() {
  m_winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  float const winWidth = std::max(1.0f, m_winSize.width);
  float const winHeight = std::max(1.0f, m_winSize.height);
  float const fitScale = std::min(winWidth / kPspWidth, winHeight / kPspHeight);
  m_scale = std::max(0.01f, fitScale * m_loader->layout().globalScale);
  m_originX = (winWidth - kPspWidth * m_scale) * 0.5f;
  m_originY = (winHeight - kPspHeight * m_scale) * 0.5f;
}

std::string PSPXMBMenu::displayLabelFor(ItemDef const &item) const {
  std::string label = item.label;
  if (item.action == Action::SetTheme && item.argument == m_themeId) {
    label += " *";
  }
  return label;
}

std::string PSPXMBMenu::selectedThemeLabel() const {
  int const index = themeIndexFromId(m_themeId);
  if (index >= 0)
    return kThemeLabels[index];
  return kThemeLabels[1];
}

cocos2d::ccColor3B
PSPXMBMenu::themeBaseColorFor(std::string const &themeId) const {
  if (themeId == kThemeIdClassic)
    return cocos2d::ccColor3B{24, 128, 224};
  if (themeId == kThemeIdMidnight)
    return cocos2d::ccColor3B{72, 92, 225};
  if (themeId == kThemeIdRuby)
    return cocos2d::ccColor3B{218, 52, 82};
  if (themeId == kThemeIdEmerald)
    return cocos2d::ccColor3B{28, 178, 132};
  if (themeId == kThemeIdSunset)
    return cocos2d::ccColor3B{242, 138, 42};
  return m_loader ? m_loader->monthlyBaseColor()
                  : cocos2d::ccColor3B{24, 128, 224};
}

ThemeColors PSPXMBMenu::computeThemeColors() const {
  ThemeColors colors;
  if (m_themeId == kThemeIdClassic) {
    colors.base = {16, 108, 208};
    colors.top = {0, 26, 128};
    colors.bottom = {58, 174, 226};
    colors.waveA = {168, 228, 255};
    colors.waveB = {255, 255, 255};
    colors.accent = {132, 212, 255};
    return colors;
  }
  if (m_themeId == kThemeIdMidnight) {
    colors.base = {62, 80, 198};
    colors.top = {12, 22, 84};
    colors.bottom = {54, 86, 178};
    colors.waveA = {162, 182, 255};
    colors.waveB = {255, 255, 255};
    colors.accent = {140, 162, 255};
    return colors;
  }
  if (m_themeId == kThemeIdRuby) {
    colors.base = {208, 44, 72};
    colors.top = {96, 12, 34};
    colors.bottom = {216, 86, 118};
    colors.waveA = {255, 196, 208};
    colors.waveB = {255, 255, 255};
    colors.accent = {255, 150, 170};
    return colors;
  }
  if (m_themeId == kThemeIdEmerald) {
    colors.base = {22, 156, 118};
    colors.top = {8, 66, 62};
    colors.bottom = {54, 186, 156};
    colors.waveA = {184, 246, 232};
    colors.waveB = {255, 255, 255};
    colors.accent = {132, 236, 206};
    return colors;
  }
  if (m_themeId == kThemeIdSunset) {
    colors.base = {228, 122, 32};
    colors.top = {114, 42, 12};
    colors.bottom = {244, 172, 74};
    colors.waveA = {255, 224, 178};
    colors.waveB = {255, 255, 255};
    colors.accent = {255, 204, 132};
    return colors;
  }

  cocos2d::ccColor3B const base = m_loader ? m_loader->monthlyBaseColor()
                                           : cocos2d::ccColor3B{16, 108, 208};
  cocos2d::ccColor3B const deepShade{12, 24, 58};
  cocos2d::ccColor3B const white{255, 255, 255};
  colors.base = base;
  colors.top = mixRgb(base, deepShade, 0.56f);
  colors.bottom = mixRgb(base, white, 0.30f);
  colors.waveA = mixRgb(base, white, 0.65f);
  colors.waveB = white;
  colors.accent = mixRgb(base, white, 0.45f);
  colors.monthlyFromImage = m_loader && m_loader->monthlyColorFromImage();
  return colors;
}

void PSPXMBMenu::startColdBoot() {
  if (m_bootNode) {
    m_bootNode->removeFromParentAndCleanup(true);
    m_bootNode = nullptr;
  }

  std::string const bootText =
      Mod::get()->getSettingValue<std::string>("boot-text");
  m_bootNode = XMBBootNode::create(m_loader, bootText, m_themeColors);
  if (!m_bootNode) {
    finishColdBoot();
    return;
  }

  this->addChild(m_bootNode, 200);
  m_bootActive = true;
  m_bootSfxPlayed = false;
  m_bootTime = 0.0f;
  m_uiReveal = 0.0f;
  m_lastSubIconReveal = -1.0f;
  m_lastBatteryReveal = -1.0f;

  if (m_wave) {
    m_wave->setOpacity(0.0f);
    m_wave->setReveal(0.0f);
    m_wave->setMotionScale(1.8f);
  }
  applyUiReveal();
}

void PSPXMBMenu::updateColdBoot(float dt) {
  if (!m_bootActive)
    return;

  float const clampedDt = std::min(std::max(dt, 0.0f), 0.05f);
  m_bootTime += clampedDt;

  if (!m_bootSfxPlayed && m_bootTime >= XMBBootNode::kSfxTriggerTime) {
    m_bootSfxPlayed = true;
    playSfx("boot");
  }

  if (m_bootNode) {
    m_bootNode->setElapsed(m_bootTime);
  }

  if (m_wave) {
    float const waveOp = smoothstep(2.15f, 3.05f, m_bootTime);
    float const waveRev = smoothstep(2.10f, 3.55f, m_bootTime);
    float const waveSpeed =
        1.0f + 0.85f * (1.0f - smoothstep(2.50f, 4.10f, m_bootTime));
    m_wave->setOpacity(waveOp);
    m_wave->setReveal(waveRev);
    m_wave->setMotionScale(waveSpeed);
  }

  m_uiReveal = smoothstep(XMBBootNode::kUiRevealStart,
                          XMBBootNode::kUiRevealEnd, m_bootTime);
  applyUiReveal();

  if (m_bootTime >= XMBBootNode::kTotalDuration) {
    finishColdBoot();
  }
}

void PSPXMBMenu::skipColdBoot() {
  if (!m_bootActive)
    return;
  if (m_bootTime < XMBBootNode::kSkipTargetTime) {
    m_bootTime = XMBBootNode::kSkipTargetTime;
    m_bootSfxPlayed = true;
    if (m_bootNode) {
      m_bootNode->setElapsed(m_bootTime);
    }
    if (m_wave) {
      m_wave->setOpacity(1.0f);
      m_wave->setReveal(1.0f);
      m_wave->setMotionScale(1.0f);
    }
    m_uiReveal = smoothstep(XMBBootNode::kUiRevealStart,
                            XMBBootNode::kUiRevealEnd, m_bootTime);
    applyUiReveal();
  }
}

void PSPXMBMenu::finishColdBoot() {
  m_bootActive = false;
  m_uiReveal = 1.0f;

  if (m_bootNode) {
    m_bootNode->removeFromParentAndCleanup(true);
    m_bootNode = nullptr;
  }
  if (m_wave) {
    m_wave->setOpacity(1.0f);
    m_wave->setReveal(1.0f);
    m_wave->setMotionScale(1.0f);
  }

  applyUiReveal();
}

void PSPXMBMenu::applyUiReveal() {
  float const r = std::clamp(m_uiReveal, 0.0f, 1.0f);

  if (m_underlineBar) {
    m_underlineBar->setOpacity(static_cast<GLubyte>(std::lround(235.0f * r)));
  }
  if (m_underlineShadow) {
    m_underlineShadow->setOpacity(static_cast<GLubyte>(std::lround(95.0f * r)));
  }

  m_subtitleLabel.setOpacity(static_cast<GLubyte>(std::lround(235.0f * r)));
  m_clockLabel.setOpacity(static_cast<GLubyte>(std::lround(245.0f * r)));
  m_usernameLabel.setOpacity(static_cast<GLubyte>(std::lround(140.0f * r)));
  m_legendLabel.setOpacity(static_cast<GLubyte>(std::lround(140.0f * r)));

  if (std::abs(r - m_lastSubIconReveal) > 0.01f) {
    m_lastSubIconReveal = r;
    updateActiveSubmenuIconOpacity();
  }
  if (std::abs(r - m_lastBatteryReveal) > 0.01f) {
    m_lastBatteryReveal = r;
    if (m_batterySprite) {
      m_batterySprite->setOpacity(
          static_cast<GLubyte>(std::lround(255.0f * r)));
    } else {
      redrawBattery();
    }
  }

  updateCategoryVisuals(0.0f);
  updateItemVisuals(0.0f);
}

PSPXMBMenu::ShadowedLabel
PSPXMBMenu::createShadowedLabel(cocos2d::CCNode *parent, int zOrder,
                                std::string const &text, float nativeHeight,
                                float maxWidthNative) {
  ShadowedLabel sLabel;
  if (!parent || !m_loader)
    return sLabel;

  std::string const primaryFont = m_loader->fontName();
  auto makeOne = [&](cocos2d::ccColor3B color) -> cocos2d::CCLabelBMFont * {
    auto *label =
        cocos2d::CCLabelBMFont::create(text.c_str(), primaryFont.c_str());
    bool const usedCustomFont = primaryFont != kFallbackFont;
    if (label && usedCustomFont && !text.empty() &&
        label->getContentSize().width <= 0.5f) {
      label = nullptr;
    }
    if (!label) {
      label = cocos2d::CCLabelBMFont::create(text.c_str(), kFallbackFont);
    }
    if (label) {
      label->setColor(color);
    }
    return label;
  };

  sLabel.shadowOffsetPx = std::max(0.75f, 0.85f * m_scale);
  sLabel.shadow = makeOne(cocos2d::ccColor3B{0, 0, 0});
  sLabel.fg = makeOne(cocos2d::ccColor3B{255, 255, 255});

  if (sLabel.shadow) {
    sLabel.shadow->setOpacity(120);
    sLabel.shadow->setZOrder(zOrder);
    parent->addChild(sLabel.shadow);
  }
  if (sLabel.fg) {
    sLabel.fg->setOpacity(255);
    sLabel.fg->setZOrder(zOrder + 1);
    parent->addChild(sLabel.fg);
  }

  sLabel.setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
  applyShadowedLabelMetrics(sLabel, text, nativeHeight, maxWidthNative);
  return sLabel;
}

void PSPXMBMenu::applyShadowedLabelMetrics(ShadowedLabel &sLabel,
                                           std::string const &text,
                                           float nativeHeight,
                                           float maxWidthNative) {
  auto applyOne = [&](cocos2d::CCLabelBMFont *label) {
    if (!label)
      return;
    label->setString(text.c_str());
    cocos2d::CCSize const rawSize = label->getContentSize();
    float const rawHeight = rawSize.height > 0.5f ? rawSize.height : 1.0f;
    float scale = (nativeHeight * m_scale) / rawHeight;
    if (maxWidthNative > 0.0f && rawSize.width > 0.5f) {
      float const maxPixels = maxWidthNative * m_scale;
      if (rawSize.width * scale > maxPixels) {
        scale = maxPixels / rawSize.width;
      }
    }
    label->setScale(std::max(scale, 0.0001f));
  };

  applyOne(sLabel.shadow);
  applyOne(sLabel.fg);
}

void PSPXMBMenu::drawIconGeometry(cocos2d::CCDrawNode *draw,
                                  std::string const &iconName,
                                  cocos2d::ccColor4F const &color) {
  if (!draw)
    return;
  draw->clear();
  if (color.a <= 0.002f)
    return;

  if (iconName == "play") {
    draw->drawRect(cocos2d::CCPoint(-13.0f, -2.0f),
                   cocos2d::CCPoint(13.0f, 9.0f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawCircle(cocos2d::CCPoint(-11.5f, 3.5f), 6.5f, color, 0.0f, color,
                     24);
    draw->drawCircle(cocos2d::CCPoint(11.5f, 3.5f), 6.5f, color, 0.0f, color,
                     24);

    cocos2d::CCPoint leftGrip[4] = {
        cocos2d::CCPoint(-21.5f, -10.5f),
        cocos2d::CCPoint(-12.5f, -13.0f),
        cocos2d::CCPoint(-8.8f, 1.5f),
        cocos2d::CCPoint(-18.0f, 4.0f),
    };
    draw->drawPolygon(leftGrip, 4, color, 0.0f, color,
                      cocos2d::BorderAlignment::Center);
    draw->drawCircle(cocos2d::CCPoint(-17.0f, -11.7f), 4.8f, color, 0.0f, color,
                     20);

    cocos2d::CCPoint rightGrip[4] = {
        cocos2d::CCPoint(21.5f, -10.5f),
        cocos2d::CCPoint(18.0f, 4.0f),
        cocos2d::CCPoint(8.8f, 1.5f),
        cocos2d::CCPoint(12.5f, -13.0f),
    };
    draw->drawPolygon(rightGrip, 4, color, 0.0f, color,
                      cocos2d::BorderAlignment::Center);
    draw->drawCircle(cocos2d::CCPoint(17.0f, -11.7f), 4.8f, color, 0.0f, color,
                     20);
  } else if (iconName == "profile") {
    draw->drawCircle(cocos2d::CCPoint(0.0f, 9.5f), 8.2f, color, 0.0f, color,
                     32);
    std::vector<cocos2d::CCPoint> shoulders;
    shoulders.reserve(25);
    for (int i = 0; i <= 24; ++i) {
      float const angle = kPi * static_cast<float>(i) / 24.0f;
      shoulders.emplace_back(std::cos(angle) * 16.5f,
                             -13.0f + std::sin(angle) * 14.5f);
    }
    draw->drawPolygon(shoulders.data(),
                      static_cast<unsigned int>(shoulders.size()), color, 0.0f,
                      color, cocos2d::BorderAlignment::Center);
  } else if (iconName == "theme") {
    draw->drawRect(cocos2d::CCPoint(-15.5f, -12.5f),
                   cocos2d::CCPoint(9.5f, 8.5f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-9.5f, 10.5f),
                   cocos2d::CCPoint(15.5f, 13.5f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(12.0f, -7.5f),
                   cocos2d::CCPoint(15.5f, 13.5f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
  } else if (iconName == "system") {
    draw->drawRect(cocos2d::CCPoint(-7.5f, 8.0f),
                   cocos2d::CCPoint(-4.5f, 14.0f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(4.5f, 8.0f), cocos2d::CCPoint(7.5f, 14.0f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-7.5f, 11.4f),
                   cocos2d::CCPoint(7.5f, 14.4f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);

    draw->drawRect(cocos2d::CCPoint(-17.0f, 2.2f),
                   cocos2d::CCPoint(17.0f, 8.2f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-17.0f, -12.5f),
                   cocos2d::CCPoint(17.0f, 0.0f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-3.5f, -1.8f), cocos2d::CCPoint(3.5f, 3.8f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
  } else {
    draw->drawCircle(cocos2d::CCPoint(0.0f, 0.0f), 16.0f, color, 0.0f, color,
                     32);
  }
}

void PSPXMBMenu::drawSubmenuIconGeometry(cocos2d::CCDrawNode *draw,
                                         std::string const &categoryId,
                                         cocos2d::ccColor4F const &color) {
  if (!draw)
    return;
  draw->clear();
  if (color.a <= 0.002f)
    return;

  if (categoryId == "profile") {
    draw->drawCircle(cocos2d::CCPoint(0.0f, 4.5f), 4.2f, color, 0.0f, color,
                     20);
    std::vector<cocos2d::CCPoint> shoulders;
    shoulders.reserve(17);
    for (int i = 0; i <= 16; ++i) {
      float const angle = kPi * static_cast<float>(i) / 16.0f;
      shoulders.emplace_back(std::cos(angle) * 8.5f,
                             -7.5f + std::sin(angle) * 7.5f);
    }
    draw->drawPolygon(shoulders.data(),
                      static_cast<unsigned int>(shoulders.size()), color, 0.0f,
                      color, cocos2d::BorderAlignment::Center);
  } else if (categoryId == "theme") {
    draw->drawRect(cocos2d::CCPoint(-8.5f, -6.5f), cocos2d::CCPoint(5.5f, 5.0f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-4.5f, 6.2f), cocos2d::CCPoint(9.0f, 8.2f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(6.8f, -3.8f), cocos2d::CCPoint(9.0f, 8.2f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
  } else if (categoryId == "system") {
    draw->drawRect(cocos2d::CCPoint(-4.0f, 4.0f), cocos2d::CCPoint(-2.2f, 7.5f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(2.2f, 4.0f), cocos2d::CCPoint(4.0f, 7.5f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-4.0f, 6.0f), cocos2d::CCPoint(4.0f, 7.8f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-9.5f, 1.0f), cocos2d::CCPoint(9.5f, 4.2f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-9.5f, -7.2f),
                   cocos2d::CCPoint(9.5f, -0.3f), color, 0.0f, color,
                   cocos2d::BorderAlignment::Center);
    draw->drawRect(cocos2d::CCPoint(-2.0f, -1.2f), cocos2d::CCPoint(2.0f, 1.8f),
                   color, 0.0f, color, cocos2d::BorderAlignment::Center);
  } else {
    cocos2d::CCPoint card[5] = {
        cocos2d::CCPoint(-6.5f, -7.5f),  cocos2d::CCPoint(10.5f, -7.5f),
        cocos2d::CCPoint(10.5f, 7.5f),   cocos2d::CCPoint(-10.5f, 7.5f),
        cocos2d::CCPoint(-10.5f, -3.5f),
    };
    draw->drawPolygon(card, 5, color, 0.0f, color,
                      cocos2d::BorderAlignment::Center);
  }
}

void PSPXMBMenu::updateActiveSubmenuIcon() {
  if (!m_activeSubIconNode || !m_loader)
    return;
  if (m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;
  auto const &category = m_categories[m_activeCategory];
  if (m_activeItem < 0 ||
      m_activeItem >= static_cast<int>(category.items.size()))
    return;
  auto const &item = category.items[m_activeItem];

  std::string const key = category.id + ":" + item.id;
  if (key == m_activeSubIconKey)
    return;
  m_activeSubIconKey = key;
  m_activeSubIconCategoryId = category.id;

  m_activeSubIconNode->removeAllChildrenWithCleanup(true);
  m_activeSubIconShadow = nullptr;
  m_activeSubIconFg = nullptr;
  m_activeSubIconSprite = nullptr;

  auto const &layout = m_loader->layout();
  float const subY = (layout.activeItemY + layout.subtitleY) * 0.5f;
  m_activeSubIconNode->setPosition(pspToNativePoint(layout.focusX, subY));

  if (auto *sprite = m_loader->createIcon("sub_" + item.id)) {
    cocos2d::CCSize const size = sprite->getContentSize();
    float const maxDim = std::max(size.width, size.height);
    if (maxDim > 0.001f) {
      sprite->setScale(layout.itemIconSize / maxDim);
    }
    sprite->setPosition(cocos2d::CCPoint(0.0f, 0.0f));
    m_activeSubIconSprite = sprite;
    m_activeSubIconNode->addChild(sprite, 1);
    updateActiveSubmenuIconOpacity();
    return;
  }

  auto *shadowDraw = cocos2d::CCDrawNode::create();
  auto *fgDraw = cocos2d::CCDrawNode::create();
  enableStandardAlpha(shadowDraw);
  enableStandardAlpha(fgDraw);
  if (shadowDraw && fgDraw) {
    shadowDraw->setPosition(cocos2d::CCPoint(1.0f, -1.0f));
    float const iconScale = std::max(0.5f, layout.itemIconSize / 20.0f);
    shadowDraw->setScale(iconScale);
    fgDraw->setScale(iconScale);
    m_activeSubIconShadow = shadowDraw;
    m_activeSubIconFg = fgDraw;
    m_activeSubIconNode->addChild(shadowDraw, 0);
    m_activeSubIconNode->addChild(fgDraw, 1);
    updateActiveSubmenuIconOpacity();
  }
}

void PSPXMBMenu::updateActiveSubmenuIconOpacity() {
  float const r = std::clamp(m_uiReveal, 0.0f, 1.0f);
  if (m_activeSubIconSprite) {
    m_activeSubIconSprite->setOpacity(
        static_cast<GLubyte>(std::lround(255.0f * r)));
    return;
  }
  if (m_activeSubIconShadow && m_activeSubIconFg) {
    drawSubmenuIconGeometry(m_activeSubIconShadow, m_activeSubIconCategoryId,
                            cocos2d::ccColor4F{0.0f, 0.0f, 0.0f, 0.28f * r});
    drawSubmenuIconGeometry(m_activeSubIconFg, m_activeSubIconCategoryId,
                            cocos2d::ccColor4F{1.0f, 1.0f, 1.0f, 0.96f * r});
  }
}

void PSPXMBMenu::buildBackground() {
  cocos2d::ccColor4B const top{m_themeColors.top.r, m_themeColors.top.g,
                               m_themeColors.top.b, 255};
  cocos2d::ccColor4B const bottom{m_themeColors.bottom.r,
                                  m_themeColors.bottom.g,
                                  m_themeColors.bottom.b, 255};

  m_gradient = cocos2d::CCLayerGradient::create(top, bottom,
                                                cocos2d::CCPoint(0.0f, -1.0f));
  if (m_gradient) {
    m_gradient->setContentSize(m_winSize);
    this->addChild(m_gradient, -20);
  } else if (auto *flat = cocos2d::CCLayerColor::create(bottom, m_winSize.width,
                                                        m_winSize.height)) {
    this->addChild(flat, -20);
  }

  m_backdropSprite = m_loader->createUiSprite("bg");
  if (m_backdropSprite) {
    cocos2d::CCSize const source = m_backdropSprite->getContentSize();
    if (source.width > 0.001f && source.height > 0.001f) {
      float const scale = std::max(m_winSize.width / source.width,
                                   m_winSize.height / source.height);
      m_backdropSprite->setScale(scale);
    }
    m_backdropSprite->setPosition(
        cocos2d::CCPoint(m_winSize.width * 0.5f, m_winSize.height * 0.5f));
    m_backdropSprite->setOpacity(150);
    this->addChild(m_backdropSprite, -15);
  }

  m_wave = XMBWaveNode::create();
  if (m_wave) {
    m_wave->setWaveColors(m_themeColors.waveA, m_themeColors.waveB);
    this->addChild(m_wave, -10);
  }
}

void PSPXMBMenu::buildNativeLayers() {
  m_nativeLayer = cocos2d::CCNode::create();
  if (m_nativeLayer) {
    m_nativeLayer->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
    m_nativeLayer->setPosition(cocos2d::CCPoint(m_originX, m_originY));
    m_nativeLayer->setScale(m_scale);
    this->addChild(m_nativeLayer, 5);
  }

  m_uiRoot = cocos2d::CCNode::create();
  if (m_uiRoot) {
    m_uiRoot->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
    this->addChild(m_uiRoot, 10);
  }
}

void PSPXMBMenu::buildCategoryVisuals() {
  m_categoryVisuals.clear();
  if (!m_nativeLayer || !m_uiRoot)
    return;

  for (auto const &category : m_categories) {
    CategoryVisual visual;
    visual.iconName = category.iconName;

    visual.iconRoot = cocos2d::CCNode::create();
    if (visual.iconRoot) {
      if (auto *sprite = m_loader->createIcon(category.iconName)) {
        cocos2d::CCSize const size = sprite->getContentSize();
        float const maxDimension = std::max(size.width, size.height);
        if (maxDimension > 0.001f) {
          sprite->setScale(44.0f / maxDimension);
        }
        sprite->setPosition(cocos2d::CCPoint(0.0f, 0.0f));
        visual.spriteIcon = sprite;
        visual.iconRoot->addChild(sprite, 1);
      } else {
        visual.shadowDraw = cocos2d::CCDrawNode::create();
        visual.fgDraw = cocos2d::CCDrawNode::create();
        enableStandardAlpha(visual.shadowDraw);
        enableStandardAlpha(visual.fgDraw);
        if (visual.shadowDraw) {
          visual.shadowDraw->setPosition(cocos2d::CCPoint(1.3f, -1.3f));
          visual.iconRoot->addChild(visual.shadowDraw, 0);
        }
        if (visual.fgDraw) {
          visual.iconRoot->addChild(visual.fgDraw, 1);
        }
      }
      visual.iconRoot->setZOrder(3);
      m_nativeLayer->addChild(visual.iconRoot);
    }

    visual.label =
        createShadowedLabel(m_uiRoot, 3, category.label,
                            m_loader->layout().categoryLabelHeight, 130.0f);
    visual.label.setColor(cocos2d::ccColor3B{255, 255, 255});
    visual.label.setVisible(false);

    m_categoryVisuals.push_back(visual);
  }
}

void PSPXMBMenu::layoutItemContent(ItemVisual &visual, ItemDef const &item) {
  if (!visual.label.fg)
    return;

  float const maxWidth = std::max(
      80.0f,
      (m_loader->layout().hairlineRightX - submenuTextXNative()) - 10.0f);
  float const titleHeight = visual.hasStatus
                                ? (m_loader->layout().itemLabelHeight * 0.88f)
                                : m_loader->layout().itemLabelHeight;
  applyShadowedLabelMetrics(visual.label, displayLabelFor(item), titleHeight,
                            maxWidth);

  visual.label.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
  float offsetX = 0.0f;
  if (visual.badge) {
    visual.badge->setPosition(
        cocos2d::CCPoint(visual.badgeWidthPx * 0.5f, 0.0f));
    offsetX = visual.badgeWidthPx + 5.5f * m_scale;
  }
  visual.labelOffsetX = offsetX;
  visual.label.setPosition(cocos2d::CCPoint(offsetX, 0.0f));

  if (visual.hasStatus && visual.statusLabel.fg) {
    applyShadowedLabelMetrics(visual.statusLabel, item.statusLine, 6.8f,
                              maxWidth);
    visual.statusLabel.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
    visual.statusLabel.setColor(cocos2d::ccColor3B{205, 224, 248});
    visual.statusLabel.setPosition(
        cocos2d::CCPoint(offsetX, -6.2f * m_scale));
  }
}

void PSPXMBMenu::buildItemVisuals() {
  for (auto &visual : m_itemVisuals) {
    if (visual.root)
      visual.root->removeFromParentAndCleanup(true);
  }
  m_itemVisuals.clear();

  if (!m_uiRoot || m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size())) {
    return;
  }

  auto const &items = m_categories[m_activeCategory].items;
  m_itemVisuals.reserve(items.size());

  for (auto const &item : items) {
    ItemVisual visual;

    auto *container = cocos2d::CCNode::create();
    visual.root = container;
    if (container) {
      container->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
      container->setZOrder(2);
      container->setVisible(false);
      m_uiRoot->addChild(container);
    }

    if (container) {
      float const maxWidth = std::max(
          80.0f,
          (m_loader->layout().hairlineRightX - submenuTextXNative()) - 10.0f);
      bool const hasStatus = !item.statusLine.empty();
      visual.hasStatus = hasStatus;
      float const titleHeight = hasStatus
                                    ? (m_loader->layout().itemLabelHeight * 0.88f)
                                    : m_loader->layout().itemLabelHeight;
      visual.label = createShadowedLabel(container, 1, displayLabelFor(item),
                                         titleHeight, maxWidth);
      if (hasStatus) {
        visual.statusLabel =
            createShadowedLabel(container, 1, item.statusLine, 6.8f, maxWidth);
        visual.statusLabel.setColor(cocos2d::ccColor3B{205, 224, 248});
      }

      if (item.action == Action::SetTheme) {
        if (auto *dot = cocos2d::CCDrawNode::create()) {
          enableStandardAlpha(dot);
          float const radius = std::max(2.5f, 4.2f * m_scale);
          visual.badge = dot;
          visual.badgeColor = themeBaseColorFor(item.argument);
          visual.hasBadge = true;
          visual.badgeLastAlpha = -1.0f;
          visual.badgeWidthPx = radius * 2.2f;
          container->addChild(dot, 2);
        }
      }

      layoutItemContent(visual, item);
    }
    m_itemVisuals.push_back(visual);
  }
}

void PSPXMBMenu::rebuildItemVisuals() {
  buildItemVisuals();
  m_activeSubIconKey.clear();
  updateActiveSubmenuIcon();
  updateItemTargets(false);
  for (auto &visual : m_itemVisuals) {
    if (visual.slotVisible) {
      visual.alphaCurrent = 0.0f;
    }
  }
  updateItemVisuals(0.0f);
}

void PSPXMBMenu::updateItemTargets(bool snap) {
  if (!m_loader)
    return;
  auto const &layout = m_loader->layout();

  for (int i = 0; i < static_cast<int>(m_itemVisuals.size()); ++i) {
    ItemVisual &visual = m_itemVisuals[i];
    bool const wasVisible = visual.slotVisible;

    float y = layout.activeItemY;
    bool visible = false;
    bool active = false;

    if (i == m_activeItem) {
      visible = true;
      active = true;
      y = layout.activeItemY;
    } else if (i < m_activeItem) {
      int const rank = m_activeItem - i - 1;
      y = layout.aboveFirstY - static_cast<float>(rank) * layout.aboveSpacing;
      visible = rank < layout.maxAboveItems;
    } else {
      int const rank = i - m_activeItem - 1;
      y = layout.upcomingFirstY +
          static_cast<float>(rank) * layout.upcomingSpacing;
      visible = rank < layout.maxBelowItems;
    }

    visual.slotVisible = visible;
    visual.slotActive = active;
    visual.yTarget = y;
    visual.alphaTarget = visible ? 1.0f : 0.0f;

    if (snap) {
      visual.yCurrent = y;
      visual.alphaCurrent = visual.alphaTarget;
    } else if (!wasVisible && visible) {
      visual.yCurrent = y;
    }
  }

  updateActiveSubmenuIcon();
  updateActiveItemStyle();
}

void PSPXMBMenu::updateActiveItemStyle() {
  if (!m_loader || m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;
  auto const &items = m_categories[m_activeCategory].items;
  if (m_activeItem < 0 || m_activeItem >= static_cast<int>(items.size()))
    return;

  auto const &layout = m_loader->layout();
  for (auto &visual : m_itemVisuals) {
    visual.label.setColor(visual.slotActive
                              ? cocos2d::ccColor3B{255, 255, 255}
                              : cocos2d::ccColor3B{230, 240, 255});
  }

  float const maxWidth =
      std::max(80.0f, (layout.hairlineRightX - submenuTextXNative()) - 10.0f);
  applyShadowedLabelMetrics(m_subtitleLabel, items[m_activeItem].subtitle,
                            layout.subtitleHeight, maxWidth);
  m_subtitleLabel.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
  m_subtitleLabel.setColor(cocos2d::ccColor3B{235, 245, 255});
  m_subtitleLabel.setOpacity(
      static_cast<GLubyte>(std::lround(235.0f * m_uiReveal)));
  m_subtitleLabel.setPosition(
      pspToScreen(submenuTextXNative(), layout.subtitleY));
}

void PSPXMBMenu::updateCategoryVisuals(float dt) {
  if (!m_loader || m_categoryVisuals.empty())
    return;
  auto const &layout = m_loader->layout();

  if (dt <= 0.0f) {
    m_displayCategory = static_cast<float>(m_activeCategory);
  } else {
    float const alpha = 1.0f - std::exp(-std::max(dt, 0.0f) * 11.0f);
    m_displayCategory +=
        (static_cast<float>(m_activeCategory) - m_displayCategory) * alpha;
    if (std::abs(static_cast<float>(m_activeCategory) - m_displayCategory) <
        0.001f) {
      m_displayCategory = static_cast<float>(m_activeCategory);
    }
  }

  float const pulse = 1.0f + 0.025f * std::sin(m_pulseTime * 2.8f);
  float const reveal = std::clamp(m_uiReveal, 0.0f, 1.0f);

  for (int i = 0; i < static_cast<int>(m_categoryVisuals.size()); ++i) {
    CategoryVisual &visual = m_categoryVisuals[i];
    float const delta = static_cast<float>(i) - m_displayCategory;
    float const focus = std::exp(-delta * delta * 2.8f);
    float const baseSize =
        layout.inactiveIconSize +
        (layout.activeIconSize - layout.inactiveIconSize) * focus;
    float const size = baseSize * (i == m_activeCategory ? pulse : 1.0f);
    float const x = layout.focusX + delta * layout.categorySpacing;
    float const targetAlpha = (0.68f + 0.32f * focus) * reveal;

    if (visual.iconRoot) {
      visual.iconRoot->setPosition(pspToNativePoint(x, layout.iconBarY));
      visual.iconRoot->setScale(std::max(0.01f, size / 44.0f));
    }

    if (visual.spriteIcon) {
      visual.spriteIcon->setOpacity(
          static_cast<GLubyte>(std::lround(targetAlpha * 255.0f)));
    } else if (visual.fgDraw && visual.shadowDraw &&
               std::abs(targetAlpha - visual.lastAlpha) > 0.015f) {
      visual.lastAlpha = targetAlpha;
      drawIconGeometry(
          visual.shadowDraw, visual.iconName,
          cocos2d::ccColor4F{0.0f, 0.0f, 0.0f, 0.25f * targetAlpha});
      drawIconGeometry(visual.fgDraw, visual.iconName,
                       cocos2d::ccColor4F{1.0f, 1.0f, 1.0f, targetAlpha});
    }

    bool const isActive = (i == m_activeCategory);
    float const visibility =
        isActive ? std::clamp((focus - 0.68f) / 0.32f, 0.0f, 1.0f) * reveal
                 : 0.0f;
    visual.label.setVisible(visibility > 0.01f);
    if (visibility > 0.01f) {
      visual.label.setPosition(pspToScreen(x, layout.categoryLabelY));
      visual.label.setOpacity(
          static_cast<GLubyte>(std::lround(visibility * 255.0f)));
    }
  }
}

void PSPXMBMenu::updateItemVisuals(float dt) {
  if (!m_loader)
    return;
  float const textX = submenuTextXNative();
  float const blend = dt > 0.0f ? (1.0f - std::exp(-dt * 12.0f)) : 0.0f;
  float const reveal = std::clamp(m_uiReveal, 0.0f, 1.0f);

  for (auto &visual : m_itemVisuals) {
    if (dt > 0.0f) {
      visual.yCurrent += (visual.yTarget - visual.yCurrent) * blend;
      visual.alphaCurrent += (visual.alphaTarget - visual.alphaCurrent) * blend;
      if (std::abs(visual.yTarget - visual.yCurrent) < 0.004f)
        visual.yCurrent = visual.yTarget;
      if (std::abs(visual.alphaTarget - visual.alphaCurrent) < 0.002f)
        visual.alphaCurrent = visual.alphaTarget;
    }

    bool const shown = visual.slotVisible || visual.alphaCurrent > 0.005f;
    if (visual.root) {
      visual.root->setVisible(shown);
      if (shown) {
        float const slideX =
            (1.0f - std::clamp(visual.alphaCurrent, 0.0f, 1.0f)) * 18.0f;
        float const activeNudge = visual.slotActive ? 3.5f : 0.0f;
        visual.root->setPosition(
            pspToScreen(textX + slideX + activeNudge, visual.yCurrent));
        visual.root->setScale(visual.slotActive ? 1.045f : 0.96f);
      }
    }

    float const baseOpacity = visual.slotActive ? 255.0f : 185.0f;
    float const opacity =
        std::clamp(visual.alphaCurrent, 0.0f, 1.0f) * baseOpacity * reveal;
    visual.label.setOpacity(static_cast<GLubyte>(std::lround(opacity)));
    if (visual.hasStatus) {
      if (visual.slotActive) {
        visual.label.setPosition(cocos2d::CCPoint(visual.labelOffsetX, 0.0f));
        visual.statusLabel.setVisible(false);
      } else {
        visual.label.setPosition(
            cocos2d::CCPoint(visual.labelOffsetX, 3.6f * m_scale));
        visual.statusLabel.setPosition(
            cocos2d::CCPoint(visual.labelOffsetX, -6.2f * m_scale));
        visual.statusLabel.setVisible(shown);
        visual.statusLabel.setOpacity(
            static_cast<GLubyte>(std::lround(opacity * 0.86f)));
      }
    }

    if (visual.badge && visual.hasBadge) {
      visual.badge->setVisible(shown);
      float const badgeAlpha =
          shown ? (std::clamp(visual.alphaCurrent, 0.0f, 1.0f) * reveal) : 0.0f;
      if (std::abs(badgeAlpha - visual.badgeLastAlpha) > 0.02f) {
        visual.badgeLastAlpha = badgeAlpha;
        visual.badge->clear();
        if (badgeAlpha > 0.01f) {
          float const radius = std::max(2.5f, 4.2f * m_scale);
          cocos2d::ccColor4F const fill =
              toColor4F(visual.badgeColor, 0.96f * badgeAlpha);
          cocos2d::ccColor4F const ring{1.0f, 1.0f, 1.0f, 0.72f * badgeAlpha};
          visual.badge->drawCircle(cocos2d::CCPoint(0.0f, 0.0f), radius, fill,
                                   0.8f, ring, 24);
        }
      }
    }
  }
}

void PSPXMBMenu::buildChrome() {
  if (!m_nativeLayer || !m_uiRoot)
    return;
  auto const &layout = m_loader->layout();

  float const lineStartX = pspToScreen(submenuTextXNative(), 0.0f).x;
  float const lineRightX = m_winSize.width - 10.0f * m_scale;
  float const lineWidthPx = std::max(40.0f, lineRightX - lineStartX);
  float const lineThicknessPx = std::max(1.2f, 1.15f * m_scale);
  float const underlineY =
      pspToScreen(0.0f, (layout.activeItemY + layout.subtitleY) * 0.5f).y;

  m_underlineShadow = cocos2d::CCLayerColor::create(
      cocos2d::ccColor4B{0, 0, 0, 95}, lineWidthPx, lineThicknessPx);
  if (m_underlineShadow) {
    m_underlineShadow->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
    m_underlineShadow->setPosition(
        cocos2d::CCPoint(lineStartX, underlineY - lineThicknessPx));
    m_uiRoot->addChild(m_underlineShadow, 1);
  }

  m_underlineBar = cocos2d::CCLayerColor::create(
      cocos2d::ccColor4B{255, 255, 255, 235}, lineWidthPx, lineThicknessPx);
  if (m_underlineBar) {
    m_underlineBar->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
    m_underlineBar->setPosition(cocos2d::CCPoint(lineStartX, underlineY));
    m_uiRoot->addChild(m_underlineBar, 2);
  }

  m_activeSubIconNode = cocos2d::CCNode::create();
  if (m_activeSubIconNode) {
    m_activeSubIconNode->setZOrder(4);
    m_nativeLayer->addChild(m_activeSubIconNode);
    m_activeSubIconKey.clear();
    updateActiveSubmenuIcon();
  }

  m_batterySprite = m_loader->createUiSprite("battery");
  if (m_batterySprite) {
    float const sourceHeight =
        std::max(1.0f, m_batterySprite->getContentSize().height);
    m_batterySpriteScale =
        std::max(0.01f, (layout.hudClockHeight * 0.90f) / sourceHeight);
    m_batterySprite->setScale(m_batterySpriteScale);
    m_batterySprite->setAnchorPoint(cocos2d::CCPoint(1.0f, 0.5f));
    m_batterySprite->setPosition(
        pspToNativePoint(layout.hudRight, layout.hudY));
    m_batterySprite->setZOrder(6);
    m_nativeLayer->addChild(m_batterySprite);
  } else {
    m_batteryDraw = cocos2d::CCDrawNode::create();
    enableStandardAlpha(m_batteryDraw);
    if (m_batteryDraw) {
      m_batteryDraw->setZOrder(6);
      m_nativeLayer->addChild(m_batteryDraw);
    }
  }

  redrawBattery();
}

void PSPXMBMenu::redrawBattery() {
  if (m_batterySprite || !m_batteryDraw || !m_loader)
    return;
  m_batteryDraw->clear();

  float const reveal = std::clamp(m_uiReveal, 0.0f, 1.0f);
  if (reveal <= 0.005f)
    return;

  auto const &layout = m_loader->layout();
  float const right = layout.hudRight;
  float const centerY = kPspHeight - layout.hudY;
  float const bodyW = 19.0f;
  float const bodyH = 9.5f;
  float const nubW = 2.0f;
  float const nubH = 4.5f;
  float const bodyRight = right - nubW;
  float const bodyLeft = bodyRight - bodyW;
  float const bodyBottom = centerY - bodyH * 0.5f;

  cocos2d::ccColor4F const shadow{0.0f, 0.0f, 0.0f, 0.35f * reveal};
  cocos2d::ccColor4F const outline{1.0f, 1.0f, 1.0f, 0.95f * reveal};
  cocos2d::ccColor4F const transparent{0.0f, 0.0f, 0.0f, 0.0f};

  m_batteryDraw->drawRect(
      cocos2d::CCPoint(bodyLeft + 0.8f, bodyBottom - 0.8f),
      cocos2d::CCPoint(bodyRight + 0.8f, bodyBottom + bodyH - 0.8f),
      transparent, 0.75f, shadow, cocos2d::BorderAlignment::Center);
  m_batteryDraw->drawRect(cocos2d::CCPoint(bodyLeft, bodyBottom),
                          cocos2d::CCPoint(bodyRight, bodyBottom + bodyH),
                          transparent, 0.75f, outline,
                          cocos2d::BorderAlignment::Center);
  m_batteryDraw->drawRect(
      cocos2d::CCPoint(bodyRight + 0.2f, centerY - nubH * 0.5f),
      cocos2d::CCPoint(right, centerY + nubH * 0.5f), outline, 0.0f, outline,
      cocos2d::BorderAlignment::Center);

  int bars = 3;
  if (m_batteryLevel <= 0.15f && !m_batteryCharging)
    bars = 1;
  else if (m_batteryLevel <= 0.38f)
    bars = 1;
  else if (m_batteryLevel <= 0.72f)
    bars = 2;

  cocos2d::ccColor4F barColor{1.0f, 1.0f, 1.0f, 0.95f * reveal};
  if (!m_batteryCharging && m_batteryLevel <= 0.18f) {
    barColor = cocos2d::ccColor4F{1.0f, 0.35f, 0.35f, 0.95f * reveal};
  }

  float const padX = 2.0f;
  float const padY = 1.9f;
  float const gap = 1.4f;
  float const barW = (bodyW - padX * 2.0f - gap * 2.0f) / 3.0f;

  for (int i = 0; i < bars; ++i) {
    float const x0 = bodyLeft + padX + static_cast<float>(i) * (barW + gap);
    m_batteryDraw->drawRect(
        cocos2d::CCPoint(x0, bodyBottom + padY),
        cocos2d::CCPoint(x0 + barW, bodyBottom + bodyH - padY), barColor, 0.0f,
        barColor, cocos2d::BorderAlignment::Center);
  }
}

float PSPXMBMenu::batteryVisualWidthNative() const {
  if (m_batterySprite) {
    return m_batterySprite->getContentSize().width * m_batterySpriteScale;
  }
  return 21.0f;
}

void PSPXMBMenu::buildHud() {
  if (!m_uiRoot || !m_loader)
    return;
  auto const &layout = m_loader->layout();

  m_clockLabel = createShadowedLabel(m_uiRoot, 4, "12/18 12:00PM",
                                     layout.hudClockHeight, 160.0f);
  m_clockLabel.setAnchorPoint(cocos2d::CCPoint(1.0f, 0.5f));
  m_clockLabel.setColor(cocos2d::ccColor3B{255, 255, 255});
  m_clockLabel.setOpacity(
      static_cast<GLubyte>(std::lround(245.0f * m_uiReveal)));

  m_usernameLabel =
      createShadowedLabel(m_uiRoot, 4, "Player", layout.hudLabelHeight, 140.0f);
  m_usernameLabel.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
  m_usernameLabel.setColor(cocos2d::ccColor3B{255, 255, 255});
  m_usernameLabel.setOpacity(
      static_cast<GLubyte>(std::lround(140.0f * m_uiReveal)));
  m_usernameLabel.setPosition(
      pspToScreen(layout.hairlineLeftX, layout.legendY));

#ifdef GEODE_IS_MOBILE
  std::string const legend = "TAP Select   ESC Back";
#else
  std::string const legend = "ARROWS/WASD Move   ENTER Select   ESC Back";
#endif
  m_legendLabel =
      createShadowedLabel(m_uiRoot, 4, legend, layout.legendHeight, 300.0f);
  m_legendLabel.setAnchorPoint(cocos2d::CCPoint(1.0f, 0.5f));
  m_legendLabel.setColor(cocos2d::ccColor3B{255, 255, 255});
  m_legendLabel.setOpacity(
      static_cast<GLubyte>(std::lround(140.0f * m_uiReveal)));
  m_legendLabel.setPosition(pspToScreen(layout.hairlineRightX, layout.legendY));

  m_batteryAccumulator = 0.0f;
  m_clockAccumulator = 0.0f;
  refreshBattery(true);
  refreshClock(true);
  refreshUsername();
}

void PSPXMBMenu::buildSubtitle() {
  if (!m_uiRoot || !m_loader)
    return;
  auto const &layout = m_loader->layout();

  m_subtitleLabel = createShadowedLabel(m_uiRoot, 1, "PSP XMB",
                                        layout.subtitleHeight, 320.0f);
  m_subtitleLabel.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
  m_subtitleLabel.setColor(cocos2d::ccColor3B{235, 245, 255});
  m_subtitleLabel.setOpacity(
      static_cast<GLubyte>(std::lround(235.0f * m_uiReveal)));
  m_subtitleLabel.setPosition(
      pspToScreen(submenuTextXNative(), layout.subtitleY));
}

void PSPXMBMenu::refreshUsername() {
  if (!m_usernameLabel.fg || !m_loader)
    return;
  auto const &layout = m_loader->layout();

  std::string name = "Player";
  if (auto *gameManager = GameManager::sharedState()) {
    if (!gameManager->m_playerName.empty())
      name = gameManager->m_playerName;
  }
  applyShadowedLabelMetrics(m_usernameLabel, name, layout.hudLabelHeight,
                            140.0f);
  m_usernameLabel.setAnchorPoint(cocos2d::CCPoint(0.0f, 0.5f));
  m_usernameLabel.setPosition(
      pspToScreen(layout.hairlineLeftX, layout.legendY));
  m_usernameLabel.setOpacity(
      static_cast<GLubyte>(std::lround(140.0f * m_uiReveal)));
}

void PSPXMBMenu::refreshClock(bool force) {
  if (!m_clockLabel.fg || !m_loader)
    return;
  auto const &layout = m_loader->layout();
  bool const use24Hour = Mod::get()->getSettingValue<bool>("clock-24h");
  std::string const text = formatPspDateTime(use24Hour);
  if (!force && text == m_lastClockText)
    return;

  m_lastClockText = text;
  applyShadowedLabelMetrics(m_clockLabel, text, layout.hudClockHeight, 160.0f);
  m_clockLabel.setAnchorPoint(cocos2d::CCPoint(1.0f, 0.5f));
  m_clockLabel.setColor(cocos2d::ccColor3B{255, 255, 255});
  m_clockLabel.setOpacity(
      static_cast<GLubyte>(std::lround(245.0f * m_uiReveal)));
  refreshHudAlignment();
}

void PSPXMBMenu::refreshBattery(bool force) {
  if (!m_loader)
    return;

#ifdef GEODE_IS_WINDOWS
  SYSTEM_POWER_STATUS status{};
  if (GetSystemPowerStatus(&status)) {
    if (status.BatteryLifePercent <= 100) {
      m_batteryLevel = static_cast<float>(status.BatteryLifePercent) / 100.0f;
    } else {
      m_batteryLevel = 1.0f;
    }
    m_batteryCharging =
        status.ACLineStatus == 1 || (status.BatteryFlag & 8) != 0;
  } else {
    m_batteryLevel = 1.0f;
    m_batteryCharging = false;
  }
#else
  m_batteryLevel = 0.85f;
  m_batteryCharging = false;
#endif

  if (force)
    redrawBattery();
}

void PSPXMBMenu::refreshHudAlignment() {
  if (!m_loader || !m_clockLabel.fg)
    return;
  auto const &layout = m_loader->layout();

  float const clockRight = layout.hudRight - batteryVisualWidthNative() - 6.0f;
  m_clockLabel.setAnchorPoint(cocos2d::CCPoint(1.0f, 0.5f));
  m_clockLabel.setPosition(pspToScreen(clockRight, layout.hudY));
}

void PSPXMBMenu::applyThemeToVisuals() {
  if (m_gradient) {
    m_gradient->setStartColor(m_themeColors.top);
    m_gradient->setEndColor(m_themeColors.bottom);
    m_gradient->setStartOpacity(255);
    m_gradient->setEndOpacity(255);
  }
  if (m_wave) {
    m_wave->setWaveColors(m_themeColors.waveA, m_themeColors.waveB);
  }
  if (m_bootNode) {
    m_bootNode->setThemeColors(m_themeColors);
  }
}

void PSPXMBMenu::updateThemeMarkers() {
  if (!m_loader || m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;
  auto const &items = m_categories[m_activeCategory].items;

  for (int i = 0; i < static_cast<int>(m_itemVisuals.size()) &&
                  i < static_cast<int>(items.size());
       ++i) {
    if (items[i].action == Action::SetTheme) {
      layoutItemContent(m_itemVisuals[i], items[i]);
    }
  }
  updateActiveItemStyle();
  updateItemVisuals(0.0f);
}

void PSPXMBMenu::applyThemeSelection(std::string const &themeId) {
  int const index = themeIndexFromId(themeId);
  if (index < 0)
    return;

  m_themeId = themeId;
  Mod::get()->setSavedValue<std::string>("selected-theme", m_themeId);
  m_themeColors = computeThemeColors();

  applyThemeToVisuals();
  updateThemeMarkers();
}

void PSPXMBMenu::clearVisualPointers() {
  m_bootNode = nullptr;
  m_gameBootNode = nullptr;
  m_gradient = nullptr;
  m_backdropSprite = nullptr;
  m_wave = nullptr;
  m_nativeLayer = nullptr;
  m_uiRoot = nullptr;

  m_underlineBar = nullptr;
  m_underlineShadow = nullptr;
  m_activeSubIconNode = nullptr;
  m_activeSubIconShadow = nullptr;
  m_activeSubIconFg = nullptr;
  m_activeSubIconSprite = nullptr;
  m_activeSubIconCategoryId.clear();
  m_activeSubIconKey.clear();
  m_batteryDraw = nullptr;
  m_batterySprite = nullptr;
  m_batterySpriteScale = 1.0f;

  m_subtitleLabel = ShadowedLabel{};
  m_usernameLabel = ShadowedLabel{};
  m_clockLabel = ShadowedLabel{};
  m_legendLabel = ShadowedLabel{};

  m_categoryVisuals.clear();
  m_itemVisuals.clear();
}

void PSPXMBMenu::rebuildAll() {
  this->removeAllChildrenWithCleanup(true);
  clearVisualPointers();

  refreshTransform();
  m_themeColors = computeThemeColors();

  int const categoryCount = static_cast<int>(m_categories.size());
  if (categoryCount == 0)
    return;
  m_activeCategory = std::clamp(m_activeCategory, 0, categoryCount - 1);
  int const itemCount =
      static_cast<int>(m_categories[m_activeCategory].items.size());
  m_activeItem = std::clamp(m_activeItem, 0, std::max(0, itemCount - 1));
  m_displayCategory = static_cast<float>(m_activeCategory);

  buildBackground();
  buildNativeLayers();
  buildCategoryVisuals();
  buildChrome();
  buildItemVisuals();
  buildSubtitle();
  buildHud();

  updateItemTargets(true);
  updateCategoryVisuals(0.0f);
  updateItemVisuals(0.0f);
}

void PSPXMBMenu::reloadLocalAssets() {
  if (!m_loader)
    return;
  bool const bootWasActive = m_bootActive;
  m_loader->reload();
  rebuildAll();
  if (bootWasActive) {
    startColdBoot();
  }
}

int PSPXMBMenu::categoryIndexById(std::string_view id) const {
  for (int i = 0; i < static_cast<int>(m_categories.size()); ++i) {
    if (m_categories[i].id == id)
      return i;
  }
  return -1;
}

void PSPXMBMenu::setCategoryLabel(int categoryIndex, std::string const &label) {
  if (categoryIndex < 0 ||
      categoryIndex >= static_cast<int>(m_categories.size()))
    return;
  m_categories[categoryIndex].label = label;
  if (m_loader && categoryIndex < static_cast<int>(m_categoryVisuals.size())) {
    applyShadowedLabelMetrics(m_categoryVisuals[categoryIndex].label, label,
                              m_loader->layout().categoryLabelHeight, 130.0f);
  }
}

int PSPXMBMenu::gameItemIndexById(std::string_view id) const {
  for (int i = 0; i < static_cast<int>(m_gameItems.size()); ++i) {
    if (m_gameItems[i].id == id)
      return i;
  }
  return 0;
}

int PSPXMBMenu::searchOnlineItemIndexById(std::string_view id) const {
  for (int i = 0; i < static_cast<int>(m_searchOnlineItems.size()); ++i) {
    if (m_searchOnlineItems[i].id == id)
      return i;
  }
  return m_searchOnlineItems.size() > 1 ? 1 : 0;
}

void PSPXMBMenu::openGameSubmenu(GameSubmenu submenu) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || submenu == GameSubmenu::None ||
      submenu == GameSubmenu::OnlineLevels)
    return;
  if (m_gameSubmenu == submenu)
    return;

  std::vector<ItemDef> const &items =
      (submenu == GameSubmenu::OfficialLevels) ? m_officialLevelItems
                                               : m_searchOnlineItems;
  if (items.size() <= 1)
    return;

  if (m_activeCategory != gameIndex) {
    setActiveCategory(gameIndex, false);
    if (m_activeCategory != gameIndex)
      return;
  }

  if (m_gameSubmenu != GameSubmenu::None) {
    closeGameSubmenu(false);
  }

  m_gameSubmenu = submenu;
  m_categories[gameIndex].items = items;
  setCategoryLabel(gameIndex, submenu == GameSubmenu::OfficialLevels
                                  ? "Official Levels"
                                  : "Search Online");

  int const lastIndex = (submenu == GameSubmenu::OfficialLevels)
                            ? m_officialLevelLastIndex
                            : m_searchOnlineLastIndex;
  int const itemCount = static_cast<int>(items.size());
  int index = std::clamp(lastIndex, 0, itemCount - 1);
  if (itemCount > 1 && index == 0)
    index = 1;

  m_itemIndexByCategory[gameIndex] = index;
  m_activeItem = index;
  m_hasTouched = false;
  rebuildItemVisuals();
}

void PSPXMBMenu::closeGameSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu == GameSubmenu::None)
    return;

  cancelOnlineRequest();
  int const gameIndex = categoryIndexById("game");
  GameSubmenu const closing = m_gameSubmenu;
  m_gameSubmenu = GameSubmenu::None;
  m_onlineTabId.clear();
  m_onlineTabLabel.clear();
  m_onlineTabReturnId.clear();
  m_onlineLevels.clear();
  m_onlineError.clear();
  m_lastLoadedSearchKey.clear();
  if (gameIndex < 0)
    return;

  if (m_activeCategory == gameIndex && m_activeItem > 0) {
    if (closing == GameSubmenu::OfficialLevels) {
      m_officialLevelLastIndex = m_activeItem;
    } else if (closing == GameSubmenu::SearchOnline) {
      m_searchOnlineLastIndex = m_activeItem;
    }
  }

  int const returnIndex = gameItemIndexById(
      closing == GameSubmenu::OfficialLevels ? "official-levels"
                                             : "search-online");

  m_categories[gameIndex].items = m_gameItems;
  m_itemIndexByCategory[gameIndex] = returnIndex;
  setCategoryLabel(gameIndex, "Game");

  if (refreshVisuals && m_activeCategory == gameIndex) {
    m_activeItem = returnIndex;
    m_hasTouched = false;
    rebuildItemVisuals();
  }
}

void PSPXMBMenu::openSearchOnlineMenu() {
  openGameSubmenu(GameSubmenu::SearchOnline);
}

void PSPXMBMenu::openSearchOption(std::string_view optionId) {
  if (optionId == "levels") {
    changeToScene(LevelSearchLayer::scene(0));
    return;
  }
  if (optionId == "lists") {
    changeToScene(LevelSearchLayer::scene(1));
    return;
  }

  if (optionId == "downloads") {
    openOnlineLevelsTab("downloads", "Downloads", SearchType::Downloaded);
  } else if (optionId == "likes") {
    openOnlineLevelsTab("likes", "Likes", SearchType::MostLiked);
  } else if (optionId == "trending") {
    openOnlineLevelsTab("trending", "Trending", SearchType::Trending);
  } else if (optionId == "recent") {
    openOnlineLevelsTab("recent", "Recent", SearchType::Recent);
  } else if (optionId == "magic") {
    openOnlineLevelsTab("magic", "Magic", SearchType::Magic);
  } else if (optionId == "awarded") {
    openOnlineLevelsTab("awarded", "Awarded", SearchType::Awarded);
  } else if (optionId == "followed") {
    openOnlineLevelsTab("followed", "Followed", SearchType::Followed);
  } else if (optionId == "friends") {
    openOnlineLevelsTab("friends", "Friends", SearchType::Friends);
  } else {
    changeToScene(LevelSearchLayer::scene(0));
  }
}

std::string PSPXMBMenu::onlineCacheKey(int page) const {
  return std::to_string(static_cast<int>(m_onlineSearchType)) + ":" +
         std::to_string(page);
}

bool PSPXMBMenu::canGoPrevPage() const { return m_onlinePage > 0; }

bool PSPXMBMenu::canGoNextPage() const {
  if (m_onlineLoading)
    return false;
  if (m_onlineHasPageInfo && m_onlineTotalLevels >= 0 && m_onlinePageSize > 0) {
    return ((m_onlinePage + 1) * m_onlinePageSize) < m_onlineTotalLevels;
  }
  return m_onlineHasMore;
}

std::string PSPXMBMenu::formatOnlineCategoryLabel() const {
  std::string label = m_onlineTabLabel.empty() ? "Online" : m_onlineTabLabel;
  int const pageNum = m_onlinePage + 1;
  if (m_onlineHasPageInfo && m_onlineTotalLevels > 0 && m_onlinePageSize > 0) {
    int const totalPages =
        (m_onlineTotalLevels + m_onlinePageSize - 1) / m_onlinePageSize;
    label += " " + std::to_string(pageNum) + "/" + std::to_string(totalPages);
  } else {
    label += " P" + std::to_string(pageNum);
  }
  return label;
}

void PSPXMBMenu::cancelOnlineRequest() {
  m_onlineLoading = false;
  m_onlineLoadElapsed = 0.0f;
  m_pendingSearchKey.clear();
  if (auto *glm = GameLevelManager::sharedState()) {
    if (glm->m_levelManagerDelegate ==
        static_cast<LevelManagerDelegate *>(this)) {
      glm->m_levelManagerDelegate = nullptr;
    }
  }
}

void PSPXMBMenu::openOnlineLevelsTab(std::string_view tabId,
                                     std::string_view tabLabel,
                                     SearchType searchType) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0)
    return;

  if (m_activeCategory != gameIndex) {
    setActiveCategory(gameIndex, false);
    if (m_activeCategory != gameIndex)
      return;
  }

  if (m_gameSubmenu == GameSubmenu::SearchOnline && m_activeItem > 0) {
    m_searchOnlineLastIndex = m_activeItem;
  }

  m_gameSubmenu = GameSubmenu::OnlineLevels;
  m_onlineTabId = std::string(tabId);
  m_onlineTabLabel = std::string(tabLabel);
  m_onlineTabReturnId = "search-" + m_onlineTabId;
  m_onlineSearchType = searchType;
  m_onlinePage = 0;
  m_onlineTotalLevels = -1;
  m_onlinePageSize = kOnlinePageSize;
  m_onlineHasPageInfo = false;
  m_onlineHasMore = false;
  m_onlineError.clear();
  m_onlineLevels.clear();
  m_lastLoadedSearchKey.clear();

  fetchOnlineLevelsPage(0, false);
}

void PSPXMBMenu::closeOnlineLevelsSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;

  cancelOnlineRequest();
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0) {
    m_gameSubmenu = GameSubmenu::None;
    return;
  }

  std::string const returnId = m_onlineTabReturnId;
  int const returnIndex =
      returnId.empty() ? m_searchOnlineLastIndex
                       : searchOnlineItemIndexById(returnId);

  m_gameSubmenu = GameSubmenu::SearchOnline;
  m_onlineTabId.clear();
  m_onlineTabLabel.clear();
  m_onlineTabReturnId.clear();
  m_onlineLevels.clear();
  m_onlineError.clear();
  m_lastLoadedSearchKey.clear();
  m_searchOnlineLastIndex = returnIndex;

  m_categories[gameIndex].items = m_searchOnlineItems;
  m_itemIndexByCategory[gameIndex] = returnIndex;
  setCategoryLabel(gameIndex, "Search Online");

  if (refreshVisuals && m_activeCategory == gameIndex) {
    m_activeItem = returnIndex;
    m_hasTouched = false;
    rebuildItemVisuals();
  }
}

void PSPXMBMenu::fetchOnlineLevelsPage(int page, bool forceRefresh) {
  if (m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;
  if (page < 0)
    page = 0;

  cancelOnlineRequest();
  m_onlinePage = page;
  m_onlineError.clear();
  m_lastLoadedSearchKey.clear();
  m_onlineLevels.clear();
  m_onlineHasPageInfo = false;
  m_onlineTotalLevels = -1;
  m_onlinePageSize = kOnlinePageSize;
  m_onlineHasMore = false;

  std::string const cacheKey = onlineCacheKey(page);
  if (!forceRefresh) {
    auto it = m_onlinePageCache.find(cacheKey);
    if (it != m_onlinePageCache.end()) {
      auto const age = std::chrono::steady_clock::now() - it->second.fetchedAt;
      if (age <= kOnlineCacheTTL) {
        m_onlineLevels = it->second.levels;
        m_onlineTotalLevels = it->second.totalLevels;
        m_onlinePageSize =
            it->second.pageSize > 0 ? it->second.pageSize : kOnlinePageSize;
        m_onlineHasPageInfo = it->second.hasPageInfo;
        m_onlineHasMore = it->second.hasMore;
        rebuildOnlineLevelItems(false);
        return;
      }
      m_onlinePageCache.erase(it);
    }
  }

  auto *glm = GameLevelManager::sharedState();
  auto *searchObj = GJSearchObject::create(m_onlineSearchType);
  if (!glm || !searchObj) {
    m_onlineError = "Online search service is unavailable.";
    rebuildOnlineLevelItems(false);
    return;
  }

  searchObj->m_page = page;
  char const *rawKey = searchObj->getKey();
  m_pendingSearchKey = rawKey ? std::string(rawKey) : std::string{};
  m_onlineLoading = true;
  m_onlineLoadElapsed = 0.0f;

  rebuildOnlineLevelItems(false);

  glm->m_levelManagerDelegate = static_cast<LevelManagerDelegate *>(this);
  glm->getOnlineLevels(searchObj);
}

std::vector<PSPXMBMenu::ItemDef> PSPXMBMenu::buildOnlineLevelItems() const {
  std::vector<ItemDef> items;
  items.reserve(kOnlinePageSize + 3);

  std::string pageSuffix;
  if (m_onlineHasPageInfo && m_onlineTotalLevels > 0 && m_onlinePageSize > 0) {
    int const totalPages =
        (m_onlineTotalLevels + m_onlinePageSize - 1) / m_onlinePageSize;
    pageSuffix = " of " + std::to_string(totalPages);
  }

  if (m_onlineLoading) {
    std::string const label =
        "Loading Page " + std::to_string(m_onlinePage + 1) + "...";
    std::string const status =
        "Fetching " + m_onlineTabLabel + " levels from server...";
    items.push_back({"online-loading", label, status, "",
                     Action::RetryOnlinePage, status});
  } else if (!m_onlineError.empty()) {
    items.push_back({"online-retry", "Retry Loading", m_onlineError, "",
                     Action::RetryOnlinePage, "Press Enter to retry"});
  } else if (m_onlineLevels.empty()) {
    std::string const subtitle =
        "No levels returned on page " + std::to_string(m_onlinePage + 1);
    items.push_back({"online-empty", "No Levels Found", subtitle, "",
                     Action::RetryOnlinePage, "Press Enter to reload"});
  } else {
    auto *glm = GameLevelManager::sharedState();
    int const count = std::min(static_cast<int>(m_onlineLevels.size()),
                               kOnlinePageSize);
    for (int i = 0; i < count; ++i) {
      GJGameLevel *level = m_onlineLevels[i].data();
      if (!level)
        continue;

      int const rank = m_onlinePage * kOnlinePageSize + i + 1;
      int const levelId = static_cast<int>(level->m_levelID);
      std::string name = level->m_levelName;
      if (name.empty()) {
        name = "Unnamed Level";
      }

      int const downloads = level->m_downloads;
      int const likes = level->m_likes;
      char const *lengthStr = levelLengthLabel(level->m_levelLength);
      int const percent = resolveLevelPercent(level, levelId, glm);

      std::string const compactStatus =
          "DL " + formatCompactCount(downloads) + " | Likes " +
          formatCompactCount(likes) + " | " + lengthStr + " | " +
          std::to_string(percent) + "%";
      std::string const fullStatus =
          "DL " + formatExactCount(downloads) + " | Likes " +
          formatExactCount(likes) + " | " + lengthStr + " | " +
          std::to_string(percent) + "%";

      items.push_back({"online-level-" + std::to_string(levelId > 0 ? levelId : rank),
                       std::to_string(rank) + ". " + name, fullStatus,
                       std::to_string(i), Action::OpenOnlineLevel,
                       compactStatus});
    }
  }

  // Pagination controls followed by Back at the bottom.
  bool const hasNext = canGoNextPage();
  std::string nextSubtitle;
  std::string nextStatus;
  if (m_onlineLoading) {
    nextSubtitle = "Wait for current page to finish loading";
    nextStatus = "Loading...";
  } else if (hasNext) {
    nextSubtitle =
        "Go to page " + std::to_string(m_onlinePage + 2) + pageSuffix;
    nextStatus = "Page " + std::to_string(m_onlinePage + 2) + pageSuffix;
  } else {
    nextSubtitle = "No more pages in " + m_onlineTabLabel;
    nextStatus = "Last page";
  }
  items.push_back({"online-next-page", "Next Page", nextSubtitle, "",
                   Action::OnlineNextPage, nextStatus});

  bool const hasPrev = canGoPrevPage();
  std::string const prevSubtitle =
      hasPrev ? ("Go to page " + std::to_string(m_onlinePage) + pageSuffix)
              : "Already on page 1";
  std::string const prevStatus =
      hasPrev ? ("Page " + std::to_string(m_onlinePage) + pageSuffix)
              : "Page 1";
  items.push_back({"online-prev-page", "Back Page", prevSubtitle, "",
                   Action::OnlinePrevPage, prevStatus});

  items.push_back({"back-to-search-online", "Back", "Return to Search Online",
                   "", Action::BackToSearchOnline,
                   "Return to Search Online"});

  return items;
}

void PSPXMBMenu::rebuildOnlineLevelItems(bool preserveSelection) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;

  std::vector<ItemDef> items = buildOnlineLevelItems();
  int const itemCount = static_cast<int>(items.size());
  int nextIndex = preserveSelection ? m_activeItem : 0;
  nextIndex = std::clamp(nextIndex, 0, std::max(0, itemCount - 1));

  m_categories[gameIndex].items = std::move(items);
  setCategoryLabel(gameIndex, formatOnlineCategoryLabel());
  m_itemIndexByCategory[gameIndex] = nextIndex;
  m_activeItem = nextIndex;
  m_hasTouched = false;
  rebuildItemVisuals();
}

void PSPXMBMenu::loadLevelsFinished(cocos2d::CCArray *levels, char const *key) {
  handleOnlineLevelsLoaded(levels, key);
}

void PSPXMBMenu::loadLevelsFinished(cocos2d::CCArray *levels, char const *key,
                                    int) {
  handleOnlineLevelsLoaded(levels, key);
}

void PSPXMBMenu::loadLevelsFailed(char const *key) {
  handleOnlineLevelsFailed(key);
}

void PSPXMBMenu::loadLevelsFailed(char const *key, int) {
  handleOnlineLevelsFailed(key);
}

void PSPXMBMenu::setupPageInfo(std::string info, char const *key) {
  handleOnlinePageInfo(info, key);
}

void PSPXMBMenu::handleOnlineLevelsLoaded(cocos2d::CCArray *levels,
                                          char const *key) {
  if (m_exiting || m_gameSubmenu != GameSubmenu::OnlineLevels ||
      !m_onlineLoading)
    return;
  if (!m_pendingSearchKey.empty() && (!key || m_pendingSearchKey != key))
    return;

  m_lastLoadedSearchKey = m_pendingSearchKey;
  m_onlineLoading = false;
  m_onlineLoadElapsed = 0.0f;
  m_pendingSearchKey.clear();
  m_onlineError.clear();

  if (auto *glm = GameLevelManager::sharedState()) {
    if (glm->m_levelManagerDelegate ==
        static_cast<LevelManagerDelegate *>(this)) {
      glm->m_levelManagerDelegate = nullptr;
    }
  }

  m_onlineLevels.clear();
  if (levels) {
    m_onlineLevels.reserve(kOnlinePageSize);
    for (auto obj : CCArrayExt(levels)) {
      if (auto *lvl = typeinfo_cast<GJGameLevel *>(obj)) {
        m_onlineLevels.emplace_back(lvl);
        if (static_cast<int>(m_onlineLevels.size()) >= kOnlinePageSize) {
          break;
        }
      }
    }
  }

  if (m_onlineHasPageInfo && m_onlineTotalLevels >= 0 && m_onlinePageSize > 0) {
    m_onlineHasMore =
        ((m_onlinePage + 1) * m_onlinePageSize) < m_onlineTotalLevels;
  } else {
    m_onlineHasMore =
        static_cast<int>(m_onlineLevels.size()) >= kOnlinePageSize;
  }

  OnlinePageCacheEntry entry;
  entry.levels = m_onlineLevels;
  entry.totalLevels = m_onlineTotalLevels;
  entry.pageSize = m_onlinePageSize;
  entry.hasPageInfo = m_onlineHasPageInfo;
  entry.hasMore = m_onlineHasMore;
  entry.fetchedAt = std::chrono::steady_clock::now();
  m_onlinePageCache[onlineCacheKey(m_onlinePage)] = std::move(entry);

  rebuildOnlineLevelItems(false);
}

void PSPXMBMenu::handleOnlineLevelsFailed(char const *key) {
  if (m_exiting || m_gameSubmenu != GameSubmenu::OnlineLevels ||
      !m_onlineLoading)
    return;
  if (!m_pendingSearchKey.empty() && key && m_pendingSearchKey != key)
    return;

  m_onlineLoading = false;
  m_onlineLoadElapsed = 0.0f;
  m_pendingSearchKey.clear();
  m_onlineLevels.clear();
  m_onlineError = "Failed to load levels. Press Enter to retry.";

  if (auto *glm = GameLevelManager::sharedState()) {
    if (glm->m_levelManagerDelegate ==
        static_cast<LevelManagerDelegate *>(this)) {
      glm->m_levelManagerDelegate = nullptr;
    }
  }

  rebuildOnlineLevelItems(false);
}

void PSPXMBMenu::handleOnlinePageInfo(std::string const &info,
                                      char const *key) {
  if (m_exiting || m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;
  bool const matchesPending =
      !m_pendingSearchKey.empty() && key && m_pendingSearchKey == key;
  bool const matchesLast =
      !m_lastLoadedSearchKey.empty() && key && m_lastLoadedSearchKey == key;
  bool const allowUnkeyed =
      m_pendingSearchKey.empty() && m_lastLoadedSearchKey.empty();
  if (!matchesPending && !matchesLast && !allowUnkeyed)
    return;

  int total = 0;
  int offset = 0;
  int amount = kOnlinePageSize;
  if (!parsePageInfoString(info, total, offset, amount))
    return;

  m_onlineTotalLevels = total;
  m_onlinePageSize = amount;
  m_onlineHasPageInfo = true;
  m_onlineHasMore = (offset + amount) < total;

  auto cacheIt = m_onlinePageCache.find(onlineCacheKey(m_onlinePage));
  if (cacheIt != m_onlinePageCache.end()) {
    cacheIt->second.totalLevels = total;
    cacheIt->second.pageSize = amount;
    cacheIt->second.hasPageInfo = true;
    cacheIt->second.hasMore = m_onlineHasMore;
  }

  if (!m_onlineLoading) {
    rebuildOnlineLevelItems(true);
  }
}

void PSPXMBMenu::cancelLevelDownload() {
  m_pendingLevelDownload = false;
  m_onlineDownloadElapsed = 0.0f;
  if (auto *glm = GameLevelManager::sharedState()) {
    if (glm->m_levelDownloadDelegate ==
        static_cast<LevelDownloadDelegate *>(this)) {
      glm->m_levelDownloadDelegate = nullptr;
    }
  }
}

void PSPXMBMenu::levelDownloadFinished(GJGameLevel *level) {
  if (!m_gameBootActive || !m_pendingLevelDownload)
    return;
  if (level && m_pendingLevelId > 0 &&
      static_cast<int>(level->m_levelID) != m_pendingLevelId) {
    return;
  }

  cancelLevelDownload();

  GJGameLevel *playable = level;
  if (!hasLevelData(playable) && m_pendingLevelId > 0) {
    if (auto *glm = GameLevelManager::sharedState()) {
      auto *saved = glm->getSavedLevel(m_pendingLevelId);
      if (hasLevelData(saved)) {
        playable = saved;
      }
    }
  }

  if (!hasLevelData(playable)) {
    failGameBoot("Could not load that level's data. Please try again.");
    return;
  }

  m_pendingLevel = playable;
  if (m_gameBootTimerDone) {
    launchPendingPlayLayer();
  }
}

void PSPXMBMenu::levelDownloadFailed(int levelId) {
  if (!m_gameBootActive || !m_pendingLevelDownload)
    return;
  if (m_pendingLevelId > 0 && levelId > 0 && levelId != m_pendingLevelId)
    return;

  failGameBoot("Could not download that level right now. Please try again.");
}

void PSPXMBMenu::openOnlineLevel(int index) {
  if (m_exiting || m_gameBootActive)
    return;
  if (index < 0 || index >= static_cast<int>(m_onlineLevels.size()))
    return;

  GJGameLevel *level = m_onlineLevels[index].data();
  if (!level)
    return;

  int const levelId = static_cast<int>(level->m_levelID);
  GJGameLevel *playable = nullptr;
  if (hasLevelData(level)) {
    playable = level;
  } else if (levelId > 0) {
    if (auto *glm = GameLevelManager::sharedState()) {
      if (auto *saved = glm->getSavedLevel(levelId); hasLevelData(saved)) {
        playable = saved;
      }
    }
  }

  if (playable) {
    startGameBoot(playable, levelId, false);
    return;
  }

  if (levelId <= 0) {
    if (auto *alert = FLAlertLayer::create(
            "Level Unavailable",
            "That online level could not be started right now.", "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  startGameBoot(level, levelId, true);
}

void PSPXMBMenu::startOfficialLevel(int levelId) {
  if (m_exiting || m_gameBootActive || levelId <= 0)
    return;

  auto *glm = GameLevelManager::sharedState();
  auto *level = glm ? glm->getMainLevel(levelId, false) : nullptr;
  if (!level) {
    if (auto *alert = FLAlertLayer::create(
            "Level Unavailable",
            "That official level could not be started right now.", "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  startGameBoot(level, levelId, false);
}

void PSPXMBMenu::startGameBoot(GJGameLevel *level, int levelId,
                               bool needsDownload) {
  if (m_exiting || m_gameBootActive || !level)
    return;

  m_pendingLevelId = levelId;
  m_pendingLevel = level;
  m_pendingLevelDownload = needsDownload;
  m_gameBootActive = true;
  m_gameBootTimerDone = false;
  m_onlineDownloadElapsed = 0.0f;
  finishExiting();

  if (needsDownload) {
    auto *glm = GameLevelManager::sharedState();
    if (!glm) {
      failGameBoot("Online download service is unavailable.");
      return;
    }
    glm->m_levelDownloadDelegate = static_cast<LevelDownloadDelegate *>(this);
    if (!invokeDownloadLevel(glm, levelId)) {
      failGameBoot("Online level downloads are unavailable in this build.");
      return;
    }
    if (!m_gameBootActive) {
      return;
    }
  }

  if (auto *engine = FMODAudioEngine::sharedEngine()) {
    engine->stopAllMusic(true);
  }
  playSfx("launch");

  m_gameBootNode = XMBGameBootNode::create();
  if (!m_gameBootNode) {
    m_gameBootTimerDone = true;
    if (!m_pendingLevelDownload) {
      launchPendingPlayLayer();
    }
    return;
  }
  this->addChild(m_gameBootNode, 500);
  this->scheduleOnce(schedule_selector(PSPXMBMenu::finishGameBoot),
                     XMBGameBootNode::kDuration);
}

void PSPXMBMenu::failGameBoot(char const *message) {
  cancelLevelDownload();
  this->unschedule(schedule_selector(PSPXMBMenu::finishGameBoot));

  m_gameBootActive = false;
  m_gameBootTimerDone = false;
  m_pendingLevel = nullptr;
  m_pendingLevelId = 0;

  if (m_gameBootNode) {
    m_gameBootNode->removeFromParentAndCleanup(true);
    m_gameBootNode = nullptr;
  }

  m_exiting = false;
  m_hasTouched = false;

  if (auto *alert = FLAlertLayer::create("Level Unavailable", message, "OK")) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::launchPendingPlayLayer() {
  if (!m_gameBootActive)
    return;

  cancelLevelDownload();
  this->unschedule(schedule_selector(PSPXMBMenu::finishGameBoot));

  geode::Ref<GJGameLevel> level = m_pendingLevel;
  int const levelId = m_pendingLevelId;
  if (!level && levelId > 0) {
    if (auto *glm = GameLevelManager::sharedState()) {
      level = glm->getMainLevel(levelId, false);
    }
  }

  auto *scene = level ? PlayLayer::scene(level.data(), false) : nullptr;
  if (!scene) {
    failGameBoot("That level could not be started right now.");
    return;
  }

  m_gameBootActive = false;
  m_gameBootTimerDone = false;
  m_pendingLevel = nullptr;
  m_pendingLevelId = 0;
  m_gameBootNode = nullptr;

  auto *transition = cocos2d::CCTransitionFade::create(0.25f, scene);
  if (transition) {
    cocos2d::CCDirector::sharedDirector()->replaceScene(transition);
  } else {
    cocos2d::CCDirector::sharedDirector()->replaceScene(scene);
  }
}

void PSPXMBMenu::finishGameBoot(float) {
  if (!m_gameBootActive)
    return;
  m_gameBootTimerDone = true;
  if (m_pendingLevelDownload)
    return;
  launchPendingPlayLayer();
}

void PSPXMBMenu::setActiveCategory(int index, bool playSound) {
  int const count = static_cast<int>(m_categories.size());
  if (count == 0 || index < 0 || index >= count)
    return;
  if (index == m_activeCategory)
    return;

  if (m_gameSubmenu != GameSubmenu::None &&
      index != categoryIndexById("game")) {
    closeGameSubmenu(false);
  }

  int const previous = m_activeCategory;
  m_activeCategory = index;
  m_activeItem = m_itemIndexByCategory[index];
  int const itemCount = static_cast<int>(m_categories[index].items.size());
  m_activeItem = std::clamp(m_activeItem, 0, std::max(0, itemCount - 1));
  m_hasTouched = false;

  rebuildItemVisuals();
  if (playSound)
    playSfx(index > previous ? "move_down" : "move_up");
}

void PSPXMBMenu::moveCategory(int delta) {
  int const count = static_cast<int>(m_categories.size());
  if (count <= 1 || delta == 0)
    return;

  int next = (m_activeCategory + delta) % count;
  if (next < 0)
    next += count;
  if (next == m_activeCategory)
    return;
  setActiveCategory(next, false);
  playSfx(delta > 0 ? "move_down" : "move_up");
}

void PSPXMBMenu::moveItem(int delta) {
  if (m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;
  int const count =
      static_cast<int>(m_categories[m_activeCategory].items.size());
  if (count <= 1 || delta == 0)
    return;

  int const next = std::clamp(m_activeItem + delta, 0, count - 1);
  if (next == m_activeItem)
    return;

  m_activeItem = next;
  m_itemIndexByCategory[m_activeCategory] = next;
  updateItemTargets(false);
  playSfx(delta > 0 ? "move_down" : "move_up");
}

void PSPXMBMenu::activateCurrentItem() {
  if (m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;
  if (m_activeItem < 0 ||
      m_activeItem >=
          static_cast<int>(m_categories[m_activeCategory].items.size()))
    return;

  ItemDef const item = m_categories[m_activeCategory].items[m_activeItem];

  if (item.action == Action::SetTheme) {
    playSfx("option");
    applyThemeSelection(item.argument);
    return;
  }

  if (item.action == Action::ReplayStartup) {
    startColdBoot();
    return;
  }

  if (item.action == Action::ExitMenu) {
    playSfx("cancel");
    exitToMainMenu();
    return;
  }

  if (item.action == Action::LaunchOfficialLevel) {
    int const levelId =
        item.argument.empty() ? 0 : std::atoi(item.argument.c_str());
    startOfficialLevel(levelId);
    return;
  }

  if (item.action == Action::OpenOnlineLevel) {
    openOnlineLevel(
        item.argument.empty() ? -1 : std::atoi(item.argument.c_str()));
    return;
  }

  if (item.action == Action::BackToGame) {
    playSfx("cancel");
    closeGameSubmenu(true);
    return;
  }

  if (item.action == Action::BackToSearchOnline) {
    playSfx("cancel");
    closeOnlineLevelsSubmenu(true);
    return;
  }

  if (item.action == Action::OnlineNextPage) {
    if (canGoNextPage()) {
      playSfx("confirm");
      fetchOnlineLevelsPage(m_onlinePage + 1, false);
    } else {
      playSfx("cancel");
    }
    return;
  }

  if (item.action == Action::OnlinePrevPage) {
    if (canGoPrevPage()) {
      playSfx("confirm");
      fetchOnlineLevelsPage(m_onlinePage - 1, false);
    } else {
      playSfx("cancel");
    }
    return;
  }

  if (item.action == Action::RetryOnlinePage) {
    if (!m_onlineLoading) {
      playSfx("confirm");
      fetchOnlineLevelsPage(m_onlinePage, true);
    }
    return;
  }

  playSfx("confirm");

  switch (item.action) {
  case Action::OfficialLevels:
    openGameSubmenu(GameSubmenu::OfficialLevels);
    break;
  case Action::SearchOnline:
    openSearchOnlineMenu();
    break;
  case Action::OpenSearchOption:
    openSearchOption(item.argument);
    break;

  case Action::CreatorHub:
    changeToScene(CreatorLayer::scene());
    break;
  case Action::IconGarage:
    changeToScene(GJGarageLayer::scene());
    break;
  case Action::OpenProfile:
    openProfile();
    break;
  case Action::PlayerInfo:
    showPlayerInfo();
    break;
  case Action::GameOptions:
    openOptions();
    break;
  case Action::ReloadAssets:
    reloadLocalAssets();
    break;
  case Action::About:
    showAbout();
    break;
  case Action::ReplayStartup:
  case Action::SetTheme:
  case Action::ExitMenu:
  case Action::LaunchOfficialLevel:
  case Action::OpenOnlineLevel:
  case Action::BackToGame:
  case Action::OnlineNextPage:
  case Action::OnlinePrevPage:
  case Action::BackToSearchOnline:
  case Action::RetryOnlinePage:
    break;
  }
}

void PSPXMBMenu::finishExiting() {
  cancelOnlineRequest();
  m_exiting = true;
  m_hasTouched = false;
}

void PSPXMBMenu::changeToScene(cocos2d::CCScene *nextScene) {
  if (!nextScene) {
    if (auto *alert = FLAlertLayer::create(
            "Unavailable", "That Geometry Dash scene could not be created.",
            "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }
  cancelLevelDownload();
  finishExiting();
  auto *transition = cocos2d::CCTransitionFade::create(0.25f, nextScene);
  if (transition) {
    cocos2d::CCDirector::sharedDirector()->replaceScene(transition);
  } else {
    cocos2d::CCDirector::sharedDirector()->replaceScene(nextScene);
  }
}

void PSPXMBMenu::exitToMainMenu() {
  if (m_exiting)
    return;
  cancelLevelDownload();
  finishExiting();
  pspxmb::suppressNextMainMenuRedirect();

  auto *scene = MenuLayer::scene(false);
  if (scene) {
    changeToScene(scene);
  } else {
    cocos2d::CCDirector::sharedDirector()->popScene();
  }
}

void PSPXMBMenu::handleBack() {
  if (m_exiting || m_modalInputSuspended)
    return;
  if (m_gameSubmenu == GameSubmenu::OnlineLevels) {
    playSfx("cancel");
    closeOnlineLevelsSubmenu(true);
    return;
  }
  if (m_gameSubmenu != GameSubmenu::None) {
    playSfx("cancel");
    closeGameSubmenu(true);
    return;
  }
  playSfx("cancel");
  exitToMainMenu();
}

void PSPXMBMenu::openProfile() {
  auto *account = GJAccountManager::sharedState();
  int const accountID = account ? account->m_accountID : 0;
  if (accountID <= 0) {
    showNotLoggedInAlert();
    return;
  }

  auto *page = ProfilePage::create(accountID, true);
  if (!page) {
    if (auto *alert = FLAlertLayer::create(
            "Profile Unavailable",
            "Your profile page could not be opened right now.", "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  beginModal(page);
  page->show();
}

void PSPXMBMenu::showNotLoggedInAlert() {
  auto *alert =
      FLAlertLayer::create("Not Logged In",
                           "Log in to your Geometry Dash account from the main "
                           "menu to open <cl>My Profile</c>.",
                           "OK");
  if (alert) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::showPlayerInfo() {
  std::string name = "Player";
  int playerID = 0;
  if (auto *gameManager = GameManager::sharedState()) {
    if (!gameManager->m_playerName.empty())
      name = gameManager->m_playerName;
    playerID = static_cast<int>(gameManager->m_playerUserID);
  }

  auto *account = GJAccountManager::sharedState();
  int const accountID = account ? account->m_accountID : 0;
  std::string accountLine = accountID > 0
                                ? "Account ID: " + std::to_string(accountID)
                                : std::string("Account: not logged in");

  std::string body = "Player: " + name + "\n";
  body += "Player ID: " + std::to_string(playerID) + "\n";
  body += accountLine + "\n\n";
  body += "Profile and account data are read from Geometry Dash's GameManager "
          "and GJAccountManager.";

  auto *alert = FLAlertLayer::create("Player Info", body, "OK");
  if (alert) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::showAbout() {
  std::string version = Mod::get()->getVersion().toVString();
  std::string body = "PSP XMB Menu " + version + "\n\n";
  body +=
      "A native Geometry Dash recreation of the Sony PSP XrossMediaBar.\n\n";
  body += "Local assets directory:\n";
  body += m_loader->root().string() + "\n\n";
  body += "Current theme: " + selectedThemeLabel();

  auto *alert = FLAlertLayer::create("About PSP XMB Menu", body, "OK");
  if (alert) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::openOptions() {
  auto *layer = OptionsLayer::create();
  if (!layer) {
    if (auto *alert = FLAlertLayer::create(
            "Unavailable",
            "The Geometry Dash options menu could not be opened.", "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  beginModal(layer);
  layer->showLayer(false);
  if (!layer->getParent()) {
    if (auto *scene =
            cocos2d::CCDirector::sharedDirector()->getRunningScene()) {
      scene->addChild(layer, 100);
    }
  }
  layer->setZOrder(100);
}

void PSPXMBMenu::beginModal(cocos2d::CCNode *modal) {
  if (!modal)
    return;
  modal->setTag(kModalTag);
  m_modalTag = kModalTag;
  m_modalInputSuspended = true;
  m_hasTouched = false;
  this->setTouchEnabled(false);
  this->setKeyboardEnabled(false);
  this->setKeypadEnabled(false);
}

bool PSPXMBMenu::isModalOpen() const { return m_modalInputSuspended; }

void PSPXMBMenu::updateModalState() {
  if (!m_modalInputSuspended)
    return;

  auto *scene = cocos2d::CCDirector::sharedDirector()->getRunningScene();
  cocos2d::CCNode *modal = nullptr;
  if (scene && m_modalTag != 0) {
    modal = scene->getChildByTag(m_modalTag);
  }

  bool const stillOpen = modal != nullptr && modal->isVisible();
  if (stillOpen)
    return;

  m_modalTag = 0;
  m_modalInputSuspended = false;
  if (!m_exiting) {
    this->setTouchEnabled(true);
    this->setKeyboardEnabled(true);
    this->setKeypadEnabled(true);
  }
}

void PSPXMBMenu::playSfx(std::string_view name) {
  if (!m_loader)
    return;
  if (!Mod::get()->getSettingValue<bool>("play-sfx"))
    return;

  std::string const path = m_loader->sfxPath(name);
  if (path.empty())
    return;

  if (auto *engine = FMODAudioEngine::sharedEngine()) {
    engine->playEffect(path);
  }
}

void PSPXMBMenu::keyDown(cocos2d::enumKeyCodes key, double timestamp) {
  (void)timestamp;
  if (m_exiting || m_modalInputSuspended || sceneTransitionActive())
    return;

  if (m_bootActive && m_bootTime < XMBBootNode::kInputUnlockTime) {
    if (m_bootTime >= 0.35f &&
        (key == cocos2d::KEY_Enter || key == cocos2d::KEY_Space ||
         key == cocos2d::KEY_Escape || key == cocos2d::KEY_Backspace)) {
      skipColdBoot();
    }
    return;
  }

  switch (key) {
  case cocos2d::KEY_Left:
  case cocos2d::KEY_A:
    moveCategory(-1);
    break;
  case cocos2d::KEY_Right:
  case cocos2d::KEY_D:
    moveCategory(1);
    break;
  case cocos2d::KEY_Up:
  case cocos2d::KEY_W:
    moveItem(-1);
    break;
  case cocos2d::KEY_Down:
  case cocos2d::KEY_S:
    moveItem(1);
    break;
  case cocos2d::KEY_Enter:
  case cocos2d::KEY_Space:
    activateCurrentItem();
    break;
  case cocos2d::KEY_Escape:
  case cocos2d::KEY_Backspace:
    handleBack();
    break;
  default:
    break;
  }
}

void PSPXMBMenu::keyBackClicked() {
  if (sceneTransitionActive())
    return;
  if (m_bootActive && m_bootTime < XMBBootNode::kInputUnlockTime) {
    if (m_bootTime >= 0.35f)
      skipColdBoot();
    return;
  }
  handleBack();
}

bool PSPXMBMenu::ccTouchBegan(cocos2d::CCTouch *touch,
                              cocos2d::CCEvent *event) {
  (void)event;
  if (m_exiting || m_modalInputSuspended || sceneTransitionActive() || !touch)
    return false;
  m_touchStart = touch->getLocation();
  m_hasTouched = true;
  return true;
}

void PSPXMBMenu::ccTouchMoved(cocos2d::CCTouch *touch,
                              cocos2d::CCEvent *event) {
  (void)event;
  if (!m_hasTouched || !touch)
    return;

  cocos2d::CCPoint const current = touch->getLocation();
  float const dx = current.x - m_touchStart.x;
  float const dy = current.y - m_touchStart.y;
  float const threshold = std::max(8.0f, 10.0f * m_scale);
  if (dx * dx + dy * dy > threshold * threshold) {
    m_hasTouched = false;
  }
}

void PSPXMBMenu::ccTouchEnded(cocos2d::CCTouch *touch,
                              cocos2d::CCEvent *event) {
  (void)event;
  if (!m_hasTouched || !touch)
    return;
  m_hasTouched = false;

  if (m_bootActive && m_bootTime < XMBBootNode::kInputUnlockTime) {
    if (m_bootTime >= 0.35f)
      skipColdBoot();
    return;
  }

  cocos2d::CCPoint const current = touch->getLocation();
  float const dx = current.x - m_touchStart.x;
  float const dy = current.y - m_touchStart.y;
  float const threshold = std::max(8.0f, 10.0f * m_scale);
  if (dx * dx + dy * dy <= threshold * threshold) {
    handleClickAt(m_touchStart);
  }
}

void PSPXMBMenu::ccTouchCancelled(cocos2d::CCTouch *touch,
                                  cocos2d::CCEvent *event) {
  (void)touch;
  (void)event;
  m_hasTouched = false;
}

void PSPXMBMenu::handleClickAt(cocos2d::CCPoint const &screenPoint) {
  if (m_exiting || m_modalInputSuspended || !m_loader)
    return;
  if (m_activeCategory < 0 ||
      m_activeCategory >= static_cast<int>(m_categories.size()))
    return;

  auto const &layout = m_loader->layout();
  float const nx = (screenPoint.x - m_originX) / std::max(m_scale, 0.0001f);
  float const nyTop =
      kPspHeight - (screenPoint.y - m_originY) / std::max(m_scale, 0.0001f);

  float const rowLeft = layout.focusX - 24.0f;
  float const rowRight = layout.hairlineRightX;
  for (int i = 0; i < static_cast<int>(m_itemVisuals.size()); ++i) {
    ItemVisual const &visual = m_itemVisuals[i];
    if (!visual.slotVisible || visual.alphaCurrent < 0.25f)
      continue;

    float const halfHeight =
        visual.slotActive
            ? 18.0f
            : std::max(layout.itemLabelHeight, layout.upcomingSpacing * 0.85f) *
                  0.5f;
    if (nx < rowLeft || nx > rowRight)
      continue;
    if (std::abs(nyTop - visual.yCurrent) > halfHeight)
      continue;

    if (i == m_activeItem) {
      activateCurrentItem();
    } else {
      int const previous = m_activeItem;
      m_activeItem = i;
      m_itemIndexByCategory[m_activeCategory] = i;
      updateItemTargets(false);
      playSfx(i > previous ? "move_down" : "move_up");
    }
    return;
  }

  int hitCategory = -1;
  float bestDistance = layout.categorySpacing * 0.46f;
  for (int i = 0; i < static_cast<int>(m_categoryVisuals.size()); ++i) {
    float const iconX =
        layout.focusX +
        (static_cast<float>(i) - m_displayCategory) * layout.categorySpacing;
    float const dx = std::abs(nx - iconX);
    float const dy = std::abs(nyTop - layout.iconBarY);
    if (dx <= bestDistance && dy <= layout.activeIconSize * 0.65f) {
      bestDistance = dx;
      hitCategory = i;
    }
  }

  if (hitCategory >= 0 && hitCategory != m_activeCategory) {
    setActiveCategory(hitCategory, true);
  }
}

void PSPXMBMenu::update(float dt) {
  if (!m_loader)
    return;

  if (m_modalInputSuspended) {
    updateModalState();
  }
  if (m_gameBootActive && m_pendingLevelDownload) {
    m_onlineDownloadElapsed += std::min(std::max(dt, 0.0f), 0.1f);
    if (m_onlineDownloadElapsed >= kOnlineTimeoutSeconds) {
      failGameBoot("Level download timed out. Please try again.");
      return;
    }
  }
  if (m_exiting)
    return;

  m_pulseTime += std::min(std::max(dt, 0.0f), 0.1f);

  m_clockAccumulator += dt;
  if (m_clockAccumulator >= 0.25f) {
    m_clockAccumulator = 0.0f;
    refreshClock(false);
  }

  m_batteryAccumulator += dt;
  if (m_batteryAccumulator >= 5.0f) {
    m_batteryAccumulator = 0.0f;
    refreshBattery(true);
  }

  if (m_onlineLoading) {
    m_onlineLoadElapsed += std::min(std::max(dt, 0.0f), 0.1f);
    if (m_onlineLoadElapsed >= kOnlineTimeoutSeconds) {
      cancelOnlineRequest();
      m_onlineLevels.clear();
      m_onlineError = "Request timed out. Press Enter to retry.";
      rebuildOnlineLevelItems(false);
    }
  }

  if (m_bootActive) {
    updateColdBoot(dt);
  }

  updateCategoryVisuals(dt);
  updateItemVisuals(dt);
}

} // namespace pspxmb