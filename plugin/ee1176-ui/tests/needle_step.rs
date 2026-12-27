//! The acceptance test for the meter needle, from section 8 of the plan:
//!
//! > 0 -> 20 dB step: 99 % reach in 300 ms +/-10 %, overshoot at most 2 %.
//! > The fall behaves the same.
//!
//! The plan's prose quoted omega = 19.3 rad/s with zeta = 0.70. Those numbers
//! fail this test (169 ms and 4.6 % overshoot), which is why the shipped
//! constants are solved from the test rather than copied from the prose.

use ee1176_ui::generated::{NEEDLE_OMEGA, NEEDLE_ZETA};
use ee1176_ui::meter::{needle_fraction, MeterInput, MeterMode, NeedleSpring, PeakHold};

const DT: f32 = 1.0 / 240.0;
const MAX_OVERSHOOT: f32 = 0.02;

fn settle(spring: &mut NeedleSpring, target: f32, seconds: f32) -> Vec<f32> {
    let steps = (seconds / DT).round() as usize;
    let mut trace = Vec::with_capacity(steps);
    for _ in 0..steps {
        spring.step(target, DT);
        trace.push(spring.position);
    }
    trace
}

/// Time at which the trace first reaches 99 % of a 0 -> 1 step.
fn time_to_99(trace: &[f32]) -> f32 {
    for (i, v) in trace.iter().enumerate() {
        if *v >= 0.99 {
            return (i + 1) as f32 * DT;
        }
    }
    f32::INFINITY
}

fn overshoot(trace: &[f32]) -> f32 {
    trace.iter().cloned().fold(f32::MIN, f32::max) - 1.0
}

#[test]
fn needle_reaches_99_percent_in_300ms_with_small_overshoot() {
    let mut spring = NeedleSpring::new(NEEDLE_OMEGA, NEEDLE_ZETA);

    let trace = settle(&mut spring, 1.0, 1.2);
    let t99 = time_to_99(&trace);
    let expected = 0.3;
    assert!(
        (t99 - expected).abs() <= expected * 0.10,
        "99% reached at {t99:.4}s, expected {expected:.4}s +/-10%"
    );
    let os = overshoot(&trace);
    assert!(
        os <= MAX_OVERSHOOT + 1e-4,
        "overshoot {:.4} exceeds {:.4}",
        os,
        MAX_OVERSHOOT
    );
}

#[test]
fn needle_fall_matches_the_rise() {
    let mut spring = NeedleSpring::new(NEEDLE_OMEGA, NEEDLE_ZETA);
    spring.snap(1.0);

    // fall 1 -> 0; the plan asks for the same 99 % behaviour
    let trace: Vec<f32> = settle(&mut spring, 0.0, 1.2);
    let t99 = trace
        .iter()
        .position(|v| *v <= 0.01)
        .map(|i| (i + 1) as f32 * DT)
        .unwrap_or(f32::INFINITY);
    let expected = 0.3;
    assert!(
        (t99 - expected).abs() <= expected * 0.10,
        "99% of the fall at {t99:.4}s, expected {expected:.4}s +/-10%"
    );
    let undershoot = trace.iter().cloned().fold(f32::MAX, f32::min);
    assert!(undershoot >= -MAX_OVERSHOOT - 1e-4, "undershoot {undershoot:.4}");
}

/// The exact step must not depend on the frame rate, otherwise the needle
/// behaves differently on a 60 Hz and a 120 Hz display.
#[test]
fn needle_motion_is_frame_rate_independent() {

    let mut slow = NeedleSpring::new(NEEDLE_OMEGA, NEEDLE_ZETA);
    let mut fast = NeedleSpring::new(NEEDLE_OMEGA, NEEDLE_ZETA);
    // 200 ms at 30 fps vs 200 ms at 120 fps
    for _ in 0..6 {
        slow.step(1.0, 1.0 / 30.0);
    }
    for _ in 0..24 {
        fast.step(1.0, 1.0 / 120.0);
    }
    assert!(
        (slow.position - fast.position).abs() < 2.0e-4,
        "30 fps gave {:.6}, 120 fps gave {:.6}",
        slow.position,
        fast.position
    );
}

#[test]
fn the_needle_meets_the_printed_scale() {
    let at = |mode, gr_db, output_db| needle_fraction(mode, MeterInput { gr_db, output_db });
    // labels 20 10 7 5 3 0 1 2 3, evenly spaced; no reduction rests at 0
    assert_eq!(at(MeterMode::Gr, 0.0, 0.0), 0.625);
    assert_eq!(at(MeterMode::Gr, 10.0, 0.0), 0.125);
    assert_eq!(at(MeterMode::Gr, 40.0, 0.0), 0.0);
    // 0 VU is -14 dBFS at +8 and -18 dBFS at +4
    assert_eq!(at(MeterMode::Plus8, 0.0, -14.0), 0.625);
    assert_eq!(at(MeterMode::Plus4, 0.0, -18.0), 0.625);
    assert_eq!(at(MeterMode::Plus4, 0.0, 0.0), 1.0);
    assert_eq!(at(MeterMode::Off, 0.0, 0.0), 0.0);
}

#[test]
fn the_peak_marker_holds_then_falls() {
    let mut peak = PeakHold::new(0.0);
    peak.step(10.0, DT);
    for _ in 0..240 {
        peak.step(0.0, DT);
    }
    assert_eq!(peak.value, 10.0, "held for 1.5 s");
    for _ in 0..360 {
        peak.step(0.0, DT);
    }
    assert!((2.0..5.0).contains(&peak.value), "one time constant later: {}", peak.value);
}
