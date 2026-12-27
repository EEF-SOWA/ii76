//! Checks that catch a bad token edit without anyone looking at the panel.

use ee1176_ui::app::hit_rect;
use ee1176_ui::generated as gen;
use egui::Rect;

fn controls() -> Vec<(&'static str, Rect)> {
    let bank = |keys: &[Rect]| hit_rect(keys.iter().fold(Rect::NOTHING, |all, key| all.union(*key)));
    vec![
        ("input", gen::INPUT.target),
        ("output", gen::OUTPUT.target),
        ("attack", gen::ATTACK.target),
        ("release", gen::RELEASE.target),
        ("mix", gen::MIX.target),
        ("headroom", gen::HEADROOM.target),
        ("tilt", gen::TILT.target),
        ("ratio", bank(&gen::RATIO_KEYS)),
        ("meter", bank(&gen::METER_KEYS)),
        ("revision", bank(&gen::REVISION_KEYS)),
        ("oversampling", bank(&gen::OVERSAMPLING_KEYS)),
        ("color box", bank(&gen::COLOR_BOX_KEYS)),
        ("preset", hit_rect(gen::PRESET)),
        ("scale", hit_rect(gen::SCALE_MENU)),
    ]
}

#[test]
fn controls_are_big_enough_on_the_canvas_and_apart() {
    let controls = controls();
    for (i, (name, r)) in controls.iter().enumerate() {
        assert!(r.width() >= gen::HIT_MIN && r.height() >= gen::HIT_MIN, "{name} is {:?}", r.size());
        assert!(gen::CANVAS.contains_rect(*r), "{name} leaves the canvas");
        for (other, r2) in &controls[i + 1..] {
            assert!(!r.intersect(*r2).is_positive(), "{name} overlaps {other}");
        }
    }
}

/// The plates are copied by fraction, so every picture must be exactly 2x its area.
#[test]
fn baked_pictures_match_the_layout() {
    let dir = concat!(env!("CARGO_MANIFEST_DIR"), "/../Ee1176/resources/img/");
    for (name, area) in [
        ("ee-panel", gen::CANVAS),
        ("ee-keys-on", gen::CANVAS),
        ("ee-keys-hover", gen::CANVAS),
        ("ee-meter-top", gen::METER),
    ] {
        let (w, h) = image::image_dimensions(format!("{dir}{name}@2x.png")).unwrap();
        assert_eq!((w as f32, h as f32), (area.width() * 2.0, area.height() * 2.0), "{name}");
        // some GL contexts stop at 2048
        assert!(w <= 2048 && h <= 2048, "{name}");
    }
}

/// The numerals printed around INPUT and OUTPUT must match the parameter ranges.
#[test]
fn printed_gain_scales_match_the_parameters() {
    use ee1176_ui::params::{spec, ParamId, ParamKind};
    let tokens = include_str!("../../Ee1176/ui/design_tokens.json");
    for (name, id) in [("input", ParamId::Input), ("output", ParamId::Output)] {
        let line = tokens.lines().find(|l| l.contains(&format!("\"{name}\": [\""))).unwrap();
        let labels: Vec<f32> = line.split('"').filter_map(|s| s.parse().ok()).collect();
        let ParamKind::Float { min, max } = spec(id) else { unreachable!() };
        assert_eq!((labels[0], labels[labels.len() - 1]), (min, max), "{name}");
        for pair in labels.windows(2) {
            assert_eq!(pair[1] - pair[0], (max - min) / (labels.len() - 1) as f32, "{name}");
        }
    }
}
