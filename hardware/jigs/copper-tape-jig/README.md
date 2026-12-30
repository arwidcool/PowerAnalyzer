# Copper tape jig

Drills and marks the copper tape pieces for the keys.

PETG, 0.4 mm nozzle, 0.2 mm layers, no supports.

| File | Print |
|---|---|
| `drill-and-mark-jig-petg.3mf` | Base and lid, ready to slice. About 40 g |
| `base.stl`, `lid.stl` | 1 each |
| `ring-stencil.stl` | Optional, to draw round rings with a pencil. Pencil side on the bed |

Hardware: 2 M3 x 4 heat-set inserts, 4.2 mm outside, 2 M3 x 8 countersunk screws, a 5 mm drill, copper tape 10 mm and 20 mm wide.

## Drill and mark

1. Push the inserts into the base.
2. Lay the tapes between the rails and push them to the stop, paper side up, the 20 mm tape in the wide lane.
3. Fit the lid and both screws.
4. Put scrap wood under the jig. The drill goes right through.
5. Drill the 15 holes slowly. PETG melts.
6. Draw through every slot with a sharp pencil.
7. Take the tapes out and cut on the lines with scissors.

Two fills make a full set: 12 pieces for the number keys and DEL, 11 for the soft keys, side keys and ENTER, one for OUTPUT and one for POWER. The 20 mm tape is needed once.

## Round rings with the stencil

1. Slide the tape into the groove to the stop, paper side against the stencil. The big rings need two tapes side by side.
2. Turn it over and draw both circles in each window.
3. Take the tape out, join the three gaps and cut.

Small rings are 9.5 mm outside, big rings 14.5 mm, holes 6.5 mm.

Which key takes which piece: [casting guide](../../keypad-moulds/CASTING-GUIDE.md#copper-tape).

Source: `source/jig.py` and `source/ring-stencil.scad`.
