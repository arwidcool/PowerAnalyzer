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

/// Points of the way back, 0.4 ms.
const BACK: usize = 160;
/// OUT+ is back so many points behind a change into MID, 0.7 ms.
const UP_LASTS: usize = 280;
/// The table of the way up holds for so many points.
const ALONE: usize = 56;
/// ... and from a LOW under zero.
const UNDER_LONG: usize = 102;
/// MID runs out at its lower end while the loop swings back, for at least so many readings, and reads again somewhere in here, 0.25 us.
const OUT: u32 = 16;
const AGAIN: std::ops::Range<u64> = 320..2700;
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
/// LOW ahead of the change, uA, for `UP`, and OUT+, V, of the rows with nothing connected. Under `LEAST` V MID is on its floor.
const LOW: [f64; 6] = [0., 200., 250., 310., 415., 520.];
const VOLTS: [f64; 6] = [3.3, 4., 5., 8., 12., 15.];
const LEAST: f64 = 3.0;
/// LOW's current it holds for, uA, and the points that give it, less the last one: now and then that is taken in the change itself (202, 209, -51 uA).
const FROM_LOW: std::ops::Range<f64> = -60.0..620.0;
const LAST: usize = 6;
/// That last one is so far under the one before it, uA and share: the change was already under way, the first reading of MID comes so many us
/// into the curve. On 8 changes of 5 records the largest single reading left went from 0.64 to 2.13 mA down to 0.44 to 0.90, none got worse.
const FELL: (f64, f64) = (4.0, 0.04);
const EARLY: f64 = 1.75;
/// LOW or MID must have lasted this long, points.
const HELD: u64 = 40;
/// OUT+ comes up by at least this share of the table, where that is over `SEEN` mV. Points for it: from the change, and before it.
/// Capacitors of the device share the charge: 30 uF and a pulse of 1.8 mA left 0.45, 18.7 mA stayed in the plot. 170 uF leave 0.2.
const SHARE_UP: f64 = 0.2;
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
const ENDS: std::ops::Range<f64> = -60.0..540.0;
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
const VOLTS_KEPT: usize = 2300;
/// Both shapes with nothing connected, on the same times, by `VOLTS`. Fitted on 125 changes; on 67 of two other records the largest single
/// reading of the first 40 us went from 4 mA to 0.12, near MID's own noise of 0.1.
#[rustfmt::skip]
const UPS_NONE: [[f64; 80]; 6] = [
    [3761., 3566., 3356., 3201., 2997., 2818., 2636., 2473., 2333., 2196., 2040., 1911., 1731., 1616., 1444., 1328., 1197., 1057., 925., 810., 690., 564., 450., 349., 243., 159., 33., -109., -171., -288., -361., -460., -539., -646., -739., -809., -889., -939., -1022., -1133., -1174., -1236., -1262., -1309., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., -1323., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
    [4057., 3823., 3629., 3432., 3246., 3048., 2872., 2708., 2545., 2370., 2212., 2081., 1906., 1773., 1647., 1489., 1339., 1190., 1081., 975., 822., 693., 573., 443., 340., 234., 120., -26., -95., -218., -320., -413., -497., -603., -673., -800., -868., -946., -1010., -1136., -1179., -1254., -1307., -1333., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., -1337., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
    [4615., 4393., 4196., 3985., 3797., 3595., 3400., 3213., 3026., 2823., 2690., 2535., 2357., 2195., 2040., 1858., 1704., 1535., 1422., 1248., 1140., 972., 882., 667., 599., 451., 364., 251., 113., 40., -111., -242., -338., -413., -529., -664., -707., -850., -942., -1052., -1083., -1190., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., -1267., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
    [5064., 4908., 4528., 4352., 4110., 3951., 3644., 3438., 3247., 3090., 2832., 2731., 2471., 2352., 2179., 1984., 1767., 1703., 1519., 1383., 1182., 1061., 868., 783., 625., 513., 356., 228., 98., 31., -202., -281., -389., -485., -599., -707., -826., -939., -1044., -1133., -1208., -1284., -1309., -1357., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., -1389., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
    [5787., 5481., 5044., 4895., 4622., 4386., 4091., 3894., 3728., 3446., 3214., 3010., 2786., 2657., 2458., 2236., 2117., 1872., 1723., 1516., 1382., 1194., 1047., 924., 692., 607., 449., 286., 118., 22., -85., -280., -393., -527., -612., -725., -864., -1013., -1126., -1196., -1297., -1342., -1350., -1378., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., -1383., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
    [6257., 5892., 5621., 5329., 5049., 4780., 4493., 4212., 3967., 3752., 3527., 3363., 3069., 2991., 2715., 2494., 2301., 2076., 1883., 1779., 1503., 1391., 1183., 1055., 844., 731., 529., 378., 231., 114., -48., -157., -318., -494., -615., -748., -893., -1016., -1035., -1257., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., -1355., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
];
#[rustfmt::skip]
const SWINGS_NONE: [[f64; 69]; 6] = [
    [-179., 549., 552., 291., 46., -143., -357., -447., -542., -564., -534., -532., -480., -445., -390., -358., -331., -317., -294., -292., -267., -277., -242., -253., -235., -225., -215., -200., -205., -176., -175., -166., -142., -160., -135., -127., -103., -118., -111., -106., -102., -55., -25., -5., -1., 9., 15., 9., 15., 13., 10., 16., 15., 9., 11., 5., -2., -5., -3., -2., -4., 7., 5., 4., 3., -2., -1., 5., 5.],
    [53., 936., 828., 665., 406., 152., -99., -212., -335., -354., -372., -336., -280., -262., -209., -172., -159., -154., -113., -104., -114., -83., -96., -108., -76., -77., -78., -63., -75., -55., -54., -53., -43., -28., -23., -25., -10., -9., -6., 2., 4., 33., 36., 34., 37., 31., 27., 26., 22., 20., 15., 17., 10., 2., 2., 3., 3., 5., 8., 7., -3., -4., -4., -7., 1., -1., -9., -4., 6.],
    [-127., 1635., 1563., 1821., 1118., 759., 464., 138., 71., -36., 18., 65., 37., 25., 77., 109., 116., 121., 138., 129., 126., 103., 140., 141., 135., 101., 101., 134., 117., 128., 147., 148., 128., 115., 133., 158., 129., 137., 130., 142., 130., 121., 109., 95., 76., 55., 31., 13., 11., -1., -10., -10., -5., 4., 7., 6., 12., 1., -4., -2., -6., -10., -8., 2., 8., 7., -2., 0., -1.],
    [-125., 2458., 2470., 2284., 1824., 1604., 1132., 1000., 721., 628., 582., 564., 567., 597., 583., 624., 622., 608., 601., 575., 575., 561., 531., 493., 511., 513., 477., 466., 444., 446., 408., 414., 398., 377., 362., 330., 324., 338., 307., 291., 281., 160., 60., -3., -38., -64., -72., -66., -47., -30., -25., -10., 4., -2., -1., -9., 2., 4., 12., 1., 2., 7., 0., 0., 1., -3., 5., 3., 1.],
    [1439., 3729., 3785., 3682., 3318., 2629., 2315., 1738., 1620., 1433., 1308., 1276., 1229., 1216., 1228., 1189., 1148., 1116., 1035., 992., 969., 888., 845., 814., 704., 668., 611., 562., 514., 481., 394., 348., 315., 267., 217., 177., 137., 114., 13., 4., -22., -323., -488., -505., -428., -307., -151., -34., 60., 107., 127., 105., 80., 53., 35., 2., -16., -22., -31., -21., -17., -6., -5., 9., 12., 13., 6., 5., 0.],
    [1298., 4189., 4649., 4665., 4241., 3871., 3267., 2699., 2348., 2068., 1819., 1717., 1627., 1598., 1500., 1472., 1387., 1353., 1239., 1167., 1078., 1017., 877., 804., 670., 580., 468., 406., 337., 247., 176., 107., 9., -52., -136., -204., -301., -364., -414., -530., -544., -980., -1131., -993., -639., -294., 54., 273., 387., 381., 308., 193., 59., -41., -110., -147., -136., -104., -53., -15., 43., 55., 54., 37., 22., 17., 5., -7., 1.],
];
/// Both shapes by LOW's current under `LOADS`, uA, at 4 V, straight between them; at another voltage as far off as with nothing connected.
/// Fitted on 480 changes with a UART running, where MID runs into its end: at 60 to 120 uA the largest single reading left is 0.1 mA, of 9 to 14.
const FEW: [f64; 5] = [0., 25., 75., 135., 200.];
/// From here on MID is at its end with nothing connected, us: the difference between two voltages stays.
const NONE_READS: f64 = 44.0;
#[rustfmt::skip]
const UPS_FEW: [[f64; 80]; 4] = [
    [4056., 3822., 3627., 3430., 3242., 3047., 2870., 2707., 2542., 2369., 2210., 2080., 1905., 1772., 1646., 1489., 1339., 1191., 1081., 975., 822., 694., 573., 444., 339., 232., 119., -24., -96., -218., -321., -413., -498., -604., -673., -800., -868., -948., -1012., -1135., -1177., -1253., -1308., -1333., -1336., -1594., -1694., -1787., -1830., -1887., -1887., -1916., -1852., -1456., -1178., -1151., -1176., -1134., -1100., -1116., -1155., -1086., -1062., -1056., -1065., -950., -830., -767., -660., -562., -486., -399., -357., -300., -265., -231., -177., -110., -106., -91.],
    [5830., 5528., 5252., 5051., 4756., 4560., 4321., 4147., 3929., 3764., 3530., 3373., 3182., 3010., 2846., 2682., 2495., 2356., 2181., 2107., 1877., 1763., 1555., 1518., 1292., 1224., 1028., 873., 787., 614., 512., 444., 312., 169., 92., -44., -176., -211., -319., -467., -547., -630., -722., -835., -938., -989., -1088., -1184., -1256., -1302., -1381., -1437., -1417., -1174., -1030., -1009., -1069., -1069., -1070., -1104., -1232., -1209., -1273., -1355., -1449., -1294., -1121., -1072., -917., -796., -692., -573., -527., -438., -387., -361., -281., -156., -167., -143.],
    [9622., 9241., 8938., 8618., 8317., 8033., 7732., 7476., 7186., 6931., 6651., 6439., 6179., 5956., 5733., 5496., 5259., 5051., 4849., 4648., 4408., 4239., 4038., 3809., 3631., 3444., 3267., 3115., 2919., 2753., 2571., 2431., 2244., 2105., 1955., 1784., 1638., 1488., 1345., 1213., 1075., 934., 780., 694., 559., 445., 325., 206., 91., 3., -121., -239., -343., -440., -547., -636., -736., -840., -914., -1014., -1103., -1401., -1616., -1896., -2234., -1983., -1704., -1683., -1429., -1264., -1103., -921., -867., -716., -631., -620., -489., -248., -287., -246.],
    [14166., 13705., 13251., 12863., 12463., 12087., 11704., 11351., 11006., 10708., 10344., 10044., 9706., 9428., 9123., 8845., 8552., 8298., 7996., 7773., 7452., 7230., 6947., 6772., 6469., 6281., 5984., 5758., 5557., 5306., 5113., 4948., 4741., 4505., 4329., 4138., 3923., 3817., 3617., 3426., 3225., 3097., 2934., 2741., 2562., 2411., 2233., 2079., 1928., 1796., 1639., 1485., 1334., 1211., 1071., 944., 800., 678., 541., 436., 297., -304., -815., -1254., -1518., -1495., -1521., -1590., -1491., -1229., -711., -439., -451., -372., -328., -323., -254., -129., -149., -128.],
];
#[rustfmt::skip]
const SWINGS_FEW: [[f64; 69]; 4] = [
    [50., 934., 828., 667., 407., 153., -98., -212., -334., -354., -372., -337., -281., -262., -210., -173., -158., -153., -112., -103., -113., -82., -95., -107., -74., -77., -77., -63., -73., -55., -52., -52., -43., -27., -22., -24., -10., -8., -5., 2., 7., 38., 45., 43., 43., 35., 29., 27., 22., 18., 14., 11., 5., 0., -2., 2., 2., 6., 9., 6., -1., -4., -5., -8., -1., -2., -10., -7., 1.],
    [787., 1520., 1528., 895., 943., 632., 407., 355., 44., 97., -56., -84., 18., 72., 93., 122., 131., 134., 157., 173., 146., 198., 132., 107., 146., 179., 149., 127., 129., 121., 98., 107., 113., 121., 124., 89., 126., 103., 109., 102., 105., 84., 57., 33., 21., 7., 6., 14., 6., 11., 12., 11., 6., -11., -14., -14., -12., -1., 4., 6., 6., 6., 4., -7., -3., -6., 0., 6., 12.],
    [445., 2660., 2689., 2542., 2127., 1624., 1220., 943., 723., 630., 554., 573., 582., 589., 603., 637., 639., 633., 630., 633., 579., 611., 547., 522., 526., 507., 474., 471., 452., 428., 414., 404., 378., 406., 367., 345., 319., 341., 315., 312., 307., 220., 146., 93., 61., 34., 15., 11., 2., -4., -10., -13., -16., -18., -17., -12., -10., -5., -1., -5., -14., -18., -18., -16., -12., -10., -13., -16., -12.],
    [1269., 3764., 4146., 3843., 3699., 3308., 2745., 2546., 2191., 2045., 1860., 1808., 1818., 1854., 1825., 1830., 1818., 1788., 1772., 1746., 1676., 1688., 1576., 1520., 1493., 1499., 1439., 1379., 1334., 1305., 1231., 1196., 1173., 1170., 1105., 1041., 1047., 1015., 971., 939., 878., 605., 389., 227., 110., 26., -29., -57., -80., -80., -72., -58., -57., -57., -50., -44., -41., -35., -25., -22., -21., -20., -19., -30., -29., -30., -33., -27., -22.],
];
/// LOW under zero, as after a message: MID reads the whole curve, it never comes to its end. At -20 uA, and what 1 uA more in LOW adds. 1 us apart,
/// then 5. On 6 changes at -16 to -53 uA the largest reading went from 2.9 mA to 0.24.
const UNDER: f64 = -8.0;
const UNDER_AT: [(f64, usize); 2] = [(1.0, 60), (5.0, 100)];
const UNDER_ROW: f64 = -20.0;
#[rustfmt::skip]
const UPS_UNDER: [[f64; 100]; 2] = [
    [2485., 2299., 2116., 1940., 1806., 1651., 1537., 1403., 1274., 1178., 1074., 967., 840., 749., 655., 559., 448., 366., 278., 192., 98., 4., -59., -143., -232., -306., -371., -431., -500., -557., -616., -655., -710., -757., -796., -831., -875., -908., -952., -991., -1025., -1032., -1050., -1066., -1109., -1131., -1140., -1136., -1142., -1145., -1149., -1159., -1138., -1132., -1108., -1119., -1124., -1111., -1094., -1075., -1074., -1003., -917., -832., -744., -660., -578., -505., -437., -370., -313., -256., -211., -181., -150., -118., -86., -62., -51., -34., -22., -1., 10., 19., 28., 30., 42., 43., 32., 28., 38., 42., 39., 32., 26., 14., 10., 16., 23., 21.],
    [58.0, 58.9, 56.6, 55.7, 55.9, 51.9, 50.2, 48.6, 47.7, 46.1, 45.1, 42.8, 40.2, 39.0, 37.6, 36.1, 35.0, 32.0, 30.2, 28.5, 26.9, 25.1, 22.5, 21.1, 20.6, 16.7, 15.8, 14.8, 13.8, 11.8, 10.9, 7.5, 5.2, 5.2, 4.8, 3.3, 2.5, -0.2, -1.4, -1.4, -2.3, -3.3, -4.8, -7.2, -7.6, -7.1, -8.3, -9.2, -11.0, -12.2, -11.6, -12.6, -12.6, -13.0, -13.3, -14.3, -14.2, -14.4, -14.6, -15.4, -16.2, -17.3, -17.2, -16.4, -16.0, -15.2, -13.8, -12.8, -12.1, -11.1, -10.0, -8.8, -8.4, -7.6, -6.8, -6.8, -5.6, -4.2, -3.9, -3.7, -3.6, -3.2, -2.6, -2.7, -2.7, -1.8, -1.1, -0.8, -0.9, -1.2, -1.2, -1.1, -0.9, -1.0, -1.0, -1.4, -2.1, -1.8, -1.2, -1.5],
];
/// The hump in MID ahead of LOW, range set by hand, nothing connected, by `VOLTS`: the FETs change and the stream follows within `AHEAD`. By
/// single readings from `HUMP_FROM` us on, 1 us apart, then 10. It is taken off only where the readings have this very shape: it leaves less
/// than `HUMP_LEFT` of their squares. Fitted on 68 changes; on 14 others the largest reading went from 1.0 mA to 0.08.
const AHEAD: u64 = 5200;
const HUMP_FROM: f64 = -20.0;
const HUMP_FIT: std::ops::Range<f64> = -20.0..45.0;
const HUMP_LEFT: f64 = 0.15;
const HUMP_AT: [(f64, usize); 2] = [(1.0, 80), (10.0, 90)];
#[rustfmt::skip]
const HUMPS: [[f64; 90]; 6] = [
    [-9., 24., -9., -9., 0., 2., -2., -4., -5., 12., 80., 125., 138., 196., 240., 288., 327., 364., 423., 474., 492., 537., 582., 641., 670., 731., 772., 786., 835., 844., 877., 900., 929., 942., 961., 969., 1008., 993., 1019., 1021., 1038., 1005., 997., 1004., 1022., 985., 950., 888., 772., 587., 414., 278., 218., 178., 156., 145., 137., 132., 125., 119., 117., 104., 122., 96., 102., 103., 82., 83., 67., 69., 72., 64., 59., 54., 37., 52., 54., 40., 28., 34., 32., 3., -12., -25., -30., -37., -35., -33., -36., -36.],
    [4., 11., 10., 5., 3., 22., 15., -12., 6., 31., 93., 125., 149., 180., 241., 259., 327., 361., 425., 460., 489., 556., 619., 674., 698., 723., 772., 790., 845., 867., 898., 884., 944., 959., 978., 965., 981., 1007., 1018., 1029., 1020., 1031., 1051., 1016., 1003., 982., 931., 830., 670., 527., 348., 268., 189., 161., 163., 135., 134., 129., 117., 116., 99., 97., 87., 104., 90., 81., 90., 83., 78., 76., 62., 61., 59., 62., 55., 38., 29., 39., 37., 38., 22., -1., -18., -26., -34., -37., -37., -35., -37., -34.],
    [10., -19., -9., -11., -8., -23., 6., 17., 10., 20., 108., 125., 166., 196., 244., 261., 339., 379., 425., 470., 503., 572., 619., 642., 709., 711., 779., 800., 834., 876., 916., 914., 953., 971., 989., 1035., 1008., 1037., 1047., 1061., 1064., 1038., 1044., 1070., 1016., 1020., 898., 817., 622., 432., 302., 218., 185., 171., 136., 133., 139., 114., 124., 111., 110., 98., 98., 96., 75., 86., 83., 69., 68., 57., 48., 42., 52., 34., 35., 63., 46., 10., 27., 20., 15., -10., -28., -32., -43., -43., -40., -43., -40., -36.],
    [-11., 2., -10., -20., 14., -2., 15., -21., 31., 81., 118., 147., 169., 229., 284., 292., 362., 410., 457., 494., 536., 596., 649., 696., 746., 775., 833., 856., 883., 920., 950., 979., 1006., 1027., 1038., 1052., 1067., 1075., 1073., 1124., 1107., 1092., 1078., 1069., 1020., 924., 731., 557., 352., 273., 192., 170., 136., 133., 119., 120., 101., 98., 90., 93., 97., 105., 86., 67., 64., 75., 52., 46., 49., 61., 39., 20., 27., 20., 28., 27., 29., 22., 14., 5., 8., -14., -31., -38., -46., -45., -46., -47., -43., -42.],
    [15., 9., -8., 6., 5., -16., 12., 14., 21., 104., 110., 137., 161., 234., 292., 323., 376., 438., 480., 544., 557., 622., 659., 733., 770., 822., 842., 930., 946., 995., 994., 1039., 1036., 1098., 1129., 1129., 1120., 1144., 1149., 1185., 1180., 1143., 1140., 1110., 938., 757., 535., 361., 235., 174., 152., 130., 107., 106., 94., 85., 86., 98., 70., 79., 84., 91., 75., 52., 65., 48., 55., 29., 44., 28., 20., 15., 8., 4., 17., 29., 14., 10., 7., -4., -2., -29., -33., -44., -46., -45., -52., -42., -42., -38.],
    [1., -59., 25., 33., 18., 34., 35., 36., 59., 88., 113., 151., 183., 279., 258., 354., 374., 423., 478., 553., 575., 650., 650., 686., 769., 842., 876., 977., 941., 1028., 1043., 1089., 1090., 1155., 1167., 1165., 1214., 1263., 1215., 1277., 1218., 1199., 1104., 1037., 769., 578., 355., 263., 166., 124., 113., 134., 90., 121., 101., 136., 118., 109., 66., 51., 38., 73., 46., 37., 36., 59., 35., 18., 20., 50., 23., 19., 11., 21., 7., -7., 4., 10., -27., -22., -11., -25., -45., -47., -53., -48., -38., -46., -40., -35.],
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

/// uA of the hump `us` from the middle of its rise.
fn hump(volts: f64, us: f64) -> f64 {
    let us = us - HUMP_FROM;
    let first = HUMP_AT[0].1 as f64;
    let x = if us < first { us } else { first + (us - first) / HUMP_AT[1].0 };
    if !(0.0..(HUMP_AT[1].1 - 1) as f64).contains(&x) {
        return 0.0;
    }
    let (n, v) = place(&VOLTS, volts);
    let (v, k) = (v.min(1.0), x as usize);
    let row = |r: &[f64; 90]| r[k] + (r[k + 1] - r[k]) * (x - k as f64);
    row(&HUMPS[n]) * (1.0 - v) + row(&HUMPS[n + 1]) * v
}

/// A change to LOW by hand: its first reading, OUT+, and once looked for, where the hump is, 0.25 us.
struct Hump {
    low: u64,
    volts: f64,
    at: Option<Option<u64>>,
}

struct Change {
    t0: u64,
    up: bool,
    /// LOW's or MID's current before it, uA, and OUT+.
    amps: f64,
    volts: f64,
    /// The last sample of LOW was taken in the change: it began so many us earlier.
    early: f64,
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
    humps: Vec<Hump>,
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

/// The value `us` into a row.
fn along<const N: usize>(row: &[f64; N], grid: &[(f64, usize); 2], us: f64) -> f64 {
    let first = grid[0].1 as f64 * grid[0].0;
    let x = if us < first { us / grid[0].0 } else { grid[0].1 as f64 + (us - first) / grid[1].0 };
    if x > (N - 1) as f64 {
        return 0.0;
    }
    let k = (x.max(0.0) as usize).min(N - 2);
    row[k] + (row[k + 1] - row[k]) * (x - k as f64).clamp(0.0, 1.0)
}

/// One of the two shapes: its rows by `LOADS`, by `FEW`, and by `VOLTS` with nothing connected, which reads up to `reads` us.
struct Shape<const N: usize> {
    loads: &'static [[f64; N]; 5],
    few: &'static [[f64; N]; 4],
    none: &'static [[f64; N]; 6],
    grid: [(f64, usize); 2],
    tall: [f64; 3],
    reads: f64,
}
const WAY_UP: Shape<80> = Shape { loads: &UPS, few: &UPS_FEW, none: &UPS_NONE, grid: UP_AT, tall: UP_TALL, reads: NONE_READS };
const SWING: Shape<69> = Shape { loads: &SWINGS, few: &SWINGS_FEW, none: &SWINGS_NONE, grid: SWING_AT, tall: SWING_TALL, reads: f64::MAX };

impl<const N: usize> Shape<N> {
    /// uA `us` behind its start.
    fn at(&self, low: f64, volts: f64, us: f64) -> f64 {
        let (j, w) = place(&TALL_AT, volts);
        let w = w.min(1.0);
        let tall = self.tall[j] * (1.0 - w) + self.tall[j + 1] * w;
        let load = |i: usize| along(&self.loads[i], &self.grid, us);
        if low >= LOADS[0] {
            let (i, u) = place(&LOADS, low);
            let u = u.min(1.3);
            return (load(i) * (1.0 - u) + load(i + 1) * u) * tall;
        }
        // Under 0 uA the line from 0 to 25 goes on.
        let k = FEW.iter().rposition(|x| *x <= low).unwrap_or(0).min(FEW.len() - 2);
        let u = (low - FEW[k]) / (FEW[k + 1] - FEW[k]);
        let (n, v) = place(&VOLTS, volts);
        let none = |i: usize| along(&self.none[i], &self.grid, us.min(self.reads));
        let volt = none(n) * (1.0 - v.min(1.0)) + none(n + 1) * v.min(1.0) - none(1);
        let few = |i: usize| if i < self.few.len() { along(&self.few[i], &self.grid, us) + volt } else { load(0) * tall };
        few(k) * (1.0 - u) + few(k + 1) * u
    }
}

/// The whole curve from a LOW under zero.
fn under(low: f64, us: f64) -> f64 {
    along(&UPS_UNDER[0], &UNDER_AT, us) + along(&UPS_UNDER[1], &UNDER_AT, us) * (low - UNDER_ROW)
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
                if let Some(volts) = self.mean(t.saturating_sub(REST), t).filter(|v| hand && was == Some(1) && range == 0 && *v >= LEAST) {
                    self.humps.push(Hump { low: t * POINT, volts, at: None });
                }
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
        let n = (self.low.len() - 1).max(1);
        let amps = self.low.iter().take(n).map(|l| l.1).sum::<f64>() / n as f64 * 1e6;
        let (last, was) = (self.low.back()?.1 * 1e6, self.low.iter().rev().nth(1).map_or(amps, |l| l.1 * 1e6));
        let early = if was - last > FELL.0 + FELL.1 * was.abs() { EARLY } else { 0.0 };
        let volts = self.mean(t0.saturating_sub(REST), t0)?;
        (t0 >= came + HELD && FROM_LOW.contains(&amps) && volts >= LEAST).then_some(Change { t0, up: true, amps, volts, early, on: None, told: false, stop: None, hand: false, first: (0.0, 0), late: (0.0, 0), began: self.first, again: None })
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
        (sd <= STEADY && LEVEL.contains(&(level * 1e6))).then_some(Change { t0, up: false, amps: level * 1e6, volts, early: 0.0, on: None, told: false, stop: None, hand: false, first: (0.0, 0), late: (0.0, 0), began: self.first, again: None })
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
            let end = c.t0 + if c.up { UP_LASTS } else { BACK } as u64;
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

    /// Where the hump ahead of this change is, if it is there.
    fn find(h: &Hump, parts: &Parts) -> Option<u64> {
        let from = h.low.saturating_sub(AHEAD);
        let all: Vec<(f64, f64)> = parts.each(from / POINT, h.low / POINT).filter(|x| x.0 >= from && x.0 < h.low).map(|x| ((x.0 - from) as f64 / 4.0, x.1 * 1e6)).collect();
        // Squares about their mean, without the shape and with it at `d` us.
        let left = |d: f64| {
            let near = &all[all.partition_point(|x| x.0 < d + HUMP_FIT.start)..all.partition_point(|x| x.0 < d + HUMP_FIT.end)];
            let n = near.len().max(1) as f64;
            let sum = |f: &dyn Fn(&(f64, f64)) -> f64| near.iter().map(f).fold((0.0, 0.0), |(s, q), e| (s + e, q + e * e));
            let ((a, b), (c, e)) = (sum(&|x| x.1), sum(&|x| x.1 - hump(h.volts, x.0 - d)));
            if near.len() < 30 { 1.0 } else { (e - c * c / n) / (b - a * a / n).max(1.0) }
        };
        let last = (h.low - from) as f64 / 4.0 - HUMP_FIT.end;
        let best = |at: &mut dyn Iterator<Item = f64>| at.map(|d| (d, left(d))).min_by(|a, b| a.1.total_cmp(&b.1));
        let near = best(&mut (0..last.max(0.0) as i32).map(|d| d as f64))?;
        let (d, q) = best(&mut (-4..=4).map(|q| near.0 + q as f64 / 4.0))?;
        (q < HUMP_LEFT).then_some(from + (d * 4.0).max(0.0) as u64)
    }

    pub fn take_off(&mut self, pts: &mut [Point], parts: &mut Parts) {
        for h in self.humps.iter_mut() {
            if h.at.is_none() {
                h.at = Some(Self::find(h, parts));
            }
            let Some(at) = h.at.flatten() else { continue };
            let less = |t: u64| if t < h.low { hump(h.volts, (t as f64 - at as f64) / 4.0) * 1e-6 } else { 0.0 };
            for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && (p.t + 1) * POINT > at.saturating_sub(100) && p.t * POINT < at + 700) {
                p.amps -= parts.take(p.t, less).unwrap_or_else(|| less(p.t * POINT + POINT / 2));
            }
        }
        for c in self.list.iter().filter(|c| c.on == Some(true)) {
            if !c.up {
                for p in pts.iter_mut().filter(|p| p.ok && p.range == 0 && c.has(p.t)) {
                    let k = (p.t - c.t0) as usize;
                    p.amps -= way_back(c.amps, k) * 1e-6;
                }
                continue;
            }
            // When exactly it reads again shows in the samples behind the edge: where the shape lies best, up to 2 us off. Its size never. Not so for the first
            // bump: a load that comes on with the change moved it, and 2 mA came out as 2.7.
            let swing = |us: f64| SWING.at(c.amps, c.volts, us);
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
                    None if c.amps < UNDER => under(c.amps, (at - c.began) as f64 / 4.0 + c.early),
                    _ => WAY_UP.at(c.amps, c.volts, (at - c.began) as f64 / 4.0 + c.early),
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
        self.humps.retain(|h| h.low / POINT >= t);
    }
}

impl Change {
    /// First point behind it.
    fn end(&self) -> u64 {
        let to = self.t0 + if !self.up { BACK } else { AGAIN.end as usize / POINT as usize + LONG } as u64;
        self.stop.map_or(to, |s| s.min(to))
    }

    fn has(&self, t: u64) -> bool {
        t >= self.t0 && t < self.end()
    }

    /// First point where OUT+ counts again.
    fn alone(&self) -> u64 {
        if self.up { self.end().min(self.again.map_or(self.t0 + if self.amps < UNDER { UNDER_LONG } else { ALONE } as u64, |a| a / POINT + LONG as u64)) } else { self.end() }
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
