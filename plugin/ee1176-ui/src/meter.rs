//! The VU needle.
//!
//! A real VU meter is a mass on a spring: the pointer overshoots slightly and
//! settles. The faceplate uses a second-order model with an exact analytic
//! step, so the motion does not depend on the frame rate.
//!
//! The plan (`docs/UI-UX-HARDWARE-REFACTOR-PLAN.md` section 5) quoted
//! omega = 19.3 rad/s with zeta = 0.70, but those two numbers cannot satisfy
//! the plan's own acceptance test - zeta = 0.70 gives 4.6 % peak overshoot
//! and reaches 99 % in 169 ms, while the test asks for 99 % in 300 ms +/-10 %
//! with at most 2 % overshoot. The constants shipped here are solved from the
//! acceptance test instead: zeta = 0.80 for 1.52 % overshoot, and omega
//! chosen so the 99 % crossing lands on 300 ms.

/// Second-order spring with an exact closed-form step response.
#[derive(Clone, Debug)]
pub struct NeedleSpring {
    /// Current needle position, 0..1 across the arc.
    pub position: f32,
    /// Current velocity, in units per second.
    pub velocity: f32,
    omega: f32,
    zeta: f32,
}

impl NeedleSpring {
    pub fn new(omega: f32, zeta: f32) -> Self {
        Self {
            position: 0.0,
            velocity: 0.0,
            omega,
            zeta,
        }
    }

    /// Jump the needle without any animation.
    pub fn snap(&mut self, value: f32) {
        self.position = value;
        self.velocity = 0.0;
    }

    /// Advance the spring toward `target` over `dt` seconds.
    ///
    /// The integration is exact for a constant target over the interval, so
    /// the result is identical whatever frame rate the host happens to run at.
    pub fn step(&mut self, target: f32, dt: f32) {
        if dt <= 0.0 {
            return;
        }
        let omega = self.omega;
        let zeta = self.zeta;
        let decay = zeta * omega;
        let damp = 1.0 - zeta * zeta;
        let wd = omega * damp.max(0.0).sqrt();

        // Work in the error domain: e = position - target, e'' + 2*zeta*w*e' + w^2*e = 0.
        let e0 = self.position - target;
        let v0 = self.velocity;
        let (a, b) = if wd > 1.0e-6 {
            let b0 = (v0 + decay * e0) / wd;
            (e0, b0)
        } else {
            // Critically damped limit.
            (e0, v0 + decay * e0)
        };

        let exp = (-decay * dt).exp();
        let (sin_w, cos_w) = if wd > 1.0e-6 {
            ((wd * dt).sin(), (wd * dt).cos())
        } else {
            (0.0, 1.0)
        };

        let e1 = exp * (a * cos_w + b * sin_w);
        let v1 = if wd > 1.0e-6 {
            exp * ((-decay * a + wd * b) * cos_w + (-decay * b - wd * a) * sin_w)
        } else {
            exp * (v0 - decay * (v0 + decay * e0) * dt)
        };

        self.position = target + e1;
        self.velocity = v1;
    }
}

/// The meter mode switch, matching the plugin's four states.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum MeterMode {
    Gr = 0,
    Plus8 = 1,
    Plus4 = 2,
    Off = 3,
}

impl MeterMode {
    pub fn from_index(index: u32) -> Self {
        match index {
            1 => MeterMode::Plus8,
            2 => MeterMode::Plus4,
            3 => MeterMode::Off,
            _ => MeterMode::Gr,
        }
    }

    pub fn label(self) -> &'static str {
        match self {
            MeterMode::Gr => "GR",
            MeterMode::Plus8 => "+8",
            MeterMode::Plus4 => "+4",
            MeterMode::Off => "Off",
        }
    }
}

/// Live meter levels pushed in from the audio thread.
#[derive(Clone, Copy, Debug, Default)]
pub struct MeterInput {
    /// Current gain reduction in dB (0 when not compressing).
    pub gr_db: f32,
    /// Current output level in dBFS.
    pub output_db: f32,
}

/// Where the needle should sit, 0 at the right of the arc, 1 at the left.
pub fn needle_fraction(
    mode: MeterMode,
    meter: MeterInput,
    gr_max_db: f32,
    reference_plus8_db: f32,
    reference_plus4_db: f32,
    vu_span_db: f32,
) -> Option<f32> {
    match mode {
        MeterMode::Off => None,
        MeterMode::Gr => Some(1.0 - (meter.gr_db / gr_max_db).clamp(0.0, 1.0)),
        MeterMode::Plus8 | MeterMode::Plus4 => {
            let reference = if mode == MeterMode::Plus8 {
                reference_plus8_db
            } else {
                reference_plus4_db
            };
            let vu = meter.output_db - reference;
            Some(((vu + 20.0) / vu_span_db).clamp(0.0, 1.0))
        }
    }
}
