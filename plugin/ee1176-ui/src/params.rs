//! Parameter model for the EE-1176 faceplate.
//!
//! The parameter set is frozen: 13 parameters, the same ids, ranges and
//! meanings the iPlug2 build already uses. The UI never talks to the DSP
//! directly - a host implements [`ParamBridge`] and the faceplate reads and
//! writes through it.

use serde::{Deserialize, Serialize};

/// Every parameter the faceplate can show or edit.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Hash, Serialize, Deserialize)]
#[repr(u32)]
pub enum ParamId {
    Input = 0,
    Output = 1,
    Attack = 2,
    Release = 3,
    Ratio = 4,
    Mix = 5,
    AllButtonsIn = 6,
    Oversampling = 7,
    Revision = 8,
    Headroom = 9,
    SidechainTilt = 10,
    ColorBox = 11,
    MeterMode = 12,
}

impl ParamId {
    /// All 13 parameters, in panel order. Used by the layout invariant test.
    pub const ALL: [ParamId; 13] = [
        ParamId::Input,
        ParamId::Output,
        ParamId::Attack,
        ParamId::Release,
        ParamId::Ratio,
        ParamId::Mix,
        ParamId::AllButtonsIn,
        ParamId::Oversampling,
        ParamId::Revision,
        ParamId::Headroom,
        ParamId::SidechainTilt,
        ParamId::ColorBox,
        ParamId::MeterMode,
    ];

    pub const fn index(self) -> usize {
        self as usize
    }

    pub const fn name(self) -> &'static str {
        match self {
            ParamId::Input => "Input",
            ParamId::Output => "Output",
            ParamId::Attack => "Attack",
            ParamId::Release => "Release",
            ParamId::Ratio => "Ratio",
            ParamId::Mix => "Mix",
            ParamId::AllButtonsIn => "AllButtonsIn",
            ParamId::Oversampling => "Oversampling",
            ParamId::Revision => "Revision",
            ParamId::Headroom => "Headroom",
            ParamId::SidechainTilt => "SidechainTilt",
            ParamId::ColorBox => "ColorBox",
            ParamId::MeterMode => "MeterMode",
        }
    }
}

/// How a parameter is stored by the host.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum ParamKind {
    /// Continuous value in `min..=max`.
    Float { min: f32, max: f32 },
    /// Stepped value; the host stores the index.
    Enum { labels: &'static [&'static str] },
    /// Boolean; the host stores 0 or 1.
    Bool,
}

impl ParamKind {
    pub const fn enum_len(&self) -> usize {
        match self {
            ParamKind::Enum { labels } => labels.len(),
            _ => 0,
        }
    }
}

pub const RATIO_LABELS: &[&str] = &["4:1", "8:1", "12:1", "20:1"];
pub const OVERSAMPLING_LABELS: &[&str] = &["1x", "2x", "4x"];
pub const REVISION_LABELS: &[&str] = &["Rev E", "Rev A"];
pub const METER_MODE_LABELS: &[&str] = &["GR", "+8", "+4", "Off"];

/// The static description of every parameter.
pub fn spec(id: ParamId) -> ParamKind {
    match id {
        ParamId::Input => ParamKind::Float { min: -20.0, max: 40.0 },
        ParamId::Output => ParamKind::Float { min: -40.0, max: 20.0 },
        ParamId::Attack => ParamKind::Float { min: 0.0, max: 1.0 },
        ParamId::Release => ParamKind::Float { min: 0.0, max: 1.0 },
        ParamId::Ratio => ParamKind::Enum { labels: RATIO_LABELS },
        ParamId::Mix => ParamKind::Float { min: 0.0, max: 100.0 },
        ParamId::AllButtonsIn => ParamKind::Bool,
        ParamId::Oversampling => ParamKind::Enum { labels: OVERSAMPLING_LABELS },
        ParamId::Revision => ParamKind::Enum { labels: REVISION_LABELS },
        ParamId::Headroom => ParamKind::Float { min: 0.0, max: 1.0 },
        ParamId::SidechainTilt => ParamKind::Float { min: 0.0, max: 1.0 },
        ParamId::ColorBox => ParamKind::Bool,
        ParamId::MeterMode => ParamKind::Enum { labels: METER_MODE_LABELS },
    }
}

/// Host-side parameter access.
///
/// Implementations must be safe to call from the UI thread and should be
/// lock-free; the audio thread reads the same values through its own path.
pub trait ParamBridge {
    /// Raw host value: dB for gains, 0..1 for the timing knobs, the index
    /// for enums, 0/1 for booleans.
    fn value(&self, id: ParamId) -> f32;
    /// Write a raw host value back.
    fn set_value(&mut self, id: ParamId, value: f32);
}

/// A parameter value expressed as 0..1, the unit the faceplate works in.
pub fn normalise(id: ParamId, value: f32) -> f32 {
    match spec(id) {
        ParamKind::Float { min, max } => {
            if (max - min).abs() < f32::EPSILON {
                0.0
            } else {
                ((value - min) / (max - min)).clamp(0.0, 1.0)
            }
        }
        ParamKind::Enum { labels } => {
            let n = labels.len().max(2) as f32;
            (value.clamp(0.0, n - 1.0)) / (n - 1.0)
        }
        ParamKind::Bool => {
            if value >= 0.5 {
                1.0
            } else {
                0.0
            }
        }
    }
}

/// Inverse of [`normalise`]. Enums snap to the nearest step.
pub fn denormalise(id: ParamId, norm: f32) -> f32 {
    let norm = norm.clamp(0.0, 1.0);
    match spec(id) {
        ParamKind::Float { min, max } => min + (max - min) * norm,
        ParamKind::Enum { labels } => {
            let n = labels.len().max(2) as f32;
            (norm * (n - 1.0)).round().clamp(0.0, n - 1.0)
        }
        ParamKind::Bool => {
            if norm >= 0.5 {
                1.0
            } else {
                0.0
            }
        }
    }
}

// ---------------------------------------------------------------------------
// timing laws - mirrors plugin/Ee1176/ui/DesignSystem.h namespace time
// ---------------------------------------------------------------------------
pub const ATTACK_SLOW_SEC: f64 = 800.0e-6;
pub const ATTACK_FAST_SEC: f64 = 20.0e-6;
pub const RELEASE_SLOW_SEC: f64 = 2.171;
pub const RELEASE_FAST_SEC: f64 = 0.124;
pub const RELEASE_TAPER: f64 = 2.862;

pub fn attack_seconds(norm: f64) -> f64 {
    ATTACK_SLOW_SEC + (ATTACK_FAST_SEC - ATTACK_SLOW_SEC) * norm
}

pub fn release_seconds(norm: f64) -> f64 {
    RELEASE_SLOW_SEC * (-RELEASE_TAPER * norm * norm).exp()
}

/// Knob travel: 300 degrees with the open sector at the bottom.
pub const KNOB_MIN_ANGLE_DEG: f32 = -150.0;
pub const KNOB_MAX_ANGLE_DEG: f32 = 150.0;

pub fn angle_from_norm(norm: f32) -> f32 {
    KNOB_MIN_ANGLE_DEG + norm.clamp(0.0, 1.0) * (KNOB_MAX_ANGLE_DEG - KNOB_MIN_ANGLE_DEG)
}

/// The number printed on the INPUT / OUTPUT scale ring at the current
/// position. The ring counts attenuation, 48 at the far left down to 0.
pub fn ring_attenuation(norm: f32) -> f32 {
    (48.0 * (1.0 - norm.clamp(0.0, 1.0))).round()
}

/// Human readable value for tooltips and the drag readout.
pub fn format_value(id: ParamId, value: f32) -> String {
    match id {
        ParamId::Input | ParamId::Output => {
            let ring = ring_attenuation(normalise(id, value));
            format!("{ring:.0} (감쇠)   {:+.1} dB", value)
        }
        ParamId::Attack => format!("{:.2} ms", attack_seconds(value as f64) * 1000.0),
        ParamId::Release => format!("{:.2} s", release_seconds(value as f64)),
        ParamId::Ratio => RATIO_LABELS[value.clamp(0.0, 3.0) as usize].to_string(),
        ParamId::Mix => format!("{value:.0} %"),
        ParamId::AllButtonsIn | ParamId::ColorBox => {
            if value >= 0.5 {
                "On".to_string()
            } else {
                "Off".to_string()
            }
        }
        ParamId::Oversampling => OVERSAMPLING_LABELS[value.clamp(0.0, 2.0) as usize].to_string(),
        ParamId::Revision => REVISION_LABELS[value.clamp(0.0, 1.0) as usize].to_string(),
        ParamId::Headroom | ParamId::SidechainTilt => format!("{value:.2}"),
        ParamId::MeterMode => METER_MODE_LABELS[value.clamp(0.0, 3.0) as usize].to_string(),
    }
}

/// Default values, matching the plugin's defaults.
pub fn default_value(id: ParamId) -> f32 {
    match id {
        ParamId::Input => 0.0,
        ParamId::Output => 0.0,
        ParamId::Attack => 0.5,
        ParamId::Release => 0.5,
        ParamId::Ratio => 0.0,
        ParamId::Mix => 100.0,
        ParamId::AllButtonsIn => 0.0,
        ParamId::Oversampling => 1.0,
        ParamId::Revision => 0.0,
        ParamId::Headroom => 0.5,
        ParamId::SidechainTilt => 0.0,
        ParamId::ColorBox => 0.0,
        ParamId::MeterMode => 0.0,
    }
}

/// A plain in-memory bridge, used by the preview binary and by tests.
#[derive(Clone, Debug)]
pub struct MemoryBridge {
    pub values: [f32; 13],
}

impl Default for MemoryBridge {
    fn default() -> Self {
        let mut values = [0.0; 13];
        for id in ParamId::ALL {
            values[id.index()] = default_value(id);
        }
        Self { values }
    }
}

impl ParamBridge for MemoryBridge {
    fn value(&self, id: ParamId) -> f32 {
        self.values[id.index()]
    }
    fn set_value(&mut self, id: ParamId, value: f32) {
        self.values[id.index()] = value;
    }
}
