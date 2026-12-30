# Key mats: print and casting guide

Two silicone mats make all 23 keys: the main mat with 20 keys and the side mat with 3. The same guide with more drawings is in [`key-mat-moulds-guide.pdf`](key-mat-moulds-guide.pdf).

![Render of the main key mat](pictures/mat-main.jpg)

## You need

| Item | Notes |
|---|---|
| Clear platinum silicone, Shore 25A | Mix 1:1, about 30 min pot life, for example EasyPlat ACQUA 25A. 35 to 40A for firmer side keys |
| Black silicone pigment | For the smoked look |
| White silicone pigment | Optional, for white legends |
| Clear acrylic lacquer | Seals the moulds |
| Scale | 0.1 g steps |
| Copper tape | 10 mm and 20 mm wide |
| Silicone adhesive | Sil-Poxy, or a little of the same silicone |

## How the keys work

Each key hangs on a thin cone of silicone, the web. When you press the key the web folds, and you feel a click. The copper tape under the key then joins the contacts on the board.

![Section through three keys in the closed mould, silicone in purple](pictures/section.jpg)

The cavity shapes the top of the keys. The lid sets the feel: `travel` is how far a key moves in mm, `web` is the thickness of the cone in mm.

## 1. Pick a lid

Print the three key test mould first. Its webs are 0.36, 0.48 and 0.60 mm, so you can feel the difference before you print the large parts.

Calculated force for a number key in 25A silicone:

| Travel | Web 0.36 | Web 0.44 | Web 0.52 |
|---|---|---|---|
| 1.04 mm | 148 g | 215 g | 286 g |
| 1.20 mm | 148 g | 215 g | 286 g |
| 1.52 mm | 160 g | 215 g | 295 g |

Start with travel 1.20 and web 0.36. More travel gives a clearer click. The real force depends on the print: 0.05 mm more web is about 35 % more force.

Use the same travel for the side lid, with web 0.48.

## 2. Print

| Part | Print | On the bed |
|---|---|---|
| `test3-cavity.stl` | 1, first | Turn 180 degrees about X, pockets up |
| `test3-lid-travel*.stl` | 1 | As it is |
| `main-cavity.stl` | 1 | Turn 180 degrees about X |
| `main-lid-travel*-web*.stl` | 1 of the 9 | As it is |
| `side-cavity.stl` | 1 | Turn 180 degrees about X |
| `side-lid-travel*-web*.stl` | 1 of the 9 | As it is |

Never mirror a part. The legends would come out backwards.

![Render of the main cavity](pictures/main-cavity.jpg)

![Render of the main lid](pictures/main-lid.jpg)

Settings for the finest surface, in PLA with a 0.4 mm nozzle:

| Setting | Value |
|---|---|
| Layer height | 0.08 mm, first layer 0.16 mm |
| Variable layer height | Off |
| Walls | 4, top and bottom at least 1.0 mm |
| Infill | 15 to 20 % |
| Supports | None |
| Ironing | On, top surfaces |
| Outer wall | About 50 mm/s, seam at the rear |
| Elephant foot compensation | 0.1 to 0.15 mm |

Two plates are ready to slice, in PETG with 0.2 mm layers, both for travel 1.52: `main-mould-plate-travel1.52-web0.44.3mf`, and `side-mould-and-ring-stencil-plate-travel1.52-web0.48.3mf` with the side mould and the [ring stencil](../jigs/copper-tape-jig/README.md#round-rings-with-the-stencil).

## 3. Prepare the moulds

1. Try the lid on the cavity. If the pins are tight, ream the lid holes to 3.4 mm.
2. Clear every vent: 1.0 mm under the keys, 1.2 mm between them, 1.5 mm at the ends of the side lid, 2.5 mm for the overflow.
3. The lid must sit flat. If it rocks, rub both faces on 400 grit paper on glass.
4. Do not sand inside the pockets, on the cones or on the lid flanks.
5. Spray two coats of clear acrylic lacquer. Let it dry for a full day.
6. Cure a spoonful of silicone on a sealed scrap for 24 hours. Some prints stop platinum silicone from curing.

## 4. Mix the silicone

| Mould | Weigh out |
|---|---|
| Main, travel 1.04 | 31 g |
| Main, travel 1.20 | 30.5 g |
| Main, travel 1.52 | 29.5 g |
| Side, any lid | 2.3 g |
| Test | 4.9 g. Mix at least 15 g |

**Smoked look.** Stir 0.10 g of black pigment into 10 g of part A. Add 0.9 to 3.0 g of this to a 30 g batch. Use the darkest mix that still lets the key light through.

**White legends, optional.** Mix 3 g of clear silicone with 2 to 3 % white pigment. Dab it into the legend grooves, then wipe the pocket floors clean with a plastic card. Wait until it is tacky, about 20 to 40 minutes, then pour the smoked silicone.

## 5. Cast

![Render of the cavity, key mat and lid apart](pictures/main-exploded.jpg)

1. Brush silicone into every pocket and round the legends.
2. Pour the rest from one corner. Remove the air in a vacuum chamber if you have one.
3. Lower the lid from one edge, like closing a book. A little silicone in every vent shows that the air is out.
4. Put 2 to 5 kg evenly on the lid. Do not use a vice.
5. Let it cure for the time in the silicone's datasheet.
6. Take the lid off first, then peel the mat out from a corner.
7. Cut off the small stubs under the keys, the overflow and any thin film round the edge. The long sides of the side keys must be free.

![Render of the underside of the main key mat](pictures/mat-underside.jpg)

## Copper tape

Cut the pieces with the [copper tape jig](../jigs/copper-tape-jig/README.md).

| Keys | Straight cut piece | Round ring |
|---|---|---|
| 0 to 9, point and DEL | 13.5 x 10 mm, 5 mm hole | 9.5 mm, 6.5 mm hole |
| OUTPUT | 21 x 17.4 mm, 5 mm hole | 14.5 mm, 6.5 mm hole |
| POWER | Octagon 16.2 mm, 5 mm hole | 14.5 mm, 6.5 mm hole |
| Soft keys, side keys | 11.5 x 6.5 mm, 5 mm hole | |
| ENTER | 3 pieces 11.5 x 6.5 mm, 5 mm hole | |

1. Roughen the underside of each key and wipe it with solvent. Tape adhesive alone holds poorly on silicone.
2. Glue each piece with silicone adhesive, copper side towards the board.
3. Keep the hole over the key light.
4. Keep the copper clean. Tinned tape tarnishes less.

## Fit

The mat lies between the front panel board and the front frame. Its four 3 mm holes go over the pins of the frame. The keys stand 2.7 mm out of the front.

![Render of the side key mat](pictures/mat-side.jpg)
