#pragma once

// Procedural PSP coldboot sequence overlay:
//   0.00s - 0.50s : Pure black backdrop, centered text & faint silver streaks fade in
//   0.50s - 1.55s : Crisp text holds, subtle deep-blue bottom glow emerges
//   1.55s - 2.20s : Text fades out, horizontal streaks shift cyan-blue, glow deepens
//   2.20s - 3.45s : Black lifts into the bright wave backdrop with a cyan crest bloom
//   3.55s - 4.45s : XMB UI fades smoothly into focus (driven by PSPXMBMenu)
//
// XMBGameBootNode is the short PSP "gameboot" splash used when launching a
// level: smooth shader orbs rushing into a white screen -> grey PSP logo with a
// pearl specular sheen. It is timed to resources/launch_lvl.ogg.

#include "XMBAssetLoader.hpp"

#include <Geode/Geode.hpp>
#include <cocos2d.h>

#include <cstddef>
#include <string>
#include <vector>

namespace pspxmb {

class XMBBootNode final : public cocos2d::CCNode {
public:
    static constexpr float kSfxTriggerTime = 0.08f;
    static constexpr float kSkipTargetTime = 3.60f;
    static constexpr float kInputUnlockTime = 4.00f;
    static constexpr float kUiRevealStart = 3.55f;
    static constexpr float kUiRevealEnd = 4.45f;
    static constexpr float kTotalDuration = 4.70f;

    static XMBBootNode* create(
        XMBAssetLoader* loader,
        std::string const& bootText,
        ThemeColors const& colors
    );

    bool init(
        XMBAssetLoader* loader,
        std::string const& bootText,
        ThemeColors const& colors
    );

    void draw() override;
    ~XMBBootNode() override;

    void setElapsed(float elapsed);
    void setThemeColors(ThemeColors const& colors);

private:
    XMBBootNode() = default;

    struct Vertex {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
    };

    struct Batch {
        GLint first = 0;
        GLsizei count = 0;
        bool additive = false;
    };

    void buildLogoNode(XMBAssetLoader* loader, std::string const& bootText);
    void updateLogoVisuals();
    void rebuildMesh();

    std::vector<Vertex> m_vertices;
    std::vector<Batch> m_batches;
    ThemeColors m_colors{};
    float m_elapsed = 0.0f;
    float m_fitScale = 1.0f;
    GLuint m_vbo = 0;
    bool m_shaderReady = false;

    cocos2d::CCSprite* m_logoSprite = nullptr;
    cocos2d::CCLabelBMFont* m_logoText = nullptr;
    std::vector<cocos2d::CCLabelBMFont*> m_logoGlow;
};

class XMBGameBootNode final : public cocos2d::CCNode {
public:
    // launch_lvl.ogg is 2.11s; give it a tiny tail so the splash does not cut
    // the audio off abruptly.
    static constexpr float kDuration = 2.15f;

    static XMBGameBootNode* create();

    bool init() override;
    void update(float dt) override;
    void draw() override;

private:
    XMBGameBootNode() = default;

    void refreshVisuals();
    void drawShine(float t, float start, float end, float strength);

    cocos2d::CCSize m_winSize{};
    float m_fitScale = 1.0f;
    float m_elapsed = 0.0f;
    float m_logoBaseScale = 1.0f;
    float m_taglineBaseScale = 1.0f;

    cocos2d::CCLayerGradient* m_background = nullptr;
    cocos2d::CCDrawNode* m_blobs = nullptr;
    cocos2d::CCLayerColor* m_whiteOverlay = nullptr;
    cocos2d::CCLabelBMFont* m_logo = nullptr;
    cocos2d::CCLabelBMFont* m_tagline = nullptr;
    cocos2d::CCDrawNode* m_shine = nullptr;
};

} // namespace pspxmb
