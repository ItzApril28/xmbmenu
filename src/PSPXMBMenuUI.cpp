#include "PSPXMBMenuInternal.hpp"

using namespace geode::prelude;
using namespace pspxmb::detail;

namespace pspxmb {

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


} // namespace pspxmb
