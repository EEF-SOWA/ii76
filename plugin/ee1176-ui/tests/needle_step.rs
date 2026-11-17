//! The acceptance test for the meter needle, from section 8 of the plan:
//!
//! > 0 -> 20 dB step: 99 % reach in 300 ms +/-10 %, overshoot at most 2 %.
//! > The fall behaves the same.
//!
//! The plan's prose quoted omega = 19.3 rad/s with zeta = 0.70. Those numbers
//! fail this test (169 ms and 4.6 % overshoot), which is why the shipped
//! constants are solved from the test rather than copied from the prose.

use ee1176_ui::layout::Manifest;
use ee1176_ui::meter::{needle_fraction, MeterInput, MeterMode, NeedleSpring};

const DT: f32 = 1.0 / 240.0;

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
    let m = Manifest::load();
    let spec = &m.meter_needle;
    let mut spring = NeedleSpring::new(spec.omega_rad_s, spec.zeta);

    let trace = settle(&mut spring, 1.0, 1.2);
    let t99 = time_to_99(&trace);
    let expected = spec.rise_99_ms / 1000.0;
    assert!(
        (t99 - expected).abs() <= expected * 0.10,
        "99% reached at {t99:.4}s, expected {expected:.4}s +/-10%"
    );
    let os = overshoot(&trace);
    assert!(
        os <= spec.max_overshoot + 1e-4,
        "overshoot {:.4} exceeds {:.4}",
        os,
        spec.max_overshoot
    );
}

#[test]
fn needle_fall_matches_the_rise() {
    let m = Manifest::load();
    let spec = &m.meter_needle;
    let mut spring = NeedleSpring::new(spec.omega_rad_s, spec.zeta);
    spring.snap(1.0);

    // fall 1 -> 0; the plan asks for the same 99 % behaviour
    let trace: Vec<f32> = settle(&mut spring, 0.0, 1.2);
    let t99 = trace
        .iter()
        .position(|v| *v <= 0.01)
        .map(|i| (i + 1) as f32 * DT)
        .unwrap_or(f32::INFINITY);
    let expected = spec.fall_99_ms / 1000.0;
    assert!(
        (t99 - expected).abs() <= expected * 0.10,
        "99% of the fall at {t99:.4}s, expected {expected:.4}s +/-10%"
    );
    let undershoot = trace.iter().cloned().fold(f32::MAX, f32::min);
    assert!(undershoot >= -spec.max_overshoot - 1e-4, "undershoot {undershoot:.4}");
}

/// The exact step must not depend on the frame rate, otherwise the needle
/// behaves differently on a 60 Hz and a 120 Hz display.
#[test]
fn needle_motion_is_frame_rate_independent() {
    let m = Manifest::load();
    let spec = &m.meter_needle;

    let mut slow = NeedleSpring::new(spec.omega_rad_s, spec.zeta);
    let mut fast = NeedleSpring::new(spec.omega_rad_s, spec.zeta);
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
fn gr_mode_puts_zero_reduction_on_the_right() {
    let m = Manifest::load();
    let scale = &m.meter_scale;
    let plus8 = scale.output_reference_db["plus8"];
    let plus4 = scale.output_reference_db["plus4"];

    let idle = MeterInput { gr_db: 0.0, output_db: -90.0 };
    let f = needle_fraction(MeterMode::Gr, idle, scale.gr_max_db, plus8, plus4, scale.vu_span_db)
        .unwrap();
    assert!((f - 1.0).abs() < 1e-6, "0 dB GR must sit at the right of the arc");

    let full = MeterInput { gr_db: scale.gr_max_db, output_db: -90.0 };
    let f = needle_fraction(MeterMode::Gr, full, scale.gr_max_db, plus8, plus4, scale.vu_span_db)
        .unwrap();
    assert!(f.abs() < 1e-6, "max GR must sit at the left of the arc");

    // halfway
    let mid = MeterInput { gr_db: scale.gr_max_db * 0.5, output_db: -90.0 };
    let f = needle_fraction(MeterMode::Gr, mid, scale.gr_max_db, plus8, plus4, scale.vu_span_db)
        .unwrap();
    assert!((f - 0.5).abs() < 1e-6);
}

#[test]
fn off_mode_hides_the_needle() {
    let m = Manifest::load();
    let scale = &m.meter_scale;
    let f = needle_fraction(
        MeterMode::Off,
        MeterInput::default(),
        scale.gr_max_db,
        -14.0,
        -18.0,
        scale.vu_span_db,
    );
    assert!(f.is_none());
}

#[test]
fn output_modes_read_the_vu_span() {
    let m = Manifest::load();
    let scale = &m.meter_scale;
    let plus8 = scale.output_reference_db["plus8"];
    let plus4 = scale.output_reference_db["plus4"];

    // +8 mode is referenced 4 dB above +4 mode, so the same output level sits
    // higher on the scale in +4 mode
    let meter = MeterInput { gr_db: 0.0, output_db: -14.0 };
    let a = needle_fraction(MeterMode::Plus8, meter, 20.0, plus8, plus4, scale.vu_span_db).unwrap();
    let b = needle_fraction(MeterMode::Plus4, meter, 20.0, plus8, plus4, scale.vu_span_db).unwrap();
    assert!(b > a, "+4 should read higher than +8 for the same level");
}
