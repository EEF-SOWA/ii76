//! The EE-1176 faceplate.
//!
//! The baked panel already shows every part at rest, so only what changes is
//! drawn here: knob pointers and value bubbles, lit and hovered keys, and the
//! meter needle. Behaviour follows `plugin/Ee1176/ui/HardwareParts.h`.

use crate::assets::{self, Textures};
use crate::generated::{self as gen, Knob};
use crate::meter::{self, MeterInput, MeterMode, NeedleSpring, PeakHold, SILENCE_DB};
use crate::params::{self, ParamBridge, ParamId};
use egui::{pos2, vec2, Align2, Color32, CornerRadius, Id, Key, Painter, Pos2, Rect, Sense, Shape, Stroke, StrokeKind, Ui, Vec2};

/// The factory presets, matching the plugin's preset list.
pub const PRESETS: [&str; 8] = [
    "Init",
    "Vocal Smooth",
    "Vocal British Mode",
    "Drum Bus Punch",
    "Bass Tighten",
    "Master Bus Glue",
    "Parallel NY Drums",
    "Fast Limiter",
];

/// Window scales offered by the scale menu.
pub const SCALES: [(f32, &str); 4] = [(0.75, "75%"), (1.0, "100%"), (1.25, "125%"), (1.5, "150%")];

/// Pointer travel for the full range; ten times as far with Shift.
const DRAG_RANGE: f32 = 416.0;
/// Trackpads scroll in points; this many make one wheel notch.
const WHEEL_NOTCH: f32 = 40.0;
const FADE_SEC: f64 = 0.2;

/// Optional host hook for loading a factory preset.
pub trait PresetBridge {
    fn load_preset(&mut self, index: usize);
}

/// Optional host hook for the scale menu: resize the window and set the zoom.
pub trait WindowBridge {
    fn set_scale(&mut self, scale: f32);
}

/// Everything the editor needs from the host for one frame.
pub struct EditorContext<'a> {
    pub params: &'a mut dyn ParamBridge,
    pub presets: Option<&'a mut dyn PresetBridge>,
    pub window: Option<&'a mut dyn WindowBridge>,
    pub meter: MeterInput,
    /// Seconds since the previous frame.
    pub dt: f32,
}

/// The contract a host implements to display the faceplate.
pub trait EditorApp {
    fn ui(&mut self, ui: &mut Ui, ctx: &mut EditorContext);
}

/// The concrete EE-1176 faceplate.
pub struct Faceplate {
    /// Index into [`PRESETS`] shown in the toolbar.
    pub preset: Option<usize>,
    /// Index into [`SCALES`] shown in the toolbar.
    pub scale: usize,
    textures: Textures,
    /// When each knob was last hovered or dragged, on the egui clock.
    touched: [f64; 13],
    /// Notches scrolled so far towards the next key, and the bank they belong to.
    wheel: (&'static str, f32),
    needle: Option<NeedleSpring>,
    peak_gr: PeakHold,
    peak_out: PeakHold,
}

impl Faceplate {
    pub fn new(ctx: &egui::Context) -> Self {
        assets::install_fonts(ctx);
        Self {
            preset: Some(0),
            scale: 1,
            textures: Textures::load(ctx),
            touched: [f64::NEG_INFINITY; 13],
            wheel: ("", 0.0),
            needle: None,
            peak_gr: PeakHold::new(0.0),
            peak_out: PeakHold::new(SILENCE_DB),
        }
    }

    fn knob(&mut self, ui: &Ui, ctx: &mut EditorContext, o: Vec2, id: ParamId, knob: &Knob, style: KnobStyle) {
        let response = ui
            .interact(knob.target.translate(o), Id::unique(("ee1176", id.name())), Sense::click_and_drag())
            .on_hover_text("Drag, scroll or use the arrow keys. Shift: fine. Double-click: default.")
            .on_hover_cursor(egui::CursorIcon::ResizeVertical);
        let old = params::normalise(id, ctx.params.value(id));
        let mut norm = old;
        let shift = ui.input(|i| i.modifiers.shift);
        if response.dragged() {
            norm -= response.drag_delta().y / DRAG_RANGE * if shift { 0.1 } else { 1.0 };
        }
        if response.hovered() {
            let steps = wheel_notches(ui).iter().sum::<f32>() + arrow_steps(ui, true) as f32;
            norm += steps * if shift { 0.001 } else { 0.01 };
        }
        if response.double_clicked() {
            norm = params::normalise(id, params::default_value(id));
        }
        norm = norm.clamp(0.0, 1.0);
        if norm != old {
            ctx.params.set_value(id, params::denormalise(id, norm));
        }

        let painter = ui.painter();
        let c = knob.c + o;
        let angle = params::angle_from_norm(norm);
        if style.travel_arc {
            let r = knob.dia * 0.5 + gen::KNOB_ARC_GAP;
            let steps = ((angle - gen::KNOB_MIN_ANGLE) / 3.0).ceil().max(1.0);
            let points = (0..=steps as usize)
                .map(|i| polar(c, r, gen::KNOB_MIN_ANGLE + (angle - gen::KNOB_MIN_ANGLE) * i as f32 / steps))
                .collect();
            painter.add(Shape::line(points, Stroke::new(2.0, fade(gen::ACCENT, 220.0 / 255.0))));
        }

        let cap = knob.dia * 0.5 * gen::KNOB_CAP_RATIO;
        let width = 2.0 * (knob.dia * 0.5 * gen::POINTER_HALF_W).max(1.1);
        let (a, b) = (polar(c, cap * gen::POINTER_IN, angle), polar(c, cap * gen::POINTER_OUT, angle));
        // Lit lower edge first, then the dark groove: reads as engraved under the panel light.
        round_line(painter, a + vec2(0.7, 0.8), b + vec2(0.7, 0.8), width, fade(Color32::WHITE, 0.55));
        round_line(painter, a, b, width, Color32::from_rgb(13, 13, 15));

        let now = ui.input(|i| i.time);
        if response.hovered() || response.dragged() {
            self.touched[id.index()] = now;
        }
        let left = self.touched[id.index()] + gen::READOUT_HOLD_SEC as f64 + FADE_SEC - now;
        if left > 0.0 {
            let alpha = (left / FADE_SEC).min(1.0) as f32;
            let value = ctx.params.value(id);
            let color = if id == ParamId::Mix && value < 0.5 { gen::TEXT_DIM } else { gen::ACCENT };
            let text = painter.layout_no_wrap(
                params::format_value(id, value),
                assets::readout(gen::TYPE_BODY),
                fade(color, alpha),
            );
            let mut pill = knob.readout.translate(o);
            if !style.wide_readout {
                pill = Rect::from_center_size(pill.center(), vec2(pill.width().min(text.size().x + 20.0), pill.height()));
            }
            painter.rect(
                pill,
                CornerRadius::same((pill.height() * 0.5) as u8),
                fade(Color32::from_rgb(11, 12, 14), alpha),
                Stroke::new(1.0, fade(gen::ACCENT, 0.45 * alpha)),
                StrokeKind::Inside,
            );
            painter.galley(pill.center() - text.size() * 0.5, text, color);
            ui.ctx().request_repaint();
        }
    }

    /// A column or row of keys. The first `choices` keys select a value; any further
    /// key is an extra. Returns the key that was picked. A click lands on the nearest
    /// key, so the gaps belong to a key.
    fn keys(&mut self, ui: &Ui, o: Vec2, bank: &KeyBank, selected: usize, all_lit: bool) -> Option<usize> {
        let all = bank.keys.iter().fold(Rect::NOTHING, |all, key| all.union(*key));
        let response = ui
            .interact(hit_rect(all).translate(o), Id::unique(("ee1176", bank.name)), Sense::click())
            .on_hover_text(bank.tooltip)
            .on_hover_cursor(egui::CursorIcon::PointingHand);
        let nearest = |p: Pos2| {
            let distance = |key: &Rect| key.translate(o).distance_sq_to_pos(p);
            (0..bank.keys.len()).min_by(|a, b| distance(&bank.keys[*a]).total_cmp(&distance(&bank.keys[*b])))
        };
        let hovered = response.hover_pos().and_then(nearest);

        for (i, key) in bank.keys.iter().enumerate() {
            let region = padded(*key, bank.pad);
            if all_lit || i == selected {
                blit(ui.painter(), &self.textures.keys_on, region, o);
            } else if hovered == Some(i) {
                blit(ui.painter(), &self.textures.keys_hover, region, o);
            }
        }

        // Keys act on the press, like the plugin's.
        if response.is_pointer_button_down_on() && ui.input(|i| i.pointer.primary_pressed()) {
            return response.interact_pointer_pos().and_then(nearest);
        }
        if !response.hovered() {
            if self.wheel.0 == bank.name {
                self.wheel.1 = 0.0;
            }
            return None;
        }
        let horizontal = bank.keys[1].left() > bank.keys[0].left();
        let mut step = arrow_steps(ui, horizontal);
        if self.wheel.0 != bank.name {
            self.wheel = (bank.name, 0.0);
        }
        for notches in wheel_notches(ui) {
            self.wheel.1 += notches;
            // just under 1 so rounding cannot swallow a notch
            if self.wheel.1.abs() >= 0.999 {
                step += if (self.wheel.1 > 0.0) == horizontal { 1 } else { -1 };
                self.wheel.1 = 0.0;
            }
        }
        let next = (selected as i32 + step).clamp(0, bank.choices as i32 - 1) as usize;
        (next != selected).then_some(next)
    }

    /// A key bank bound to one parameter whose values are in printed order.
    fn param_keys(&mut self, ui: &Ui, ctx: &mut EditorContext, o: Vec2, id: ParamId, bank: &KeyBank) {
        let selected = ctx.params.value(id).round().clamp(0.0, bank.choices as f32 - 1.0) as usize;
        if let Some(key) = self.keys(ui, o, bank, selected, false) {
            ctx.params.set_value(id, key as f32);
        }
    }

    /// RATIO prints 20 / 12 / 8 / 4 but the parameter counts up from 4:1, so the
    /// column is reversed. ALL, or a Shift-click, toggles All Buttons In.
    fn ratio(&mut self, ui: &Ui, ctx: &mut EditorContext, o: Vec2) {
        const ALL_KEY: usize = 4;
        let all_in = ctx.params.value(ParamId::AllButtonsIn) >= 0.5;
        let selected = 3 - ctx.params.value(ParamId::Ratio).round().clamp(0.0, 3.0) as usize;
        let bank = KeyBank {
            name: "ratio",
            keys: &gen::RATIO_KEYS,
            pad: gen::KEY_PAD,
            choices: 4,
            tooltip: "Ratio. ALL or Shift-click: all buttons in.",
        };
        let Some(key) = self.keys(ui, o, &bank, selected, all_in) else {
            return;
        };
        let shift_click = ui.input(|i| i.modifiers.shift && i.pointer.primary_pressed());
        if key == ALL_KEY || shift_click {
            ctx.params.set_value(ParamId::AllButtonsIn, if all_in { 0.0 } else { 1.0 });
        } else {
            ctx.params.set_value(ParamId::Ratio, (3 - key) as f32);
        }
    }

    fn meter(&mut self, ui: &Ui, ctx: &EditorContext, o: Vec2) {
        let mode = MeterMode::from_index(ctx.params.value(ParamId::MeterMode) as u32);
        let input = MeterInput { gr_db: ctx.meter.gr_db.abs(), ..ctx.meter };
        let target = meter::needle_fraction(mode, input);
        // Capped so a window that was hidden for a while does not fling the needle.
        let dt = ctx.dt.clamp(0.0, 0.25);
        let needle = self.needle.get_or_insert_with(|| {
            let mut spring = NeedleSpring::new(gen::NEEDLE_OMEGA, gen::NEEDLE_ZETA);
            spring.snap(target);
            spring
        });
        needle.step(target, dt);
        let position = needle.position;
        let velocity = needle.velocity;
        self.peak_gr.step(input.gr_db, dt);
        self.peak_out.step(input.output_db, dt);
        // Keep drawing until the movement settles, even if the host only repaints on demand.
        if (position - target).abs() > 5.0e-4
            || velocity.abs() > 5.0e-4
            || self.peak_gr.value - input.gr_db > 0.05
            || self.peak_out.value - input.output_db > 0.05
        {
            ui.ctx().request_repaint();
        }

        let face = gen::METER_FACE.translate(o);
        let pivot = gen::METER_PIVOT + o;
        let painter = ui.painter().with_clip_rect(face.intersect(ui.clip_rect()));
        let angle = |fraction: f32| gen::METER_SWEEP_DEG * (2.0 * fraction - 1.0);
        let left = pos2(face.left() + 12.0, face.bottom() - 12.0);
        let right = pos2(face.right() - 12.0, face.bottom() - 12.0);
        let label = |at, align, text: &str| painter.text(at, align, text, assets::bold(gen::TYPE_LABEL), gen::METER_INK);

        if mode == MeterMode::Off {
            label(left, Align2::LEFT_CENTER, "OFF");
        } else {
            let gr = mode == MeterMode::Gr;
            let value = match (gr, input) {
                (true, m) if m.gr_db < 0.05 => "0.0 dB".to_string(),
                (true, m) => format!("-{:.1} dB", m.gr_db),
                (false, m) if m.output_db <= SILENCE_DB => "-inf dB".to_string(),
                (false, m) => format!("{:.1} dB", m.output_db),
            };
            label(left, Align2::LEFT_CENTER, if gr { "GR" } else { "VU" });
            label(right, Align2::RIGHT_CENTER, &value);

            let over = |db: f32| db - meter::reference_db(mode);
            let (visible, peak) = if gr {
                (self.peak_gr.value > 0.2, meter::scale_fraction(-self.peak_gr.value))
            } else {
                (self.peak_out.value > -60.0, meter::scale_fraction(over(self.peak_out.value)))
            };
            // Under the needle the marker is only a smudge.
            if visible && (peak - position).abs() > 0.03 {
                painter.circle_filled(polar(pivot, gen::METER_ARC_R - 6.0, angle(peak)), 2.2, fade(gen::DANGER, 0.86));
            }
            if !gr && over(input.output_db) > 0.0 {
                painter.circle_filled(face.right_top() + vec2(-12.0, 12.0), 3.2, gen::DANGER);
            }
        }

        // The pivot sits below the window, so the needle is clipped to the dial.
        let tip = polar(pivot, gen::METER_NEEDLE_LEN, angle(position.clamp(-0.04, 1.04)));
        let shadow = vec2(3.0, 4.0);
        painter.line_segment([pivot + shadow, tip + shadow], Stroke::new(2.4, Color32::from_black_alpha(70)));
        painter.line_segment([pivot, tip], Stroke::new(1.5, Color32::from_rgb(26, 18, 13)));
        if mode == MeterMode::Off {
            painter.rect_filled(face, 3, Color32::from_rgba_unmultiplied(16, 14, 12, 125));
        }
        ui.painter().image(
            self.textures.meter_top.id(),
            gen::METER.translate(o),
            Rect::from_min_max(pos2(0.0, 0.0), pos2(1.0, 1.0)),
            Color32::WHITE,
        );
    }

    /// Toolbar drop-down. Returns the item that was picked.
    fn dropdown(&self, ui: &Ui, o: Vec2, menu: &Menu, current: Option<usize>, items: &[&str]) -> Option<usize> {
        let Menu { name, key, tooltip } = *menu;
        let response = ui
            .interact(hit_rect(key).translate(o), Id::unique(("ee1176", name)), Sense::click())
            .on_hover_text(tooltip)
            .on_hover_cursor(egui::CursorIcon::PointingHand);
        if response.hovered() {
            blit(ui.painter(), &self.textures.keys_hover, padded(key, gen::KEY_PAD), o);
        }
        let label = current.and_then(|i| items.get(i)).copied().unwrap_or(name);
        ui.painter().text(
            key.left_center() + o + vec2(10.0, 0.0),
            Align2::LEFT_CENTER,
            label,
            assets::bold(gen::TYPE_LABEL),
            gen::TEXT,
        );
        let mut picked = None;
        egui::Popup::from_toggle_button_response(&response).show(|ui| {
            ui.set_min_width(key.width());
            for (i, item) in items.iter().enumerate() {
                if ui.selectable_label(current == Some(i), *item).clicked() {
                    picked = Some(i);
                    ui.close();
                }
            }
        });
        picked
    }

    fn toolbar_menus(&mut self, ui: &Ui, ctx: &mut EditorContext, o: Vec2) {
        if let Some(i) = self.dropdown(ui, o, &PRESET_MENU, self.preset, &PRESETS) {
            self.preset = Some(i);
            if let Some(presets) = ctx.presets.as_deref_mut() {
                presets.load_preset(i);
            }
        }
        let labels = SCALES.map(|(_, label)| label);
        if let Some(i) = self.dropdown(ui, o, &SCALE_MENU, Some(self.scale), &labels) {
            self.scale = i;
            if let Some(window) = ctx.window.as_deref_mut() {
                window.set_scale(SCALES[i].0);
            }
        }
    }
}

impl EditorApp for Faceplate {
    fn ui(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let (rect, _) = ui.allocate_exact_size(crate::SIZE, Sense::hover());
        let o = rect.min.to_vec2();
        blit(ui.painter(), &self.textures.panel, gen::CANVAS, o);

        let rev_a = ctx.params.value(ParamId::Revision) >= 0.5;
        let badge = gen::REV_BADGE + o;
        ui.painter().circle_filled(badge - vec2(17.0, 0.0), 3.0, if rev_a { gen::REV_A } else { gen::ACCENT });
        ui.painter().text(
            badge - vec2(10.0, 0.0),
            Align2::LEFT_CENTER,
            if rev_a { "REV A" } else { "REV E" },
            assets::bold(gen::TYPE_LABEL),
            gen::TEXT,
        );

        let hero = KnobStyle { travel_arc: true, wide_readout: false };
        let small = KnobStyle { travel_arc: false, wide_readout: true };
        for (id, knob, style) in [
            (ParamId::Input, &gen::INPUT, hero),
            (ParamId::Output, &gen::OUTPUT, hero),
            (ParamId::Attack, &gen::ATTACK, small),
            (ParamId::Release, &gen::RELEASE, small),
            (ParamId::Mix, &gen::MIX, small),
            (ParamId::Headroom, &gen::HEADROOM, small),
            (ParamId::SidechainTilt, &gen::TILT, small),
        ] {
            self.knob(ui, ctx, o, id, knob, style);
        }

        self.ratio(ui, ctx, o);
        for (id, bank) in [
            (ParamId::MeterMode, KeyBank {
                name: "meter",
                keys: &gen::METER_KEYS,
                pad: gen::KEY_PAD,
                choices: 4,
                tooltip: "Meter: gain reduction, output level at +8 or +4, or off.",
            }),
            (ParamId::Revision, KeyBank {
                name: "revision",
                keys: &gen::REVISION_KEYS,
                pad: gen::SEG_PAD,
                choices: 2,
                tooltip: "Circuit revision.",
            }),
            (ParamId::Oversampling, KeyBank {
                name: "oversampling",
                keys: &gen::OVERSAMPLING_KEYS,
                pad: gen::SEG_PAD,
                choices: 3,
                tooltip: "Saturation oversampling. Higher: less aliasing, more CPU and latency.",
            }),
            (ParamId::ColorBox, KeyBank {
                name: "color box",
                keys: &gen::COLOR_BOX_KEYS,
                pad: gen::SEG_PAD,
                choices: 2,
                tooltip: "Color box.",
            }),
        ] {
            self.param_keys(ui, ctx, o, id, &bank);
        }
        self.meter(ui, ctx, o);
        self.toolbar_menus(ui, ctx, o);
    }
}

#[derive(Clone, Copy)]
struct KnobStyle {
    /// Light the travel from the counter-clockwise stop to the pointer.
    travel_arc: bool,
    /// The bubble covers the whole title instead of hugging the text.
    wide_readout: bool,
}

struct KeyBank<'a> {
    name: &'static str,
    keys: &'a [Rect],
    pad: [f32; 4],
    choices: usize,
    tooltip: &'a str,
}

struct Menu {
    name: &'static str,
    key: Rect,
    tooltip: &'static str,
}

const PRESET_MENU: Menu = Menu {
    name: "Presets",
    key: gen::PRESET,
    tooltip: "Factory presets.",
};
const SCALE_MENU: Menu = Menu {
    name: "Scale",
    key: gen::SCALE_MENU,
    tooltip: "Window size.",
};

/// Wheel events in notches. Read raw: egui's smoothed delta spreads a notch over
/// frames and turns it sideways while Shift is held.
fn wheel_notches(ui: &Ui) -> Vec<f32> {
    ui.input(|i| {
        i.events
            .iter()
            .filter_map(|event| match event {
                egui::Event::MouseWheel { unit, delta, modifiers, .. } => {
                    // macOS itself turns Shift+wheel sideways
                    let d = if modifiers.shift { delta.x + delta.y } else { delta.y };
                    Some(if *unit == egui::MouseWheelUnit::Point { d / WHEEL_NOTCH } else { d })
                }
                _ => None,
            })
            .collect()
    })
}

/// Net arrow-key presses. Up counts forward on knobs and rows, backward on columns.
fn arrow_steps(ui: &Ui, horizontal: bool) -> i32 {
    ui.input(|i| {
        let count = |key| i.key_pressed(key) as i32;
        let vertical = count(Key::ArrowUp) - count(Key::ArrowDown);
        if horizontal {
            vertical + count(Key::ArrowRight) - count(Key::ArrowLeft)
        } else {
            -vertical
        }
    })
}

/// Clockwise degrees from 12 o'clock.
fn polar(c: Pos2, r: f32, degrees: f32) -> Pos2 {
    let (sin, cos) = degrees.to_radians().sin_cos();
    c + vec2(r * sin, -r * cos)
}

fn fade(color: Color32, alpha: f32) -> Color32 {
    color.gamma_multiply(alpha)
}

fn round_line(painter: &Painter, a: Pos2, b: Pos2, width: f32, color: Color32) {
    // One shape, so a translucent stroke does not darken where the caps overlap.
    let along = (b - a).normalized();
    let side = along.rot90() * (width * 0.5);
    let cap = |c: Pos2, from: Vec2| {
        (0..=8).map(move |i| {
            let t = std::f32::consts::PI * i as f32 / 8.0;
            c + from * t.cos() + vec2(-from.y, from.x) * t.sin()
        })
    };
    let points = cap(b, side).chain(cap(a, -side)).collect();
    painter.add(Shape::convex_polygon(points, color, Stroke::NONE));
}

fn padded(r: Rect, pad: [f32; 4]) -> Rect {
    Rect::from_min_max(r.min - vec2(pad[0], pad[1]), r.max + vec2(pad[2], pad[3]))
}

/// Grows a rectangle about its centre until it meets the minimum click size.
pub fn hit_rect(r: Rect) -> Rect {
    Rect::from_center_size(r.center(), r.size().max(Vec2::splat(gen::HIT_MIN)))
}

/// The plates share the panel's coordinates, so a state is shown by copying the
/// same rectangle out of the matching plate.
fn blit(painter: &Painter, plate: &egui::TextureHandle, region: Rect, o: Vec2) {
    let uv = Rect::from_min_max(
        (region.min.to_vec2() / crate::SIZE).to_pos2(),
        (region.max.to_vec2() / crate::SIZE).to_pos2(),
    );
    painter.image(plate.id(), region.translate(o), uv, Color32::WHITE);
}
