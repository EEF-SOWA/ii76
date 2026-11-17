//! Widget rendering and interaction for the EE-1176 faceplate.
//!
//! Every part is drawn from the baked manifest, so the Python bake tool and
//! this renderer cannot drift apart. Anything the plan requires to move -
//! knob caps, rockers, lamps, the meter needle - is drawn live here.

use crate::assets::Assets;
use crate::layout::{CapPart, Colors, KnobPart, Manifest, RectF};
use crate::params;
use egui::{
    Align2, Color32, FontId, Id, Rect, Sense, Stroke, Ui, Vec2, pos2,
};

/// Per-control interaction state.
#[derive(Clone, Copy, Debug, Default)]
pub struct ControlState {
    pub dragging: bool,
    /// Time (in seconds, egui clock) until which the value readout stays up.
    pub readout_until: f64,
    pub focused: bool,
}

/// What a knob should show while it is being dragged.
pub struct KnobOptions<'a> {
    pub id: Id,
    pub interactive: bool,
    /// Override the drawn cap size; the modern strip uses a smaller dome.
    pub cap_size: Option<f32>,
    /// Text shown under the knob while the readout is visible.
    pub readout: Option<String>,
    /// Normalised value a double click returns to.
    pub default_norm: f32,
    /// Hover text, shown with the real value and unit.
    pub tooltip: Option<String>,
    /// Draw the fixed specular over the cap.
    pub specular: bool,
    /// Draw the focus ring. The plan shows it for keyboard input only.
    pub show_focus_ring: bool,
    pub spec: &'a crate::layout::Interaction,
}

fn rect_of(r: RectF) -> Rect {
    r.to_egui()
}

fn texture_size(manifest: &Manifest, name: &str) -> Vec2 {
    manifest
        .textures
        .get(name)
        .map(|t| Vec2::new(t.w, t.h))
        .unwrap_or(Vec2::splat(1.0))
}

/// The knob's own angle, in radians, positive clockwise from 12 o'clock.
fn knob_angle(norm: f32) -> f32 {
    params::angle_from_norm(norm).to_radians()
}

/// Draw the fixed skirt and the rotating cap.
fn paint_knob_body(
    ui: &Ui,
    assets: &mut Assets,
    manifest: &Manifest,
    part: &KnobPart,
    norm: f32,
    cap_size: Option<f32>,
) {
    if let Some(skirt) = &part.skirt {
        let tex = assets.get(&skirt.tex);
        egui::Image::new(egui::load::SizedTexture::from_handle(&tex)).paint_at(ui, rect_of(skirt.rect));
    }
    let cap = &part.cap;
    let tex = assets.get(&cap.tex);
    let natural = texture_size(manifest, &cap.tex);
    let size = cap_size.map_or(natural, Vec2::splat);
    let rect = Rect::from_center_size(pos2(cap.pivot[0], cap.pivot[1]), size);
    egui::Image::new(egui::load::SizedTexture::from_handle(&tex))
        .rotate(knob_angle(norm), Vec2::splat(0.5))
        .paint_at(ui, rect);
}

/// The fixed specular that must not rotate with the cap.
fn paint_cap_specular(ui: &Ui, manifest: &Manifest, cap: &CapPart) {
    let colors = &manifest.colors;
    let r = cap.cap_radius;
    let cx = cap.cap_centre[0];
    let cy = cap.cap_centre[1];
    // Light comes from the upper left, so the sheen sits there and stays
    // there no matter how far the cap is turned.
    let hx = cx - r * 0.34;
    let hy = cy - r * 0.40;
    for i in (1..=10).rev() {
        let t = i as f32 / 10.0;
        let radius = r * 0.46 * t;
        let alpha = (4.0 * (1.0 - t)) as u8;
        ui.painter().circle_filled(
            pos2(hx, hy),
            radius,
            Colors::rgba(colors.cap_hi, alpha),
        );
    }
}

/// Draw a knob and handle its interaction. Returns the new normalised value.
pub fn knob(
    ui: &mut Ui,
    assets: &mut Assets,
    manifest: &Manifest,
    part: &KnobPart,
    norm: f32,
    state: &mut ControlState,
    opts: &KnobOptions,
) -> f32 {
    paint_knob_body(ui, assets, manifest, part, norm, opts.cap_size);
    if opts.specular {
        paint_cap_specular(ui, manifest, &part.cap);
    }

    if !opts.interactive {
        return norm;
    }

    let control = rect_of(part.control);
    let response = ui.interact(control, opts.id, Sense::click_and_drag());
    if let Some(tip) = &opts.tooltip {
        response.clone().on_hover_text(tip.clone());
    }
    let mut value = norm.clamp(0.0, 1.0);

    if response.clicked() {
        ui.ctx().memory_mut(|m| m.request_focus(opts.id));
    }
    let focused = ui.ctx().memory(|m| m.has_focus(opts.id));
    state.focused = focused;

    let shift = ui.input(|i| i.modifiers.shift);
    if response.dragged() {
        let delta = response.drag_delta();
        let scale = if shift { opts.spec.shift_scale } else { 1.0 };
        value -= delta.y / opts.spec.drag_full_range_px * scale;
        state.dragging = true;
        state.readout_until = ui.input(|i| i.time) + opts.spec.value_readout_ms as f64 / 1000.0;
    } else {
        state.dragging = false;
    }

    if response.double_clicked() {
        value = opts.default_norm;
    }

    if response.hovered() {
        let wheel = ui.input(|i| i.smooth_scroll_delta.y);
        if wheel != 0.0 {
            value += wheel * opts.spec.wheel_step;
            ui.input_mut(|i| i.smooth_scroll_delta.y = 0.0);
        }
    }

    if focused {
        let keys = ui.input(|i| {
            (
                i.key_pressed(egui::Key::ArrowUp),
                i.key_pressed(egui::Key::ArrowDown),
                i.key_pressed(egui::Key::PageUp),
                i.key_pressed(egui::Key::PageDown),
                i.key_pressed(egui::Key::Home),
                i.key_pressed(egui::Key::End),
            )
        });
        if keys.0 {
            value += opts.spec.arrow_step;
        }
        if keys.1 {
            value -= opts.spec.arrow_step;
        }
        if keys.2 {
            value += opts.spec.page_step;
        }
        if keys.3 {
            value -= opts.spec.page_step;
        }
        if keys.4 {
            value = 0.0;
        }
        if keys.5 {
            value = 1.0;
        }
    }

    value = value.clamp(0.0, 1.0);

    // amber value readout under the knob
    let now = ui.input(|i| i.time);
    if state.readout_until > now {
        if let Some(text) = &opts.readout {
            let height = opts.spec.value_readout_height;
            let top = part.cap.pivot[1] + part.cap.cap_radius + 6.0;
            let rect = Rect::from_min_size(
                pos2(part.cap.pivot[0] - 46.0, top),
                Vec2::new(92.0, height),
            );
            ui.painter().rect_filled(
                rect,
                egui::CornerRadius::same(2.0 as u8),
                Color32::from_rgba_unmultiplied(30, 22, 12, 226),
            );
            ui.painter().text(
                rect.center(),
                Align2::CENTER_CENTER,
                text,
                FontId::proportional(10.0),
                Color32::from_rgb(255, 179, 92),
            );
        }
    }

    // focus ring, keyboard only
    if focused && opts.show_focus_ring {
        let offset = opts.spec.focus_ring_offset;
        let ring = control.expand(offset);
        ui.painter().rect_stroke(
            ring,
            egui::CornerRadius::same(2.0 as u8),
            Stroke::new(
                opts.spec.focus_ring_width,
                Color32::from_rgb(236, 232, 220),
            ),
            egui::StrokeKind::Middle,
        );
    }

    value
}

/// A vertical rocker column: four buttons with an amber lens beside each.
pub struct RatioSwitchResult {
    pub selected: usize,
    pub all_buttons: bool,
    pub selection_changed: bool,
    pub all_buttons_changed: bool,
}

pub fn ratio_switch(
    ui: &mut Ui,
    assets: &mut Assets,
    manifest: &Manifest,
    part: &crate::layout::RatioPart,
    selected: usize,
    all_buttons: bool,
    id: Id,
) -> RatioSwitchResult {
    let colors = &manifest.colors;
    let slot = rect_of(part.rect);

    // milled slot
    ui.painter().rect_filled(
        slot,
        egui::CornerRadius::same(2.0 as u8),
        Color32::from_rgb(12, 12, 14),
    );
    ui.painter().rect_stroke(
        slot,
        egui::CornerRadius::same(2.0 as u8),
        Stroke::new(1.0, Color32::from_rgb(6, 6, 8)),
        egui::StrokeKind::Middle,
    );

    let mut toggled_all_buttons = false;
    let mut new_selected = selected;
    let mut all_buttons_now = all_buttons;
    let shift = ui.input(|i| i.modifiers.shift);
    let last = part.rockers.len().saturating_sub(1);

    for (i, rocker) in part.rockers.iter().enumerate() {
        let rocker_rect = rect_of(*rocker);
        // the last button is ALL: with it engaged every ratio button sits
        // pressed, which is what the hardware does when four buttons go in
        let is_all = i == last;
        let pressed = if is_all { all_buttons_now } else { all_buttons_now || i == selected };

        // amber lens beside the rocker
        let lamp_rect = rect_of(part.lamps[i]);
        let lamp = assets.get("lamp");
        let tint = if pressed {
            Color32::from_rgb(255, 179, 92)
        } else {
            Colors::rgba(colors.lamp_dim, 90)
        };
        egui::Image::new(egui::load::SizedTexture::from_handle(&lamp))
            .tint(tint)
            .paint_at(ui, lamp_rect);

        // rocker cap
        let tex = assets.get(if pressed { "rocker_down" } else { "rocker_up" });
        egui::Image::new(egui::load::SizedTexture::from_handle(&tex)).paint_at(ui, rocker_rect);

        let response = ui.interact(rocker_rect, id.with(i), Sense::click());
        if response.clicked() {
            if is_all || shift {
                toggled_all_buttons = true;
                all_buttons_now = !all_buttons_now;
            } else {
                // picking a ratio releases All Buttons In
                new_selected = i;
                all_buttons_now = false;
            }
        }
    }

    RatioSwitchResult {
        selected: new_selected,
        all_buttons: all_buttons_now,
        selection_changed: new_selected != selected,
        all_buttons_changed: toggled_all_buttons,
    }
}

/// The vertical slide switch that picks the meter mode.
pub struct MeterSwitchResult {
    pub selected: usize,
}

pub fn meter_mode_switch(
    ui: &mut Ui,
    manifest: &Manifest,
    part: &crate::layout::SwitchPart,
    selected: usize,
    id: Id,
) -> MeterSwitchResult {
    let colors = &manifest.colors;
    let slot = rect_of(part.rect);
    ui.painter().rect_filled(
        slot,
        egui::CornerRadius::same(2.0 as u8),
        Color32::from_rgb(10, 10, 12),
    );
    ui.painter().rect_stroke(
        slot,
        egui::CornerRadius::same(2.0 as u8),
        Stroke::new(1.0, Color32::from_rgb(6, 6, 8)),
        egui::StrokeKind::Middle,
    );

    let mut new_selected = selected;
    for (i, lever) in part.levers.iter().enumerate() {
        let lever_rect = rect_of(*lever);
        let response = ui.interact(lever_rect, id.with(i), Sense::click());
        if response.clicked() {
            new_selected = i;
            ui.ctx().memory_mut(|m| m.request_focus(id));
        }
    }
    let focused = ui.ctx().memory(|m| m.has_focus(id));

    if focused {
        let (up, down) = ui.input(|i| {
            (
                i.key_pressed(egui::Key::ArrowUp),
                i.key_pressed(egui::Key::ArrowDown),
            )
        });
        if up {
            new_selected = (new_selected + 3) % 4;
        }
        if down {
            new_selected = (new_selected + 1) % 4;
        }
    }

    // the lever itself
    if let Some(lever) = part.levers.get(new_selected) {
        let lever_rect = rect_of(*lever);
        let inset = lever_rect.shrink(1.5);
        ui.painter().rect_filled(
            inset,
            egui::CornerRadius::same(2.0 as u8),
            Color32::from_rgb(28, 28, 32),
        );
        ui.painter().rect_stroke(
            inset,
            egui::CornerRadius::same(2.0 as u8),
            Stroke::new(1.0, Color32::from_rgb(10, 10, 12)),
            egui::StrokeKind::Middle,
        );
        // white index line
        let line_y = inset.center().y;
        ui.painter().line_segment(
            [pos2(inset.left() + 3.0, line_y), pos2(inset.right() - 3.0, line_y)],
            Stroke::new(1.5, Color32::from_rgb(236, 232, 220)),
        );
    }

    // legend to the right; only the selected label is bright
    let label_rect = rect_of(part.label_rect);
    let cell = label_rect.height() / part.labels.len().max(1) as f32;
    for (i, text) in part.labels.iter().enumerate() {
        let cy = label_rect.top() + cell * (i as f32 + 0.5);
        let bright = i == new_selected;
        ui.painter().text(
            pos2(label_rect.left() + 2.0, cy),
            Align2::LEFT_CENTER,
            text,
            FontId::proportional(9.5),
            if bright {
                Color32::from_rgb(236, 232, 220)
            } else {
                Colors::rgba(colors.silkscreen_dim, 150)
            },
        );
    }

    MeterSwitchResult {
        selected: new_selected,
    }
}

/// A small toggle/cycle rocker for the modern strip.
pub fn mini_rocker(
    ui: &mut Ui,
    manifest: &Manifest,
    rect: RectF,
    label: &str,
    active: bool,
    id: Id,
) -> bool {
    let colors = &manifest.colors;
    let r = rect_of(rect);
    ui.painter().rect_filled(
        r,
        egui::CornerRadius::same(2.0 as u8),
        if active {
            Color32::from_rgb(46, 38, 24)
        } else {
            Color32::from_rgb(24, 24, 27)
        },
    );
    ui.painter().rect_stroke(
        r,
        egui::CornerRadius::same(2.0 as u8),
        Stroke::new(1.0, Color32::from_rgb(70, 72, 78)),
        egui::StrokeKind::Middle,
    );
    ui.painter().text(
        r.center(),
        Align2::CENTER_CENTER,
        label,
        FontId::proportional(8.5),
        if active {
            Color32::from_rgb(255, 179, 92)
        } else {
            Colors::rgba(colors.silkscreen_dim, 190)
        },
    );
    ui.interact(r, id, Sense::click()).clicked()
}

/// The VU meter: housing, printed dial, live needle, glass.
pub fn meter(
    ui: &mut Ui,
    assets: &mut Assets,
    manifest: &Manifest,
    fraction: Option<f32>,
    gr_db: f32,
) {
    let colors = &manifest.colors;
    let assembly = &manifest.parts.meter;
    let geo = &manifest.meter_face;

    let housing = assets.get("meter_housing");
    egui::Image::new(egui::load::SizedTexture::from_handle(&housing)).paint_at(ui, rect_of(assembly.housing_rect));

    let face = assets.get("meter_face");
    egui::Image::new(egui::load::SizedTexture::from_handle(&face)).paint_at(ui, rect_of(assembly.face_rect));

    if let Some(f) = fraction {
        let scale = &manifest.meter_scale;
        let pivot = pos2(geo.pivot[0], geo.pivot[1]);
        let a_min = scale.sweep_min_deg.to_radians();
        let a_max = scale.sweep_max_deg.to_radians();
        let angle = a_min + f.clamp(0.0, 1.0) * (a_max - a_min);
        let r = geo.needle_radius;
        let tip = pos2(
            pivot.x + r * angle.sin(),
            pivot.y - r * angle.cos(),
        );

        // shadow, then the needle, then a thin highlight
        ui.painter().line_segment(
            [pos2(pivot.x + 1.4, pivot.y + 1.2), pos2(tip.x + 1.4, tip.y + 1.2)],
            Stroke::new(2.4, Colors::rgba(colors.needle_shadow, 80)),
        );
        ui.painter().line_segment(
            [pivot, tip],
            Stroke::new(1.9, Colors::rgb(colors.needle)),
        );
        ui.painter().line_segment(
            [pos2(pivot.x - 0.7, pivot.y - 0.7), pos2(tip.x - 0.7, tip.y - 0.7)],
            Stroke::new(0.7, Color32::from_rgba_unmultiplied(236, 228, 200, 90)),
        );
        // pivot cap
        ui.painter().circle_filled(pivot, 3.2, Colors::rgb(colors.needle));
        ui.painter().circle_filled(
            pos2(pivot.x - 0.9, pivot.y - 1.0),
            1.15,
            Color32::from_rgba_unmultiplied(244, 238, 212, 150),
        );
    }

    // digital readout in the lower right corner of the dial
    let face_rect = rect_of(assembly.face_rect);
    // the 1176 has a small LED readout in the corner of the dial
    let readout = format!("{gr_db:.1}");
    ui.painter().text(
        pos2(face_rect.right() - 6.0, face_rect.bottom() - 9.0),
        Align2::RIGHT_BOTTOM,
        readout,
        FontId::proportional(9.0),
        Colors::rgba(colors.meter_ink, 200),
    );

    let glass = assets.get("meter_glass");
    egui::Image::new(egui::load::SizedTexture::from_handle(&glass)).paint_at(ui, rect_of(assembly.face_rect));
}
