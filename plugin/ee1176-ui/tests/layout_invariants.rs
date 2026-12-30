//! Layout invariants from section 8 of the refactor plan.
//!
//! These are the checks that would catch a bake or renderer regression without
//! a human looking at the panel.

use ee1176_ui::layout::{Manifest, RectF};
use ee1176_ui::params::ParamId;

fn manifest() -> Manifest {
    Manifest::load()
}

fn overlaps(a: RectF, b: RectF) -> bool {
    a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom()
}

/// Every one of the 13 parameters must have a hit region on the panel.
#[test]
fn all_thirteen_parameters_have_hit_regions() {
    let m = manifest();
    let p = &m.parts;
    let hit: Vec<(&str, RectF)> = vec![
        ("Input", p.input_knob.control),
        ("Output", p.output_knob.control),
        ("Attack", p.attack_knob.control),
        ("Release", p.release_knob.control),
        ("Ratio", p.ratio_slot.rect),
        ("Mix", p.mix_knob.control),
        ("AllButtonsIn", p.ratio_slot.rect),
        ("Oversampling", p.quality_rocker.rect),
        ("Revision", p.revision_rocker.rect),
        ("Headroom", p.headroom_knob.control),
        ("SidechainTilt", p.tilt_knob.control),
        ("ColorBox", p.color_rocker.rect),
        ("MeterMode", p.meter_mode_slot.rect),
    ];
    assert_eq!(hit.len(), ParamId::ALL.len(), "every parameter needs a hit region");
    for (name, rect) in hit {
        assert!(
            rect.width() >= m.interaction.min_hit_size && rect.height() >= m.interaction.min_hit_size,
            "{name} hit region is {}x{}, below the {} pt minimum",
            rect.width(),
            rect.height(),
            m.interaction.min_hit_size
        );
    }
}

/// Distinct controls must not overlap, otherwise clicks land on the wrong one.
#[test]
fn control_hit_regions_do_not_overlap() {
    let m = manifest();
    let p = &m.parts;
    let named: Vec<(&str, RectF)> = vec![
        ("input", p.input_knob.control),
        ("output", p.output_knob.control),
        ("attack", p.attack_knob.control),
        ("release", p.release_knob.control),
        ("ratio", p.ratio_slot.rect),
        ("meter_switch", p.meter_mode_slot.rect),
        ("mix", p.mix_knob.control),
        ("headroom", p.headroom_knob.control),
        ("tilt", p.tilt_knob.control),
        ("color", p.color_rocker.rect),
        ("quality", p.quality_rocker.rect),
        ("revision", p.revision_rocker.rect),
        ("presets", p.preset_button.rect),
    ];
    for i in 0..named.len() {
        for j in (i + 1)..named.len() {
            let (an, ar) = named[i];
            let (bn, br) = named[j];
            assert!(!overlaps(ar, br), "{an} overlaps {bn}");
        }
    }
}

/// Nothing may be drawn outside the canvas.
#[test]
fn every_control_is_inside_the_canvas() {
    let m = manifest();
    let canvas = RectF(0.0, 0.0, m.canvas.width, m.canvas.height);
    let p = &m.parts;
    let rects = [
        ("input", p.input_knob.rect),
        ("output", p.output_knob.rect),
        ("attack", p.attack_knob.rect),
        ("release", p.release_knob.rect),
        ("ratio", p.ratio_slot.rect),
        ("meter", p.meter.housing_rect),
        ("meter_switch", p.meter_mode_slot.rect),
        ("mix", p.mix_knob.rect),
        ("headroom", p.headroom_knob.rect),
        ("tilt", p.tilt_knob.rect),
        ("color", p.color_rocker.rect),
        ("quality", p.quality_rocker.rect),
        ("revision", p.revision_rocker.rect),
        ("presets", p.preset_button.rect),
        ("badge", p.badge.rect),
    ];
    for (name, r) in rects {
        assert!(
            r.left() >= canvas.left() - 0.01
                && r.top() >= canvas.top() - 0.01
                && r.right() <= canvas.right() + 0.01
                && r.bottom() <= canvas.bottom() + 0.01,
            "{name} at {r:?} escapes the {}x{} canvas",
            m.canvas.width,
            m.canvas.height
        );
    }
}

/// The faceplate follows the UADx 1176 aspect, with the CLA-76 extension
/// strip below it.
#[test]
fn canvas_matches_the_reference_aspect() {
    let m = manifest();
    assert_eq!(m.canvas.width, 1400.0);
    assert_eq!(m.canvas.height, 344.0);
    assert_eq!(m.panel.width(), 1320.0);
    assert_eq!(m.panel.height(), 279.0);
    // 1320 / 279 is the UADx 1176 face ratio, measured at 4.73:1
    let aspect = m.panel.width() / m.panel.height();
    assert!((aspect - 4.7312).abs() < 0.01, "panel aspect is {aspect}");
    // the modern strip fills the rest of the height
    assert_eq!(m.modern_strip.top(), m.panel.bottom());
    assert_eq!(m.modern_strip.bottom(), m.canvas.height);
}

/// The meter's printed scale must sit inside the dial.
#[test]
fn meter_geometry_is_consistent() {
    let m = manifest();
    let face = m.meter_face.rect;
    let pivot = m.meter_face.pivot;
    let arc = m.meter_face.arc_radius;
    assert!(arc > 0.0);

    // the arc's outermost ink is the VU numerals
    let outer = arc * (m.meter_face.vu_label_radius / arc);
    assert!(outer < face.height(), "VU label ring escapes the dial");

    // the pivot has to be inside the dial, below centre
    assert!(pivot[0] > face.left() && pivot[0] < face.right());
    assert!(pivot[1] > face.top() && pivot[1] < face.bottom());
    assert!(
        pivot[1] > face.centre().1,
        "the 1176 pivot sits below the middle of the dial"
    );

    // the needle is shorter than the tick tips
    assert!(m.meter_face.needle_radius < m.meter_face.vu_outer_radius);
    // the GR numerals sit inside the tick band
    assert!(m.meter_face.gr_label_radius > m.meter_face.gr_inner_radius);
    // the overload bar lives between the tick tips and the VU numerals
    assert!(m.meter_face.overload_outer_radius < m.meter_face.vu_label_radius);
}

/// The plan caps resident texture memory at 16 MB.
#[test]
fn texture_budget_holds_for_one_plate() {
    let m = manifest();
    let mut plate = 0usize;
    let mut parts = 0usize;
    for (name, info) in &m.textures {
        let bytes = (info.w * info.h * 4.0) as usize;
        if name.starts_with("plate_") {
            plate = plate.max(bytes);
        } else {
            parts += bytes;
        }
    }
    let total = plate + parts;
    assert!(
        total <= 16 * 1024 * 1024,
        "one plate plus parts is {total} bytes, over the 16 MB budget"
    );
}

/// The plan forbids UA / UREI wordmarks and certification badges.
#[test]
fn no_forbidden_marks_are_baked() {
    // scan the baked manifest text, not the parsed struct, so a stray string
    // anywhere in the asset pipeline is caught
    let blob = ee1176_ui::layout::MANIFEST_JSON.to_uppercase();
    for banned in ["UREI", "UNIVERSAL AUDIO", "UAD", "UA LOGO", "DIAMOND UA"] {
        assert!(
            !blob.contains(banned),
            "manifest carries a forbidden mark: {banned}"
        );
    }
    // and the marks we are allowed to print are present
    assert!(blob.contains("EON AUDIO"));
    assert!(blob.contains("1176 FET LIMITING AMPLIFIER"));
}

/// The z-order the plan specifies has to survive the bake.
#[test]
fn z_order_matches_the_plan() {
    let m = manifest();
    let expected = [
        "plate", "skirt", "cap", "pointer", "rocker", "lamp", "meter_housing",
        "meter_face", "needle", "glass", "focus_ring",
    ];
    assert_eq!(m.z_order, expected);
}

/// Ratio rockers and meter levers must line up with their slots.
#[test]
fn switch_positions_match_their_slots() {
    let m = manifest();
    let ratio = &m.parts.ratio_slot;
    // 20 / 12 / 8 / 4 / ALL, the CLA-76 arrangement
    assert_eq!(ratio.rockers.len(), 5);
    assert_eq!(ratio.lamps.len(), 5);
    assert_eq!(ratio.labels, vec!["20", "12", "8", "4", "ALL"]);
    for (rocker, lamp) in ratio.rockers.iter().zip(&ratio.lamps) {
        assert!(rocker.left() >= ratio.rect.left() - 0.01);
        assert!(rocker.right() <= ratio.rect.right() + 0.01);
        assert!(lamp.right() <= rocker.left() + 0.01, "the lamp sits left of its rocker");
    }
    // top to bottom: 20, 12, 8, 4
    for pair in ratio.rockers.windows(2) {
        assert!(pair[0].top() < pair[1].top());
    }

    let meter = &m.parts.meter_mode_slot;
    assert_eq!(meter.levers.len(), 4);
    assert_eq!(meter.labels, vec!["GR", "+8", "+4", "OFF"]);
}
