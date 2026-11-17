//! The EE-1176 faceplate editor.
//!
//! [`Faceplate`] draws the whole panel and routes every edit through a
//! [`ParamBridge`], so the same code runs inside a plugin host and inside the
//! standalone preview binary.

use crate::assets::Assets;
use crate::layout::Manifest;
use crate::meter::{self, MeterInput, MeterMode, NeedleSpring};
use crate::params::{self, ParamBridge, ParamId};
use crate::widgets::{self, ControlState, KnobOptions};
use egui::{Align2, Color32, FontId, Id, Stroke, Ui};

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

/// Optional host hook for loading a factory preset.
pub trait PresetBridge {
    fn load_preset(&mut self, index: usize);
}

/// Everything the editor needs from the host for one frame.
pub struct EditorContext<'a> {
    pub params: &'a mut dyn ParamBridge,
    pub presets: Option<&'a mut dyn PresetBridge>,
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
    pub manifest: Manifest,
    assets: Option<Assets>,
    states: Vec<ControlState>,
    spring: NeedleSpring,
    /// Fraction of the arc the needle sits at, 0 at the right, 1 at the left.
    last_fraction: Option<f32>,
    /// True while the user is navigating with the keyboard, so the focus ring
    /// only shows for keyboard input.
    keyboard_focus: bool,
}

impl Faceplate {
    pub fn new(ctx: &egui::Context) -> Self {
        let manifest = Manifest::load();
        let needle = manifest.meter_needle.clone();
        Self {
            assets: Some(Assets::new(ctx.clone())),
            manifest,
            states: vec![ControlState::default(); ParamId::ALL.len()],
            spring: NeedleSpring::new(needle.omega_rad_s, needle.zeta),
            last_fraction: None,
            keyboard_focus: false,
        }
    }

    /// Where the needle should sit for the current state.
    fn target_fraction(&self, ctx: &EditorContext) -> Option<f32> {
        let scale = &self.manifest.meter_scale;
        let mode = MeterMode::from_index(ctx.params.value(ParamId::MeterMode) as u32);
        meter::needle_fraction(
            mode,
            ctx.meter,
            scale.gr_max_db,
            scale.output_reference_db.get("plus8").copied().unwrap_or(-14.0),
            scale.output_reference_db.get("plus4").copied().unwrap_or(-18.0),
            scale.vu_span_db,
        )
    }

    fn paint_plate(&mut self, ui: &mut Ui, ctx: &EditorContext) {
        let revision = ctx.params.value(ParamId::Revision) as u32;
        let key = if revision == 0 { "reve" } else { "reva" };
        let tiles = self.manifest.plate_tiles.get(key).cloned().unwrap_or_default();
        let Some(assets) = self.assets.as_mut() else {
            return;
        };
        let textures = assets.plate(revision);
        for (tile, tex) in tiles.iter().zip(textures.iter()) {
            egui::Image::new(egui::load::SizedTexture::from_handle(tex))
                .paint_at(ui, tile.rect.to_egui());
        }
    }

    /// One knob: draw it, run its interaction, write the value back.
    fn knob(
        &mut self,
        ui: &mut Ui,
        ctx: &mut EditorContext,
        id: ParamId,
        part: &crate::layout::KnobPart,
        cap_size: Option<f32>,
        specular: bool,
    ) {
        let value = ctx.params.value(id);
        let norm = params::normalise(id, value);
        let default_norm = params::normalise(id, params::default_value(id));
        let readout = params::format_value(id, value);
        let widget_id = Id::unique(("ee1176", id.name()));
        let keyboard_focus = self.keyboard_focus;
        let interaction = self.manifest.interaction.clone();

        let opts = KnobOptions {
            id: widget_id,
            interactive: true,
            cap_size,
            readout: Some(readout.clone()),
            tooltip: Some(format!("{}  {}", id.name(), readout)),
            default_norm,
            specular,
            show_focus_ring: keyboard_focus,
            spec: &interaction,
        };

        let mut new_norm = norm;
        {
            let manifest = &self.manifest;
            let state = &mut self.states[id.index()];
            if let Some(assets) = self.assets.as_mut() {
                new_norm = widgets::knob(ui, assets, manifest, part, norm, state, &opts);
            }
        }

        if (new_norm - norm).abs() > f32::EPSILON {
            let raw = params::denormalise(id, new_norm);
            ctx.params.set_value(id, raw);
        }
    }

    fn paint_hardware_knobs(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let input = self.manifest.parts.input_knob.clone();
        let output = self.manifest.parts.output_knob.clone();
        let attack = self.manifest.parts.attack_knob.clone();
        let release = self.manifest.parts.release_knob.clone();

        self.knob(ui, ctx, ParamId::Input, &input, None, true);
        self.knob(ui, ctx, ParamId::Output, &output, None, true);
        self.knob(ui, ctx, ParamId::Attack, &attack, None, true);
        self.knob(ui, ctx, ParamId::Release, &release, None, true);
    }

    fn paint_ratio(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let part = self.manifest.parts.ratio_slot.clone();
        let ratio_value = ctx.params.value(ParamId::Ratio);
        let all_buttons = ctx.params.value(ParamId::AllButtonsIn) >= 0.5;
        let selected = ratio_value.clamp(0.0, 3.0) as usize;

        let result = {
            let Some(assets) = self.assets.as_mut() else {
                return;
            };
            widgets::ratio_switch(
                ui,
                assets,
                &self.manifest,
                &part,
                selected,
                all_buttons,
                Id::unique("ee1176_ratio"),
            )
        };

        if result.selection_changed {
            ctx.params.set_value(ParamId::Ratio, result.selected as f32);
        }
        if result.all_buttons_changed {
            let now = if result.all_buttons { 1.0 } else { 0.0 };
            ctx.params.set_value(ParamId::AllButtonsIn, now);
        }
    }

    fn paint_meter(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let target = self.target_fraction(ctx);
        let dt = ctx.dt.clamp(
            self.manifest.meter_needle.frame_dt_clamp["min"],
            self.manifest.meter_needle.frame_dt_clamp["max"],
        );

        match (self.last_fraction, target) {
            (None, Some(f)) => self.spring.snap(f),
            (Some(_), None) => self.spring.snap(0.0),
            (Some(prev), Some(f)) => {
                if (prev - f).abs() > 0.5 {
                    // a mode switch moves the target to the far side of the
                    // arc; let the spring travel there instead of teleporting.
                    self.spring.snap(prev);
                }
                self.spring.step(f, dt);
            }
            (None, None) => {}
        }
        self.last_fraction = target;

        let fraction = target.map(|_| self.spring.position);
        let gr_db = ctx.meter.gr_db;

        let Some(assets) = self.assets.as_mut() else {
            return;
        };
        widgets::meter(ui, assets, &self.manifest, fraction, gr_db);
    }

    fn paint_meter_switch(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let part = self.manifest.parts.meter_mode_slot.clone();
        let value = ctx.params.value(ParamId::MeterMode);
        let selected = value.clamp(0.0, 3.0) as usize;
        let result = widgets::meter_mode_switch(ui, &self.manifest, &part, selected, Id::unique("ee1176_meter_mode"));
        if result.selected != selected {
            ctx.params.set_value(ParamId::MeterMode, result.selected as f32);
        }
    }

    fn paint_modern_strip(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let mix = self.manifest.parts.mix_knob.clone();
        let headroom = self.manifest.parts.headroom_knob.clone();
        let tilt = self.manifest.parts.tilt_knob.clone();
        let dome_size = Some(self.manifest.parts.mix_knob.rect.width());

        // the strip knobs are small; a specular wash would swallow them
        self.knob(ui, ctx, ParamId::Mix, &mix, dome_size, false);
        self.knob(ui, ctx, ParamId::Headroom, &headroom, dome_size, false);
        self.knob(ui, ctx, ParamId::SidechainTilt, &tilt, dome_size, false);

        // COLOR, QUALITY and REVISION are mini rockers on the modern strip.
        let color = self.manifest.parts.color_rocker.rect;
        let color_on = ctx.params.value(ParamId::ColorBox) >= 0.5;
        if widgets::mini_rocker(
            ui,
            &self.manifest,
            color,
            "COLOR",
            color_on,
            Id::unique("ee1176_color"),
        ) {
            ctx.params.set_value(ParamId::ColorBox, if color_on { 0.0 } else { 1.0 });
        }

        let quality = self.manifest.parts.quality_rocker.rect;
        let os = ctx.params.value(ParamId::Oversampling).clamp(0.0, 2.0) as usize;
        let quality_label = params::OVERSAMPLING_LABELS[os];
        if widgets::mini_rocker(
            ui,
            &self.manifest,
            quality,
            quality_label,
            os != 0,
            Id::unique("ee1176_quality"),
        ) {
            ctx.params.set_value(ParamId::Oversampling, ((os + 1) % 3) as f32);
        }

        let revision = self.manifest.parts.revision_rocker.rect;
        let rev = ctx.params.value(ParamId::Revision).clamp(0.0, 1.0) as usize;
        let rev_label = params::REVISION_LABELS[rev];
        if widgets::mini_rocker(
            ui,
            &self.manifest,
            revision,
            rev_label,
            rev != 0,
            Id::unique("ee1176_revision"),
        ) {
            ctx.params.set_value(ParamId::Revision, if rev == 0 { 1.0 } else { 0.0 });
        }

        self.paint_preset_button(ui, ctx);
    }

    fn paint_preset_button(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let rect = self.manifest.parts.preset_button.rect.to_egui();
        let colors = &self.manifest.colors;
        ui.painter().rect_filled(
            rect,
            egui::CornerRadius::same(2.0 as u8),
            Color32::from_rgb(12, 24, 58),
        );
        ui.painter().rect_stroke(
            rect,
            egui::CornerRadius::same(2.0 as u8),
            Stroke::new(1.0, Color32::from_rgb(70, 72, 78)),
            egui::StrokeKind::Middle,
        );
        ui.painter().text(
            rect.center(),
            Align2::CENTER_CENTER,
            "PRESETS",
            FontId::proportional(8.5),
            Color32::from_rgb(224, 232, 248),
        );
        let _ = colors;

        let response = ui.interact(rect, Id::unique("ee1176_presets_btn"), egui::Sense::click());
        egui::Popup::from_toggle_button_response(&response).show(|ui| {
            ui.set_min_width(160.0);
            for (i, name) in PRESETS.iter().enumerate() {
                if ui.button(*name).clicked() {
                    if let Some(presets) = ctx.presets.as_deref_mut() {
                        presets.load_preset(i);
                    }
                    ui.close();
                }
            }
        });
    }
}

impl EditorApp for Faceplate {
    fn ui(&mut self, ui: &mut Ui, ctx: &mut EditorContext) {
        let canvas = self.manifest.canvas;
        ui.allocate_exact_size(egui::vec2(canvas.width, canvas.height), egui::Sense::hover());

        // The focus ring is a keyboard affordance: it appears once the user
        // starts navigating with the keyboard and hides again on a click.
        let pressed_key = ui.input(|i| {
            i.events.iter().any(|e| matches!(e, egui::Event::Key { .. }))
        });
        let clicked = ui.input(|i| i.pointer.any_released());
        if pressed_key {
            self.keyboard_focus = true;
        } else if clicked {
            self.keyboard_focus = false;
        }

        self.paint_plate(ui, ctx);
        self.paint_hardware_knobs(ui, ctx);
        self.paint_ratio(ui, ctx);
        self.paint_meter(ui, ctx);
        self.paint_meter_switch(ui, ctx);
        self.paint_modern_strip(ui, ctx);
    }
}
