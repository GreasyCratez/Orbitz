// Orbitz DSP tests: the core effect measured on the engine, then the Lab set's common tests on the real plugin.
// Build and run: python tools/run_tests.py
#include "../src/Orbitz.cpp"
#include "gc_stress.h"
#include "lab_test.h"

#include <chrono>

using orb::Engine;

namespace {

constexpr double kFs = 48000.0;

struct Run
{
    Engine e;
    float v[Engine::kNum];
    std::vector<float> oL, oR;
    Run() { for (int i = 0; i < Engine::kNum; ++i) v[i] = Engine::kDesc[i].def; e.prepare((float)kFs); }
    template <class F> void go(int frames, F in)
    {
        float iL[lab::kChunk], iR[lab::kChunk], wL[lab::kChunk], wR[lab::kChunk];
        for (int pos = 0; pos < frames; pos += lab::kChunk)
        {
            const int n = std::min(lab::kChunk, frames - pos);
            for (int i = 0; i < n; ++i) iL[i] = iR[i] = in((int)oL.size() + i);
            e.process(v, iL, iR, wL, wR, n);
            oL.insert(oL.end(), wL, wL + n); oR.insert(oR.end(), wR, wR + n);
        }
    }
};

float sine(int i, double hz) { return 0.5f * (float)std::sin(6.283185307179586 * hz * i / kFs); }

// Frequency over every run of `cycles` periods, from interpolated upward zero crossings: lowest and highest.
void freqRange(const std::vector<float>& a, size_t from, int cycles, double& lo, double& hi)
{
    std::vector<double> t;
    for (size_t i = from + 1; i < a.size(); ++i)
        if (a[i - 1] < 0.0f && a[i] >= 0.0f) t.push_back((double)(i - 1) + a[i - 1] / (double)(a[i - 1] - a[i]));
    lo = 1e9; hi = 0.0;
    for (size_t k = (size_t)cycles; k < t.size(); ++k)
    {
        const double hz = cycles * kFs / (t[k] - t[k - (size_t)cycles]);
        lo = std::min(lo, hz); hi = std::max(hi, hz);
    }
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    using namespace orb;
    {   // pitch: a line through the listener. Expected = the steepest change of distance on the engine's own path / c
        for (float dop : { 100.0f, 50.0f })
        {
            Run r;
            r.v[kXPos] = 0; r.v[kYPos] = 0; r.v[kRadius] = 0.6f; r.v[kSpeed] = 1.0f; r.v[kShape] = (float)kLine;
            r.v[kDoppler] = dop; r.v[kDistance] = 0; r.v[kAir] = 0; r.v[kWidth] = 0; r.v[kSize] = 8; r.v[kFollow] = 0;
            r.go(48000 * 5, [](int i) { return sine(i, 1000.0); });
            double steepest = 0.0, prev = 0.0;                       // plane units per second
            for (int k = 0; k <= 4000; ++k)
            {
                float x, y;
                Engine::shapePoint(kLine, (float)k / 4000.0f, x, y);
                const double d = std::sqrt(0.36 * x * x + 0.36 * y * y + Engine::kFloor * Engine::kFloor);
                if (k > 0) steepest = std::max(steepest, std::fabs(d - prev) * 4000.0 * 1.0);
                prev = d;
            }
            const double want = steepest * 8.0 / Engine::kSound * dop * 0.01;
            double lo, hi;
            freqRange(r.oL, 48000, 8, lo, hi);
            const double up = hi / 1000.0 - 1.0, dn = 1.0 - lo / 1000.0;
            LAB_CHECK(std::fabs(up / want - 1.0) < 0.15 && std::fabs(dn / want - 1.0) < 0.15,
                      "Doppler %.0f: +%.4f / -%.4f, geometry says %.4f", (double)dop, up, dn, want);
            std::printf("  Doppler %3.0f %%: %.1f .. %.1f Hz, deviation +%.4f / -%.4f, geometry v/c %.4f\n", (double)dop, lo, hi, up, dn, want);
        }
    }
    {   // Doppler 0 %: the pitch does not move, on every shape
        for (int shape = 0; shape < kNumShapes; ++shape)
        {
            Run r;
            r.v[kDoppler] = 0; r.v[kShape] = (float)shape; r.v[kRadius] = 1.0f; r.v[kSpeed] = 1.0f;
            r.go(48000 * 6, [](int i) { return sine(i, 1000.0); });
            double lo, hi;
            freqRange(r.oL, 48000, 100, lo, hi);
            LAB_CHECK(std::fabs(lo / 1000.0 - 1.0) < 0.001 && std::fabs(hi / 1000.0 - 1.0) < 0.001,
                      "Doppler 0, %s: %.3f .. %.3f Hz", kShapeNames[shape], lo, hi);
            std::printf("  Doppler 0 %%, %-7s: %.3f .. %.3f Hz\n", kShapeNames[shape], lo, hi);
        }
    }
    {   // a source that stands still and does not fade: the input level
        Run r;
        r.v[kRadius] = 0; r.v[kDistance] = 0;
        r.go(96000, [](int i) { return sine(i, 1000.0); });
        const double db = lab::test::rmsDb(r.oL, 48000) - 20.0 * std::log10(0.5 / std::sqrt(2.0));
        LAB_CHECK(std::fabs(db) < 0.5, "Radius 0, Distance 0: %+.2f dB", db);
        std::printf("  Radius 0, Distance 0: %+.2f dB re input\n", db);
    }
    {   // Width: two ears differ, one ear does not
        for (float width : { 100.0f, 0.0f })
        {
            Run r;
            r.v[kWidth] = width;
            r.go(96000, [](int i) { return sine(i, 440.0); });
            float worst = 0.0f;
            for (size_t i = 24000; i < r.oL.size(); ++i) worst = std::max(worst, std::fabs(r.oL[i] - r.oR[i]));
            LAB_CHECK(width > 0.0f ? worst > 0.1f : worst == 0.0f, "Width %.0f: largest L-R difference %.4f", (double)width, (double)worst);
            std::printf("  Width %3.0f %%: largest L-R difference %.4f\n", (double)width, (double)worst);
        }
    }
    {   // no hard click when everything jumps at once (pad thrown, shape changed, Follow 0)
        Run r;
        r.v[kFollow] = 0; r.v[kDoppler] = 100; r.v[kSize] = 50;
        float worst = 0.0f;
        for (int k = 0; k < 40; ++k)
        {
            r.v[kXPos] = (k & 1) ? 1.0f : -1.0f; r.v[kYPos] = (k & 2) ? 1.0f : -1.0f;
            r.v[kShape] = (float)(k % 5); r.v[kReverse] = (float)((k >> 2) & 1);
            r.go(4800, [](int i) { return sine(i, 100.0); });
        }
        for (size_t i = 1; i < r.oL.size(); ++i) worst = std::max(worst, std::fabs(r.oL[i] - r.oL[i - 1]));
        const float pk = lab::test::peakOf(r.oL);
        LAB_CHECK(std::isfinite(pk) && pk < 1.2f && worst < 0.5f, "jumps: peak %.2f, largest step %.3f", (double)pk, (double)worst);
        std::printf("  pad thrown about: peak %.2f, largest sample step %.3f\n", (double)pk, (double)worst);
    }
    {   // worst case stays bounded (there is no feedback): fastest, biggest, full-scale input for 20 s, every shape
        float pk = 0.0f;
        for (int shape = 0; shape < kNumShapes; ++shape)
        {
            Run r;
            r.v[kShape] = (float)shape; r.v[kRadius] = 1; r.v[kSpeed] = 40; r.v[kSize] = 50; r.v[kDoppler] = 100;
            r.v[kDistance] = 100; r.v[kAir] = 100; r.v[kXPos] = 1; r.v[kYPos] = 1;
            r.go(48000 * 4, [](int i) { return 2.0f * sine(i, 1234.0); });
            r.v[kXPos] = 0; r.v[kYPos] = 0;
            r.go(48000 * 4, [](int i) { return 2.0f * sine(i, 50.0); });
            for (const auto* o : { &r.oL, &r.oR })
                for (float x : *o) { LAB_CHECK(std::isfinite(x), "non-finite"); pk = std::max(pk, std::fabs(x)); }
        }
        LAB_CHECK(pk < 6.0f, "worst case: peak %.2f", (double)pk);
        std::printf("  worst case, full-scale input: peak %.2f\n", (double)pk);
    }
    {   // speed on this computer
        Run r;
        r.v[kShape] = (float)kDrift; r.v[kSpeed] = 40; r.v[kSize] = 50;
        const auto t0 = std::chrono::steady_clock::now();
        r.go(48000 * 20, [](int i) { return sine(i, 220.0); });
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  engine, Drift at 40 Hz: %.2f %% of one core on this computer\n", s / 20.0 * 100.0);
    }
    return lab::test::common<Engine>() ? 1 : 0;
}
