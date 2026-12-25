// Icons from the approved mockup: the BetterSPICE set (20 grid, 1.6 stroke, square caps) plus new ones drawn the same way.
const P = {
  play: 'M5 3 L16 10 L5 17 Z', pause: 'M6 3 L6 17 M14 3 L14 17', power: 'M10 2 L10 9 M6 4.5 A7 7 0 1 0 14 4.5',
  fit: 'M2 7 L2 2 L7 2 M13 2 L18 2 L18 7 M18 13 L18 18 L13 18 M7 18 L2 18 L2 13',
  zin: 'M8.5 3 A5.5 5.5 0 1 0 8.5 14 A5.5 5.5 0 1 0 8.5 3 M12.5 12.5 L17 17 M6 8.5 L11 8.5 M8.5 6 L8.5 11',
  zout: 'M8.5 3 A5.5 5.5 0 1 0 8.5 14 A5.5 5.5 0 1 0 8.5 3 M12.5 12.5 L17 17 M6 8.5 L11 8.5',
  monitor: 'M3 4 L17 4 L17 13 L3 13 Z M10 13 L10 17 M6 17 L14 17',
  popout: 'M11 3 L17 3 L17 9 M17 3 L9 11 M14 12 L14 17 L3 17 L3 6 L8 6',
  cursor: 'M7 2 L7 18 M13 2 L13 18 M3 10 L7 10 M13 10 L17 10',
  download: 'M10 2 L10 13 M6 9 L10 13 L14 9 M3 17 L17 17',
  more: 'M4 10 L4.5 10 M10 10 L10.5 10 M16 10 L16.5 10',
  setup: 'M3 6 L17 6 M3 14 L17 14 M7 3 L7 9 M13 11 L13 17', reset: 'M4 10 A6 6 0 1 0 6 5.5 M3 2 L3 7 L8 7',
  zero: 'M10 4 A4 6 0 1 0 10 16 A4 6 0 1 0 10 4 M3 18 L17 18',
  rec: 'M10 4 A6 6 0 1 0 10 16 A6 6 0 1 0 10 4',
  // round 7 docking: to the left, right or bottom edge, float, dock back
  edgel: 'M3 3 L3 17 M16 10 L7 10 M10 6 L6 10 L10 14', edger: 'M17 3 L17 17 M4 10 L13 10 M10 6 L14 10 L10 14',
  edgeb: 'M3 17 L17 17 M10 4 L10 13 M6 10 L10 14 L14 10', float: 'M3 7 L13 7 L13 17 L3 17 Z M7 7 L7 3 L17 3 L17 13 L13 13',
  dockin: 'M3 3 L17 3 L17 17 L3 17 Z M3 12 L17 12',
  // sequence editor: open, save, add
  open: 'M2 5 L2 17 L16 17 L18 9 L5 9 L3 15 M2 5 L7 5 L9 7 L15 7 L15 9', save: 'M3 3 L14 3 L17 6 L17 17 L3 17 Z M6 3 L6 8 L13 8 L13 3 M6 17 L6 12 L14 12 L14 17',
  plus: 'M10 4 L10 16 M4 10 L16 10',
};
export type IconName = keyof typeof P;

export function Ico({ n }: { n: IconName }) {
  return (
    <span class="ico" style="display:inline-flex">
      <svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="square" stroke-linejoin="miter"><path d={P[n]} /></svg>
    </span>
  );
}
