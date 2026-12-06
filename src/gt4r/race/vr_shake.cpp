#include "gt4r/race/vr_shake.h"

#include "base/config.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace gt4r::race {

namespace {

constexpr float kTwoPi = 6.2831853f;
constexpr float kTick = 1.0f / 60;      // the race's step: the springs and the counts below are in these
constexpr float kSwayDegrees = 0.30f;   // the sway at 100 % and the top speed
constexpr float kEngineDegrees = 0.18f; // the buzz at the top of the rpm (its surge up to 2.5 times it)
constexpr float kKickDegrees = 0.9f;    // a kick of strength 1: its first swing
constexpr float kTopSpeed = 83.3f;      // m/s (300 km/h): the sway's full size
constexpr float kSwayAtRest = 0.1f;     // the share of the sway standing still
constexpr float kSpringHz = 6.0f;
constexpr float kSpringDamping = 0.22f;
constexpr float kBumpTravel = 0.012f;   // m: a wheel's suspension this far from its own average is a bump
constexpr float kBumpFull = 0.03f;      // m beyond that: a kick of strength 1

float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// Two sines of different frequencies (Hz), the second a third the size: a wobble that does not soon repeat.
float wobble(float t, float hz1, float hz2, float phase) { return std::sin(kTwoPi * hz1 * t + phase) + 0.33f * std::sin(kTwoPi * hz2 * t + phase * 2.3f); }

// A number of -1 .. 1 for the whole number `i` of stream `stream`: the same each time, without a pattern.
float hashed(int i, std::uint32_t stream) {
    std::uint32_t h = std::uint32_t(i) * 0x9E3779B1u ^ stream * 0x85EBCA77u;
    h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
    return float(h & 0xFFFFFF) / float(0x800000) - 1;
}

// Smooth random wander about 0 (-1 .. 1) at about `hz` changes a second: hashed points eased into each other.
float wander(float t, float hz, std::uint32_t stream) {
    const float x = t * hz, f = x - std::floor(x);
    const int i = int(std::floor(x));
    const float e = f * f * (3 - 2 * f);
    return hashed(i, stream) + (hashed(i + 1, stream) - hashed(i, stream)) * e;
}

// Two wanders, the second faster and a third the size: as wide as wobble's sines.
float wander2(float t, float hz, std::uint32_t stream) { return wander(t, hz, stream) + 0.33f * wander(t, hz * 2.7f, stream + 101); }

float percent(const gt3r::IniDocument& c, const char* key, float otherwise, float lo, float hi) {
    const std::optional<std::string> v = c.get("vr", key);
    if (!v) return otherwise;
    char* end = nullptr;
    const float p = std::strtof(v->c_str(), &end);
    if (end == v->c_str() || !std::isfinite(p)) return otherwise;
    return clampf(p / 100, lo, hi);
}

std::string percent_text(float v) { return std::to_string(int(std::lround(v * 100))); }

} // namespace

VrShakeSettings VrShakeSettings::load(const gt3r::IniDocument& c) {
    VrShakeSettings s;
    s.on = gt3r::to_lower(c.get("vr", "shake").value_or("off")) == "on";
    s.head = percent(c, "shake_head", s.head, 0, 2);
    s.sway = percent(c, "shake_sway", s.sway, 0, 2);
    s.engine = percent(c, "shake_engine", s.engine, 0, 2);
    s.bumps = percent(c, "shake_bumps", s.bumps, 0, 2);
    s.settle = percent(c, "shake_settle", s.settle, 0, 1);
    s.settle_speed = percent(c, "shake_settle_speed", s.settle_speed, 0.5f, 2);
    s.corner = percent(c, "shake_corner", s.corner, 0.5f, 2);
    s.speed = percent(c, "shake_speed", s.speed, 0.3f, 2);
    s.variation = percent(c, "shake_variation", s.variation, 0, 1);
    return s;
}

void VrShakeSettings::save(gt3r::IniDocument& c) const {
    c.set("vr", "shake", on ? "on" : "off");
    c.set("vr", "shake_head", percent_text(head));
    c.set("vr", "shake_sway", percent_text(sway));
    c.set("vr", "shake_engine", percent_text(engine));
    c.set("vr", "shake_bumps", percent_text(bumps));
    c.set("vr", "shake_settle", percent_text(settle));
    c.set("vr", "shake_settle_speed", percent_text(settle_speed));
    c.set("vr", "shake_corner", percent_text(corner));
    c.set("vr", "shake_speed", percent_text(speed));
    c.set("vr", "shake_variation", percent_text(variation));
}

int vr_shake_preset_of(const VrShakeSettings& s) {
    const auto same = [](float a, float b) { return std::fabs(a - b) < 0.005f; };
    for (size_t i = 0; i < kVrShakePresets.size(); ++i) {
        const VrShakePreset& p = kVrShakePresets[i];
        if (same(s.head, p.head) && same(s.sway, p.sway) && same(s.engine, p.engine) && same(s.bumps, p.bumps)) return int(i);
    }
    return -1;
}

VrShakeSettings vr_shake_with_preset(VrShakeSettings s, size_t i) {
    const VrShakePreset& p = kVrShakePresets[std::min(i, kVrShakePresets.size() - 1)];
    s.head = p.head, s.sway = p.sway, s.engine = p.engine, s.bumps = p.bumps;
    return s;
}

VrShakeSettings vr_shake_next(VrShakeSettings s) {
    const int at = vr_shake_preset_of(s);
    if (!s.on) {
        s.on = true;
        return at < 0 ? vr_shake_with_preset(s, 0) : s; // (back on as it was)
    }
    if (at < 0) return vr_shake_with_preset(s, 0);
    if (size_t(at) + 1 >= kVrShakePresets.size()) {
        s.on = false;
        return vr_shake_with_preset(s, 0); // (the next press starts from the first preset)
    }
    return vr_shake_with_preset(s, size_t(at) + 1);
}

std::string vr_shake_label(const VrShakeSettings& s) {
    if (!s.on) return "Off";
    const int at = vr_shake_preset_of(s);
    return at < 0 ? "Custom" : kVrShakePresets[size_t(at)].name;
}

void VrShake::kick(float strength, float pitch, float yaw, float roll) {
    const float omega = kTwoPi * kSpringHz * pace_; // (the same first swing at any pace)
    if (variation_ > 0) {
        // Each kick its own: its strength 1 -/+ half the variation, its direction a little turned.
        const auto draw = [this] {
            random_ ^= random_ << 13, random_ ^= random_ >> 17, random_ ^= random_ << 5;
            return float(random_ & 0xFFFF) / 32768.0f - 1; // -1 .. 1
        };
        strength *= 1 + 0.5f * variation_ * draw();
        pitch += 0.4f * variation_ * draw(), yaw += 0.4f * variation_ * draw(), roll += 0.4f * variation_ * draw();
    }
    kick_vel_[0] += strength * pitch * kKickDegrees * omega;
    kick_vel_[1] += strength * yaw * kKickDegrees * omega;
    kick_vel_[2] += strength * roll * kKickDegrees * omega;
}

void VrShake::step_springs() {
    const float omega = kTwoPi * kSpringHz * pace_, stiffness = omega * omega, damping = 2 * kSpringDamping * omega;
    for (size_t i = 0; i < 3; ++i) {
        kick_vel_[i] += (-stiffness * kick_pos_[i] - damping * kick_vel_[i]) * kTick;
        kick_pos_[i] = clampf(kick_pos_[i] + kick_vel_[i] * kTick, -4, 4);
    }
}

void VrShake::step(const CarState& car, float seconds, const VrShakeSettings& s) {
    carry_ = std::min(carry_ + std::max(seconds, 0.0f), 0.25f);
    while (carry_ >= kTick * 0.999f) {
        carry_ -= kTick;
        tick(car, s);
    }
}

void VrShake::idle(float seconds) {
    alive_ = false, speed_ = 0, demand_ = 0;
    rpm_seen_ = travel_seen_ = heading_seen_ = false;
    air_ticks_ = 0, prev_gear_ = -100;
    carry_ = std::min(carry_ + std::max(seconds, 0.0f), 0.25f);
    while (carry_ >= kTick * 0.999f) {
        carry_ -= kTick;
        time_ = std::fmod(time_ + kTick * pace_, 3600.0f);
        step_springs();
    }
}

void VrShake::tick(const CarState& car, const VrShakeSettings& s) {
    pace_ = clampf(s.speed, 0.3f, 2);
    variation_ = clampf(s.variation, 0, 1);
    time_ = std::fmod(time_ + kTick * pace_, 3600.0f); // (the sines' arguments kept small)
    alive_ = true;
    speed_ = std::fabs(car.speed);
    const float moving = clampf((speed_ - 4) / 7, 0, 1); // no kick below about 15 km/h, full from about 40 km/h

    // The engine: the rpm smoothed, how fast it climbs, the pedal, the top of the rpm the car has reached.
    const float rpm_now = std::max(car.engine_rpm, 0.0f);
    if (!rpm_seen_) rpm_seen_ = true, rpm_ = rpm_now;
    const float rpm_before = rpm_;
    rpm_ += (rpm_now - rpm_) * 0.35f;
    rpm_peak_ = std::max(rpm_peak_, rpm_);
    const float rise = (rpm_ - rpm_before) / kTick / 6000; // 1: 6000 rpm a second
    const float surge_to = clampf(rise, 0, 1);
    surge_ = surge_to > surge_ ? surge_to : surge_ * 0.94f;
    throttle_ = clampf(car.throttle, 0, 1);
    limiter_ = rpm_now >= rpm_peak_ * 0.985f && rpm_peak_ > 3000 && throttle_ > 0.9f;
    const float share = clampf(rpm_ / rpm_peak_, 0, 1);
    // (At most 28 Hz: the shake is stepped 60 times a second, and a faster buzz would show as a slow, uneven wobble.)
    const float hz = std::min((9 + 15 * share) * pace_, 28.0f);
    phase_a_ = std::fmod(phase_a_ + kTwoPi * hz * kTick, 1000 * kTwoPi);
    phase_b_ = std::fmod(phase_b_ + kTwoPi * hz * 1.37f * kTick, 1000 * kTwoPi);

    // The bumps: each wheel's suspension against its own average (about 0.3 s: a bend's slow lean is the average's, a kerb
    // or a bump is not).
    bool any_ground = false;
    for (size_t w = 0; w < 4; ++w) {
        const WheelState& wh = car.wheels[w];
        any_ground = any_ground || wh.on_ground;
        if (!travel_seen_ || !wh.on_ground) travel_avg_[w] = wh.travel;
        const float dev = wh.travel - travel_avg_[w];
        const bool hot = std::fabs(dev) > kBumpTravel;
        if (hot && !wheel_hot_[w] && travel_seen_) {
            const float over = (std::fabs(dev) - kBumpTravel) / kBumpFull * (dev > 0 ? 1.0f : -1.0f);
            const float front = w < 2 ? 1.0f : -1.0f, left = (w & 1) ? -1.0f : 1.0f;
            kick(clampf(over, -1.5f, 1.5f) * 1.2f * moving, 0.7f * front, 0.25f * left, 0.8f * left);
        }
        wheel_hot_[w] = hot;
        travel_avg_[w] += (wh.travel - travel_avg_[w]) * 0.06f;
    }
    travel_seen_ = true;
    // A landing: every wheel off the ground a while, then back on it.
    if (!any_ground) {
        ++air_ticks_;
        fall_speed_ = std::max(fall_speed_, -car.velocity.y);
    } else {
        if (air_ticks_ > 4) kick(1.6f * clampf(std::max(float(air_ticks_) / 30, fall_speed_ / 6), 0.3f, 2), 1, 0, 0.2f);
        air_ticks_ = 0, fall_speed_ = 0;
    }
    // A gear change (not the first step's gear).
    if (prev_gear_ != -100 && car.gear != prev_gear_) kick(0.5f, 1, 0, 0.2f);
    prev_gear_ = car.gear;

    step_springs();

    // The demand: what the driver asks of the car. Each part is 0 below its threshold and 1 at its full value; a straight at a
    // steady speed has none of them.
    const float corner = clampf(s.corner, 0.25f, 4);
    float yaw_rate = 0; // rad/s, from the heading's change
    if (heading_seen_) {
        const float cross = prev_forward_.z * car.forward.x - prev_forward_.x * car.forward.z;
        const float dot = prev_forward_.x * car.forward.x + prev_forward_.z * car.forward.z;
        yaw_rate = std::atan2(cross, dot) / kTick;
    }
    prev_forward_ = car.forward, heading_seen_ = true;
    const float ramp = clampf((std::fabs(rise) - 0.05f) / 0.4f, 0, 1);
    const float steer = clampf((std::fabs(car.steer) * corner - 0.13f) / 0.4f, 0, 1);
    const float yaw = clampf((std::fabs(yaw_rate) * corner - 0.05f) / 0.35f, 0, 1);
    const float lateral = clampf((std::fabs(car.accel_side) / 9.81f * corner - 0.15f) / 0.4f, 0, 1);
    const float brake = clampf(car.brake, 0, 1) * 0.8f;
    const float event = clampf(std::sqrt(kick_pos_[0] * kick_pos_[0] + kick_pos_[1] * kick_pos_[1] + kick_pos_[2] * kick_pos_[2]) / 0.5f, 0, 1);
    const float want = std::max({ramp, steer, yaw, lateral, brake, event});
    // It wakes in about 0.15 s and calms in about 1 s (both scaled by the settling speed).
    const float tau = (want > demand_ ? 0.15f : 1.0f) / clampf(s.settle_speed, 0.25f, 4);
    demand_ += (want - demand_) * (1 - std::exp(-kTick / tau));
}

std::array<float, 3> VrShake::rotation(const VrShakeSettings& s) const {
    std::array<float, 3> out{};
    if (!s.on) return out;
    // What the eye gets of the steady layers: all of them when the driver asks much of the car, less on a straight.
    const float settle = clampf(s.settle, 0, 1);
    const float sway_share = (1 - settle) + settle * demand_;
    const float engine_share = clampf(1 - std::min(1.0f, settle / 0.65f) * (1 - demand_), 0, 1);

    const float ratio = std::min(1.0f, speed_ / kTopSpeed);
    const float growth = kSwayAtRest + (1 - kSwayAtRest) * ratio * ratio; // (as drag: with the square of the speed)
    // The sway's size comes and goes; with variation it also drifts at random (0.3 .. 1.6 of its size at the most).
    const float v = clampf(s.variation, 0, 1);
    const float swell = (0.65f + 0.35f * std::sin(kTwoPi * 0.37f * time_)) * (1 + 0.6f * v * wander(time_, 0.5f, 7));
    const float live = alive_ ? 1.0f : 0.0f;
    const float sway = live * kSwayDegrees * s.sway * growth * swell / 1.33f;
    const float share = clampf(rpm_ / rpm_peak_, 0, 1);
    const float engine = live * kEngineDegrees * s.engine * (0.25f + 0.75f * share) * (0.5f + 0.5f * throttle_) * (1 + 1.5f * surge_) * (limiter_ ? 1.4f : 1.0f) *
                         (1 + 0.5f * v * wander(time_, 3.0f, 11));
    // The sway's path: the steady waves, turned into a random wander as the variation grows.
    const auto path = [&](float hz1, float hz2, float phase, std::uint32_t stream) { return (1 - v) * wobble(time_, hz1, hz2, phase) + v * wander2(time_, hz1 * 1.6f, stream); };
    const std::array<float, 3> sways{sway * path(0.45f, 1.3f, 0.7f, 1), sway * 0.5f * path(0.6f, 1.7f, 2.1f, 2), sway * 0.8f * path(0.8f, 2.1f, 4.2f, 3)};
    const std::array<float, 3> buzz{engine * std::sin(phase_a_), engine * 0.3f * std::sin(phase_b_ * 0.7f), engine * 0.8f * std::sin(phase_b_ + 1.1f)};
    for (size_t i = 0; i < 3; ++i)
        out[i] = clampf((sway_share * sways[i] + engine_share * buzz[i] + s.bumps * kick_pos_[i]) * s.head, -kVrShakeMaxDegrees, kVrShakeMaxDegrees);
    return out;
}

gt3r::render::Mat4 VrShake::matrix(const VrShakeSettings& s) const {
    const std::array<float, 3> r = rotation(s);
    constexpr float kRad = 3.14159265f / 180;
    return gt3r::render::rotate_z(r[2] * kRad) * gt3r::render::rotate_y(r[1] * kRad) * gt3r::render::rotate_x(r[0] * kRad);
}

} // namespace gt4r::race
