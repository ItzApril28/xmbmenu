#include "PSPXMBMenuInternal.hpp"

using namespace geode::prelude;
using namespace pspxmb::detail;

namespace pspxmb {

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
    } else if (m_gameSubmenu == GameSubmenu::CreatorHub) {
      m_creatorHubLastIndex = next;
    } else if (m_gameSubmenu == GameSubmenu::ModTools) {
      m_modToolsLastIndex = next;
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

  if (item.action == Action::LevelActionBack) {
    playSfx("cancel");
    closeLevelActionsSubmenu(true);
    return;
  }

  if (item.action == Action::LevelActionPlay) {
    playSfx("confirm");
    if (GJGameLevel *level = m_actionLevel.data()) {
      launchOnlineLevelDirect(level);
    }
    return;
  }

  if (item.action == Action::LevelActionModRate) {
    playSfx("confirm");
    openModRateForLevel(m_actionLevel.data());
    return;
  }

  if (item.action == Action::LevelActionInfo) {
    playSfx("confirm");
    if (GJGameLevel *level = m_actionLevel.data()) {
      showLevelInfoPopup(level);
    }
    return;
  }

  if (item.action == Action::ModRateBack) {
    playSfx("cancel");
    closeModRateSubmenu(true);
    return;
  }

  if (item.action == Action::ModRateCycleStars) {
    playSfx("option");
    m_modRateStars = (m_modRateStars % 10) + 1;
    rebuildModRateItems(m_activeItem);
    return;
  }

  if (item.action == Action::ModRateCycleFeature) {
    playSfx("option");
    m_modRateFeature = (m_modRateFeature + 1) % 5;
    rebuildModRateItems(m_activeItem);
    return;
  }

  if (item.action == Action::ModRateCycleDemon) {
    playSfx("option");
    m_modRateDemonDiff = nextModDemonDiff(m_modRateDemonDiff);
    rebuildModRateItems(m_activeItem);
    return;
  }

  if (item.action == Action::ModRateSubmit) {
    playSfx("confirm");
    submitModRate(false);
    return;
  }

  if (item.action == Action::ModRateSubmitDemon) {
    playSfx("confirm");
    submitModRate(true);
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
  case Action::OpenCreatorOption:
    openCreatorOption(item.argument);
    break;
  case Action::CreateNewLevel:
    createNewLocalLevel();
    break;
  case Action::OpenLocalLevel:
    openLocalLevelByIndex(
        item.argument.empty() ? -1 : std::atoi(item.argument.c_str()));
    break;
  case Action::OpenSavedLevel:
    openSavedLevelByIndex(
        item.argument.empty() ? -1 : std::atoi(item.argument.c_str()));
    break;
  case Action::OpenModOption:
    openModOption(item.argument);
    break;

  case Action::CreatorHub:
    openCreatorHubMenu();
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
  default:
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
  if (m_gameSubmenu == GameSubmenu::ModRate) {
    playSfx("cancel");
    closeModRateSubmenu(true);
    return;
  }
  if (m_gameSubmenu == GameSubmenu::LevelActions) {
    playSfx("cancel");
    closeLevelActionsSubmenu(true);
    return;
  }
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
  case cocos2d::KEY_R:
    if (m_gameSubmenu == GameSubmenu::OnlineLevels &&
        m_activeCategory == categoryIndexById("game") &&
        m_activeItem >= 0 &&
        m_activeItem <
            static_cast<int>(m_categories[m_activeCategory].items.size())) {
      auto const &item = m_categories[m_activeCategory].items[m_activeItem];
      if (item.action == Action::OpenOnlineLevel && !item.argument.empty()) {
        int const idx = std::atoi(item.argument.c_str());
        if (idx >= 0 && idx < static_cast<int>(m_onlineLevels.size())) {
          playSfx("confirm");
          openModRateForLevel(m_onlineLevels[idx]);
          break;
        }
      }
    }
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
        } else if (m_gameSubmenu == GameSubmenu::CreatorHub) {
          m_creatorHubLastIndex = i;
        } else if (m_gameSubmenu == GameSubmenu::ModTools) {
          m_modToolsLastIndex = i;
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


} // namespace pspxmb
