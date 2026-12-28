// Arrange mode, and "View > Reset layout": on their own, so the panes (shell/Dock.tsx) need nothing else of the layout.
import { signal } from '@preact/signals';

export const arranging = signal(false);
export const onLayoutReset: (() => void)[] = [];
