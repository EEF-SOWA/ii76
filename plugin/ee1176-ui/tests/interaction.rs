//! Interaction contract, exercised through egui's real input pipeline.
//!
//! These tests drive the actual editor with synthetic pointer events, so they
//! cover the wiring between hit regions, drag maths and the parameter bridge -
//! the part a screenshot cannot check.

use ee1176_ui::generated as gen;
use ee1176_ui::params::{ParamBridge, ParamId};
use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge, MeterInput, WindowBridge, SIZE};

const DT: f32 = 1.0 / 60.0;

struct Scale(f32);

impl WindowBridge for Scale {
    fn set_scale(&mut self, scale: f32) {
        self.0 = scale;
    }
}

struct Harness {
    ctx: egui::Context,
    faceplate: Faceplate,
    bridge: MemoryBridge,
    scale: Scale,
    /// The last frame asked to be followed at once by another.
    repaint: bool,
    /// Everything the last frame painted.
    shapes: Vec<egui::epaint::ClippedShape>,
    time: f64,
    modifiers: egui::Modifiers,
    emitted_modifiers: egui::Modifiers,
}

impl Harness {
    fn new() -> Self {
        let ctx = egui::Context::default();
        let faceplate = Faceplate::new(&ctx);
        Self {
            ctx,
            faceplate,
            bridge: MemoryBridge::default(),
            scale: Scale(1.0),
            repaint: false,
            shapes: Vec::new(),
            time: 0.0,
            modifiers: egui::Modifiers::default(),
            emitted_modifiers: egui::Modifiers::default(),
        }
    }

    fn frame(&mut self, events: Vec<egui::Event>) {
        // egui learns about modifiers through ModifiersChanged, not RawInput
        let mut events = events;
        if self.emitted_modifiers != self.modifiers {
            events.insert(0, egui::Event::ModifiersChanged(self.modifiers));
            self.emitted_modifiers = self.modifiers;
        }
        let input = egui::RawInput {
            screen_rect: Some(egui::Rect::from_min_size(
                egui::Pos2::ZERO,
                SIZE,
            )),
            time: Some(self.time),
            events,
            ..Default::default()
        };
        let Self {
            ctx,
            faceplate,
            bridge,
            scale,
            ..
        } = self;
        let mut output = ctx.run_ui(input, |ui| {
            let mut editor_ctx = EditorContext {
                params: bridge,
                presets: None,
                window: Some(scale),
                meter: MeterInput::default(),
                dt: DT,
            };
            faceplate.ui(ui, &mut editor_ctx);
        });
        output.textures_delta.clear();
        self.repaint = output.viewport_output[&egui::ViewportId::ROOT].repaint_delay.is_zero();
        self.shapes = output.shapes;
        self.time += DT as f64;
    }

    /// Two frames so egui can settle hover state before the press.
    fn idle(&mut self) {
        self.frame(vec![]);
        self.frame(vec![]);
    }

    fn press(&mut self, pos: egui::Pos2, modifiers: egui::Modifiers) {
        self.modifiers = modifiers;
        self.frame(vec![
            egui::Event::PointerMoved(pos),
            egui::Event::PointerButton {
                pos,
                button: egui::PointerButton::Primary,
                pressed: true,
                modifiers,
            },
        ]);
    }

    fn release(&mut self, pos: egui::Pos2, modifiers: egui::Modifiers) {
        self.modifiers = modifiers;
        self.frame(vec![egui::Event::PointerButton {
            pos,
            button: egui::PointerButton::Primary,
            pressed: false,
            modifiers,
        }]);
    }

    fn click(&mut self, pos: egui::Pos2, modifiers: egui::Modifiers) {
        self.press(pos, modifiers);
        self.frame(vec![]);
        self.release(pos, modifiers);
        self.frame(vec![]);
    }

    fn value(&self, id: ParamId) -> f32 {
        self.bridge.value(id)
    }
}

#[test]
fn dragging_a_knob_upwards_raises_its_value() {
    let mut h = Harness::new();
    h.idle();
    let start = h.value(ParamId::Input);
    let pos = gen::INPUT.c;

    h.press(pos, egui::Modifiers::default());
    // egui needs the pointer to pass its drag threshold before `dragged()` is true
    for step in 1..=4 {
        h.frame(vec![egui::Event::PointerMoved(egui::pos2(
            pos.x,
            pos.y - 5.0 * step as f32,
        ))]);
    }
    h.release(egui::pos2(pos.x, pos.y - 20.0), egui::Modifiers::default());

    let end = h.value(ParamId::Input);
    assert!(
        end > start + 1.0,
        "dragging up 20 px should raise Input from {start} dB, got {end} dB"
    );
    assert!(
        end < start + 20.0,
        "20 px of a 416 px travel must not sweep the whole range: {start} -> {end}"
    );
}

#[test]
fn shift_drag_is_ten_times_finer() {
    let coarse = {
        let mut h = Harness::new();
        h.idle();
        let start = h.value(ParamId::Input);
        let pos = gen::INPUT.c;
        h.press(pos, egui::Modifiers::default());
        for step in 1..=4 {
            h.frame(vec![egui::Event::PointerMoved(egui::pos2(
                pos.x,
                pos.y - 5.0 * step as f32,
            ))]);
        }
        h.value(ParamId::Input) - start
    };

    let fine = {
        let mut h = Harness::new();
        h.idle();
        let start = h.value(ParamId::Input);
        let pos = gen::INPUT.c;
        let shift = egui::Modifiers {
            shift: true,
            ..Default::default()
        };
        h.press(pos, shift);
        h.modifiers = shift;
        for step in 1..=4 {
            h.frame(vec![egui::Event::PointerMoved(egui::pos2(
                pos.x,
                pos.y - 5.0 * step as f32,
            ))]);
        }
        h.value(ParamId::Input) - start
    };

    assert!(coarse > 0.0, "the coarse drag must move the value");
    let ratio = coarse / fine;
    assert!(
        (ratio - 10.0).abs() < 2.0,
        "shift drag should be 10x finer, got {ratio:.2}x (coarse {coarse:.3} dB, fine {fine:.3} dB)"
    );
}

#[test]
fn double_click_restores_the_default() {
    let mut h = Harness::new();
    h.idle();
    let pos = gen::INPUT.c;
    h.bridge.set_value(ParamId::Input, 22.0);
    h.frame(vec![]);

    // two clicks inside the double-click window
    h.press(pos, egui::Modifiers::default());
    h.release(pos, egui::Modifiers::default());
    h.press(pos, egui::Modifiers::default());
    h.release(pos, egui::Modifiers::default());
    h.frame(vec![]);

    let v = h.value(ParamId::Input);
    assert!(
        (v - 0.0).abs() < 0.5,
        "double click should restore the 0 dB default, got {v}"
    );
}

#[test]
fn ratio_keys_select_the_ratio_printed_on_them() {
    let mut h = Harness::new();
    h.idle();
    // printed top to bottom: 20 12 8 4, parameter order: 4 8 12 20
    for (key, value) in [(0, 3.0), (1, 2.0), (2, 1.0), (3, 0.0)] {
        h.click(gen::RATIO_KEYS[key].center(), egui::Modifiers::default());
        assert_eq!(h.value(ParamId::Ratio), value, "key {key}");
    }
    assert_eq!(h.value(ParamId::AllButtonsIn), 0.0);
}

#[test]
fn all_key_and_shift_click_toggle_all_buttons_in() {
    let mut h = Harness::new();
    h.idle();
    let all = gen::RATIO_KEYS[4].center();
    let twenty = gen::RATIO_KEYS[0].center();

    h.click(all, egui::Modifiers::default());
    assert_eq!(h.value(ParamId::AllButtonsIn), 1.0);
    h.click(twenty, egui::Modifiers::SHIFT);
    assert_eq!(h.value(ParamId::AllButtonsIn), 0.0);
    assert_eq!(h.value(ParamId::Ratio), 0.0, "the ratio itself must not change");
}

#[test]
fn every_key_bank_writes_its_parameter() {
    let mut h = Harness::new();
    h.idle();
    for (keys, id) in [
        (&gen::METER_KEYS[..], ParamId::MeterMode),
        (&gen::REVISION_KEYS[..], ParamId::Revision),
        (&gen::OVERSAMPLING_KEYS[..], ParamId::Oversampling),
        (&gen::COLOR_BOX_KEYS[..], ParamId::ColorBox),
    ] {
        for (i, key) in keys.iter().enumerate().rev() {
            h.click(key.center(), egui::Modifiers::default());
            assert_eq!(h.value(id), i as f32, "{}", id.name());
        }
    }
}

#[test]
fn a_click_in_a_gap_lands_on_the_nearest_key() {
    let mut h = Harness::new();
    h.idle();
    let below_twenty = gen::RATIO_KEYS[0].center_bottom() + egui::vec2(0.0, 2.0);
    h.click(below_twenty, egui::Modifiers::default());
    assert_eq!(h.value(ParamId::Ratio), 3.0);
}

#[test]
fn arrow_keys_edit_the_control_under_the_pointer() {
    let arrow = |key| egui::Event::Key {
        key,
        physical_key: None,
        pressed: true,
        repeat: false,
        modifiers: egui::Modifiers::default(),
    };
    let mut h = Harness::new();
    h.frame(vec![egui::Event::PointerMoved(gen::MIX.c)]);
    h.frame(vec![]);
    h.frame(vec![arrow(egui::Key::ArrowDown)]);
    assert!((h.value(ParamId::Mix) - 99.0).abs() < 1.0e-3);

    // up moves up the printed column, from 4 to 8
    h.frame(vec![egui::Event::PointerMoved(gen::RATIO_KEYS[3].center())]);
    h.frame(vec![]);
    h.frame(vec![arrow(egui::Key::ArrowUp)]);
    assert_eq!(h.value(ParamId::Ratio), 1.0);
    assert!((h.value(ParamId::Mix) - 99.0).abs() < 1.0e-3, "only the hovered control moves");
}

fn wheel(unit: egui::MouseWheelUnit, y: f32, modifiers: egui::Modifiers) -> egui::Event {
    egui::Event::MouseWheel {
        unit,
        delta: egui::vec2(0.0, y),
        phase: egui::TouchPhase::Move,
        source: egui::MouseWheelSource::Unknown,
        modifiers,
    }
}

#[test]
fn the_wheel_turns_a_knob_and_shift_makes_it_fine() {
    use egui::MouseWheelUnit::Line;
    let mut h = Harness::new();
    h.frame(vec![egui::Event::PointerMoved(gen::HEADROOM.c)]);
    h.frame(vec![]);
    h.frame(vec![wheel(Line, 1.0, egui::Modifiers::default())]);
    assert!((h.value(ParamId::Headroom) - 0.51).abs() < 1.0e-5);
    h.modifiers = egui::Modifiers::SHIFT;
    h.frame(vec![wheel(Line, 1.0, egui::Modifiers::SHIFT)]);
    h.idle();
    assert!((h.value(ParamId::Headroom) - 0.511).abs() < 1.0e-5);
}

#[test]
fn the_wheel_steps_keys_without_losing_or_leaking_notches() {
    use egui::MouseWheelUnit::{Line, Point};
    let none = egui::Modifiers::default();
    let mut h = Harness::new();
    h.frame(vec![egui::Event::PointerMoved(gen::RATIO_KEYS[1].center())]);
    h.frame(vec![]);
    for expected in [1.0, 2.0, 3.0] {
        h.frame(vec![wheel(Line, 1.0, none)]);
        assert_eq!(h.value(ParamId::Ratio), expected);
    }
    // a partial trackpad scroll does not carry over to the next bank
    h.frame(vec![wheel(Point, -30.0, none)]);
    h.frame(vec![egui::Event::PointerMoved(gen::OVERSAMPLING_KEYS[1].center())]);
    h.frame(vec![]);
    h.frame(vec![wheel(Point, -30.0, none)]);
    assert_eq!(h.value(ParamId::Ratio), 3.0);
    assert_eq!(h.value(ParamId::Oversampling), 1.0);
    h.frame(vec![wheel(Point, -10.0, none)]);
    assert_eq!(h.value(ParamId::Oversampling), 0.0);
}

#[test]
fn a_key_acts_on_the_press() {
    let mut h = Harness::new();
    h.idle();
    h.press(gen::RATIO_KEYS[0].center(), egui::Modifiers::default());
    assert_eq!(h.value(ParamId::Ratio), 3.0);
    // a slow release does not fire it again
    for _ in 0..90 {
        h.frame(vec![]);
    }
    h.release(gen::RATIO_KEYS[0].center(), egui::Modifiers::default());
    assert_eq!(h.value(ParamId::Ratio), 3.0);
}

#[test]
fn the_meter_repaints_until_the_needle_settles() {
    let mut h = Harness::new();
    for _ in 0..30 {
        h.frame(vec![]);
    }
    assert!(!h.repaint, "an idle panel is still");
    h.bridge.set_value(ParamId::MeterMode, 3.0);
    h.frame(vec![]);
    assert!(h.repaint);
    for _ in 0..180 {
        h.frame(vec![]);
    }
    assert!(!h.repaint);
}

fn painted(h: &Harness, text: &str) -> bool {
    h.shapes.iter().any(|s| matches!(&s.shape, egui::Shape::Text(t) if t.galley.text() == text))
}

#[test]
fn the_value_shows_on_hover_only_and_fades() {
    let mut h = Harness::new();
    h.idle();
    assert!(!painted(&h, "410 us"));
    h.frame(vec![egui::Event::PointerMoved(gen::ATTACK.c)]);
    h.idle();
    assert!(painted(&h, "410 us"));
    assert!(!painted(&h, "1.06 s"), "only the hovered knob shows its value");
    h.frame(vec![egui::Event::PointerMoved(egui::pos2(700.0, 280.0))]);
    h.idle();
    assert!(painted(&h, "410 us"), "it lingers");
    for _ in 0..70 {
        h.frame(vec![]);
    }
    assert!(!painted(&h, "410 us"));
}

#[test]
fn the_scale_menu_asks_the_host_to_resize() {
    let mut h = Harness::new();
    h.idle();
    h.click(gen::SCALE_MENU.center(), egui::Modifiers::default());
    h.idle();
    let item = h
        .shapes
        .iter()
        .find_map(|s| match &s.shape {
            egui::Shape::Text(t) if t.galley.text() == "150%" => Some(t.visual_bounding_rect().center()),
            _ => None,
        })
        .expect("the menu lists 150%");
    h.click(item, egui::Modifiers::default());
    assert_eq!(h.scale.0, 1.5);
}
