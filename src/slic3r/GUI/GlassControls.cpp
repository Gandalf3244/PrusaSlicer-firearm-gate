#include "GlassControls.hpp"

#include "GLCanvas3D.hpp"
#include "GLToolbar.hpp"
#include "GUI_App.hpp"
#include "Camera.hpp"
#include "Plater.hpp"
#include "Sidebar.hpp"
#include "Selection.hpp"
#include "GUI.hpp"

#include <imgui/imgui.h>
#include <wx/event.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Slic3r {
namespace GUI {

namespace {

ImU32 rgba(float r, float g, float b, float a)
{
    return IM_COL32(int(std::clamp(r, 0.0f, 1.0f) * 255.0f), int(std::clamp(g, 0.0f, 1.0f) * 255.0f),
                    int(std::clamp(b, 0.0f, 1.0f) * 255.0f), int(std::clamp(a, 0.0f, 1.0f) * 255.0f));
}

// Blender's gizmo colours: +X red, +Y green, +Z blue
const std::array<std::array<float, 3>, 3> AXIS_COLORS = { { { 1.0f, 0.2f, 0.322f }, { 0.545f, 0.863f, 0.0f }, { 0.157f, 0.565f, 1.0f } } };
// PrusaSlicer's view presets, looking along -axis from the +axis side
const std::array<const char*, 6> AXIS_VIEWS = { "right", "left", "rear", "front", "top", "bottom" };

} // namespace

bool GlassControls::visible(Control c) const
{
    Plater* plater = wxGetApp().plater();
    if (plater == nullptr || !wxGetApp().is_editor() || !plater->is_view3D_shown())
        return false;
    if (c == Slice)
        return plater->sidebar().reslice_wanted();
    return true;
}

void GlassControls::layout()
{
    const Size& sz = m_canvas.get_canvas_size();
    const float w = float(sz.get_width()), h = float(sz.get_height());
    m_scale = 0.1f * float(wxGetApp().em_unit());
    const float s = m_scale;

    GLToolbar& collapse = wxGetApp().plater()->get_collapse_toolbar();
    const float collapse_h = collapse.is_enabled() ? collapse.get_height() + 10.0f * s : 0.0f;

    const float d = 96.0f * s;
    const float gx1 = w - 12.0f * s, gy1 = h - 10.0f * s - collapse_h;
    m_rects[Gizmo] = { gx1 - d, gy1 - d, gx1, gy1 };
    const float cx = gx1 - 0.5f * d, b = 40.0f * s;
    m_rects[Zoom]  = { cx - 0.5f * b, gy1 - d - 10.0f * s - b, cx + 0.5f * b, gy1 - d - 10.0f * s };
    m_rects[Persp] = { cx - 0.5f * b, m_rects[Zoom].y0 - 6.0f * s - b, cx + 0.5f * b, m_rects[Zoom].y0 - 6.0f * s };
    const float sw = 260.0f * s, sh = 64.0f * s;
    m_rects[Slice] = { w - 14.0f * s - sw, 14.0f * s, w - 14.0f * s, 14.0f * s + sh };
}

float GlassControls::bottom_reserve() const
{
    return visible(Slice) ? (64.0f + 14.0f + 10.0f) * m_scale : 0.0f;
}

bool GlassControls::render()
{
    if (!LiquidGlass::active())
        return false;
    layout();
    const float dt = LiquidGlass::frame_dt();
    m_time += dt;
    const bool reduce = LiquidGlass::reduce_motion();
    const float s = m_scale;

    bool animating = false;
    for (int c = 0; c < Count; ++c) {
        if (!visible(Control(c)))
            continue;
        const Rect& r = m_rects[c];
        const Vec2f centre(0.5f * (r.x0 + r.x1), 0.5f * (r.y0 + r.y1)), half(0.5f * (r.x1 - r.x0), 0.5f * (r.y1 - r.y0));
        GlassBubble& bub = m_bubbles[c];
        bub.lift = c == Slice ? 1.08f : (c == Gizmo ? 1.14f : 1.18f);
        animating |= bub.step(dt, centre, half, reduce);

        LiquidGlass::Style st;
        switch (c) {
        case Gizmo: st.radius = 0.5f * (r.x1 - r.x0); st.bezel = 26.0f * s; st.thickness = 28.0f * s; break;
        case Slice: st.radius = 16.0f * s; st.bezel = 18.0f * s; st.thickness = 18.0f * s; break;
        default:    st.radius = 10.0f * s; st.bezel = 13.0f * s; st.thickness = 13.0f * s; break;
        }
        LiquidGlass::draw(r.x0, r.y0, r.x1, r.y1, st, &bub);
    }

    if (visible(Slice)) {
        render_slice_extras(reduce ? 0.0f : m_time);
        animating = animating || !reduce;   // the sheen keeps moving
    }
    if (visible(Gizmo))
        render_gizmo_axes();

    // zoom / perspective glyphs
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float h = float(m_canvas.get_canvas_size().get_height());
    for (Control c : { Zoom, Persp }) {
        if (!visible(c))
            continue;
        const Rect& r = m_rects[c];
        const GlassBubble& bub = m_bubbles[c];
        const ImVec2 o(0.5f * (r.x0 + r.x1) + bub.off.x(), h - 0.5f * (r.y0 + r.y1) - bub.off.y());
        const float k = 7.0f * s * bub.s;
        const ImU32 col = rgba(1, 1, 1, m_hover == c ? 1.0f : 0.92f);
        if (c == Zoom) {
            dl->AddCircle(ImVec2(o.x - 1.5f * s, o.y - 1.5f * s), k * 0.75f, col, 24, 1.6f * s);
            dl->AddLine(ImVec2(o.x + 2.0f * s, o.y + 2.0f * s), ImVec2(o.x + 1.05f * k, o.y + 1.05f * k), col, 1.8f * s);
            dl->AddLine(ImVec2(o.x - 1.5f * s - 0.4f * k, o.y - 1.5f * s), ImVec2(o.x - 1.5f * s + 0.4f * k, o.y - 1.5f * s), col, 1.4f * s);
            dl->AddLine(ImVec2(o.x - 1.5f * s, o.y - 1.5f * s - 0.4f * k), ImVec2(o.x - 1.5f * s, o.y - 1.5f * s + 0.4f * k), col, 1.4f * s);
        } else {
            // a receding grid: perspective (the camera type toggles with the K key)
            for (int i = 0; i < 3; ++i) {
                const float y = o.y + k * (0.9f - 0.55f * i);
                const float hw = k * (1.0f - 0.25f * i);
                dl->AddLine(ImVec2(o.x - hw, y), ImVec2(o.x + hw, y), col, 1.3f * s);
            }
            dl->AddLine(ImVec2(o.x - k, o.y + 0.9f * k), ImVec2(o.x - 0.5f * k, o.y - 0.5f * k), col, 1.3f * s);
            dl->AddLine(ImVec2(o.x + k, o.y + 0.9f * k), ImVec2(o.x + 0.5f * k, o.y - 0.5f * k), col, 1.3f * s);
            dl->AddLine(ImVec2(o.x, o.y + 0.9f * k), ImVec2(o.x, o.y - 0.5f * k), col, 1.3f * s);
        }
    }
    return animating || m_pressed >= 0;
}

void GlassControls::render_slice_extras(float time)
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float h = float(m_canvas.get_canvas_size().get_height());
    const float s = m_scale;
    const Rect& r = m_rects[Slice];
    const GlassBubble& bub = m_bubbles[Slice];
    const bool enabled = wxGetApp().plater()->sidebar().reslice_enabled();
    const float cx = 0.5f * (r.x0 + r.x1) + bub.off.x(), cy = h - 0.5f * (r.y0 + r.y1) - bub.off.y();
    const float hw = 0.5f * (r.x1 - r.x0) * bub.s * (1.0f + bub.a * std::abs(std::cos(bub.ang)));
    const float hh = 0.5f * (r.y1 - r.y0) * bub.s * (1.0f + bub.a * std::abs(std::sin(bub.ang)));
    const float rad = std::min(16.0f * s * bub.s, hh);

    // the outline of the rounded rectangle, as points round it
    std::vector<ImVec2> pts;
    const auto arc = [&](float ox, float oy, float a0) {
        for (int i = 0; i <= 8; ++i) {
            const float a = a0 + 0.5f * float(PI) * float(i) / 8.0f;
            pts.emplace_back(ox + rad * std::cos(a), oy + rad * std::sin(a));
        }
    };
    arc(cx + hw - rad, cy + hh - rad, 0.0f);
    arc(cx - hw + rad, cy + hh - rad, 0.5f * float(PI));
    arc(cx - hw + rad, cy - hh + rad, float(PI));
    arc(cx + hw - rad, cy - hh + rad, 1.5f * float(PI));

    // silver sheen: bright and dark steel bands travelling round the edge (three layers: wide soft,
    // medium, crisp), dimmer when the button is disabled
    const float dim = enabled ? 1.0f : 0.45f;
    const struct { float width, alpha, speed; } layers[] = { { 6.0f, 0.10f, 0.75f }, { 3.0f, 0.18f, -0.97f }, { 1.2f, 0.80f, 1.26f } };
    for (const auto& layer : layers) {
        for (size_t i = 0; i < pts.size(); ++i) {
            const ImVec2& a = pts[i];
            const ImVec2& b = pts[(i + 1) % pts.size()];
            const float ang = std::atan2(0.5f * (a.y + b.y) - cy, 0.5f * (a.x + b.x) - cx);
            const float t = ang + layer.speed * time;
            const float v = 0.5f + 0.25f * std::cos(3.0f * t) + 0.25f * std::cos(5.0f * t + 1.3f);
            const float g = 0.38f + 0.62f * v;
            dl->AddLine(a, b, rgba(g, g, std::min(1.0f, g * 1.03f), layer.alpha * dim * (0.55f + 0.45f * v)), layer.width * s);
        }
    }

    // label (the sidebar button's: "Slice now" / its other states)
    const std::string label = m_canvas.firearm_scan_active() ? into_u8(_L("Scanning parts…"))
                                                             : into_u8(wxGetApp().plater()->sidebar().reslice_label());
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * 1.3f * bub.s;
    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label.c_str());
    const ImVec2 tp(cx - 0.5f * ts.x, cy - 0.5f * ts.y);
    dl->AddText(font, size, ImVec2(tp.x, tp.y + 1.0f * s), rgba(0, 0, 0, 0.45f * dim), label.c_str());
    dl->AddText(font, size, tp, rgba(1, 1, 1, enabled ? 1.0f : 0.5f), label.c_str());
}

void GlassControls::render_gizmo_axes()
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float h = float(m_canvas.get_canvas_size().get_height());
    const float s = m_scale;
    const Rect& r = m_rects[Gizmo];
    const GlassBubble& bub = m_bubbles[Gizmo];
    const ImVec2 o(0.5f * (r.x0 + r.x1) + bub.off.x(), h - 0.5f * (r.y0 + r.y1) - bub.off.y());
    const float len = 0.34f * (r.x1 - r.x0) * bub.s;

    const Matrix3d rot = wxGetApp().plater()->get_camera().get_view_matrix().matrix().block<3, 3>(0, 0);
    struct Ball { int id; ImVec2 p; double depth; };
    std::vector<Ball> balls;
    for (int i = 0; i < 6; ++i) {
        Vec3d a = Vec3d::Zero();
        a[i / 2] = (i % 2 == 0) ? 1.0 : -1.0;
        const Vec3d v = rot * a;
        balls.push_back({ i, ImVec2(o.x + float(v.x()) * len, o.y - float(v.y()) * len), v.z() });
    }
    std::sort(balls.begin(), balls.end(), [](const Ball& a, const Ball& b) { return a.depth < b.depth; });
    for (const Ball& b : balls) {
        const auto& c = AXIS_COLORS[b.id / 2];
        const bool positive = b.id % 2 == 0;
        const bool hover = m_hover == 100 + b.id;
        if (positive) {
            dl->AddLine(o, b.p, rgba(c[0], c[1], c[2], 1.0f), 2.0f * s);
            dl->AddCircleFilled(b.p, 8.0f * s, rgba(c[0], c[1], c[2], 1.0f), 24);
            const char* label = b.id == 0 ? "X" : (b.id == 2 ? "Y" : "Z");
            const ImVec2 ts = ImGui::CalcTextSize(label);
            dl->AddText(ImVec2(b.p.x - 0.5f * ts.x, b.p.y - 0.5f * ts.y), IM_COL32(0, 0, 0, 255), label);
        }
        else
            dl->AddCircleFilled(b.p, 6.5f * s, rgba(c[0] * 0.48f, c[1] * 0.48f, c[2] * 0.48f, 1.0f), 24);
        if (hover)
            dl->AddCircle(b.p, (positive ? 8.0f : 6.5f) * s + 1.5f * s, IM_COL32(255, 255, 255, 230), 24, 1.5f * s);
    }
}

int GlassControls::gizmo_axis_at(const Vec2f& p) const
{
    const Rect& r = m_rects[Gizmo];
    const Vec2f o(0.5f * (r.x0 + r.x1), 0.5f * (r.y0 + r.y1));
    const float len = 0.34f * (r.x1 - r.x0);
    const Matrix3d rot = wxGetApp().plater()->get_camera().get_view_matrix().matrix().block<3, 3>(0, 0);
    int best = -1;
    double best_depth = -1e9;
    for (int i = 0; i < 6; ++i) {
        Vec3d a = Vec3d::Zero();
        a[i / 2] = (i % 2 == 0) ? 1.0 : -1.0;
        const Vec3d v = rot * a;
        const Vec2f b(o.x() + float(v.x()) * len, o.y() + float(v.y()) * len);   // y up
        if ((p - b).norm() <= 10.0f * m_scale && v.z() > best_depth) {
            best = i;
            best_depth = v.z();
        }
    }
    return best;
}

bool GlassControls::on_mouse(wxMouseEvent& evt, const Vec2f& pos)
{
    if (!LiquidGlass::active())
        return false;
    const float h = float(m_canvas.get_canvas_size().get_height());
    const Vec2f p(pos.x(), h - pos.y());

    int over = -1;
    for (int c = 0; c < Count; ++c)
        if (visible(Control(c)) && m_rects[c].contains(p)) {
            over = c;
            break;
        }
    if (over == Gizmo) {
        const int axis = gizmo_axis_at(p);
        if (axis >= 0)
            over = 100 + axis;
    }
    if (over != m_hover) {
        m_hover = over;
        m_canvas.set_as_dirty();
        m_canvas.request_extra_frame();
    }

    const auto control_of = [](int o) { return o >= 100 ? int(Gizmo) : o; };
    if (evt.LeftDown() && over >= 0) {
        const int c = control_of(over);
        if (c == Slice && !wxGetApp().plater()->sidebar().reslice_enabled())
            return true;
        const Rect& r = m_rects[c];
        m_pressed = over;
        if (c != Slice)   // "Slice now" stays still when pressed (no lift / ripple / wobble)
            m_bubbles[c].press(p, Vec2f(0.5f * (r.x0 + r.x1), 0.5f * (r.y0 + r.y1)));
        m_canvas.set_as_dirty();
        m_canvas.schedule_extra_frame(16);
        return true;
    }
    if (m_pressed >= 0 && evt.Dragging()) {
        if (control_of(m_pressed) != Slice)
            m_bubbles[control_of(m_pressed)].drag(p);
        m_canvas.set_as_dirty();
        m_canvas.schedule_extra_frame(16);
        return true;
    }
    if (m_pressed >= 0 && evt.LeftUp()) {
        const int pressed = m_pressed;
        const int c = control_of(pressed);
        m_pressed = -1;
        if (c != Slice)
            m_bubbles[c].release();
        m_canvas.set_as_dirty();
        m_canvas.schedule_extra_frame(16);
        if (!m_rects[c].contains(p))
            return true;   // released outside: no action
        GLCanvas3D* canvas = &m_canvas;
        switch (c) {
        case Slice:
            wxGetApp().CallAfter([]() { wxGetApp().plater()->sidebar().click_reslice(); });
            break;
        case Gizmo:
            if (pressed >= 100 && pressed == over) {
                const std::string view = AXIS_VIEWS[pressed - 100];
                wxGetApp().CallAfter([view]() { wxGetApp().plater()->select_view(view); });
            }
            break;
        case Zoom:
            wxGetApp().CallAfter([canvas]() {
                if (!canvas->get_selection().is_empty())
                    canvas->zoom_to_selection();
                else
                    canvas->zoom_to_volumes();
            });
            break;
        case Persp:
            wxGetApp().plater()->get_camera().select_next_type();
            break;
        default: break;
        }
        return true;
    }
    // the controls are opaque to the scene below them
    return over >= 0 && (evt.LeftDown() || evt.LeftUp() || evt.LeftDClick());
}

} // namespace GUI
} // namespace Slic3r
