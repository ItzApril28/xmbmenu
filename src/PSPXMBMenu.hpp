#pragma once

#include "XMBAssetLoader.hpp"
#include "XMBBootNode.hpp"
#include "XMBWaveNode.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/LevelDownloadDelegate.hpp>
#include <Geode/binding/LevelManagerDelegate.hpp>
#include <cocos2d.h>

#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pspxmb {

void suppressNextMainMenuRedirect();
bool consumeMainMenuRedirectSuppression();

void markColdBootPending();
bool consumeColdBootPending();
bool isColdBootPending();

struct LevelPreviewPalette {
  bool fromLevelData = false;
  cocos2d::ccColor3B background{24, 128, 224};
  cocos2d::ccColor3B ground{12, 64, 140};
};

class PSPXMBMenu final : public cocos2d::CCLayer,
                         public LevelManagerDelegate,
                         public LevelDownloadDelegate {
public:
  static cocos2d::CCScene *scene(bool playBoot = false);
  static PSPXMBMenu *create(bool playBoot = false);

  ~PSPXMBMenu() override;

  bool init() override;
  bool initWithBoot(bool playBoot);
  void onEnter() override;
  void onExit() override;
  void update(float dt) override;

  // LevelManagerDelegate callbacks (Geode v5 / GD 2.2091 signatures).
  void loadLevelsFinished(cocos2d::CCArray *levels, char const *key) override;
  void loadLevelsFailed(char const *key) override;
  void loadLevelsFinished(cocos2d::CCArray *levels, char const *key,
                          int type) override;
  void loadLevelsFailed(char const *key, int type) override;
  void setupPageInfo(std::string info, char const *key) override;

  // LevelDownloadDelegate callbacks (Geode v5 / GD 2.2091 signatures).
  void levelDownloadFinished(GJGameLevel *level) override;
  void levelDownloadFailed(int levelId) override;

  void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;
  void keyBackClicked() override;

  bool ccTouchBegan(cocos2d::CCTouch *touch, cocos2d::CCEvent *event) override;
  void ccTouchMoved(cocos2d::CCTouch *touch, cocos2d::CCEvent *event) override;
  void ccTouchEnded(cocos2d::CCTouch *touch, cocos2d::CCEvent *event) override;
  void ccTouchCancelled(cocos2d::CCTouch *touch,
                        cocos2d::CCEvent *event) override;

  cocos2d::CCPoint pspToScreen(float pspX, float pspY) const;
  float pspScale() const { return m_scale; }

private:
  PSPXMBMenu() = default;

  enum class Action {
    OfficialLevels,
    SearchOnline,
    CreatorHub,
    IconGarage,
    OpenProfile,
    PlayerInfo,
    SetTheme,
    GameOptions,
    ReloadAssets,
    ReplayStartup,
    About,
    ExitMenu,
    LaunchOfficialLevel,
    BackToGame,
    OpenSearchOption,
    OpenCreatorOption,
    CreateNewLevel,
    OpenLocalLevel,
    OpenSavedLevel,
    OpenModOption,
    OpenOnlineLevel,
    LevelActionPlay,
    LevelActionModRate,
    LevelActionInfo,
    LevelActionBack,
    ModRateCycleStars,
    ModRateCycleFeature,
    ModRateCycleDemon,
    ModRateSubmit,
    ModRateSubmitDemon,
    ModRateBack,
    OnlineNextPage,
    OnlinePrevPage,
    BackToSearchOnline,
    RetryOnlinePage,
  };

  enum class GameSubmenu {
    None,
    OfficialLevels,
    SearchOnline,
    CreatorHub,
    MyLevels,
    SavedLevels,
    ModTools,
    LevelActions,
    ModRate,
    OnlineLevels,
  };

  enum class GestureAxis {
    None,
    Horizontal,
    Vertical,
  };

  struct ItemDef {
    std::string id;
    std::string label;
    std::string subtitle;
    std::string argument;
    Action action = Action::About;
    std::string statusLine{};
  };

  struct OnlinePageCacheEntry {
    std::vector<geode::Ref<GJGameLevel>> levels;
    int totalLevels = -1;
    int pageSize = 10;
    bool hasPageInfo = false;
    bool hasMore = false;
    std::chrono::steady_clock::time_point fetchedAt{};
  };

  struct PendingSongDownload {
    int songId = 0;
    bool infoRequested = false;
    bool downloadStarted = false;
    float lastProgress = 0.0f;
    float stallElapsed = 0.0f;
    float totalElapsed = 0.0f;
  };

  struct CategoryDef {
    std::string id;
    std::string label;
    std::string iconName;
    std::vector<ItemDef> items;
  };

  struct ShadowedLabel {
    cocos2d::CCLabelBMFont *fg = nullptr;
    cocos2d::CCLabelBMFont *shadow = nullptr;
    float shadowOffsetPx = 1.0f;

    void setAnchorPoint(cocos2d::CCPoint const &anchor);
    void setPosition(cocos2d::CCPoint const &pos);
    void setColor(cocos2d::ccColor3B const &color);
    void setOpacity(GLubyte opacity);
    void setVisible(bool visible);
    float widthPx() const;
  };

  struct CategoryVisual {
    cocos2d::CCNode *iconRoot = nullptr;
    cocos2d::CCDrawNode *fgDraw = nullptr;
    cocos2d::CCDrawNode *shadowDraw = nullptr;
    cocos2d::CCSprite *spriteIcon = nullptr;
    std::string iconName;
    float lastAlpha = -1.0f;
    ShadowedLabel label;
  };

  struct ItemVisual {
    cocos2d::CCNode *root = nullptr;
    ShadowedLabel label;
    ShadowedLabel statusLabel;
    bool hasStatus = false;
    float labelOffsetX = 0.0f;
    cocos2d::CCDrawNode *badge = nullptr;
    cocos2d::ccColor3B badgeColor{};
    bool hasBadge = false;
    float badgeLastAlpha = -1.0f;
    float badgeWidthPx = 0.0f;
    float yCurrent = 0.0f;
    float yTarget = 0.0f;
    float alphaCurrent = 1.0f;
    float alphaTarget = 1.0f;
    bool slotVisible = false;
    bool slotActive = false;
  };

  void buildDefinitions();
  void loadThemeSelection();
  void rebuildAll();
  void rebuildItemVisuals();
  void clearVisualPointers();

  void refreshTransform();
  cocos2d::CCPoint pspToNativePoint(float pspX, float pspY) const;
  float submenuTextXNative() const;

  ShadowedLabel createShadowedLabel(cocos2d::CCNode *parent, int zOrder,
                                    std::string const &text, float nativeHeight,
                                    float maxWidthNative = 0.0f);
  void applyShadowedLabelMetrics(ShadowedLabel &sLabel, std::string const &text,
                                 float nativeHeight,
                                 float maxWidthNative = 0.0f);

  void drawIconGeometry(cocos2d::CCDrawNode *draw, std::string const &iconName,
                        cocos2d::ccColor4F const &color);
  void drawSubmenuIconGeometry(cocos2d::CCDrawNode *draw,
                               std::string const &categoryId,
                               cocos2d::ccColor4F const &color);
  void updateActiveSubmenuIcon();
  void updateActiveSubmenuIconOpacity();

  void startColdBoot();
  void updateColdBoot(float dt);
  void skipColdBoot();
  void finishColdBoot();
  void applyUiReveal();

  void buildBackground();
  void buildNativeLayers();
  void buildCategoryVisuals();
  void buildItemVisuals();
  void buildChrome();
  void buildHud();
  void buildSubtitle();

  void layoutItemContent(ItemVisual &visual, ItemDef const &item);
  void updateItemTargets(bool snap);
  void updateActiveItemStyle();
  void updateCategoryVisuals(float dt);
  void updateItemVisuals(float dt);
  void updateThemeMarkers();

  std::string displayLabelFor(ItemDef const &item) const;
  std::string selectedThemeLabel() const;
  cocos2d::ccColor3B themeBaseColorFor(std::string const &themeId) const;
  ThemeColors computeThemeColors() const;
  float batteryVisualWidthNative() const;

  void beginModal(cocos2d::CCNode *modal);
  void redrawBattery();
  void applyThemeToVisuals();
  void refreshHudAlignment();
  void refreshClock(bool force);
  void refreshBattery(bool force);
  void refreshUsername();
  void updateModalState();
  bool isModalOpen() const;

  void resetGestureState();
  void moveCategory(int delta);
  void moveItem(int delta);
  void setActiveCategory(int index, bool playSound);
  void activateCurrentItem();
  void handleBack();
  void handleClickAt(cocos2d::CCPoint const &screenPoint);
  void playSfx(std::string_view name);
  void changeToScene(cocos2d::CCScene *nextScene);
  void exitToMainMenu();
  void reloadLocalAssets();
  void applyThemeSelection(std::string const &themeId);
  void openProfile();
  void showPlayerInfo();
  void showAbout();
  void showNotLoggedInAlert();
  void openOptions();
  void finishExiting();

  int categoryIndexById(std::string_view id) const;
  int gameItemIndexById(std::string_view id) const;
  int searchOnlineItemIndexById(std::string_view id) const;
  int creatorHubItemIndexById(std::string_view id) const;
  int modToolsItemIndexById(std::string_view id) const;
  void setCategoryLabel(int categoryIndex, std::string const &label);
  void openGameSubmenu(GameSubmenu submenu);
  void closeGameSubmenu(bool refreshVisuals = true);
  void openSearchOnlineMenu();
  void openSearchOption(std::string_view optionId);
  void openCreatorHubMenu();
  void openCreatorOption(std::string_view optionId);
  void openMyLevelsMenu();
  void openSavedLevelsMenu();
  void openModToolsMenu();
  void openModOption(std::string_view optionId);
  void openModRateForLevel(GJGameLevel *level);
  void createNewLocalLevel();
  void openLocalLevelByIndex(int index);
  void openSavedLevelByIndex(int index);
  std::vector<ItemDef> buildMyLevelItems() const;
  std::vector<ItemDef> buildSavedLevelItems() const;
  void openOnlineLevelsTab(std::string_view tabId, std::string_view tabLabel,
                           SearchType searchType,
                           GameSubmenu returnSubmenu = GameSubmenu::SearchOnline);
  void closeOnlineLevelsSubmenu(bool refreshVisuals = true);
  void fetchOnlineLevelsPage(int page, bool forceRefresh);
  void cancelOnlineRequest();
  void handleOnlineLevelsLoaded(cocos2d::CCArray *levels, char const *key);
  void handleOnlineLevelsFailed(char const *key);
  void handleOnlinePageInfo(std::string const &info, char const *key);
  void savePersistedState();
  void restorePersistedState();
  void rebuildOnlineLevelItems(bool preserveSelection = false,
                               int overrideSelection = -1);
  void queueMissingSongsForLevel(GJGameLevel *level);
  void updatePendingSongDownloads(float dt);
  void clearPendingSongDownloads();
  void skipPendingSongWait();
  void updateGameBootStatusLabel();
  void destroyGameBootStatusLabel();
  LevelPreviewPalette resolveLevelPreviewPalette(GJGameLevel *level,
                                                 int levelId, bool official);
  void refreshLevelPreviewTarget();
  void applyLevelPreviewVisuals();
  void updateLevelPreview(float dt);
  std::vector<ItemDef> buildOnlineLevelItems() const;
  std::string formatOnlineCategoryLabel() const;
  std::string onlineCacheKey(int page) const;
  bool canGoNextPage() const;
  bool canGoPrevPage() const;
  void openOnlineLevel(int index);
  void launchOnlineLevelDirect(GJGameLevel *level);
  void openLevelActionsMenu(GJGameLevel *level, int onlineItemIndex);
  void closeLevelActionsSubmenu(bool refreshVisuals = true);
  void openModRateMenu(GJGameLevel *level);
  void closeModRateSubmenu(bool refreshVisuals = true);
  std::vector<ItemDef> buildModRateItems() const;
  void rebuildModRateItems(int preserveItem = -1);
  void submitModRate(bool demonMode);
  void showLevelInfoPopup(GJGameLevel *level);
  void startOfficialLevel(int levelId);
  void startGameBoot(GJGameLevel *level, int levelId, bool needsDownload);
  void cancelLevelDownload();
  void launchPendingPlayLayer();
  void failGameBoot(char const *message);
  void finishGameBoot(float);

  std::vector<CategoryDef> m_categories;
  std::vector<ItemDef> m_gameItems;
  std::vector<ItemDef> m_officialLevelItems;
  std::vector<ItemDef> m_searchOnlineItems;
  std::vector<ItemDef> m_creatorHubItems;
  std::vector<ItemDef> m_modToolsItems;
  std::vector<geode::Ref<GJGameLevel>> m_localLevels;
  std::vector<geode::Ref<GJGameLevel>> m_savedLevels;
  std::vector<int> m_itemIndexByCategory;
  GameSubmenu m_gameSubmenu = GameSubmenu::None;
  int m_officialLevelLastIndex = 1;
  int m_searchOnlineLastIndex = 1;
  int m_creatorHubLastIndex = 1;
  int m_modToolsLastIndex = 1;
  int m_lastModLevelId = 0;
  bool m_lastModLevelPlatformer = false;
  std::string m_lastModLevelName;
  geode::Ref<GJGameLevel> m_actionLevel;
  int m_actionLevelOnlineItemIndex = -1;
  GameSubmenu m_actionReturnSubmenu = GameSubmenu::OnlineLevels;
  GameSubmenu m_modRateReturnSubmenu = GameSubmenu::LevelActions;
  int m_modRateStars = 5;
  int m_modRateFeature = 1; // 0=None, 1=Featured, 2=Epic, 3=Legendary, 4=Mythic
  int m_modRateDemonDiff = 3; // 1=Hard, 3=Easy, 4=Medium, 5=Insane, 6=Extreme

  std::string m_onlineTabId;
  std::string m_onlineTabLabel;
  std::string m_onlineTabReturnId;
  GameSubmenu m_onlineTabReturnSubmenu = GameSubmenu::SearchOnline;
  SearchType m_onlineSearchType = SearchType::Downloaded;
  int m_onlinePage = 0;
  int m_onlineTotalLevels = -1;
  int m_onlinePageSize = 10;
  bool m_onlineHasPageInfo = false;
  bool m_onlineHasMore = false;
  bool m_onlineLoading = false;
  float m_onlineLoadElapsed = 0.0f;
  std::string m_onlineError;
  std::string m_pendingSearchKey;
  std::string m_lastLoadedSearchKey;
  std::vector<geode::Ref<GJGameLevel>> m_onlineLevels;
  std::unordered_map<std::string, OnlinePageCacheEntry> m_onlinePageCache;
  int m_pendingRestoreOnlineItemIndex = -1;
  bool m_needsDeferredOnlineFetch = false;
  int m_pendingLevelId = 0;
  geode::Ref<GJGameLevel> m_pendingLevel;
  bool m_pendingLevelDownload = false;
  std::vector<PendingSongDownload> m_pendingSongs;
  bool m_pendingSongDownload = false;
  float m_songPollAccumulator = 0.0f;
  float m_gameBootElapsed = 0.0f;
  int m_initialPendingSongCount = 0;
  bool m_gameBootActive = false;
  bool m_gameBootTimerDone = false;
  float m_onlineDownloadElapsed = 0.0f;
  XMBGameBootNode *m_gameBootNode = nullptr;
  ShadowedLabel m_gameBootStatusLabel;
  int m_activeCategory = 0;
  int m_activeItem = 0;
  float m_displayCategory = 0.0f;
  float m_pulseTime = 0.0f;
  std::string m_themeId = "classic";
  ThemeColors m_themeColors{};

  XMBAssetLoader *m_loader = nullptr;
  bool m_exiting = false;
  cocos2d::CCSize m_winSize{};
  float m_scale = 1.0f;
  float m_originX = 0.0f;
  float m_originY = 0.0f;
  float m_clockAccumulator = 0.0f;
  float m_batteryAccumulator = 0.0f;
  float m_batteryLevel = 0.8f;
  bool m_batteryCharging = false;
  std::string m_lastClockText;

  bool m_hasTouched = false;
  int m_activeTouchId = -1;
  GestureAxis m_gestureAxis = GestureAxis::None;
  bool m_gestureStepped = false;
  bool m_touchForBootSkip = false;
  cocos2d::CCPoint m_touchStart{};
  cocos2d::CCPoint m_prevTouchPos{};
  cocos2d::CCPoint m_touchLastVelPos{};
  cocos2d::CCPoint m_touchVelocity{};
  float m_dragAccumX = 0.0f;
  float m_dragAccumY = 0.0f;
  std::chrono::steady_clock::time_point m_touchLastVelTime{};

  int m_modalTag = 0;
  bool m_modalInputSuspended = false;

  XMBBootNode *m_bootNode = nullptr;
  bool m_bootActive = false;
  bool m_bootSfxPlayed = false;
  float m_bootTime = 0.0f;
  float m_uiReveal = 1.0f;
  float m_lastSubIconReveal = -1.0f;
  float m_lastBatteryReveal = -1.0f;

  cocos2d::CCLayerGradient *m_gradient = nullptr;
  cocos2d::CCSprite *m_backdropSprite = nullptr;
  cocos2d::CCLayerGradient *m_previewGradient = nullptr;
  XMBWaveNode *m_wave = nullptr;
  ThemeColors m_levelPreviewColors{};
  bool m_previewActive = false;
  float m_previewOpacity = 0.0f;
  std::unordered_map<int, LevelPreviewPalette> m_officialPreviewCache;
  std::unordered_map<int, LevelPreviewPalette> m_onlinePreviewCache;
  cocos2d::CCNode *m_nativeLayer = nullptr;
  cocos2d::CCNode *m_uiRoot = nullptr;

  cocos2d::CCLayerColor *m_underlineBar = nullptr;
  cocos2d::CCLayerColor *m_underlineShadow = nullptr;
  cocos2d::CCNode *m_activeSubIconNode = nullptr;
  cocos2d::CCDrawNode *m_activeSubIconShadow = nullptr;
  cocos2d::CCDrawNode *m_activeSubIconFg = nullptr;
  cocos2d::CCSprite *m_activeSubIconSprite = nullptr;
  std::string m_activeSubIconCategoryId;
  std::string m_activeSubIconKey;
  cocos2d::CCDrawNode *m_batteryDraw = nullptr;
  cocos2d::CCSprite *m_batterySprite = nullptr;
  float m_batterySpriteScale = 1.0f;

  ShadowedLabel m_subtitleLabel;
  ShadowedLabel m_usernameLabel;
  ShadowedLabel m_clockLabel;
  ShadowedLabel m_legendLabel;

  std::vector<CategoryVisual> m_categoryVisuals;
  std::vector<ItemVisual> m_itemVisuals;
};

} // namespace pspxmb
