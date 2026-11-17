//! EE-1176 hardware faceplate editor.
//!
//! This crate owns the *look* of the EE-1176 mkii editor and nothing else.
//! It never touches the audio thread: the host pushes parameter values in
//! through [`ParamBridge`] and meter levels in through
//! [`EditorContext::meter`], and the faceplate writes edits back the same
//! way.
//!
//! The geometry, colours and motion constants all come from the baked
//! `manifest.json`, which is generated from `assets/design_tokens.json` by
//! `tools/render_design_preview.py bake`. Nothing here invents a number.
//!
//! ```
//! use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge};
//!
//! let ctx = egui::Context::default();
//! let mut faceplate = Faceplate::new(&ctx);
//! let mut bridge = MemoryBridge::default();
//! let mut editor_ctx = EditorContext {
//!     params: &mut bridge,
//!     presets: None,
//!     meter: Default::default(),
//!     dt: 1.0 / 60.0,
//! };
//! let input = egui::RawInput {
//!     screen_rect: Some(egui::Rect::from_min_size(
//!         egui::Pos2::ZERO,
//!         egui::vec2(1400.0, 324.0),
//!     )),
//!     ..Default::default()
//! };
//! let mut output = ctx.run_ui(input, |ui| faceplate.ui(ui, &mut editor_ctx));
//! // a real backend uploads these; a headless run just drops them
//! output.textures_delta.clear();
//! ```

pub mod app;
pub mod assets;
pub mod layout;
pub mod meter;
pub mod params;
pub mod widgets;

pub use app::{EditorApp, EditorContext, Faceplate, PresetBridge, PRESETS};
pub use layout::Manifest;
pub use meter::{MeterInput, MeterMode, NeedleSpring};
pub use params::{MemoryBridge, ParamBridge, ParamId};
