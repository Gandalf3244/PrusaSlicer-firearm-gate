#ifndef slic3r_LiquidGlass_hpp_
#define slic3r_LiquidGlass_hpp_

// Liquid Glass for the controls floating over the 3D view (after Apple's material, see
// resources/shaders/*/liquid_glass.fs): each glass shape refracts a copy of the rendered scene
// taken when the overlays start, so glass never shows other glass.

#include "libslic3r/Color.hpp"
#include "libslic3r/Point.hpp"

#include <array>
#include <string>

namespace Slic3r {
namespace GUI {

class GLCanvas3D;

// Spring physics of one pressable glass shape: lift and swell on press, gel stretch while
// dragged, a damped wobble on release, travelling ripples and a glow from the touch point.
struct GlassBubble
{
    float lift{ 1.12f };          // scale while pressed
    float s{ 1.0f }, vs{ 0.0f };  // scale
    float a{ 0.0f }, va{ 0.0f };  // stretch along `ang`
    float ang{ 0.0f };
    Vec2f off{ 0.0f, 0.0f }, voff{ 0.0f, 0.0f };
    bool  pressed{ false };
    Vec2f pointer{ 0.0f, 0.0f };  // px, y up
    std::array<Vec4f, 2> ripples{ Vec4f::Zero(), Vec4f::Zero() };   // x, y, age, amplitude
    Vec4f glow{ 0.0f, 0.0f, 9.0f, 0.0f };                           // x, y, age, strength

    void press(const Vec2f& p, const Vec2f& centre);
    void drag(const Vec2f& p) { pointer = p; }
    void release();
    // advances by dt seconds; returns true while anything still moves
    bool step(float dt, const Vec2f& centre, const Vec2f& half_size, bool reduce_motion);
};

class LiquidGlass
{
public:
    struct Style
    {
        float radius{ 14.0f };      // corner radius, px
        float bezel{ 14.0f };       // width of the curved rim, px
        float thickness{ 14.0f };   // drives the lensing and the shadow
        float shadow{ 1.0f };       // shadow strength
        ColorRGBA tint{ 0.0f, 0.0f, 0.0f, 0.0f };   // rgb + amount (0 = clear glass)
    };

    // Copies the rendered scene; call once per frame before the first glass shape.
    static void begin(const GLCanvas3D& canvas);
    // Whether glass can be drawn this frame (scene copy and shader available).
    static bool active();
    // A glass shape on the canvas, rectangle in pixels with y up (GL window coordinates).
    static void draw(float x0, float y0, float x1, float y1, const Style& style, const GlassBubble* bubble = nullptr);
    // The same with the rectangle in normalized device coordinates (as GLToolbar uses).
    static void draw_ndc(float left, float top, float right, float bottom, const Style& style);

    // Toolbar look: a glass bar, and the filled blue key of a pressed / active item.
    static Style bar_style(float scale = 1.0f);
    static Style active_item_style(float scale = 1.0f);

    // Seconds since the previous begin() (clamped), for physics.
    static float frame_dt();
    static bool  reduce_motion();
};

} // namespace GUI
} // namespace Slic3r

#endif // slic3r_LiquidGlass_hpp_
