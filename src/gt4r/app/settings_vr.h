#pragma once

// Settings > Display in a VR headset's build (settings_vr.cpp): the headset's rows ([vr] in config.ini, the engine's
// xr::Settings) at the top, and the rows of a screen it has no use for shown as the headset's.

#include "gt4r/app/app.h"
#include "gt4r/app/page.h"

namespace gt4r {

#if GT3R_XR
void vr_display_rows(App& app, PageRows& rows);
// Settings > Views & replays > Camera shake: the shake's page ([vr] shake), and what the row that opens it says.
void vr_shake_rows(App& app, PageRows& rows);
std::string vr_shake_summary(App& app);
// Settings > Views & replays > VR: the desktop window's crop of the headset's view ([vr] window_crop).
void vr_window_rows(App& app, PageRows& rows);
// The engine centres the window's view where the head looks (xr::Session::set_mirror_centered): engines without it show
// the eye's whole picture, and the Crop row says so.
template <class S> constexpr bool window_crop_supported() { return requires(S& s) { s.set_mirror_centered(true); }; }
template <class S> void set_window_crop(S& session, bool on) {
    if constexpr (window_crop_supported<S>()) session.set_mirror_centered(on);
}
#else
inline void vr_display_rows(App&, PageRows&) {}
inline void vr_shake_rows(App&, PageRows&) {}
inline void vr_window_rows(App&, PageRows&) {}
#endif

} // namespace gt4r
