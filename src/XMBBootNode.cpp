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

using namespace geode::prelude;

namespace pspxmb {
namespace {

constexpr float kPspWidth = 480.0f;
constexpr float kPspHeight = 272.0f;
constexpr float kPi = 3.14159265358979323846f;
constexpr char const* kFallbackFont = "chatFont.fnt";

float smoothstep(float edge0, float edge1, float x) {
    if (edge1 <= edge0) return x >= edge1 ? 1.0f : 0.0f;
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
    { -0.042f, 0.028f, 0.008f, 1.2f,  0.4f,  0.55f, 0.08f },
    { -0.020f, 0.014f, 0.006f, 1.7f,  1.8f, -0.45f, 0.14f },
    { -0.007f, 0.0045f,0.004f, 2.1f,  0.9f,  0.65f, 0.24f },
    {  0.000f, 0.0030f,0.003f, 1.5f, -0.6f,  0.40f, 0.34f },
    {  0.008f, 0.0055f,0.004f, 1.9f,  2.5f, -0.58f, 0.22f },
    {  0.022f, 0.016f, 0.007f, 1.4f,  1.1f,  0.38f, 0.13f },
    {  0.040f, 0.030f, 0.009f, 1.1f, -1.7f, -0.32f, 0.07f },
};

} // namespace

XMBBootNode* XMBBootNode::create(
    XMBAssetLoader* loader,
    std::string const& bootText,
    ThemeColors const& colors
) {
    auto* node = new XMBBootNode();
    if (node->init(loader, bootText, colors)) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool XMBBootNode::init(
    XMBAssetLoader* loader,
    std::string const& bootText,
    ThemeColors const& colors
) {
    if (!cocos2d::CCNode::init()) return false;

    auto const winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
    this->setContentSize(winSize);
    this->setAnchorPoint(cocos2d::CCPoint(0.0f, 0.0f));
    this->setPosition(cocos2d::CCPoint(0.0f, 0.0f));

    m_fitScale = std::max(
        0.01f,
        std::min(std::max(1.0f, winSize.width) / kPspWidth,
                 std::max(1.0f, winSize.height) / kPspHeight)
    );
    m_colors = colors;

    auto* shader = cocos2d::CCShaderCache::sharedShaderCache()->programForKey(
        kCCShader_PositionColor
    );
    if (shader) {
        this->setShaderProgram(shader);
        m_shaderReady = true;
    } else {
        geode::log::warn("PSP XMB: ShaderPositionColor unavailable for boot overlay");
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

void XMBBootNode::buildLogoNode(XMBAssetLoader* loader, std::string const& bootText) {
    auto const winSize = this->getContentSize();
    cocos2d::CCPoint const center(winSize.width * 0.5f, winSize.height * 0.5f);

    if (loader) {
        if (auto* sprite = loader->createUiSprite("boot_logo")) {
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

    if (bootText.empty()) return;

    std::string const primaryFont = loader ? loader->fontName() : std::string(kFallbackFont);
    auto makeLabel = [&](cocos2d::ccColor3B color) -> cocos2d::CCLabelBMFont* {
        auto* label = cocos2d::CCLabelBMFont::create(bootText.c_str(), primaryFont.c_str());
        if (label && primaryFont != kFallbackFont && label->getContentSize().width <= 0.5f) {
            label = nullptr;
        }
        if (!label) {
            label = cocos2d::CCLabelBMFont::create(bootText.c_str(), kFallbackFont);
        }
        if (!label) return nullptr;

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
        cocos2d::CCPoint( gx, 0.0f),
        cocos2d::CCPoint(0.0f, -gy),
        cocos2d::CCPoint(0.0f,  gy),
    };
    for (auto const& offset : offsets) {
        if (auto* halo = makeLabel(cocos2d::ccColor3B{ 205, 228, 255 })) {
            halo->setPosition(cocos2d::CCPoint(center.x + offset.x, center.y + offset.y));
            this->addChild(halo, 9);
            m_logoGlow.push_back(halo);
        }
    }

    if (auto* fg = makeLabel(cocos2d::ccColor3B{ 255, 255, 255 })) {
        fg->setPosition(center);
        this->addChild(fg, 10);
        m_logoText = fg;
    }
}

void XMBBootNode::setThemeColors(ThemeColors const& colors) {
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
    for (auto* halo : m_logoGlow) {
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

    auto emitQuad = [](std::vector<Vertex>& out,
                       Vertex const& v00, Vertex const& v01,
                       Vertex const& v10, Vertex const& v11) {
        out.push_back(v00);
        out.push_back(v01);
        out.push_back(v10);
        out.push_back(v01);
        out.push_back(v11);
        out.push_back(v10);
    };

    float const blackAlpha = 1.0f - smoothstep(2.15f, 3.25f, m_elapsed);
    if (blackAlpha > 0.002f) {
        emitQuad(
            normalTris,
            Vertex{ -pad, -pad, 0.0f, 0.0f, 0.0f, blackAlpha },
            Vertex{ -pad, height + pad, 0.0f, 0.0f, 0.0f, blackAlpha },
            Vertex{ width + pad, -pad, 0.0f, 0.0f, 0.0f, blackAlpha },
            Vertex{ width + pad, height + pad, 0.0f, 0.0f, 0.0f, blackAlpha }
        );
    }

    float const glowIn = smoothstep(0.65f, 2.15f, m_elapsed);
    float const glowOut = 1.0f - smoothstep(2.15f, 3.15f, m_elapsed);
    float const bottomGlowAlpha = 0.48f * glowIn * glowOut;
    if (bottomGlowAlpha > 0.002f) {
        FloatColor const deepCol = mixColor(toFloatColor(m_colors.top), toFloatColor(m_colors.base), 0.38f);
        FloatColor const midCol = mixColor(deepCol, toFloatColor(m_colors.accent), 0.25f);
        float const h1 = height * 0.16f;
        float const h2 = height * 0.44f;

        emitQuad(
            normalTris,
            Vertex{ -pad, -pad, midCol.r, midCol.g, midCol.b, bottomGlowAlpha },
            Vertex{ -pad, h1, deepCol.r, deepCol.g, deepCol.b, bottomGlowAlpha * 0.45f },
            Vertex{ width + pad, -pad, midCol.r, midCol.g, midCol.b, bottomGlowAlpha },
            Vertex{ width + pad, h1, deepCol.r, deepCol.g, deepCol.b, bottomGlowAlpha * 0.45f }
        );
        emitQuad(
            normalTris,
            Vertex{ -pad, h1, deepCol.r, deepCol.g, deepCol.b, bottomGlowAlpha * 0.45f },
            Vertex{ -pad, h2, deepCol.r, deepCol.g, deepCol.b, 0.0f },
            Vertex{ width + pad, h1, deepCol.r, deepCol.g, deepCol.b, bottomGlowAlpha * 0.45f },
            Vertex{ width + pad, h2, deepCol.r, deepCol.g, deepCol.b, 0.0f }
        );
    }

    float const streakIn = smoothstep(0.0f, 0.35f, m_elapsed);
    float const streakOut = 1.0f - smoothstep(2.20f, 3.10f, m_elapsed);
    float const streakAlpha = streakIn * streakOut;
    if (streakAlpha > 0.002f) {
        float const blueMix = smoothstep(1.45f, 2.15f, m_elapsed);
        float const spread = 1.0f + 0.55f * smoothstep(2.15f, 3.05f, m_elapsed);

        FloatColor const silverWhite{ 0.94f, 0.96f, 1.00f };
        FloatColor const cyanBlue = mixColor(toFloatColor(m_colors.base), toFloatColor(m_colors.accent), 0.55f);
        FloatColor const streakColor = mixColor(silverWhite, cyanBlue, blueMix);

        int const segments = 64;
        for (auto const& spec : kStreaks) {
            for (int i = 0; i < segments; ++i) {
                float const u0 = static_cast<float>(i) / static_cast<float>(segments);
                float const u1 = static_cast<float>(i + 1) / static_cast<float>(segments);
                float const x0 = -pad + u0 * (width + pad * 2.0f);
                float const x1 = -pad + u1 * (width + pad * 2.0f);

                auto evalY = [&](float u) {
                    float const wave = std::sin(u * spec.freq * kPi + spec.phase + m_elapsed * spec.speed);
                    return height * (0.50f + spec.offsetY * spread + spec.amp * wave);
                };
                auto evalA = [&](float u) {
                    float const shimmer = 0.78f + 0.22f * std::sin(u * 2.5f * kPi - m_elapsed * 1.4f + spec.phase);
                    return spec.alpha * streakAlpha * shimmer;
                };

                float const y0 = evalY(u0);
                float const y1 = evalY(u1);
                float const a0 = evalA(u0);
                float const a1 = evalA(u1);
                float const halfH = std::max(1.0f, height * spec.halfWidth * (0.85f + 0.35f * spread));

                emitQuad(
                    addTris,
                    Vertex{ x0, y0 - halfH, streakColor.r, streakColor.g, streakColor.b, 0.0f },
                    Vertex{ x0, y0, streakColor.r, streakColor.g, streakColor.b, a0 },
                    Vertex{ x1, y1 - halfH, streakColor.r, streakColor.g, streakColor.b, 0.0f },
                    Vertex{ x1, y1, streakColor.r, streakColor.g, streakColor.b, a1 }
                );
                emitQuad(
                    addTris,
                    Vertex{ x0, y0, streakColor.r, streakColor.g, streakColor.b, a0 },
                    Vertex{ x0, y0 + halfH, streakColor.r, streakColor.g, streakColor.b, 0.0f },
                    Vertex{ x1, y1, streakColor.r, streakColor.g, streakColor.b, a1 },
                    Vertex{ x1, y1 + halfH, streakColor.r, streakColor.g, streakColor.b, 0.0f }
                );
            }
        }
    }

    float const bloomIn = smoothstep(2.10f, 2.75f, m_elapsed);
    float const bloomOut = 1.0f - smoothstep(2.75f, 3.55f, m_elapsed);
    float const bloomAlpha = 0.30f * bloomIn * bloomOut;
    if (bloomAlpha > 0.002f) {
        FloatColor const brightCol = mixColor(toFloatColor(m_colors.waveA), FloatColor{ 1.0f, 1.0f, 1.0f }, 0.35f);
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
                Vertex{ x0, -pad, brightCol.r, brightCol.g, brightCol.b, bloomAlpha },
                Vertex{ x0, c0, brightCol.r, brightCol.g, brightCol.b, bloomAlpha * 0.62f },
                Vertex{ x1, -pad, brightCol.r, brightCol.g, brightCol.b, bloomAlpha },
                Vertex{ x1, c1, brightCol.r, brightCol.g, brightCol.b, bloomAlpha * 0.62f }
            );
            emitQuad(
                addTris,
                Vertex{ x0, c0, brightCol.r, brightCol.g, brightCol.b, bloomAlpha * 0.62f },
                Vertex{ x0, c0 + height * 0.035f, brightCol.r, brightCol.g, brightCol.b, 0.0f },
                Vertex{ x1, c1, brightCol.r, brightCol.g, brightCol.b, bloomAlpha * 0.62f },
                Vertex{ x1, c1 + height * 0.035f, brightCol.r, brightCol.g, brightCol.b, 0.0f }
            );
        }
    }

    auto appendBatch = [&](std::vector<Vertex> const& src, bool additive) {
        if (src.empty()) return;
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
    if (!m_shaderReady || m_vertices.empty() || m_batches.empty()) return;

    CC_NODE_DRAW_SETUP();

    ccGLBindVAO(0);
    ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position | kCCVertexAttribFlag_Color);

    bool usingVbo = false;
    if (m_vbo == 0) {
        glGenBuffers(1, &m_vbo);
    }
    if (m_vbo != 0) {
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        std::size_t const bytes = m_vertices.size() * sizeof(Vertex);
        if (static_cast<GLsizeiptr>(bytes) > 0) {
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), m_vertices.data(), GL_DYNAMIC_DRAW);
            usingVbo = true;
        }
    }
    if (!usingVbo) {
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    auto const setAttributes = [&](Vertex const* base, bool vboMode) {
        auto attributePointer = [&](std::size_t offset) -> void const* {
            if (vboMode) return reinterpret_cast<void const*>(offset);
            return static_cast<void const*>(reinterpret_cast<uint8_t const*>(base) + offset);
        };
        glVertexAttribPointer(cocos2d::kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              attributePointer(offsetof(Vertex, x)));
        glVertexAttribPointer(cocos2d::kCCVertexAttrib_Color, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              attributePointer(offsetof(Vertex, r)));
    };

    if (usingVbo) {
        setAttributes(nullptr, true);
    } else {
        setAttributes(m_vertices.data(), false);
    }

    for (auto const& batch : m_batches) {
        if (batch.count <= 0) continue;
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
