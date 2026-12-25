// First start on a small window (screen 55): the left pane starts folded and the dock starts as a strip. Read once, before
// anything saves a layout; a saved layout or view always wins.
const has = (k: string) => { try { return localStorage.getItem(k) !== null; } catch { return true; } };
/** Nothing of this app was ever saved here. */
export const firstStart = !['pa.view', 'pa.layout.v1', 'pa.panes.size', 'pa.news'].some(has);
export const smallFirstStart = typeof location !== 'undefined'
  && !['pa.view', 'pa.layout.v1', 'pa.panes.size'].some(has)
  && (innerWidth < 1500 || innerHeight < 850);
