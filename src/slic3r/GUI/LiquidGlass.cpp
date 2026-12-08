#include "LiquidGlass.hpp"

#include "GLCanvas3D.hpp"
#include "GLModel.hpp"
#include "GLShader.hpp"
#include "GUI_App.hpp"
#include "3DScene.hpp"

#include <GL/glew.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace Slic3r {
namespace GUI {

namespace {

struct State
{
    unsigned int tex{ 0 };
    int tex_w{ 0 };
    int tex_h{ 0 };
    int w{ 0 };
    int h{ 0 };
    bool valid{ false };
    GLModel quad;
    std::chrono::steady_clock::time_point last{};
    float dt{ 1.0f / 60.0f };
};

State& state()
{
    static State s;
    return s;
}

std::array<float, 4> a4(float a, float b, float c, float d) { return { a, b, c, d }; }

} // namespace

void GlassBubble::press(const Vec2f& p, const Vec2f& centre)
{
    pressed = true;
    pointer = p;
    ang = std::atan2(p.y() - centre.y(), p.x() - centre.x());
    va += 2.4f;                                    // squash on contact
    ripples[1] = ripples[0];
    ripples[0] = Vec4f(p.x(), p.y(), 0.0f, 1.0f);
    glow = Vec4f(p.x(), p.y(), 0.0f, 1.0f);
}

void GlassBubble::release()
{
    if (!pressed)
        return;
    pressed = false;
    va -= 1.8f;                                    // jelly rebound
    vs -= 0.6f;
    ripples[1] = ripples[0];
    ripples[0] = Vec4f(pointer.x(), pointer.y(), 0.0f, 0.6f);
}

bool GlassBubble::step(float dt, const Vec2f& centre, const Vec2f& half_size, bool reduce)
{
    const float r = std::min(half_size.x(), half_size.y());
    const float longest = std::max(half_size.x(), half_size.y());
    const bool capsule = half_size.x() > 1.5f * half_size.y() || half_size.y() > 1.5f * half_size.x();
    const Vec2f d = pointer - centre;
    const float dl = d.norm();
    const float ts = pressed ? lift : 1.0f;
    Vec2f toff = Vec2f::Zero();
    float ta = 0.0f;
    if (pressed) {
        const float pull = std::min(dl * 0.28f, r * 0.32f);
        if (dl > 1e-3f)
            toff = d / dl * pull;
        ta = std::min(dl / longest * 0.16f, capsule ? 0.06f : 0.2f);
        if (dl > 3.0f)
            ang = std::atan2(d.y(), d.x());
    }
    const float K = 260.0f, C = reduce ? 2.0f * std::sqrt(260.0f) : 8.5f;
    const float K2 = 420.0f, C2 = reduce ? 2.0f * std::sqrt(420.0f) : 5.5f;
    const float Co = reduce ? 28.0f : 11.0f;
    for (int i = 0; i < 4; ++i) {
        const float h = dt / 4.0f;
        vs += (-K * (s - ts) - C * vs) * h;    s += vs * h;
        va += (-K2 * (a - ta) - C2 * va) * h;  a += va * h;
        voff += (-200.0f * (off - toff) - Co * voff) * h;
        off += voff * h;
    }
    for (Vec4f& rp : ripples)
        if (rp.w() > 0.0f) {
            rp.z() += dt;
            if (rp.z() > 2.2f || reduce)
                rp.w() = 0.0f;
        }
    glow.z() += dt;
    return pressed || std::abs(vs) + std::abs(va) + voff.norm() > 1e-3f || std::abs(s - 1.0f) + std::abs(a) + off.norm() > 1e-3f ||
           ripples[0].w() > 0.0f || ripples[1].w() > 0.0f || glow.z() < 1.6f;
}

void LiquidGlass::begin(const GLCanvas3D& canvas)
{
    State& st = state();
    const auto now = std::chrono::steady_clock::now();
    if (st.last.time_since_epoch().count() != 0)
        st.dt = std::clamp(std::chrono::duration<float>(now - st.last).count(), 1.0f / 240.0f, 1.0f / 20.0f);
    st.last = now;

    st.valid = false;
    const Size& sz = canvas.get_canvas_size();
    st.w = sz.get_width();
    st.h = sz.get_height();
    if (st.w <= 0 || st.h <= 0 || wxGetApp().get_shader("liquid_glass") == nullptr)
        return;

    if (st.tex == 0)
        glsafe(::glGenTextures(1, &st.tex));
    glsafe(::glBindTexture(GL_TEXTURE_2D, st.tex));
    if (st.tex_w != st.w || st.tex_h != st.h) {
        glsafe(::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, st.w, st.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr));
        glsafe(::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        glsafe(::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        glsafe(::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
        glsafe(::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
        st.tex_w = st.w;
        st.tex_h = st.h;
    }
    glsafe(::glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, st.w, st.h));
    glsafe(::glBindTexture(GL_TEXTURE_2D, 0));

    if (!st.quad.is_initialized()) {
        GLModel::Geometry g;
        g.format = { GLModel::Geometry::EPrimitiveType::Triangles, GLModel::Geometry::EVertexLayout::P2T2 };
        g.add_vertex(Vec2f(0.0f, 0.0f), Vec2f(0.0f, 0.0f));
        g.add_vertex(Vec2f(1.0f, 0.0f), Vec2f(1.0f, 0.0f));
        g.add_vertex(Vec2f(1.0f, 1.0f), Vec2f(1.0f, 1.0f));
        g.add_vertex(Vec2f(0.0f, 1.0f), Vec2f(0.0f, 1.0f));
        g.add_triangle(0, 1, 2);
        g.add_triangle(2, 3, 0);
        st.quad.init_from(std::move(g));
    }
    st.valid = true;
}

bool LiquidGlass::active() { return state().valid; }
float LiquidGlass::frame_dt() { return state().dt; }

bool LiquidGlass::reduce_motion()
{
    // no portable system query here; PRUSA_REDUCE_MOTION=1 turns the elastic effects off
    static const bool reduce = [] { const char* v = ::getenv("PRUSA_REDUCE_MOTION"); return v != nullptr && *v == '1'; }();
    return reduce;
}

LiquidGlass::Style LiquidGlass::bar_style(float scale)
{
    Style s;
    s.radius = 14.0f * scale;
    s.bezel = 14.0f * scale;
    s.thickness = 14.0f * scale;
    return s;
}

LiquidGlass::Style LiquidGlass::active_item_style(float scale)
{
    Style s;
    s.radius = 8.0f * scale;
    s.bezel = 6.0f * scale;
    s.thickness = 6.0f * scale;
    s.shadow = 0.35f;
    s.tint = { 0.278f, 0.447f, 0.702f, 0.88f };   // Blender's active blue #4772b3
    return s;
}

void LiquidGlass::draw_ndc(float left, float top, float right, float bottom, const Style& style)
{
    const State& st = state();
    if (!st.valid)
        return;
    draw(0.5f * (left + 1.0f) * float(st.w), 0.5f * (bottom + 1.0f) * float(st.h),
         0.5f * (right + 1.0f) * float(st.w), 0.5f * (top + 1.0f) * float(st.h), style);
}

void LiquidGlass::draw(float x0, float y0, float x1, float y1, const Style& style, const GlassBubble* bubble)
{
    State& st = state();
    if (!st.valid || x1 <= x0 || y1 <= y0)
        return;
    GLShaderProgram* shader = wxGetApp().get_shader("liquid_glass");
    if (shader == nullptr)
        return;

    const Vec2f centre(0.5f * (x0 + x1), 0.5f * (y0 + y1));
    const Vec2f half(0.5f * (x1 - x0), 0.5f * (y1 - y0));
    float m00 = 1.0f, m01 = 0.0f, m11 = 1.0f, sc = 1.0f;
    Vec2f off = Vec2f::Zero();
    if (bubble != nullptr) {
        const float sx = bubble->s * (1.0f + bubble->a), sy = bubble->s * (1.0f - bubble->a);
        const float c = std::cos(bubble->ang), n = std::sin(bubble->ang);
        m00 = c * c / sx + n * n / sy;
        m01 = c * n * (1.0f / sx - 1.0f / sy);
        m11 = n * n / sx + c * c / sy;
        sc = bubble->s;
        off = bubble->off;
    }
    // the quad covers the (deformed) shape and its shadow
    const float margin = 26.0f + 1.4f * style.thickness + (bubble != nullptr ? 0.35f * std::max(half.x(), half.y()) + off.norm() : 0.0f);
    const float qx0 = centre.x() - half.x() - margin, qx1 = centre.x() + half.x() + margin;
    const float qy0 = centre.y() - half.y() - margin - 10.0f, qy1 = centre.y() + half.y() + margin;
    const auto ndc_x = [&st](float x) { return 2.0f * x / float(st.w) - 1.0f; };
    const auto ndc_y = [&st](float y) { return 2.0f * y / float(st.h) - 1.0f; };

    GLboolean depth_test;
    glsafe(::glGetBooleanv(GL_DEPTH_TEST, &depth_test));
    glsafe(::glDisable(GL_DEPTH_TEST));
    glsafe(::glEnable(GL_BLEND));
    glsafe(::glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
    glsafe(::glActiveTexture(GL_TEXTURE0));
    glsafe(::glBindTexture(GL_TEXTURE_2D, st.tex));

    shader->start_using();
    shader->set_uniform("scene_tex", 0);
    shader->set_uniform("ndc_rect", a4(ndc_x(qx0), ndc_y(qy0), ndc_x(qx1), ndc_y(qy1)));
    shader->set_uniform("viewport", Vec2f(float(st.w), float(st.h)));
    shader->set_uniform("box", a4(centre.x() + off.x(), centre.y() + off.y(), half.x(), half.y()));
    shader->set_uniform("par", a4(std::min(style.radius, std::min(half.x(), half.y())), style.bezel * std::sqrt(sc), style.thickness * sc, style.shadow));
    shader->set_uniform("deform", a4(m00, m01, m01, m11));
    shader->set_uniform("tint", a4(style.tint.r(), style.tint.g(), style.tint.b(), style.tint.a()));
    if (bubble != nullptr) {
        shader->set_uniform("glow", a4(bubble->glow.x(), bubble->glow.y(), bubble->glow.z(), bubble->glow.z() < 1.6f ? bubble->glow.w() : 0.0f));
        shader->set_uniform("ripple0", a4(bubble->ripples[0].x(), bubble->ripples[0].y(), bubble->ripples[0].z(), bubble->ripples[0].w()));
        shader->set_uniform("ripple1", a4(bubble->ripples[1].x(), bubble->ripples[1].y(), bubble->ripples[1].z(), bubble->ripples[1].w()));
    }
    else {
        shader->set_uniform("glow", a4(0.0f, 0.0f, 9.0f, 0.0f));
        shader->set_uniform("ripple0", a4(0.0f, 0.0f, 0.0f, 0.0f));
        shader->set_uniform("ripple1", a4(0.0f, 0.0f, 0.0f, 0.0f));
    }
    shader->set_uniform("light", Vec2f(-0.5f, 0.866f));
    st.quad.render();
    shader->stop_using();

    glsafe(::glBindTexture(GL_TEXTURE_2D, 0));
    if (depth_test)
        glsafe(::glEnable(GL_DEPTH_TEST));
}

} // namespace GUI
} // namespace Slic3r
