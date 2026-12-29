//! pa-dsp: the PowerAnalyzer signal engine. Same code natively (desktop, CLI) and as WebAssembly (the web app
//! served from the unit's SD card). std only, no threads, no I/O.
//!
//! Owner rules built in:
//! - Raw samples first: every figure is cut from the raw 400 kSPS record. Reduced rates are views of it.
//! - A fix never hides the error: lost, dropped and blanked samples are counted and passed on as gaps,
//!   never filled, held or averaged over.

#![forbid(unsafe_code)]

pub mod convert;
pub mod devswap;
pub mod pair;
mod edge;
mod join;
mod kick;
mod lift;
mod lowmid;
mod swap;
mod order;
mod slope;
pub mod reduce;
pub mod start;
pub mod stats;
pub mod integrate;
pub mod envelope;
pub mod fft;
pub mod spectrum;
pub mod formula;
pub mod measure;
pub mod logic;

pub use convert::{Cal, Converter};
pub use envelope::Envelope;
pub use integrate::Integrator;
pub use pair::{Pairer, Point};
pub use reduce::{Agg, AvgMode, Block, Reducer};
pub use stats::{Stats, Sum};

/// Per-channel user rate: 400 kSPS from the unit.
pub const SPS_CHANNEL: u32 = 400_000;
/// Rates offered for live view and recording (owner 12-20: 400 kSPS to 10 SPS).
pub const RATES: [u32; 6] = [400_000, 100_000, 10_000, 1_000, 100, 10];
