//! LOW to MID and back while OUT+ stands still: the charge that goes over the change, from tables.
//!
//! LOW to MID: LOW's shunt goes out of the path, its voltage drop flows through MID into the capacitor on OUT+, up to 40 mA for 0.1 ms, and
//! the loop swings once behind it. How much follows from LOW's current before the change, and from OUT+ where nothing is connected.
//! MID to LOW: the drop comes back into the path, so LOW starts near nothing and reaches the load in 0.25 ms. What it lacks is a share of
//! the current before. Neither amount looks at a sample behind the change, so what a load does there stays whole.
//!
//! Fitted on 512 changes of 12-29, 3.3 to 15 V. On 254 of two other records the peak of the first 0.12 ms went from 17 to 0.6 mA with a
//! load and from 3.8 to 0.2 without, and LOW behind the way back from 72 to 8 uA rms.
//!
//! Only for a unit that tells its relays: before 12-27 it changed over another way. Not when OUT+ does not come up the way the table has it:
//! a heavy load holds it down. Not in a move of the output. The unit marks one when a load lifts OUT+ too, so OUT+ decides: it was still
//! before, it is back behind the change, and no start of a move is near.

use crate::order::Parts;
use crate::pair::{Point, POINT};
use std::collections::VecDeque;

/// Points of the way up, 0.7 ms: one cell each up to `FINE`, then one for 8. Points of the way back, 0.4 ms.
const N: usize = 280;
const FINE: usize = 48;
const CELLS: usize = FINE + (N - FINE) / 8;
const BACK: usize = 160;
/// With a load the table of the way up holds for so many points.
const ALONE: usize = 56;
/// MID runs out at its lower end while the loop swings back, for at least so many readings, and reads again somewhere in here, 0.25 us.
const OUT: u32 = 16;
const LOAD_LOW: f64 = 100.0;
const AGAIN: std::ops::Range<u64> = 400..2700;
/// Points of the swing from there on. Its first `EDGE`, 0.25 us, is the edge itself: MID is on its way up from below the range and tells
/// nothing, the line over it ends behind it.
const LONG: usize = 132;
const EDGE: u64 = 12;
/// Points before the change that stay as measured: 1 ms.
const BEFORE: u64 = 400;
/// Both shapes with a load in uA, for every single reading: by the time since the first reading of MID, and since it reads again; us. By
/// `LOADS` in LOW. Points of 2.5 us were too coarse: the current falls by 0.4 mA in 1 us. Fitted on 707 changes, 3.3 to 5 V; on 114 of another
/// record the largest single reading left is 0.5 mA, of 33.
const LOADS: [f64; 5] = [200., 250., 310., 400., 520.];
const UP_AT: [(f64, usize); 2] = [(1.0, 60), (5.0, 80)];
const SWING_AT: [(f64, usize); 2] = [(1.0, 40), (10.0, 69)];
/// Their size at 3.3, 4 and 5 V.
const TALL_AT: [f64; 3] = [3.3, 4.0, 5.0];
const UP_TALL: [f64; 3] = [0.988, 1.009, 1.037];
const SWING_TALL: [f64; 3] = [0.932, 1.003, 1.122];
#[rustfmt::skip]
const UPS: [[f64; 80]; 5] = [
    [19038., 18483., 17956., 17471., 17001., 16533., 16083., 15646., 15208., 14796., 14388., 14015., 13621., 13233., 12849., 12494., 12149., 11802., 11455., 11115., 10783., 10462., 10150., 9844., 9542., 9245., 8955., 8672., 8395., 8124., 7855., 7596., 7344., 7096., 6845., 6604., 6360., 6122., 5901., 5682., 5462., 5254., 5049., 4849., 4650., 4452., 4248., 4058., 3873., 3685., 3521., 3342., 3164., 2997., 2834., 2677., 2521., 2364., 2207., 2059., 1915., 1231., 608., 34., -489., -958., -1312., -1475., -1545., -1181., -284., 83., 0., 0., 0., 0., 0., 0., 0., 0.],
    [22259., 21634., 21062., 20506., 19964., 19438., 18925., 18427., 17932., 17463., 17006., 16584., 16134., 15699., 15263., 14855., 14461., 14067., 13677., 13301., 12927., 12558., 12201., 11857., 11517., 11187., 10857., 10531., 10215., 9909., 9610., 9323., 9034., 8745., 8458., 8189., 7922., 7667., 7407., 7149., 6897., 6662., 6431., 6206., 5979., 5751., 5520., 5307., 5101., 4902., 4704., 4500., 4294., 4106., 3926., 3748., 3566., 3387., 3212., 3046., 2896., 2163., 1486., 808., 191., -323., -760., -1085., -1333., -1291., -915., -562., -141., 41., 0., 0., 0., 0., 0., 0.],
    [26125., 25416., 24790., 24149., 23519., 22925., 22336., 21765., 21201., 20664., 20148., 19667., 19150., 18658., 18159., 17688., 17235., 16786., 16344., 15924., 15499., 15074., 14663., 14272., 13887., 13518., 13139., 12762., 12399., 12052., 11716., 11395., 11062., 10724., 10393., 10091., 9796., 9521., 9215., 8910., 8618., 8351., 8090., 7835., 7573., 7309., 7046., 6805., 6574., 6362., 6123., 5890., 5649., 5437., 5236., 5033., 4820., 4614., 4417., 4230., 4074., 3281., 2540., 1737., 1008., 438., -97., -617., -1078., -1423., -1673., -1335., -310., 91., 0., 0., 0., 0., 0., 0.],
    [34049., 33143., 32333., 31601., 30864., 30134., 29381., 28649., 27933., 27266., 26628., 26018., 25400., 24780., 24147., 23551., 22990., 22450., 21888., 21342., 20794., 20277., 19774., 19286., 18794., 18305., 17838., 17387., 16942., 16512., 16087., 15669., 15249., 14831., 14407., 14023., 13634., 13310., 12917., 12556., 12202., 11867., 11537., 11213., 10890., 10571., 10237., 9912., 9597., 9351., 9048., 8752., 8453., 8212., 7972., 7712., 7445., 7190., 6937., 6689., 6454., 5320., 4304., 3376., 2547., 1800., 1111., 476., -90., -599., -1062., -1451., -1794., -1466., -340., 100., 0., 0., 0., 0.],
    [42397., 41228., 40177., 39415., 38487., 37619., 36658., 35772., 34924., 34178., 33406., 32604., 31822., 31105., 30334., 29639., 28986., 28312., 27609., 26955., 26300., 25685., 25117., 24523., 23932., 23358., 22765., 22214., 21664., 21127., 20602., 20145., 19614., 19122., 18613., 18165., 17717., 17322., 16823., 16349., 15904., 15524., 15127., 14734., 14325., 13929., 13534., 13175., 12800., 12503., 12125., 11749., 11363., 11083., 10791., 10490., 10118., 9820., 9528., 9264., 8967., 7645., 6429., 5307., 4270., 3336., 2505., 1752., 1072., 446., -124., -633., -1095., -1503., -1764., -1842., -1930., -1472., -437., -0.],
];
#[rustfmt::skip]
const SWINGS: [[f64; 69]; 5] = [
    [1823., 5271., 5937., 6007., 5656., 5101., 4544., 4046., 3680., 3424., 3281., 3197., 3155., 3146., 3140., 3131., 3117., 3091., 3054., 3010., 2964., 2912., 2855., 2798., 2743., 2688., 2632., 2578., 2526., 2474., 2422., 2371., 2321., 2269., 2218., 2168., 2118., 2072., 2024., 1975., 1931., 1491., 1115., 797., 541., 347., 207., 108., 45., 5., -17., -28., -33., -32., -30., -28., -27., -24., -20., -16., -13., -12., -11., -9., -8., -6., -4., -2., -0.],
    [1952., 5798., 6730., 6798., 6503., 5929., 5362., 4850., 4455., 4171., 4001., 3903., 3854., 3834., 3824., 3812., 3793., 3763., 3724., 3676., 3621., 3558., 3494., 3430., 3366., 3302., 3239., 3177., 3116., 3055., 2996., 2937., 2877., 2816., 2756., 2696., 2636., 2578., 2522., 2471., 2418., 1896., 1436., 1044., 731., 488., 308., 179., 92., 36., 3., -17., -25., -26., -24., -21., -18., -16., -13., -8., -5., -4., -2., 1., 4., 6., 8., 9., 11.],
    [2285., 6543., 7690., 7780., 7580., 7009., 6452., 5926., 5449., 5099., 4916., 4859., 4751., 4690., 4640., 4608., 4596., 4563., 4519., 4465., 4403., 4336., 4266., 4193., 4120., 4046., 3971., 3895., 3836., 3795., 3758., 3698., 3627., 3548., 3458., 3386., 3327., 3278., 3216., 3156., 3093., 2476., 1884., 1391., 992., 684., 451., 281., 159., 77., 26., -5., -18., -21., -20., -18., -15., -13., -11., -6., -3., -2., 2., 7., 10., 14., 16., 18., 19.],
    [2922., 7481., 8635., 8901., 8590., 7975., 7396., 6837., 6323., 6015., 5827., 5732., 5651., 5616., 5585., 5567., 5556., 5527., 5488., 5436., 5371., 5294., 5218., 5141., 5059., 4972., 4882., 4787., 4703., 4624., 4549., 4474., 4399., 4325., 4250., 4170., 4099., 4033., 3970., 3908., 3812., 3097., 2418., 1829., 1338., 942., 639., 412., 243., 124., 49., 2., -26., -40., -48., -52., -53., -54., -53., -50., -46., -44., -39., -31., -25., -21., -16., -10., -5.],
    [2116., 6781., 8927., 9201., 9420., 9220., 8646., 7924., 7365., 6970., 6750., 6602., 6497., 6440., 6403., 6386., 6359., 6325., 6274., 6212., 6135., 6045., 5948., 5854., 5758., 5659., 5556., 5460., 5363., 5268., 5176., 5081., 4982., 4882., 4785., 4689., 4596., 4505., 4418., 4338., 4246., 3380., 2589., 1902., 1352., 923., 599., 357., 186., 74., 0., -44., -69., -80., -82., -76., -68., -58., -50., -44., -40., -33., -25., -17., -12., -5., -1., 0., -2.],
];
/// LOW ahead of the change, uA, and OUT+, V, of the rows. Under `LEAST` V MID is on its floor.
const LOW: [f64; 6] = [0., 200., 250., 310., 415., 520.];
const VOLTS: [f64; 6] = [3.3, 4., 5., 8., 12., 15.];
const LEAST: f64 = 3.0;
/// LOW's current it holds for, uA, and the points that give it.
const FROM_LOW: std::ops::Range<f64> = -15.0..620.0;
const LAST: usize = 6;
/// LOW or MID must have lasted this long, points.
const HELD: u64 = 40;
/// OUT+ comes up by at least this share of the table, where that is over `SEEN` mV. Points for it: from the change, and before it.
const SHARE_UP: f64 = 0.5;
const SEEN: f64 = 6.0;
/// Up by this share of a table value of at least so many mV: the change itself, whatever OUT+ did before it.
const SURE: (std::ops::Range<f64>, f64) = (0.7..1.4, 10.0);
const RISE_AT: std::ops::Range<u64> = 6..30;
const REST: u64 = 26;
/// Still: OUT+ this long before the change, and behind it, is as just before it within so much, V. And the points to a start of a move.
const STILL: (std::ops::Range<u64>, f64) = (100..200, 3e-3);
const BACK_AT: (u64, f64) = (40, 5e-3);
const START: u64 = 1200;
/// Range set by hand: LOW or MID may also be read by the other amplifier near its ends, the shunt stays. Not from here on, uA.
const ENDS: std::ops::Range<f64> = -11.0..540.0;
/// And LOW must start under this share of the current then.
const LOW_START: f64 = 0.5;
/// The way back: else nothing is added. LOW gets to at least this share of MID's level at the end. With nothing connected MID may show a level that is none.
const LOW_END: f64 = 0.5;
const END_AT: std::ops::Range<u64> = 110..160;
/// MID ahead of the way back: the wave of lift.rs comes after `TO`. As steady as MID's noise, in A; the level in uA.
const FROM: u64 = 170;
const TO: u64 = 80;
const STEADY: f64 = 0.10e-3;
const LEVEL: std::ops::Range<f64> = -50.0..700.0;
const AT_LEVEL: [f64; 3] = [90., 140., 180.];
/// Middle of the swing behind the way up, points, by LOW from the second row on: with more current it comes later.
const SWING: [f64; 5] = [143., 172., 180., 211., 229.];
const VOLTS_KEPT: usize = 2300;
/// uA per cell, nothing connected, by OUT+.
#[rustfmt::skip]
const NONE: [[f64; CELLS]; 6] = [
    [5373., 4925., 4477., 4029., 3581., 3133., 2721., 2318., 1950., 1564., 1238., 876., 578., 296., 5., -235., -448., -683., -859., -1058., -1210., -2., -1., -2., -3., -4., -4., -5., -6., -7., -7., -8., -9., -9., -10., -10., -11., -11., -12., -13., -13., -14., -15., -15., -16., -17., 147., 258., -349., -140., -57., -9., -1., 12., 9., 24., 11., -11., -19., -3., 9., 0., -4., 13., -4., -1., 2., 1., -14., 4., 4., 2., -4., -3., -8., -8., -2.],
    [5666., 5191., 4716., 4241., 3766., 3291., 2825., 2481., 2062., 1735., 1365., 1024., 716., 395., 141., -158., -388., -609., -847., -1069., -1256., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 40., -112., 11., 38., 36., 22., 18., 17., 8., 6., 0., 0., -5., -16., 0., -6., 6., -3., 7., -2., -4., -7., 2., 2., -8., -21., -3., -4., -3.],
    [6448., 5937., 5426., 4915., 4404., 3893., 3349., 2903., 2508., 2070., 1738., 1338., 1011., 696., 377., 60., -226., -509., -756., -958., -1169., 0., 1., 2., 2., 3., 4., 4., 5., 6., 6., 7., 8., 9., 9., 10., 11., 12., 13., 13., 14., 15., 16., 17., 18., 19., 19., 20., 24., 268., 82., 108., 105., 82., 30., 18., -1., -3., -6., 0., -5., -7., -1., -3., -16., 3., 6., -6., -4., 4., 1., 3., -7., -2., 2., -9., -7.],
    [7205., 6618., 6031., 5444., 4857., 4270., 3672., 3236., 2721., 2261., 1855., 1479., 1048., 703., 378., 61., -290., -532., -793., -1073., -1240., 1., 2., 4., 5., 7., 8., 9., 11., 12., 13., 15., 16., 18., 19., 20., 22., 23., 24., 26., 27., 28., 30., 31., 32., 33., 35., 36., 42., 368., 757., 386., 129., -20., -70., -56., -28., -10., -2., -2., 12., 0., 6., -1., -5., 5., -10., 0., 15., 3., -8., -12., 2., 0., 0., 2., 2.],
    [7845., 7206., 6567., 5928., 5289., 4650., 4089., 3531., 3006., 2501., 2042., 1600., 1171., 801., 426., 38., -328., -605., -970., -1180., -633., 1., 3., 4., 5., 7., 8., 9., 10., 11., 12., 14., 15., 16., 17., 18., 20., 21., 22., 23., 24., 25., 27., 28., 29., 30., 32., 33., 38., 48., 1813., 460., -292., -486., -320., -40., 96., 102., 39., -10., -25., -26., -9., -7., 3., 14., 22., -8., -4., -11., -11., -2., 7., 12., 3., -11., -2.],
    [9206., 8384., 7562., 6740., 5918., 5096., 4541., 3841., 3326., 2838., 2285., 1875., 1287., 971., 563., 156., -117., -502., -854., -1101., 1., 2., 3., 4., 5., 6., 7., 8., 9., 10., 11., 12., 13., 14., 14., 15., 16., 17., 18., 19., 20., 21., 22., 23., 23., 24., 25., 26., 30., 37., 2355., 263., -937., -996., -306., 256., 383., 193., -38., -144., -114., -10., 59., 41., 7., -1., -35., -11., -5., 11., 8., 13., -3., 7., -14., -8., 6.],
];
/// uA per cell with a load, by LOW, from the second of `LOW` on.
#[rustfmt::skip]
const LOAD: [[f64; CELLS]; 5] = [
    [23098., 21930., 20762., 19594., 18426., 17258., 16162., 15063., 14075., 13107., 12206., 11333., 10506., 9733., 8996., 8273., 7622., 6979., 6374., 5795., 5261., 4749., 4221., 3773., 3345., 2888., 2510., 2111., 1783., 1407., 1078., 761., 471., 185., -100., -358., -596., -841., -1069., -1253., -998., -312., -66., -60., -54., -48., -43., -37., -11., 31., 68., 109., 151., 194., 236., 278., 318., 358., 1324., 2961., 2268., 1398., 791., 397., 177., 85., 65., 57., 63., 52., 54., 64., 73., 66., 63., 74., 76.],
    [27407., 26062., 24717., 23372., 22027., 20682., 19440., 18172., 17046., 15918., 14881., 13882., 12934., 12049., 11196., 10376., 9629., 8894., 8194., 7538., 6916., 6327., 5735., 5215., 4710., 4204., 3754., 3308., 2896., 2488., 2109., 1738., 1396., 1070., 749., 444., 169., -106., -370., -602., -623., -262., -380., -490., -592., -686., -521., -43., -19., 26., 69., 109., 149., 190., 231., 272., 312., 348., 938., 1660., 1356., 933., 1172., 2458., 1877., 1178., 651., 321., 143., 55., 21., 17., 22., 25., 29., 34., 36.],
    [32428., 30882., 29336., 27790., 26244., 24698., 23298., 21838., 20533., 19238., 18022., 16883., 15777., 14751., 13783., 12831., 11977., 11133., 10326., 9583., 8860., 8183., 7521., 6908., 6326., 5751., 5236., 4709., 4236., 3765., 3322., 2900., 2497., 2119., 1758., 1408., 1088., 775., 468., 187., -77., -335., -583., -812., -1023., -1222., -1051., -390., -33., 37., 77., 116., 156., 196., 235., 270., 309., 347., 386., 423., 464., 499., 1618., 3529., 3084., 2819., 1836., 1040., 511., 206., 48., -2., -19., -18., -16., -11., -5.],
    [41059., 39280., 37501., 35722., 33943., 32164., 30449., 28669., 27043., 25465., 23984., 22490., 21212., 19885., 18659., 17543., 16442., 15408., 14387., 13475., 12593., 11739., 10955., 10145., 9437., 8749., 8096., 7431., 6849., 6267., 5728., 5179., 4714., 4214., 3778., 3343., 2947., 2557., 2174., 1808., 1493., 1182., 864., 571., 299., 40., -210., -457., -548., 109., 142., 175., 208., 241., 274., 307., 340., 373., 406., 439., 472., 505., 538., 572., 605., 590., 2220., 3769., 4807., 3366., 2122., 1177., 579., 230., 48., -19., -40.],
    [51619., 49308., 46997., 44686., 42375., 40064., 37924., 35639., 33728., 31789., 29983., 28346., 26695., 25152., 23703., 22286., 20967., 19715., 18493., 17344., 16258., 15251., 14205., 13322., 12395., 11537., 10790., 9967., 9278., 8571., 7914., 7314., 6696., 6142., 5595., 5061., 4571., 4099., 3647., 3206., 2798., 2417., 2022., 1688., 1332., 1018., 722., 416., -657., -78., 96., 134., 171., 208., 246., 283., 320., 358., 395., 432., 470., 507., 544., 582., 619., 656., 694., 730., 756., 4142., 6135., 4515., 2778., 1469., 670., 221., 17.],
];
/// How far OUT+ comes up then, mV, by LOW.
const UP: [f64; 6] = [0.0, 10.1, 12.7, 16.1, 23.5, 27.3];
/// MID to LOW: what LOW reads less, in shares of the current before, every 4 points, by that current.
#[rustfmt::skip]
const SHARE: [[f64; BACK / 4]; 3] = [
    [-1.097, -1.214, -1.149, -1.082, -1.012, -0.949, -0.883, -0.814, -0.756, -0.690, -0.636, -0.578, -0.522, -0.473, -0.418, -0.377, -0.335, -0.292, -0.261, -0.226, -0.199, -0.171, -0.145, -0.125, -0.103, -0.087, -0.072, -0.060, -0.049, -0.038, -0.033, -0.025, -0.020, -0.015, -0.012, -0.009, -0.006, -0.003, 0.000, 0.001],
    [-1.037, -1.099, -1.037, -0.976, -0.910, -0.853, -0.792, -0.731, -0.674, -0.612, -0.561, -0.504, -0.451, -0.408, -0.356, -0.318, -0.278, -0.237, -0.208, -0.172, -0.147, -0.122, -0.098, -0.082, -0.062, -0.049, -0.037, -0.026, -0.019, -0.010, -0.005, -0.002, 0.001, 0.005, 0.005, 0.007, 0.007, 0.008, 0.009, 0.006],
    [-0.902, -0.905, -0.865, -0.819, -0.766, -0.724, -0.675, -0.627, -0.587, -0.536, -0.499, -0.455, -0.411, -0.379, -0.338, -0.309, -0.276, -0.247, -0.221, -0.194, -0.173, -0.150, -0.130, -0.115, -0.096, -0.085, -0.073, -0.061, -0.052, -0.043, -0.035, -0.029, -0.024, -0.021, -0.018, -0.013, -0.010, -0.007, -0.002, -0.000],
];

struct Change {
    t0: u64,
    up: bool,
    /// LOW's or MID's current before it, uA, and OUT+.
    amps: f64,
    volts: f64,
    /// Taken off, once known. And whether the lines of slope.rs know.
    on: Option<bool>,
    told: bool,
    stop: Option<u64>,
    /// Range set by hand, then the first samples behind the way back: sum and count, uA.
    hand: bool,
    first: (f64, u32),
    late: (f64, u32),
    /// The first reading of MID, and the one where it reads again behind its end, the last time, 0.25 us.
    began: u64,
    again: Option<u64>,
}

#[derive(Default)]
pub struct Swap {
    /// The newest samples of LOW and MID, A.
    low: VecDeque<(u64, f64)>,
    mid: VecDeque<(u64, f64)>,
    came: Option<u64>,
    range: Option<u8>,
    volts: VecDeque<(u64, f64)>,
    list: Vec<Change>,
    start: Option<u64>,
    /// By single readings, 0.25 us: the first of MID, the one where it reads again, the readings at its end in a row, and the range.
    first: u64,
    back: Option<u64>,
    out: u32,
    last: Option<u8>,
}

fn place(row: &[f64], x: f64) -> (usize, f64) {
    let k = row.iter().rposition(|r| *r <= x).unwrap_or(0).min(row.len() - 2);
    (k, ((x - row[k]) / (row[k + 1] - row[k])).max(0.0))
}

fn cell(row: &[f64; CELLS], k: f64) -> f64 {
    if k < FINE as f64 {
        return row[k.max(0.0) as usize];
    }
    // The middle of a cell of 8 points holds its value.
    let x = FINE as f64 + (k - FINE as f64 - 3.5) / 8.0;
    let a = (x.floor().max(FINE as f64) as usize).min(CELLS - 1);
    let b = (a + 1).min(CELLS - 1);
    row[a] + (row[b] - row[a]) * (x - a as f64).clamp(0.0, 1.0)
}

/// uA to take off `k` points behind the way up.
fn way_up(low: f64, volts: f64, k: usize) -> f64 {
    let (i, u) = place(&LOW, low);
    let u = u.min(1.3);
    let none = || {
        let (i, u) = place(&VOLTS, volts);
        let u = u.min(1.0);
        cell(&NONE[i], k as f64) * (1.0 - u) + cell(&NONE[i + 1], k as f64) * u
    };
    if i == 0 {
        return none() * (1.0 - u) + cell(&LOAD[0], k as f64) * u;
    }
    let at = SWING[i - 1] + (SWING[i] - SWING[i - 1]) * u;
    // Both rows with their swing where this one has it.
    let row = |i: usize| cell(&LOAD[i], if k < FINE { k as f64 } else { (k as f64 + SWING[i] - at).max(FINE as f64) });
    row(i - 1) * (1.0 - u) + row(i) * u
}

/// uA of one of the two shapes `us` behind its start.
fn shape<const N: usize>(rows: &[[f64; N]; 5], grid: &[(f64, usize); 2], tall: &[f64; 3], low: f64, volts: f64, us: f64) -> f64 {
    let (i, u) = place(&LOADS, low.max(150.0));
    let u = if low < LOADS[0] { (low.max(150.0) - LOADS[0]) / (LOADS[1] - LOADS[0]) } else { u.min(1.3) };
    let (j, w) = place(&TALL_AT, volts);
    let w = w.min(1.0);
    let first = grid[0].1 as f64 * grid[0].0;
    let x = if us < first { us / grid[0].0 } else { grid[0].1 as f64 + (us - first) / grid[1].0 };
    if x > (N - 1) as f64 {
        return 0.0;
    }
    let k = (x.max(0.0) as usize).min(N - 2);
    let z = (x - k as f64).clamp(0.0, 1.0);
    let row = |r: &[f64; N]| r[k] + (r[k + 1] - r[k]) * z;
    (row(&rows[i]) * (1.0 - u) + row(&rows[i + 1]) * u) * (tall[j] * (1.0 - w) + tall[j + 1] * w)
}

/// uA that LOW lacks `k` points behind the way back.
fn way_back(level: f64, k: usize) -> f64 {
    let (i, u) = place(&AT_LEVEL, level);
    let u = u.min(1.0);
    let q = (k / 4).min(BACK / 4 - 1);
    level * (SHARE[i][q] * (1.0 - u) + SHARE[i + 1][q] * u)
}

impl Swap {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    pub fn volt(&mut self, t: u64, v: f64) {
        if self.volts.len() == VOLTS_KEPT {
            self.volts.pop_front();
        }
        self.volts.push_back((t, v));
    }

    /// The unit starts a move of the output here.
    pub fn start(&mut self, t: u64) {
        self.start = Some(t);
    }

    fn mean(&self, from: u64, to: u64) -> Option<f64> {
        let i = self.volts.partition_point(|v| v.0 < from);
        let (s, n) = self.volts.range(i..).take_while(|v| v.0 < to).fold((0.0, 0u32), |(s, n), v| (s + v.1, n + 1));
        (n >= 6).then(|| s / n as f64)
    }

    /// Every single reading of the current, as it comes. `end`: at the lower end of the range.
    pub fn reading(&mut self, at: u64, range: u8, end: bool) {
        if self.last.replace(range) != Some(range) {
            (self.first, self.back, self.out) = (at, None, 0);
        }
        if range != 1 {
            return;
        }
        if end {
            self.out += 1;
        } else {
            if self.out >= OUT {
                self.back = Some(at);
            }
            self.out = 0;
        }
    }

    /// Every current slot, A as calibrated; no value when the sample has none. `known`: a unit that changes over the way the tables have it.
    pub fn current(&mut self, t: u64, range: u8, amps: Option<f64>, known: bool, hand: bool) {
        let Some(x) = amps else {
            if self.range != Some(range) {
                self.stop(t);
            }
            return;
        };
        let was = self.range.replace(range);
        if was != Some(range) {
            self.stop(t);
            let lasted = self.came.replace(t).unwrap_or(t);
            if known {
                let new = match (was, range) {
                    (Some(0), 1) => self.go_up(lasted),
                    (Some(1), 0) => self.go_back(lasted),
                    _ => None,
                };
                self.list.extend(new.filter(|c| !hand || !c.up || ENDS.contains(&c.amps)).map(|c| Change { hand, ..c }));
            }
            self.low.clear();
            self.mid.clear();
        }
        if let Some(c) = self.list.last_mut().filter(|c| c.hand && !c.up && range == 0 && t < c.t0 + 12) {
            c.first = (c.first.0 + x * 1e6, c.first.1 + 1);
        }
        if let Some(c) = self.list.last_mut().filter(|c| !c.up && range == 0 && t >= c.t0 + END_AT.start && t < c.t0 + END_AT.end) {
            c.late = (c.late.0 + x * 1e6, c.late.1 + 1);
        }
        let back = self.back;
        if let Some(c) = self.list.last_mut().filter(|c| c.up && range == 1) {
            c.again = back.filter(|b| AGAIN.contains(&b.saturating_sub(c.began))).or(c.again);
        }
        let (q, n) = match range {
            0 => (&mut self.low, LAST),
            1 => (&mut self.mid, FROM as usize + 20),
            _ => return,
        };
        if q.len() == n {
            q.pop_front();
        }
        q.push_back((t, x));
    }

    fn stop(&mut self, t: u64) {
        if let Some(c) = self.list.last_mut() {
            c.stop.get_or_insert(t);
        }
    }

    fn go_up(&self, came: u64) -> Option<Change> {
        let t0 = self.low.back()?.0 + 1;
        let amps = self.low.iter().map(|l| l.1).sum::<f64>() / self.low.len() as f64 * 1e6;
        let volts = self.mean(t0.saturating_sub(REST), t0)?;
        (t0 >= came + HELD && FROM_LOW.contains(&amps) && volts >= LEAST).then_some(Change { t0, up: true, amps, volts, on: None, told: false, stop: None, hand: false, first: (0.0, 0), late: (0.0, 0), began: self.first, again: None })
    }

    fn go_back(&self, came: u64) -> Option<Change> {
        let t0 = self.mid.back()?.0 + 1;
        let near = || self.mid.iter().filter(|m| t0 - m.0 <= FROM && t0 - m.0 > TO).map(|m| m.1);
        let n = near().count() as f64;
        let volts = self.mean(t0.saturating_sub(REST), t0)?;
        if n < (FROM - TO) as f64 * 0.8 || t0 < came + HELD || volts < LEAST {
            return None;
        }
        let level = near().sum::<f64>() / n;
        let sd = (near().map(|x| (x - level).powi(2)).sum::<f64>() / n).sqrt();
        (sd <= STEADY && LEVEL.contains(&(level * 1e6))).then_some(Change { t0, up: false, amps: level * 1e6, volts, on: None, told: false, stop: None, hand: false, first: (0.0, 0), late: (0.0, 0), began: self.first, again: None })
    }

    /// Settle the changes up to point `last`: the voltage behind them is here. `moving`: the unit marks a move of the output. Gives the
    /// ends of each new one, for the lines over OUT+; one in the frame after `last` too, they look into it.
    pub fn work(&mut self, last: u64, moving: bool) -> Vec<(u64, u64)> {
        for k in 0..self.list.len() {
            let c = &self.list[k];
            if c.on.is_some() || c.t0 > last {
                continue;
            }
            let (i, u) = place(&LOW, c.amps);
            let want = UP[i] + (UP[i + 1] - UP[i]) * u;
            let seen = || match (self.mean(c.t0.saturating_sub(REST), c.t0), self.mean(c.t0 + RISE_AT.start, c.t0 + RISE_AT.end)) {
                (Some(a), Some(b)) => (b - a) * 1e3 >= SHARE_UP * want,
                _ => false,
            };
            let near = |a: Option<f64>, b: Option<f64>, d: f64| a.zip(b).is_none_or(|(a, b)| (a - b).abs() < d);
            let end = c.t0 + if c.up { N } else { BACK } as u64;
            let still = || {
                let now = self.mean(c.t0.saturating_sub(REST), c.t0);
                near(now, self.mean(c.t0.saturating_sub(STILL.0.end), c.t0.saturating_sub(STILL.0.start)), STILL.1) && near(now, self.mean(end - BACK_AT.0, end), BACK_AT.1)
            };
            let calm = self.start.is_none_or(|s| s.abs_diff(c.t0) > START);
            let sure = || c.up && want >= SURE.1 && self.mean(c.t0.saturating_sub(REST), c.t0).zip(self.mean(c.t0 + RISE_AT.start, c.t0 + RISE_AT.end)).is_some_and(|(a, b)| SURE.0.contains(&((b - a) * 1e3 / want)));
            let shunt = !c.hand || if c.up { c.amps < 40.0 || seen() } else { c.amps < 20.0 || c.first.1 > 0 && c.first.0 / (c.first.1 as f64) < LOW_START * c.amps };
            let real = c.up || c.amps < 20.0 || c.late.1 == 0 || c.late.0 / c.late.1 as f64 > LOW_END * c.amps;
            let on = (!moving || calm && (still() || sure())) && (!c.up || want < SEEN || seen()) && shunt;
            self.list[k].on = Some(on);
            if !real {
                self.list[k].amps = 0.0; // nothing is lacking, and OUT+ tells nothing here
            }
        }
        self.list.iter_mut().filter(|c| !c.told && (c.on == Some(true) || !moving && c.on.is_none())).map(|c| {
            c.told = true;
            (c.t0 - 1, c.alone())
        }).collect()
    }

    pub fn take_off(&self, pts: &mut [Point], parts: &mut Parts) {
        for c in self.list.iter().filter(|c| c.on == Some(true)) {
            if !c.up || c.amps < LOAD_LOW {
                for p in pts.iter_mut().filter(|p| p.ok && p.range == c.up as u8 && c.has(p.t)) {
                    let k = (p.t - c.t0) as usize;
                    p.amps -= if c.up { way_up(c.amps, c.volts, k) } else { way_back(c.amps, k) } * 1e-6;
                }
                continue;
            }
            // When exactly it reads again shows in the samples behind the edge: where the shape lies best, up to 2 us off. Its size never.
            let swing = |us: f64| shape(&SWINGS, &SWING_AT, &SWING_TALL, c.amps, c.volts, us);
            let off = c.again.map_or(0.0, |a| {
                let near: Vec<(f64, f64)> = parts.each(a / POINT, a / POINT + 6).filter(|x| x.0 >= a + 8 && x.0 < a + 56).map(|x| ((x.0 - a) as f64 / 4.0, x.1 * 1e6)).collect();
                let left = |d: f64| {
                    let (s, q) = near.iter().map(|x| x.1 - swing(x.0 + d)).fold((0.0, 0.0), |(s, q), e| (s + e, q + e * e));
                    q - s * s / near.len().max(1) as f64
                };
                if near.len() < 4 { 0.0 } else { (-8..=8).map(|q| q as f64 / 4.0).min_by(|a, b| left(*a).total_cmp(&left(*b))).unwrap_or(0.0) }
            });
            let less = |at: u64| {
                1e-6 * match c.again {
                    Some(a) if at >= a => swing((at - a) as f64 / 4.0 + off),
                    _ if at < c.began => 0.0,
                    _ => shape(&UPS, &UP_AT, &UP_TALL, c.amps, c.volts, (at - c.began) as f64 / 4.0),
                }
            };
            let edge = |p: &Point| c.again.is_some_and(|a| p.t + 1 >= a / POINT && p.t * POINT < a + EDGE && p.t * POINT + POINT > a.saturating_sub(4));
            for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && c.has(p.t)) {
                p.amps -= parts.take(p.t, less).unwrap_or_else(|| less(p.t * POINT + POINT / 2));
            }
            if let Some(k) = pts.iter().position(|p| p.ok && p.range == 1 && c.has(p.t) && c.again.is_some_and(|a| p.t * POINT >= a + EDGE)) {
                let to = pts[k].amps;
                for p in pts[..k].iter_mut().filter(|p| p.ok && p.range == 1 && edge(p)) {
                    let was = p.amps;
                    parts.take(p.t, |_| was - to);
                    p.amps = to;
                }
            }
        }
    }

    /// All of the capacitor's share is off this point.
    pub fn has(&self, t: u64) -> bool {
        self.list.iter().any(|c| c.on == Some(true) && t >= c.t0 && t < c.alone())
    }

    /// Just before a change into MID with the voltage at rest LOW counts as measured: by the wobble of OUT+ of 1 mV it read 2 mA too much and
    /// 1.7 mA below zero, and MID read on where LOW had stopped.
    pub fn before(&self, t: u64) -> bool {
        self.list.iter().any(|c| c.up && c.on == Some(true) && t < c.t0 && t + BEFORE >= c.t0)
    }

    /// This change into MID is done here.
    pub fn owns(&self, t0: u64) -> bool {
        self.list.iter().any(|c| c.up && c.on == Some(true) && c.t0.abs_diff(t0) <= 12)
    }

    /// A change into MID that is done here lies in these points.
    pub fn up_in(&self, a: u64, b: u64) -> bool {
        self.list.iter().any(|c| c.up && c.on == Some(true) && c.t0 <= b && c.end() > a)
    }

    pub fn drop_before(&mut self, t: u64) {
        self.list.retain(|c| c.end() >= t);
    }
}

impl Change {
    /// First point behind it.
    fn end(&self) -> u64 {
        let to = self.t0 + if !self.up { BACK } else if self.amps < LOAD_LOW { N } else { AGAIN.end as usize / POINT as usize + LONG } as u64;
        self.stop.map_or(to, |s| s.min(to))
    }

    fn has(&self, t: u64) -> bool {
        t >= self.t0 && t < self.end()
    }

    /// First point where OUT+ counts again.
    fn alone(&self) -> u64 {
        if self.up && self.amps >= LOAD_LOW { self.end().min(self.again.map_or(self.t0 + ALONE as u64, |a| a / POINT + LONG as u64)) } else { self.end() }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// LOW at `low` uA up to 400, then MID with `mid(k)` uA; OUT+ at 4 V comes up by `up` mV. Returns what was taken off, uA.
    fn run(low: f64, up: f64, load: f64, moving: bool, known: bool) -> Vec<f64> {
        let mut s = Swap::default();
        let mut p = Vec::new();
        for t in 0..1000u64 {
            let r = (t >= 400) as u8;
            s.volt(t, 4.0 + if (402..450).contains(&t) { up * 1e-3 } else { 0.0 });
            s.reading(t * POINT, r, false);
            s.current(t, r, Some(if r == 0 { low } else { load } * 1e-6), known, false);
            p.push(Point { t, amps: load * 1e-6, volts: 4.0, range: r, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        s.work(999, moving);
        s.take_off(&mut p, &mut Parts::default());
        p.iter().map(|p| load - p.amps * 1e6).collect()
    }

    #[test]
    fn the_size_follows_from_low_and_never_from_mid() {
        let a = run(250.0, 12.0, 0.0, false, true);
        assert!(a[404] > 15_000.0 && a[399] == 0.0 && a[402..440].windows(2).all(|w| w[1] < w[0]), "{:?}", &a[398..440]);
        for load in [5_000.0, 30_000.0] {
            assert!(run(250.0, 12.0, load, false, true).iter().zip(&a).all(|(x, y)| (x - y).abs() < 1e-6), "a load of {load} uA does not stay whole");
        }
        assert!(run(500.0, 26.0, 0.0, false, true)[405] > 1.7 * a[405]);
    }

    #[test]
    fn nothing_where_it_is_not_that() {
        for (what, a) in [("a load holds OUT+ down", run(500.0, 2.0, 0.0, false, true)), ("an older firmware", run(250.0, 12.0, 0.0, false, false))] {
            assert!(a.iter().all(|x| *x == 0.0), "{what}");
        }
    }

    /// Back in LOW: what it lacks is a share of the load before, all of it at the start and nothing at the end.
    #[test]
    fn the_way_back_fills_up_to_the_load() {
        let mut s = Swap::default();
        let mut p = Vec::new();
        for t in 0..1000u64 {
            let r = (t < 400) as u8;
            let k = t.saturating_sub(400) as usize;
            let x = if r == 1 { 140.0 } else if k < BACK { 140.0 + way_back(140.0, k) } else { 140.0 };
            s.volt(t, 4.0);
            s.reading(t * POINT, r, false);
            s.current(t, r, Some(x * 1e-6), true, false);
            p.push(Point { t, amps: x * 1e-6, volts: 4.0, range: r, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        s.work(999, false);
        s.take_off(&mut p, &mut Parts::default());
        assert!(p.iter().all(|p| (p.amps * 1e6 - 140.0).abs() < 1e-6));
    }
}
