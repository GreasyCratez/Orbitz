// orb_engine.h - Orbitz: the sound, the parameter table and the factory programs.
//
// A Doppler machine. Your sound is a source that moves in a flat plane around a listener who sits in the middle. As it
// comes closer the pitch bends up, as it leaves the pitch bends down; far away it is quieter and duller.
//
// Signal flow (stereo, the two channels are two separate sources):
//
//   in L --> delay line --> air low-pass --> distance gain --> wet L     (ear at -0.12)
//   in R --> delay line --> air low-pass --> distance gain --> wet R     (ear at +0.12, orbit a quarter turn ahead)
//                ^                 ^                 ^
//                +------ distance from the ear to the source ------ position = (X, Y, lagged) + Radius x shape(phase)
//
// The delay is distance / speed of sound, so a changing distance IS the pitch shift; no pitch shifter is involved.
//
// Controls (the order is permanent once released: append only):
//   X Pos     centre of the orbit, left .. right                     (pad, left / right)
//   Y Pos     centre of the orbit, behind .. in front                 (pad, up / down)
//   Radius    size of the orbit; 0 = the source stands still on the centre
//   Speed     turns per second, 0.01 .. 40 Hz
//   Doppler   how much of the travel time is heard: 0 % = no pitch change
//   Distance  how much farther away is quieter: 0 % = same level everywhere
//   Size      metres that one unit of the plane stands for, 1 .. 50
//   Follow    how slowly the orbit's centre follows X Pos / Y Pos, 0 .. 10 s
//   Width     0 % = one ear in the middle (mono movement), 100 % = two ears and two orbits
//   Air       how much farther away is duller
//   Shape     Circle, Ellipse (half as tall), Eight, Line (left-right), Drift (smooth random walk inside the radius)
//   Reverse   turn the other way
//
// Our reading of the classic "Doppler" idea; no code, numbers or artwork were taken from anywhere (docs/DESIGN.md).
// CPU: two cubic reads and two one-poles per sample; positions, sin / cos / exp once per block of 32 at most.
//
// SPDX-License-Identifier: MIT
#ifndef ORB_ENGINE_H
#define ORB_ENGINE_H

#include "lab_kit.h"

#include <cstdio>

namespace orb {

using namespace lab;

enum P { kXPos, kYPos, kRadius, kSpeed, kDoppler, kDistance, kSize, kFollow, kWidth, kAir, kShape, kReverse, kNum };
enum Shape { kCircle, kEllipse, kEight, kLine, kDrift, kNumShapes };

static constexpr const char* const kShapeNames[] = { "Circle", "Ellipse", "Eight", "Line", "Drift" };

class Engine
{
public:
    static constexpr int kNum = orb::kNum;
    static constexpr int kPadX = kXPos, kPadY = kYPos;
    static constexpr float kEar = 0.12f;          // half the distance between the ears, in plane units
    static constexpr float kFloor = 0.05f;        // the source never gets nearer to an ear than this (soft floor)
    static constexpr float kSound = 343.0f;       // m/s
    static constexpr float kFall = 2.0f;          // distance gain = 1 / (1 + Distance x kFall x d^2)
    static constexpr float kRefD2 = 0.467f;       // mean d^2 of the default orbit: where the gain is unity

    static constexpr Desc kDesc[kNum] = {
        { "xpos",     "X Pos",    -1.0f,  1.0f,     0.0f,   kLin,    uNone, true,  nullptr },
        { "ypos",     "Y Pos",    -1.0f,  1.0f,     0.3f,   kLin,    uNone, true,  nullptr },
        { "radius",   "Radius",    0.0f,  1.0f,     0.6f,   kLin,    uNone, true,  nullptr },
        { "speed",    "Speed",     0.01f, 40.0f,    0.5f,   kLog,    uHz,   true,  nullptr },
        { "doppler",  "Doppler",   0.0f,  100.0f,   60.0f,  kLin,    uPct,  true,  nullptr },
        { "distance", "Distance",  0.0f,  100.0f,   60.0f,  kLin,    uPct,  true,  nullptr },
        { "size",     "Size",      1.0f,  50.0f,    8.0f,   kLog,    uNone, true,  nullptr },
        { "follow",   "Follow",    0.0f,  10000.0f, 200.0f, kSkew,   uMs,   true,  nullptr },
        { "width",    "Width",     0.0f,  100.0f,   100.0f, kLin,    uPct,  true,  nullptr },
        { "air",      "Air",       0.0f,  100.0f,   30.0f,  kLin,    uPct,  true,  nullptr },
        { "shape",    "Shape",     0.0f,  4.0f,     0.0f,   kChoice, uNone, false, kShapeNames },
        { "reverse",  "Reverse",   0.0f,  1.0f,     0.0f,   kSwitch, uNone, false, nullptr },
    };

    static bool format(int i, float v, char* out, size_t len)
    {
        if (i == kXPos || i == kYPos)
        {
            if (std::fabs(v) < 0.005f) std::snprintf(out, len, "0.00");
            else std::snprintf(out, len, "%+.2f", (double)v);
            return true;
        }
        if (i == kRadius) { std::snprintf(out, len, "%.2f", (double)v); return true; }
        if (i == kSize) { std::snprintf(out, len, "%.1f m", (double)v); return true; }
        return false;
    }

    struct Prog { const char* name; float v[kNum]; float mix, glide, wander; };
    //                      xpos   ypos   rad    speed  dopp dist size follow width air shape reverse  mix glide wander
    static constexpr Prog kProgs[] = {
        { "Orbit",           { 0.0f,  0.3f,  0.6f,  0.5f,  60,  60,  8,   200,  100,  30,  0, 0 },  100, 2.0f, 0 },
        { "Passing By",      { 0.0f,  0.15f, 1.0f,  0.18f, 100, 70,  16,  500,  100,  35,  3, 0 },  100, 3.0f, 0 },
        { "Slow Carousel",   { 0.0f,  0.2f,  0.7f,  0.08f, 80,  50,  14,  1000, 100,  30,  1, 0 },  100, 4.0f, 0 },
        { "Figure Eight",    { 0.0f,  0.35f, 0.8f,  0.35f, 70,  60,  10,  300,  100,  25,  2, 0 },  100, 2.0f, 0 },
        { "Close Whisper",   { 0.3f,  0.25f, 0.3f,  0.9f,  40,  65,  3,   200,  100,  10,  0, 0 },  100, 1.5f, 10 },
        { "Far Field",       { 0.0f,  0.7f,  0.45f, 0.25f, 80,  40,  30,  1500, 80,   65,  0, 0 },  100, 5.0f, 15 },
        { "Wasp",            { 0.0f,  0.4f,  0.3f,  7.0f,  45,  55,  2,   100,  100,  10,  0, 1 },  100, 0.8f, 30 },
        { "Spinning Horn",   { 0.0f,  0.55f, 0.35f, 5.8f,  35,  70,  1.5f, 100, 100,  15,  0, 0 },  100, 1.0f, 0 },
        { "Long Siren",      { 0.0f,  0.1f,  1.0f,  0.4f,  100, 40,  28,  200,  40,   0,   3, 0 },  100, 2.5f, 0 },
        { "Drifting Leaf",   { 0.0f,  0.2f,  0.9f,  0.6f,  60,  60,  10,  800,  100,  30,  4, 0 },  100, 3.0f, 40 },
        { "Iron Whirl",      { 0.0f,  0.2f,  0.6f,  31.0f, 20,  35,  1.2f, 100, 100,  0,   0, 0 },  70,  0.5f, 0 },
        { "Lost Satellite",  { 0.35f, 0.4f,  0.8f,  0.05f, 100, 45,  40,  5000, 100,  55,  4, 1 },  100, 6.0f, 35 },
    };
    static constexpr int kNumProgs = (int)(sizeof(kProgs) / sizeof(kProgs[0]));

    // The path of each shape at `ph` turns, inside the unit circle. Drift is a random walk and lives in the engine.
    static void shapePoint(int shape, float ph, float& x, float& y)
    {
        const float a = kTwoPi * ph, c = std::cos(a), s = std::sin(a);
        switch (shape)
        {
            case kEllipse: x = c;    y = 0.5f * s;  break;
            case kEight:   x = s;    y = s * c;     break;
            case kLine:    x = c;    y = 0.0f;      break;
            default:       x = c;    y = s;         break;
        }
    }

    void prepare(float fs)
    {
        fs_ = fs;
        line_[0].alloc((int)(fs * 0.6f) + 64);
        line_[1].alloc((int)(fs * 0.6f) + 64);
        reset();
    }

    void reset()
    {
        line_[0].clear(); line_[1].clear();
        lp_[0].y = lp_[1].y = 0.0f;
        rng_.seed(0x0bb17a1u);
        for (int k = 0; k < 4; ++k) drift(px_[k], py_[k]);
        phase_ = 0.0f;
        primed_ = false;
    }

    // n <= lab::kChunk; in and out never overlap. Writes the wet signal only.
    void process(const float* v, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (n <= 0) return;
        const float tx = clampf(v[kXPos], -1.0f, 1.0f), ty = clampf(v[kYPos], -1.0f, 1.0f);
        const float speed = clampf(v[kSpeed], 0.01f, 40.0f);
        const float follow = clampf(v[kFollow], 0.0f, 10000.0f) * 0.001f;
        const int shape = (int)clampf(v[kShape] + 0.5f, 0.0f, 4.0f);
        const float dir = v[kReverse] >= 0.5f ? -1.0f : 1.0f;
        const float rate = fs_ / (float)n;
        // two one-poles in a row: no step in the source's speed when the pad is hit; 95 % of the way after Follow
        const float af = OnePole::coef(std::max(follow / 4.75f, 0.015f), rate);
        const float as = OnePole::coef(0.04f, rate);

        const float tg[kSmoothed] = { clampf(v[kRadius], 0.0f, 1.0f), clampf(v[kDoppler], 0.0f, 100.0f) * 0.01f,
                                      clampf(v[kDistance], 0.0f, 100.0f) * 0.01f, clampf(v[kSize], 1.0f, 50.0f),
                                      clampf(v[kWidth], 0.0f, 100.0f) * 0.01f, clampf(v[kAir], 0.0f, 100.0f) * 0.01f };
        if (!primed_)
        {
            cx_[0].y = cx_[1].y = tx;
            cy_[0].y = cy_[1].y = ty;
            for (int k = 0; k < kSmoothed; ++k) sm_[k].y = tg[k];
            for (int k = 0; k < kNumShapes; ++k) w_[k].y = k == shape ? 1.0f : 0.0f;
        }
        const float cx = cx_[1].run(cx_[0].run(tx, af), af);
        const float cy = cy_[1].run(cy_[0].run(ty, af), af);
        const float radius = sm_[0].run(tg[0], as), doppler = sm_[1].run(tg[1], as), dist = sm_[2].run(tg[2], as);
        const float size = sm_[3].run(tg[3], as), width = sm_[4].run(tg[4], as), air = sm_[5].run(tg[5], as);
        float weight[kNumShapes];
        for (int k = 0; k < kNumShapes; ++k) weight[k] = w_[k].run(k == shape ? 1.0f : 0.0f, as);

        phase_ += dir * speed * (float)n / fs_;
        while (phase_ >= 1.0f) { phase_ -= 1.0f; shift(+1); }
        while (phase_ < 0.0f) { phase_ += 1.0f; shift(-1); }

        float delay[2], gain[2], coef[2];
        const float samplesPerUnit = size / kSound * doppler * fs_;
        const float a = dist * kFall;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float ahead = ch == 0 ? 0.0f : 0.25f * width;
            float ox = 0.0f, oy = 0.0f;
            for (int k = 0; k < kDrift; ++k)
            {
                if (weight[k] < 1.0e-4f) continue;
                float x, y;
                shapePoint(k, phase_ + ahead, x, y);
                ox += weight[k] * x; oy += weight[k] * y;
            }
            if (weight[kDrift] >= 1.0e-4f)
            {
                float x, y;
                walk(phase_ + ahead, x, y);
                ox += weight[kDrift] * x; oy += weight[kDrift] * y;
            }
            const float dx = cx + radius * ox - (ch == 0 ? -kEar : kEar) * width;
            const float dy = cy + radius * oy;
            const float d2 = dx * dx + dy * dy + kFloor * kFloor;
            const float d = std::sqrt(d2);
            delay[ch] = clampf(2.0f + d * samplesPerUnit, 2.0f, (float)(line_[ch].size() - 8));
            gain[ch] = std::min((1.0f + a * kRefD2) / (1.0f + a * d2), 2.0f);
            const float fc = 20000.0f / (1.0f + 8.0f * air * d2);
            coef[ch] = air < 0.001f ? 1.0f : 1.0f - std::exp(-kTwoPi * std::min(fc, 0.45f * fs_) / fs_);
        }
        if (!primed_)
        {
            for (int ch = 0; ch < 2; ++ch) { delay_[ch] = delay[ch]; gain_[ch] = gain[ch]; }
            primed_ = true;
        }

        const float* in[2] = { inL, inR };
        float* out[2] = { outL, outR };
        const float inv = 1.0f / (float)n;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float dd = (delay[ch] - delay_[ch]) * inv, dg = (gain[ch] - gain_[ch]) * inv;
            float d = delay_[ch], g = gain_[ch];
            for (int i = 0; i < n; ++i)
            {
                d += dd; g += dg;
                line_[ch].write(in[ch][i]);
                out[ch][i] = lp_[ch].run(line_[ch].tapCubic(std::max(d, 2.0f)), coef[ch]) * g;
            }
            delay_[ch] = delay[ch];
            gain_[ch] = gain[ch];
        }
    }

private:
    static constexpr int kSmoothed = 6;

    // a random point inside the unit circle
    void drift(float& x, float& y)
    {
        x = rng_.b(); y = rng_.b();
        const float r2 = x * x + y * y;
        if (r2 > 1.0f) { const float g = 1.0f / std::sqrt(r2); x *= g; y *= g; }
    }

    // the walk moves one point on (or back, in Reverse)
    void shift(int way)
    {
        if (way > 0)
        {
            for (int k = 0; k < 3; ++k) { px_[k] = px_[k + 1]; py_[k] = py_[k + 1]; }
            drift(px_[3], py_[3]);
        }
        else
        {
            for (int k = 3; k > 0; --k) { px_[k] = px_[k - 1]; py_[k] = py_[k - 1]; }
            drift(px_[0], py_[0]);
        }
    }

    // quadratic B-spline through the random points: smooth, and never outside the circle. t 0 .. 2
    void walk(float t, float& x, float& y) const
    {
        const int s = t >= 1.0f ? 1 : 0;
        const float f = clampf(t - (float)s, 0.0f, 1.0f);
        const float a = 0.5f * (1.0f - f) * (1.0f - f), c = 0.5f * f * f, b = 1.0f - a - c;
        x = a * px_[s] + b * px_[s + 1] + c * px_[s + 2];
        y = a * py_[s] + b * py_[s + 1] + c * py_[s + 2];
    }

    float fs_ = 44100.0f, phase_ = 0.0f;
    bool primed_ = false;
    Ring line_[2];
    OnePole lp_[2], cx_[2], cy_[2], sm_[kSmoothed], w_[kNumShapes];
    float delay_[2] = {}, gain_[2] = {};
    float px_[4] = {}, py_[4] = {};
    Rng rng_;
};

}  // namespace orb

#endif  // ORB_ENGINE_H
