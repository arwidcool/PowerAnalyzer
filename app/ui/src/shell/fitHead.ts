// Measures what stands over the plot (tabs, banners, legend), as it wraps and folded, for the fit of the panes
// (state/fitpanes.ts). Watched on the plot's own column, in the main window.
import { headSize, fitted_ } from './Dock';

let watch: (() => void) | null = null;
export function fitHead(el: HTMLDivElement | null) {
  watch?.(); watch = null;
  if (!el || el.ownerDocument !== document || typeof ResizeObserver === 'undefined') return;
  let wide = 0;
  const measure = () => {
    // Another width wraps differently: unfold once and measure again. The offset width, a scrollbar does not count.
    if (el.offsetWidth !== wide) {
      wide = el.offsetWidth;
      if (fitted_().fold) { const h = headSize.peek(); headSize.value = { ...h, full: h.folded }; return; }
    }
    const plot = el.querySelector('[data-plot]');
    if (!plot) return;
    const head = Math.ceil(plot.getBoundingClientRect().top - el.getBoundingClientRect().top + el.scrollTop), was = headSize.peek();
    const key = fitted_().fold ? 'folded' as const : 'full' as const;
    if (head > 0 && Math.abs(was[key] - head) > 1) headSize.value = { ...was, [key]: head };
  };
  const size = new ResizeObserver(measure);
  const all = () => { size.disconnect(); size.observe(el); for (const e of el.querySelectorAll('.doctabs, .legend, .banner, .vstrip, .plotwrap, [data-plot]')) size.observe(e); measure(); };
  const kids = new MutationObserver(all);
  kids.observe(el, { childList: true }); all();
  watch = () => { size.disconnect(); kids.disconnect(); };
}
