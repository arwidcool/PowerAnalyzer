// Notices (mockup screen 54): every toast and fault is kept with its time, newest first, last 200, for this session
// (sessionStorage "pa.notices"). A notice is unread until the panel has been opened. showToast calls `noteNotice`.
import { signal, computed, effect } from '@preact/signals';
import type { ToastKind } from './ui';

export interface Notice { id: number; at: number; text: string; kind: ToastKind; detail?: string }
export const NOTICE_MAX = 200;
const KEY = 'pa.notices';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);

function load(): { list: Notice[]; seen: number } {
  if (automated || typeof sessionStorage === 'undefined') return { list: [], seen: 0 };
  try {
    const o = JSON.parse(sessionStorage.getItem(KEY) || '{}');
    const list = Array.isArray(o.list) ? (o.list as Notice[]).filter(n => n && typeof n.text === 'string').slice(-NOTICE_MAX) : [];
    return { list, seen: typeof o.seen === 'number' ? o.seen : 0 };
  } catch { return { list: [], seen: 0 }; }
}
const s0 = load();

/** Oldest first. */
export const notices = signal<Notice[]>(s0.list);
/** Id of the newest notice that was on screen when the panel was last open. */
export const seenId = signal<number>(s0.seen);
export const noticesOpen = signal(false);
let seq = s0.list.reduce((m, n) => Math.max(m, n.id), 0) + 1;

export const unreadCount = computed(() => notices.value.filter(n => n.id > seenId.value).length);

/** Keep one notice. The list holds the last 200. */
export function noteNotice(text: string, kind: ToastKind, detail?: string) {
  const l = notices.peek();
  notices.value = [...(l.length >= NOTICE_MAX ? l.slice(l.length - NOTICE_MAX + 1) : l), { id: seq++, at: Date.now(), text, kind, detail }];
}
export function clearNotices() { notices.value = []; seenId.value = seq - 1; }
export function markSeen() { const l = notices.peek(); if (l.length) seenId.value = l[l.length - 1].id; }
export function toggleNotices() { noticesOpen.value = !noticesOpen.value; }

effect(() => {
  if (automated) return;
  const v = JSON.stringify({ list: notices.value, seen: seenId.value });
  try { sessionStorage.setItem(KEY, v); } catch { /* storage off */ }
});
/** The newest id read before the panel was opened: rows above it are new. */
export const readBefore = signal(seenId.peek());
// Opening the panel reads everything in it, also what arrives while it is open.
let wasOpen = false;
effect(() => {
  const o = noticesOpen.value; void notices.value;
  if (o) { if (!wasOpen) readBefore.value = seenId.peek(); markSeen(); }
  wasOpen = o;
});
