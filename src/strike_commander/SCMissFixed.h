#pragma once
// The original's MISS missile dynamics in its own integer arithmetic (GOG STRIKE.EXE, measured in the running game,
// GAPS item 2). The missile's orientation is a 3x3 matrix of 8.8 integers (rows: 0 right, 1 nose, 2 up, in the
// original's axes x east, y north, z up) kept by the missile object and reloaded every frame (sub_56E29); its
// velocity is 24.8 m/s. Every rotation, cross product and transform floors its 8.8 products and every normalise
// truncates, so a small turn per frame is partly eaten by the rounding: at the SA-2's 12 deg/s the nose drifts onto
// a world axis and the missile flies level, parallel to its target, instead of closing (seen in MISN-8A: four SA-2s
// all passed 950 m and more from the player; the engine's float steering hit with the first).
//
// One step is one frame of the original. Its frame step (dword_70458, 24.8 s) sets the turn limit (turn rate x
// step) and the boost increment: kFrameStep88 is what the GOG build ran at in that measurement (10 - 12, mostly
// 11). At the engine's 60 Hz the limit (12 deg/s x 4/256 s) would sit under the 38h dead zone and the missile would
// never turn, so the step runs at the original's rate whatever the display rate.
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "SCTrig.h"

namespace SCMissFixed {

constexpr int32_t kFrameStep88 = 11;

// floor(a * b / 256) on 64 bits: imul then shrd 8
inline int32_t mul88(int32_t a, int32_t b) {
    return (int32_t) (((int64_t) a * (int64_t) b) >> 8);
}

// sub_5828E: max + min/4 + mid x (1/4 + 1/8 - 1/32), on the absolute values, each shift on its own
inline int32_t approxLength(const int32_t v[3]) {
    uint32_t a = (uint32_t) std::abs(v[0]), b = (uint32_t) std::abs(v[1]), c = (uint32_t) std::abs(v[2]);
    if (a < b) std::swap(a, b);
    if (a < c) std::swap(a, c);
    if (b < c) std::swap(b, c);
    uint32_t r = a + (c >> 2);
    b >>= 2;
    r += b;
    b >>= 1;
    r += b;
    b >>= 2;
    r -= b;
    return (int32_t) r;
}

// GOG 6415:0304: floor(sqrt(x * 256)), 20 two-bit steps; a negative input gives 0
inline int32_t sqrt88(int32_t x) {
    if (x < 0) {
        return 0;
    }
    uint64_t in = (uint64_t) (uint32_t) x << 8;
    uint64_t r = (uint64_t) std::sqrt((double) in);
    while (r * r > in) r--;
    while ((r + 1) * (r + 1) <= in) r++;
    return (int32_t) r;
}

// GOG 611E:007D: length of a 24.8 vector, components scaled into range first (up by 3 bits while all are under
// 100h, or down by 2 bits per 2 bits of size over 7FFFh), squares summed on 32 bits, >> 8, root, scaled back
inline int32_t length(const int32_t v[3]) {
    int32_t a[3] = {std::abs(v[0]), std::abs(v[1]), std::abs(v[2])};
    uint32_t bits = (uint32_t) (a[0] | a[1] | a[2]);
    if (bits == 0) {
        return 0;
    }
    int up = 0;
    int down = 0;
    while (bits <= 0xFF) {
        bits <<= 3;
        up += 3;
    }
    if (up != 0) {
        for (auto &c : a) c = (int32_t) ((uint32_t) c << up);
    } else {
        uint16_t di = (uint16_t) (bits >> 15);
        int cl = 0;
        while (di != 0) {
            di >>= 2;
            cl++;
        }
        down = cl * 2;
        if (down != 0) {
            for (auto &c : a) c >>= down;
        }
    }
    uint32_t sum = (uint32_t) a[0] * (uint32_t) a[0] + (uint32_t) a[1] * (uint32_t) a[1] +
                   (uint32_t) a[2] * (uint32_t) a[2];
    int32_t len = sqrt88((int32_t) (sum >> 8));
    len >>= up;
    len = (int32_t) ((uint32_t) len << down);
    return len;
}

// GOG 611E:0AEC: scale up one bit at a time until a component reaches 1000h (611E:0916 with 10h, 1), then each
// component = (c << 8) / length, truncated toward zero (idiv)
inline void normalize(int32_t v[3]) {
    uint32_t bits = (uint32_t) (std::abs(v[0]) | std::abs(v[1]) | std::abs(v[2]));
    if (bits != 0) {
        int shift = 0;
        while ((int32_t) bits < 0x1000) {
            bits <<= 1;
            shift++;
        }
        for (int i = 0; i < 3; i++) v[i] = (int32_t) ((uint32_t) v[i] << shift);
    }
    int32_t len = length(v);
    if (len == 0) {
        return;
    }
    for (int i = 0; i < 3; i++) v[i] = (int32_t) (((int64_t) v[i] << 8) / len);
}

// GOG 611E:0230: a x b, each 8.8 product floored
inline void cross(int32_t out[3], const int32_t a[3], const int32_t b[3]) {
    int32_t x = mul88(a[1], b[2]) - mul88(a[2], b[1]);
    int32_t y = mul88(a[2], b[0]) - mul88(a[0], b[2]);
    int32_t z = mul88(a[0], b[1]) - mul88(a[1], b[0]);
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

struct Matrix {
    int32_t r[3][3]; // rows: 0 right, 1 nose, 2 up

    // sub_58768: into the body frame, row . v summed on 64 bits, then >> 8
    void toBody(int32_t out[3], const int32_t v[3]) const {
        int32_t t[3];
        for (int i = 0; i < 3; i++) {
            int64_t s = (int64_t) r[i][0] * v[0] + (int64_t) r[i][1] * v[1] + (int64_t) r[i][2] * v[2];
            t[i] = (int32_t) (s >> 8);
        }
        out[0] = t[0];
        out[1] = t[1];
        out[2] = t[2];
    }
    // sub_58828: back into the world, the transpose
    void toWorld(int32_t out[3], const int32_t v[3]) const {
        int32_t t[3];
        for (int j = 0; j < 3; j++) {
            int64_t s = (int64_t) r[0][j] * v[0] + (int64_t) r[1][j] * v[1] + (int64_t) r[2][j] * v[2];
            t[j] = (int32_t) (s >> 8);
        }
        out[0] = t[0];
        out[1] = t[1];
        out[2] = t[2];
    }
    // GOG 611E:21EE (sub_570C5): roll about the nose; under 38h in size nothing happens
    void roll(int32_t angle) {
        if (std::abs(angle) < 0x38) {
            return;
        }
        int32_t c = SCTrig::cos88(angle), s = SCTrig::sin88(angle);
        int32_t old0[3] = {r[0][0], r[0][1], r[0][2]};
        for (int i = 0; i < 3; i++) r[0][i] = mul88(r[0][i], c) - mul88(r[2][i], s);
        for (int i = 0; i < 3; i++) r[2][i] = mul88(r[2][i], c) + mul88(old0[i], s);
    }
    // GOG 611E:1FE6 (sub_56EC3): pitch, the nose toward the up row for a positive angle; under 38h nothing
    void pitch(int32_t angle) {
        if (std::abs(angle) < 0x38) {
            return;
        }
        int32_t c = SCTrig::cos88(angle), s = SCTrig::sin88(angle);
        int32_t old1[3] = {r[1][0], r[1][1], r[1][2]};
        for (int i = 0; i < 3; i++) r[1][i] = mul88(r[1][i], c) + mul88(r[2][i], s);
        for (int i = 0; i < 3; i++) r[2][i] = mul88(r[2][i], c) - mul88(old1[i], s);
    }
    // GOG 611E:23EB (sub_572BC): yaw about the up row, the nose toward the left for a positive angle; under 38h
    // nothing
    void yaw(int32_t angle) {
        if (std::abs(angle) < 0x38) {
            return;
        }
        int32_t c = SCTrig::cos88(angle), s = SCTrig::sin88(angle);
        int32_t old0[3] = {r[0][0], r[0][1], r[0][2]};
        for (int i = 0; i < 3; i++) r[0][i] = mul88(r[0][i], c) + mul88(r[1][i], s);
        for (int i = 0; i < 3; i++) r[1][i] = mul88(r[1][i], c) - mul88(old0[i], s);
    }
    // GOG 611E:281A (sub_576E5): the up row kept; right = nose x up, nose = up x right, all three normalised
    void orthoKeepUp() {
        cross(r[0], r[1], r[2]);
        cross(r[1], r[2], r[0]);
        normalize(r[0]);
        normalize(r[1]);
        normalize(r[2]);
    }
    // GOG 611E:25E8 (sub_574B3): pitch, then orthoKeepRight when the angle is over 38h in size
    void pitchOrtho(int32_t angle) {
        pitch(angle);
        if (std::abs(angle) > 0x38) {
            orthoKeepRight();
        }
    }
    // GOG 611E:2692 (sub_5755D): yaw, then orthoKeepUp when the angle is over 38h in size
    void yawOrtho(int32_t angle) {
        yaw(angle);
        if (std::abs(angle) > 0x38) {
            orthoKeepUp();
        }
    }
    // GOG 611E:2795 (sub_57660): the nose kept; up = right x nose, right = nose x up, all three normalised
    void orthoKeepNose() {
        cross(r[2], r[0], r[1]);
        cross(r[0], r[1], r[2]);
        normalize(r[0]);
        normalize(r[1]);
        normalize(r[2]);
    }
    // GOG 611E:2714 (sub_575DF): the right row kept; up = right x nose, nose = up x right, all three normalised
    void orthoKeepRight() {
        cross(r[2], r[0], r[1]);
        cross(r[1], r[2], r[0]);
        normalize(r[0]);
        normalize(r[1]);
        normalize(r[2]);
    }
};

struct Params {
    int32_t turn88;   // DYNM MISS turn rate, deg/s 8.8 (dynamics +24h in GOG)
    int32_t max88;    // top speed, 24.8 m/s (+28h)
    int32_t accel88;  // boost acceleration (+2Ch)
    int32_t lateral88; // cruise velocity in the body frame: right (+30h), nose = max, up (+34h)
    int32_t normal88;
};

// GOG sub_42738 (4EBE:0304): delta = target - missile (24.8, original axes), target_v its velocity (24.8 m/s)
inline void steer(Matrix &m, const int32_t velocity[3], int32_t delta[3], const int32_t target_v[3],
                  const Params &p, int32_t frame_step88) {
    int32_t dist = approxLength(delta);
    int32_t speed = approxLength(velocity);
    int32_t lead = 0x100;
    if (speed != 0) {
        lead = (int32_t) (((int64_t) dist << 8) / speed);
    }
    if (lead > 0x100) {
        lead = 0x100;
    }
    int32_t aim[3];
    for (int i = 0; i < 3; i++) aim[i] = delta[i] + mul88(target_v[i], lead);
    int32_t b[3];
    m.toBody(b, aim);
    int32_t roll = SCTrig::atan2xy88(b[0], b[2]);
    if (b[2] <= 0) {
        roll += b[0] > 0 ? 0xB400 : -0xB400;
    }
    m.roll(roll);
    m.orthoKeepNose();
    m.toBody(b, aim);
    int32_t pitch = SCTrig::atan2xy88(b[2], b[1]);
    if (b[1] < 0) {
        pitch = 0xB400 - std::abs(pitch);
    }
    int32_t limit = mul88(p.turn88, frame_step88);
    if (pitch > limit) {
        pitch = limit;
    }
    m.pitch(pitch);
    m.orthoKeepRight();
}

// GOG sub_42632 / sub_42A1B: below top speed the velocity is turned into the body frame, kept along the nose only
// and raised by acceleration x frame step; at top speed (and every frame of cruise with a target) it is the cruise
// vector (lateral, top speed, normal) out of the body frame. Answers true once cruising.
inline bool thrust(const Matrix &m, int32_t velocity[3], bool cruising, const Params &p, int32_t frame_step88) {
    if (!cruising && p.max88 > approxLength(velocity)) {
        int32_t b[3];
        m.toBody(b, velocity);
        b[0] = 0;
        b[1] += mul88(frame_step88, p.accel88);
        b[2] = 0;
        m.toWorld(velocity, b);
        return false;
    }
    int32_t cruise[3] = {p.lateral88, p.max88, p.normal88};
    m.toWorld(velocity, cruise);
    return true;
}

} // namespace SCMissFixed
