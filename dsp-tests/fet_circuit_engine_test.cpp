// fet_circuit_engine_test — smoke tests for the ported circuit-derived engine.
// Assert-based, no JUCE/iPlug2: headers only.

#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>
#include "FetCircuitEngine.hpp"

static int failures = 0;
static void check (bool cond, const char* msg)
{
    if (! cond)
    {
        ++failures;
        std::printf ("FAIL: %s\n", msg);
    }
}

static void render (eon1176::FetCircuitEngine& e,
                    std::vector<float>& L, std::vector<float>& R, int block)
{
    for (size_t off = 0; off < L.size(); off += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, L.size() - off);
        float* ch[2] = { L.data() + off, R.data() + off };
        e.process (ch, 2, n);
    }
}

static float rms (const std::vector<float>& v)
{
    double acc = 0.0;
    for (float x : v) acc += (double) x * x;
    return (float) std::sqrt (acc / (double) v.size());
}

static bool allFinite (const std::vector<float>& v)
{
    return std::all_of (v.begin(), v.end(),
                        [] (float x) { return std::isfinite (x); });
}

int main()
{
    constexpr double sr = 48000.0;
    constexpr int N = 48000, block = 512;

    // silence in -> near-silence out (UADx is digitally quiet at idle)
    {
        eon1176::FetCircuitEngine e;
        e.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        e.setParameters (p);
        std::vector<float> L (N, 0.0f), R (N, 0.0f);
        render (e, L, R, block);
        check (allFinite (L) && allFinite (R), "silence: finite");
        check (std::max (rms (L), rms (R)) < 1.0e-5f,
               "silence: output near zero");
    }

    // nominal compress: -18 dBFS 1 kHz, 4:1, moderate drive
    {
        eon1176::FetCircuitEngine e;
        e.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        p.inputDb = 0.0f; p.outputDb = 0.0f;
        p.attackUs = 400.0f; p.releaseMs = 400.0f;
        e.setParameters (p);
        std::vector<float> L (N), R (N);
        const float amp = std::pow (10.0f, -18.0f / 20.0f);
        for (int i = 0; i < N; ++i)
        {
            const float s = amp * (float) std::sin (2.0 * M_PI * 1000.0 * i / sr);
            L[i] = s; R[i] = s;
        }
        const float inRms = rms (L);
        render (e, L, R, block);
        check (allFinite (L) && allFinite (R), "nominal: finite");
        double acc = 0.0;
        for (int i = 24000; i < N; ++i) acc += (double) L[i] * L[i];
        const float outRms = (float) std::sqrt (acc / (N - 24000));
        check (outRms > 0.1f * inRms && outRms < inRms,
               "nominal: output compressed, non-trivial");
        check (e.getGainReductionDb() < 0.0f, "nominal: GR negative");
    }

    // colour box: limiting=false -> no gain reduction, still finite
    {
        eon1176::FetCircuitEngine e;
        e.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        p.limiting = false; p.inputDb = 6.0f;
        e.setParameters (p);
        std::vector<float> L (N), R (N);
        for (int i = 0; i < N; ++i)
        {
            const float s = 0.3f * (float) std::sin (2.0 * M_PI * 440.0 * i / sr);
            L[i] = s; R[i] = s;
        }
        render (e, L, R, block);
        check (allFinite (L) && allFinite (R), "colorbox: finite");
        check (e.getGainReductionDb() >= -0.001f, "colorbox: no GR");
    }

    // all buttons + extremes + os switch + oversized block: finite
    {
        eon1176::FetCircuitEngine e;
        e.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        p.allButtons = true; p.attackUs = 20.0f; p.releaseMs = 50.0f;
        p.inputDb = 12.0f; p.outputDb = 12.0f;
        e.setParameters (p);
        for (int f = 0; f <= 2; ++f)
        {
            e.setOversamplingLog2 (f);
            std::vector<float> L (4096), R (4096);
            for (int i = 0; i < 4096; ++i)
            {
                const float s = 0.5f * (float) std::sin (2.0 * M_PI * 7000.0 * i / sr);
                L[i] = s; R[i] = s;
            }
            float* ch[2] = { L.data(), R.data() };
            e.process (ch, 2, 4096);
            check (allFinite (L) && allFinite (R), "extreme+os: finite");
        }
    }

    // non-finite input scrubbed
    {
        eon1176::FetCircuitEngine e;
        e.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        e.setParameters (p);
        std::vector<float> L (1024), R (1024);
        L[100] = std::nanf ("");
        R[200] = INFINITY;
        float* ch[2] = { L.data(), R.data() };
        e.process (ch, 2, 1024);
        check (allFinite (L) && allFinite (R), "nan scrub: finite");
    }

    // determinism: same input twice -> bit-identical output
    {
        eon1176::FetCircuitEngine a, b;
        a.prepare (sr, block, 2);
        b.prepare (sr, block, 2);
        eon1176::FetCircuitEngine::Parameters p;
        p.inputDb = 3.0f;
        a.setParameters (p);
        b.setParameters (p);
        std::vector<float> in (8192);
        for (int i = 0; i < 8192; ++i)
            in[i] = 0.2f * (float) std::sin (2.0 * M_PI * 1200.0 * i / sr);
        std::vector<float> aL = in, aR = in, bL = in, bR = in;
        render (a, aL, aR, block);
        render (b, bL, bR, block);
        check (aL == bL && aR == bR, "determinism: bit-identical");
    }

    if (failures == 0)
        std::printf ("fet_circuit_engine_test: PASS\n");
    else
        std::printf ("fet_circuit_engine_test: %d failures\n", failures);
    return failures;
}
