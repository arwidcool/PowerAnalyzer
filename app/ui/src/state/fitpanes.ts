// Which panels start at the edge so the whole plot stays in sight (screens 32 and 55). Only while the user has not
// picked a layout.
export function edgesFor(w: number, h: number, libMini: boolean): { lib: boolean; side: boolean; dock: boolean } {
  return { lib: w < 1200 && !libMini, side: w < 1340, dock: w < 1340 || h < 760 };
}

/* The panes as they are shown in a window too small for the sizes kept: nothing is saved, a larger window has them
 * again. The dock gives way first, the side panes go to their rails, the head of the plot folds to one row each. */
export const MID_W = 480, PLOT_MIN = 220, PLOT_WANT = 340, DOCK_LEAST = 120, RAIL = 30;
export interface FitIn {
  w: number; h: number; /** Menu and bar above, status bar below. */ top: number; foot: number;
  /** Height of what stands over the plot: as it wraps, and folded. */ head: number; folded: number;
  /** Height the tracks and their axis need without scrolling. */ plot?: number;
  /** The docked sizes wanted, null for a pane on its rail or in its own window. */ lib: number | null; side: number | null; dock: number | null;
}
export interface Fit { lib: number; side: number; dock: number; /** Railed here for lack of room. */ libRail: boolean; sideRail: boolean; dockRail: boolean; fold: boolean }
export function fitPanes(i: FitIn): Fit {
  let lib = i.lib ?? RAIL, side = i.side ?? RAIL;
  const sideRail = i.side !== null && i.w - lib - side < MID_W;
  if (sideRail) side = RAIL;
  const libRail = i.lib !== null && i.w - lib - side < MID_W;
  if (libRail) lib = RAIL;
  const mid = i.h - i.top - i.foot;
  let dock = RAIL, dockRail = false, fold = mid - RAIL - i.head < PLOT_MIN;
  if (i.dock !== null) {
    // The plot gets its axis in sight where the dock can spare that, never less than PLOT_MIN.
    let plot = Math.max(PLOT_MIN, Math.min(PLOT_WANT, i.plot ?? PLOT_MIN));
    if (mid - i.head - plot < Math.min(i.dock, DOCK_LEAST)) plot = PLOT_MIN;
    let room = mid - i.head - plot;
    fold = room < Math.min(i.dock, DOCK_LEAST);
    if (fold) room = mid - i.folded - plot;
    dockRail = room < Math.min(i.dock, DOCK_LEAST);
    if (!dockRail) dock = Math.min(i.dock, room);
    else fold = mid - RAIL - i.head < PLOT_MIN;
  }
  return { lib, side, dock, libRail, sideRail, dockRail, fold };
}
