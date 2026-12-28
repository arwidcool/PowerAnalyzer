// The height the bottom panel starts with, until the user sets one. Pure, tests/dockheight.test.mjs.

/** Up to this window height the panel is made to fit what is in it. */
const LOW = 800;
/** Tabs and the tallest fixed content, Hardware and Trigger. */
const FULL = 280;
/** Least height of the graph above a docked panel. */
const GRAPH = 300;
export const isLow = (h: number) => h <= LOW;
/** Docked. `h`: the window, `top`: menu and bar, `std`: the height in a high window, `foot`: below the panel. */
export function dockDefault(h: number, top: number, std: number, foot: number): number {
  const less = Math.max(150, Math.min(std, std - (900 - h) / 2));
  return isLow(h) ? Math.max(less, Math.min(FULL, h - top - foot - GRAPH)) : less;
}
/** Slid out over the graph: a strip of that stays in sight. */
export const flyDefault = (h: number, top: number, std: number, foot: number) => (isLow(h) ? Math.max(150, Math.min(FULL, h - top - foot - 60)) : dockDefault(h, top, std, foot));
