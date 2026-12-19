#include <Geode/Geode.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/modify/LoadingLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include "PSPXMBMenu.hpp"

#include <algorithm>
#include <string>

using namespace geode::prelude;

namespace {

constexpr char const *kEntryReplace = "Replace Main Menu";
constexpr char const *kEntryButton = "PSP Button";

constexpr char const *kBlackLoadingId = "psp-xmb-black-loading";
constexpr char const *kBlackHandoffId = "psp-xmb-black-handoff";

std::string currentEntryMode() {
  return Mod::get()->getSettingValue<std::string>("entry-mode");
}

// Older builds ignored entry-mode and always replaced the main menu. The old
// default was "PSP Button", so saved settings from those builds would otherwise
// stop the startup sequence (black loading -> intro -> XMB) from ever running.
// Migrate that stale default exactly once; the button mode can still be chosen
// again in the mod settings afterwards.
void migrateLegacyEntryMode() {
  auto *mod = Mod::get();
  if (mod->getSavedValue<bool>("entry-mode-v2-migrated", false))
    return;

  mod->setSavedValue<bool>("entry-mode-v2-migrated", true);
  if (mod->getSettingValue<std::string>("entry-mode") == kEntryButton) {
    (void)mod->setSettingValue<std::string>("entry-mode", kEntryReplace);
  }
}

bool openPspScene(bool playBoot) {
  auto *scene = pspxmb::PSPXMBMenu::scene(playBoot);
  if (!scene) {
    if (auto *alert =
            FLAlertLayer::create("PSP XMB Menu",
                                 "The PSP XMB scene could not be created. "
                                 "Check the Geode log for details.",
                                 "OK")) {
      alert->show();
    }
    return false;
  }

  auto *director = cocos2d::CCDirector::sharedDirector();
  if (!director) {
    return true;
  }

  if (playBoot) {
    director->replaceScene(scene);
    return true;
  }

  auto *transition = cocos2d::CCTransitionFade::create(0.25f, scene);
  if (transition) {
    director->replaceScene(transition);
  } else {
    director->replaceScene(scene);
  }
  return true;
}

void coverWithBlack(cocos2d::CCLayer *layer, char const *id) {
  if (!layer)
    return;
  if (auto *existing = layer->getChildByID(id)) {
    existing->setZOrder(99999);
    existing->setVisible(true);
    return;
  }

  auto const winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  auto *black = cocos2d::CCLayerColor::create(cocos2d::ccColor4B{0, 0, 0, 255},
                                              winSize.width + 40.0f,
                                              winSize.height + 40.0f);
  if (!black)
    return;

  black->setPosition(cocos2d::CCPoint(-20.0f, -20.0f));
  black->setID(id);
  layer->addChild(black, 99999);
}

void removeBlackCover(cocos2d::CCLayer *layer, char const *id) {
  if (!layer)
    return;
  if (auto *black = layer->getChildByID(id)) {
    black->removeFromParentAndCleanup(true);
  }
}

cocos2d::CCScene *sceneOf(cocos2d::CCNode *node) {
  while (node) {
    if (auto *scene = typeinfo_cast<cocos2d::CCScene *>(node)) {
      return scene;
    }
    node = node->getParent();
  }
  return nullptr;
}

bool isOwnSceneRunning(cocos2d::CCNode *node) {
  auto *director = cocos2d::CCDirector::sharedDirector();
  if (!director || !node)
    return false;
  auto *running = director->getRunningScene();
  auto *ownScene = sceneOf(node);
  return running && ownScene && running == ownScene;
}

void blackOutLoadingLayer(LoadingLayer *layer) {
  if (!layer)
    return;

  // Hide GD's loading logo, background, and progress bar. The opaque cover above
  // them also catches any loading widgets that are added after this hook runs.
  for (auto *node : layer->getChildrenExt()) {
    if (node && node->getID() != kBlackLoadingId) {
      node->setVisible(false);
    }
  }

  coverWithBlack(layer, kBlackLoadingId);
}

} // namespace

$on_mod(Loaded) {
  migrateLegacyEntryMode();
  if (currentEntryMode() == kEntryReplace) {
    // Arm the startup sequence as soon as the mod loads so the first main menu
    // always gets black loading -> intro -> XMB, even if the loading hook's
    // reload flag differs from what we expect.
    pspxmb::markColdBootPending();
  }
}

class $modify(PSPLoadingLayer, LoadingLayer) {
  struct Fields {
    bool blackedOut = false;
  };

  bool init(bool fromReload) {
    if (!LoadingLayer::init(fromReload))
      return false;

    // The startup sequence belongs to Replace Main Menu mode. Only loading
    // screens shown before the startup intro has been consumed are blacked out;
    // later reload loading screens stay ordinary GD loading screens.
    bool const replaceMode = currentEntryMode() == kEntryReplace;

    if (replaceMode && !fromReload) {
      pspxmb::markColdBootPending();
    }

    m_fields->blackedOut =
        replaceMode && pspxmb::isColdBootPending() &&
        Mod::get()->getSettingValue<bool>("black-loading-screen");

    if (m_fields->blackedOut) {
      blackOutLoadingLayer(this);
    }

    return true;
  }

  void onEnter() {
    LoadingLayer::onEnter();
    if (m_fields->blackedOut) {
      blackOutLoadingLayer(this);
    }
  }
};

class $modify(PSPMenuLayer, MenuLayer) {
  struct Fields {
    bool shouldPlayBoot = false;
    bool redirectScheduled = false;
  };

  bool init() {
    if (!MenuLayer::init())
      return false;

    bool const bypassReplace = pspxmb::consumeMainMenuRedirectSuppression();
    bool const coldBootPending = pspxmb::consumeColdBootPending();
    std::string const mode = currentEntryMode();

    if (mode == kEntryReplace) {
      if (!bypassReplace) {
        m_fields->shouldPlayBoot =
            coldBootPending &&
            Mod::get()->getSettingValue<bool>("play-boot-animation");

        // Cover the Geometry Dash menu immediately: the hand-off from the black
        // loading screen to the PSP auto-start must not flash the GD UI.
        coverWithBlack(this, kBlackHandoffId);

        if (m_fields->shouldPlayBoot) {
          if (auto *engine = FMODAudioEngine::sharedEngine()) {
            engine->stopAllMusic(true);
          }
        }

        // GD can create the MenuLayer inside a CCTransitionScene (for example
        // when backing out of LevelSelectLayer). Replacing a running transition
        // with another transition skips the new scene's onEnter and leaves a
        // black screen, so poll until our menu scene is actually the running
        // scene and only then do the hand-off.
        this->schedule(schedule_selector(PSPMenuLayer::redirectToPspScene), 0.0f);
        m_fields->redirectScheduled = true;
      }
      return true;
    }

    if (mode == kEntryButton) {
      addPspButton();
    }

    return true;
  }

  void addPspButton() {
    if (this->getChildByIDRecursive("psp-xmb-button"))
      return;

    auto *menu = typeinfo_cast<cocos2d::CCMenu *>(this->getChildByID("main-menu"));
    auto *playButton = menu ? menu->getChildByID("play-button") : nullptr;
    auto *editorButton = menu ? menu->getChildByID("editor-button") : nullptr;

    cocos2d::CCPoint buttonPos{};
    bool placedInMainMenu = false;
    if (menu && editorButton) {
      if (playButton) {
        // Continue the same direction/step the Play -> Create pair uses.
        cocos2d::CCPoint const step =
            editorButton->getPosition() - playButton->getPosition();
        buttonPos = editorButton->getPosition() + step;
      } else {
        buttonPos = editorButton->getPosition() + cocos2d::CCPoint(0.0f, -60.0f);
      }
      placedInMainMenu = true;
    }

    if (!placedInMainMenu) {
      // Node IDs unavailable: use our own menu and a safe corner position.
      menu = cocos2d::CCMenu::create();
      if (!menu)
        return;
      menu->setPosition(cocos2d::CCPoint(0.0f, 0.0f));
      menu->setID("psp-xmb-fallback-menu");
      this->addChild(menu, 10);

      auto const winSize =
          cocos2d::CCDirector::sharedDirector()->getWinSize();
      buttonPos = cocos2d::CCPoint(70.0f, winSize.height - 70.0f);
    }

    auto *sprite =
        ButtonSprite::create("PSP", "bigFont.fnt", "GJ_button_01.png", 0.8f);
    if (!sprite)
      return;

    auto *button = CCMenuItemSpriteExtra::create(
        sprite, this, menu_selector(PSPMenuLayer::onOpenPsp));
    if (!button)
      return;

    button->setID("psp-xmb-button");
    button->setPosition(buttonPos);
    menu->addChild(button);
  }

  void onOpenPsp(cocos2d::CCObject *) { openPspScene(false); }

  void redirectToPspScene(float) {
    if (!m_fields->redirectScheduled)
      return;

    // Keep waiting while GD's own transition (or some other scene) is still
    // running. Replacing the scene during that time breaks the director state.
    if (!isOwnSceneRunning(this)) {
      return;
    }

    this->unschedule(schedule_selector(PSPMenuLayer::redirectToPspScene));
    m_fields->redirectScheduled = false;

    if (!openPspScene(m_fields->shouldPlayBoot)) {
      // Let the player see the error alert on a usable menu instead of leaving
      // the Geometry Dash menu permanently blacked out.
      removeBlackCover(this, kBlackHandoffId);
    }
  }
};
