// What a recording is called on screen: "capture-20261227-065700" reads "Rec 2, 06:57". The number is given once
// and stays with the recording, also when another tab closes. Its file keeps its own name.
const given = new Map<string, number>();
let last = 0;
export function recName(name: string): string {
  const m = /^capture-\d{8}-(\d\d)(\d\d)\d\d(?:-\d+)?$/.exec(name);
  if (!m) return name;
  if (!given.has(name)) given.set(name, ++last);
  return `Rec ${given.get(name)}, ${m[1]}:${m[2]}`;
}
/** The recording before this one in tab order, else the one after. From Live the newest. */
export function prevRec(ids: number[], tab: number): number | null {
  const i = ids.indexOf(tab);
  return (i < 0 ? ids[ids.length - 1] : i > 0 ? ids[i - 1] : ids[1]) ?? null;
}
