// fet_circuit_render — offline scenario renderer for FetCircuitEngine.
// Usage: fet_circuit_render in.wav out.wav inNorm outNorm atkNorm relNorm ratioNorm
// norm values are the UADx normalized params (0..1) from the sweep fixture;
// mapped through PanelCal + 1..7 panel dials so both plugins see the same
// faceplate positions. Not a run-all test — a bench tool.

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include "FetCircuitEngine.hpp"

static bool loadWav (const char* path, std::vector<float>& out, int& ch, int& sr)
{
    FILE* f = std::fopen (path, "rb");
    if (! f) return false;
    std::fseek (f, 0, SEEK_END);
    const long sz = std::ftell (f);
    std::fseek (f, 0, SEEK_SET);
    std::vector<uint8_t> data ((size_t) sz);
    std::fread (data.data(), 1, (size_t) sz, f);
    std::fclose (f);
    if (sz < 44 || std::memcmp (data.data(), "RIFF", 4)) return false;
    uint16_t tag = 0, bits = 0, nch = 0; uint32_t rate = 0;
    const uint8_t* pcm = nullptr; size_t pcmBytes = 0;
    for (size_t p = 12; p + 8 <= (size_t) sz;)
    {
        const uint32_t csz = *reinterpret_cast<const uint32_t*> (data.data() + p + 4);
        if (! std::memcmp (data.data() + p, "fmt ", 4))
        {
            tag  = *reinterpret_cast<const uint16_t*> (data.data() + p + 8);
            nch  = *reinterpret_cast<const uint16_t*> (data.data() + p + 10);
            rate = *reinterpret_cast<const uint32_t*> (data.data() + p + 12);
            bits = *reinterpret_cast<const uint16_t*> (data.data() + p + 22);
        }
        else if (! std::memcmp (data.data() + p, "data", 4))
        {
            pcm = data.data() + p + 8;
            pcmBytes = std::min<size_t> (csz, (size_t) sz - p - 8);
        }
        p += 8 + csz + (csz & 1);
    }
    if (! pcm || ! nch || ! rate) return false;
    ch = nch; sr = (int) rate;
    const size_t frames = pcmBytes / (nch * (bits / 8));
    out.resize (frames * nch);
    if (tag == 3 && bits == 32)
        std::memcpy (out.data(), pcm, frames * nch * 4);
    else if (tag == 1 && bits == 16)
        for (size_t i = 0; i < frames * nch; ++i)
            out[i] = reinterpret_cast<const int16_t*> (pcm)[i] / 32768.0f;
    else if (tag == 1 && bits == 24)
        for (size_t i = 0; i < frames * nch; ++i)
        {
            const uint8_t* b = pcm + 3 * i;
            int32_t v = b[0] | (b[1] << 8) | (b[2] << 16);
            if (v & 0x800000) v -= 0x1000000;
            out[i] = v / 8388608.0f;
        }
    else if (tag == 1 && bits == 32)
        for (size_t i = 0; i < frames * nch; ++i)
            out[i] = reinterpret_cast<const int32_t*> (pcm)[i] / 2147483648.0;
    else return false;
    return true;
}

static bool writeWav (const char* path, const std::vector<float>& in,
                      int frames, int nch, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (! f) return false;
    const uint32_t dataBytes = (uint32_t) (frames * nch * 4);
    const uint32_t riff = 36 + dataBytes;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f);
    std::fwrite ("WAVE", 1, 4, f); std::fwrite ("fmt ", 1, 4, f);
    const uint32_t fmtSz = 16; const uint16_t tag = 3, chs = (uint16_t) nch, bits = 32, ba = (uint16_t) (nch * 4);
    const uint32_t srr = (uint32_t) sr, br = (uint32_t) sr * ba;
    std::fwrite (&fmtSz, 4, 1, f); std::fwrite (&tag, 2, 1, f);
    std::fwrite (&chs, 2, 1, f); std::fwrite (&srr, 4, 1, f);
    std::fwrite (&br, 4, 1, f); std::fwrite (&ba, 2, 1, f); std::fwrite (&bits, 2, 1, f);
    std::fwrite ("data", 1, 4, f); std::fwrite (&dataBytes, 4, 1, f);
    std::fwrite (in.data(), 4, (size_t) frames * nch, f);
    std::fclose (f);
    return true;
}

int main (int argc, char** argv)
{
    if (argc < 8)
    {
        std::fprintf (stderr, "usage: %s in.wav out.wav inNorm outNorm atkNorm relNorm ratioNorm\n", argv[0]);
        return 2;
    }
    std::vector<float> inter;
    int nch = 0, sr = 0;
    if (! loadWav (argv[1], inter, nch, sr))
    {
        std::fprintf (stderr, "cannot read %s\n", argv[1]);
        return 2;
    }
    const float inNorm = std::atof (argv[3]);
    const float outNorm = std::atof (argv[4]);
    const float atkNorm = std::atof (argv[5]);
    const float relNorm = std::atof (argv[6]);
    // optional arg8/arg9: raw internal inputDb/outputDb overrides for calibration
    const float rawInDb  = argc > 8 ? std::atof (argv[8]) : 9999.0f;
    const float rawOutDb = argc > 9 ? std::atof (argv[9]) : 9999.0f;
    // optional arg10/arg11: ironAmount / linearisation probes
    const float rawIron = argc > 10 ? std::atof (argv[10]) : -1.0f;
    const float rawLin  = argc > 11 ? std::atof (argv[11]) : -1.0f;
    const float ratNorm = std::atof (argv[7]);

    eon1176::FetCircuitEngine e;
    const int block = 512;
    e.prepare ((double) sr, block, nch);
    eon1176::FetCircuitEngine::Parameters p;
    // faceplate: normalized 0..1 over the -55..0 attenuator dial
    auto faceplate = [] (float n) { return -55.0f + 55.0f * n; };
    p.inputDb  = rawInDb  < 9000.0f ? rawInDb  : eon1176::FetCircuitEngine::PanelCal::mapInput  (faceplate (inNorm));
    p.outputDb = rawOutDb < 9000.0f ? rawOutDb : eon1176::FetCircuitEngine::PanelCal::mapOutput (faceplate (outNorm));
    // attack: normalized through the measured warp (see PanelCal::attackUsNorm)
    const float relDial = 1.0f + 6.0f * relNorm;
    p.attackUs  = eon1176::FetCircuitEngine::PanelCal::attackUsNorm (atkNorm);
    p.releaseMs = eon1176::FetCircuitEngine::PanelCal::releaseMs (relDial);
    const int ri = (int) std::lround (ratNorm * 4.0f);
    if (ri >= 4) p.allButtons = true;
    else p.ratio = (eon1176::FetCircuitEngine::Ratio) ri;
    if (rawIron >= 0.0f) p.ironAmount = rawIron;
    if (rawLin  >= 0.0f) p.linearisation = rawLin;
    // optional arg12/arg13: all-buttons drive/bias fit multipliers
    if (argc > 12) p.allDriveMul = std::atof (argv[12]);
    if (argc > 13) p.allBiasMul  = std::atof (argv[13]);
    if (argc > 14) p.allGainDb   = std::atof (argv[14]);
    if (argc > 15) p.allRelScale = std::atof (argv[15]);
    e.setParameters (p);

    std::fprintf (stderr, "faceplate in=%.1f out=%.1f -> internal %.2f/%.2f dB, atk %.1fus rel %.0fms ratio %d\n",
                  faceplate (inNorm), faceplate (outNorm), p.inputDb, p.outputDb,
                  p.attackUs, p.releaseMs, ri);

    std::vector<float> L ((size_t) inter.size() / nch), R (L.size());
    for (size_t i = 0; i < L.size(); ++i)
    {
        L[i] = inter[i * nch];
        R[i] = nch > 1 ? inter[i * nch + 1] : inter[i * nch];
    }
    for (size_t off = 0; off < L.size(); off += block)
    {
        const int n = (int) std::min ((size_t) block, L.size() - off);
        float* ch[2] = { L.data() + off, R.data() + off };
        e.process (ch, 2, n);
    }
    for (size_t i = 0; i < L.size(); ++i)
    {
        inter[i * nch] = L[i];
        if (nch > 1) inter[i * nch + 1] = R[i];
    }
    if (! writeWav (argv[2], inter, (int) L.size(), nch, sr)) return 2;
    std::fprintf (stderr, "GR peak %.2f dB\n", e.getGainReductionDb());
    return 0;
}
