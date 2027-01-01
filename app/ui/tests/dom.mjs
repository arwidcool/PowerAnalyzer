// Just enough of a page for Preact to draw a part of the app in Node: elements, text, attributes and events.
// `draw(vnode)` gives the root. `find(root, test)` finds elements, `fire(el, type, extra)` sends an event up from one.
import { h, render } from 'preact';

class El {
  constructor(name, type = 1) {
    Object.assign(this, { nodeType: type, localName: name, nodeName: name.toUpperCase(), tagName: name.toUpperCase(), childNodes: [], parentNode: null, attributes: [], dataset: {}, on: {}, scrollTop: 0, scrollHeight: 0, clientHeight: 400, clientWidth: 800, offsetWidth: 400, offsetHeight: 300 });
    if (name === 'input') this.value = '';
    this.style = { setProperty(k, v) { this[k] = v; }, cssText: '' };
  }
  get ownerDocument() { return document; }
  get firstChild() { return this.childNodes[0] ?? null; }
  get nextSibling() { const c = this.parentNode?.childNodes ?? []; return c[c.indexOf(this) + 1] ?? null; }
  get parentElement() { return this.parentNode; }
  get textContent() { return this.nodeType === 3 ? this.data : this.childNodes.map(c => c.textContent).join(''); }
  get isConnected() { let n = this; while (n.parentNode) n = n.parentNode; return n === document.body; }
  insertBefore(c, before) {
    c.parentNode?.removeChild(c);
    const i = before ? this.childNodes.indexOf(before) : -1;
    if (i < 0) this.childNodes.push(c); else this.childNodes.splice(i, 0, c);
    c.parentNode = this; return c;
  }
  appendChild(c) { return this.insertBefore(c, null); }
  removeChild(c) { const i = this.childNodes.indexOf(c); if (i >= 0) this.childNodes.splice(i, 1); c.parentNode = null; return c; }
  remove() { this.parentNode?.removeChild(this); }
  setAttribute(k, v) { this.removeAttribute(k); this.attributes.push({ name: k, value: String(v) }); }
  removeAttribute(k) { this.attributes = this.attributes.filter(a => a.name !== k); }
  getAttribute(k) { return this.attributes.find(a => a.name === k)?.value ?? null; }
  addEventListener(t, f, o) { (this.on[t.toLowerCase()] ??= []).push({ f, cap: o === true || !!o?.capture }); }
  removeEventListener(t, f) { t = t.toLowerCase(); this.on[t] = (this.on[t] ?? []).filter(x => x.f !== f); }
  contains(n) { for (; n; n = n.parentNode) if (n === this) return true; return false; }
  closest() { return null; }
  querySelector() { return null; }
  querySelectorAll() { return []; }
  getBoundingClientRect() { return { left: 0, top: 0, right: 400, bottom: 300, width: 400, height: 300 }; }
  focus() { document.activeElement = this; fire(this, 'focus'); fire(this, 'focusin'); }
  blur() { document.activeElement = document.body; fire(this, 'blur'); fire(this, 'focusout'); }
  select() { /* nothing to see */ }
}

const win = new El('window', 9);
const body = new El('body');
globalThis.document = Object.assign(new El('#document', 9), {
  body, documentElement: body, activeElement: body, defaultView: globalThis,
  createElement: n => new El(n), createElementNS: (_, n) => new El(n), createTextNode: t => Object.assign(new El('#text', 3), { data: t }),
});
globalThis.addEventListener = (t, f, o) => win.addEventListener(t, f, o);
globalThis.removeEventListener = (t, f) => win.removeEventListener(t, f);
globalThis.innerWidth ??= 1600; globalThis.innerHeight ??= 1000;
globalThis.ResizeObserver ??= class { observe() {} disconnect() {} };
globalThis.requestAnimationFrame ??= f => setTimeout(f, 0);
globalThis.cancelAnimationFrame ??= clearTimeout;

export const settle = () => new Promise(r => setTimeout(r, 60));
export function find(root, test) { const out = []; const go = n => { if (n.nodeType === 1 && test(n)) out.push(n); n.childNodes.forEach(go); }; go(root); return out; }
/** Window listeners of the capture phase, then the element and up, as a browser does. */
export function fire(el, type, extra = {}) {
  const e = { type, target: el, button: 0, defaultPrevented: false, stopped: false, preventDefault() { this.defaultPrevented = true; }, stopPropagation() { this.stopped = true; }, stopImmediatePropagation() { this.stopped = true; }, ...extra };
  const run = (n, cap) => { for (const l of [...(n.on[type] ?? [])]) if (cap === undefined || l.cap === cap) { e.currentTarget = n; l.f.call(n, e); } };
  run(win, true);
  for (let n = el; n && !e.stopped; n = type === 'focus' || type === 'blur' ? null : n.parentNode) run(n);
  if (!e.stopped) run(win, false);
  return e;
}
export async function draw(part, props = {}) { const root = new El('div'); body.appendChild(root); render(h(part, props), root); await settle(); return root; }
/** Types into a field, as the keyboard does. */
export async function typeIn(el, text) { el.value = text; fire(el, 'input'); await settle(); }
