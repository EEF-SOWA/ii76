//! Standalone preview for the EE-1176 faceplate.
//!
//! Runs the real editor against a mock parameter bridge so the panel can be
//! inspected and interacted with without a host. The meter is driven by a
//! simple synthetic compressor so the needle moves.
//!
//! ```bash
//! cargo run --features preview --bin preview
//! ```

use std::cell::RefCell;
use std::rc::Rc;
use std::time::Instant;

use ee1176_ui::params::{ParamBridge, ParamId};
use ee1176_ui::{EditorApp, EditorContext, Faceplate, MemoryBridge, MeterInput, PresetBridge};

/// Records which preset the user asked for.
struct PresetSink {
    log: Rc<RefCell<Vec<usize>>>,
}

impl PresetBridge for PresetSink {
    fn load_preset(&mut self, index: usize) {
        self.log.borrow_mut().push(index);
        println!("preset requested: {}", ee1176_ui::PRESETS[index]);
    }
}

/// A slow synthetic compression curve so the GR needle has something to do.
fn synthetic_meter(t: f32) -> MeterInput {
    let gr = 6.0 + 5.0 * (t * 0.35).sin();
    let output = -8.0 + 4.0 * (t * 0.22).sin();
    MeterInput {
        gr_db: gr.max(0.0),
        output_db: output,
    }
}

fn main() -> eframe::Result {
    // `preview --snapshot out.png` renders one frame offscreen and exits.
    // The framebuffer read goes through egui's own backend, so it needs no
    // screen-recording permission and captures exactly what the app draws.
    let args: Vec<String> = std::env::args().collect();
    let snapshot = args
        .iter()
        .position(|a| a == "--snapshot")
        .and_then(|i| args.get(i + 1))
        .cloned();

    let size = if snapshot.is_some() {
        [1400.0, 344.0]
    } else {
        [1400.0, 384.0]
    };

    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size(size)
            .with_min_inner_size([1050.0, 300.0])
            .with_title("EE-1176 mkii - faceplate preview"),
        ..Default::default()
    };

    eframe::run_native(
        "EE-1176 mkii faceplate",
        options,
        Box::new(move |cc| {
            let mut app = PreviewApp::new(cc);
            app.snapshot = snapshot.clone();
            Ok(Box::new(app))
        }),
    )
}

fn save_color_image(img: &egui::ColorImage, path: &str) {
    let w = img.size[0] as u32;
    let h = img.size[1] as u32;
    let mut buf = Vec::with_capacity((w * h * 4) as usize);
    for px in &img.pixels {
        buf.extend_from_slice(&[px.r(), px.g(), px.b(), px.a()]);
    }
    match image::save_buffer(path, &buf, w, h, image::ColorType::Rgba8) {
        Ok(()) => println!("snapshot written: {path} ({w}x{h})"),
        Err(e) => eprintln!("failed to write {path}: {e}"),
    }
}

struct PreviewApp {
    faceplate: Faceplate,
    params: MemoryBridge,
    presets: PresetSink,
    start: Instant,
    last_frame: Instant,
    snapshot: Option<String>,
    frames: u32,
}

impl PreviewApp {
    fn new(cc: &eframe::CreationContext<'_>) -> Self {
        let mut params = MemoryBridge::default();
        // A plausible starting point so the panel is not all at zero.
        params.set_value(ParamId::Input, 8.0);
        params.set_value(ParamId::Output, -4.0);
        params.set_value(ParamId::Attack, 0.35);
        params.set_value(ParamId::Release, 0.45);
        params.set_value(ParamId::Headroom, 0.5);
        Self {
            faceplate: Faceplate::new(&cc.egui_ctx),
            params,
            presets: PresetSink {
                log: Rc::new(RefCell::new(Vec::new())),
            },
            start: Instant::now(),
            last_frame: Instant::now(),
            snapshot: None,
            frames: 0,
        }
    }
}

impl eframe::App for PreviewApp {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let now = Instant::now();
        let dt = (now - self.last_frame).as_secs_f32();
        self.last_frame = now;
        let elapsed = self.start.elapsed().as_secs_f32();

        ui.painter().rect_filled(
            ui.max_rect(),
            egui::CornerRadius::ZERO,
            egui::Color32::from_rgb(18, 18, 20),
        );

        if self.snapshot.is_none() {
            ui.horizontal(|ui| {
                ui.add_space(8.0);
                ui.label(egui::RichText::new("EE-1176 mkii faceplate").strong());
                ui.separator();
                ui.label("drag knobs vertically - shift = fine - double click = default");
                ui.separator();
                ui.label("shift+click a RATIO button = All Buttons In");
            });
            ui.add_space(4.0);
        }

        let meter = synthetic_meter(elapsed);
        let mut editor_ctx = EditorContext {
            params: &mut self.params,
            presets: Some(&mut self.presets),
            meter,
            dt,
        };
        self.faceplate.ui(ui, &mut editor_ctx);

        // the meter animates, so keep repainting
        ui.ctx().request_repaint();

        if let Some(path) = self.snapshot.clone() {
            self.frames += 1;
            // let the textures upload and the needle settle before capturing
            if self.frames == 30 {
                ui.ctx()
                    .send_viewport_cmd(egui::ViewportCommand::Screenshot(
                        egui::ScreenshotCallback::new(move |img| {
                            save_color_image(&img, &path);
                            std::process::exit(0);
                        }),
                    ));
            }
        }
    }
}
