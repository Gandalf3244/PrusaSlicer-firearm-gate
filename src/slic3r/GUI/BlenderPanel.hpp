#ifndef slic3r_BlenderPanel_hpp_
#define slic3r_BlenderPanel_hpp_

// Blender theme: a sidebar section drawn as a Blender properties panel - a rounded panel in the
// window colour on the darker sidebar, with a "▾ Title" header that folds it. The panel hides
// itself while everything in it is hidden (sections show and hide their controls themselves).

#include "Widgets/StaticBox.hpp"

#include <wx/sizer.h>

namespace Slic3r {
namespace GUI {

// Liquid Glass styling for wx-drawn surfaces (sidebar panels, top bar tabs): a rounded body in
// `base`, a light band under the top edge, a rim lit from the upper left, a glint, and (optional)
// a soft drop shadow. The inside stays `base`, so native controls painted in it blend in.
void draw_glass_panel(wxDC& dc, const wxRect& rect, double radius, const wxColour& base, bool shadow, double strength = 1.0);

class BlenderPanel : public StaticBox
{
public:
    // auto_visibility: the panel shows / hides itself with its content (else its owner does)
    BlenderPanel(wxWindow* parent, const wxString& title, bool auto_visibility = false);

    // Add the section's controls here (they are children of this panel).
    wxBoxSizer* content() { return m_content; }
    void set_title(const wxString& title) { m_title = title; Refresh(); }
    void sys_color_changed();

    // The darker sidebar background the panels sit on.
    static wxColour region_colour();

protected:
    void doRender(wxDC& dc) override;

private:
    void on_left_down(wxMouseEvent& evt);
    void on_idle(wxIdleEvent& evt);
    int  header_height() const;
    void relayout();
    // Readable text: the grey (unset or system) foreground of the controls in the panel is
    // replaced by the label colour; coloured text (e.g. the filament name) is left alone.
    void apply_text_colours(wxWindow* window);

    size_t      m_coloured_children{ size_t(-1) };

    wxString    m_title;
    wxBoxSizer* m_outer{ nullptr };
    wxBoxSizer* m_content{ nullptr };
    bool        m_collapsed{ false };
    bool        m_auto_visibility{ false };
};

} // namespace GUI
} // namespace Slic3r

#endif // slic3r_BlenderPanel_hpp_
