//! The baked manifest: every rectangle, pivot, colour and motion constant the
//! faceplate needs, produced by `tools/render_design_preview.py bake`.
//!
//! The manifest is generated from `assets/design_tokens.json`, which is the
//! single source of truth for the design. Nothing in this module invents
//! geometry - if a number is not in the manifest, it is not on the panel.

use serde::Deserialize;
use std::collections::HashMap;

pub const MANIFEST_JSON: &str = include_str!("../assets/manifest.json");

#[derive(Clone, Copy, Debug, Deserialize, PartialEq)]
pub struct RectF(pub f32, pub f32, pub f32, pub f32);

impl RectF {
    pub fn left(self) -> f32 {
        self.0
    }
    pub fn top(self) -> f32 {
        self.1
    }
    pub fn right(self) -> f32 {
        self.2
    }
    pub fn bottom(self) -> f32 {
        self.3
    }
    pub fn width(self) -> f32 {
        self.2 - self.0
    }
    pub fn height(self) -> f32 {
        self.3 - self.1
    }
    pub fn centre(self) -> (f32, f32) {
        ((self.0 + self.2) * 0.5, (self.1 + self.3) * 0.5)
    }
    pub fn to_egui(self) -> egui::Rect {
        egui::Rect::from_min_max(
            egui::pos2(self.0, self.1),
            egui::pos2(self.2, self.3),
        )
    }
}

#[derive(Clone, Copy, Debug, Deserialize)]
pub struct Size {
    pub width: f32,
    pub height: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct TextureInfo {
    pub file: String,
    pub w: f32,
    pub h: f32,
    pub scale: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Colors {
    #[serde(rename = "face_top")]
    pub face_top: [u8; 3],
    #[serde(rename = "face_mid")]
    pub face_mid: [u8; 3],
    #[serde(rename = "face_bot")]
    pub face_bot: [u8; 3],
    #[serde(rename = "stripe_hi")]
    pub stripe_hi: [u8; 3],
    #[serde(rename = "stripe_lo")]
    pub stripe_lo: [u8; 3],
    #[serde(rename = "stripe_edge")]
    pub stripe_edge: [u8; 3],
    #[serde(rename = "ear_hi")]
    pub ear_hi: [u8; 3],
    #[serde(rename = "ear_lo")]
    pub ear_lo: [u8; 3],
    #[serde(rename = "skirt_hi")]
    pub skirt_hi: [u8; 3],
    #[serde(rename = "skirt_lo")]
    pub skirt_lo: [u8; 3],
    #[serde(rename = "cap_hi")]
    pub cap_hi: [u8; 3],
    #[serde(rename = "cap_lo")]
    pub cap_lo: [u8; 3],
    pub dome: [u8; 3],
    pub rocker: [u8; 3],
    pub lamp: [u8; 3],
    #[serde(rename = "lamp_dim")]
    pub lamp_dim: [u8; 3],
    #[serde(rename = "meter_face")]
    pub meter_face: [u8; 3],
    #[serde(rename = "meter_ink")]
    pub meter_ink: [u8; 3],
    pub overload: [u8; 3],
    pub silkscreen: [u8; 3],
    #[serde(rename = "silkscreen_dim")]
    pub silkscreen_dim: [u8; 3],
    #[serde(rename = "silkscreen_faint")]
    pub silkscreen_faint: [u8; 3],
    #[serde(rename = "modern_top")]
    pub modern_top: [u8; 3],
    #[serde(rename = "modern_bot")]
    pub modern_bot: [u8; 3],
    #[serde(rename = "modern_divider")]
    pub modern_divider: [u8; 3],
    pub needle: [u8; 3],
    #[serde(rename = "needle_shadow")]
    pub needle_shadow: [u8; 3],
    #[serde(rename = "glass_highlight")]
    pub glass_highlight: [u8; 3],
}

impl Colors {
    pub fn rgb(c: [u8; 3]) -> egui::Color32 {
        egui::Color32::from_rgb(c[0], c[1], c[2])
    }
    pub fn rgba(c: [u8; 3], a: u8) -> egui::Color32 {
        egui::Color32::from_rgba_unmultiplied(c[0], c[1], c[2], a)
    }
}

#[derive(Clone, Debug, Deserialize)]
pub struct PlateVariant {
    #[serde(rename = "face_top")]
    pub face_top: [u8; 3],
    #[serde(rename = "face_mid")]
    pub face_mid: [u8; 3],
    #[serde(rename = "face_bot")]
    pub face_bot: [u8; 3],
    #[serde(rename = "stripe_hi")]
    pub stripe_hi: [u8; 3],
    #[serde(rename = "stripe_lo")]
    pub stripe_lo: [u8; 3],
    #[serde(rename = "stripe_edge")]
    pub stripe_edge: [u8; 3],
    #[serde(rename = "revision_text")]
    pub revision_text: String,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Plates {
    pub reve: PlateVariant,
    pub reva: PlateVariant,
}

#[derive(Clone, Debug, Deserialize)]
pub struct MeterScale {
    #[serde(rename = "sweep_min_deg")]
    pub sweep_min_deg: f32,
    #[serde(rename = "sweep_max_deg")]
    pub sweep_max_deg: f32,
    #[serde(rename = "vu_labels")]
    pub vu_labels: Vec<String>,
    #[serde(rename = "vu_slots")]
    pub vu_slots: usize,
    #[serde(rename = "gr_labels")]
    pub gr_labels: Vec<String>,
    #[serde(rename = "gr_slots")]
    pub gr_slots: usize,
    #[serde(rename = "red_zone_t")]
    pub red_zone_t: f32,
    #[serde(rename = "gr_max_db")]
    pub gr_max_db: f32,
    #[serde(rename = "output_reference_db")]
    pub output_reference_db: HashMap<String, f32>,
    #[serde(rename = "vu_span_db")]
    pub vu_span_db: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct NeedleSpec {
    #[serde(rename = "omega_rad_s")]
    pub omega_rad_s: f32,
    pub zeta: f32,
    #[serde(rename = "rise_99_ms")]
    pub rise_99_ms: f32,
    #[serde(rename = "fall_99_ms")]
    pub fall_99_ms: f32,
    #[serde(rename = "max_overshoot")]
    pub max_overshoot: f32,
    #[serde(rename = "frame_dt_clamp")]
    pub frame_dt_clamp: HashMap<String, f32>,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Interaction {
    #[serde(rename = "drag_full_range_px")]
    pub drag_full_range_px: f32,
    #[serde(rename = "shift_scale")]
    pub shift_scale: f32,
    #[serde(rename = "wheel_step")]
    pub wheel_step: f32,
    #[serde(rename = "arrow_step")]
    pub arrow_step: f32,
    #[serde(rename = "page_step")]
    pub page_step: f32,
    #[serde(rename = "min_hit_size")]
    pub min_hit_size: f32,
    #[serde(rename = "value_readout_ms")]
    pub value_readout_ms: f32,
    #[serde(rename = "value_readout_height")]
    pub value_readout_height: f32,
    #[serde(rename = "focus_ring_offset")]
    pub focus_ring_offset: f32,
    #[serde(rename = "focus_ring_width")]
    pub focus_ring_width: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Branding {
    pub manufacturer: String,
    pub model_line: String,
    #[serde(rename = "revision_reve")]
    pub revision_reve: String,
    #[serde(rename = "revision_reva")]
    pub revision_reva: String,
}

#[derive(Clone, Debug, Deserialize)]
pub struct KnobPart {
    pub rect: RectF,
    pub control: RectF,
    pub centre: [f32; 2],
    pub skirt: Option<SkirtPart>,
    pub cap: CapPart,
}

#[derive(Clone, Debug, Deserialize)]
pub struct SkirtPart {
    pub tex: String,
    pub rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct CapPart {
    pub tex: String,
    pub pivot: [f32; 2],
    #[serde(rename = "cap_centre")]
    pub cap_centre: [f32; 2],
    #[serde(rename = "cap_radius")]
    pub cap_radius: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct RatioPart {
    pub rect: RectF,
    pub rockers: Vec<RectF>,
    pub lamps: Vec<RectF>,
    pub labels: Vec<String>,
    #[serde(rename = "label_rect")]
    pub label_rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct SwitchPart {
    pub rect: RectF,
    pub levers: Vec<RectF>,
    pub labels: Vec<String>,
    #[serde(rename = "label_rect")]
    pub label_rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct MeterAssembly {
    #[serde(rename = "housing_rect")]
    pub housing_rect: RectF,
    #[serde(rename = "face_rect")]
    pub face_rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct MeterFaceGeometry {
    pub rect: RectF,
    pub pivot: [f32; 2],
    #[serde(rename = "pivot_local")]
    pub pivot_local: [f32; 2],
    #[serde(rename = "arc_radius")]
    pub arc_radius: f32,
    #[serde(rename = "needle_radius")]
    pub needle_radius: f32,
    #[serde(rename = "vu_outer_radius")]
    pub vu_outer_radius: f32,
    #[serde(rename = "vu_label_radius")]
    pub vu_label_radius: f32,
    #[serde(rename = "gr_inner_radius")]
    pub gr_inner_radius: f32,
    #[serde(rename = "gr_label_radius")]
    pub gr_label_radius: f32,
    #[serde(rename = "overload_outer_radius")]
    pub overload_outer_radius: f32,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Parts {
    #[serde(rename = "input_knob")]
    pub input_knob: KnobPart,
    #[serde(rename = "output_knob")]
    pub output_knob: KnobPart,
    #[serde(rename = "attack_knob")]
    pub attack_knob: KnobPart,
    #[serde(rename = "release_knob")]
    pub release_knob: KnobPart,
    #[serde(rename = "mix_knob")]
    pub mix_knob: KnobPart,
    #[serde(rename = "headroom_knob")]
    pub headroom_knob: KnobPart,
    #[serde(rename = "tilt_knob")]
    pub tilt_knob: KnobPart,
    #[serde(rename = "ratio_slot")]
    pub ratio_slot: RatioPart,
    #[serde(rename = "meter_mode_slot")]
    pub meter_mode_slot: SwitchPart,
    pub meter: MeterAssembly,
    pub badge: BadgePart,
    #[serde(rename = "color_rocker")]
    pub color_rocker: SimpleRect,
    #[serde(rename = "quality_rocker")]
    pub quality_rocker: SimpleRect,
    #[serde(rename = "revision_rocker")]
    pub revision_rocker: SimpleRect,
    #[serde(rename = "preset_button")]
    pub preset_button: SimpleRect,
}

#[derive(Clone, Debug, Deserialize)]
pub struct PlateTile {
    pub tex: String,
    pub rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct BadgePart {
    pub rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct SimpleRect {
    pub rect: RectF,
}

#[derive(Clone, Debug, Deserialize)]
pub struct Manifest {
    pub schema_version: u32,
    pub canvas: Size,
    #[serde(rename = "bake_scale")]
    pub bake_scale: f32,
    pub panel: RectF,
    #[serde(rename = "modern_strip")]
    pub modern_strip: RectF,
    pub stripe: RectF,
    pub colors: Colors,
    pub plates: Plates,
    #[serde(rename = "meter_scale")]
    pub meter_scale: MeterScale,
    #[serde(rename = "meter_needle")]
    pub meter_needle: NeedleSpec,
    pub interaction: Interaction,
    pub branding: Branding,
    pub textures: HashMap<String, TextureInfo>,
    #[serde(rename = "plate_tiles")]
    pub plate_tiles: HashMap<String, Vec<PlateTile>>,
    #[serde(rename = "meter_face")]
    pub meter_face: MeterFaceGeometry,
    pub parts: Parts,
    #[serde(rename = "z_order")]
    pub z_order: Vec<String>,
}

impl Manifest {
    pub fn load() -> Self {
        serde_json::from_str(MANIFEST_JSON).expect("baked manifest is not valid JSON")
    }
}
