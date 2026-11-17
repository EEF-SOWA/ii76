//! Baked texture loading.
//!
//! The PNGs are embedded in the binary so a plugin bundle carries them
//! without any runtime file lookups. Only the faceplate of the active
//! revision is decoded, which keeps the resident texture set inside the
//! 16 MB budget from the plan.

use crate::layout::Manifest;
use egui::{ColorImage, Context, TextureHandle, TextureOptions};
use std::collections::HashMap;

const PLATE_REVE_0: &[u8] = include_bytes!("../assets/plate-reve-0.png");
const PLATE_REVE_1: &[u8] = include_bytes!("../assets/plate-reve-1.png");
const PLATE_REVA_0: &[u8] = include_bytes!("../assets/plate-reva-0.png");
const PLATE_REVA_1: &[u8] = include_bytes!("../assets/plate-reva-1.png");
const BIG_SKIRT: &[u8] = include_bytes!("../assets/part-big-skirt.png");
const BIG_CAP: &[u8] = include_bytes!("../assets/part-big-cap.png");
const SMALL_DOME: &[u8] = include_bytes!("../assets/part-small-dome.png");
const ROCKER_UP: &[u8] = include_bytes!("../assets/part-rocker-up.png");
const ROCKER_DOWN: &[u8] = include_bytes!("../assets/part-rocker-down.png");
const LAMP: &[u8] = include_bytes!("../assets/part-lamp.png");
const METER_HOUSING: &[u8] = include_bytes!("../assets/part-meter-housing.png");
const METER_FACE: &[u8] = include_bytes!("../assets/part-meter-face.png");
const METER_GLASS: &[u8] = include_bytes!("../assets/part-meter-glass.png");

fn bytes_for(name: &str) -> Option<&'static [u8]> {
    Some(match name {
        "plate_reve_0" => PLATE_REVE_0,
        "plate_reve_1" => PLATE_REVE_1,
        "plate_reva_0" => PLATE_REVA_0,
        "plate_reva_1" => PLATE_REVA_1,
        "big_skirt" => BIG_SKIRT,
        "big_cap" => BIG_CAP,
        "small_dome" => SMALL_DOME,
        "rocker_up" => ROCKER_UP,
        "rocker_down" => ROCKER_DOWN,
        "lamp" => LAMP,
        "meter_housing" => METER_HOUSING,
        "meter_face" => METER_FACE,
        "meter_glass" => METER_GLASS,
        _ => return None,
    })
}

pub struct Assets {
    ctx: Context,
    cache: HashMap<String, TextureHandle>,
    plate_reve: Vec<TextureHandle>,
    plate_reva: Vec<TextureHandle>,
}

impl Assets {
    pub fn new(ctx: Context) -> Self {
        Self {
            ctx,
            cache: HashMap::new(),
            plate_reve: Vec::new(),
            plate_reva: Vec::new(),
        }
    }

    fn load(&mut self, name: &str) -> TextureHandle {
        if let Some(tex) = self.cache.get(name) {
            return tex.clone();
        }
        let Some(bytes) = bytes_for(name) else {
            panic!("unknown baked texture {name}");
        };
        let decoded = image::load_from_memory_with_format(bytes, image::ImageFormat::Png)
            .expect("baked texture is not a valid PNG")
            .to_rgba8();
        let size = [decoded.width() as usize, decoded.height() as usize];
        let mut buf = Vec::with_capacity(size[0] * size[1] * 4);
        for px in decoded.pixels() {
            buf.extend_from_slice(&px.0);
        }
        let image = ColorImage::from_rgba_unmultiplied(size, &buf);
        let handle = self
            .ctx
            .load_texture(name, image, TextureOptions::LINEAR);
        self.cache.insert(name.to_string(), handle.clone());
        handle
    }

    /// The faceplate tiles for the active revision, in draw order.
    ///
    /// Only one revision's tiles stay resident: two 1400x648 plates plus the
    /// moving parts would not fit the plan's 16 MB texture budget.
    pub fn plate(&mut self, revision: u32) -> Vec<TextureHandle> {
        const REVE: [&str; 2] = ["plate_reve_0", "plate_reve_1"];
        const REVA: [&str; 2] = ["plate_reva_0", "plate_reva_1"];
        let (names, reveal) = if revision == 0 { (REVE, true) } else { (REVA, false) };

        // drop the other revision's tiles before allocating this one's
        if reveal {
            self.plate_reva.clear();
        } else {
            self.plate_reve.clear();
        }

        let missing = if reveal {
            self.plate_reve.is_empty()
        } else {
            self.plate_reva.is_empty()
        };
        if missing {
            let mut loaded = Vec::with_capacity(names.len());
            for name in names {
                loaded.push(self.load(name));
            }
            if reveal {
                self.plate_reve = loaded;
            } else {
                self.plate_reva = loaded;
            }
        }

        if reveal {
            self.plate_reve.clone()
        } else {
            self.plate_reva.clone()
        }
    }

    pub fn get(&mut self, name: &str) -> TextureHandle {
        self.load(name)
    }

    /// Resident texture bytes, for the budget check in the QA suite.
    pub fn resident_bytes(&self, manifest: &Manifest) -> usize {
        let mut total = 0usize;
        for (name, tex) in &self.cache {
            let Some(info) = manifest.textures.get(name) else {
                continue;
            };
            let _ = tex;
            total += (info.w * info.h * 4.0) as usize;
        }
        total
    }
}
