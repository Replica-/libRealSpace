#pragma once
#include <cstdint>

// STRIKE.EXE trigonometry (seg213 tables, extracted from the IDA listing doc/decomp/strike.asm).
// Angles are 8.8 fixed-point degrees (256 = 1 degree), lengths and ratios 8.8 fixed point.
namespace SCTrig {

// seg213:0000, 361 bytes: cos(i / 4 degrees) x 256, truncated, for i = 0..360 (entry 0 is never read: cos 0 = 256)
static const uint8_t kCosTable[361] = {
    0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 254, 254, 254, 254, 254, 254, 254, 254, 253, 253, 253, 253, 253, 253, 253, 252, 252,
    252, 252, 252, 251, 251, 251, 251, 251, 250, 250, 250, 250, 249, 249, 249, 249, 248, 248, 248,
    248, 247, 247, 247, 246, 246, 246, 246, 245, 245, 245, 244, 244, 244, 243, 243, 243, 242, 242,
    242, 241, 241, 240, 240, 240, 239, 239, 238, 238, 238, 237, 237, 236, 236, 236, 235, 235, 234,
    234, 233, 233, 232, 232, 232, 231, 231, 230, 230, 229, 229, 228, 228, 227, 227, 226, 226, 225,
    224, 224, 223, 223, 222, 222, 221, 221, 220, 220, 219, 218, 218, 217, 217, 216, 215, 215, 214,
    214, 213, 212, 212, 211, 210, 210, 209, 209, 208, 207, 207, 206, 205, 205, 204, 203, 203, 202,
    201, 201, 200, 199, 198, 198, 197, 196, 196, 195, 194, 193, 193, 192, 191, 190, 190, 189, 188,
    187, 187, 186, 185, 184, 184, 183, 182, 181, 181, 180, 179, 178, 177, 177, 176, 175, 174, 173,
    172, 172, 171, 170, 169, 168, 167, 167, 166, 165, 164, 163, 162, 161, 161, 160, 159, 158, 157,
    156, 155, 154, 154, 153, 152, 151, 150, 149, 148, 147, 146, 145, 144, 144, 143, 142, 141, 140,
    139, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129, 128, 127, 127, 126, 125, 124, 123, 122,
    121, 120, 119, 118, 117, 116, 115, 114, 113, 112, 111, 110, 109, 108, 107, 106, 105, 104, 103,
    102, 101, 100, 98, 97, 96, 95, 94, 93, 92, 91, 90, 89, 88, 87, 86, 85, 84, 83,
    82, 81, 80, 79, 78, 76, 75, 74, 73, 72, 71, 70, 69, 68, 67, 66, 65, 64, 63,
    61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 49, 48, 47, 46, 45, 44, 43, 42,
    41, 40, 38, 37, 36, 35, 34, 33, 32, 31, 30, 28, 27, 26, 25, 24, 23, 22, 21,
    20, 18, 17, 16, 15, 14, 13, 12, 11, 10, 8, 7, 6, 5, 4, 3, 2, 1, 0,
};

// seg213:036B, 361 words: tan(i / 4 degrees) x 256, truncated, for i = 0..360
static const uint16_t kTanTable[361] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12,
    13, 14, 15, 16, 17, 19, 20, 21, 22, 23, 24, 25,
    26, 28, 29, 30, 31, 32, 33, 34, 35, 37, 38, 39,
    40, 41, 42, 43, 45, 46, 47, 48, 49, 50, 52, 53,
    54, 55, 56, 57, 59, 60, 61, 62, 63, 65, 66, 67,
    68, 69, 70, 72, 73, 74, 75, 77, 78, 79, 80, 81,
    83, 84, 85, 86, 88, 89, 90, 91, 93, 94, 95, 96,
    98, 99, 100, 102, 103, 104, 106, 107, 108, 109, 111, 112,
    113, 115, 116, 118, 119, 120, 122, 123, 124, 126, 127, 129,
    130, 131, 133, 134, 136, 137, 138, 140, 141, 143, 144, 146,
    147, 149, 150, 152, 153, 155, 156, 158, 159, 161, 163, 164,
    166, 167, 169, 171, 172, 174, 175, 177, 179, 180, 182, 184,
    185, 187, 189, 191, 192, 194, 196, 198, 200, 201, 203, 205,
    207, 209, 211, 212, 214, 216, 218, 220, 222, 224, 226, 228,
    230, 232, 234, 236, 238, 240, 242, 245, 247, 249, 251, 253,
    256, 258, 260, 262, 265, 267, 269, 272, 274, 276, 279, 281,
    284, 286, 289, 291, 294, 297, 299, 302, 305, 307, 310, 313,
    316, 318, 321, 324, 327, 330, 333, 336, 339, 342, 345, 349,
    352, 355, 358, 362, 365, 369, 372, 375, 379, 383, 386, 390,
    394, 397, 401, 405, 409, 413, 417, 421, 426, 430, 434, 438,
    443, 447, 452, 457, 461, 466, 471, 476, 481, 486, 491, 497,
    502, 507, 513, 519, 524, 530, 536, 542, 548, 555, 561, 568,
    574, 581, 588, 595, 603, 610, 618, 625, 633, 641, 649, 658,
    666, 675, 684, 693, 703, 713, 722, 733, 743, 754, 765, 776,
    787, 799, 811, 824, 837, 850, 864, 878, 892, 907, 923, 938,
    955, 972, 989, 1008, 1026, 1046, 1066, 1087, 1108, 1131, 1154, 1179,
    1204, 1230, 1258, 1286, 1317, 1348, 1381, 1415, 1451, 1489, 1529, 1571,
    1616, 1663, 1712, 1765, 1821, 1881, 1944, 2012, 2084, 2162, 2246, 2337,
    2435, 2542, 2658, 2786, 2926, 3080, 3252, 3444, 3660, 3905, 4185, 4508,
    4884, 5329, 5863, 6515, 7330, 8378, 9776, 11732, 14666, 19555, 29334, 58670,
    0,
};

// sub_547EF: wraps an angle into -180..+180 degrees (adds or subtracts 360 until inside)
inline int32_t wrap(int32_t a) {
    while (a < -0xB400) {
        a += 0x16800;
    }
    while (a > 0xB400) {
        a -= 0x16800;
    }
    return a;
}

// sub_580A7 (reached by sub_5483F): cosine, 8.8 result, from the angle in quarter degrees (a >> 6)
inline int32_t cos88(int32_t angle) {
    int32_t b = wrap(angle) >> 6;
    int16_t bx = (int16_t) b;
    if (b < 0) {
        bx = (int16_t) -bx;
    }
    bool negative = false;
    if ((uint16_t) bx >= 0x168) {
        negative = true;
        bx = (int16_t) (bx - 0x2D0);
        if (bx >= 0) {
            if (bx >= 0x168) {
                negative = false;
                bx = (int16_t) (bx - 0x2D0);
                bx = (int16_t) -bx;
            }
        } else {
            bx = (int16_t) -bx;
        }
    }
    int32_t v = bx == 0 ? 0x100 : kCosTable[bx];
    return negative ? -v : v;
}

// sub_58063 (reached by sub_54876): sine, 8.8 result
inline int32_t sin88(int32_t angle) {
    int32_t b = wrap(angle) >> 6;
    int16_t bx = (int16_t) b;
    if (b < 0) {
        bx = (int16_t) (bx + 0x5A0);
    }
    bool negative = false;
    bx = (int16_t) (bx - 0x168);
    if (bx < 0) {
        bx = (int16_t) -bx;
    } else {
        bx = (int16_t) (bx - 0x168);
        if (bx < 0) {
            bx = (int16_t) (bx + 0x168);
        } else {
            negative = true;
            bx = (int16_t) (bx - 0x168);
            if (bx < 0) {
                bx = (int16_t) -bx;
            }
        }
    }
    int32_t v = bx == 0 ? 0x100 : kCosTable[bx];
    return negative ? -v : v;
}

// sub_58223: arctangent of an 8.8 ratio, 8.8 degrees in quarter-degree steps. 256.0 and more gives 90; below, a
// binary search over kTanTable that answers the last entry it looked at (not always the nearest).
inline int32_t atanRatio88(int32_t ratio) {
    bool negative = ratio < 0;
    uint32_t r = negative ? (uint32_t) (-(int64_t) ratio) : (uint32_t) ratio;
    int bx = 0x2D0;
    if (r < 0x10000) {
        uint16_t ax = (uint16_t) r;
        int si = 0;
        int di = bx - 2;
        if (si < di) {
            for (;;) {
                bx = (((di - si) >> 1) & ~1) + si;
                uint16_t t = kTanTable[bx >> 1];
                if (t == ax) {
                    break;
                }
                if (t > ax) {
                    di = bx - 2;
                    if (!(si < di)) {
                        break;
                    }
                } else {
                    si = bx + 2;
                    if (!(si < di)) {
                        break;
                    }
                }
            }
        }
    }
    int32_t q = bx >> 1;
    if (negative) {
        q = -q;
    }
    return q << 6;
}

// sub_54B0A: the angle whose tangent is x / y (both 8.8), 8.8 degrees, -90..+90. y = 0, or x of 256.0 or more in size
// with y under it, gives +/-90 by the sign of x.
inline int32_t atan2xy88(int32_t x, int32_t y) {
    int32_t result = (x < 0 ? -90 : 90) * 256;
    int32_t hx = x >> 16;
    int32_t hy = y >> 16;
    if (hx == -1) {
        hx = 0;
    }
    if (hy == -1) {
        hy = 0;
    }
    if ((hx == 0 || hy != 0) && y != 0) {
        int64_t ratio = ((int64_t) x * 256) / y;
        result = atanRatio88((int32_t) ratio);
    }
    return result;
}

// sub_56EC3 / sub_570C5: a rotation smaller than 38h (0.219 degree) in size is not applied
inline bool rotates(int32_t angle) {
    int32_t a = angle < 0 ? -angle : angle;
    return a >= 0x38;
}

inline int32_t toFixed(float v) {
    return (int32_t) (v * 256.0f);
}

inline float toFloat(int32_t v) {
    return (float) v / 256.0f;
}

} // namespace SCTrig
