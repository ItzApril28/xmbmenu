#include "XMBWaveNode.hpp"

#include <Geode/cocos/include/ccMacros.h>
#include <Geode/cocos/platform/CCGL.h>
#include <Geode/cocos/shaders/CCGLProgram.h>
#include <Geode/cocos/shaders/CCShaderCache.h>
#include <Geode/cocos/shaders/ccGLStateCache.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

using namespace geode::prelude;

namespace pspxmb {
namespace {

constexpr float kPi = 3.14159265358979323846f;

float mixValue(float a, float b, float t) { return a + (b - a) * t; }

struct FloatColor {
  float r;
  float g;
  float b;
};

FloatColor toFloatColor(cocos2d::ccColor3B color) {
  return FloatColor{
      static_cast<float>(color.r) / 255.0f,
      static_cast<float>(color.g) / 255.0f,
      static_cast<float>(color.b) / 255.0f,
  };
}

FloatColor mixColor(FloatColor a, FloatColor b, float t) {
  return FloatColor{
      mixValue(a.r, b.r, t),
      mixValue(a.g, b.g, t),
      mixValue(a.b, b.b, t),
  };
}

struct SheetSpec {
  float baseline;
  float amp1;
  float freq1;
  float phase1;
  float speed1;
  float amp2;
  float freq2;
  float phase2;
  float speed2;
  float depth;
  float bodyAlpha;
  float rimAlpha;
  bool addGlint;
};

constexpr SheetSpec kSheets[4] = {
    {0.78f, 0.085f, 1.05f, 0.55f, 0.16f, 0.025f, 1.85f, 1.10f, -0.11f, 0.34f,
     0.12f, 0.25f, false},
    {0.67f, 0.105f, 1.25f, -1.65f, -0.14f, 0.030f, 1.75f, 0.40f, 0.12f, 0.30f,
     0.14f, 0.30f, true},
    {0.47f, 0.090f, 1.35f, 0.85f, 0.18f, 0.028f, 2.05f, 2.20f, -0.13f, 0.34f,
     0.16f, 0.32f, true},
    {0.27f, 0.068f, 1.15f, 2.30f, -0.12f, 0.022f, 1.65f, 0.75f, 0.10f, 0.42f,
     0.22f, 0.34f, false},
};

} // namespace

XMBWaveNode *XMBWaveNode::create() {
  auto *node = new XMBWaveNode();
  if (node->init()) {
    node->autorelease();
    return node;
  }
  delete node;
  return nullptr;
}

bool XMBWaveNode::init() {
  if (!cocos2d::CCNode::init())
    return false;

  syncContentSize();
  this->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));

  auto *shader = cocos2d::CCShaderCache::sharedShaderCache()->programForKey(
      kCCShader_PositionColor);
  if (shader) {
    this->setShaderProgram(shader);
    m_shaderReady = true;
  } else {
    geode::log::warn(
        "PSP XMB: ShaderPositionColor is unavailable; wave disabled");
  }

  m_time = 2.5f;
  rebuildMesh();
  this->scheduleUpdate();
  return true;
}

XMBWaveNode::~XMBWaveNode() {
  if (m_vbo != 0) {
    glDeleteBuffers(1, &m_vbo);
    m_vbo = 0;
  }
}

void XMBWaveNode::setWaveColors(cocos2d::ccColor3B primary,
                                cocos2d::ccColor3B secondary) {
  m_colorPrimary = primary;
  m_colorSecondary = secondary;
}

void XMBWaveNode::setMotionScale(float scale) {
  m_motionScale = std::clamp(scale, 0.0f, 3.0f);
}

void XMBWaveNode::setOpacity(float opacity) {
  float const clamped = std::clamp(opacity, 0.0f, 1.0f);
  if (std::abs(clamped - m_opacity) > 0.0001f) {
    m_opacity = clamped;
    rebuildMesh();
  }
}

void XMBWaveNode::setReveal(float reveal) {
  float const clamped = std::clamp(reveal, 0.0f, 1.0f);
  if (std::abs(clamped - m_reveal) > 0.0001f) {
    m_reveal = clamped;
    rebuildMesh();
  }
}

void XMBWaveNode::syncContentSize() {
  auto size = cocos2d::CCDirector::sharedDirector()->getWinSize();
  if (size.width < 1.0f)
    size.width = 1.0f;
  if (size.height < 1.0f)
    size.height = 1.0f;
  this->setContentSize(size);
}

void XMBWaveNode::update(float dt) {
  float const capped = std::min(std::max(dt, 0.0f), 0.1f);
  m_time += capped * m_motionScale;
  syncContentSize();
  rebuildMesh();
}

void XMBWaveNode::rebuildMesh() {
  auto const size = this->getContentSize();
  float const width = size.width;
  float const height = size.height;

  m_vertices.clear();
  m_batches.clear();
  if (m_opacity <= 0.001f)
    return;

  int segments = static_cast<int>(width / 12.0f);
  segments = std::clamp(segments, 64, 128);

  m_sheetsScratch.clear();
  m_glintsScratch.clear();
  auto &sheets = m_sheetsScratch;
  auto &glints = m_glintsScratch;
  if (sheets.capacity() < static_cast<std::size_t>(segments) * 140u) {
    sheets.reserve(static_cast<std::size_t>(segments) * 140u);
  }
  if (glints.capacity() < static_cast<std::size_t>(segments) * 32u) {
    glints.reserve(static_cast<std::size_t>(segments) * 32u);
  }

  FloatColor const washColor = toFloatColor(m_colorPrimary);
  FloatColor const rimBase = toFloatColor(m_colorSecondary);
  FloatColor const white{1.0f, 1.0f, 1.0f};
  FloatColor const rimColor = mixColor(rimBase, white, 0.72f);

  float const riseOffset = (1.0f - m_reveal) * height * 0.16f;

  auto crestAt = [&](SheetSpec const &spec, float u, float t) {
    float const w1 =
        std::sin(spec.freq1 * u * kPi + spec.phase1 + t * spec.speed1);
    float const w2 =
        std::sin(spec.freq2 * u * kPi + spec.phase2 + t * spec.speed2);
    return height * (spec.baseline + spec.amp1 * w1 + spec.amp2 * w2) -
           riseOffset;
  };

  auto depthAt = [&](SheetSpec const &spec, float u, float t) {
    float const sway =
        0.88f + 0.12f * std::sin(u * 2.2f * kPi + t * 0.14f + spec.phase1);
    return height * spec.depth * sway;
  };

  static constexpr float kStops[6] = {0.00f, 0.32f,  0.68f,
                                      0.91f, 0.985f, 1.015f};

  auto emitQuad = [](std::vector<Vertex> &out, Vertex const &v00,
                     Vertex const &v01, Vertex const &v10, Vertex const &v11) {
    out.push_back(v00);
    out.push_back(v01);
    out.push_back(v10);
    out.push_back(v01);
    out.push_back(v11);
    out.push_back(v10);
  };

  for (auto const &spec : kSheets) {
    for (int i = 0; i < segments; ++i) {
      float const u0 = static_cast<float>(i) / static_cast<float>(segments);
      float const u1 = static_cast<float>(i + 1) / static_cast<float>(segments);
      float const x0 = u0 * width;
      float const x1 = u1 * width;

      float const c0 = crestAt(spec, u0, m_time);
      float const c1 = crestAt(spec, u1, m_time);
      float const d0 = depthAt(spec, u0, m_time);
      float const d1 = depthAt(spec, u1, m_time);

      float const alphaScale[6] = {
          0.00f,
          spec.bodyAlpha * 0.28f * m_opacity,
          spec.bodyAlpha * 0.68f * m_opacity,
          spec.bodyAlpha * 1.00f * m_opacity,
          spec.rimAlpha * m_opacity,
          0.00f,
      };

      for (int q = 0; q < 5; ++q) {
        float const qa = kStops[q];
        float const qb = kStops[q + 1];

        float const y0a = c0 - (1.0f - qa) * d0;
        float const y1a = c1 - (1.0f - qa) * d1;
        float const y0b = c0 - (1.0f - qb) * d0;
        float const y1b = c1 - (1.0f - qb) * d1;

        FloatColor const colA =
            mixColor(washColor, rimColor, std::clamp(qa, 0.0f, 1.0f));
        FloatColor const colB =
            mixColor(washColor, rimColor, std::clamp(qb, 0.0f, 1.0f));

        Vertex v00{x0, y0a, colA.r, colA.g, colA.b, alphaScale[q]};
        Vertex v10{x1, y1a, colA.r, colA.g, colA.b, alphaScale[q]};
        Vertex v01{x0, y0b, colB.r, colB.g, colB.b, alphaScale[q + 1]};
        Vertex v11{x1, y1b, colB.r, colB.g, colB.b, alphaScale[q + 1]};

        emitQuad(sheets, v00, v01, v10, v11);
      }

      if (spec.addGlint) {
        float const gHalf = std::max(2.0f, height * 0.012f);
        float const gAlpha = 0.16f * m_opacity;
        Vertex b0{x0, c0 - gHalf, rimColor.r, rimColor.g, rimColor.b, 0.0f};
        Vertex b1{x1, c1 - gHalf, rimColor.r, rimColor.g, rimColor.b, 0.0f};
        Vertex m0{x0, c0, white.r, white.g, white.b, gAlpha};
        Vertex m1{x1, c1, white.r, white.g, white.b, gAlpha};
        Vertex t0{x0, c0 + gHalf, rimColor.r, rimColor.g, rimColor.b, 0.0f};
        Vertex t1{x1, c1 + gHalf, rimColor.r, rimColor.g, rimColor.b, 0.0f};

        emitQuad(glints, b0, m0, b1, m1);
        emitQuad(glints, m0, t0, m1, t1);
      }
    }
  }

  auto appendBatch = [&](std::vector<Vertex> const &source, bool additive) {
    if (source.empty())
      return;
    Batch batch;
    batch.first = static_cast<GLint>(m_vertices.size());
    batch.count = static_cast<GLsizei>(source.size());
    batch.additive = additive;
    m_vertices.insert(m_vertices.end(), source.begin(), source.end());
    m_batches.push_back(batch);
  };

  appendBatch(sheets, false);
  appendBatch(glints, true);
}

void XMBWaveNode::draw() {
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
      if (bytes > m_vboCapacity) {
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes),
                     m_vertices.data(), GL_DYNAMIC_DRAW);
        m_vboCapacity = bytes;
      } else {
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes),
                        m_vertices.data());
      }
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

} // namespace pspxmb
