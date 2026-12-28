// The built-in battery types: one cell, volts at 0, 5 ... 100 % charge, each a typical curve from the source named
// beside it. Graph points were read off the published figure (about 0.01 to 0.02 V). The device build writes them to
// BATT.TXT on the card (scripts/pack-device.mjs): the app and the unit's own screen read that file. Only where there is
// no card (desktop, demo) does the app use this copy.
import { grid, fromSoc, fromDrawn, type BattType } from './battmath.ts';

// In a function so the app on the unit, which reads the card, leaves all of it out of its script.
function builtin(): BattType[] {
  // NMC: Zhang et al., Energies 2016, 9, 900 (mdpi.com/1996-1073/9/11/900), LiNMCO open-circuit model
  // V = a + b(-ln s)^m + c s + d e^(n(s-1)); s is held at 0.001 at empty, where the model has no value.
  const nmc = grid(p => { const s = Math.max(0.001, p / 100); return 3.5 - 0.0334 * Math.pow(-Math.log(s), 1.403) - 0.106 * s + 0.7399 * Math.exp(2 * (s - 1)); });
  // NCA: Panasonic NCR18650B datasheet (files.batteryjunction.com/frontend/files/Panasonic-NCR18650B.pdf), 0.2C discharge at 25 C.
  const nca = fromDrawn([[0, 4.15], [100, 4.06], [500, 3.93], [1000, 3.79], [1500, 3.65], [2000, 3.545], [2500, 3.44], [2800, 3.35], [3000, 3.27], [3200, 3.13], [3300, 3.0], [3350, 2.85], [3390, 2.5]]);
  // LiPo: Birkl et al., J. Electrochem. Soc. 162 (2015) A2271, figure 10d, Kokam 740 mAh pouch cell, discharge OCV at 20 C
  // (research-repository.st-andrews.ac.uk/bitstream/10023/9383). Below 2.5 % and above 97 % extrapolated.
  const lipo = fromSoc([[0, 3.0], [2.5, 3.2], [6, 3.37], [8.5, 3.46], [11, 3.5], [17, 3.56], [22, 3.64], [28, 3.71], [33, 3.745], [39, 3.775], [48, 3.79], [59, 3.83], [65, 3.85], [75, 3.9], [85, 4.0], [95, 4.1], [97, 4.13], [100, 4.17]]);
  // LFP: Andersson and Collin, Chalmers MSc thesis, "Parameterization of a 14.5 Ah LiFePO4-battery cell", figure 6.7,
  // open-circuit voltage at 23 C (webfiles.portal.chalmers.se/et/MSc/Andersson&CollinMSc.pdf).
  const lfp = fromSoc([[0, 2.76], [1, 2.88], [3, 3.03], [5, 3.14], [7, 3.2], [10, 3.215], [20, 3.26], [30, 3.285], [40, 3.3], [50, 3.3], [60, 3.315], [70, 3.33], [80, 3.34], [90, 3.34], [98, 3.345], [100, 3.53]]);
  // LTO: AIMS Energy 8(5) 721 (2020), figure 4, 40 Ah LTO/NMC cell, C/40 discharge at 20 C
  // (aimspress.com/aimspress-data/aimse/2020/5/PDF/energy-08-05-721.pdf).
  const lto = fromDrawn([[0, 2.56], [2, 2.5], [5, 2.44], [8, 2.38], [10, 2.34], [15, 2.26], [20, 2.22], [25, 2.19], [30, 2.16], [35, 2.13], [40, 2.09], [41.5, 2.05], [42.5, 1.97], [43, 1.75], [43.2, 1.5]]);
  // NiMH: Panasonic BK-3MCC datasheet (peak-system.com mirror), 400 mA discharge of the 2000 mAh AA cell at 25 C.
  const nimh = fromDrawn([[0, 1.43], [200, 1.317], [400, 1.283], [600, 1.278], [1000, 1.268], [1200, 1.262], [1400, 1.248], [1600, 1.23], [1700, 1.212], [1800, 1.177], [1850, 1.14], [1900, 1.08], [1920, 1.0]]);
  // Alkaline: Energizer EN91 datasheet (files.batteryjunction.com/frontend/files/EN91.pdf), AA, 100 mA 1 h/day, 21 C.
  const alkaline = fromDrawn([[0, 1.5], [1.7, 1.42], [3.2, 1.38], [7, 1.31], [10.3, 1.26], [14, 1.22], [17.4, 1.17], [19.8, 1.13], [21, 1.085], [21.8, 1.03], [22.7, 0.955], [23.5, 0.8]]);
  // CR2032: Panasonic CR2032 datasheet (energy.panasonic.com/dam/master/pdf/en/datasheet/lithium/CR2032_Datasheet_EN.pdf),
  // 15 kohm load at 20 C.
  const cr2032 = fromDrawn([[0, 2.975], [200, 2.96], [400, 2.945], [600, 2.93], [700, 2.92], [800, 2.89], [900, 2.855], [1000, 2.76], [1050, 2.7], [1100, 2.6], [1130, 2.45], [1150, 2.05]]);
  // Lead-acid: Battery University BU-903 table 3 (batteryuniversity.com/article/bu-903-how-to-measure-state-of-charge),
  // 2 V cell of a starter battery at rest, 26 C.
  const lead = fromSoc([[0, 1.98], [25, 2.01], [50, 2.04], [75, 2.08], [100, 2.1]]);

  return [
    { id: 'nmc', name: 'NMC (NCM)', curve: nmc, capAh: 2.5, res: 0.03, cut: 3.0 },
    { id: 'nca', name: 'NCA', curve: nca, capAh: 3.35, res: 0.05, cut: 2.8 },
    { id: 'lipo', name: 'LiPo', curve: lipo, capAh: 0.74, res: 0.1, cut: 3.0 },
    { id: 'lfp', name: 'LFP', curve: lfp, capAh: 1.5, res: 0.03, cut: 2.8 },
    { id: 'lto', name: 'LTO', curve: lto, capAh: 1.3, res: 0.005, cut: 1.8 },
    { id: 'nimh', name: 'NiMH', curve: nimh, capAh: 2.0, res: 0.025, cut: 1.0 },
    { id: 'alkaline', name: 'Alkaline', curve: alkaline, capAh: 2.5, res: 0.15, cut: 0.9 },
    { id: 'cr2032', name: 'CR2032', curve: cr2032, capAh: 0.225, res: 15, cut: 2.1 },
    { id: 'lead', name: 'Lead-acid', curve: lead, capAh: 7, res: 0.03, cut: 1.9 },
  ];
}
export const TYPES: BattType[] = /* @__PURE__ */ builtin();
