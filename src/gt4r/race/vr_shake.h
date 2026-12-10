#pragma once

// The camera shake (experimental, docs/VR.md "Camera shake"): in the in-car view the view is turned by a small shake read from
// the car, for a more vivid drive. In a headset it is drawn into each eye's picture (the headset's own pose stays the
// player's head). Off unless [vr] shake = on. Three layers, each a small turn (pitch, yaw, roll) in degrees:
//   road sway  slow wobbles (0.4 .. 2 Hz) under a swell, growing with the square of the speed;
//   engine     a fast, small buzz (9 .. 24 Hz) that follows the rpm, surging while it climbs and stronger at the top;
//   bumps      kicks on springs of about 6 Hz: a wheel's suspension jumping (a kerb, a bump, a dip),
//              a landing, a gear change. Hits are not among them: the in-car view's own jolt (drive_camera.h) shows those.
// On a straight at a steady speed the steady layers calm down ([vr] shake_settle), and they wake in a bend, under braking,
// on a hard climb of the rpm or a kick.

#include "gt4r/race/simulation.h"

#include "render/math3d.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace gt3r {
class IniDocument;
}

namespace gt4r::race {

// The four levels a preset sets (and a user slot keeps).
struct VrShakeLevels {
    float head, sway, engine, bumps;
    bool operator==(const VrShakeLevels&) const = default;
};

// [vr] shake and its levels (percent in the file; 1 = 100 % here).
struct VrShakeSettings {
    bool on = false;
    float head = 0.6f;          // shake_head: the whole shake, 0 .. 2
    float sway = 0.6f;          // shake_sway: the road sway, 0 .. 2
    float engine = 0.6f;        // shake_engine: the engine's buzz, 0 .. 2
    float bumps = 0.6f;         // shake_bumps: the kicks, 0 .. 2
    float settle = 0.65f;       // shake_settle: how far the steady layers calm on a straight, 0 .. 1 (the buzz is still from 0.65)
    float settle_speed = 1.0f;  // shake_settle_speed: how fast they calm (about 1 s) and wake (about 0.15 s), 0.5 .. 2
    float corner = 1.0f;        // shake_corner: how early a bend wakes them, 0.5 .. 2
    float speed = 0.5f;         // shake_speed: the whole shake's pace (the sway's, the buzz's and the kicks' springs), 0.3 .. 2
    float variation = 0.5f;     // shake_variation: how irregular it is, 0 .. 1 (0: the same drive shakes the same way each time;
                                // 1: the sway wanders at random, the sway's and the buzz's sizes drift, each kick differs)
    // The user slots, User 1 ([vr] shake_custom_head .. shake_custom_bumps) and User 2 (shake_user2_...): levels set by hand that no
    // preset has, kept while another preset is chosen. None until levels of no preset have been set.
    std::array<std::optional<VrShakeLevels>, 2> user;
    bool operator==(const VrShakeSettings&) const = default;

    static VrShakeSettings load(const gt3r::IniDocument& config);
    void save(gt3r::IniDocument& config) const;
};

// The presets: the four levels (head, sway, engine, bumps) together.
struct VrShakePreset {
    const char* name;
    float head, sway, engine, bumps;
};
inline constexpr std::array<VrShakePreset, 2> kVrShakePresets{{
    {"Subtle", 0.6f, 0.6f, 0.6f, 0.6f},
    {"Bumps and shifts", 1.0f, 0.0f, 0.0f, 1.0f}, // only the kicks: bumps, kerbs, landings and gear changes
}};
// The index of the first user slot in the preset row and F2's cycle: after the presets (User 1 is kVrShakeUser, User 2 the next).
inline constexpr size_t kVrShakeUser = kVrShakePresets.size();
inline constexpr size_t kVrShakeUserSlots = 2;
// The preset the levels are (its index: a preset's, or kVrShakeUser + the slot whose levels they are), or -1: none of them.
int vr_shake_preset_of(const VrShakeSettings& s);
// `s` with its levels kept when they are no preset's, if they are not already: in the user slot `before`'s levels were (the slot
// being edited), else the first free one, else the last. `before`: the settings the change started from, or null.
VrShakeSettings vr_shake_remember(VrShakeSettings s, const VrShakeSettings* before = nullptr);
// The levels of preset `i` (kVrShakeUser + slot: that slot's, if it has some); the rest of `s` kept.
VrShakeSettings vr_shake_with_preset(VrShakeSettings s, size_t i);
// The next step of F2's cycle: off, then each preset in turn, then the user slots that have levels, then off again.
VrShakeSettings vr_shake_next(VrShakeSettings s);
// What the shake is set to, for the player: "Off", a preset's name, "User 1" or "User 2".
std::string vr_shake_label(const VrShakeSettings& s);

inline constexpr float kVrShakeMaxDegrees = 3.0f; // an axis's turn at most

class VrShake {
public:
    // A step of the car's state (`seconds` since the last; the race's steps are 1/60 s).
    void step(const CarState& car, float seconds, const VrShakeSettings& s);
    // The car is gone (another view, a replay): the kicks ring out without new ones, the steady layers stop.
    void idle(float seconds);
    void reset() { *this = VrShake(); }

    // The turn now in degrees: pitch (about the head's x, right), yaw (about y, up), roll (about z, back); 0 when off.
    std::array<float, 3> rotation(const VrShakeSettings& s) const;
    // The same as a matrix, for the seated space's place: place * turn * eye.
    gt3r::render::Mat4 matrix(const VrShakeSettings& s) const;
    // How much the driver asks of the car (0 on a straight at a steady speed, towards 1 in a bend), smoothed.
    float demand() const { return demand_; }

private:
    void tick(const CarState& car, const VrShakeSettings& s);
    void step_springs();
    void kick(float strength, float pitch, float yaw, float roll);

    bool alive_ = false;
    float time_ = 0;  // the sway's clock: seconds at the shake's pace
    float pace_ = 1;  // [vr] shake_speed, as last stepped
    float variation_ = 0; // [vr] shake_variation, as last stepped
    std::uint32_t random_ = 0x9E3779B9u; // the kicks' own draws
    float carry_ = 0; // seconds not yet stepped
    float speed_ = 0;
    float demand_ = 0;
    // the engine
    bool rpm_seen_ = false;
    float rpm_ = 0, rpm_peak_ = 3000, surge_ = 0, throttle_ = 0;
    bool limiter_ = false;
    float phase_a_ = 0, phase_b_ = 0;
    // the kicks
    std::array<float, 3> kick_pos_{}, kick_vel_{};
    std::array<float, 4> travel_avg_{};
    std::array<bool, 4> wheel_hot_{};
    bool travel_seen_ = false;
    int air_ticks_ = 0;
    float fall_speed_ = 0;
    int prev_gear_ = -100;
    bool heading_seen_ = false;
    Vec3 prev_forward_{0, 0, 1};
};

} // namespace gt4r::race
