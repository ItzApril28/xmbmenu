#include "PSPXMBMenuInternal.hpp"

#if __has_include(<Geode/cocos/support/zip_support/ZipUtils.h>)
#include <Geode/cocos/support/zip_support/ZipUtils.h>
#define PSPXMB_HAS_ZIPUTILS 1
#elif __has_include(<cocos2d/cocos/support/zip_support/ZipUtils.h>)
#include <cocos2d/cocos/support/zip_support/ZipUtils.h>
#define PSPXMB_HAS_ZIPUTILS 1
#else
#define PSPXMB_HAS_ZIPUTILS 0
#endif

using namespace geode::prelude;

namespace pspxmb {
namespace {
bool s_suppressNextMainMenuRedirect = false;
bool s_coldBootPending = false;
} // namespace

namespace detail {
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

void cancelGesture(PSPXMBMenu const *menu, bool stopInertia) {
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
  if (tabId == "featured") {
    outLabel = "Featured";
    outSearchType = SearchType::Featured;
    return true;
  }
  if (tabId == "sent") {
    outLabel = "Sent Queue";
    outSearchType = SearchType::Sent;
    return true;
  }
  if (tabId == "sends") {
    outLabel = "Sends";
    outSearchType = SearchType::Sends;
    return true;
  }
  if (tabId == "reported") {
    outLabel = "Reported";
    outSearchType = SearchType::Reported;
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

cocos2d::ccColor4F toColor4F(cocos2d::ccColor3B color, float alpha) {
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

int normalizeProgressPercent(float rawProgress) {
  if (rawProgress <= 0.001f)
    return 0;
  float const scaled =
      rawProgress > 1.5f ? rawProgress : (rawProgress * 100.0f);
  return std::clamp(static_cast<int>(std::lround(scaled)), 0, 100);
}


} // namespace detail

using namespace pspxmb::detail;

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
      } else if (m_gameSubmenu == GameSubmenu::CreatorHub ||
                 m_gameSubmenu == GameSubmenu::MyLevels ||
                 m_gameSubmenu == GameSubmenu::SavedLevels ||
                 m_gameSubmenu == GameSubmenu::ModTools) {
        idx = gameItemIndexById("creator-hub");
      } else if (m_gameSubmenu == GameSubmenu::SearchOnline) {
        idx = gameItemIndexById("search-online");
      } else if (m_gameSubmenu == GameSubmenu::OnlineLevels ||
                 m_gameSubmenu == GameSubmenu::LevelActions ||
                 m_gameSubmenu == GameSubmenu::ModRate) {
        idx = gameItemIndexById(
            (m_onlineTabReturnSubmenu == GameSubmenu::CreatorHub ||
             m_onlineTabReturnSubmenu == GameSubmenu::ModTools)
                ? "creator-hub"
                : "search-online");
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
  int creatorLast = m_creatorHubLastIndex;
  int modToolsLast = m_modToolsLastIndex;
  if (activeCat == gameIndex && m_activeItem > 0) {
    if (m_gameSubmenu == GameSubmenu::OfficialLevels) {
      officialLast = m_activeItem;
    } else if (m_gameSubmenu == GameSubmenu::SearchOnline) {
      searchLast = m_activeItem;
    } else if (m_gameSubmenu == GameSubmenu::CreatorHub) {
      creatorLast = m_activeItem;
    } else if (m_gameSubmenu == GameSubmenu::ModTools) {
      modToolsLast = m_activeItem;
    }
  }
  officialLast = std::clamp(
      officialLast, 1,
      std::max(1, static_cast<int>(m_officialLevelItems.size()) - 1));
  searchLast =
      std::clamp(searchLast, 1,
                 std::max(1, static_cast<int>(m_searchOnlineItems.size()) - 1));
  creatorLast =
      std::clamp(creatorLast, 1,
                 std::max(1, static_cast<int>(m_creatorHubItems.size()) - 1));
  modToolsLast =
      std::clamp(modToolsLast, 1,
                 std::max(1, static_cast<int>(m_modToolsItems.size()) - 1));

  mod->setSavedValue<int>(kPersistOfficialLastIndex, officialLast);
  mod->setSavedValue<int>(kPersistSearchLastIndex, searchLast);
  mod->setSavedValue<int>(kPersistCreatorLastIndex, creatorLast);
  mod->setSavedValue<int>(kPersistModToolsLastIndex, modToolsLast);

  GameSubmenu submenuToSave =
      (activeCat == gameIndex) ? m_gameSubmenu : GameSubmenu::None;
  if (submenuToSave == GameSubmenu::LevelActions ||
      submenuToSave == GameSubmenu::ModRate) {
    submenuToSave = m_actionReturnSubmenu;
  }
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
    mod->setSavedValue<int>(kPersistOnlineReturnSubmenu,
                            static_cast<int>(m_onlineTabReturnSubmenu));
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
  m_creatorHubLastIndex =
      std::clamp(mod->getSavedValue<int>(kPersistCreatorLastIndex, 1), 1,
                 std::max(1, static_cast<int>(m_creatorHubItems.size()) - 1));
  m_modToolsLastIndex =
      std::clamp(mod->getSavedValue<int>(kPersistModToolsLastIndex, 1), 1,
                 std::max(1, static_cast<int>(m_modToolsItems.size()) - 1));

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

    if (savedSubmenu == GameSubmenu::CreatorHub &&
        m_creatorHubItems.size() > 1) {
      m_gameSubmenu = GameSubmenu::CreatorHub;
      m_categories[gameIndex].items = m_creatorHubItems;
      m_categories[gameIndex].label = "Creator Hub";
      int const idx =
          std::clamp(m_creatorHubLastIndex, 0,
                     static_cast<int>(m_creatorHubItems.size()) - 1);
      m_itemIndexByCategory[gameIndex] = idx;
      m_activeItem = idx;
      return;
    }

    if (savedSubmenu == GameSubmenu::MyLevels) {
      m_gameSubmenu = GameSubmenu::MyLevels;
      m_categories[gameIndex].items = buildMyLevelItems();
      m_categories[gameIndex].label = "My Levels";
      int const idx = m_categories[gameIndex].items.size() > 1 ? 1 : 0;
      m_itemIndexByCategory[gameIndex] = idx;
      m_activeItem = idx;
      return;
    }

    if (savedSubmenu == GameSubmenu::SavedLevels) {
      m_gameSubmenu = GameSubmenu::SavedLevels;
      m_categories[gameIndex].items = buildSavedLevelItems();
      m_categories[gameIndex].label = "Saved Levels";
      int const idx = m_categories[gameIndex].items.size() > 1 ? 1 : 0;
      m_itemIndexByCategory[gameIndex] = idx;
      m_activeItem = idx;
      return;
    }

    if (savedSubmenu == GameSubmenu::ModTools &&
        m_modToolsItems.size() > 1) {
      m_gameSubmenu = GameSubmenu::ModTools;
      m_categories[gameIndex].items = m_modToolsItems;
      m_categories[gameIndex].label = "Mod Tools";
      int const idx =
          std::clamp(m_modToolsLastIndex, 0,
                     static_cast<int>(m_modToolsItems.size()) - 1);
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
        int const rawReturnSubmenu = mod->getSavedValue<int>(
            kPersistOnlineReturnSubmenu,
            static_cast<int>(GameSubmenu::SearchOnline));
        if (rawReturnSubmenu == static_cast<int>(GameSubmenu::ModTools)) {
          m_onlineTabReturnSubmenu = GameSubmenu::ModTools;
        } else if (rawReturnSubmenu ==
                   static_cast<int>(GameSubmenu::CreatorHub)) {
          m_onlineTabReturnSubmenu = GameSubmenu::CreatorHub;
        } else {
          m_onlineTabReturnSubmenu = GameSubmenu::SearchOnline;
        }
        std::string const prefix =
            m_onlineTabReturnSubmenu == GameSubmenu::ModTools
                ? "mod-"
                : (m_onlineTabReturnSubmenu == GameSubmenu::CreatorHub
                       ? "creator-"
                       : "search-");
        m_onlineTabReturnId =
            savedReturnId.empty() ? (prefix + m_onlineTabId)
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

  m_creatorHubItems = {
      {"back-to-game", "Back", "Return to the Game menu", "",
       Action::BackToGame},
      {"creator-my-levels", "Create / My Levels",
       "Browse your created levels or start a new one", "my-levels",
       Action::OpenCreatorOption},
      {"creator-saved-levels", "Saved Levels",
       "Browse your downloaded and saved levels", "saved-levels",
       Action::OpenCreatorOption},
      {"creator-mod-tools", "Mod Tools / Rate",
       "Sent queue, reported levels & moderator rating", "mod-tools",
       Action::OpenCreatorOption},
      {"creator-featured", "Featured", "Browse featured online levels",
       "featured", Action::OpenCreatorOption},
      {"creator-my-lists", "My Lists", "Create and manage your level lists",
       "my-lists", Action::OpenCreatorOption},
      {"creator-saved-lists", "Saved Lists", "Browse your saved level lists",
       "saved-lists", Action::OpenCreatorOption},
      {"creator-map-packs", "Map Packs", "Play curated official map packs",
       "map-packs", Action::OpenCreatorOption},
      {"creator-gauntlets", "Gauntlets", "Challenge the themed gauntlets",
       "gauntlets", Action::OpenCreatorOption},
      {"creator-leaderboards", "Scores", "View top player leaderboards",
       "leaderboards", Action::OpenCreatorOption},
      {"creator-search", "Search Levels",
       "Open Geometry Dash's online level search", "search",
       Action::OpenCreatorOption},
      {"creator-classic", "Classic Creator Menu",
       "Open Geometry Dash's original Creator Hub", "classic",
       Action::OpenCreatorOption},
  };

  m_modToolsItems = {
      {"back-to-creator", "Back", "Return to Creator Hub", "",
       Action::BackToGame},
      {"mod-rate-last", "Rate Last Viewed Level",
       "Open the moderator star/feature rating popup", "rate-last",
       Action::OpenModOption},
      {"mod-sent", "Sent Queue", "Browse levels sent by moderators", "sent",
       Action::OpenModOption},
      {"mod-sends", "Sends (Alt)", "Alternate sends list", "sends",
       Action::OpenModOption},
      {"mod-recent", "Recent Levels", "Browse newly uploaded levels", "recent",
       Action::OpenModOption},
      {"mod-magic", "Magic Tab", "Browse magic-tab levels", "magic",
       Action::OpenModOption},
      {"mod-reported", "Reported Levels", "Review reported levels", "reported",
       Action::OpenModOption},
      {"mod-creator-layer", "Classic Creator Menu",
       "Open GD's original Creator Hub", "classic", Action::OpenModOption},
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

int PSPXMBMenu::creatorHubItemIndexById(std::string_view id) const {
  for (int i = 0; i < static_cast<int>(m_creatorHubItems.size()); ++i) {
    if (m_creatorHubItems[i].id == id)
      return i;
  }
  return m_creatorHubItems.size() > 1 ? 1 : 0;
}

int PSPXMBMenu::modToolsItemIndexById(std::string_view id) const {
  for (int i = 0; i < static_cast<int>(m_modToolsItems.size()); ++i) {
    if (m_modToolsItems[i].id == id)
      return i;
  }
  return m_modToolsItems.size() > 1 ? 1 : 0;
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
