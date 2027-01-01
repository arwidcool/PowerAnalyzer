/** The name of a control is the text at the start of its row: screen readers read it with the value. Used as its ref. */
export function named(el: HTMLElement | null) {
  if (!el || el.getAttribute('aria-label')) return;
  const row = el.closest('.frow, .srow'), t = row?.querySelector('.nm') ?? row?.firstElementChild;
  const n = t && !t.contains(el) ? t.textContent?.trim() : '';
  if (n) el.setAttribute('aria-label', n);
}
