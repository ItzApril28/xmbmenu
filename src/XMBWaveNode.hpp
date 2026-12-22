#pragma once

// Smooth PSP-style dual-ribbon wave backdrop.
//
// The crossing silk ribbons are generated every frame as a real triangle
// mesh (GL_TRIANGLES) with per-vertex colour/alpha, uploaded to a VBO and drawn
// with Cocos2d-x's built-in "ShaderPositionColor".

#include <Geode/Geode.hpp>
#include <cocos2d.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pspxmb {

class XMBWaveNode final : public cocos2d::CCNode {
public:
    static XMBWaveNode* create();
    bool init() override;
    void update(float dt) override;
    void draw() override;
    ~XMBWaveNode() override;

    void setWaveColors(cocos2d::ccColor3B primary, cocos2d::ccColor3B secondary);
    void setMotionScale(float scale);
    void setOpacity(float opacity);
    void setReveal(float reveal);

private:
    XMBWaveNode() = default;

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

    void rebuildMesh();
    void syncContentSize();

    std::vector<Vertex> m_vertices;
    std::vector<Vertex> m_sheetsScratch;
    std::vector<Vertex> m_glintsScratch;
    std::vector<Batch> m_batches;
    cocos2d::ccColor3B m_colorPrimary{ 82, 190, 255 };
    cocos2d::ccColor3B m_colorSecondary{ 190, 238, 255 };
    float m_time = 0.0f;
    float m_motionScale = 1.0f;
    float m_opacity = 1.0f;
    float m_reveal = 1.0f;
    GLuint m_vbo = 0;
    std::size_t m_vboCapacity = 0;
    bool m_shaderReady = false;
};

} // namespace pspxmb
