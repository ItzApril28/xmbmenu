#include "PSPXMBMenuInternal.hpp"

using namespace geode::prelude;
using namespace pspxmb::detail;

namespace pspxmb {

void PSPXMBMenu::openGameSubmenu(GameSubmenu submenu) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || submenu == GameSubmenu::None ||
      submenu == GameSubmenu::OnlineLevels)
    return;
  if (m_gameSubmenu == submenu)
    return;

  std::vector<ItemDef> const &items =
      (submenu == GameSubmenu::OfficialLevels)
          ? m_officialLevelItems
          : (submenu == GameSubmenu::CreatorHub ? m_creatorHubItems
                                                : m_searchOnlineItems);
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
  char const *label = "Search Online";
  if (submenu == GameSubmenu::OfficialLevels) {
    label = "Official Levels";
  } else if (submenu == GameSubmenu::CreatorHub) {
    label = "Creator Hub";
  }
  setCategoryLabel(gameIndex, label);

  int const lastIndex =
      (submenu == GameSubmenu::OfficialLevels)
          ? m_officialLevelLastIndex
          : (submenu == GameSubmenu::CreatorHub ? m_creatorHubLastIndex
                                                : m_searchOnlineLastIndex);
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

  if (gameIndex >= 0 &&
      (closing == GameSubmenu::MyLevels ||
       closing == GameSubmenu::SavedLevels ||
       closing == GameSubmenu::ModTools)) {
    if (closing == GameSubmenu::ModTools && m_activeCategory == gameIndex &&
        m_activeItem > 0) {
      m_modToolsLastIndex = m_activeItem;
    }
    char const *returnItemId =
        closing == GameSubmenu::MyLevels
            ? "creator-my-levels"
            : (closing == GameSubmenu::SavedLevels ? "creator-saved-levels"
                                                   : "creator-mod-tools");
    int const returnIndex = creatorHubItemIndexById(returnItemId);
    m_gameSubmenu = GameSubmenu::CreatorHub;
    m_localLevels.clear();
    m_savedLevels.clear();
    m_creatorHubLastIndex = returnIndex;
    m_categories[gameIndex].items = m_creatorHubItems;
    m_itemIndexByCategory[gameIndex] = returnIndex;
    setCategoryLabel(gameIndex, "Creator Hub");

    if (refreshVisuals && m_activeCategory == gameIndex) {
      m_activeItem = returnIndex;
      m_hasTouched = false;
      cancelGesture(this, true);
      rebuildItemVisuals();
      savePersistedState();
    }
    return;
  }

  m_gameSubmenu = GameSubmenu::None;
  m_onlineTabId.clear();
  m_onlineTabLabel.clear();
  m_onlineTabReturnId.clear();
  m_onlineTabReturnSubmenu = GameSubmenu::SearchOnline;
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
    } else if (closing == GameSubmenu::CreatorHub) {
      m_creatorHubLastIndex = m_activeItem;
    }
  }

  char const *returnItemId = "search-online";
  if (closing == GameSubmenu::OfficialLevels) {
    returnItemId = "official-levels";
  } else if (closing == GameSubmenu::CreatorHub) {
    returnItemId = "creator-hub";
  }
  int const returnIndex = gameItemIndexById(returnItemId);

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

void PSPXMBMenu::openCreatorHubMenu() {
  openGameSubmenu(GameSubmenu::CreatorHub);
}

void PSPXMBMenu::openCreatorOption(std::string_view optionId) {
  if (optionId == "my-levels") {
    openMyLevelsMenu();
    return;
  }
  if (optionId == "saved-levels") {
    openSavedLevelsMenu();
    return;
  }
  if (optionId == "mod-tools") {
    openModToolsMenu();
    return;
  }
  if (optionId == "my-lists") {
    changeToScene(
        LevelBrowserLayer::scene(GJSearchObject::create(SearchType::MyLists)));
    return;
  }
  if (optionId == "saved-lists") {
    changeToScene(LevelBrowserLayer::scene(
        GJSearchObject::create(SearchType::FavouriteLists)));
    return;
  }
  if (optionId == "featured") {
    openOnlineLevelsTab("featured", "Featured", SearchType::Featured,
                        GameSubmenu::CreatorHub);
    return;
  }
  if (optionId == "map-packs") {
    changeToScene(
        LevelBrowserLayer::scene(GJSearchObject::create(SearchType::MapPack)));
    return;
  }
  if (optionId == "gauntlets") {
    changeToScene(GauntletSelectLayer::scene(0));
    return;
  }
  if (optionId == "leaderboards") {
    changeToScene(LeaderboardsLayer::scene(LeaderboardType::Top100,
                                           LeaderboardStat::Stars));
    return;
  }
  if (optionId == "search") {
    changeToScene(LevelSearchLayer::scene(0));
    return;
  }
  changeToScene(CreatorLayer::scene());
}

std::vector<PSPXMBMenu::ItemDef> PSPXMBMenu::buildMyLevelItems() const {
  std::vector<ItemDef> items;
  items.push_back({"back-to-creator", "Back", "Return to Creator Hub", "",
                   Action::BackToGame, "Return to Creator Hub"});
  items.push_back({"create-new-level", "+ Create New Level",
                   "Create a blank level and open the editor", "",
                   Action::CreateNewLevel, "New Level"});

  auto *llm = LocalLevelManager::sharedState();
  cocos2d::CCArray *created = llm ? llm->getCreatedLevels(0) : nullptr;
  int const count = created ? static_cast<int>(created->count()) : 0;
  for (int i = 0; i < count; ++i) {
    auto *level = typeinfo_cast<GJGameLevel *>(created->objectAtIndex(i));
    if (!level)
      continue;
    std::string const name =
        level->m_levelName.empty() ? "Unnamed" : std::string(level->m_levelName);
    std::string subtitle = std::string(levelLengthLabel(level->m_levelLength));
    if (level->m_isVerifiedRaw) {
      subtitle += "  •  Verified";
    }
    if (level->m_levelID > 0) {
      subtitle += "  •  ID " + std::to_string(level->m_levelID);
    }
    std::string status = level->m_isVerifiedRaw ? "Verified" : "Draft";
    items.push_back({"local-level-" + std::to_string(i), name, subtitle,
                     std::to_string(i), Action::OpenLocalLevel, status});
  }
  return items;
}

std::vector<PSPXMBMenu::ItemDef> PSPXMBMenu::buildSavedLevelItems() const {
  std::vector<ItemDef> items;
  items.push_back({"back-to-creator", "Back", "Return to Creator Hub", "",
                   Action::BackToGame, "Return to Creator Hub"});

  auto *glm = GameLevelManager::sharedState();
  cocos2d::CCArray *saved = glm ? glm->getSavedLevels(false, 0) : nullptr;
  int const count = saved ? static_cast<int>(saved->count()) : 0;
  if (count <= 0) {
    items.push_back({"saved-empty", "No Saved Levels",
                     "Download levels from Search Online to save them", "",
                     Action::BackToGame, "Empty"});
    return items;
  }

  for (int i = 0; i < count; ++i) {
    auto *level = typeinfo_cast<GJGameLevel *>(saved->objectAtIndex(i));
    if (!level)
      continue;
    std::string const name =
        level->m_levelName.empty() ? "Unnamed" : std::string(level->m_levelName);
    std::string const creator =
        level->m_creatorName.empty() ? "Unknown" : std::string(level->m_creatorName);
    int const pct = resolveLevelPercent(level, level->m_levelID, glm);
    std::string subtitle = "by " + creator + "  •  " + std::to_string(pct) + "%";
    std::string status = level->m_stars > 0
                             ? (std::to_string(level->m_stars) + "★")
                             : (std::to_string(pct) + "%");
    items.push_back({"saved-level-" + std::to_string(i), name, subtitle,
                     std::to_string(i), Action::OpenSavedLevel, status});
  }
  return items;
}

void PSPXMBMenu::openMyLevelsMenu() {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0)
    return;

  if (m_activeCategory != gameIndex) {
    setActiveCategory(gameIndex, false);
    if (m_activeCategory != gameIndex)
      return;
  }

  if (m_gameSubmenu == GameSubmenu::CreatorHub && m_activeItem > 0) {
    m_creatorHubLastIndex = m_activeItem;
  }

  m_localLevels.clear();
  if (auto *llm = LocalLevelManager::sharedState()) {
    if (auto *created = llm->getCreatedLevels(0)) {
      int const count = static_cast<int>(created->count());
      m_localLevels.reserve(count);
      for (int i = 0; i < count; ++i) {
        if (auto *level =
                typeinfo_cast<GJGameLevel *>(created->objectAtIndex(i))) {
          m_localLevels.push_back(level);
        }
      }
    }
  }

  m_gameSubmenu = GameSubmenu::MyLevels;
  m_categories[gameIndex].items = buildMyLevelItems();
  setCategoryLabel(gameIndex, "My Levels");
  int const idx = m_categories[gameIndex].items.size() > 1 ? 1 : 0;
  m_itemIndexByCategory[gameIndex] = idx;
  m_activeItem = idx;
  m_hasTouched = false;
  cancelGesture(this, true);
  rebuildItemVisuals();
  savePersistedState();
}

void PSPXMBMenu::openSavedLevelsMenu() {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0)
    return;

  if (m_activeCategory != gameIndex) {
    setActiveCategory(gameIndex, false);
    if (m_activeCategory != gameIndex)
      return;
  }

  if (m_gameSubmenu == GameSubmenu::CreatorHub && m_activeItem > 0) {
    m_creatorHubLastIndex = m_activeItem;
  }

  m_savedLevels.clear();
  if (auto *glm = GameLevelManager::sharedState()) {
    if (auto *saved = glm->getSavedLevels(false, 0)) {
      int const count = static_cast<int>(saved->count());
      m_savedLevels.reserve(count);
      for (int i = 0; i < count; ++i) {
        if (auto *level =
                typeinfo_cast<GJGameLevel *>(saved->objectAtIndex(i))) {
          m_savedLevels.push_back(level);
        }
      }
    }
  }

  m_gameSubmenu = GameSubmenu::SavedLevels;
  m_categories[gameIndex].items = buildSavedLevelItems();
  setCategoryLabel(gameIndex, "Saved Levels");
  int const idx = m_categories[gameIndex].items.size() > 1 ? 1 : 0;
  m_itemIndexByCategory[gameIndex] = idx;
  m_activeItem = idx;
  m_hasTouched = false;
  cancelGesture(this, true);
  rebuildItemVisuals();
  savePersistedState();
}

void PSPXMBMenu::openModToolsMenu() {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || m_modToolsItems.size() <= 1)
    return;

  if (m_activeCategory != gameIndex) {
    setActiveCategory(gameIndex, false);
    if (m_activeCategory != gameIndex)
      return;
  }

  if (m_gameSubmenu == GameSubmenu::CreatorHub && m_activeItem > 0) {
    m_creatorHubLastIndex = m_activeItem;
  }

  m_gameSubmenu = GameSubmenu::ModTools;
  m_categories[gameIndex].items = m_modToolsItems;
  setCategoryLabel(gameIndex, "Mod Tools");
  int const idx =
      std::clamp(m_modToolsLastIndex, 1,
                 static_cast<int>(m_modToolsItems.size()) - 1);
  m_itemIndexByCategory[gameIndex] = idx;
  m_activeItem = idx;
  m_hasTouched = false;
  cancelGesture(this, true);
  rebuildItemVisuals();
  savePersistedState();
}

void PSPXMBMenu::openModRateForLevel(GJGameLevel *level) {
  GJGameLevel *target = level;
  if (!target && m_actionLevel.data()) {
    target = m_actionLevel.data();
  }
  int const levelId =
      target ? static_cast<int>(target->m_levelID) : m_lastModLevelId;
  if (!target && levelId > 0) {
    if (auto *glm = GameLevelManager::sharedState()) {
      target = glm->getSavedLevel(levelId);
    }
  }
  if (!target && levelId > 0) {
    for (auto const &entry : m_onlineLevels) {
      if (entry.data() &&
          static_cast<int>(entry.data()->m_levelID) == levelId) {
        target = entry.data();
        break;
      }
    }
  }

  if (!target || levelId <= 0) {
    if (auto *alert = FLAlertLayer::create(
            "Mod Rate",
            "Select an online level first (or press <cy>R</c> on any online "
            "level row) to open the in-XMB moderator rating menu.",
            "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  m_lastModLevelId = levelId;
  m_lastModLevelPlatformer = target->isPlatformer();
  m_lastModLevelName = std::string(target->m_levelName);

  openModRateMenu(target);
}

namespace {
char const *modFeatureLabel(int feature) {
  switch (feature) {
  case 0:
    return "Rate Only";
  case 1:
    return "Featured";
  case 2:
    return "Epic";
  case 3:
    return "Legendary";
  case 4:
    return "Mythic";
  default:
    return "Rate Only";
  }
}

char const *modDemonDiffLabel(int diff) {
  switch (diff) {
  case 3:
    return "Easy Demon";
  case 4:
    return "Medium Demon";
  case 1:
    return "Hard Demon";
  case 5:
    return "Insane Demon";
  case 6:
    return "Extreme Demon";
  default:
    return "Hard Demon";
  }
}

} // namespace

std::vector<PSPXMBMenu::ItemDef> PSPXMBMenu::buildModRateItems() const {
  std::vector<ItemDef> items;
  std::string const levelName =
      (m_actionLevel.data() && !m_actionLevel.data()->m_levelName.empty())
          ? std::string(m_actionLevel.data()->m_levelName)
          : (m_lastModLevelName.empty() ? "Level" : m_lastModLevelName);
  std::string const role = playerModRoleLabel();

  items.push_back({"mod-rate-back", "Back", "Return without leaving the XMB",
                   "", Action::ModRateBack, "Back"});
  items.push_back(
      {"mod-rate-stars",
       "Stars: " + std::to_string(m_modRateStars) + " Star" +
           (m_modRateStars == 1 ? "" : "s"),
       "Select to cycle 1 to 10 stars", "", Action::ModRateCycleStars,
       std::to_string(m_modRateStars) + "★"});
  items.push_back({"mod-rate-feature",
                   std::string("Feature: ") + modFeatureLabel(m_modRateFeature),
                   "Select to cycle None / Featured / Epic / Legendary / Mythic",
                   "", Action::ModRateCycleFeature,
                   modFeatureLabel(m_modRateFeature)});
  items.push_back({"mod-rate-submit", "Send Star / Feature Rate",
                   "Submit " + std::to_string(m_modRateStars) + "★ " +
                       modFeatureLabel(m_modRateFeature) + " for " + levelName,
                   "", Action::ModRateSubmit, role.empty() ? "Send" : role});
  items.push_back(
      {"mod-rate-demon-diff",
       std::string("Demon: ") + modDemonDiffLabel(m_modRateDemonDiff),
       "Select to cycle demon rating difficulty", "", Action::ModRateCycleDemon,
       modDemonDiffLabel(m_modRateDemonDiff)});
  items.push_back({"mod-rate-submit-demon", "Send Demon Rate",
                   std::string("Rate as ") +
                       modDemonDiffLabel(m_modRateDemonDiff) + " (mod)",
                   "", Action::ModRateSubmitDemon, "Demon"});
  return items;
}

void PSPXMBMenu::rebuildModRateItems(int preserveItem) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || m_gameSubmenu != GameSubmenu::ModRate)
    return;

  m_categories[gameIndex].items = buildModRateItems();
  int const count = static_cast<int>(m_categories[gameIndex].items.size());
  int const target = preserveItem >= 0 ? preserveItem : m_activeItem;
  int const idx = (count > 0) ? std::clamp(target, 0, count - 1) : 0;
  m_itemIndexByCategory[gameIndex] = idx;
  m_activeItem = idx;
  rebuildItemVisuals();
}

void PSPXMBMenu::openModRateMenu(GJGameLevel *level) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || !level)
    return;

  if (m_gameSubmenu != GameSubmenu::ModRate) {
    m_modRateReturnSubmenu = m_gameSubmenu;
  }
  m_actionLevel = level;

  int const currentStars = static_cast<int>(level->m_stars);
  if (currentStars >= 1 && currentStars <= 10) {
    m_modRateStars = currentStars;
  } else if (level->m_starsRequested >= 1 && level->m_starsRequested <= 10) {
    m_modRateStars = level->m_starsRequested;
  } else {
    m_modRateStars = std::clamp(m_modRateStars, 1, 10);
  }

  if (level->m_isEpic >= 1 && level->m_isEpic <= 3) {
    m_modRateFeature = level->m_isEpic + 1;
  } else if (level->m_featured > 0) {
    m_modRateFeature = 1;
  }

  std::string const name =
      level->m_levelName.empty() ? "Mod Rate" : std::string(level->m_levelName);
  m_gameSubmenu = GameSubmenu::ModRate;
  setCategoryLabel(gameIndex, "Rate: " + name);
  m_hasTouched = false;
  cancelGesture(this, true);
  rebuildModRateItems(1);
}

void PSPXMBMenu::closeModRateSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu != GameSubmenu::ModRate)
    return;

  int const gameIndex = categoryIndexById("game");
  GameSubmenu const target = m_modRateReturnSubmenu;
  if (gameIndex < 0) {
    m_gameSubmenu = GameSubmenu::None;
    return;
  }

  if (target == GameSubmenu::LevelActions && m_actionLevel.data()) {
    openLevelActionsMenu(m_actionLevel.data(), m_actionLevelOnlineItemIndex);
    return;
  }

  m_gameSubmenu = target;
  if (target == GameSubmenu::ModTools) {
    m_categories[gameIndex].items = m_modToolsItems;
    setCategoryLabel(gameIndex, "Mod Tools");
    int const idx =
        std::clamp(m_modToolsLastIndex, 0,
                   std::max(0, static_cast<int>(m_modToolsItems.size()) - 1));
    m_itemIndexByCategory[gameIndex] = idx;
    m_activeItem = idx;
  } else if (target == GameSubmenu::OnlineLevels) {
    m_categories[gameIndex].items = buildOnlineLevelItems();
    setCategoryLabel(gameIndex, formatOnlineCategoryLabel());
  } else if (target == GameSubmenu::SavedLevels) {
    m_categories[gameIndex].items = buildSavedLevelItems();
    setCategoryLabel(gameIndex, "Saved Levels");
  } else {
    m_categories[gameIndex].items = m_gameItems;
    setCategoryLabel(gameIndex, "Game");
  }

  if (refreshVisuals && m_activeCategory == gameIndex) {
    m_hasTouched = false;
    cancelGesture(this, true);
    rebuildItemVisuals();
  }
}

void PSPXMBMenu::submitModRate(bool demonMode) {
  GJGameLevel *level = m_actionLevel.data();
  int const levelId =
      level ? static_cast<int>(level->m_levelID) : m_lastModLevelId;
  auto *glm = GameLevelManager::sharedState();
  if (!glm || levelId <= 0) {
    if (auto *alert = FLAlertLayer::create(
            "Mod Rate", "Could not submit rating: missing level ID.", "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  if (demonMode) {
    bool const ok = glm->rateDemon(levelId, m_modRateDemonDiff, true);
    std::string const body =
        ok ? ("Sent demon rate request: <cy>" +
              std::string(modDemonDiffLabel(m_modRateDemonDiff)) +
              "</c> for level ID " + std::to_string(levelId) + ".")
           : "The server did not accept the demon rate request right now.";
    if (auto *alert = FLAlertLayer::create("Mod Demon Rate", body, "OK")) {
      beginModal(alert);
      alert->show();
    }
    return;
  }

  bool const ok =
      glm->suggestLevelStars(levelId, m_modRateStars, m_modRateFeature, false,
                             0);
  std::string const body =
      ok ? ("Sent rate request: <cy>" + std::to_string(m_modRateStars) +
            " Stars</c> (" + std::string(modFeatureLabel(m_modRateFeature)) +
            ") for level ID " + std::to_string(levelId) + ".")
         : "The server did not accept the rate request right now.";
  if (auto *alert = FLAlertLayer::create("Mod Rate", body, "OK")) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::showLevelInfoPopup(GJGameLevel *level) {
  if (!level)
    return;

  std::string const name =
      level->m_levelName.empty() ? "Unnamed" : std::string(level->m_levelName);
  std::string const creator = level->m_creatorName.empty()
                                  ? "Unknown"
                                  : std::string(level->m_creatorName);
  int const levelId = static_cast<int>(level->m_levelID);
  int const stars = static_cast<int>(level->m_stars);
  int const objs = static_cast<int>(level->m_objectCount);
  int const pct = resolveLevelPercent(level, levelId,
                                      GameLevelManager::sharedState());

  std::string rating = "Unrated";
  if (stars > 0) {
    rating = std::to_string(stars) + " Stars";
    if (level->m_isEpic == 3) {
      rating += " (Mythic)";
    } else if (level->m_isEpic == 2) {
      rating += " (Legendary)";
    } else if (level->m_isEpic == 1) {
      rating += " (Epic)";
    } else if (level->m_featured > 0) {
      rating += " (Featured)";
    }
  } else if (level->m_starsRequested > 0) {
    rating = "Requested: " + std::to_string(level->m_starsRequested) + " Stars";
  }

  std::string desc = level->getUnpackedLevelDescription();
  if (desc.empty()) {
    desc = "(No description)";
  } else if (desc.size() > 140) {
    desc = desc.substr(0, 137) + "...";
  }

  std::string const body =
      "<cy>By:</c> " + creator + "   <cy>ID:</c> " + std::to_string(levelId) +
      "\n<cy>Rating:</c> " + rating +
      "\n<cy>Length:</c> " + std::string(levelLengthLabel(level->m_levelLength)) +
      "   <cy>Objects:</c> " + formatExactCount(objs) +
      "\n<cy>Downloads:</c> " + formatCompactCount(level->m_downloads) +
      "   <cy>Likes:</c> " + formatCompactCount(level->m_likes) +
      "\n<cy>Best:</c> " + std::to_string(pct) + "%" +
      "   <cy>Song ID:</c> " +
      (level->m_songID > 0 ? std::to_string(level->m_songID) : "Official") +
      "\n\n" + desc;

  if (auto *alert = FLAlertLayer::create(name.c_str(), body, "OK")) {
    beginModal(alert);
    alert->show();
  }
}

void PSPXMBMenu::openModOption(std::string_view optionId) {
  if (optionId == "rate-last") {
    openModRateForLevel(nullptr);
    return;
  }
  if (optionId == "sent") {
    openOnlineLevelsTab("sent", "Sent Queue", SearchType::Sent,
                        GameSubmenu::ModTools);
    return;
  }
  if (optionId == "sends") {
    openOnlineLevelsTab("sends", "Sends", SearchType::Sends,
                        GameSubmenu::ModTools);
    return;
  }
  if (optionId == "recent") {
    openOnlineLevelsTab("recent", "Recent", SearchType::Recent,
                        GameSubmenu::ModTools);
    return;
  }
  if (optionId == "magic") {
    openOnlineLevelsTab("magic", "Magic", SearchType::Magic,
                        GameSubmenu::ModTools);
    return;
  }
  if (optionId == "reported") {
    openOnlineLevelsTab("reported", "Reported", SearchType::Reported,
                        GameSubmenu::ModTools);
    return;
  }
  changeToScene(CreatorLayer::scene());
}

void PSPXMBMenu::createNewLocalLevel() {
  auto *glm = GameLevelManager::sharedState();
  if (!glm)
    return;
  GJGameLevel *level = glm->createNewLevel();
  if (!level)
    return;
  changeToScene(EditLevelLayer::scene(level));
}

void PSPXMBMenu::openLocalLevelByIndex(int index) {
  if (index < 0)
    return;
  if (index >= static_cast<int>(m_localLevels.size())) {
    auto *llm = LocalLevelManager::sharedState();
    auto *created = llm ? llm->getCreatedLevels(0) : nullptr;
    if (!created || index >= static_cast<int>(created->count()))
      return;
    if (auto *level =
            typeinfo_cast<GJGameLevel *>(created->objectAtIndex(index))) {
      changeToScene(EditLevelLayer::scene(level));
    }
    return;
  }
  if (GJGameLevel *level = m_localLevels[index].data()) {
    changeToScene(EditLevelLayer::scene(level));
  }
}

void PSPXMBMenu::openSavedLevelByIndex(int index) {
  if (index < 0)
    return;
  GJGameLevel *level = nullptr;
  if (index < static_cast<int>(m_savedLevels.size())) {
    level = m_savedLevels[index].data();
  } else if (auto *glm = GameLevelManager::sharedState()) {
    if (auto *saved = glm->getSavedLevels(false, 0)) {
      if (index < static_cast<int>(saved->count())) {
        level = typeinfo_cast<GJGameLevel *>(saved->objectAtIndex(index));
      }
    }
  }
  if (!level)
    return;
  int const levelId = static_cast<int>(level->m_levelID);
  if (levelId > 0) {
    m_lastModLevelId = levelId;
    m_lastModLevelPlatformer = level->isPlatformer();
    m_lastModLevelName = std::string(level->m_levelName);
  }
  if (isPlayerModerator()) {
    openLevelActionsMenu(level, m_activeItem);
    return;
  }
  changeToScene(LevelInfoLayer::scene(level, false));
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
                                     SearchType searchType,
                                     GameSubmenu returnSubmenu) {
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
  } else if (m_gameSubmenu == GameSubmenu::CreatorHub && m_activeItem > 0) {
    m_creatorHubLastIndex = m_activeItem;
  } else if (m_gameSubmenu == GameSubmenu::ModTools && m_activeItem > 0) {
    m_modToolsLastIndex = m_activeItem;
  }

  m_pendingRestoreOnlineItemIndex = -1;
  m_needsDeferredOnlineFetch = false;

  m_gameSubmenu = GameSubmenu::OnlineLevels;
  m_onlineTabId = std::string(tabId);
  m_onlineTabLabel = std::string(tabLabel);
  if (returnSubmenu == GameSubmenu::ModTools) {
    m_onlineTabReturnSubmenu = GameSubmenu::ModTools;
    m_onlineTabReturnId = "mod-" + m_onlineTabId;
  } else if (returnSubmenu == GameSubmenu::CreatorHub) {
    m_onlineTabReturnSubmenu = GameSubmenu::CreatorHub;
    m_onlineTabReturnId = "creator-" + m_onlineTabId;
  } else {
    m_onlineTabReturnSubmenu = GameSubmenu::SearchOnline;
    m_onlineTabReturnId = "search-" + m_onlineTabId;
  }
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
  GameSubmenu const targetSubmenu = m_onlineTabReturnSubmenu;
  int returnIndex = 0;
  if (targetSubmenu == GameSubmenu::ModTools) {
    returnIndex = returnId.empty() ? m_modToolsLastIndex
                                   : modToolsItemIndexById(returnId);
  } else if (targetSubmenu == GameSubmenu::CreatorHub) {
    returnIndex = returnId.empty() ? m_creatorHubLastIndex
                                   : creatorHubItemIndexById(returnId);
  } else {
    returnIndex = returnId.empty() ? m_searchOnlineLastIndex
                                   : searchOnlineItemIndexById(returnId);
  }

  m_gameSubmenu = targetSubmenu;
  m_onlineTabId.clear();
  m_onlineTabLabel.clear();
  m_onlineTabReturnId.clear();
  m_onlineTabReturnSubmenu = GameSubmenu::SearchOnline;
  m_onlineLevels.clear();
  m_onlineError.clear();
  m_lastLoadedSearchKey.clear();
  if (targetSubmenu == GameSubmenu::ModTools) {
    m_modToolsLastIndex = returnIndex;
    m_categories[gameIndex].items = m_modToolsItems;
    m_itemIndexByCategory[gameIndex] = returnIndex;
    setCategoryLabel(gameIndex, "Mod Tools");
  } else if (targetSubmenu == GameSubmenu::CreatorHub) {
    m_creatorHubLastIndex = returnIndex;
    m_categories[gameIndex].items = m_creatorHubItems;
    m_itemIndexByCategory[gameIndex] = returnIndex;
    setCategoryLabel(gameIndex, "Creator Hub");
  } else {
    m_searchOnlineLastIndex = returnIndex;
    m_categories[gameIndex].items = m_searchOnlineItems;
    m_itemIndexByCategory[gameIndex] = returnIndex;
    setCategoryLabel(gameIndex, "Search Online");
  }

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

  std::string const backText =
      (m_onlineTabReturnSubmenu == GameSubmenu::ModTools)
          ? "Return to Mod Tools"
          : (m_onlineTabReturnSubmenu == GameSubmenu::CreatorHub
                 ? "Return to Creator Hub"
                 : "Return to Search Online");
  items.push_back({"back-to-search-online", "Back", backText, "",
                   Action::BackToSearchOnline, backText});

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

void PSPXMBMenu::openLevelActionsMenu(GJGameLevel *level, int onlineItemIndex) {
  int const gameIndex = categoryIndexById("game");
  if (gameIndex < 0 || !level)
    return;

  m_actionLevel = level;
  m_actionLevelOnlineItemIndex = onlineItemIndex;
  m_actionReturnSubmenu = m_gameSubmenu;

  std::string const name =
      level->m_levelName.empty() ? "Unnamed" : std::string(level->m_levelName);
  std::string const creator =
      level->m_creatorName.empty() ? "Unknown" : std::string(level->m_creatorName);
  std::string const role = playerModRoleLabel();

  std::vector<ItemDef> items;
  items.push_back({"level-action-back", "Back", "Return to level list", "",
                   Action::LevelActionBack, "Back"});
  items.push_back({"level-action-play", "Play",
                   "Boot " + name + " by " + creator, "",
                   Action::LevelActionPlay, "Launch"});
  if (isPlayerModerator()) {
    items.push_back({"level-action-mod-rate", "Mod / Rate",
                     "Open moderator rating & options (" + role + ")", "",
                     Action::LevelActionModRate, role});
  }
  items.push_back({"level-action-info", "Level Info",
                   "Show level stats and description in XMB", "",
                   Action::LevelActionInfo, "Details"});

  m_gameSubmenu = GameSubmenu::LevelActions;
  m_categories[gameIndex].items = std::move(items);
  setCategoryLabel(gameIndex, name);

  m_itemIndexByCategory[gameIndex] = 1;
  m_activeItem = 1;
  m_hasTouched = false;
  cancelGesture(this, true);
  rebuildItemVisuals();
}

void PSPXMBMenu::closeLevelActionsSubmenu(bool refreshVisuals) {
  if (m_gameSubmenu != GameSubmenu::LevelActions)
    return;

  int const gameIndex = categoryIndexById("game");
  GameSubmenu const targetSubmenu = m_actionReturnSubmenu;
  int const returnItemIdx = m_actionLevelOnlineItemIndex;
  m_actionLevel = nullptr;
  m_actionLevelOnlineItemIndex = -1;

  if (gameIndex < 0) {
    m_gameSubmenu = GameSubmenu::None;
    return;
  }

  m_gameSubmenu = targetSubmenu;
  if (targetSubmenu == GameSubmenu::OnlineLevels) {
    m_categories[gameIndex].items = buildOnlineLevelItems();
    setCategoryLabel(gameIndex, formatOnlineCategoryLabel());
  } else if (targetSubmenu == GameSubmenu::SavedLevels) {
    m_categories[gameIndex].items = buildSavedLevelItems();
    setCategoryLabel(gameIndex, "Saved Levels");
  } else {
    m_categories[gameIndex].items = m_gameItems;
    setCategoryLabel(gameIndex, "Game");
  }

  int const count = static_cast<int>(m_categories[gameIndex].items.size());
  int const idx =
      (count > 0) ? std::clamp(returnItemIdx >= 0 ? returnItemIdx : 1, 0,
                               count - 1)
                  : 0;
  m_itemIndexByCategory[gameIndex] = idx;
  if (refreshVisuals && m_activeCategory == gameIndex) {
    m_activeItem = idx;
    m_hasTouched = false;
    cancelGesture(this, true);
    rebuildItemVisuals();
    savePersistedState();
  }
}

void PSPXMBMenu::launchOnlineLevelDirect(GJGameLevel *level) {
  if (m_exiting || m_gameBootActive || !level)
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

void PSPXMBMenu::openOnlineLevel(int index) {
  if (m_exiting || m_gameBootActive)
    return;
  if (index < 0 || index >= static_cast<int>(m_onlineLevels.size()))
    return;

  GJGameLevel *level = m_onlineLevels[index].data();
  if (!level)
    return;

  if (level->m_levelID > 0) {
    m_lastModLevelId = static_cast<int>(level->m_levelID);
    m_lastModLevelPlatformer = level->isPlatformer();
    m_lastModLevelName = std::string(level->m_levelName);
  }

  // Mods & Elder Mods get a Play / Mod sub-UI before booting.
  // Regular players skip straight to booting the level.
  if (isPlayerModerator()) {
    openLevelActionsMenu(level, m_activeItem);
    return;
  }

  launchOnlineLevelDirect(level);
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


} // namespace pspxmb
