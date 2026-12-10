# Camera shake: how it works

The shake (`src/gt4r/race/vr_shake.h`, `vr_shake.cpp`) turns the in-car view of a race, in a headset, by a
small rotation read from the car's state. It is experimental and off by default. This page is for people reading the code; the player-facing settings are
in [VR.md](VR.md#camera-shake-experimental).

## Where it sits in the code

```
CarState (simulation.h)                         [vr] keys in config.ini
   speed, engine_rpm, throttle, brake,                    |
   steer, gear, forward, accel_side,            VrShakeSettings::load / save
   velocity, wheels[4].travel / on_ground                 |
        |                                                 v
        v                                          VrShakeSettings
 Race::step (screen_race.cpp)  --- in-car view? --->  VrShake::step(car, 1/60 s, settings)
        |  (otherwise VrShake::idle: kicks ring out)       |  fixed 1/60 s ticks (carry_ keeps the remainder)
        v                                                 v
 Race::render: vr_shake_.matrix(settings)  <---  VrShake::rotation()  =  pitch, yaw, roll in degrees
        |
        v
 vr::race_eyes (race_vr.cpp):   base = seat_place * shake ;  head = base * headset_pose
```

- The turn is applied **between the seated space and the headset's pose**, so both eyes move together and the pose sent to the
  runtime stays the player's real head. Only the in-car mounts shake (`DriveCamera::in_car`); chase, roof, bumper, replays and
  the virtual screen do not.
- The game's own in-car jolt after a hit (`drive_camera.h`, `jolt_`) is separate and untouched; the shake adds nothing for hits.
- Settings are read each frame from the config, so changes in the menu and F2 apply immediately.
  `vr_shake_next`, `vr_shake_with_preset`, `vr_shake_remember` handle the presets (Subtle, Bumps and shifts) and the two user
  slots (the levels no preset has go to the slot being edited, else the first free one).

## The math

Notation: `t` is the shake's clock (seconds, advanced by `pace` per second, `pace` = `shake_speed`), `v` the car's speed in
m/s, `var` = `shake_variation`, and `s.*` the settings (1 = 100 %). Constants are those of `vr_shake.cpp`.

Every tick the output is, per axis `i` (0 pitch, 1 yaw, 2 roll):

```
out_i = clamp( ( sway_share * S_i  +  engine_share * E_i  +  s.bumps * K_i ) * s.head ,  -3 deg, +3 deg )
```

and the matrix handed to the renderer is `R = Rz(roll) * Ry(yaw) * Rx(pitch)`.

### 1. Road sway `S_i`

Slow wobbles that grow with speed like aerodynamic drag, with `ratio = min(1, v / 83.3)`:

```
growth = 0.1 + 0.9 * ratio^2                       (a tenth of it standing still, full at 300 km/h)
swell  = (0.65 + 0.35 * sin(2*pi*0.37*t)) * (1 + 0.6 * var * wander(t, 0.5 Hz))
A_sway = 0.30 deg * s.sway * growth * swell / 1.33
S_i    = A_sway * g_i * path_i(t)                  with g = (1, 0.5, 0.8) for pitch, yaw, roll
```

`path_i` blends a regular wave and a random one by the variation:

```
wobble(t, f1, f2, phi) = sin(2*pi*f1*t + phi) + 0.33 * sin(2*pi*f2*t + 2.3*phi)
path_i = (1 - var) * wobble(t, f1_i, f2_i, phi_i)  +  var * wander2(t, 1.6 * f1_i, stream_i)
```

with `(f1, f2)` = (0.45, 1.3), (0.6, 1.7), (0.8, 2.1) Hz. Two sines of unrelated frequencies do not soon repeat; the `/1.33`
cancels the second sine's 0.33 so the peak stays near `A_sway`. `wander` is smooth random noise: integer-hashed values at
`hz` points per second joined with a smoothstep `e = f^2 (3 - 2f)`:

```
wander(t, hz) = h(floor(x)) + (h(floor(x) + 1) - h(floor(x))) * e(frac(x)),   x = t * hz,  h in [-1, 1]
wander2       = wander(t, hz) + 0.33 * wander(t, 2.7 * hz)
```

### 2. Engine vibration `E_i`

A buzz whose pitch follows the rpm and whose size follows the pedal and the rev surge:

```
share  = clamp(rpm / rpm_peak, 0, 1)                    rpm: the car's rpm smoothed, rpm += 0.35 * (now - rpm) per tick
f_hz   = min((9 + 15 * share) * pace, 28)               at most 28 Hz: ticks are 60 Hz, a faster buzz would alias
phase += 2*pi * f_hz / 60                                (a second phase runs at 1.37 * f_hz)
surge  = max(clamp(d(rpm)/dt / 6000 rpm/s, 0, 1), 0.94 * surge)
A_eng  = 0.18 deg * s.engine * (0.25 + 0.75*share) * (0.5 + 0.5*throttle) * (1 + 1.5*surge)
         * (1.4 at the limiter) * (1 + 0.5 * var * wander(t, 3 Hz))
E      = A_eng * ( sin(phase_a),  0.3 * sin(0.7 * phase_b),  0.8 * sin(phase_b + 1.1) )
```

`rpm_peak` is the highest smoothed rpm seen so far (at least 3000); the limiter is rpm within 1.5 % of it with the throttle
above 0.9.

### 3. Kicks `K_i`

Bumps, kerbs, landings and gear changes are impulses to three damped springs (one per axis), `x'' = -w^2 x - 2*z*w*x'`, with
`w = 2*pi * 6 Hz * pace`, `z = 0.22`, stepped by semi-implicit Euler at 1/60 s (`step_springs`). A kick of strength `k`
adds `k * dir_i * 0.9 deg * w` to the velocity, so its first swing is about `0.9 deg * k` at any pace. Sources:

| Kick | Trigger | Strength |
|---|---|---|
| Bump / kerb | a wheel's suspension travel differs from its own slow average (rate 0.06 per tick, about 0.3 s) by more than 12 mm | `1.2 * clamp((|dev| - 12 mm) / 30 mm, +-1.5) * moving`, the direction by which wheel (front/back, left/right) |
| Landing | all four wheels off the ground more than 4 ticks, then one back on | `1.6 * clamp(max(air_ticks / 30, fall_speed / 6), 0.3, 2)` |
| Gear change | the gear differs from the last tick's | 0.5 |

`moving = clamp((v - 4) / 7, 0, 1)` silences kicks below about 15 km/h. With variation, each kick's strength is scaled by
`1 +- 0.5 * var` and each direction component is nudged by `+-0.4 * var` (a xorshift32 stream).

### 4. Settling on straights

The steady layers (sway and buzz) fade when the driver asks little of the car. The demand is the largest of six terms, each
0 below its threshold and 1 at its full value:

```
want = max( rpm ramp, steering, yaw rate, lateral g, 0.8 * brake, kick energy )
demand += (want - demand) * (1 - exp(-dt / tau)),   tau = (0.15 s if want > demand else 1.0 s) / settle_speed
sway_share   = (1 - settle) + settle * demand
engine_share = 1 - min(1, settle / 0.65) * (1 - demand)
```

(`s.corner` multiplies the steering, yaw-rate and lateral terms, so a higher value wakes the shake on a gentler bend.)
Kicks are not settled: they always play.

## Where it comes from

This is **our own design, built from standard parts**; it is not taken from the game's code, from a paper, or from another
mod, and the numeric constants (0.30 deg, 0.18 deg, 9 .. 24 Hz, 6 Hz, 0.22 and so on) were chosen by feel and tuning in a
headset, not derived from measurements of a real car.

- **Sums of sines and smooth noise as camera shake:** a common procedural-animation technique in games (for example Squirrel
  Eiserloh's GDC talk on camera "juice"). The smoothstep value noise and the integer hash are textbook constructions.
- **Damped spring for kicks:** the ordinary damped harmonic oscillator, as in the game's own hit jolt (`DriveCamera::jolt_`,
  a spring kicked per axis), which this shake deliberately leaves alone.
- **Growth with the square of the speed:** the same law as aerodynamic drag, chosen so the road is felt mostly when fast.
- **Fixed 1/60 s ticks:** the race's own step, so the shake is deterministic for a given drive and settings (variation 0).

## Limits and safety

Output is clamped to 3 degrees per axis; Subtle, the default level, is a fraction of that. Motion that does not match the
body's can cause eye strain or nausea, so the shake is off by default, labelled as experimental in the menu, and one F2 press
from Off.
