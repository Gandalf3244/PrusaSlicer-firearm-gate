#include "BlenderPanel.hpp"

#include "GUI_App.hpp"

#include <algorithm>
#include "Widgets/StateColor.hpp"

#include <wx/dc.h>
#include <wx/graphics.h>
#include <memory>
#include <wx/scrolwin.h>
#include <wx/textentry.h>
#include <wx/settings.h>

namespace Slic3r {
namespace GUI {

wxColour BlenderPanel::region_colour() { return wxColour(52, 52, 52); }

void draw_glass_panel(wxDC& dc, const wxRect& rect, double radius, const wxColour& base, bool shadow, double strength)
{
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
    if (!gc) {
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(base));
        dc.DrawRoundedRectangle(rect, radius);
        return;
    }
    gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);
    const double x = rect.x, y = rect.y, w = rect.width, h = rect.height;
    const double inset = shadow ? 3.0 : 0.0;   // room for the shadow below
    const double bx = x + 0.5, by = y + 0.5, bw = w - 1.0, bh = h - 1.0 - inset;
    const auto a = [strength](double v) { return (unsigned char)std::clamp(v * strength * 255.0, 0.0, 255.0); };

    if (shadow) {
        gc->SetPen(*wxTRANSPARENT_PEN);
        for (int i = 3; i >= 1; --i) {
            gc->SetBrush(wxBrush(wxColour(0, 0, 0, (unsigned char)(28 / i))));
            gc->DrawRoundedRectangle(bx - 0.5 * i + 1, by + i, bw + i - 2, bh, radius + i);
        }
    }
    // body
    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->SetBrush(wxBrush(base));
    gc->DrawRoundedRectangle(bx, by, bw, bh, radius);
    // light band under the top edge (glass thickness catching the light)
    const double band = std::min(bh, 26.0);
    gc->SetBrush(gc->CreateLinearGradientBrush(0, by, 0, by + band, wxColour(255, 255, 255, a(0.075)), wxColour(255, 255, 255, 0)));
    gc->DrawRoundedRectangle(bx, by, bw, band, radius);
    // glint in the upper-left corner
    gc->SetBrush(gc->CreateRadialGradientBrush(bx + radius, by + radius, bx + radius, by + radius, std::max(18.0, 3.0 * radius),
                                               wxColour(255, 255, 255, a(0.10)), wxColour(255, 255, 255, 0)));
    gc->DrawRoundedRectangle(bx, by, std::min(bw, 6.0 * radius + 40.0), std::min(bh, 6.0 * radius + 20.0), radius);
    // rim: bright towards the upper left, faint in the middle, a weaker reflection lower right
    wxGraphicsGradientStops stops(wxColour(255, 255, 255, a(0.55)), wxColour(255, 255, 255, a(0.22)));
    stops.Add(wxColour(255, 255, 255, a(0.07)), 0.45f);
    stops.Add(wxColour(255, 255, 255, a(0.05)), 0.7f);
    gc->SetPen(gc->CreatePen(wxGraphicsPenInfo().Width(1.0).LinearGradient(bx, by, bx + bw, by + bh, stops)));
    gc->SetBrush(*wxTRANSPARENT_BRUSH);
    gc->DrawRoundedRectangle(bx, by, bw, bh, radius);
}

BlenderPanel::BlenderPanel(wxWindow* parent, const wxString& title, bool auto_visibility)
    : StaticBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
    , m_title(title)
    , m_auto_visibility(auto_visibility)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    // the panel is the window colour, so controls painted in it (UpdateDarkUI) match it
    SetBackgroundColour(wxGetApp().get_window_default_clr());
    SetBackgroundColor(StateColor(wxGetApp().get_window_default_clr()));
    SetCornerRadius(1.0 * wxGetApp().em_unit());
    SetFont(wxGetApp().bold_font());
    SetForegroundColour(wxGetApp().get_label_clr_default());   // inherited by the controls created in the panel

    const int em = wxGetApp().em_unit();
    m_outer = new wxBoxSizer(wxVERTICAL);
    m_content = new wxBoxSizer(wxVERTICAL);
    m_outer->AddSpacer(header_height());
    m_outer->Add(m_content, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, int(0.8 * em));
    SetSizer(m_outer);

    Bind(wxEVT_LEFT_DOWN, &BlenderPanel::on_left_down, this);
    Bind(wxEVT_IDLE, &BlenderPanel::on_idle, this);
}

int BlenderPanel::header_height() const { return int(2.6 * wxGetApp().em_unit()); }

void BlenderPanel::sys_color_changed()
{
    SetForegroundColour(wxGetApp().get_label_clr_default());
    m_coloured_children = size_t(-1);   // recolour the controls on the next idle
    SetBackgroundColour(wxGetApp().get_window_default_clr());
    SetBackgroundColor(StateColor(wxGetApp().get_window_default_clr()));
    Refresh();
}

void BlenderPanel::doRender(wxDC& dc)
{
    // the rounded panel on the sidebar's darker background
    const wxSize sz = GetSize();
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(region_colour()));
    dc.DrawRectangle(0, 0, sz.x, sz.y);
    // Liquid Glass theme: the panel is a glass slab on the darker sidebar
    draw_glass_panel(dc, wxRect(0, 0, sz.x, sz.y), radius, wxGetApp().get_window_default_clr(), true);

    // header: disclosure triangle + title
    const int em = wxGetApp().em_unit();
    const int h = header_height();
    const int cx = int(1.2 * em), cy = h / 2;
    const int t = int(0.35 * em);
    dc.SetBrush(wxBrush(wxColour(204, 204, 204)));
    if (m_collapsed) {
        wxPoint tri[3] = { wxPoint(cx - t / 2, cy - t), wxPoint(cx - t / 2, cy + t), wxPoint(cx + t, cy) };
        dc.DrawPolygon(3, tri);
    } else {
        wxPoint tri[3] = { wxPoint(cx - t, cy - t / 2), wxPoint(cx + t, cy - t / 2), wxPoint(cx, cy + t) };
        dc.DrawPolygon(3, tri);
    }
    dc.SetFont(GetFont());
    dc.SetTextForeground(wxGetApp().get_label_clr_default());
    const wxSize ts = dc.GetTextExtent(m_title);
    dc.DrawText(m_title, int(2.2 * em), cy - ts.y / 2);
}

void BlenderPanel::on_left_down(wxMouseEvent& evt)
{
    if (evt.GetY() > header_height()) {
        evt.Skip();
        return;
    }
    m_collapsed = !m_collapsed;
    m_outer->Show(m_content, !m_collapsed, true);
    relayout();
}

void BlenderPanel::apply_text_colours(wxWindow* window)
{
    for (wxWindow* child : window->GetChildren()) {
        const wxColour c = child->GetForegroundColour();
        const int lo = std::min({ int(c.Red()), int(c.Green()), int(c.Blue()) });
        const int hi = std::max({ int(c.Red()), int(c.Green()), int(c.Blue()) });
        const bool greyish = !c.IsOk() || (hi - lo < 24 && hi < 205);
        if (greyish) {
            child->SetForegroundColour(wxGetApp().get_label_clr_default());
            child->Refresh();
        }
        // controls without a background of their own (checkboxes, labels, the object list on GTK)
        // take the panel colour instead of the toolkit's default grey; text fields keep theirs
        bool toolkit_bg = !child->UseBgCol();
#ifdef __WXGTK__
        // GTK: some widgets set the theme's window colour explicitly (BitmapToggleButton)
        toolkit_bg = toolkit_bg || child->GetBackgroundColour() == wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
#endif
        if (toolkit_bg && dynamic_cast<wxTextEntry*>(child) == nullptr) {
            child->SetBackgroundColour(wxGetApp().get_window_default_clr());
            child->Refresh();
        }
        apply_text_colours(child);
    }
}

void BlenderPanel::on_idle(wxIdleEvent& evt)
{
    evt.Skip();
    // controls are added to the panel after it is made, and some reset their colours later
    size_t count = 0;
    for (wxWindowList::compatibility_iterator n = GetChildren().GetFirst(); n; n = n->GetNext())
        count += 1 + n->GetData()->GetChildren().GetCount();
    if (count != m_coloured_children) {
        m_coloured_children = count;
        apply_text_colours(this);
    }
    if (m_collapsed || !m_auto_visibility)
        return;
    // follow the section: hidden while everything in it is hidden
    const bool any = m_content->AreAnyItemsShown();
    if (any != IsShown()) {
        Show(any);
        relayout();
    }
}

void BlenderPanel::relayout()
{
    Refresh();
    for (wxWindow* w = GetParent(); w != nullptr; w = w->GetParent()) {
        w->Layout();
        if (auto* scrolled = dynamic_cast<wxScrolledWindow*>(w)) {
            scrolled->FitInside();
            break;
        }
    }
}

} // namespace GUI
} // namespace Slic3r
