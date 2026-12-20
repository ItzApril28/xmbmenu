#include "XMBBootNode.hpp"

#include <Geode/cocos/include/ccMacros.h>
#include <Geode/cocos/platform/CCGL.h>
#include <Geode/cocos/shaders/CCGLProgram.h>
#include <Geode/cocos/shaders/CCShaderCache.h>
#include <Geode/cocos/shaders/ccGLStateCache.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace pspxmb {
namespace {

constexpr float kPspWidth = 480.0f;
constexpr float kPspHeight = 272.0f;
constexpr float kPi = 3.14159265358979323846f;
constexpr char const *kFallbackFont = "chatFont.fnt";

// Node tags inside XMBGameBootNode (keeps XMBBootNode.hpp unchanged)
constexpr int kCustomLogoTag = 0x67626C6F; // 'gblo'
constexpr int kLogoGroupTag = 0x67627073;  // 'gbps'
constexpr int kPspCharTag0 = 0x67626330;   // 'gbc0'
constexpr int kPspCharTag1 = 0x67626331;   // 'gbc1'
constexpr int kPspCharTag2 = 0x67626332;   // 'gbc2'
constexpr int kTmLabelTag = 0x6762746D;    // 'gbtm'
constexpr int kSubLeftTag = 0x6762734C;    // 'gbsL'
constexpr int kSubRightTag = 0x67627352;   // 'gbsR'
constexpr int kSubRTag = 0x67627247;       // 'gbrG'
constexpr int kSubRingTag = 0x67627243;    // 'gbrC'

constexpr float kLogoScaleXFactor = 1.08f;
constexpr float kLogoGapRatio = 0.14f;
constexpr float kRegRingRadius = 4.6f;

float smoothstep(float edge0, float edge1, float x) {
  if (edge1 <= edge0)
    return x >= edge1 ? 1.0f : 0.0f;
  float const t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

struct FloatColor {
  float r;
  float g;
  float b;
};

FloatColor toFloatColor(cocos2d::ccColor3B c) {
  return FloatColor{
      static_cast<float>(c.r) / 255.0f,
      static_cast<float>(c.g) / 255.0f,
      static_cast<float>(c.b) / 255.0f,
  };
}

FloatColor mixColor(FloatColor a, FloatColor b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return FloatColor{
      a.r + (b.r - a.r) * t,
      a.g + (b.g - a.g) * t,
      a.b + (b.b - a.b) * t,
  };
}

struct StreakSpec {
  float offsetY;
  float halfWidth;
  float amp;
  float freq;
  float phase;
  float speed;
  float alpha;
};

constexpr StreakSpec kStreaks[7] = {
    {-0.042f, 0.028f, 0.008f, 1.2f, 0.4f, 0.55f, 0.08f},
    {-0.020f, 0.014f, 0.006f, 1.7f, 1.8f, -0.45f, 0.14f},
    {-0.007f, 0.0045f, 0.004f, 2.1f, 0.9f, 0.65f, 0.24f},
    {0.000f, 0.0030f, 0.003f, 1.5f, -0.6f, 0.40f, 0.34f},
    {0.008f, 0.0055f, 0.004f, 1.9f, 2.5f, -0.58f, 0.22f},
    {0.022f, 0.016f, 0.007f, 1.4f, 1.1f, 0.38f, 0.13f},
    {0.040f, 0.030f, 0.009f, 1.1f, -1.7f, -0.32f, 0.07f},
};

// Converts PerSPire.png's black glyphs into pure-white RGBA pixels while
// preserving the original alpha mask so CCLabelBMFont::setColor tints cleanly.
cocos2d::CCTexture2D *createWhiteMaskTexture(cocos2d::CCTexture2D *origTex) {
  cocos2d::CCImage image;
  bool loaded = false;

  std::string const fullPath =
      cocos2d::CCFileUtils::sharedFileUtils()->fullPathForFilename(
          "PerSPire.png"_spr, false);
  if (!fullPath.empty()) {
    loaded = image.initWithImageFile(fullPath.c_str());
  }
  if (!loaded) {
    std::string const resPath =
        (Mod::get()->getResourcesDir() / "PerSPire.png").string();
    loaded = image.initWithImageFile(resPath.c_str());
  }
  if (!loaded) {
    geode::log::warn(
        "PSP XMB: Could not load PerSPire.png via CCImage to whiten glyphs");
    return nullptr;
  }

  int const w = image.getWidth();
  int const h = image.getHeight();
  unsigned char const *src = image.getData();
  if (w <= 0 || h <= 0 || !src || image.getBitsPerComponent() != 8) {
    geode::log::warn("PSP XMB: Unexpected PerSPire.png format ({}x{}, bpc={})",
                     w, h, image.getBitsPerComponent());
    return nullptr;
  }

  std::size_t const pixelCount =
      static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
  std::vector<unsigned char> whiteRgba(pixelCount * 4, 255);

  if (image.hasAlpha()) {
    for (std::size_t i = 0; i < pixelCount; ++i) {
      whiteRgba[i * 4 + 3] = src[i * 4 + 3];
    }
  } else {
    for (std::size_t i = 0; i < pixelCount; ++i) {
      int const lum =
          (static_cast<int>(src[i * 3 + 0]) + static_cast<int>(src[i * 3 + 1]) +
           static_cast<int>(src[i * 3 + 2])) /
          3;
      whiteRgba[i * 4 + 3] =
          static_cast<unsigned char>(std::clamp(255 - lum, 0, 255));
    }
  }

  cocos2d::CCSize const contentSize =
      origTex ? origTex->getContentSize()
              : cocos2d::CCSize(static_cast<float>(w), static_cast<float>(h));

  auto *tex = new cocos2d::CCTexture2D();
  if (!tex->initWithData(whiteRgba.data(),
                         cocos2d::kCCTexture2DPixelFormat_RGBA8888,
                         static_cast<unsigned int>(w),
                         static_cast<unsigned int>(h), contentSize)) {
    delete tex;
    geode::log::warn(
        "PSP XMB: CCTexture2D::initWithData failed for white PerSPire mask");
    return nullptr;
  }

  tex->setAntiAliasTexParameters();
  tex->autorelease();
  return tex;
}

} // namespace

XMBBootNode *XMBBootNode::create(XMBAssetLoader *loader,
                                 std::string const &bootText,
                                 ThemeColors const &colors) {
  auto *node = new XMBBootNode();
  if (node->init(loader, bootText, colors)) {
    node->autorelease();
    return node;
  }
  delete node;
  return nullptr;
}

bool XMBBootNode::init(XMBAssetLoader *loader, std::string const &bootText,
                       ThemeColors const &colors) {
  if (!cocos2d::CCNode::init())
    return false;

  auto const winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  this->setContentSize(winSize);
  this->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
  this->setPosition(cocos2d::CCPoint(0.0f, 0.0f));

  m_fitScale =
      std::max(0.01f, std::min(std::max(1.0f, winSize.width) / kPspWidth,
                               std::max(1.0f, winSize.height) / kPspHeight));
  m_colors = colors;

  auto *shader = cocos2d::CCShaderCache::sharedShaderCache()->programForKey(
      kCCShader_PositionColor);
  if (shader) {
    this->setShaderProgram(shader);
    m_shaderReady = true;
  } else {
    geode::log::warn(
        "PSP XMB: ShaderPositionColor unavailable for boot overlay");
  }

  buildLogoNode(loader, bootText);
  setElapsed(0.0f);
  return true;
}

XMBBootNode::~XMBBootNode() {
  if (m_vbo != 0) {
    glDeleteBuffers(1, &m_vbo);
    m_vbo = 0;
  }
}

void XMBBootNode::buildLogoNode(XMBAssetLoader *loader,
                                std::string const &bootText) {
  auto const winSize = this->getContentSize();
  cocos2d::CCPoint const center(winSize.width * 0.5f, winSize.height * 0.5f);

  if (loader) {
    if (auto *sprite = loader->createUiSprite("boot_logo")) {
      cocos2d::CCSize const size = sprite->getContentSize();
      if (size.width > 0.5f && size.height > 0.5f) {
        float const maxW = 280.0f * m_fitScale;
        float const maxH = 60.0f * m_fitScale;
        sprite->setScale(std::min(maxW / size.width, maxH / size.height));
      }
      sprite->setPosition(center);
      sprite->setOpacity(0);
      this->addChild(sprite, 10);
      m_logoSprite = sprite;
      return;
    }
  }

  if (bootText.empty())
    return;

  std::string const primaryFont =
      loader ? loader->fontName() : std::string(kFallbackFont);
  auto makeLabel = [&](cocos2d::ccColor3B color) -> cocos2d::CCLabelBMFont * {
    auto *label =
        cocos2d::CCLabelBMFont::create(bootText.c_str(), primaryFont.c_str());
    if (label && primaryFont != kFallbackFont &&
        label->getContentSize().width <= 0.5f) {
      label = nullptr;
    }
    if (!label) {
      label = cocos2d::CCLabelBMFont::create(bootText.c_str(), kFallbackFont);
    }
    if (!label)
      return nullptr;

    cocos2d::CCSize const raw = label->getContentSize();
    float const rawH = raw.height > 0.5f ? raw.height : 1.0f;
    float scale = (12.0f * m_fitScale) / rawH;
    float const maxW = 270.0f * m_fitScale;
    if (raw.width > 0.5f && raw.width * scale > maxW) {
      scale = maxW / raw.width;
    }
    label->setScale(std::max(scale, 0.0001f));
    label->setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
    label->setColor(color);
    label->setOpacity(0);
    return label;
  };

  float const gx = std::max(0.6f, 0.75f * m_fitScale);
  float const gy = std::max(0.4f, 0.45f * m_fitScale);
  cocos2d::CCPoint const offsets[4] = {
      cocos2d::CCPoint(-gx, 0.0f),
      cocos2d::CCPoint(gx, 0.0f),
      cocos2d::CCPoint(0.0f, -gy),
      cocos2d::CCPoint(0.0f, gy),
  };
  for (auto const &offset : offsets) {
    if (auto *halo = makeLabel(cocos2d::ccColor3B{205, 228, 255})) {
      halo->setPosition(
          cocos2d::CCPoint(center.x + offset.x, center.y + offset.y));
      this->addChild(halo, 9);
      m_logoGlow.push_back(halo);
    }
  }

  if (auto *fg = makeLabel(cocos2d::ccColor3B{255, 255, 255})) {
    fg->setPosition(center);
    this->addChild(fg, 10);
    m_logoText = fg;
  }
}

void XMBBootNode::setThemeColors(ThemeColors const &colors) {
  m_colors = colors;
  rebuildMesh();
}

void XMBBootNode::setElapsed(float elapsed) {
  m_elapsed = std::max(0.0f, elapsed);
  updateLogoVisuals();
  rebuildMesh();
}

void XMBBootNode::updateLogoVisuals() {
  float const inFactor = smoothstep(0.05f, 0.48f, m_elapsed);
  float const outFactor = 1.0f - smoothstep(1.55f, 2.12f, m_elapsed);
  float const alpha = inFactor * outFactor;

  bool const visible = alpha > 0.005f;
  GLubyte const fgOpacity = static_cast<GLubyte>(std::lround(alpha * 255.0f));
  GLubyte const glowOpacity = static_cast<GLubyte>(std::lround(alpha * 42.0f));

  if (m_logoSprite) {
    m_logoSprite->setVisible(visible);
    m_logoSprite->setOpacity(fgOpacity);
  }
  if (m_logoText) {
    m_logoText->setVisible(visible);
    m_logoText->setOpacity(fgOpacity);
  }
  for (auto *halo : m_logoGlow) {
    if (halo) {
      halo->setVisible(visible);
      halo->setOpacity(glowOpacity);
    }
  }
}

void XMBBootNode::rebuildMesh() {
  auto const size = this->getContentSize();
  float const width = std::max(1.0f, size.width);
  float const height = std::max(1.0f, size.height);
  float const pad = 4.0f;

  m_vertices.clear();
  m_batches.clear();

  std::vector<Vertex> normalTris;
  std::vector<Vertex> addTris;

  auto emitQuad = [](std::vector<Vertex> &out, Vertex const &v00,
                     Vertex const &v01, Vertex const &v10, Vertex const &v11) {
    out.push_back(v00);
    out.push_back(v01);
    out.push_back(v10);
    out.push_back(v01);
    out.push_back(v11);
    out.push_back(v10);
  };

  float const blackAlpha = 1.0f - smoothstep(2.15f, 3.25f, m_elapsed);
  if (blackAlpha > 0.002f) {
    emitQuad(normalTris, Vertex{-pad, -pad, 0.0f, 0.0f, 0.0f, blackAlpha},
             Vertex{-pad, height + pad, 0.0f, 0.0f, 0.0f, blackAlpha},
             Vertex{width + pad, -pad, 0.0f, 0.0f, 0.0f, blackAlpha},
             Vertex{width + pad, height + pad, 0.0f, 0.0f, 0.0f, blackAlpha});
  }

  float const glowIn = smoothstep(0.65f, 2.15f, m_elapsed);
  float const glowOut = 1.0f - smoothstep(2.15f, 3.15f, m_elapsed);
  float const bottomGlowAlpha = 0.48f * glowIn * glowOut;
  if (bottomGlowAlpha > 0.002f) {
    FloatColor const deepCol = mixColor(toFloatColor(m_colors.top),
                                        toFloatColor(m_colors.base), 0.38f);
    FloatColor const midCol =
        mixColor(deepCol, toFloatColor(m_colors.accent), 0.25f);
    float const h1 = height * 0.16f;
    float const h2 = height * 0.44f;

    emitQuad(normalTris,
             Vertex{-pad, -pad, midCol.r, midCol.g, midCol.b, bottomGlowAlpha},
             Vertex{-pad, h1, deepCol.r, deepCol.g, deepCol.b,
                    bottomGlowAlpha * 0.45f},
             Vertex{width + pad, -pad, midCol.r, midCol.g, midCol.b,
                    bottomGlowAlpha},
             Vertex{width + pad, h1, deepCol.r, deepCol.g, deepCol.b,
                    bottomGlowAlpha * 0.45f});
    emitQuad(normalTris,
             Vertex{-pad, h1, deepCol.r, deepCol.g, deepCol.b,
                    bottomGlowAlpha * 0.45f},
             Vertex{-pad, h2, deepCol.r, deepCol.g, deepCol.b, 0.0f},
             Vertex{width + pad, h1, deepCol.r, deepCol.g, deepCol.b,
                    bottomGlowAlpha * 0.45f},
             Vertex{width + pad, h2, deepCol.r, deepCol.g, deepCol.b, 0.0f});
  }

  float const streakIn = smoothstep(0.0f, 0.35f, m_elapsed);
  float const streakOut = 1.0f - smoothstep(2.20f, 3.10f, m_elapsed);
  float const streakAlpha = streakIn * streakOut;
  if (streakAlpha > 0.002f) {
    float const blueMix = smoothstep(1.45f, 2.15f, m_elapsed);
    float const spread = 1.0f + 0.55f * smoothstep(2.15f, 3.05f, m_elapsed);

    FloatColor const silverWhite{0.94f, 0.96f, 1.00f};
    FloatColor const cyanBlue = mixColor(toFloatColor(m_colors.base),
                                         toFloatColor(m_colors.accent), 0.55f);
    FloatColor const streakColor = mixColor(silverWhite, cyanBlue, blueMix);

    int const segments = 64;
    for (auto const &spec : kStreaks) {
      for (int i = 0; i < segments; ++i) {
        float const u0 = static_cast<float>(i) / static_cast<float>(segments);
        float const u1 =
            static_cast<float>(i + 1) / static_cast<float>(segments);
        float const x0 = -pad + u0 * (width + pad * 2.0f);
        float const x1 = -pad + u1 * (width + pad * 2.0f);

        auto evalY = [&](float u) {
          float const wave = std::sin(u * spec.freq * kPi + spec.phase +
                                      m_elapsed * spec.speed);
          return height * (0.50f + spec.offsetY * spread + spec.amp * wave);
        };
        auto evalA = [&](float u) {
          float const shimmer =
              0.78f +
              0.22f * std::sin(u * 2.5f * kPi - m_elapsed * 1.4f + spec.phase);
          return spec.alpha * streakAlpha * shimmer;
        };

        float const y0 = evalY(u0);
        float const y1 = evalY(u1);
        float const a0 = evalA(u0);
        float const a1 = evalA(u1);
        float const halfH =
            std::max(1.0f, height * spec.halfWidth * (0.85f + 0.35f * spread));

        emitQuad(
            addTris,
            Vertex{x0, y0 - halfH, streakColor.r, streakColor.g, streakColor.b,
                   0.0f},
            Vertex{x0, y0, streakColor.r, streakColor.g, streakColor.b, a0},
            Vertex{x1, y1 - halfH, streakColor.r, streakColor.g, streakColor.b,
                   0.0f},
            Vertex{x1, y1, streakColor.r, streakColor.g, streakColor.b, a1});
        emitQuad(
            addTris,
            Vertex{x0, y0, streakColor.r, streakColor.g, streakColor.b, a0},
            Vertex{x0, y0 + halfH, streakColor.r, streakColor.g, streakColor.b,
                   0.0f},
            Vertex{x1, y1, streakColor.r, streakColor.g, streakColor.b, a1},
            Vertex{x1, y1 + halfH, streakColor.r, streakColor.g, streakColor.b,
                   0.0f});
      }
    }
  }

  float const bloomIn = smoothstep(2.10f, 2.75f, m_elapsed);
  float const bloomOut = 1.0f - smoothstep(2.75f, 3.55f, m_elapsed);
  float const bloomAlpha = 0.30f * bloomIn * bloomOut;
  if (bloomAlpha > 0.002f) {
    FloatColor const brightCol = mixColor(toFloatColor(m_colors.waveA),
                                          FloatColor{1.0f, 1.0f, 1.0f}, 0.35f);
    int const segments = 48;
    for (int i = 0; i < segments; ++i) {
      float const u0 = static_cast<float>(i) / static_cast<float>(segments);
      float const u1 = static_cast<float>(i + 1) / static_cast<float>(segments);
      float const x0 = -pad + u0 * (width + pad * 2.0f);
      float const x1 = -pad + u1 * (width + pad * 2.0f);

      auto crest = [&](float u) {
        return height * (0.45f - 0.14f * u + 0.035f * std::sin(u * kPi));
      };
      float const c0 = crest(u0);
      float const c1 = crest(u1);

      emitQuad(
          addTris,
          Vertex{x0, -pad, brightCol.r, brightCol.g, brightCol.b, bloomAlpha},
          Vertex{x0, c0, brightCol.r, brightCol.g, brightCol.b,
                 bloomAlpha * 0.62f},
          Vertex{x1, -pad, brightCol.r, brightCol.g, brightCol.b, bloomAlpha},
          Vertex{x1, c1, brightCol.r, brightCol.g, brightCol.b,
                 bloomAlpha * 0.62f});
      emitQuad(addTris,
               Vertex{x0, c0, brightCol.r, brightCol.g, brightCol.b,
                      bloomAlpha * 0.62f},
               Vertex{x0, c0 + height * 0.035f, brightCol.r, brightCol.g,
                      brightCol.b, 0.0f},
               Vertex{x1, c1, brightCol.r, brightCol.g, brightCol.b,
                      bloomAlpha * 0.62f},
               Vertex{x1, c1 + height * 0.035f, brightCol.r, brightCol.g,
                      brightCol.b, 0.0f});
    }
  }

  auto appendBatch = [&](std::vector<Vertex> const &src, bool additive) {
    if (src.empty())
      return;
    Batch batch;
    batch.first = static_cast<GLint>(m_vertices.size());
    batch.count = static_cast<GLsizei>(src.size());
    batch.additive = additive;
    m_vertices.insert(m_vertices.end(), src.begin(), src.end());
    m_batches.push_back(batch);
  };

  appendBatch(normalTris, false);
  appendBatch(addTris, true);
}

void XMBBootNode::draw() {
  if (!m_shaderReady || m_vertices.empty() || m_batches.empty())
    return;

  CC_NODE_DRAW_SETUP();

  ccGLBindVAO(0);
  ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position |
                          kCCVertexAttribFlag_Color);

  bool usingVbo = false;
  if (m_vbo == 0) {
    glGenBuffers(1, &m_vbo);
  }
  if (m_vbo != 0) {
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    std::size_t const bytes = m_vertices.size() * sizeof(Vertex);
    if (static_cast<GLsizeiptr>(bytes) > 0) {
      glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes),
                   m_vertices.data(), GL_DYNAMIC_DRAW);
      usingVbo = true;
    }
  }
  if (!usingVbo) {
    glBindBuffer(GL_ARRAY_BUFFER, 0);
  }

  auto const setAttributes = [&](Vertex const *base, bool vboMode) {
    auto attributePointer = [&](std::size_t offset) -> void const * {
      if (vboMode)
        return reinterpret_cast<void const *>(offset);
      return static_cast<void const *>(reinterpret_cast<uint8_t const *>(base) +
                                       offset);
    };
    glVertexAttribPointer(cocos2d::kCCVertexAttrib_Position, 2, GL_FLOAT,
                          GL_FALSE, sizeof(Vertex),
                          attributePointer(offsetof(Vertex, x)));
    glVertexAttribPointer(cocos2d::kCCVertexAttrib_Color, 4, GL_FLOAT, GL_FALSE,
                          sizeof(Vertex),
                          attributePointer(offsetof(Vertex, r)));
  };

  if (usingVbo) {
    setAttributes(nullptr, true);
  } else {
    setAttributes(m_vertices.data(), false);
  }

  for (auto const &batch : m_batches) {
    if (batch.count <= 0)
      continue;
    if (batch.additive) {
      ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE);
    } else {
      ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glDrawArrays(GL_TRIANGLES, batch.first, batch.count);
  }

  ccGLBlendFunc(CC_BLEND_SRC, CC_BLEND_DST);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// --- PSP GameBoot splash (matched to reference HD GameBoot) -----------------

namespace {

constexpr char const *kGameBootVertShader = R"(
attribute vec4 a_position;
attribute vec2 a_texCoord;
varying vec2 v_uv;

void main() {
    gl_Position = CC_MVPMatrix * a_position;
    v_uv = a_texCoord;
}
)";

// Airy sky-blue/aqua horizon sweep with a bright white wave ridge clearing to
// #FFFFFF.
constexpr char const *kGameBootFragShader = R"(
#ifdef GL_ES
precision mediump float;
#endif

varying vec2 v_uv;
uniform float u_time;
uniform float u_aspect;

void main() {
    float t = u_time;

    float p = clamp(t / 0.62, 0.0, 1.0);
    float ease = 1.0 - pow(max(0.0, 1.0 - p), 2.2);

    float wave = 0.022 * sin(v_uv.x * 3.8 - t * 3.0) + 0.018 * (v_uv.x - 0.5);
    float crestY = mix(0.24, 1.24, ease) + wave;

    vec3 skyTop = vec3(0.46, 0.72, 0.91);
    vec3 skyLow = vec3(0.68, 0.88, 0.98);
    float skyGrad = clamp((v_uv.y - crestY) / 0.22, 0.0, 1.0);
    vec3 upperCol = mix(skyLow, skyTop, skyGrad);

    vec3 aquaBase = vec3(0.73, 0.98, 1.00);
    vec3 aquaGlow = vec3(0.95, 1.00, 1.00);
    vec2 glowDelta = (v_uv - vec2(0.55, 0.34)) * vec2(u_aspect * 0.55, 1.0);
    float lowerBloom = clamp(1.0 - length(glowDelta) * 0.95, 0.0, 1.0);
    vec3 lowerCol = mix(aquaBase, aquaGlow, lowerBloom * 0.72);

    float below = 1.0 - smoothstep(crestY - 0.045, crestY + 0.035, v_uv.y);
    vec3 color = mix(upperCol, lowerCol, below);

    float dc = (v_uv.y - crestY) / 0.065;
    float crestGlow = exp(-dc * dc);
    color = mix(color, vec3(0.96, 1.00, 1.00), crestGlow * 0.92);

    float r1y = 0.44 + ease * 0.55 + 0.045 * sin(v_uv.x * 4.5 + t * 2.2);
    float dr1 = (v_uv.y - r1y) / 0.14;
    float ribbon1 = exp(-dr1 * dr1) * (1.0 - p) * 0.42;
    color = mix(color, vec3(0.86, 0.99, 1.00), ribbon1);

    float r2y = 0.22 + ease * 0.72 + 0.035 * cos(v_uv.x * 3.2 - t * 2.8);
    float dr2 = (v_uv.y - r2y) / 0.18;
    float ribbon2 = exp(-dr2 * dr2) * (1.0 - p) * 0.35;
    color = mix(color, vec3(0.58, 0.87, 0.99), ribbon2);

    float wash = smoothstep(0.24, 0.64, t);
    float bloomWave = smoothstep(0.0, 0.58, p) * 0.35;
    color = mix(color, vec3(1.0), clamp(wash + bloomWave * below, 0.0, 1.0));

    gl_FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
)";

// Screen-space (NDC) highlight sweep layered over the white-converted PerSPire
// mask.
constexpr char const *kMaskTintVertShader = R"(
attribute vec4 a_position;
attribute vec2 a_texCoord;
attribute vec4 a_color;

varying vec4 v_fragmentColor;
varying vec2 v_texCoord;
varying vec2 v_ndcPos;

void main() {
    gl_Position = CC_MVPMatrix * a_position;
    v_fragmentColor = a_color;
    v_texCoord = a_texCoord;
    v_ndcPos = gl_Position.xy / max(gl_Position.w, 0.0001);
}
)";

constexpr char const *kMaskTintFragShader = R"(
#ifdef GL_ES
precision mediump float;
#endif

varying vec4 v_fragmentColor;
varying vec2 v_texCoord;
varying vec2 v_ndcPos;

uniform float u_glintX;
uniform float u_glintStrength;

void main() {
    float mask = texture2D(CC_Texture0, v_texCoord).a;
    float diag = (v_ndcPos.x + v_ndcPos.y * 0.25) - u_glintX;
    float sheen = exp(-(diag * diag) / (0.14 * 0.14)) * u_glintStrength;
    vec3 finalRgb = mix(v_fragmentColor.rgb, vec3(0.95, 0.97, 1.00), sheen * 0.78);
    gl_FragColor = vec4(finalRgb, mask * v_fragmentColor.a);
}
)";

struct GameBootQuadVertex {
  float x, y;
  float u, v;
};

} // namespace

XMBGameBootNode *XMBGameBootNode::create() {
  auto *node = new XMBGameBootNode();
  if (node->init()) {
    node->autorelease();
    return node;
  }
  delete node;
  return nullptr;
}

bool XMBGameBootNode::init() {
  if (!cocos2d::CCNode::init())
    return false;

  m_winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
  m_winSize.width = std::max(1.0f, m_winSize.width);
  m_winSize.height = std::max(1.0f, m_winSize.height);
  this->setContentSize(m_winSize);
  this->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
  this->setPosition(cocos2d::CCPoint(0.0f, 0.0f));
  m_fitScale = std::max(0.01f, std::min(m_winSize.width / kPspWidth,
                                        m_winSize.height / kPspHeight));

  // Fullscreen sky-blue wave wipe -> spotless white backdrop
  auto *program = new cocos2d::CCGLProgram();
  if (program && program->initWithVertexShaderByteArray(kGameBootVertShader,
                                                        kGameBootFragShader)) {
    program->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
    program->addAttribute(kCCAttributeNameTexCoord, kCCVertexAttrib_TexCoords);
    program->link();
    program->updateUniforms();
    program->autorelease();
    this->setShaderProgram(program);
  }

  cocos2d::CCPoint const center(m_winSize.width * 0.5f,
                                m_winSize.height * 0.5f);

  // Prefer custom PNG if present (ui/gameboot_logo.png), else white-masked
  // PerSPire.fnt lockup
  auto *loader = &XMBAssetLoader::get();
  if (auto *sprite =
          loader ? loader->createUiSprite("gameboot_logo") : nullptr) {
    cocos2d::CCSize const size = sprite->getContentSize();
    if (size.width > 0.5f && size.height > 0.5f) {
      float const maxW = 240.0f * m_fitScale;
      float const maxH = 90.0f * m_fitScale;
      sprite->setScale(std::min(maxW / size.width, maxH / size.height));
    }
    sprite->setPosition(center);
    sprite->setOpacity(0);
    sprite->setTag(kCustomLogoTag);
    this->addChild(sprite, 10);
    m_logo = nullptr;
    m_tagline = nullptr;
  } else {
    auto makeFallbackLabel =
        [&](std::string const &text, float targetHeight, float maxWidth,
            cocos2d::ccColor3B color) -> cocos2d::CCLabelBMFont * {
      auto *label = cocos2d::CCLabelBMFont::create(text.c_str(), kFallbackFont);
      if (!label)
        return nullptr;

      cocos2d::CCSize const raw = label->getContentSize();
      float const rawHeight = raw.height > 0.5f ? raw.height : 1.0f;
      float scale = (targetHeight * m_fitScale) / rawHeight;
      if (raw.width > 0.5f) {
        float const maxPixels = maxWidth * m_fitScale;
        if (raw.width * scale > maxPixels) {
          scale = maxPixels / raw.width;
        }
      }
      label->setScale(std::max(scale, 0.0001f));
      label->setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
      label->setColor(color);
      label->setOpacity(0);
      return label;
    };

    cocos2d::ccColor3B const logoGrey{150, 150, 150};
    float const logoY = center.y + 11.0f * m_fitScale;
    float visualHalfW = 99.0f * m_fitScale;
    float renderedInkH = 40.0f * m_fitScale;

    // Build "P", "S", "P" individually so spacing & TM anchor never drift
    auto *charP1 = cocos2d::CCLabelBMFont::create("P", "PerSPire.fnt"_spr);
    auto *charS = cocos2d::CCLabelBMFont::create("S", "PerSPire.fnt"_spr);
    auto *charP2 = cocos2d::CCLabelBMFont::create("P", "PerSPire.fnt"_spr);
    bool const usingPerSpire = charP1 &&
                               charP1->getContentSize().width > 0.5f && charS &&
                               charS->getContentSize().width > 0.5f && charP2 &&
                               charP2->getContentSize().width > 0.5f;

    if (usingPerSpire) {
      auto *whiteTex = createWhiteMaskTexture(charP1->getTexture());

      auto *glintShader = new cocos2d::CCGLProgram();
      bool glintReady = false;
      if (glintShader && glintShader->initWithVertexShaderByteArray(
                             kMaskTintVertShader, kMaskTintFragShader)) {
        glintShader->addAttribute(kCCAttributeNamePosition,
                                  kCCVertexAttrib_Position);
        glintShader->addAttribute(kCCAttributeNameColor, kCCVertexAttrib_Color);
        glintShader->addAttribute(kCCAttributeNameTexCoord,
                                  kCCVertexAttrib_TexCoords);
        if (glintShader->link()) {
          glintShader->updateUniforms();
          glintShader->autorelease();
          glintReady = true;
        }
      }
      if (!glintReady) {
        delete glintShader;
        glintShader = nullptr;
      }

      // Compute scale directly from Cocos2d-x point height (auto-adapts to
      // Low/Med/High textures)
      float const rawH = std::max(1.0f, charP1->getContentSize().height);
      float const wP1 = charP1->getContentSize().width;
      float const wS = charS->getContentSize().width;
      float const wP2 = charP2->getContentSize().width;
      float const rawGap = rawH * kLogoGapRatio;
      float const totalRawW = wP1 + rawGap + wS + rawGap + wP2;

      float baseScale = (56.0f * m_fitScale) / rawH;
      float const maxPixels = 228.0f * m_fitScale;
      if (totalRawW * baseScale * kLogoScaleXFactor > maxPixels) {
        baseScale = maxPixels / (totalRawW * kLogoScaleXFactor);
      }
      baseScale = std::max(baseScale, 0.0001f);

      float const scaleX = baseScale * kLogoScaleXFactor;
      float const scaleY = baseScale;
      float const rW1 = wP1 * scaleX;
      float const rWS = wS * scaleX;
      float const rW2 = wP2 * scaleX;
      float const rGap = rawGap * scaleX;
      float const totalW = rW1 + rGap + rWS + rGap + rW2;

      auto *group = cocos2d::CCNode::create();
      group->setPosition(cocos2d::CCPoint(center.x, logoY));
      group->setTag(kLogoGroupTag);
      this->addChild(group, 3);

      cocos2d::CCLabelBMFont *const glyphs[3] = {charP1, charS, charP2};
      int const tags[3] = {kPspCharTag0, kPspCharTag1, kPspCharTag2};
      float const xs[3] = {
          -totalW * 0.5f + rW1 * 0.5f,
          -totalW * 0.5f + rW1 + rGap + rWS * 0.5f,
          totalW * 0.5f - rW2 * 0.5f,
      };

      for (int i = 0; i < 3; ++i) {
        auto *lbl = glyphs[i];
        if (whiteTex) {
          lbl->setTexture(whiteTex);
          lbl->setOpacityModifyRGB(false);
          lbl->setBlendFunc(
              cocos2d::ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        }
        if (glintShader) {
          lbl->setShaderProgram(glintShader);
        }
        lbl->setAnchorPoint(cocos2d::CCPoint(0.5f, 0.5f));
        lbl->setPosition(cocos2d::CCPoint(xs[i], 0.0f));
        lbl->setScaleX(scaleX);
        lbl->setScaleY(scaleY);
        lbl->setColor(logoGrey);
        lbl->setOpacity(0);
        lbl->setTag(tags[i]);
        group->addChild(lbl, i);
      }

      m_logo = nullptr;
      m_logoBaseScale = baseScale;
      visualHalfW = totalW * 0.5f;
      renderedInkH = rawH * scaleY * 0.71f;
    } else {
      geode::log::error(
          "PSP XMB: Failed to load {}/PerSPire.fnt, falling back to {}",
          Mod::get()->getID(), kFallbackFont);
      if (auto *fallback = makeFallbackLabel("PSP", 56.0f, 228.0f, logoGrey)) {
        fallback->setPosition(cocos2d::CCPoint(center.x, logoY));
        this->addChild(fallback, 3);
        m_logo = fallback;
        m_logoBaseScale = fallback->getScale();
        visualHalfW =
            fallback->getContentSize().width * fallback->getScale() * 0.5f;
        renderedInkH =
            fallback->getContentSize().height * fallback->getScale() * 0.71f;
      }
    }

    // Small "TM" mark snugly beside the lower-right foot of the second "P"
    if (auto *tmLabel = makeFallbackLabel("TM", 7.8f, 32.0f, logoGrey)) {
      tmLabel->setPosition(
          cocos2d::CCPoint(center.x + visualHalfW + 9.0f * m_fitScale,
                           logoY - renderedInkH * 0.42f));
      tmLabel->setTag(kTmLabelTag);
      this->addChild(tmLabel, 4);
    }

    // "PlayStation®Portable" row with procedural ® ring
    cocos2d::ccColor3B const subColor{176, 176, 176};
    auto *leftLabel = makeFallbackLabel("PlayStation", 14.5f, 115.0f, subColor);
    auto *rightLabel = makeFallbackLabel("Portable", 14.5f, 92.0f, subColor);
    auto *rLabel = makeFallbackLabel("R", 6.2f, 12.0f, subColor);
    auto *ring = cocos2d::CCDrawNode::create();

    if (leftLabel && rightLabel && rLabel && ring) {
      float const subY = center.y - 28.0f * m_fitScale;
      float const leftW =
          leftLabel->getContentSize().width * leftLabel->getScale();
      float const rightW =
          rightLabel->getContentSize().width * rightLabel->getScale();
      float const ringDiam = (kRegRingRadius * 2.0f) * m_fitScale;
      float const gap = 2.0f * m_fitScale;
      float const totalW = leftW + gap + ringDiam + gap + rightW;
      float const startX = center.x - totalW * 0.5f;

      leftLabel->setPosition(cocos2d::CCPoint(startX + leftW * 0.5f, subY));
      leftLabel->setTag(kSubLeftTag);
      this->addChild(leftLabel, 4);

      float const rCenterX = startX + leftW + gap + ringDiam * 0.5f;
      float const rCenterY = subY + 0.5f * m_fitScale;
      ring->setPosition(cocos2d::CCPoint(rCenterX, rCenterY));
      ring->setTag(kSubRingTag);
      this->addChild(ring, 4);

      rLabel->setPosition(cocos2d::CCPoint(rCenterX, rCenterY));
      rLabel->setTag(kSubRTag);
      this->addChild(rLabel, 5);

      rightLabel->setPosition(cocos2d::CCPoint(
          startX + leftW + gap + ringDiam + gap + rightW * 0.5f, subY));
      rightLabel->setTag(kSubRightTag);
      this->addChild(rightLabel, 4);

      m_tagline = leftLabel;
      m_taglineBaseScale = leftLabel->getScale();
    } else if (auto *fallbackSub = makeFallbackLabel("PlayStation Portable",
                                                     14.5f, 210.0f, subColor)) {
      fallbackSub->setPosition(
          cocos2d::CCPoint(center.x, center.y - 28.0f * m_fitScale));
      this->addChild(fallbackSub, 4);
      m_tagline = fallbackSub;
      m_taglineBaseScale = fallbackSub->getScale();
    }
  }

  this->scheduleUpdate();
  refreshVisuals();
  return true;
}

void XMBGameBootNode::update(float dt) {
  float const step = std::clamp(dt, 0.0f, 0.1f);
  m_elapsed = std::min(kDuration, m_elapsed + step);
  refreshVisuals();
}

void XMBGameBootNode::drawShine(float, float, float, float) {
  // Specular sweep is driven by kMaskTintFragShader in NDC space.
}

void XMBGameBootNode::refreshVisuals() {
  float const t = m_elapsed;
  float const appear = smoothstep(0.46f, 0.72f, t);
  float const fadeOut = 1.0f - smoothstep(kDuration - 0.22f, kDuration, t);
  float const alpha = appear * fadeOut;
  GLubyte const byteAlpha = static_cast<GLubyte>(std::lround(255.0f * alpha));
  bool const visible = alpha > 0.004f;

  if (auto *customLogo = this->getChildByTag(kCustomLogoTag)) {
    if (auto *spr = typeinfo_cast<cocos2d::CCSprite *>(customLogo)) {
      spr->setOpacity(byteAlpha);
      spr->setVisible(visible);
    }
  }

  if (auto *group = this->getChildByTag(kLogoGroupTag)) {
    float const settle = 1.025f - 0.025f * appear;
    group->setVisible(visible);
    group->setScale(settle);

    float glintX = -1.5f;
    float glintStrength = 0.0f;
    if (t > 0.70f && t < 1.48f) {
      float const u = (t - 0.70f) / 0.78f;
      glintX = -0.60f + u * 1.20f;
      glintStrength = std::sin(u * kPi);
    }

    bool shaderUpdated = false;
    int const tags[3] = {kPspCharTag0, kPspCharTag1, kPspCharTag2};
    for (int tag : tags) {
      if (auto *lbl = typeinfo_cast<cocos2d::CCLabelBMFont *>(
              group->getChildByTag(tag))) {
        lbl->setOpacity(byteAlpha);
        lbl->setVisible(visible);
        if (!shaderUpdated) {
          if (auto *shader = lbl->getShaderProgram()) {
            shader->use();
            GLint const xLoc =
                glGetUniformLocation(shader->getProgram(), "u_glintX");
            GLint const sLoc =
                glGetUniformLocation(shader->getProgram(), "u_glintStrength");
            if (xLoc >= 0)
              glUniform1f(xLoc, glintX);
            if (sLoc >= 0)
              glUniform1f(sLoc, glintStrength);
          }
          shaderUpdated = true;
        }
      }
    }
  } else if (m_logo) {
    float const settle = 1.025f - 0.025f * appear;
    m_logo->setOpacity(byteAlpha);
    m_logo->setVisible(visible);
    m_logo->setScale(m_logoBaseScale * settle);
  }

  auto applyLabelOpacity = [&](int tag, GLubyte op, bool vis) {
    if (auto *node = this->getChildByTag(tag)) {
      if (auto *lbl = typeinfo_cast<cocos2d::CCLabelBMFont *>(node)) {
        lbl->setOpacity(op);
        lbl->setVisible(vis);
      }
    }
  };

  applyLabelOpacity(kTmLabelTag, byteAlpha, visible);

  float const subAlpha = smoothstep(0.50f, 0.76f, t) * fadeOut;
  GLubyte const subByte = static_cast<GLubyte>(std::lround(255.0f * subAlpha));
  bool const subVisible = subAlpha > 0.004f;

  if (this->getChildByTag(kSubLeftTag)) {
    applyLabelOpacity(kSubLeftTag, subByte, subVisible);
    applyLabelOpacity(kSubRightTag, subByte, subVisible);
    applyLabelOpacity(kSubRTag, subByte, subVisible);
  } else if (m_tagline) {
    m_tagline->setOpacity(subByte);
    m_tagline->setVisible(subVisible);
    m_tagline->setScale(m_taglineBaseScale);
  }

  if (auto *ringNode = this->getChildByTag(kSubRingTag)) {
    if (auto *ring = typeinfo_cast<cocos2d::CCDrawNode *>(ringNode)) {
      ring->clear();
      ring->setVisible(subVisible);
      if (subVisible) {
        float const c = 176.0f / 255.0f;
        ring->drawCircle(cocos2d::CCPoint(0.0f, 0.0f),
                         std::max(1.0f, kRegRingRadius * m_fitScale),
                         cocos2d::ccColor4F{0.0f, 0.0f, 0.0f, 0.0f},
                         std::max(0.5f, 0.65f * m_fitScale),
                         cocos2d::ccColor4F{c, c, c, subAlpha}, 24);
      }
    }
  }
}

void XMBGameBootNode::draw() {
  auto *program = this->getShaderProgram();
  if (!program)
    return;

  program->use();
  program->setUniformsForBuiltins();

  GLint const timeLoc = glGetUniformLocation(program->getProgram(), "u_time");
  GLint const aspectLoc =
      glGetUniformLocation(program->getProgram(), "u_aspect");
  if (timeLoc >= 0)
    glUniform1f(timeLoc, m_elapsed);
  if (aspectLoc >= 0)
    glUniform1f(aspectLoc, m_winSize.width / std::max(1.0f, m_winSize.height));

  GameBootQuadVertex const verts[4] = {
      {0.0f, 0.0f, 0.0f, 0.0f},
      {m_winSize.width, 0.0f, 1.0f, 0.0f},
      {0.0f, m_winSize.height, 0.0f, 1.0f},
      {m_winSize.width, m_winSize.height, 1.0f, 1.0f},
  };

  ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  ccGLBindVAO(0);
  ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position |
                          kCCVertexAttribFlag_TexCoords);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE,
                        sizeof(GameBootQuadVertex), &verts[0].x);
  glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE,
                        sizeof(GameBootQuadVertex), &verts[0].u);

  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  ccGLBlendFunc(CC_BLEND_SRC, CC_BLEND_DST);
}

} // namespace pspxmb