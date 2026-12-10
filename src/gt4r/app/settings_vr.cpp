// Settings > Display in a VR headset's build (settings_vr.h): the headset's own rows first (the engine's docs/dev/VR.md "Settings"),
// then the display's rows, those a headset decides itself shown as its own.

#include "gt4r/app/settings_vr.h"

#if GT3R_XR

#include "base/config.h"
#include "gt4r/race/vr_shake.h"

#include <algorithm>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace gt4r {

namespace {

using gt3r::xr::Settings;

std::string percent(float v) { return std::to_string(int(std::lround(v * 100))) + " %"; }

std::string metres(float v, const char* format = "%.1f m") {
    char b[16];
    std::snprintf(b, sizeof b, format, double(v));
    return b;
}

} // namespace

void vr_display_rows(App& app, PageRows& rows) {
    App* a = &app;
    gt3r::xr::Session* x = app.xr();
    PageRows vr;
    vr.heading("VR headset");
    // [vr] runtime: a computer with more than one kind of VR software.
    const std::vector<std::pair<std::string, std::string>> runtimes = gt3r::xr::Session::runtime_choices();
    if (!runtimes.empty()) {
        std::vector<std::pair<std::string, std::string>> options{{"auto", "Automatic"}};
        options.insert(options.end(), runtimes.begin(), runtimes.end());
        vr.pick("Headset software", options, gt3r::to_lower(app.config().get("vr", "runtime").value_or("auto")), [a](const std::string& key) {
              a->config().set("vr", "runtime", key);
              a->save_config();
          }).tag = "from the next start";
    }
    if (!x) {
        vr.info("Headset", "None found at the start: the game is in a window");
    } else {
        if (!x->runtime_name().empty()) vr.info("Running in", x->runtime_name());
        const Settings s = x->settings();
        const auto set = [a, s](auto&& change) {
            Settings n = s;
            change(n);
            a->set_xr_settings(n);
        };
        vr.choice("Races", {"On the screen", "In 3D"}, s.stereo, [set](size_t i) { set([&](Settings& n) { n.stereo = i == 1; }); });
        vr.choice("In-car view", {"Turns with the car", "Level horizon"}, s.level_horizon, [set](size_t i) { set([&](Settings& n) { n.level_horizon = i == 1; }); });
        vr.choice("Your car in the in-car view", {"Not drawn", "Its body round you"}, s.show_car, [set](size_t i) { set([&](Settings& n) { n.show_car = i == 1; }); });
        vr.choice("Steering", {"Thumbstick", "Both grips: a wheel"}, s.wheel, [set](size_t i) { set([&](Settings& n) { n.wheel = i == 1; }); });
        static constexpr int kDegrees[] = {180, 270, 360, 540, 900};
        size_t di = 0;
        for (size_t i = 0; i < 5; ++i)
            if (s.wheel_degrees >= kDegrees[i]) di = i;
        vr.choice("Wheel rotation, lock to lock", {"180 degrees", "270 degrees", "360 degrees", "540 degrees", "900 degrees"}, di,
                  [set](size_t i) { set([&](Settings& n) { n.wheel_degrees = kDegrees[i]; }); })
            .enabled = s.wheel;
        vr.slider("Screen size", s.screen_width, 1.2f, 6.0f, 0.2f, [](float v) { return metres(v); }, [set](float v) { set([&](Settings& n) { n.screen_width = v; }); });
        vr.slider("Screen distance", s.screen_distance, 1.0f, 6.0f, 0.2f, [](float v) { return metres(v); }, [set](float v) { set([&](Settings& n) { n.screen_distance = v; }); });
        vr.slider("Race display size", s.hud_width, 0.6f, 3.0f, 0.1f, [](float v) { return metres(v); }, [set](float v) { set([&](Settings& n) { n.hud_width = v; }); });
        vr.slider("Race display distance", s.hud_distance, 0.6f, 3.0f, 0.1f, [](float v) { return metres(v); }, [set](float v) { set([&](Settings& n) { n.hud_distance = v; }); });
        // (The in-car view's camera is on the car's centre line.)
        vr.choice("In-car seat", {"In the middle", "On the left", "On the right", "The car's driver's"}, size_t(s.seat_side),
                  [set](size_t i) { set([&](Settings& n) { n.seat_side = gt3r::xr::SeatSide(i); }); });
        vr.slider("Seat moved aside", s.seat_offset, 0.1f, 0.6f, 0.02f, [](float v) { return metres(v, "%.2f m"); }, [set](float v) { set([&](Settings& n) { n.seat_offset = v; }); })
            .enabled = s.seat_side == gt3r::xr::SeatSide::Left || s.seat_side == gt3r::xr::SeatSide::Right;
        vr.slider("Seat height", s.seat_height, -0.6f, 0.6f, 0.02f, [](float v) { return metres(v, "%+.2f m"); }, [set](float v) { set([&](Settings& n) { n.seat_height = v; }); });
        vr.slider("Seat forward", s.seat_forward, -0.6f, 0.6f, 0.02f, [](float v) { return metres(v, "%+.2f m"); }, [set](float v) { set([&](Settings& n) { n.seat_forward = v; }); });
        const std::vector<float>& rates = x->refresh_rates();
        if (!rates.empty()) {
            std::vector<std::string> names;
            size_t at = 0;
            for (size_t i = 0; i < rates.size(); ++i) {
                names.push_back(std::to_string(int(std::lround(rates[i]))) + " Hz");
                if (std::fabs(rates[i] - float(s.refresh_hz)) < std::fabs(rates[at] - float(s.refresh_hz))) at = i;
            }
            vr.choice("Refresh rate", names, at, [set, rates](size_t i) { set([&](Settings& n) { n.refresh_hz = int(std::lround(rates[i])); }); });
        }
        static constexpr float kScales[] = {0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f, 1.3f};
        size_t si = 0;
        for (size_t i = 0; i < 7; ++i)
            if (std::fabs(kScales[i] - s.eye_scale) < std::fabs(kScales[si] - s.eye_scale)) si = i;
        vr.choice("Eyes' resolution", {"70 %", "80 %", "90 %", "100 %", "110 %", "120 %", "130 %"}, si, [set](size_t i) { set([&](Settings& n) { n.eye_scale = kScales[i]; }); })
            .tag = "of the headset's; after a restart";
        vr.action("Recenter view", std::to_string(x->eye(0).width) + " x " + std::to_string(x->eye(0).height) + " an eye", "here, where you look now (F9)",
                  [x] { x->recenter(); });
    }
    vr.heading("Display");
    // The rows of a screen the headset decides itself.
    if (x)
        for (PageRow& r : rows.rows)
            if (r.label == "Screen" || r.label == "VSync" || r.label == "Frame rate" || r.label == "Gamma" || r.label == "3D resolution" ||
                r.label == "Dynamic resolution")
                r.enabled = false, r.value = "The headset's", r.tag.clear();
    rows.rows.insert(rows.rows.begin(), vr.rows.begin(), vr.rows.end());
}

// What the shake is set to, for the row that opens its page: "Off", a preset's name or a user slot's.
std::string vr_shake_summary(App& app) { return gt4r::race::vr_shake_label(gt4r::race::VrShakeSettings::load(app.config())); }

// The camera shake's page ([vr] shake, race/vr_shake.h), opened from Settings > Views & replays: kept in the config at once; a
// race reads them each frame. In a headset's race and in the window's, in the in-car view.
void vr_shake_rows(App& app, PageRows& vr) {
    using gt4r::race::VrShakeSettings;
    App* a = &app;
    const VrShakeSettings s = VrShakeSettings::load(app.config());
    const auto set = [a, s](auto&& change) {
        VrShakeSettings n = s;
        change(n);
        n = gt4r::race::vr_shake_remember(n, &s); // (levels of no preset go to a user slot: the one being edited, else a free one)
        n.save(a->config());
        a->save_config();
    };
    vr.heading("Camera shake (experimental)");
    vr.info("Caution", "May cause eye strain or nausea: use with care");
    vr.choice("Camera shake", {"Off", "On"}, s.on, [set](size_t i) { set([&](VrShakeSettings& n) { n.on = i == 1; }); }).tag = "in-car view; F2 in a race";
    // The presets, then the user slots that have levels.
    std::vector<std::string> names;
    std::vector<size_t> ids;
    for (size_t i = 0; i < gt4r::race::kVrShakePresets.size(); ++i) names.push_back(gt4r::race::kVrShakePresets[i].name), ids.push_back(i);
    for (size_t k = 0; k < gt4r::race::kVrShakeUserSlots; ++k)
        if (s.user[k]) names.push_back("User " + std::to_string(k + 1)), ids.push_back(gt4r::race::kVrShakeUser + k);
    const int preset = gt4r::race::vr_shake_preset_of(s);
    const size_t now = size_t(std::find(ids.begin(), ids.end(), size_t(std::max(preset, 0))) - ids.begin());
    vr.choice("Shake preset", names, std::min(now, names.size() - 1), [set, ids](size_t i) {
          set([&](VrShakeSettings& n) { n = gt4r::race::vr_shake_with_preset(n, ids[std::min(i, ids.size() - 1)]); });
      }).enabled = s.on;
    vr.info("Your presets", "Change a value to keep it as User 1, then User 2");
    const auto level = [&](const char* label, float now, float lo, float hi, float VrShakeSettings::*field) {
        vr.slider(label, now, lo, hi, 0.05f, percent, [set, field](float v) { set([&](VrShakeSettings& n) { n.*field = v; }); }).enabled = s.on;
    };
    level("Shake strength", s.head, 0, 2, &VrShakeSettings::head);
    level("Road sway", s.sway, 0, 2, &VrShakeSettings::sway);
    level("Engine vibration", s.engine, 0, 2, &VrShakeSettings::engine);
    level("Bumps, kerbs and landings", s.bumps, 0, 2, &VrShakeSettings::bumps);
    level("Shake speed", s.speed, 0.3f, 2, &VrShakeSettings::speed);
    level("Variation (randomness)", s.variation, 0, 1, &VrShakeSettings::variation);
    level("Settle on straights", s.settle, 0, 1, &VrShakeSettings::settle);
    level("Settle speed", s.settle_speed, 0.5f, 2, &VrShakeSettings::settle_speed);
    level("Cornering sensitivity", s.corner, 0.5f, 2, &VrShakeSettings::corner);
}

// The window's view of a race in a headset (the left eye under the race display): an eye's lens is off centre, so the
// middle of its picture is turned toward that eye's side (about 14 degrees on some headsets). Centred, the window shows the
// view about where the head looks, from each headset's own lens: straighter recordings of the driver's view.
void vr_window_rows(App& app, PageRows& rows) {
    App* a = &app;
    const bool on = gt3r::to_lower(app.config().get("vr", "window_crop").value_or("on")) != "off";
    rows.heading("VR");
    PageRow& crop = rows.choice("Crop", {"Off", "On"}, on ? 1 : 0, [a](size_t i) {
        a->config().set("vr", "window_crop", i == 1 ? "on" : "off");
        a->save_config();
        if (gt3r::xr::Session* x = a->xr()) set_window_crop(*x, i == 1);
    });
    crop.tag = "the desktop window";
    if constexpr (!window_crop_supported<gt3r::xr::Session>()) crop.enabled = false, crop.tag = "needs a newer engine";
    rows.info("What it does", "Centers the window on where you look, not the eye");
    rows.info("Why", "Straighter recordings: a lens's middle points to one side");
}

} // namespace gt4r

#endif // GT3R_XR
