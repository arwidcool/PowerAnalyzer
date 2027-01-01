// Entry: styles, then the app in an error boundary, then the splash fades (BetterSPICE main.tsx pattern).
import { render } from 'preact';
// Fonts: linked and preloaded in index.html.
import './styles/tokens.css';
import './styles/base.css';
import './styles/app.css';
import './styles/arc-rec.css';
import './styles/arc-disp.css';
import './styles/rev.css';
import './styles/volt.css';
import './styles/files.css';
import './styles/refs.css';
import './styles/lab.css';
import './styles/gaps.css';
import './styles/atlimit.css';
import './styles/logic.css';
import './styles/marks.css';
import './styles/f2.css';
import './styles/arrange.css';
import './styles/ux.css';
import './styles/side.css';
import './styles/cal.css';
import './state/theme';
import { App } from './shell/App';
import { ErrorBoundary } from './shell/ErrorBoundary';
import { keepAwake } from './state/awake';

keepAwake();

// No browser menu over the app (capture phase, BetterSPICE): text fields keep theirs for copy and paste.
document.addEventListener('contextmenu', e => {
  const t = e.target as HTMLElement;
  if (!t.closest('input, textarea, [contenteditable=""], [contenteditable="true"]')) e.preventDefault();
}, true);

render(<ErrorBoundary><App /></ErrorBoundary>, document.getElementById('app')!);

// Two frames: the first paint of the app is on screen before the splash fades.
requestAnimationFrame(() => requestAnimationFrame(() => {
  const s = document.getElementById('splash');
  if (!s) return;
  s.style.opacity = '0';
  setTimeout(() => s.remove(), 320);
}));
