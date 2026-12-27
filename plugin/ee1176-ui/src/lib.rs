//! EE-1176 faceplate editor, the egui twin of the iPlug2 editor in `plugin/Ee1176/ui`.
//!
//! This crate owns the *look* of the editor and nothing else. It never touches
//! the audio thread: the host pushes parameter values in through
//! [`ParamBridge`] and meter levels in through [`EditorContext::meter`], and
//! the faceplate writes edits back the same way.
//!
//! The pictures and fonts are the plugin's own files and the geometry is
//! `src/generated.rs`; `tools/render_design_preview.py bake-plugin` writes both
//! from `plugin/Ee1176/ui/design_tokens.json`.
//!
//! ```
//! use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge, SIZE};
//!
//! let ctx = egui::Context::default();
//! // Create it before the frame that first draws it: egui loads fonts between frames.
//! let mut faceplate = Faceplate::new(&ctx);
//! let mut bridge = MemoryBridge::default();
//! let mut editor_ctx = EditorContext {
//!     params: &mut bridge,
//!     presets: None,
//!     window: None,
//!     meter: Default::default(),
//!     dt: 1.0 / 60.0,
//! };
//! let input = egui::RawInput {
//!     screen_rect: Some(egui::Rect::from_min_size(egui::Pos2::ZERO, SIZE)),
//!     ..Default::default()
//! };
//! let mut output = ctx.run_ui(input, |ui| faceplate.ui(ui, &mut editor_ctx));
//! // a real backend uploads these; a headless run just drops them
//! output.textures_delta.clear();
//! ```

pub mod app;
pub mod assets;
#[rustfmt::skip]
pub mod generated;
pub mod meter;
pub mod params;

pub use app::{EditorApp, EditorContext, Faceplate, PresetBridge, WindowBridge, PRESETS, SCALES};
pub use meter::{MeterInput, MeterMode, NeedleSpring};
pub use params::{MemoryBridge, ParamBridge, ParamId};

/// Editor size in points at 100 %.
pub const SIZE: egui::Vec2 = egui::vec2(generated::CANVAS.max.x, generated::CANVAS.max.y);
