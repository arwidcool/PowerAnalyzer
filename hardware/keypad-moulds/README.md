# Key mat moulds

Two part moulds for the silicone key mats: main keys and side keys.

**How to print, cast and finish them: [casting guide](CASTING-GUIDE.md)**, also as a [PDF with more drawings](key-mat-moulds-guide.pdf).

![Render of the cavity, key mat and lid apart](pictures/main-exploded.jpg)

| Files | What it is | Print |
|---|---|---|
| `stl/main-cavity.stl` | Main mould, key side | 1 |
| `stl/main-lid-travel*-web*.stl` | Main mould lid | 1 of the 9 |
| `stl/side-cavity.stl` | Side mould, key side | 1 |
| `stl/side-lid-travel*-web*.stl` | Side mould lid | 1 of the 9 |
| `stl/test3-*.stl` | Three key test mould | Optional |
| `main-mould-plate-travel1.52-web0.44.3mf` | Main cavity and one lid. Set for PETG, 0.2 mm layers, 2 walls, 50 % infill, supports and brim | |
| `side-mould-and-ring-stencil-plate-travel1.52-web0.48.3mf` | Side cavity, one lid and the ring stencil for the copper tape. PETG, 0.2 mm layers | |
| `scad/` | OpenSCAD sources. Legends use the Barlow Bold font | |
| `key-mats/` | Models of the cast silicone mats | Not for printing |
| `source/` | `python moulds.py` writes the `.scad` files to `source/out/` | |

The lid sets the key feel. `travel` is the key travel in mm, `web` is the thickness in mm of the silicone that bends.

Turn each cavity 180 degrees about X. Lids print as they are. Never mirror a part.

Cast in clear platinum silicone, 25A. Seal the mould first and test that the silicone cures on it. A main mat takes about 31 g, a side mat about 2.3 g.

Put copper tape under each key. Cut it with the [copper tape jig](../jigs/copper-tape-jig/README.md).
