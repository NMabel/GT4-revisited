// The VR camera shake (src/gt4r/race/vr_shake.h): its settings and the shake it makes from the car's state.

#include "test_framework.h"

#include "base/config.h"
#include "gt4r/race/vr_shake.h"

#include <cmath>

using gt4r::race::CarState;
using gt4r::race::VrShake;
using gt4r::race::VrShakeSettings;

namespace {

constexpr float kStep = 1.0f / 60;

// A car on the ground going straight ahead along +z at `speed` m/s, in 4th at 5000 rpm on a steady throttle.
CarState cruising(float speed) {
    CarState c;
    c.speed = speed, c.velocity = {0, 0, speed};
    c.engine_rpm = 5000, c.gear = 4, c.throttle = 0.6f;
    for (auto& w : c.wheels) w.on_ground = true, w.travel = 0.02f;
    return c;
}

VrShakeSettings on(float level = 1) {
    VrShakeSettings s;
    s.on = true, s.head = s.sway = s.engine = s.bumps = level;
    s.speed = 1, s.variation = 0; // (the plain shake: the tests that want a pace or randomness set it)
    return s;
}

float size(const std::array<float, 3>& r) { return std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); }

// The largest turn over `steps` steps of `car`.
float largest(VrShake& v, const CarState& car, const VrShakeSettings& s, int steps) {
    float most = 0;
    for (int i = 0; i < steps; ++i) {
        v.step(car, kStep, s);
        most = std::max(most, size(v.rotation(s)));
    }
    return most;
}

} // namespace

TEST(vr_shake_settings) {
    gt3r::IniDocument d;
    const VrShakeSettings s = VrShakeSettings::load(d);
    CHECK(!s.on);
    CHECK(gt4r::race::vr_shake_preset_of(s) == 0); // (Subtle's levels)
    CHECK(std::fabs(s.settle - 0.65f) < 1e-6f && s.settle_speed == 1 && s.corner == 1);
    // Round trip.
    VrShakeSettings t = gt4r::race::vr_shake_with_preset(s, 2);
    t.on = true, t.settle = 0.25f, t.settle_speed = 2, t.corner = 1.5f, t.speed = 0.5f, t.variation = 0.4f;
    t.save(d);
    CHECK(d.get("vr", "shake") == std::optional<std::string>("on"));
    CHECK(d.get("vr", "shake_bumps") == std::optional<std::string>("180"));
    CHECK(VrShakeSettings::load(gt3r::IniDocument::parse(d.serialize())) == t);
    // Out of range and unreadable: clamped, or the default.
    d.set("vr", "shake_head", "900"), d.set("vr", "shake_settle", "-5"), d.set("vr", "shake_corner", "fast"), d.set("vr", "shake", "ON");
    d.set("vr", "shake_speed", "10"), d.set("vr", "shake_variation", "250");
    const VrShakeSettings u = VrShakeSettings::load(d);
    CHECK(u.on && u.head == 2 && u.settle == 0 && u.corner == 1);
    CHECK(std::fabs(u.speed - 0.3f) < 1e-6f && u.variation == 1);
    CHECK(VrShakeSettings::load(gt3r::IniDocument{}).speed == 0.5f && VrShakeSettings::load(gt3r::IniDocument{}).variation == 0.5f);
}

TEST(vr_shake_presets) {
    VrShakeSettings s;
    CHECK(gt4r::race::vr_shake_label(s) == "Off");
    // F2's cycle: on at the first preset, each in turn, then off.
    const char* want[] = {"Subtle", "Road", "Rally", "Earthquake", "Off", "Subtle"};
    for (const char* w : want) {
        s = gt4r::race::vr_shake_next(s);
        CHECK(gt4r::race::vr_shake_label(s) == w);
    }
    // Levels of no preset: Custom; the next press goes to the first preset.
    s.sway = 1.37f;
    CHECK(gt4r::race::vr_shake_preset_of(s) == -1 && gt4r::race::vr_shake_label(s) == "Custom");
    CHECK(gt4r::race::vr_shake_label(gt4r::race::vr_shake_next(s)) == "Subtle");
    // Off keeps the custom levels; on again brings them back as they were.
    s.on = false;
    const VrShakeSettings back = gt4r::race::vr_shake_next(s);
    CHECK(back.on && gt4r::race::vr_shake_label(back) == "Subtle");
    // The settling is not part of a preset.
    VrShakeSettings r = on();
    r.settle = 0.1f;
    CHECK(gt4r::race::vr_shake_with_preset(r, 3).settle == 0.1f);
    r.speed = 2;
    CHECK(gt4r::race::vr_shake_with_preset(r, 3).speed == 2 && gt4r::race::vr_shake_preset_of(gt4r::race::vr_shake_with_preset(r, 3)) == 3);
}

TEST(vr_shake_off_is_still) {
    VrShake v;
    VrShakeSettings off = on(2);
    off.on = false;
    CarState c = cruising(60);
    for (int i = 0; i < 120; ++i) v.step(c, kStep, off);
    CHECK(size(v.rotation(off)) == 0);
    const gt3r::render::Mat4 m = v.matrix(off);
    const gt3r::render::Mat4 id = gt3r::render::Mat4::identity();
    bool same = true;
    for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 4; ++k) same = same && std::fabs(m.at(r, k) - id.at(r, k)) < 1e-6f;
    CHECK(same);
    // Every level at 0: still too.
    VrShake z;
    CHECK(largest(z, c, on(0), 120) == 0);
}

TEST(vr_shake_bounded) {
    // The worst a car can do, at the top levels: every axis within its limit.
    VrShake v;
    VrShakeSettings s = on(2);
    s.variation = 1, s.speed = 0.3f;
    CarState c = cruising(90);
    c.throttle = 1;
    for (int i = 0; i < 600; ++i) {
        c.engine_rpm = 1000.0f + float(i % 60) * 150;
        c.gear = 1 + (i / 10) % 6;
        for (size_t w = 0; w < 4; ++w) c.wheels[w].travel = (i + int(w)) % 3 == 0 ? 0.1f : -0.05f, c.wheels[w].on_ground = i % 40 > 8;
        v.step(c, kStep, s);
        for (float a : v.rotation(s)) CHECK(std::fabs(a) <= gt4r::race::kVrShakeMaxDegrees);
    }
}

TEST(vr_shake_sway_grows_with_speed) {
    VrShakeSettings s = on();
    s.engine = 0, s.settle = 0;
    VrShake slow, fast;
    const float a = largest(slow, cruising(10), s, 300), b = largest(fast, cruising(70), s, 300);
    CHECK(a > 0);
    CHECK(b > 4 * a);
}

TEST(vr_shake_bump_kicks_and_dies_away) {
    VrShakeSettings s = on();
    s.sway = s.engine = 0;
    VrShake v;
    CarState c = cruising(25);
    CHECK(largest(v, c, s, 60) < 1e-4f); // nothing to kick
    c.wheels[0].travel += 0.05f;         // the front left wheel up a kerb
    const float kicked = largest(v, c, s, 10);
    CHECK(kicked > 0.3f);
    c.wheels[0].travel -= 0.05f;
    largest(v, c, s, 240);
    CHECK(size(v.rotation(s)) < 0.02f);
    // Standing nearly still: no kick.
    VrShake w;
    CarState p = cruising(2);
    largest(w, p, s, 60);
    p.wheels[1].travel += 0.05f;
    CHECK(largest(w, p, s, 10) < 1e-4f);
}

TEST(vr_shake_gear_and_landing) {
    VrShakeSettings s = on();
    s.sway = s.engine = 0;
    VrShake v;
    CarState c = cruising(30);
    largest(v, c, s, 30);
    c.gear = 5;
    v.step(c, kStep, s), v.step(c, kStep, s);
    CHECK(std::fabs(v.rotation(s)[0]) > 0.1f); // the gear change nods the view
    // A landing after a jump.
    VrShake l;
    largest(l, c, s, 30);
    for (auto& w : c.wheels) w.on_ground = false;
    c.velocity.y = -4;
    largest(l, c, s, 20);
    for (auto& w : c.wheels) w.on_ground = true;
    c.velocity.y = 0;
    CHECK(largest(l, c, s, 10) > 0.5f);
}

TEST(vr_shake_no_kick_from_hits) {
    // A hit alone (the in-car view's own jolt shows it): no kick of the shake's.
    VrShakeSettings s = on();
    s.sway = s.engine = 0;
    VrShake v;
    CarState c = cruising(40);
    largest(v, c, s, 30);
    c.contact = 1, c.contact_kind = 1, c.wall_hit = 90000, c.jolt = true, c.jolt_forward = -8;
    c.speed = 20, c.velocity = {0, 0, 20};
    CHECK(largest(v, c, s, 20) < 1e-4f);
}

TEST(vr_shake_settles_on_straights) {
    VrShakeSettings s = on();
    s.settle = 1;
    VrShake straight, bend;
    CarState c = cruising(50);
    const float calm = (largest(straight, c, s, 300), largest(straight, c, s, 120));
    c.steer = 0.6f, c.accel_side = 9;
    const float busy = (largest(bend, c, s, 300), largest(bend, c, s, 120));
    CHECK(straight.demand() < 0.05f && bend.demand() > 0.9f);
    CHECK(busy > 2 * calm);
}

// How often a layer's turn about x changes direction over `steps` steps: its pace.
int turns(VrShake& v, const CarState& c, const VrShakeSettings& s, int steps) {
    int n = 0;
    float last = 0, before = 0;
    for (int i = 0; i < steps; ++i) {
        v.step(c, kStep, s);
        const float now = v.rotation(s)[0];
        if (i > 1 && (now - last) * (last - before) < 0) ++n;
        before = last, last = now;
    }
    return n;
}

TEST(vr_shake_speed) {
    // The road sway alone at half and twice the pace: about four times as many swings at the fast pace.
    VrShakeSettings s = on();
    s.engine = s.bumps = 0, s.settle = 0;
    VrShakeSettings slow = s, fast = s;
    slow.speed = 0.5f, fast.speed = 2;
    VrShake a, b;
    const CarState c = cruising(70);
    const int n_slow = turns(a, c, slow, 600), n_fast = turns(b, c, fast, 600);
    CHECK(n_slow > 0 && n_fast > 2 * n_slow);
    // A kick rings out sooner at a fast pace, its first swing as large.
    VrShakeSettings k = on();
    k.sway = k.engine = 0;
    VrShake p, q;
    CarState d = cruising(30);
    VrShakeSettings ks = k, kf = k;
    ks.speed = 0.5f, kf.speed = 2;
    largest(p, d, ks, 30), largest(q, d, kf, 30);
    d.gear = 5;
    const float big_slow = largest(p, d, ks, 40), big_fast = largest(q, d, kf, 40);
    CHECK(std::fabs(big_slow - big_fast) < 0.25f * big_fast);
    CHECK(size(q.rotation(kf)) < size(p.rotation(ks)));
}

TEST(vr_shake_variation) {
    // No variation: the steady waves, as before; full: another path, about as large, that does not repeat the waves'.
    VrShakeSettings steady = on(), wild = on();
    steady.settle = wild.settle = 0, steady.bumps = wild.bumps = 0;
    wild.variation = 1;
    VrShake a, b;
    const CarState c = cruising(70);
    float diff = 0, most_a = 0, most_b = 0;
    for (int i = 0; i < 1200; ++i) {
        a.step(c, kStep, steady), b.step(c, kStep, wild);
        const std::array<float, 3> ra = a.rotation(steady), rb = b.rotation(wild);
        diff = std::max(diff, std::fabs(ra[0] - rb[0]));
        most_a = std::max(most_a, size(ra)), most_b = std::max(most_b, size(rb));
    }
    CHECK(diff > 0.2f * most_a);
    CHECK(most_b > 0.4f * most_a && most_b < 2.5f * most_a);
    // Kicks: the same bump kicks differently with variation, the same without.
    VrShakeSettings k = on();
    k.sway = k.engine = 0;
    VrShakeSettings kv = k;
    kv.variation = 1;
    std::array<float, 3> first{}, second{}, plain1{}, plain2{};
    for (int round = 0; round < 2; ++round) {
        VrShake p, q;
        CarState d = cruising(30);
        largest(p, d, kv, 30), largest(q, d, k, 30);
        for (int n = 0; n < 2; ++n) { // two bumps on one shake: the second differs from the first with variation
            d.gear = d.gear == 4 ? 5 : 4;
            p.step(d, kStep, kv), q.step(d, kStep, k);
            (n == 0 ? first : second) = p.rotation(kv);
            (n == 0 ? plain1 : plain2) = q.rotation(k);
            largest(p, d, kv, 120), largest(q, d, k, 120);
        }
    }
    CHECK(first != second);
    CHECK(std::fabs(plain1[0] + plain2[0]) < 1e-4f || std::fabs(plain1[0] - plain2[0]) < 1e-4f);
}

TEST(vr_shake_repeats) {
    const VrShakeSettings s = on();
    VrShake a, b;
    CarState c = cruising(40);
    for (int i = 0; i < 200; ++i) {
        c.engine_rpm = 3000.0f + float(i) * 10, c.wheels[2].travel = i % 50 == 0 ? 0.06f : 0.02f;
        a.step(c, kStep, s), b.step(c, kStep, s);
    }
    CHECK(a.rotation(s) == b.rotation(s));
}
