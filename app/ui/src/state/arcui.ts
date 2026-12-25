// Open state of the recording screens (Recording info, Downsample, History, Rename, Save project).
import { signal, computed } from '@preact/signals';
import { saveDlg } from './project';

export const infoFor = signal<number | null>(null);
export const downFor = signal<number | null>(null);
export const renameFor = signal<number | null>(null);
export const histOpen = signal(false);
/** True while a dialog of these screens is open: keys that act on the app wait. */
export const arcBlocking = computed(() => saveDlg.value || renameFor.value !== null);
export function closeArc() { infoFor.value = null; downFor.value = null; histOpen.value = false; renameFor.value = null; saveDlg.value = false; }
