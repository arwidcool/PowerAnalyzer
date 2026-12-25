/** Ref for a field that appears on a click: focused and selected once. autofocus alone is ignored then. */
export const focusNow = (el: HTMLInputElement | null) => { if (el && !el.dataset.f) { el.dataset.f = '1'; el.focus(); el.select(); } };
