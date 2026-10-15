#pragma once
//
// FetCircuitEngine — circuit-derived 1176 FET limiter engine (v2 probe).
//
// Ported from Paulllux/fetcomp-dsp (FetLimiterDsp.h), MIT License,
// Copyright (c) 2026 Paul Ulrix. JUCE dependencies removed: AudioBuffer ->
// raw float buffers, juce::dsp::Oversampling -> eon::Oversampler,
// SmoothedValue -> local linear ramp, dsp_math::fastTanh/fastExp2 ->
// std::tanh/std::exp2 (exact forms; fast approximations only if the CPU gate
// fails). Original measured/circuit constants are kept verbatim.
//
// Key architecture vs FET1176Processor: feedback topology — the sidechain
// taps AFTER the gain cell, so compression ratio, knee and drive-stiffening
// emerge from the loop instead of a static dB curve. See
// docs/FET-CIRCUIT-ENGINE-DESIGN.md.

#include <array>
#include <cmath>
#include <algorithm>
#include <vector>

#include "Dsp/Oversampling.h"
#include "Dsp/RtGuard.h"

namespace eon1176
{

class FetCircuitEngine
{
public:
    enum class Ratio { four, eight, twelve, twenty };

    struct Parameters
    {
        float inputDb    = 0.0f;   // -60 .. 0 in the reference UI contract
        float outputDb   = 0.0f;
        Ratio ratio      = Ratio::four;
        bool  allButtons = false;
        float attackUs   = 400.0f;  // 20 .. 800
        float releaseMs  = 400.0f;  // 50 .. 1100
        bool  limiting   = true;    // false = colour box (attack OFF detent)
        float linearisation = 0.5f;  // 0 = RevA full h2, 0.5 = LN cancel (ours: 0.5, see FCE-PHASEC)
        float idss       = 0.010f;
        float pinchOffV  = -3.0f;
        float ironAmount = 0.3f;    // ours: 0.3 matches local UADx THD floor (FCE-PHASEC-2026-10-15)
        float mix        = 1.0f;
        int   txModel    = 1;      // 1 = mode-B passive RL iron, 0 = v1
        int   relModel   = 1;
        // all-buttons fit multipliers — upstream's own pole-B[4] fit was left
        // "RATCAL pending"; we refit against the local UADx (Phase C).
        float allDriveMul = 1.10f;
        float allBiasMul  = 0.90f;
        // UADx all-buttons sits hotter than r20 below the knee (statics grid,
        // all input norms) — ratio-network gain, not GR. 2.0 dB minimises the
        // all-mode level grid: rms 0.15 dB, max cell 0.36 dB (2026-10-15).
        float allGainDb   = 2.0f;
        // All ratio resistors in parallel also shrink the release network:
        // UADx all-mode release lands in ~150 ms where the normal path creeps
        // >1 s. Scales the release+reservoir taus (Phase C follow-up fit on
        // the all_a5r5 level_step fixture — single norm .5 datapoint).
        float allRelScale = 0.07f;
    };

    void prepare (double newSampleRate, int blockSize, int numChannels = 2)
    {
        sampleRate    = newSampleRate;
        channels      = std::max (1, numChannels);
        preparedBlock = std::max (1, blockSize);

        for (int f = 0; f < 3; ++f)
        {
            // index = log2 factor: [0] unused (1x copy), [1]=2x, [2]=4x
            oversamplers[f].prepare (std::max (1, preparedBlock));
            if (f > 0) oversamplers[f].setStages (f);
        }

        osRate = sampleRate * (double) (1 << osFactorLog2);

        smoothedInput .reset (osRate, GainSmoothingSeconds);
        smoothedOutput.reset (osRate, GainSmoothingSeconds);
        smoothedInput .setCurrentAndTargetValue (dbToGain (params.inputDb));
        smoothedOutput.setCurrentAndTargetValue (dbToGain (params.outputDb));

        dryBuffer.assign ((size_t) channels * (size_t) preparedBlock, 0.0f);
        for (int c = 0; c < MaxChannels; ++c)
        {
            upScratch[c].assign ((size_t) preparedBlock * 4u, 0.0f);
            downScratch[c].assign ((size_t) preparedBlock, 0.0f);
        }

        updateCoefficients();
        reset();
    }

    void setOversamplingLog2 (int newFactorLog2)
    {
        const int f = std::clamp (newFactorLog2, 0, 2);
        if (f == osFactorLog2)
            return;
        osFactorLog2 = f;
        osRate = sampleRate * (double) (1 << osFactorLog2);
        smoothedInput .reset (osRate, GainSmoothingSeconds);
        smoothedOutput.reset (osRate, GainSmoothingSeconds);
        smoothedInput .setCurrentAndTargetValue (dbToGain (params.inputDb));
        smoothedOutput.setCurrentAndTargetValue (dbToGain (params.outputDb));
        updateCoefficients();
        oversamplers[osFactorLog2].reset();
    }

    int getOversamplingLog2() const noexcept { return osFactorLog2; }

    // Roundtrip oversampler latency in base-rate samples (host PDC).
    double getLatencySamples() const noexcept
    { return oversamplers[osFactorLog2].latencySamples(); }

    void reset()
    {
        for (auto& s : state)
        {
            s.env = 0.0f; s.envRes = 0.0f; s.biasShift = 0.0f;
            s.envDischargeGate = 1.0f; s.ctrlVolts = 0.0f; s.lastCell = 0.0f;
        }
        for (auto& h : hpState) h.z = 0.0f;
        for (auto& t : txState) t = TxState {};
        peakGrDb = 0.0f;
        for (auto& os : oversamplers) os.reset();
    }

    void setParameters (const Parameters& p)
    {
        const bool timingChanged = (p.attackUs != params.attackUs)
                                || (p.releaseMs != params.releaseMs);
        const bool cellChanged = (p.linearisation != params.linearisation)
                              || (p.idss != params.idss)
                              || (p.pinchOffV != params.pinchOffV);
        const bool ratioChanged = (p.ratio != params.ratio)
                               || (p.allButtons != params.allButtons);
        const bool txModelChanged  = (p.txModel != params.txModel);
        const bool relModelChanged = (p.relModel != params.relModel);
        const bool ironChanged  = (p.ironAmount != params.ironAmount)
                               || txModelChanged;

        params = p;

        params.attackUs      = std::clamp (params.attackUs, 20.0f, 800.0f);
        params.releaseMs     = std::clamp (params.releaseMs, 50.0f, 1100.0f);
        params.linearisation = std::clamp (params.linearisation, 0.0f, 0.5f);
        params.pinchOffV     = std::min (params.pinchOffV, -0.5f);
        params.idss          = std::max (params.idss, 1.0e-4f);
        params.mix           = std::clamp (params.mix, 0.0f, 1.0f);
        params.ironAmount    = std::clamp (params.ironAmount, 0.0f, 1.0f);

        const float inG  = dbToGain (params.inputDb);
        const float outG = dbToGain (params.outputDb + (params.allButtons ? params.allGainDb : 0.0f));

        // Ramp knob moves, but SNAP the first set after prepare — a preset
        // load gliding over 20 ms made every attack read 1161 us upstream.
        if (gainsPrimed)
        {
            smoothedInput .setTargetValue (inG);
            smoothedOutput.setTargetValue (outG);
        }
        else
        {
            smoothedInput .setCurrentAndTargetValue (inG);
            smoothedOutput.setCurrentAndTargetValue (outG);
            gainsPrimed = true;
        }

        if (timingChanged || cellChanged || ratioChanged || ironChanged || relModelChanged)
            updateCoefficients();

        if (relModelChanged)
            for (auto& st : state)
                st.envRes = st.env;

        // The two iron models run 111x apart in flux scale; rescale shared
        // state on switch or the incoming mode lands at a crushed op point.
        if (txModelChanged)
        {
            const float f = (params.txModel == 1)
                              ? TxFluxScaleB / (float) TxFluxScale
                              : (float) TxFluxScale / TxFluxScaleB;
            for (auto& t : txState)
            {
                t.H *= f;
                t.M = std::clamp (t.M * f, -4.0f, 4.0f);
            }
        }
    }

    float getGainReductionDb() const noexcept { return peakGrDb; }

    // Faceplate mapping shared with fixtures. The UADx Input/Output are
    // attenuators with a measured non-linear taper (fetcomp PanelCal,
    // bisected against the UADx). Maps faceplate dB (-60..0) to internal dB.
    struct PanelCal
    {
        // dp tables re-fitted 2026-10-15 against the local UADx 1176
        // (eonqc statics/level/input/output sweeps, run b6aac5f8 + e0c4b64e
        // + 99049c62 + in25/in75/in100 sets). Upstream values differed by
        // +1.6..+6.5 dB input drive through the mid band and a steeper
        // output law; see quality/uad-1176/FCE-PHASEC-2026-10-15.md.
        static float mapInput (float knobDb) noexcept
        {
            static constexpr float kp[17] = { -55.0f, -50.0f, -45.0f, -40.0f, -36.0f, -33.0f,
                                              -30.0f, -27.0f, -24.0f, -21.0f, -18.0f, -15.0f,
                                              -12.0f, -9.0f, -6.0f, -3.0f, 0.0f };
            static constexpr float dp[17] = { -23.61f, -20.36f, -15.57f, -6.86f, -3.51f, -1.80f,
                                              0.35f, 6.76f, 9.62f, 13.22f, 14.17f, 15.22f,
                                              16.66f, 20.41f, 20.35f, 20.11f, 19.86f };
            return interp (knobDb, kp, dp);
        }
        static float mapOutput (float knobDb) noexcept
        {
            static constexpr float kp[17] = { -55.0f, -50.0f, -45.0f, -40.0f, -36.0f, -33.0f,
                                              -30.0f, -27.0f, -24.0f, -21.0f, -18.0f, -15.0f,
                                              -12.0f, -9.0f, -6.0f, -3.0f, 0.0f };
            static constexpr float dp[17] = { -80.55f, -61.70f, -42.90f, -26.30f, -18.70f, -13.00f,
                                              -7.30f, -1.80f, 1.90f, 5.90f, 9.00f, 12.05f,
                                              14.06f, 15.50f, 16.80f, 18.10f, 19.35f };
            return interp (knobDb, kp, dp);
        }
        static float attackUs (float dial) noexcept
        { return 800.0f * std::pow (20.0f / 800.0f, (dial - 1.0f) / 6.0f); }
        static float releaseMs (float dial) noexcept
        { return 1100.0f * std::pow (50.0f / 1100.0f, (dial - 1.0f) / 6.0f); }
        // our UADx attack knob stays in the slow half of the taper until
        // ~norm .75 then snaps fast — warp the normalized host value before
        // the dial law (measured 2026-10-15, level_step GR envelopes).
        static float attackUsNorm (float n) noexcept
        { return attackUs (1.0f + 6.0f * std::pow (n, 5.0f)); }

    private:
        static float interp (float k, const float (&kp)[17], const float (&dp)[17]) noexcept
        {
            if (k <= -57.5f) return -120.0f;
            float d;
            if      (k <= kp[0])  d = dp[0] + (k - kp[0]) * (dp[1] - dp[0]) / (kp[1] - kp[0]);
            else if (k >= kp[16]) d = dp[16];
            else
            {
                d = dp[16];
                for (int i = 1; i < 17; ++i)
                    if (k <= kp[i])
                        { d = dp[i-1] + (k - kp[i-1]) * (dp[i] - dp[i-1]) / (kp[i] - kp[i-1]); break; }
            }
            return std::clamp (d, -120.0f, 25.0f);
        }
    };

    // buffer: interleaved-per-channel pointers, n samples per channel.
    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (numSamples <= preparedBlock)
        {
            processChunk (channels, numChannels, numSamples);
            return;
        }
        // Oversized host blocks: slice rather than allocate. Note each slice
        // is processed independently — identical to upstream behaviour.
        int done = 0;
        float worstGr = 0.0f;
        while (done < numSamples)
        {
            const int n = std::min (preparedBlock, numSamples - done);
            float* wptrs[2] = { channels[0] + done,
                                numChannels > 1 ? channels[1] + done : nullptr };
            processChunk (wptrs, numChannels, n);
            worstGr = std::min (worstGr, peakGrDb);
            done += n;
        }
        peakGrDb = worstGr;
    }

private:
    void processChunk (float* const* chanPtrs, int numChannels, int numSamples)
    {
        if (numSamples <= 0 || numChannels <= 0) return;

        const int numCh = std::min (numChannels, MaxChannels);
        const int factor = 1 << osFactorLog2;
        const int osSamples = numSamples * factor;

        // Dry copy before anything touches the input (parallel blend).
        for (int c = 0; c < numCh; ++c)
            std::copy_n (chanPtrs[c], numSamples, dryBuffer.data() + (size_t) c * (size_t) preparedBlock);

        for (int c = 0; c < numCh; ++c)
        {
            if (osFactorLog2 > 0)
            {
                eon::Oversampler& os = oversamplers[osFactorLog2];
                os.up (chanPtrs[c], numSamples, upScratch[c].data());
            }
            else
                std::copy_n (chanPtrs[c], numSamples, upScratch[c].data());
        }

        // ONE detector for both channels: max(|L|,|R|). Independent envelopes
        // measured 7 dB of stereo image wander upstream.
        {
            float* dL = upScratch[0].data();
            float* dR = (numCh > 1) ? upScratch[1].data() : nullptr;
            auto& s = state[0];

            const bool hasRight    = (dR != nullptr);
            const bool useLimiting = params.limiting;
            float blockPeakGr = 0.0f;

            for (int i = 0; i < osSamples; ++i)
            {
                float xL = dL[i];
                float xR = hasRight ? dR[i] : 0.0f;
                if (! std::isfinite (xL)) xL = 0.0f;
                if (! std::isfinite (xR)) xR = 0.0f;

                const float inG  = smoothedInput .getNextValue();
                const float outG = smoothedOutput.getNextValue();

                float x = xL * inG;
                xR *= inG;

                // Input coupling: transformer-in / cap-out means DC never
                // reaches the FET; an offset would read as permanent signal.
                x  = highPass (x,  hpState[0]);
                xR = highPass (xR, hpState[1]);

                // Gain cell: gate sits at pinch-off at rest; sidechain opens
                // the channel, shunting signal. Audio-unit signal is scaled
                // into device volts — full-scale into the JFET law gave 23%
                // THD upstream, not a real unit's <0.5%.
                // Input-side soft even-order stage (input transformer-ish):
                // our UADx shows input-driven h2 rising ~1 dB/dB with level
                // (ratio-independent at high drive) while upstream's input
                // coupling was a plain HP filter. b/c fitted 2026-10-15 to
                // the local UADx h2-vs-level curve, rms err ~0.35 dB.
                x  += PreCellB * x  * std::tanh (PreCellC * x);
                xR += PreCellB * xR * std::tanh (PreCellC * xR);
                const float G0  = twoBeta * s.ctrlVolts;
                const float v   = solveCell (x  * CellVoltsPerUnit, G0, cellK) * InvCellVolts;
                const float vR  = hasRight
                                ? solveCell (xR * CellVoltsPerUnit, G0, cellK) * InvCellVolts
                                : 0.0f;

                // Sidechain tapped AFTER the cell (feedback). This sample's
                // detector output drives next sample's G0 — the implicit
                // one-sample loop delay.
                const float rect = hasRight ? std::max (std::fabs (v), std::fabs (vR))
                                            : std::fabs (v);

                if (! useLimiting)
                {
                    s.env = 0.0f; s.envRes = 0.0f; s.biasShift = 0.0f;
                }
                else
                {
                    // ATTACK: slew-limited charge, exponential landing.
                    // Comparator charge law (DiodeKneeV=0 = shipping).
                    const float over = rect - s.env;
                    if (over > 0.0f)
                        s.env += std::min (attackStep, over * attackRcCoef);

                    s.envDischargeGate = (over > 0.0f) ? 0.0f : 1.0f;
                }

                if (useLimiting)
                {
                    // RELEASE: exponential discharge toward the Q-bias node
                    // (envBias + biasShift memory), gated off while the diode
                    // conducts.
                    const float biasEff = envBias + s.biasShift;
                    const float dis = (biasEff - s.env) * releaseCoef * s.envDischargeGate;
                    s.env += dis;
                    if (dis < 0.0f)
                        s.biasShift -= biasFracEff * dis;
                }

                // Reservoir behind the fast node; different caps give the two
                // directions different taus. No-ops when relModel==0.
                s.env    += (s.envRes - s.env) * relCoupleA;
                s.envRes += (s.env - s.envRes) * relChargeB;
                s.biasShift -= s.biasShift * biasDrainCoef;

                if (! std::isfinite (s.env))       s.env = 0.0f;
                if (! std::isfinite (s.envRes))    s.envRes = 0.0f;
                if (! std::isfinite (s.biasShift)) s.biasShift = 0.0f;

                s.env       = std::clamp (s.env, 0.0f, (float) MaxEnvelope);
                s.envRes    = std::clamp (s.envRes, 0.0f, (float) MaxEnvelope);
                s.biasShift = std::clamp (s.biasShift, 0.0f, 0.5f * (float) MaxEnvelope);

                // Detector law: diode exponent. Ratio emerges from the ratio
                // bank's drive/bias pair — more drive genuinely gives a
                // higher effective ratio.
                const float arg = std::clamp (
                    (ratioDrive * s.env - ratioBiasV) * DetectorExpScale,
                    -43.3f, 28.9f);
                s.ctrlVolts = std::clamp (
                    DetectorK * (std::exp2f (arg) - 1.0f),
                    0.0f, (float) MaxCtrlVolts);

                // Output section: cell -> Class A -> Output knob -> iron.
                dL[i] = transformer (classA (v) * outG, txState[0]);
                if (hasRight)
                    dR[i] = transformer (classA (vR) * outG, txState[1]);

                s.lastCell = v;
            }

            const float G0f  = 2.0f * beta * s.ctrlVolts;
            const float lin  = 1.0f / (1.0f + R5 * G0f);
            blockPeakGr = std::min (blockPeakGr,
                                    20.0f * std::log10 (std::max (lin, 1.0e-6f)));
            peakGrDb = std::max (blockPeakGr, -60.0f);
        }

        for (int c = 0; c < numCh; ++c)
        {
            if (osFactorLog2 > 0)
                oversamplers[osFactorLog2].down (upScratch[c].data(), chanPtrs[c], numSamples);
            else
                std::copy_n (upScratch[c].data(), numSamples, chanPtrs[c]);
        }

        if (params.mix < 1.0f)
        {
            const float wet = params.mix;
            const float dry = 1.0f - wet;
            for (int c = 0; c < numCh; ++c)
            {
                float* w = chanPtrs[c];
                const float* r = dryBuffer.data() + (size_t) c * (size_t) preparedBlock;
                for (int i = 0; i < numSamples; ++i)
                    w[i] = w[i] * wet + r[i] * dry;
            }
        }
    }

    // R5*k*v^2 + (1 + R5*G0)*v - x = 0 ; k==0 -> plain divider.
    static inline float solveCell (float x, float G0, float k) noexcept
    {
        const float b = 1.0f + R5 * G0;
        if (std::fabs (k) < 1.0e-12f)
            return x / std::max (1.0e-6f, b);
        const float a    = R5 * k;
        const float disc = b * b + 4.0f * a * x;
        if (disc <= 0.0f)
            return -b / (2.0f * a);
        return (-b + std::sqrt (disc)) / (2.0f * a);
    }

    inline float classA (float x) const noexcept
    {
        const float xc = std::clamp (x, -RailVolts, RailVolts);
        return (std::tanh (classADrive * xc + ClassABias) - classABiasOut) * classANorm;
    }

    // Langevin L(x) and L'(x) in one call. Threshold 0.5 (not the literature's
    // 1e-4): in float, catastrophic cancellation below ~2e-4 returns garbage
    // — upstream measured THD rising with frequency.
    static inline void langevinPair (float x, float& L, float& Lp) noexcept
    {
        if (std::fabs (x) > 0.5f)
        {
            const float ct = 1.0f / std::tanh (x);
            L  = ct - 1.0f / x;
            Lp = 1.0f / (x * x) - ct * ct + 1.0f;
            return;
        }
        const float x2 = x * x;
        L  = x * (1.0f / 3.0f - x2 * (1.0f / 45.0f - x2 * (2.0f / 945.0f)));
        Lp = 1.0f / 3.0f - x2 * (1.0f / 15.0f - x2 * (2.0f / 189.0f));
    }

    inline float jilesAthertonSlope (float M, float H, float Hdot) const noexcept
    {
        // Asymmetry in SHAPE (drive-proportional), not a DC offset.
        const float qRaw = (H + txAlpha * M) * invTxA;
        const float aEff = 1.0f + txCoreAsym * std::tanh (
                               std::clamp (qRaw, -RailVolts, RailVolts));
        const float invAEff = 1.0f / aEff;
        const float Q = qRaw * invAEff;

        float Man, dManRaw;
        langevinPair (Q, Man, dManRaw);
        const float dMan = dManRaw * invTxA * invAEff;

        const float diff  = Man - M;
        const float delta = (Hdot >= 0.0f) ? 1.0f : -1.0f;
        const float deltaM = ((delta > 0.0f) == (diff > 0.0f)) ? 1.0f : 0.0f;

        float den = oneMinusCk * delta - txAlpha * diff;
        if (std::fabs (den) < 1.0e-6f)
            den = (den < 0.0f) ? -1.0e-6f : 1.0e-6f;

        const float irr = oneMinusC * deltaM * diff / den;
        const float rev = txC * dMan;
        const float scale = 1.0f - cAlpha * dMan;
        return (irr + rev) / (std::fabs (scale) < 1.0e-6f ? 1.0e-6f : scale);
    }

    struct TxState { float H = 0.0f, M = 0.0f, lp = 0.0f; };

    inline float transformer (float x, TxState& s) const noexcept
    {
        float y;
        if (txCorrect)
        {
            // Mode B: winding imposes flux (B = integral of V), core answers
            // with H(B); magnetising current drops across source impedance —
            // a passive RL divider, unity-capped. Bass thins when it distorts.
            y = (x - txSrcB * s.H) * TxBTrim;
            const float dB  = y * txFluxGain;
            const float s2b = jilesAthertonSlope (s.M, s.H, dB);
            const float dH  = dB / std::max (0.05f, 1.0f + s2b);
            s.H += dH;
            s.M += s2b * dH;
            if (! std::isfinite (s.H)) s.H = 0.0f;
            if (! std::isfinite (s.M)) s.M = 0.0f;
            s.H *= txDecay;
            s.M  = std::clamp (s.M, -4.0f, 4.0f);
        }
        else
        {
            const float Hdot = x * txFluxGain;
            const float s2 = jilesAthertonSlope (s.M, s.H, Hdot);
            s.H += Hdot;
            s.M += s2 * Hdot;
            if (! std::isfinite (s.H)) s.H = 0.0f;
            if (! std::isfinite (s.M)) s.M = 0.0f;
            s.H *= txDecay;
            s.M  = std::clamp (s.M, -4.0f, 4.0f);
            // dB/dt = Hdot*(1 + dM/dH); factored form cancels the huge gain.
            y = x * (1.0f + s2) * txNorm;
        }

        s.lp += (y - s.lp) * txLeakCoef;
        if (! std::isfinite (s.lp)) s.lp = 0.0f;
        return s.lp;
    }

    struct HpState { float z = 0.0f; };
    inline float highPass (float x, HpState& s) const noexcept
    {
        const float v  = (x - s.z) * hpG;
        const float lp = v + s.z;
        s.z = lp + v;
        if (! std::isfinite (s.z))
            s.z = 0.0f;
        return x - lp;
    }

    struct LinearSmoother
    {
        void reset (double rate, double seconds)
        {
            steps = std::max (1.0, rate * seconds);
            remaining = 0;
        }
        void setCurrentAndTargetValue (float v) { current = target = v; remaining = 0; step = 0.0f; }
        void setTargetValue (float v)
        {
            target = v;
            remaining = (int) steps;
            step = (target - current) / (float) remaining;
        }
        float getNextValue()
        {
            if (remaining > 0)
            {
                current += step;
                --remaining;
            }
            else current = target;
            return current;
        }
        float current = 1.0f, target = 1.0f, step = 0.0f;
        double steps = 1.0;
        int remaining = 0;
    };

    static float dbToGain (float db) noexcept
    { return std::pow (10.0f, db / 20.0f); }

    float timeToCoefficient (double seconds) const noexcept
    {
        if (seconds <= 0.0 || osRate <= 0.0) return 1.0f;
        return (float) (1.0 - std::exp (-1.0 / (seconds * osRate)));
    }

    void updateCoefficients()
    {
        txCorrect = (params.txModel == 1);
        beta = params.idss / (params.pinchOffV * params.pinchOffV);

        const double g = std::tan (3.14159265358979323846
                                 * CouplingHz / std::max (1.0, osRate));
        hpG = (float) (g / (1.0 + g));

        classADrive   = ClassADriveBase * std::max (1.0e-4f, params.ironAmount);
        classABiasOut = std::tanh (ClassABias);
        classANorm    = 1.0f / (classADrive * (1.0f - classABiasOut * classABiasOut));

        const double wLf = 2.0 * 3.14159265358979323846
                           * TxLowCornerHz / std::max (1.0, osRate);
        txDecay    = (float) (1.0 - wLf);
        txFluxGain = (float) ((txCorrect ? (double) TxFluxScaleB : TxFluxScale)
                              * (double) params.ironAmount
                              * 2.0 * 3.14159265358979323846 * 50.0
                              / std::max (1.0, osRate));

        twoBeta = 2.0f * beta;
        cellK   = beta * (2.0f * params.linearisation - 1.0f);

        txA     = TxCoreA;
        txK     = txCorrect ? TxCoreK * TxKScaleB : TxCoreK;
        txC     = TxCoreC;
        txAlpha = TxCoreAlpha;
        txCoreAsym = txCorrect ? TxAsymB : TxCoreAsym;
        invTxA     = 1.0f / txA;
        oneMinusC  = 1.0f - txC;
        oneMinusCk = oneMinusC * txK;
        cAlpha     = txC * txAlpha;

        txSrcB = TxSrcB;
        if (txCorrect)
            txLeakCoef = (float) (1.0 - std::exp (-2.0 * 3.14159265358979323846
                                                  * TxLeakageHz / std::max (1.0, osRate)));
        else
        {
            const double wHf = 2.0 * 3.14159265358979323846
                               * TxLeakageHz / std::max (1.0, osRate);
            txLeakCoef = (float) std::clamp (wHf, 0.0, 1.0);
        }

        // Attack dial: mid-anchored two-segment log taper (measured UAD pot).
        const double atkNom  = (double) params.attackUs * 1.0e-6;
        const double atkFrac = std::clamp (
            std::log (atkNom / 20.0e-6) / std::log (800.0 / 20.0), 0.0, 1.0);
        const double atkMid  = std::sqrt (20.0e-6 * 800.0e-6) * AtkMidScale;
        const double attackSec = (atkFrac <= 0.5)
            ? 20.0e-6 * std::pow (atkMid / 20.0e-6, atkFrac / 0.5)
            : atkMid * std::pow (800.0e-6 / atkMid, (atkFrac - 0.5) / 0.5);
        const double relScale = params.allButtons ? (double) params.allRelScale : 1.0;
        const double releaseSec = (double) params.releaseMs * 1.0e-3;

        attackStep  = (float) (EnvSlewSpan / std::max (1.0, attackSec * osRate));
        attackRcCoef = (float) (1.0 - std::exp (
            -1.0 / std::max (1.0, AtkLandFactor * attackSec * osRate)));

        // Release: exponential discharge toward the Q-bias point through the
        // dialled resistance into the 0.22 uF release cap.
        {
            const double relFrac = std::clamp (
                std::log (releaseSec / 0.050) / std::log (1.100 / 0.050), 0.0, 1.0);
            const double relRMid = std::sqrt (270.0e3 * 5.27e6) * (double) RelMidScale;
            const bool relNet = RelNetworkOn && params.relModel == 1;
            const double relR = ! relNet
                ? 270.0e3 * std::pow (5.27e6 / 270.0e3, relFrac)
                : (relFrac <= 0.5)
                    ? 270.0e3 * std::pow (relRMid / 270.0e3, relFrac / 0.5)
                    : relRMid * std::pow (5.27e6 / relRMid, (relFrac - 0.5) / 0.5);

            const double cTot = 0.22e-6;
            if (relNet)
            {
                releaseCoef = timeToCoefficient (relR * cTot * relScale / (1.0 + (double) RelCapRatio));
                relCoupleA  = timeToCoefficient (RelCoupleTauMs * 1.0e-3 * relScale);
                relChargeB  = timeToCoefficient (RelCoupleTauMs * 1.0e-3 * RelCapRatio * relScale);
                biasFracEff = BiasChargeFrac;
            }
            else
            {
                releaseCoef = timeToCoefficient (relR * cTot * relScale);
                relCoupleA  = 0.0f;
                relChargeB  = 0.0f;
                biasFracEff = 0.0f;
            }
            biasDrainCoef = timeToCoefficient ((double) BiasTauSec * relScale);
        }

        // Ratio bank (Rev D drawing values) × solved pole-B trims.
        struct RatioFit { float drive, biasR; };
        RatioFit fit;
        if (params.allButtons)
            fit = { 0.456f, 150.0f };   // max drive vs lowest threshold
        else
        {
            switch (params.ratio)
            {
                case Ratio::four:   fit = { 0.166f,  150.0f }; break;
                case Ratio::eight:  fit = { 0.207f,  620.0f }; break;
                case Ratio::twelve: fit = { 0.275f, 1180.0f }; break;
                case Ratio::twenty: fit = { 0.456f, 2680.0f }; break;
            }
        }
        {
            const int sel = params.allButtons ? 4 : (int) params.ratio;
            const float dm = params.allButtons ? params.allDriveMul : 1.0f;
            const float bm = params.allButtons ? params.allBiasMul : 1.0f;
            ratioDrive = fit.drive * DriveScale * poleBDrive[sel] * dm;
            ratioBiasV = fit.biasR * BiasScale  * poleBBias[sel] * bm;
        }
        envBias = QBiasFrac * (ratioBiasV / std::max (1.0e-6f, ratioDrive));
    }

    static constexpr float R5 = 27000.0f;
    static constexpr float MaxCtrlVolts = 2.0f;
    static constexpr float CellVoltsPerUnit = 0.03f;
    static constexpr float RailVolts = 40.0f;
    static constexpr float InvCellVolts = 1.0f / CellVoltsPerUnit;
    static constexpr float DriveScale    = 1.0f;
    static constexpr float BiasScale     = 3.3e-5f;
    static constexpr float DetectorInvVt = 180.0f;
    static constexpr float PreCellB      = 0.0588f;
    static constexpr float PreCellC      = 0.1f;
    static constexpr float DetectorK     = 0.10f;
    static constexpr float Log2E         = 1.44269504f;
    static constexpr float DetectorExpScale = DetectorInvVt * Log2E;
    static constexpr float MaxEnvelope = 4.0f;
    static constexpr float QBiasFrac = 1.0f;
    static constexpr int   MaxChannels = 2;
    static constexpr double GainSmoothingSeconds = 0.02;
    static constexpr double CouplingHz = 8.0;

    // Fitted upstream vs UADx (pole-B, attack shape, release network, iron B).
    // Cross-check against OUR UADx capture before trusting — see design doc.
    static constexpr float poleBDrive[5] = { 1.7507f, 2.5986f, 2.9198f, 3.2227f, 3.3415f };
    static constexpr float poleBBias[5]  = { 2.5505f, 1.3858f, 1.2092f, 1.1407f, 20.7546f };
    static constexpr double EnvSlewSpan  = 0.035;
    static constexpr double AtkLandFactor = 16.0;
    static constexpr double AtkMidScale   = 2.0;
    static constexpr bool  RelNetworkOn   = true;
    static constexpr float RelMidScale    = 1.85f;
    static constexpr float RelCapRatio    = 1.0f;
    static constexpr float RelCoupleTauMs = 160.0f;
    static constexpr float BiasTauSec     = 1.5f;
    static constexpr float BiasChargeFrac = 0.0f;

    static constexpr float ClassABias      = -0.18f;
    static constexpr float ClassADriveBase = 0.14f;
    static constexpr float TxCoreA     = 0.063f;
    static constexpr float TxCoreK     = 0.040f;
    static constexpr float TxCoreC     = 0.17f;
    static constexpr float TxCoreAlpha = 0.0016f;
    static constexpr float TxCoreAsym  = 2.4f;    // v1 only
    static constexpr double TxFluxScale  = 0.0018;
    static constexpr double TxLowCornerHz = 3.0;
    static constexpr double TxLeakageHz   = 32000.0;
    static constexpr float TxKScaleB   = 1.0f;
    static constexpr float TxSrcB      = 0.5f;
    static constexpr float TxFluxScaleB = 0.2f;
    static constexpr float TxAsymB     = 0.3f;
    static constexpr float TxBTrim     = 1.95f;

    struct ChannelState
    {
        float env = 0.0f;
        float envRes = 0.0f;
        float biasShift = 0.0f;
        float envDischargeGate = 1.0f;
        float ctrlVolts = 0.0f;
        float lastCell = 0.0f;
    };

    Parameters params;
    std::array<ChannelState, MaxChannels> state {};
    std::array<eon::Oversampler, 3> oversamplers;   // [0]=1x bypass, 1=2x, 2=4x
    int osFactorLog2 = 2;
    std::vector<float> dryBuffer;
    std::array<std::vector<float>, MaxChannels> upScratch;
    std::array<std::vector<float>, MaxChannels> downScratch;

    double sampleRate = 48000.0;
    double osRate     = 192000.0;
    int    channels   = 2;
    int    preparedBlock = 512;

    float beta = 1.0f;
    LinearSmoother smoothedInput, smoothedOutput;
    bool gainsPrimed = false;
    float attackStep = 1.0f, attackRcCoef = 1.0f, releaseCoef = 1.0f;
    float relCoupleA = 0.0f, relChargeB = 0.0f, biasDrainCoef = 0.0f, biasFracEff = 0.0f;
    float ratioDrive = 0.166f, ratioBiasV = 0.005f;
    float envBias = 0.0f;
    float peakGrDb = 0.0f;

    std::array<HpState, MaxChannels> hpState {};
    float hpG = 0.0f;
    std::array<TxState, MaxChannels> txState {};
    float txDecay = 1.0f, txFluxGain = 1.0f, txLeakCoef = 1.0f;
    float txSrcB = 0.05f;
    bool  txCorrect = false;
    float txA = 0.063f, txK = 0.077f, txC = 0.17f, txAlpha = 0.0016f;
    float invTxA = 1.0f, oneMinusC = 1.0f, oneMinusCk = 1.0f, cAlpha = 0.0f;
    float twoBeta = 0.0f, cellK = 0.0f;
    float txNorm = 1.0f;
    float txCoreAsym = 0.0f;
    float classADrive = 1.0f, classABiasOut = 0.0f, classANorm = 1.0f;
};

} // namespace eon1176
