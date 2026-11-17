//! Interaction contract, exercised through egui's real input pipeline.
//!
//! These tests drive the actual editor with synthetic pointer events, so they
//! cover the wiring between hit regions, drag maths and the parameter bridge -
//! the part a screenshot cannot check.

use ee1176_ui::layout::Manifest;
use ee1176_ui::params::{ParamBridge, ParamId};
use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge, MeterInput};

const W: f32 = 1400.0;
const H: f32 = 324.0;
const DT: f32 = 1.0 / 60.0;

struct Harness {
    ctx: egui::Context,
    faceplate: Faceplate,
    bridge: MemoryBridge,
    manifest: Manifest,
    time: f64,
    modifiers: egui::Modifiers,
    emitted_modifiers: egui::Modifiers,
}

impl Harness {
    fn new() -> Self {
        let ctx = egui::Context::default();
        let faceplate = Faceplate::new(&ctx);
        let manifest = Manifest::load();
        Self {
            ctx,
            faceplate,
            bridge: MemoryBridge::default(),
            manifest,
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
                egui::vec2(W, H),
            )),
            time: Some(self.time),
            events,
            ..Default::default()
        };
        let Self {
            ctx,
            faceplate,
            bridge,
            ..
        } = self;
        let mut output = ctx.run_ui(input, |ui| {
            let mut editor_ctx = EditorContext {
                params: bridge,
                presets: None,
                meter: MeterInput::default(),
                dt: DT,
            };
            faceplate.ui(ui, &mut editor_ctx);
        });
        output.textures_delta.clear();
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

fn centre(r: ee1176_ui::layout::RectF) -> egui::Pos2 {
    let (x, y) = r.centre();
    egui::pos2(x, y)
}

#[test]
fn dragging_a_knob_upwards_raises_its_value() {
    let mut h = Harness::new();
    h.idle();
    let start = h.value(ParamId::Input);
    let pos = centre(h.manifest.parts.input_knob.control);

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
        "20 px of a 200 px travel must not sweep the whole range: {start} -> {end}"
    );
}

#[test]
fn shift_drag_is_ten_times_finer() {
    let coarse = {
        let mut h = Harness::new();
        h.idle();
        let start = h.value(ParamId::Input);
        let pos = centre(h.manifest.parts.input_knob.control);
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
        let pos = centre(h.manifest.parts.input_knob.control);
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
    let pos = centre(h.manifest.parts.input_knob.control);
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
fn clicking_a_ratio_rocker_selects_that_ratio() {
    let mut h = Harness::new();
    h.idle();
    // third rocker from the top is 8:1 (index 2)
    let pos = centre(h.manifest.parts.ratio_slot.rockers[2]);
    h.click(pos, egui::Modifiers::default());

    assert_eq!(h.value(ParamId::Ratio), 2.0, "8:1 should be selected");
    assert_eq!(h.value(ParamId::AllButtonsIn), 0.0);
}

#[test]
fn shift_click_on_a_rocker_toggles_all_buttons_in() {
    let mut h = Harness::new();
    h.idle();
    let pos = centre(h.manifest.parts.ratio_slot.rockers[0]);
    let shift = egui::Modifiers {
        shift: true,
        ..Default::default()
    };

    h.click(pos, shift);
    assert_eq!(
        h.value(ParamId::AllButtonsIn),
        1.0,
        "shift click must engage All Buttons In"
    );
    // the ratio itself must not change
    assert_eq!(h.value(ParamId::Ratio), 0.0);

    h.click(pos, shift);
    assert_eq!(
        h.value(ParamId::AllButtonsIn),
        0.0,
        "a second shift click must disengage it"
    );
}

#[test]
fn clicking_a_meter_mode_lever_changes_the_mode() {
    let mut h = Harness::new();
    h.idle();
    let pos = centre(h.manifest.parts.meter_mode_slot.levers[2]);
    h.click(pos, egui::Modifiers::default());
    assert_eq!(h.value(ParamId::MeterMode), 2.0, "+4 should be selected");
}

#[test]
fn clicking_the_revision_rocker_switches_plate() {
    let mut h = Harness::new();
    h.idle();
    let pos = centre(h.manifest.parts.revision_rocker.rect);
    h.click(pos, egui::Modifiers::default());
    assert_eq!(h.value(ParamId::Revision), 1.0, "Rev A should be selected");

    // and the Rev A plate must actually render without panicking
    h.idle();
    h.click(pos, egui::Modifiers::default());
    assert_eq!(h.value(ParamId::Revision), 0.0);
}

#[test]
fn every_control_survives_a_click_without_panicking() {
    let mut h = Harness::new();
    h.idle();
    let m = h.manifest.clone();
    let targets = [
        centre(m.parts.input_knob.control),
        centre(m.parts.output_knob.control),
        centre(m.parts.attack_knob.control),
        centre(m.parts.release_knob.control),
        centre(m.parts.mix_knob.control),
        centre(m.parts.headroom_knob.control),
        centre(m.parts.tilt_knob.control),
        centre(m.parts.color_rocker.rect),
        centre(m.parts.quality_rocker.rect),
        centre(m.parts.revision_rocker.rect),
        centre(m.parts.meter_mode_slot.levers[1]),
        centre(m.parts.ratio_slot.rockers[1]),
    ];
    for pos in targets {
        h.click(pos, egui::Modifiers::default());
    }
    h.idle();
}
