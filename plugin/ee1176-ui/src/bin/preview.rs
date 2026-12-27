//! Standalone preview for the EE-1176 faceplate.
//!
//! Runs the real editor against a mock parameter bridge, with a synthetic
//! signal moving the meter.
//!
//! ```bash
//! cargo run --features preview --bin preview
//! cargo run --features preview --bin preview -- --snapshot out.png
//! ```

use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge, MeterInput, PresetBridge, WindowBridge, SIZE};
use std::time::Instant;

struct PresetLog;

impl PresetBridge for PresetLog {
    fn load_preset(&mut self, index: usize) {
        println!("preset requested: {}", ee1176_ui::PRESETS[index]);
    }
}

struct Zoom(egui::Context);

impl WindowBridge for Zoom {
    fn set_scale(&mut self, scale: f32) {
        // The size is converted with the zoom of the frame it is sent in, so scale it here.
        let size = SIZE * scale / self.0.zoom_factor();
        self.0.send_viewport_cmd(egui::ViewportCommand::InnerSize(size));
        self.0.set_zoom_factor(scale);
    }
}

fn main() -> eframe::Result {
    let mut args = std::env::args().skip_while(|a| a != "--snapshot").skip(1);
    let snapshot = args.next();
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size(SIZE)
            .with_resizable(false)
            .with_title("EE-1176 mkii - faceplate preview"),
        ..Default::default()
    };
    eframe::run_native(
        "EE-1176 mkii faceplate",
        options,
        Box::new(move |cc| {
            Ok(Box::new(PreviewApp {
                faceplate: Faceplate::new(&cc.egui_ctx),
                params: MemoryBridge::default(),
                start: Instant::now(),
                last_frame: Instant::now(),
                snapshot,
                frames: 0,
            }))
        }),
    )
}

struct PreviewApp {
    faceplate: Faceplate,
    params: MemoryBridge,
    start: Instant,
    last_frame: Instant,
    /// Render the defaults with an idle meter, save one frame here and exit.
    snapshot: Option<String>,
    frames: u32,
}

impl eframe::App for PreviewApp {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let dt = self.last_frame.elapsed().as_secs_f32();
        self.last_frame = Instant::now();
        let t = self.start.elapsed().as_secs_f32();
        let meter = if self.snapshot.is_some() {
            MeterInput::default()
        } else {
            MeterInput {
                gr_db: 6.0 + 5.0 * (t * 0.35).sin(),
                output_db: -16.0 + 4.0 * (t * 0.22).sin(),
            }
        };
        let mut window = Zoom(ui.ctx().clone());
        self.faceplate.ui(
            ui,
            &mut EditorContext {
                params: &mut self.params,
                presets: Some(&mut PresetLog),
                window: Some(&mut window),
                meter,
                dt,
            },
        );
        ui.ctx().request_repaint();

        self.frames += 1;
        // let the textures upload before capturing
        if self.frames == 30 {
            if let Some(path) = self.snapshot.clone() {
                let save = egui::ScreenshotCallback::new(move |img| {
                    let [w, h] = img.size;
                    let rgba: Vec<u8> = img.pixels.iter().flat_map(|p| p.to_array()).collect();
                    image::save_buffer(&path, &rgba, w as u32, h as u32, image::ColorType::Rgba8).expect("snapshot is written");
                    println!("snapshot written: {path} ({w}x{h})");
                    std::process::exit(0);
                });
                ui.ctx().send_viewport_cmd(egui::ViewportCommand::Screenshot(save));
            }
        }
    }
}
