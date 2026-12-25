// Which panels start at the edge so the whole plot stays in sight (screens 32 and 55). Only while the user has not
// picked a layout.
export function edgesFor(w: number, h: number, libMini: boolean): { lib: boolean; side: boolean; dock: boolean } {
  return { lib: w < 1200 && !libMini, side: w < 1340, dock: w < 1340 || h < 760 };
}
