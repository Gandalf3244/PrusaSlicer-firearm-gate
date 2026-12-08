#ifndef slic3r_GlassControls_hpp_
#define slic3r_GlassControls_hpp_

// Liquid Glass theme: the controls that float over the 3D view besides the toolbars:
//   - "Slice now" (the sidebar's button, moved here) in the bottom-right corner, with a silver sheen
//     running round its edge;
//   - Blender's navigation gizmo (click an axis to look along it: PrusaSlicer's view presets);
//   - "zoom to fit" and "perspective / orthographic" under it (the Z and K keys).
// Every one is a glass bubble that lifts, ripples and wobbles when pressed (GlassBubble).

#include "LiquidGlass.hpp"
#include "libslic3r/Point.hpp"

#include <array>

class wxMouseEvent;

namespace Slic3r {
namespace GUI {

class GLCanvas3D;

class GlassControls
{
public:
    explicit GlassControls(GLCanvas3D& canvas) : m_canvas(canvas) {}

    // Draws the controls (inside the overlays, after LiquidGlass::begin()). Returns true while
    // anything is animating, so the caller keeps rendering.
    bool render();
    // Mouse position in canvas pixels (y down). Returns true when the event was used here.
    bool on_mouse(wxMouseEvent& evt, const Vec2f& pos);
    // Height (px) kept free at the bottom right for "Slice now", so notifications stack above it.
    float bottom_reserve() const;

private:
    enum Control { Slice, Gizmo, Zoom, Persp, Count };
    struct Rect { float x0{ 0 }, y0{ 0 }, x1{ 0 }, y1{ 0 }; bool contains(const Vec2f& p) const { return x0 <= p.x() && p.x() <= x1 && y0 <= p.y() && p.y() <= y1; } };

    bool visible(Control c) const;
    void layout();
    void render_slice_extras(float time);
    void render_gizmo_axes();
    // the gizmo axis whose ball is under p: 0..5 = +X -X +Y -Y +Z -Z, -1 = none
    int  gizmo_axis_at(const Vec2f& p) const;

    GLCanvas3D& m_canvas;
    std::array<Rect, Count> m_rects;            // y up
    std::array<GlassBubble, Count> m_bubbles;
    int   m_pressed{ -1 };
    int   m_hover{ -1 };
    float m_scale{ 1.0f };
    float m_time{ 0.0f };
};

} // namespace GUI
} // namespace Slic3r

#endif // slic3r_GlassControls_hpp_
