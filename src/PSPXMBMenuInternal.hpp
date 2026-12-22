#pragma once

#include "PSPXMBMenu.hpp"

#include <Geode/binding/CreatorLayer.hpp>
#include <Geode/binding/EditLevelLayer.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/GJGarageLayer.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GauntletSelectLayer.hpp>
#include <Geode/binding/LeaderboardsLayer.hpp>
#include <Geode/binding/LevelBrowserLayer.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/binding/LevelSearchLayer.hpp>
#include <Geode/binding/LocalLevelManager.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/OptionsLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/ProfilePage.hpp>
#include <Geode/binding/RateStarsLayer.hpp>
#include <Geode/binding/SongInfoObject.hpp>

#include <Geode/cocos/include/ccMacros.h>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/platform/CCGL.h>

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

namespace pspxmb::detail {

inline constexpr float kPspWidth = 480.0f;
inline constexpr float kPspHeight = 272.0f;
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr int kModalTag = 0x50584D42; // 'PXMB'
inline constexpr int kOnlinePageSize = 10;
inline constexpr float kOnlineTimeoutSeconds = 15.0f;
inline constexpr auto kOnlineCacheTTL = std::chrono::seconds(60);

// Auto-download song tuning
inline constexpr float kSongPollIntervalSeconds = 0.15f;
inline constexpr float kSongInfoFallbackSeconds = 4.0f;
inline constexpr float kSongStallTimeoutSeconds = 12.0f;
inline constexpr float kSongNoProgressMaxSeconds = 20.0f;
inline constexpr float kSongMaxElapsedSeconds = 45.0f;
inline constexpr float kSongSkipUnlockSeconds = 0.35f;
inline constexpr std::size_t kMaxPendingSongs = 16;
inline constexpr std::size_t kMaxConcurrentSongs = 2;

// Persistence keys (saved via Mod::get()->setSavedValue)
inline constexpr char const *kPersistHasState = "persist-has-state";
inline constexpr char const *kPersistActiveCategory = "persist-active-category";
inline constexpr char const *kPersistGameSubmenu = "persist-game-submenu";
inline constexpr char const *kPersistOfficialLastIndex =
    "persist-official-last-index";
inline constexpr char const *kPersistSearchLastIndex =
    "persist-search-last-index";
inline constexpr char const *kPersistCreatorLastIndex =
    "persist-creator-last-index";
inline constexpr char const *kPersistModToolsLastIndex =
    "persist-mod-tools-last-index";
inline constexpr char const *kPersistOnlineTabId = "persist-online-tab-id";
inline constexpr char const *kPersistOnlineTabLabel =
    "persist-online-tab-label";
inline constexpr char const *kPersistOnlineReturnId = "persist-online-return-id";
inline constexpr char const *kPersistOnlineReturnSubmenu =
    "persist-online-return-submenu";
inline constexpr char const *kPersistOnlineSearchType =
    "persist-online-search-type";
inline constexpr char const *kPersistOnlinePage = "persist-online-page";
inline constexpr char const *kPersistOnlineItemIndex =
    "persist-online-item-index";
inline constexpr char const *kPersistOnlineHasPageInfo =
    "persist-online-has-page-info";
inline constexpr char const *kPersistOnlineTotalLevels =
    "persist-online-total-levels";
inline constexpr char const *kPersistOnlinePageSize = "persist-online-page-size";

inline constexpr char const *kFallbackFont = "chatFont.fnt";
inline constexpr char const *kThemeIdMonthly = "monthly";
inline constexpr char const *kThemeIdClassic = "classic";
inline constexpr char const *kThemeIdMidnight = "midnight";
inline constexpr char const *kThemeIdRuby = "ruby";
inline constexpr char const *kThemeIdEmerald = "emerald";
inline constexpr char const *kThemeIdSunset = "sunset";

inline constexpr char const *kThemeIds[] = {
    kThemeIdMonthly, kThemeIdClassic, kThemeIdMidnight,
    kThemeIdRuby,    kThemeIdEmerald, kThemeIdSunset,
};

inline constexpr char const *kThemeLabels[] = {
    "PSP Monthly (01-12.png)",
    "Classic Blue",
    "Midnight",
    "Ruby Red",
    "Emerald",
    "Sunset Gold",
};

inline constexpr int kThemeCount =
    static_cast<int>(sizeof(kThemeIds) / sizeof(kThemeIds[0]));

struct OfficialLevelInfo {
  int id;
  char const *name;
};

inline constexpr OfficialLevelInfo kOfficialLevels[] = {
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

std::unordered_map<PSPXMBMenu const *, GestureState> &gestureStates();
GestureState &getGestureState(PSPXMBMenu const *menu);
void resetGestureTouch(GestureState &g);
void stopGestureInertia(PSPXMBMenu const *menu);
void cancelGesture(PSPXMBMenu const *menu, bool stopInertia = true);
void eraseGestureState(PSPXMBMenu const *menu);

float smoothstep(float edge0, float edge1, float x);
int themeIndexFromId(std::string_view id);
bool isValidThemeId(std::string_view id);
bool resolveOnlineTab(std::string_view tabId, std::string &outLabel,
                      SearchType &outSearchType);
std::string persistItemKeyForCategory(std::string_view categoryId);
std::tm getLocalTime();
cocos2d::ccColor3B mixRgb(cocos2d::ccColor3B a, cocos2d::ccColor3B b, float t);
void parseLevelPreviewColors(std::string const &levelString,
                             cocos2d::ccColor3B &background,
                             bool &hasBackground, cocos2d::ccColor3B &ground,
                             bool &hasGround);
cocos2d::ccColor3B previewFallbackColor(GJGameLevel *level, int levelId);
ThemeColors previewThemeFromPalette(LevelPreviewPalette const &palette);
cocos2d::ccColor4F toColor4F(cocos2d::ccColor3B color, float alpha = 1.0f);
std::string formatPspDateTime(bool use24Hour);
void enableStandardAlpha(cocos2d::CCDrawNode *draw);
bool sceneTransitionActive();
std::string formatExactCount(int value);
std::string formatCompactCount(int value);
char const *levelLengthLabel(int length);
int resolveLevelPercent(GJGameLevel *level, int levelId,
                        GameLevelManager *glm);
bool parsePageInfoString(std::string const &info, int &outTotal, int &outOffset,
                         int &outPageSize);
bool hasLevelData(GJGameLevel *level);
std::vector<int> collectLevelSongIds(GJGameLevel *level);
int normalizeProgressPercent(float rawProgress);

inline bool isPlayerModerator() {
  auto *gm = GameManager::sharedState();
  return gm && static_cast<int>(gm->m_hasRP) >= 1;
}

inline char const *playerModRoleLabel() {
  auto *gm = GameManager::sharedState();
  int const rp = gm ? static_cast<int>(gm->m_hasRP) : 0;
  if (rp >= 2)
    return "Elder Mod";
  if (rp == 1)
    return "Mod";
  return "";
}

inline int nextModDemonDiff(int diff) {
  switch (diff) {
  case 3:
    return 4;
  case 4:
    return 1;
  case 1:
    return 5;
  case 5:
    return 6;
  case 6:
  default:
    return 3;
  }
}

template <typename ModType> void flushModData(ModType *mod) {
  if (!mod)
    return;
  if constexpr (requires { mod->saveData(); }) {
    (void)mod->saveData();
  }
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

} // namespace pspxmb::detail
