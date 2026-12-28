// A rail name picked: the slide-out scrolls to that section.
const HEAD = 'h2,h3,.foldh b';

function find(el: HTMLElement, name: string): HTMLElement | null {
  if (name === 'Statistics') return el.querySelector('.ltabs-wrap');
  const h = [...el.querySelectorAll(HEAD)].find(x => x.textContent?.startsWith(name)) as HTMLElement | undefined;
  if (h) return h.closest('.fold, .sec, .panel');
  return name === 'Readings' ? el.querySelector('.ihead') : null;
}
/** Once per name. Parts of a recording's pane are made one by one, so look again for a while. */
export function scrollToSec(el: HTMLElement, name: string) {
  const body = el.querySelector<HTMLElement>('.sbody, .lbody');
  if (!body || body.dataset.at === name) return;
  body.dataset.at = name;
  const w = el.ownerDocument.defaultView!;
  let left = 8;
  const go = () => {
    const sec = find(el, name);
    if (sec) body.scrollTop += sec.getBoundingClientRect().top - body.getBoundingClientRect().top;
    if (--left > 0 && body.dataset.at === name) w.setTimeout(go, 60);
  };
  w.setTimeout(go, 0);
}
