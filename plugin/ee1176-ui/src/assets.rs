//! The plugin's baked pictures and fonts, embedded so a bundle needs no files.

use egui::epaint::text::{FontInsert, FontPriority, InsertFontFamily};
use egui::{ColorImage, Context, FontData, FontFamily, FontId, TextureHandle, TextureOptions};

macro_rules! resource {
    ($path:literal) => {
        include_bytes!(concat!("../../Ee1176/resources/", $path))
    };
}

/// The four baked pictures, all at 2x.
pub struct Textures {
    pub panel: TextureHandle,
    pub keys_on: TextureHandle,
    pub keys_hover: TextureHandle,
    pub meter_top: TextureHandle,
}

impl Textures {
    pub fn load(ctx: &Context) -> Self {
        Self {
            panel: upload(ctx, "ee-panel", resource!("img/ee-panel@2x.png")),
            keys_on: upload(ctx, "ee-keys-on", resource!("img/ee-keys-on@2x.png")),
            keys_hover: upload(ctx, "ee-keys-hover", resource!("img/ee-keys-hover@2x.png")),
            meter_top: upload(ctx, "ee-meter-top", resource!("img/ee-meter-top@2x.png")),
        }
    }
}

fn upload(ctx: &Context, name: &str, png: &[u8]) -> TextureHandle {
    let img = image::load_from_memory(png)
        .expect("embedded PNG decodes")
        .to_rgba8();
    let size = [img.width() as usize, img.height() as usize];
    ctx.load_texture(
        name,
        ColorImage::from_rgba_unmultiplied(size, img.as_raw()),
        TextureOptions::LINEAR,
    )
}

/// Adds the plugin fonts under their own family names; the host's fonts stay as they are.
pub fn install_fonts(ctx: &Context) {
    for (name, data) in [
        ("ee-bold", &resource!("fonts/RobotoCondensed-Bold.ttf")[..]),
        ("ee-readout", &resource!("fonts/Roboto-Regular.ttf")[..]),
    ] {
        ctx.add_font(FontInsert::new(
            name,
            FontData::from_static(data),
            vec![InsertFontFamily {
                family: FontFamily::Name(name.into()),
                priority: FontPriority::Highest,
            }],
        ));
    }
}

/// NanoVG sizes a font by its line height and egui by its em; both Roboto faces are 1.172 em tall.
const EM_PER_LINE: f32 = 1.0 / 1.172;

pub fn bold(size: f32) -> FontId {
    FontId::new(size * EM_PER_LINE, FontFamily::Name("ee-bold".into()))
}

pub fn readout(size: f32) -> FontId {
    FontId::new(size * EM_PER_LINE, FontFamily::Name("ee-readout".into()))
}
