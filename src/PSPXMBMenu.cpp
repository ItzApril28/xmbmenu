#include "PSPXMBMenu.hpp"

#include <Geode/binding/CreatorLayer.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/GJGarageLayer.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/binding/LevelSearchLayer.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/OptionsLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/ProfilePage.hpp>
#include <Geode/binding/SongInfoObject.hpp>

#include <Geode/cocos/include/ccMacros.h>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/platform/CCGL.h>
#if __has_include(<Geode/cocos/support/zip_support/ZipUtils.h>)
#include <Geode/cocos/support/zip_support/ZipUtils.h>
#define PSPXMB_HAS_ZIPUTILS 1
#elif __has_include(<cocos2d/cocos/support/zip_support/ZipUtils.h>)
#include <cocos2d/cocos/support/zip_support/ZipUtils.h>
#define PSPXMB_HAS_ZIPUTILS 1
#else
#define PSPXMB_HAS_ZIPUTILS 0
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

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

// Auto-download song tuning
constexpr float kSongPollIntervalSeconds = 0.15f;
constexpr float kSongInfoFallbackSeconds = 4.0f;
constexpr float kSongStallTimeoutSeconds = 12.0f;
constexpr float kSongNoProgressMaxSeconds = 20.0f;
constexpr float kSongMaxElapsedSeconds = 45.0f;
constexpr float kSongSkipUnlockSeconds = 0.35f;
constexpr std::size_t kMaxPendingSongs = 16;
constexpr std::size_t kMaxConcurrentSongs = 2;

// Persistence keys (saved via Mod::get()->setSavedValue)
constexpr char const *kPersistHasState = "persist-has-state";
constexpr char const *kPersistActiveCategory = "persist-active-category";
constexpr char const *kPersistGameSubmenu = "persist-game-submenu";
constexpr char const *kPersistOfficialLastIndex = "persist-official-last-index";
constexpr char const *kPersistSearchLastIndex = "persist-search-last-index";
constexpr char const *kPersistOnlineTabId = "persist-online-tab-id";
constexpr char const *kPersistOnlineTabLabel = "persist-online-tab-label";
constexpr char const *kPersistOnlineReturnId = "persist-online-return-id";
constexpr char const *kPersistOnlineSearchType = "persist-online-search-type";
constexpr char const *kPersistOnlinePage = "persist-online-page";
constexpr char const *kPersistOnlineItemIndex = "persist-online-item-index";
constexpr char const *kPersistOnlineHasPageInfo =
    "persist-online-has-page-info";
constexpr char const *kPersistOnlineTotalLevels = "persist-online-total-levels";
constexpr char const *kPersistOnlinePageSize = "persist-online-page-size";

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

// Per-instance gesture state kept in this translation unit so PSPXMBMenu.hpp
// remains 100% ABI/header compatible with existing builds.
struct GestureState {
  enum class Axis { None, Horizontal, Vertical };

  bool active = false;
  bool locked = false;
  bool edgeBackCandidate = false;
  bool edgeBackTriggered = false;
  bool skipSongOnTap = false;
  Axis axis = Axis::None;

  cocos2d::CCPoint startPos{};
  cocos2d::CCPoint lastPos{};
  float accumulated = 0.0f;
  int stepsEmitted = 0;

  float velocityX = 0.0f;
  float velocityY = 0.0f;
  std::chrono::steady_clock::time_point lastSampleTime{};
  bool hasSampleTime = false;

  bool inertiaActive = false;
  float inertiaVelocity = 0.0f;
  float inertiaAccumulated = 0.0f;
};

std::unordered_map<PSPXMBMenu const *, GestureState> &gestureStates() {
  static std::unordered_map<PSPXMBMenu const *, GestureState> states;
  return states;
}

GestureState &getGestureState(PSPXMBMenu const *menu) {
  return gestureStates()[menu];
}

void resetGestureTouch(GestureState &g) {
  g.active = false;
  g.locked = false;
  g.edgeBackCandidate = false;
  g.edgeBackTriggered = false;
  g.skipSongOnTap = false;
  g.axis = GestureState::Axis::None;
  g.accumulated = 0.0f;
  g.stepsEmitted = 0;
  g.velocityX = 0.0f;
  g.velocityY = 0.0f;
  g.hasSampleTime = false;
}

void stopGestureInertia(PSPXMBMenu const *menu) {
  auto &states = gestureStates();
  auto it = states.find(menu);
  if (it != states.end()) {
    it->second.inertiaActive = false;
    it->second.inertiaVelocity = 0.0f;
    it->second.inertiaAccumulated = 0.0f;
  }
}

void cancelGesture(PSPXMBMenu const *menu, bool stopInertia = true) {
  auto &states = gestureStates();
  auto it = states.find(menu);
  if (it != states.end()) {
    resetGestureTouch(it->second);
    if (stopInertia) {
      it->second.inertiaActive = false;
      it->second.inertiaVelocity = 0.0f;
      it->second.inertiaAccumulated = 0.0f;
    }
  }
}

void eraseGestureState(PSPXMBMenu const *menu) { gestureStates().erase(menu); }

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

bool resolveOnlineTab(std::string_view tabId, std::string &outLabel,
                      SearchType &outSearchType) {
  if (tabId == "downloads") {
    outLabel = "Downloads";
    outSearchType = SearchType::Downloaded;
    return true;
  }
  if (tabId == "likes") {
    outLabel = "Likes";
    outSearchType = SearchType::MostLiked;
    return true;
  }
  if (tabId == "trending") {
    outLabel = "Trending";
    outSearchType = SearchType::Trending;
    return true;
  }
  if (tabId == "recent") {
    outLabel = "Recent";
    outSearchType = SearchType::Recent;
    return true;
  }
  if (tabId == "magic") {
    outLabel = "Magic";
    outSearchType = SearchType::Magic;
    return true;
  }
  if (tabId == "awarded") {
    outLabel = "Awarded";
    outSearchType = SearchType::Awarded;
    return true;
  }
  if (tabId == "followed") {
    outLabel = "Followed";
    outSearchType = SearchType::Followed;
    return true;
  }
  if (tabId == "friends") {
    outLabel = "Friends";
    outSearchType = SearchType::Friends;
    return true;
  }
  return false;
}

std::string persistItemKeyForCategory(std::string_view categoryId) {
  return "persist-item-idx-" + std::string(categoryId);
}

template <typename ModType> void flushModData(ModType *mod) {
  if (!mod)
    return;
  if constexpr (requires { mod->saveData(); }) {
    (void)mod->saveData();
  }
}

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

int parseIntegerToken(std::string_view token) {
  if (token.empty())
    return 0;
  std::string const text(token);
  char *end = nullptr;
  long const value = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str())
    return 0;
  return static_cast<int>(value);
}

bool parseColorComponent(std::string_view token, int &out) {
  if (token.empty())
    return false;
  std::string const text(token);
  char *end = nullptr;
  double const value = std::strtod(text.c_str(), &end);
  if (end == text.c_str() || !std::isfinite(value))
    return false;
  out = static_cast<int>(std::clamp<long>(std::lround(value), 0L, 255L));
  return true;
}

bool parseKeyedColor(std::string_view text, cocos2d::ccColor3B &out) {
  int channels[3] = {-1, -1, -1};
  std::size_t const size = text.size();
  std::size_t pos = 0;
  while (pos < size) {
    std::size_t const keyEnd = text.find('_', pos);
    if (keyEnd == std::string_view::npos)
      break;
    std::size_t const valueStart = keyEnd + 1;
    std::size_t const valueEnd = text.find('_', valueStart);
    std::string_view const key = text.substr(pos, keyEnd - pos);
    std::string_view const value =
        text.substr(valueStart, valueEnd == std::string_view::npos
                                    ? size - valueStart
                                    : valueEnd - valueStart);
    int const keyIndex = parseIntegerToken(key);
    if (keyIndex >= 1 && keyIndex <= 3) {
      int channel = -1;
      if (parseColorComponent(value, channel))
        channels[keyIndex - 1] = channel;
    }
    if (valueEnd == std::string_view::npos)
      break;
    pos = valueEnd + 1;
  }

  if (channels[0] < 0 || channels[1] < 0 || channels[2] < 0)
    return false;
  out = cocos2d::ccColor3B{static_cast<GLubyte>(channels[0]),
                           static_cast<GLubyte>(channels[1]),
                           static_cast<GLubyte>(channels[2])};
  return true;
}

bool parseColorChannels(std::string_view text, cocos2d::ccColor3B &background,
                        bool &hasBackground, cocos2d::ccColor3B &ground,
                        bool &hasGround) {
  bool hasSecondaryGround = false;
  cocos2d::ccColor3B secondaryGround{};
  std::size_t const size = text.size();
  std::size_t pos = 0;
  while (pos <= size) {
    std::size_t const separator = text.find('|', pos);
    std::string_view const channel =
        text.substr(pos, separator == std::string_view::npos
                             ? size - pos
                             : separator - pos);
    int channelId = -1;
    int channels[3] = {-1, -1, -1};

    std::size_t channelPos = 0;
    while (channelPos < channel.size()) {
      std::size_t const keyEnd = channel.find('_', channelPos);
      if (keyEnd == std::string_view::npos)
        break;
      std::size_t const valueStart = keyEnd + 1;
      std::size_t const valueEnd = channel.find('_', valueStart);
      std::string_view const key = channel.substr(channelPos, keyEnd - channelPos);
      std::string_view const value =
          channel.substr(valueStart, valueEnd == std::string_view::npos
                                         ? channel.size() - valueStart
                                         : valueEnd - valueStart);
      int const keyId = parseIntegerToken(key);
      if (keyId == 6) {
        channelId = parseIntegerToken(value);
      } else if (keyId >= 1 && keyId <= 3) {
        int component = -1;
        if (parseColorComponent(value, component))
          channels[keyId - 1] = component;
      }
      if (valueEnd == std::string_view::npos)
        break;
      channelPos = valueEnd + 1;
    }

    if (channels[0] >= 0 && channels[1] >= 0 && channels[2] >= 0) {
      cocos2d::ccColor3B const color{static_cast<GLubyte>(channels[0]),
                                     static_cast<GLubyte>(channels[1]),
                                     static_cast<GLubyte>(channels[2])};
      if (channelId == 1000) {
        background = color;
        hasBackground = true;
      } else if (channelId == 1001) {
        ground = color;
        hasGround = true;
      } else if (channelId == 1009 && !hasSecondaryGround) {
        secondaryGround = color;
        hasSecondaryGround = true;
      }
    }

    if (separator == std::string_view::npos)
      break;
    pos = separator + 1;
  }

  if (!hasGround && hasSecondaryGround) {
    ground = secondaryGround;
    hasGround = true;
  }
  return hasBackground || hasGround;
}

void parseLevelPreviewColors(std::string const &levelString,
                             cocos2d::ccColor3B &background,
                             bool &hasBackground, cocos2d::ccColor3B &ground,
                             bool &hasGround) {
  hasBackground = false;
  hasGround = false;
  if (levelString.empty())
    return;

  std::size_t const headerEnd = levelString.find(';');
  std::string_view const header(
      levelString.data(),
      headerEnd == std::string::npos ? levelString.size() : headerEnd);

  std::vector<std::string_view> tokens;
  tokens.reserve(64);
  std::size_t pos = 0;
  while (pos <= header.size()) {
    std::size_t const comma = header.find(',', pos);
    tokens.push_back(header.substr(
        pos, comma == std::string_view::npos ? header.size() - pos
                                             : comma - pos));
    if (comma == std::string_view::npos)
      break;
    pos = comma + 1;
  }

  bool hasChannelBackground = false;
  bool hasChannelGround = false;
  bool hasLegacyBackground = false;
  bool hasLegacyGround = false;
  int simpleBackground[3] = {-1, -1, -1};
  int simpleGround[3] = {-1, -1, -1};
  cocos2d::ccColor3B channelBackground{};
  cocos2d::ccColor3B channelGround{};
  cocos2d::ccColor3B legacyBackground{};
  cocos2d::ccColor3B legacyGround{};

  for (std::size_t i = 0; i + 1 < tokens.size();) {
    std::string_view const key = tokens[i];
    if (key.size() < 2 || key[0] != 'k') {
      ++i;
      continue;
    }
    std::string_view const value = tokens[i + 1];

    if (key == "kS38") {
      cocos2d::ccColor3B bg{};
      cocos2d::ccColor3B gr{};
      bool hasBg = false;
      bool hasGr = false;
      parseColorChannels(value, bg, hasBg, gr, hasGr);
      if (hasBg) {
        channelBackground = bg;
        hasChannelBackground = true;
      }
      if (hasGr) {
        channelGround = gr;
        hasChannelGround = true;
      }
    } else if (key == "kS29") {
      cocos2d::ccColor3B color{};
      if (parseKeyedColor(value, color)) {
        legacyBackground = color;
        hasLegacyBackground = true;
      }
    } else if (key == "kS30") {
      cocos2d::ccColor3B color{};
      if (parseKeyedColor(value, color)) {
        legacyGround = color;
        hasLegacyGround = true;
      }
    } else if (key == "kS1" || key == "kS2" || key == "kS3") {
      int component = -1;
      if (parseColorComponent(value, component)) {
        simpleBackground[key[2] - '1'] = component;
      }
    } else if (key == "kS4" || key == "kS5" || key == "kS6") {
      int component = -1;
      if (parseColorComponent(value, component)) {
        simpleGround[key[2] - '4'] = component;
      }
    }
    i += 2;
  }

  if (hasChannelBackground) {
    background = channelBackground;
    hasBackground = true;
  } else if (hasLegacyBackground) {
    background = legacyBackground;
    hasBackground = true;
  } else if (simpleBackground[0] >= 0 && simpleBackground[1] >= 0 &&
             simpleBackground[2] >= 0) {
    background = cocos2d::ccColor3B{
        static_cast<GLubyte>(simpleBackground[0]),
        static_cast<GLubyte>(simpleBackground[1]),
        static_cast<GLubyte>(simpleBackground[2])};
    hasBackground = true;
  }

  if (hasChannelGround) {
    ground = channelGround;
    hasGround = true;
  } else if (hasLegacyGround) {
    ground = legacyGround;
    hasGround = true;
  } else if (simpleGround[0] >= 0 && simpleGround[1] >= 0 &&
             simpleGround[2] >= 0) {
    ground = cocos2d::ccColor3B{static_cast<GLubyte>(simpleGround[0]),
                                static_cast<GLubyte>(simpleGround[1]),
                                static_cast<GLubyte>(simpleGround[2])};
    hasGround = true;
  }
}

cocos2d::ccColor3B previewFallbackColor(GJGameLevel *level, int levelId) {
  cocos2d::ccColor3B base{24, 128, 224};
  if (level) {
    switch (static_cast<int>(level->m_difficulty)) {
    case 0:
      base = cocos2d::ccColor3B{0, 220, 255};
      break;
    case 1:
      base = cocos2d::ccColor3B{0, 220, 110};
      break;
    case 2:
      base = cocos2d::ccColor3B{255, 220, 56};
      break;
    case 3:
      base = cocos2d::ccColor3B{255, 150, 42};
      break;
    case 4:
      base = cocos2d::ccColor3B{255, 70, 90};
      break;
    case 5:
      base = cocos2d::ccColor3B{180, 80, 255};
      break;
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
      base = cocos2d::ccColor3B{145, 38, 60};
      break;
    default:
      break;
    }
  }

  // Subtle variation so levels that share a difficulty still get a distinct
  // preview colour when their level data is not available locally.
  if (levelId > 0) {
    int const variant = levelId % 3;
    if (variant == 1) {
      base = mixRgb(base, cocos2d::ccColor3B{255, 255, 255}, 0.12f);
    } else if (variant == 2) {
      base = mixRgb(base, cocos2d::ccColor3B{0, 0, 0}, 0.12f);
    }
  }
  return base;
}

ThemeColors previewThemeFromPalette(LevelPreviewPalette const &palette) {
  cocos2d::ccColor3B const white{255, 255, 255};
  cocos2d::ccColor3B const deepShade{4, 8, 18};
  ThemeColors colors;
  colors.base = palette.background;
  colors.top = mixRgb(palette.background, deepShade, 0.58f);
  colors.bottom = mixRgb(palette.background, palette.ground, 0.35f);
  colors.bottom = mixRgb(colors.bottom, white, 0.10f);
  colors.waveA = mixRgb(palette.background, white, 0.55f);
  colors.waveB = mixRgb(palette.ground, white, 0.55f);
  colors.accent = mixRgb(palette.background, white, 0.45f);
  colors.monthlyFromImage = false;
  return colors;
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

bool parsePageInfoString(std::string const &info, int &outTotal, int &outOffset,
                         int &outAmount) {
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

template <typename GLM> bool invokeDownloadLevel(GLM *glm, int levelId) {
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

void addUniqueSongId(std::vector<int> &out, int id) {
  if (id <= 0 || out.size() >= kMaxPendingSongs)
    return;
  if (std::find(out.begin(), out.end(), id) == out.end()) {
    out.push_back(id);
  }
}

void parseCommaSeparatedSongIds(std::string const &csv, std::vector<int> &out) {
  std::size_t pos = 0;
  while (pos < csv.size() && out.size() < kMaxPendingSongs) {
    std::size_t const comma = csv.find(',', pos);
    std::size_t const end = (comma == std::string::npos) ? csv.size() : comma;
    std::string token = csv.substr(pos, end - pos);

    auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
    token.erase(token.begin(),
                std::find_if(token.begin(), token.end(), notSpace));
    token.erase(std::find_if(token.rbegin(), token.rend(), notSpace).base(),
                token.end());

    if (!token.empty()) {
      char *endPtr = nullptr;
      long const parsed = std::strtol(token.c_str(), &endPtr, 10);
      if (endPtr != token.c_str() && *endPtr == '\0' && parsed > 0 &&
          parsed <= 2147483647L) {
        addUniqueSongId(out, static_cast<int>(parsed));
      }
    }

    if (comma == std::string::npos)
      break;
    pos = comma + 1;
  }
}

std::vector<int> collectLevelSongIds(GJGameLevel *level) {
  std::vector<int> songIds;
  if (!level)
    return songIds;

  // Primary custom song ID (official levels use m_audioTrack with m_songID ==
  // 0).
  int const primarySongId = static_cast<int>(level->m_songID);
  if (primarySongId > 0) {
    addUniqueSongId(songIds, primarySongId);
  }

  // Additional 2.2 song-trigger IDs stored in m_songIDs (comma-separated).
  if constexpr (requires { level->m_songIDs; }) {
    std::string const extraIds(level->m_songIDs);
    if (!extraIds.empty()) {
      parseCommaSeparatedSongIds(extraIds, songIds);
    }
  }

  return songIds;
}

template <typename MDM> bool invokeIsSongDownloaded(MDM *mdm, int songId) {
  if (!mdm || songId <= 0)
    return true;
  if constexpr (requires { mdm->isSongDownloaded(songId); }) {
    return mdm->isSongDownloaded(songId);
  } else {
    return true;
  }
}

template <typename MDM>
SongInfoObject *invokeGetSongInfoObject(MDM *mdm, int songId) {
  if (!mdm || songId <= 0)
    return nullptr;
  if constexpr (requires { mdm->getSongInfoObject(songId); }) {
    return mdm->getSongInfoObject(songId);
  } else {
    return nullptr;
  }
}

template <typename SongInfo> bool isSongInfoBanned(SongInfo *info) {
  if (!info)
    return false;
  if constexpr (requires { info->m_isBanned; }) {
    return info->m_isBanned;
  } else {
    return false;
  }
}

template <typename MDM> bool invokeGetSongInfo(MDM *mdm, int songId) {
  if (!mdm || songId <= 0)
    return false;
  if constexpr (requires { mdm->getSongInfo(songId, false); }) {
    mdm->getSongInfo(songId, false);
    return true;
  } else if constexpr (requires { mdm->getSongInfo(songId); }) {
    mdm->getSongInfo(songId);
    return true;
  } else {
    return false;
  }
}

template <typename MDM> bool invokeDownloadSong(MDM *mdm, int songId) {
  if (!mdm || songId <= 0)
    return false;
  if constexpr (requires { mdm->downloadSong(songId); }) {
    mdm->downloadSong(songId);
    return true;
  } else if constexpr (requires { mdm->downloadSong(songId, false); }) {
    mdm->downloadSong(songId, false);
    return true;
  } else {
    return false;
  }
}

template <typename MDM>
float invokeGetSongDownloadProgress(MDM *mdm, int songId) {
  if (!mdm || songId <= 0)
    return -1.0f;
  if constexpr (requires { mdm->getDownloadProgress(songId); }) {
    return static_cast<float>(mdm->getDownloadProgress(songId));
  } else if constexpr (requires { mdm->getSongDownloadProgress(songId); }) {
    return static_cast<float>(mdm->getSongDownloadProgress(songId));
  } else {
    return -1.0f;
  }
}

int normalizeProgressPercent(float rawProgress) {
  if (rawProgress <= 0.001f)
    return 0;
  float const scaled =
      rawProgress > 1.5f ? rawProgress : (rawProgress * 100.0f);
  return std::clamp(static_cast<int>(std::lround(scaled)), 0, 100);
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
  clearPendingSongDownloads();
  eraseGestureState(this);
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

  restorePersistedState();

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
  if (m_needsDeferredOnlineFetch &&
      m_gameSubmenu == GameSubmenu::OnlineLevels && !m_onlineTabId.empty()) {
    m_needsDeferredOnlineFetch = false;
    fetchOnlineLevelsPage(m_onlinePage, false);
  }
}

void PSPXMBMenu::onExit() {
  if (!m_categories.empty()) {
    savePersistedState();
    flushModData(Mod::get());
  }
  cancelOnlineRequest();
  cancelLevelDownload();
  clearPendingSongDownloads();
  destroyGameBootStatusLabel();
  cancelGesture(this, true);
  this->setKeyboardEnabled(false);
  this->setKeypadEnabled(false);
  cocos2d::CCLayer::onExit();
}

void PSPXMBMenu::savePersistedState() {
  auto *mod = Mod::get();
  if (!mod || m_categories.empty())
    return;

  int const gameIndex = categoryIndexById("game");
  int const catCount = static_cast<int>(m_categories.size());
  int const activeCat = std::clamp(m_activeCategory, 0, catCount - 1);

  mod->setSavedValue<bool>(kPersistHasState, true);
  mod->setSavedValue<std::string>(kPersistActiveCategory,
                                  m_categories[activeCat].id);

  // Save per-category root item indices cleanly so submenu item indices never
  // corrupt the Game category's root cursor.
  for (int c = 0; c < catCount; ++c) {
    int idx = (c < static_cast<int>(m_itemIndexByCategory.size()))
                  ? m_itemIndexByCategory[c]
                  : 0;
    if (c == gameIndex) {
      if (m_gameSubmenu == GameSubmenu::OfficialLevels) {
        idx = gameItemIndexById("official-levels");
      } else if (m_gameSubmenu == GameSubmenu::SearchOnline ||
                 m_gameSubmenu == GameSubmenu::OnlineLevels) {
        idx = gameItemIndexById("search-online");
      } else {
        idx = std::clamp(idx, 0,
                         std::max(0, static_cast<int>(m_gameItems.size()) - 1));
      }
    } else {
      int const itemCount = static_cast<int>(m_categories[c].items.size());
      idx = std::clamp(idx, 0, std::max(0, itemCount - 1));
    }
    mod->setSavedValue<int>(persistItemKeyForCategory(m_categories[c].id), idx);
  }

  int officialLast = m_officialLevelLastIndex;
  int searchLast = m_searchOnlineLastIndex;
  if (activeCat == gameIndex && m_activeItem > 0) {
    if (m_gameSubmenu == GameSubmenu::OfficialLevels) {
      officialLast = m_activeItem;
    } else if (m_gameSubmenu == GameSubmenu::SearchOnline) {
      searchLast = m_activeItem;
    }
  }
  officialLast = std::clamp(
      officialLast, 1,
      std::max(1, static_cast<int>(m_officialLevelItems.size()) - 1));
  searchLast =
      std::clamp(searchLast, 1,
                 std::max(1, static_cast<int>(m_searchOnlineItems.size()) - 1));

  mod->setSavedValue<int>(kPersistOfficialLastIndex, officialLast);
  mod->setSavedValue<int>(kPersistSearchLastIndex, searchLast);

  GameSubmenu const submenuToSave =
      (activeCat == gameIndex) ? m_gameSubmenu : GameSubmenu::None;
  mod->setSavedValue<int>(kPersistGameSubmenu, static_cast<int>(submenuToSave));

  if (submenuToSave == GameSubmenu::OnlineLevels && !m_onlineTabId.empty()) {
    // Preserve pending restore index if leaving before the deferred fetch
    // completes.
    int const onlineItemToSave =
        ((m_onlineLoading || m_needsDeferredOnlineFetch) &&
         m_pendingRestoreOnlineItemIndex >= 0)
            ? m_pendingRestoreOnlineItemIndex
            : m_activeItem;

    mod->setSavedValue<std::string>(kPersistOnlineTabId, m_onlineTabId);
    mod->setSavedValue<std::string>(kPersistOnlineTabLabel, m_onlineTabLabel);
    mod->setSavedValue<std::string>(kPersistOnlineReturnId,
                                    m_onlineTabReturnId);
    mod->setSavedValue<int>(kPersistOnlineSearchType,
                            static_cast<int>(m_onlineSearchType));
    mod->setSavedValue<int>(kPersistOnlinePage, std::max(0, m_onlinePage));
    mod->setSavedValue<int>(kPersistOnlineItemIndex,
                            std::max(0, onlineItemToSave));
    mod->setSavedValue<bool>(kPersistOnlineHasPageInfo, m_onlineHasPageInfo);
    mod->setSavedValue<int>(kPersistOnlineTotalLevels, m_onlineTotalLevels);
    mod->setSavedValue<int>(kPersistOnlinePageSize, m_onlinePageSize > 0
                                                        ? m_onlinePageSize
                                                        : kOnlinePageSize);
  }
}

void PSPXMBMenu::restorePersistedState() {
  auto *mod = Mod::get();
  if (!mod || m_categories.empty())
    return;

  if (!mod->getSavedValue<bool>(kPersistHasState, false))
    return;

  int const gameIndex = categoryIndexById("game");
  int const catCount = static_cast<int>(m_categories.size());

  // Restore per-category cursors (defaulting Theme cursor to the active theme
  // if no explicit cursor was saved).
  for (int c = 0; c < catCount; ++c) {
    int const itemCount = static_cast<int>(m_categories[c].items.size());
    if (itemCount <= 0) {
      m_itemIndexByCategory[c] = 0;
      continue;
    }
    std::string const key = persistItemKeyForCategory(m_categories[c].id);
    int const fallback = m_itemIndexByCategory[c];
    int const savedIdx = mod->getSavedValue<int>(key, fallback);
    m_itemIndexByCategory[c] = std::clamp(savedIdx, 0, itemCount - 1);
  }

  m_officialLevelLastIndex = std::clamp(
      mod->getSavedValue<int>(kPersistOfficialLastIndex, 1), 1,
      std::max(1, static_cast<int>(m_officialLevelItems.size()) - 1));
  m_searchOnlineLastIndex =
      std::clamp(mod->getSavedValue<int>(kPersistSearchLastIndex, 1), 1,
                 std::max(1, static_cast<int>(m_searchOnlineItems.size()) - 1));

  std::string const savedCatId =
      mod->getSavedValue<std::string>(kPersistActiveCategory, "game");
  int const restoredCat = categoryIndexById(savedCatId);
  m_activeCategory =
      (restoredCat >= 0 && restoredCat < catCount) ? restoredCat : 0;

  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

  int const rawSubmenu = mod->getSavedValue<int>(kPersistGameSubmenu, 0);
  auto const savedSubmenu = static_cast<GameSubmenu>(
      std::clamp(rawSubmenu, static_cast<int>(GameSubmenu::None),
                 static_cast<int>(GameSubmenu::OnlineLevels)));

  if (gameIndex >= 0 && m_activeCategory == gameIndex &&
      savedSubmenu != GameSubmenu::None) {
    if (savedSubmenu == GameSubmenu::OfficialLevels &&
        m_officialLevelItems.size() > 1) {
      m_gameSubmenu = GameSubmenu::OfficialLevels;
      m_categories[gameIndex].items = m_officialLevelItems;
      m_categories[gameIndex].label = "Official Levels";
      int const idx =
          std::clamp(m_officialLevelLastIndex, 0,
                     static_cast<int>(m_officialLevelItems.size()) - 1);
      m_itemIndexByCategory[gameIndex] = idx;
      m_activeItem = idx;
      return;
    }

    if (savedSubmenu == GameSubmenu::SearchOnline &&
        m_searchOnlineItems.size() > 1) {
      m_gameSubmenu = GameSubmenu::SearchOnline;
      m_categories[gameIndex].items = m_searchOnlineItems;
      m_categories[gameIndex].label = "Search Online";
      int const idx =
          std::clamp(m_searchOnlineLastIndex, 0,
                     static_cast<int>(m_searchOnlineItems.size()) - 1);
      m_itemIndexByCategory[gameIndex] = idx;
      m_activeItem = idx;
      return;
    }

    if (savedSubmenu == GameSubmenu::OnlineLevels) {
      std::string tabId =
          mod->getSavedValue<std::string>(kPersistOnlineTabId, "");
      std::string resolvedLabel;
      SearchType resolvedType = SearchType::Downloaded;
      if (resolveOnlineTab(tabId, resolvedLabel, resolvedType)) {
        m_gameSubmenu = GameSubmenu::OnlineLevels;
        m_onlineTabId = std::move(tabId);
        std::string savedLabel =
            mod->getSavedValue<std::string>(kPersistOnlineTabLabel, "");
        m_onlineTabLabel = savedLabel.empty() ? std::move(resolvedLabel)
                                              : std::move(savedLabel);
        std::string savedReturnId =
            mod->getSavedValue<std::string>(kPersistOnlineReturnId, "");
        m_onlineTabReturnId = savedReturnId.empty()
                                  ? ("search-" + m_onlineTabId)
                                  : std::move(savedReturnId);
        m_onlineSearchType = resolvedType;
        m_onlinePage =
            std::max(0, mod->getSavedValue<int>(kPersistOnlinePage, 0));
        m_onlineHasPageInfo =
            mod->getSavedValue<bool>(kPersistOnlineHasPageInfo, false);
        m_onlineTotalLevels =
            mod->getSavedValue<int>(kPersistOnlineTotalLevels, -1);
        m_onlinePageSize =
            mod->getSavedValue<int>(kPersistOnlinePageSize, kOnlinePageSize);
        if (m_onlinePageSize <= 0)
          m_onlinePageSize = kOnlinePageSize;
        m_onlineHasMore = false;
        m_onlineError.clear();
        m_onlineLevels.clear();
        m_pendingRestoreOnlineItemIndex =
            std::max(0, mod->getSavedValue<int>(kPersistOnlineItemIndex, 0));

        // Build placeholder loading items for initial render, then fetch in
        // onEnter().
        m_onlineLoading = true;
        m_categories[gameIndex].items = buildOnlineLevelItems();
        m_categories[gameIndex].label = formatOnlineCategoryLabel();
        m_onlineLoading = false;
        m_itemIndexByCategory[gameIndex] = 0;
        m_activeItem = 0;
        m_needsDeferredOnlineFetch = true;
        return;
      }

      // Fallback cleanly to Search Online if saved tab ID is invalid.
      if (m_searchOnlineItems.size() > 1) {
        m_gameSubmenu = GameSubmenu::SearchOnline;
        m_categories[gameIndex].items = m_searchOnlineItems;
        m_categories[gameIndex].label = "Search Online";
        int const idx =
            std::clamp(m_searchOnlineLastIndex, 0,
                       static_cast<int>(m_searchOnlineItems.size()) - 1);
        m_itemIndexByCategory[gameIndex] = idx;
        m_activeItem = idx;
        return;
      }
    }
  }

  m_gameSubmenu = GameSubmenu::None;
  int const itemCount =
      static_cast<int>(m_categories[m_activeCategory].items.size());
  m_activeItem = std::clamp(m_itemIndexByCategory[m_activeCategory], 0,
                            std::max(0, itemCount - 1));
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

  m_previewGradient = cocos2d::CCLayerGradient::create(
      cocos2d::ccColor4B{m_levelPreviewColors.top.r, m_levelPreviewColors.top.g,
                         m_levelPreviewColors.top.b, 255},
      cocos2d::ccColor4B{m_levelPreviewColors.bottom.r,
                         m_levelPreviewColors.bottom.g,
                         m_levelPreviewColors.bottom.b, 255},
      cocos2d::CCPoint(0.0f, -1.0f));
  if (m_previewGradient) {
    m_previewGradient->setContentSize(m_winSize);
    m_previewGradient->setPosition(cocos2d::CCPoint(0.0f, 0.0f));
    m_previewGradient->setOpacity(static_cast<GLubyte>(std::lround(
        255.0f * std::clamp(m_previewOpacity, 0.0f, 1.0f))));
    this->addChild(m_previewGradient, -14);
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
    visual.statusLabel.setPosition(cocos2d::CCPoint(offsetX, -6.2f * m_scale));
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
      float const titleHeight =
          hasStatus ? (m_loader->layout().itemLabelHeight * 0.88f)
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
  refreshLevelPreviewTarget();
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

LevelPreviewPalette PSPXMBMenu::resolveLevelPreviewPalette(
    GJGameLevel *level, int levelId, bool official) {
  auto &cache = official ? m_officialPreviewCache : m_onlinePreviewCache;
  if (levelId > 0) {
    auto it = cache.find(levelId);
    if (it != cache.end() && it->second.fromLevelData)
      return it->second;
  }

  GJGameLevel *source = level;
  if (official) {
    if (auto *glm = GameLevelManager::sharedState()) {
      if (auto *mainLevel = glm->getMainLevel(levelId, false))
        source = mainLevel;
    }
  } else if (source && !hasLevelData(source) && levelId > 0) {
    if (auto *glm = GameLevelManager::sharedState()) {
      if (auto *saved = glm->getSavedLevel(levelId); hasLevelData(saved))
        source = saved;
    }
  }

  LevelPreviewPalette palette;
  cocos2d::ccColor3B const fallback =
      previewFallbackColor(source ? source : level, levelId);
  palette.background = fallback;
  palette.ground = mixRgb(fallback, cocos2d::ccColor3B{4, 8, 18}, 0.55f);

  if (source && hasLevelData(source)) {
    bool hasBackground = false;
    bool hasGround = false;
    cocos2d::ccColor3B background{};
    cocos2d::ccColor3B ground{};
    parseLevelPreviewColors(source->m_levelString, background, hasBackground,
                            ground, hasGround);
    if (hasBackground)
      palette.background = background;
    if (hasGround)
      palette.ground = ground;
    palette.fromLevelData = hasBackground || hasGround;
    if (palette.fromLevelData && levelId > 0)
      cache[levelId] = palette;
  }

  return palette;
}

void PSPXMBMenu::refreshLevelPreviewTarget() {
  LevelPreviewPalette palette;
  bool hasPreview = false;

  if (m_loader && m_activeCategory >= 0 &&
      m_activeCategory < static_cast<int>(m_categories.size())) {
    auto const &items = m_categories[m_activeCategory].items;
    if (m_activeItem >= 0 && m_activeItem < static_cast<int>(items.size())) {
      auto const &item = items[m_activeItem];
      if (item.action == Action::LaunchOfficialLevel) {
        int const levelId =
            item.argument.empty() ? 0 : std::atoi(item.argument.c_str());
        if (levelId > 0) {
          palette = resolveLevelPreviewPalette(nullptr, levelId, true);
          hasPreview = true;
        }
      } else if (item.action == Action::OpenOnlineLevel) {
        int const index =
            item.argument.empty() ? -1 : std::atoi(item.argument.c_str());
        if (index >= 0 && index < static_cast<int>(m_onlineLevels.size())) {
          GJGameLevel *level = m_onlineLevels[index].data();
          if (level) {
            int const levelId = static_cast<int>(level->m_levelID);
            palette = resolveLevelPreviewPalette(level, levelId, false);
            hasPreview = true;
          }
        }
      }
    }
  }

  m_previewActive = hasPreview;
  if (!hasPreview)
    return;

  m_levelPreviewColors = previewThemeFromPalette(palette);
  applyLevelPreviewVisuals();
}

void PSPXMBMenu::applyLevelPreviewVisuals() {
  if (!m_previewGradient)
    return;
  m_previewGradient->setStartColor(m_levelPreviewColors.top);
  m_previewGradient->setEndColor(m_levelPreviewColors.bottom);
  m_previewGradient->setStartOpacity(255);
  m_previewGradient->setEndOpacity(255);
  m_previewGradient->setOpacity(static_cast<GLubyte>(
      std::lround(255.0f * std::clamp(m_previewOpacity, 0.0f, 1.0f))));
}

void PSPXMBMenu::updateLevelPreview(float dt) {
  float const target = m_previewActive ? 1.0f : 0.0f;
  if (dt > 0.0f) {
    float const blend = 1.0f - std::exp(-dt * 9.0f);
    m_previewOpacity += (target - m_previewOpacity) * blend;
    if (std::abs(target - m_previewOpacity) < 0.002f)
      m_previewOpacity = target;
  }
  m_previewOpacity = std::clamp(m_previewOpacity, 0.0f, 1.0f);

  if (m_previewGradient) {
    m_previewGradient->setOpacity(static_cast<GLubyte>(
        std::lround(255.0f * m_previewOpacity)));
  }

  if (m_wave) {
    m_wave->setWaveColors(
        mixRgb(m_themeColors.waveA, m_levelPreviewColors.waveA,
               m_previewOpacity),
        mixRgb(m_themeColors.waveB, m_levelPreviewColors.waveB,
               m_previewOpacity));
  }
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
  std::string const legend = "SWIPE Move   TAP Select   ESC Back";
#else
  std::string const legend = "ARROWS/WASD/DRAG Move   ENTER Select   ESC Back";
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
  savePersistedState();
}

void PSPXMBMenu::clearVisualPointers() {
  m_bootNode = nullptr;
  m_gameBootNode = nullptr;
  m_gameBootStatusLabel = ShadowedLabel{};
  m_gradient = nullptr;
  m_backdropSprite = nullptr;
  m_previewGradient = nullptr;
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
  cancelGesture(this, true);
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

  std::vector<ItemDef> const &items = (submenu == GameSubmenu::OfficialLevels)
                                          ? m_officialLevelItems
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

  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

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
  cancelGesture(this, true);
  rebuildItemVisuals();
  savePersistedState();
}

void PSPXMBMenu::closeGameSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu == GameSubmenu::None)
    return;

  cancelOnlineRequest();
  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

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
    cancelGesture(this, true);
    rebuildItemVisuals();
    savePersistedState();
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

  std::string tabLabel;
  SearchType searchType = SearchType::Downloaded;
  if (resolveOnlineTab(optionId, tabLabel, searchType)) {
    openOnlineLevelsTab(optionId, tabLabel, searchType);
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

  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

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

  savePersistedState();
  fetchOnlineLevelsPage(0, false);
}

void PSPXMBMenu::closeOnlineLevelsSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;

  cancelOnlineRequest();
  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0) {
    m_gameSubmenu = GameSubmenu::None;
    return;
  }

  std::string const returnId = m_onlineTabReturnId;
  int const returnIndex = returnId.empty()
                              ? m_searchOnlineLastIndex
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
    cancelGesture(this, true);
    rebuildItemVisuals();
    savePersistedState();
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

  savePersistedState();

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

        int const restoreIdx = m_pendingRestoreOnlineItemIndex;
        m_pendingRestoreOnlineItemIndex = -1;
        rebuildOnlineLevelItems(false, restoreIdx);
        savePersistedState();
        return;
      }
      m_onlinePageCache.erase(it);
    }
  }

  auto *glm = GameLevelManager::sharedState();
  auto *searchObj = GJSearchObject::create(m_onlineSearchType);
  if (!glm || !searchObj) {
    m_pendingRestoreOnlineItemIndex = -1;
    m_onlineError = "Online search service is unavailable.";
    rebuildOnlineLevelItems(false, -1);
    return;
  }

  searchObj->m_page = page;
  char const *rawKey = searchObj->getKey();
  m_pendingSearchKey = rawKey ? std::string(rawKey) : std::string{};
  m_onlineLoading = true;
  m_onlineLoadElapsed = 0.0f;

  rebuildOnlineLevelItems(false, -1);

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
    items.push_back(
        {"online-loading", label, status, "", Action::RetryOnlinePage, status});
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
    int const count =
        std::min(static_cast<int>(m_onlineLevels.size()), kOnlinePageSize);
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
      std::string const fullStatus = "DL " + formatExactCount(downloads) +
                                     " | Likes " + formatExactCount(likes) +
                                     " | " + lengthStr + " | " +
                                     std::to_string(percent) + "%";

      items.push_back(
          {"online-level-" + std::to_string(levelId > 0 ? levelId : rank),
           std::to_string(rank) + ". " + name, fullStatus, std::to_string(i),
           Action::OpenOnlineLevel, compactStatus});
    }
  }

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
                   "", Action::BackToSearchOnline, "Return to Search Online"});

  return items;
}

void PSPXMBMenu::rebuildOnlineLevelItems(bool preserveSelection,
                                         int overrideSelection) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || m_gameSubmenu != GameSubmenu::OnlineLevels)
    return;

  std::vector<ItemDef> items = buildOnlineLevelItems();
  int const itemCount = static_cast<int>(items.size());
  int nextIndex = 0;
  if (overrideSelection >= 0) {
    nextIndex = overrideSelection;
  } else if (preserveSelection) {
    nextIndex = m_activeItem;
  }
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

  int const restoreIdx = m_pendingRestoreOnlineItemIndex;
  m_pendingRestoreOnlineItemIndex = -1;
  rebuildOnlineLevelItems(false, restoreIdx);
  savePersistedState();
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
  m_pendingRestoreOnlineItemIndex = -1;
  m_onlineLevels.clear();
  m_onlineError = "Failed to load levels. Press Enter to retry.";

  if (auto *glm = GameLevelManager::sharedState()) {
    if (glm->m_levelManagerDelegate ==
        static_cast<LevelManagerDelegate *>(this)) {
      glm->m_levelManagerDelegate = nullptr;
    }
  }

  rebuildOnlineLevelItems(false, -1);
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
    rebuildOnlineLevelItems(true, -1);
    savePersistedState();
  }
}

// --- Auto-download songs ----------------------------------------------------

void PSPXMBMenu::clearPendingSongDownloads() {
  m_pendingSongs.clear();
  m_pendingSongDownload = false;
  m_songPollAccumulator = 0.0f;
  m_initialPendingSongCount = 0;
}

void PSPXMBMenu::queueMissingSongsForLevel(GJGameLevel *level) {
  clearPendingSongDownloads();
  if (!level)
    return;

  auto *mdm = MusicDownloadManager::sharedState();
  if (!mdm)
    return;

  std::vector<int> const songIds = collectLevelSongIds(level);
  for (int songId : songIds) {
    if (invokeIsSongDownloaded(mdm, songId))
      continue;

    PendingSongDownload entry;
    entry.songId = songId;
    m_pendingSongs.push_back(entry);
  }

  if (m_pendingSongs.empty())
    return;

  m_pendingSongDownload = true;
  m_initialPendingSongCount = static_cast<int>(m_pendingSongs.size());
  m_songPollAccumulator = 0.0f;

  // Kick off up to kMaxConcurrentSongs immediately so downloads overlap with
  // the 2.15s PSP GameBoot splash.
  std::size_t const startCount =
      std::min(kMaxConcurrentSongs, m_pendingSongs.size());
  for (std::size_t i = 0; i < startCount; ++i) {
    auto &entry = m_pendingSongs[i];
    if (auto *info = invokeGetSongInfoObject(mdm, entry.songId)) {
      if (isSongInfoBanned(info)) {
        entry.totalElapsed = kSongMaxElapsedSeconds;
        continue;
      }
      if (invokeDownloadSong(mdm, entry.songId)) {
        entry.downloadStarted = true;
      } else {
        entry.totalElapsed = kSongMaxElapsedSeconds;
      }
    } else if (invokeGetSongInfo(mdm, entry.songId)) {
      entry.infoRequested = true;
    } else if (invokeDownloadSong(mdm, entry.songId)) {
      entry.downloadStarted = true;
    } else {
      entry.totalElapsed = kSongMaxElapsedSeconds;
    }
  }

  // Drop any entries that failed immediately or are already banned.
  m_pendingSongs.erase(
      std::remove_if(m_pendingSongs.begin(), m_pendingSongs.end(),
                     [&](PendingSongDownload const &e) {
                       return e.totalElapsed >= kSongMaxElapsedSeconds ||
                              invokeIsSongDownloaded(mdm, e.songId);
                     }),
      m_pendingSongs.end());

  if (m_pendingSongs.empty()) {
    m_pendingSongDownload = false;
    m_initialPendingSongCount = 0;
    return;
  }

  updateGameBootStatusLabel();
}

void PSPXMBMenu::updatePendingSongDownloads(float dt) {
  if (!m_gameBootActive || !m_pendingSongDownload)
    return;

  float const clampedDt = std::min(std::max(dt, 0.0f), 0.1f);
  for (auto &entry : m_pendingSongs) {
    entry.totalElapsed += clampedDt;
    entry.stallElapsed += clampedDt;
  }

  m_songPollAccumulator += clampedDt;
  if (m_songPollAccumulator < kSongPollIntervalSeconds) {
    updateGameBootStatusLabel();
    return;
  }
  m_songPollAccumulator = 0.0f;

  auto *mdm = MusicDownloadManager::sharedState();
  if (!mdm) {
    clearPendingSongDownloads();
    destroyGameBootStatusLabel();
    if (m_gameBootTimerDone && !m_pendingLevelDownload) {
      launchPendingPlayLayer();
    }
    return;
  }

  // Remove completed or timed-out songs.
  std::size_t activeCount = 0;
  for (auto it = m_pendingSongs.begin(); it != m_pendingSongs.end();) {
    PendingSongDownload &entry = *it;

    if (invokeIsSongDownloaded(mdm, entry.songId)) {
      it = m_pendingSongs.erase(it);
      continue;
    }

    bool shouldStartNow = (activeCount < kMaxConcurrentSongs);
    if (!entry.downloadStarted && shouldStartNow) {
      if (auto *info = invokeGetSongInfoObject(mdm, entry.songId)) {
        if (isSongInfoBanned(info)) {
          geode::log::warn("PSP XMB: song {} is banned/unavailable; skipping",
                           entry.songId);
          it = m_pendingSongs.erase(it);
          continue;
        }
        if (invokeDownloadSong(mdm, entry.songId)) {
          entry.downloadStarted = true;
          entry.stallElapsed = 0.0f;
        } else {
          geode::log::warn("PSP XMB: could not start download for song {}",
                           entry.songId);
          it = m_pendingSongs.erase(it);
          continue;
        }
      } else if (!entry.infoRequested) {
        if (invokeGetSongInfo(mdm, entry.songId)) {
          entry.infoRequested = true;
          entry.stallElapsed = 0.0f;
        } else if (invokeDownloadSong(mdm, entry.songId)) {
          entry.downloadStarted = true;
          entry.stallElapsed = 0.0f;
        } else {
          it = m_pendingSongs.erase(it);
          continue;
        }
      } else if (entry.stallElapsed >= kSongInfoFallbackSeconds) {
        // Fallback for Music Library tracks or songs whose info object isn't
        // surfaced before calling downloadSong.
        if (invokeDownloadSong(mdm, entry.songId)) {
          entry.downloadStarted = true;
          entry.stallElapsed = 0.0f;
        } else {
          it = m_pendingSongs.erase(it);
          continue;
        }
      }
    }

    if (entry.downloadStarted || entry.infoRequested) {
      ++activeCount;
    }

    if (entry.downloadStarted) {
      float const progress = invokeGetSongDownloadProgress(mdm, entry.songId);
      if (progress >= 0.0f) {
        if (progress > entry.lastProgress + 0.001f) {
          entry.lastProgress = progress;
          entry.stallElapsed = 0.0f;
        } else if (entry.stallElapsed >= kSongStallTimeoutSeconds) {
          geode::log::warn(
              "PSP XMB: song {} stalled; launching without waiting",
              entry.songId);
          it = m_pendingSongs.erase(it);
          continue;
        }
      } else if (entry.totalElapsed >= kSongNoProgressMaxSeconds) {
        geode::log::warn(
            "PSP XMB: song {} exceeded wait limit; launching without waiting",
            entry.songId);
        it = m_pendingSongs.erase(it);
        continue;
      }
    }

    if (entry.totalElapsed >= kSongMaxElapsedSeconds) {
      geode::log::warn("PSP XMB: song {} timed out; launching without waiting",
                       entry.songId);
      it = m_pendingSongs.erase(it);
      continue;
    }

    ++it;
  }

  if (m_pendingSongs.empty()) {
    m_pendingSongDownload = false;
    m_initialPendingSongCount = 0;
    destroyGameBootStatusLabel();
    if (m_gameBootTimerDone && !m_pendingLevelDownload) {
      launchPendingPlayLayer();
    }
    return;
  }

  updateGameBootStatusLabel();
}

void PSPXMBMenu::skipPendingSongWait() {
  if (!m_gameBootActive || !m_pendingSongDownload)
    return;

  geode::log::info("PSP XMB: skipped waiting for {} pending song download(s)",
                   m_pendingSongs.size());
  clearPendingSongDownloads();
  destroyGameBootStatusLabel();

  if (m_gameBootTimerDone && !m_pendingLevelDownload) {
    launchPendingPlayLayer();
  }
}

void PSPXMBMenu::updateGameBootStatusLabel() {
  if (!m_gameBootActive ||
      (!m_pendingLevelDownload && !m_pendingSongDownload)) {
    destroyGameBootStatusLabel();
    return;
  }

  std::string text;
  if (m_pendingLevelDownload) {
    text = "Downloading level data...";
  } else if (!m_pendingSongs.empty()) {
    int const total = std::max(m_initialPendingSongCount,
                               static_cast<int>(m_pendingSongs.size()));
    int const completed =
        std::max(0, total - static_cast<int>(m_pendingSongs.size()));
    int const currentNum = std::min(total, completed + 1);
    PendingSongDownload const &front = m_pendingSongs.front();

    if (!front.downloadStarted) {
      text = total > 1 ? ("Fetching song " + std::to_string(currentNum) + "/" +
                          std::to_string(total) + "...")
                       : "Fetching song info...";
    } else {
      int const pct = normalizeProgressPercent(front.lastProgress);
      if (total > 1) {
        text = "Downloading song " + std::to_string(currentNum) + "/" +
               std::to_string(total);
      } else {
        text = "Downloading song";
      }
      if (pct > 0) {
        text += " (" + std::to_string(pct) + "%)";
      }
      text += "...";
    }

    if (m_gameBootTimerDone || m_gameBootElapsed >= 1.6f) {
#ifdef GEODE_IS_MOBILE
      text += "  (Tap to skip)";
#else
      text += "  (Enter/Tap to skip)";
#endif
    }
  }

  if (text.empty()) {
    destroyGameBootStatusLabel();
    return;
  }

  cocos2d::CCSize winSize = m_winSize;
  if (winSize.width <= 1.0f || winSize.height <= 1.0f) {
    winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  }

  if (!m_gameBootStatusLabel.fg) {
    m_gameBootStatusLabel = createShadowedLabel(this, 520, text, 9.5f, 360.0f);
    m_gameBootStatusLabel.setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
  } else if (std::strcmp(m_gameBootStatusLabel.fg->getString(), text.c_str()) !=
             0) {
    applyShadowedLabelMetrics(m_gameBootStatusLabel, text, 9.5f, 360.0f);
    m_gameBootStatusLabel.setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
  }

  // XMBGameBootNode sweeps to pure white, so keep the status text legible
  // dark slate grey with a very faint shadow.
  float const reveal =
      m_gameBootTimerDone ? 1.0f : smoothstep(0.45f, 0.72f, m_gameBootElapsed);
  GLubyte const fgAlpha = static_cast<GLubyte>(std::lround(230.0f * reveal));
  GLubyte const shadowAlpha = static_cast<GLubyte>(std::lround(24.0f * reveal));

  m_gameBootStatusLabel.setColor(cocos2d::ccColor3B{96, 104, 116});
  m_gameBootStatusLabel.setPosition(
      cocos2d::CCPoint(winSize.width * 0.5f, winSize.height * 0.14f));
  m_gameBootStatusLabel.setOpacity(fgAlpha);
  if (m_gameBootStatusLabel.shadow) {
    m_gameBootStatusLabel.shadow->setOpacity(shadowAlpha);
  }
}

void PSPXMBMenu::destroyGameBootStatusLabel() {
  if (m_gameBootStatusLabel.fg) {
    m_gameBootStatusLabel.fg->removeFromParentAndCleanup(true);
    m_gameBootStatusLabel.fg = nullptr;
  }
  if (m_gameBootStatusLabel.shadow) {
    m_gameBootStatusLabel.shadow->removeFromParentAndCleanup(true);
    m_gameBootStatusLabel.shadow = nullptr;
  }
}

// --- Level downloading & GameBoot -------------------------------------------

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
  queueMissingSongsForLevel(playable);

  if (m_gameBootTimerDone && !m_pendingSongDownload) {
    launchPendingPlayLayer();
  } else {
    updateGameBootStatusLabel();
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

  savePersistedState();
  flushModData(Mod::get());

  m_pendingLevelId = levelId;
  m_pendingLevel = level;
  m_pendingLevelDownload = needsDownload;
  m_gameBootActive = true;
  m_gameBootTimerDone = false;
  m_gameBootElapsed = 0.0f;
  m_onlineDownloadElapsed = 0.0f;
  clearPendingSongDownloads();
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
  } else {
    queueMissingSongsForLevel(level);
  }

  if (auto *engine = FMODAudioEngine::sharedEngine()) {
    engine->stopAllMusic(true);
  }
  playSfx("launch");

  m_gameBootNode = XMBGameBootNode::create();
  if (!m_gameBootNode) {
    m_gameBootTimerDone = true;
    if (!m_pendingLevelDownload && !m_pendingSongDownload) {
      launchPendingPlayLayer();
    } else {
      updateGameBootStatusLabel();
    }
    return;
  }
  this->addChild(m_gameBootNode, 500);
  updateGameBootStatusLabel();
  this->scheduleOnce(schedule_selector(PSPXMBMenu::finishGameBoot),
                     XMBGameBootNode::kDuration);
}

void PSPXMBMenu::failGameBoot(char const *message) {
  cancelLevelDownload();
  clearPendingSongDownloads();
  destroyGameBootStatusLabel();
  this->unschedule(schedule_selector(PSPXMBMenu::finishGameBoot));

  m_gameBootActive = false;
  m_gameBootTimerDone = false;
  m_gameBootElapsed = 0.0f;
  m_pendingLevel = nullptr;
  m_pendingLevelId = 0;

  if (m_gameBootNode) {
    m_gameBootNode->removeFromParentAndCleanup(true);
    m_gameBootNode = nullptr;
  }

  m_exiting = false;
  m_hasTouched = false;
  cancelGesture(this, true);

  if (auto *alert = FLAlertLayer::create("Level Unavailable", message, "OK")) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::launchPendingPlayLayer() {
  if (!m_gameBootActive)
    return;

  cancelLevelDownload();
  clearPendingSongDownloads();
  destroyGameBootStatusLabel();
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
  m_gameBootElapsed = 0.0f;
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
  if (m_pendingLevelDownload || m_pendingSongDownload) {
    updateGameBootStatusLabel();
    return;
  }
  launchPendingPlayLayer();
}

// --- Navigation & actions ---------------------------------------------------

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

  stopGestureInertia(this);

  int const previous = m_activeCategory;
  m_activeCategory = index;
  m_activeItem = m_itemIndexByCategory[index];
  int const itemCount = static_cast<int>(m_categories[index].items.size());
  m_activeItem = std::clamp(m_activeItem, 0, std::max(0, itemCount - 1));

  rebuildItemVisuals();
  savePersistedState();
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
  if (m_activeCategory == categoryIndexById("game") && next > 0) {
    if (m_gameSubmenu == GameSubmenu::OfficialLevels) {
      m_officialLevelLastIndex = next;
    } else if (m_gameSubmenu == GameSubmenu::SearchOnline) {
      m_searchOnlineLastIndex = next;
    }
  }
  updateItemTargets(false);
  savePersistedState();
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
    openOnlineLevel(item.argument.empty() ? -1
                                          : std::atoi(item.argument.c_str()));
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
      m_pendingRestoreOnlineItemIndex = -1;
      fetchOnlineLevelsPage(m_onlinePage + 1, false);
    } else {
      playSfx("cancel");
    }
    return;
  }

  if (item.action == Action::OnlinePrevPage) {
    if (canGoPrevPage()) {
      playSfx("confirm");
      m_pendingRestoreOnlineItemIndex = -1;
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
  cancelGesture(this, true);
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
  savePersistedState();
  flushModData(Mod::get());
  cancelLevelDownload();
  clearPendingSongDownloads();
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
  savePersistedState();
  flushModData(Mod::get());
  cancelLevelDownload();
  clearPendingSongDownloads();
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
  cancelGesture(this, true);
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

// --- Input & gesture system -------------------------------------------------

void PSPXMBMenu::keyDown(cocos2d::enumKeyCodes key, double timestamp) {
  (void)timestamp;
  if (m_gameBootActive && m_pendingSongDownload) {
    if (m_gameBootElapsed >= kSongSkipUnlockSeconds &&
        (key == cocos2d::KEY_Enter || key == cocos2d::KEY_Space ||
         key == cocos2d::KEY_Escape || key == cocos2d::KEY_Backspace)) {
      skipPendingSongWait();
    }
    return;
  }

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

  stopGestureInertia(this);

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
  if (m_gameBootActive && m_pendingSongDownload) {
    if (m_gameBootElapsed >= kSongSkipUnlockSeconds) {
      skipPendingSongWait();
    }
    return;
  }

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
  if (!touch)
    return false;

  if (m_gameBootActive && m_pendingSongDownload) {
    GestureState &g = getGestureState(this);
    resetGestureTouch(g);
    g.active = true;
    g.skipSongOnTap = true;
    g.startPos = touch->getLocation();
    g.lastPos = g.startPos;
    m_touchStart = g.startPos;
    m_hasTouched = true;
    return true;
  }

  if (m_exiting || m_modalInputSuspended || sceneTransitionActive())
    return false;

  GestureState &g = getGestureState(this);
  resetGestureTouch(g);
  g.inertiaActive = false;
  g.inertiaVelocity = 0.0f;
  g.inertiaAccumulated = 0.0f;

  g.active = true;
  g.startPos = touch->getLocation();
  g.lastPos = g.startPos;
  g.lastSampleTime = std::chrono::steady_clock::now();
  g.hasSampleTime = true;
  g.edgeBackCandidate = (m_gameSubmenu != GameSubmenu::None) &&
                        (g.startPos.x <= std::max(28.0f, 30.0f * m_scale));

  m_touchStart = g.startPos;
  m_hasTouched = true;
  return true;
}

void PSPXMBMenu::ccTouchMoved(cocos2d::CCTouch *touch,
                              cocos2d::CCEvent *event) {
  (void)event;
  if (!m_hasTouched || !touch)
    return;

  GestureState &g = getGestureState(this);
  if (!g.active)
    return;

  cocos2d::CCPoint const current = touch->getLocation();
  float const dxTotal = current.x - g.startPos.x;
  float const dyTotal = current.y - g.startPos.y;

  if (g.skipSongOnTap) {
    float const slop = std::max(16.0f, 18.0f * m_scale);
    if (dxTotal * dxTotal + dyTotal * dyTotal > slop * slop) {
      g.skipSongOnTap = false;
      g.active = false;
      m_hasTouched = false;
    }
    return;
  }

  if (m_exiting || m_modalInputSuspended || sceneTransitionActive()) {
    resetGestureTouch(g);
    m_hasTouched = false;
    return;
  }

  float const dx = current.x - g.lastPos.x;
  float const dy = current.y - g.lastPos.y;
  auto const now = std::chrono::steady_clock::now();
  if (g.hasSampleTime) {
    float const dt =
        std::chrono::duration<float>(now - g.lastSampleTime).count();
    if (dt > 0.001f && dt < 0.25f) {
      float const instVx = dx / dt;
      float const instVy = dy / dt;
      g.velocityX = g.velocityX * 0.35f + instVx * 0.65f;
      g.velocityY = g.velocityY * 0.35f + instVy * 0.65f;
    }
  }
  g.lastPos = current;
  g.lastSampleTime = now;
  g.hasSampleTime = true;

  if (m_bootActive && m_bootTime < XMBBootNode::kInputUnlockTime)
    return;

  float const lockThreshold = std::max(12.0f, 12.0f * m_scale);
  if (!g.locked) {
    if (dxTotal * dxTotal + dyTotal * dyTotal < lockThreshold * lockThreshold) {
      return;
    }
    g.locked = true;
    if (std::abs(dxTotal) >= std::abs(dyTotal) * 1.15f) {
      g.axis = GestureState::Axis::Horizontal;
      g.accumulated = dxTotal;
    } else {
      g.axis = GestureState::Axis::Vertical;
      g.accumulated = dyTotal;
    }
  } else {
    g.accumulated += (g.axis == GestureState::Axis::Horizontal) ? dx : dy;
  }

  // Left-edge swipe right returns from submenus.
  if (g.edgeBackCandidate && !g.edgeBackTriggered &&
      g.axis == GestureState::Axis::Horizontal && dxTotal > 0.0f) {
    float const edgeBackPx = std::max(50.0f, 54.0f * m_scale);
    if (dxTotal >= edgeBackPx &&
        std::abs(dyTotal) <= std::abs(dxTotal) * 0.65f) {
      g.edgeBackTriggered = true;
      resetGestureTouch(g);
      m_hasTouched = false;
      handleBack();
    }
    return;
  }

  if (g.axis == GestureState::Axis::Vertical) {
    float const itemStepPx = std::max(22.0f, 26.0f * m_scale);
    while (std::abs(g.accumulated) >= itemStepPx) {
      // Natural touch scrolling: dragging finger UP (dy > 0 in Cocos2d Y-up)
      // moves down the item list (+1).
      int const dir = g.accumulated > 0.0f ? 1 : -1;
      g.accumulated -= static_cast<float>(dir) * itemStepPx;
      ++g.stepsEmitted;
      moveItem(dir);
    }
  } else if (g.axis == GestureState::Axis::Horizontal) {
    float const catStepPx = std::max(44.0f, 52.0f * m_scale);
    while (std::abs(g.accumulated) >= catStepPx) {
      // Dragging finger LEFT (dx < 0) brings the next category (+1) into focus.
      int const dir = g.accumulated < 0.0f ? 1 : -1;
      g.accumulated += static_cast<float>(dir) * catStepPx;
      ++g.stepsEmitted;
      moveCategory(dir);
    }
  }
}

void PSPXMBMenu::ccTouchEnded(cocos2d::CCTouch *touch,
                              cocos2d::CCEvent *event) {
  (void)event;
  if (!m_hasTouched || !touch)
    return;
  m_hasTouched = false;

  GestureState &g = getGestureState(this);
  if (!g.active)
    return;

  bool const wasSkipSongTap = g.skipSongOnTap;
  bool const wasLocked = g.locked;
  bool const wasEdgeBackCandidate = g.edgeBackCandidate;
  bool const wasEdgeBackTriggered = g.edgeBackTriggered;
  GestureState::Axis const axis = g.axis;
  int const stepsEmitted = g.stepsEmitted;
  float const vx = g.velocityX;
  float const vy = g.velocityY;
  cocos2d::CCPoint const startPos = g.startPos;
  cocos2d::CCPoint const current = touch->getLocation();
  float const dxTotal = current.x - startPos.x;
  float const dyTotal = current.y - startPos.y;

  resetGestureTouch(g);

  if (wasSkipSongTap) {
    if (m_gameBootActive && m_pendingSongDownload &&
        m_gameBootElapsed >= kSongSkipUnlockSeconds) {
      skipPendingSongWait();
    }
    return;
  }

  if (m_bootActive && m_bootTime < XMBBootNode::kInputUnlockTime) {
    if (m_bootTime >= 0.35f)
      skipColdBoot();
    return;
  }

  if (wasEdgeBackTriggered || m_exiting || m_modalInputSuspended ||
      sceneTransitionActive())
    return;

  float const tapSlop = std::max(12.0f, 12.0f * m_scale);
  if (!wasLocked &&
      dxTotal * dxTotal + dyTotal * dyTotal <= tapSlop * tapSlop) {
    handleClickAt(startPos);
    return;
  }

  float const scaleFactor = std::max(0.75f, m_scale);
  if (axis == GestureState::Axis::Vertical) {
    float const quickSwipePx = std::max(20.0f, 22.0f * m_scale);
    if (stepsEmitted == 0 && std::abs(dyTotal) >= quickSwipePx) {
      moveItem(dyTotal > 0.0f ? 1 : -1);
    }

    float const minFlickSpeed = 240.0f * scaleFactor;
    if (std::abs(vy) >= minFlickSpeed) {
      float const maxSpeed = 1800.0f * scaleFactor;
      g.inertiaActive = true;
      g.inertiaVelocity = std::clamp(vy, -maxSpeed, maxSpeed);
      g.inertiaAccumulated = 0.0f;
    }
    return;
  }

  if (axis == GestureState::Axis::Horizontal) {
    if (wasEdgeBackCandidate && dxTotal > 0.0f) {
      if (dxTotal >= std::max(38.0f, 40.0f * m_scale) ||
          vx >= 320.0f * scaleFactor) {
        handleBack();
      }
      return;
    }
    if (stepsEmitted == 0) {
      float const quickCatPx = std::max(30.0f, 34.0f * m_scale);
      float const minCatFlick = 280.0f * scaleFactor;
      if (std::abs(dxTotal) >= quickCatPx || std::abs(vx) >= minCatFlick) {
        float const metric = std::abs(dxTotal) >= quickCatPx ? dxTotal : vx;
        moveCategory(metric < 0.0f ? 1 : -1);
      }
    }
  }
}

void PSPXMBMenu::ccTouchCancelled(cocos2d::CCTouch *touch,
                                  cocos2d::CCEvent *event) {
  (void)touch;
  (void)event;
  m_hasTouched = false;
  cancelGesture(this, true);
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
      if (m_activeCategory == categoryIndexById("game") && i > 0) {
        if (m_gameSubmenu == GameSubmenu::OfficialLevels) {
          m_officialLevelLastIndex = i;
        } else if (m_gameSubmenu == GameSubmenu::SearchOnline) {
          m_searchOnlineLastIndex = i;
        }
      }
      updateItemTargets(false);
      savePersistedState();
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

  float const clampedDt = std::min(std::max(dt, 0.0f), 0.1f);

  if (m_modalInputSuspended) {
    updateModalState();
  }

  if (m_gameBootActive) {
    m_gameBootElapsed += clampedDt;
    if (m_pendingLevelDownload) {
      m_onlineDownloadElapsed += clampedDt;
      if (m_onlineDownloadElapsed >= kOnlineTimeoutSeconds) {
        failGameBoot("Level download timed out. Please try again.");
        return;
      }
    }
    if (m_pendingSongDownload) {
      updatePendingSongDownloads(clampedDt);
      if (!m_gameBootActive)
        return;
    }
  }

  if (m_exiting)
    return;

  updateLevelPreview(clampedDt);

  m_pulseTime += clampedDt;

  // Apply post-flick vertical inertia scrolling.
  if (!m_modalInputSuspended && !m_bootActive) {
    auto &states = gestureStates();
    auto it = states.find(this);
    if (it != states.end() && it->second.inertiaActive) {
      GestureState &g = it->second;
      float const stepDt = std::min(clampedDt, 0.05f);
      float const itemStepPx = std::max(24.0f, 28.0f * m_scale);
      g.inertiaAccumulated += g.inertiaVelocity * stepDt;

      bool hitBound = false;
      while (std::abs(g.inertiaAccumulated) >= itemStepPx) {
        int const dir = g.inertiaAccumulated > 0.0f ? 1 : -1;
        g.inertiaAccumulated -= static_cast<float>(dir) * itemStepPx;
        int const before = m_activeItem;
        moveItem(dir);
        if (m_activeItem == before) {
          hitBound = true;
          break;
        }
      }

      g.inertiaVelocity *= std::exp(-5.5f * stepDt);
      float const stopThreshold = 80.0f * std::max(0.75f, m_scale);
      if (hitBound || std::abs(g.inertiaVelocity) < stopThreshold) {
        g.inertiaActive = false;
        g.inertiaVelocity = 0.0f;
        g.inertiaAccumulated = 0.0f;
      }
    }
  }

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
    m_onlineLoadElapsed += clampedDt;
    if (m_onlineLoadElapsed >= kOnlineTimeoutSeconds) {
      cancelOnlineRequest();
      m_pendingRestoreOnlineItemIndex = -1;
      m_onlineLevels.clear();
      m_onlineError = "Request timed out. Press Enter to retry.";
      rebuildOnlineLevelItems(false, -1);
    }
  }

  if (m_bootActive) {
    updateColdBoot(dt);
  }

  updateCategoryVisuals(dt);
  updateItemVisuals(dt);
}

} // namespace pspxmb
