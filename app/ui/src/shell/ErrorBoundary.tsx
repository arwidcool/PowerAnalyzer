import { Component, Fragment, type ComponentChildren } from 'preact';
import { activity } from '@/state/ui';

/** Keeps a crash in one part of the UI from blanking the window. Shows the error, never hides it. */
export class ErrorBoundary extends Component<{ children: ComponentChildren }, { error: Error | null }> {
  state = { error: null as Error | null };
  componentDidCatch(error: Error) { this.setState({ error }); console.error(error); }
  render() {
    const e = this.state.error;
    if (!e) return this.props.children;
    return <div class="crash"><b>Something broke.</b><pre>{e.message}</pre><button onClick={() => location.reload()}>Reload</button></div>;
  }
}

/** One per panel (left, right, plot, dock): a crash in it shows its error and Reload panel, the rest keeps working. */
export class PanelBoundary extends Component<{ name: string; children?: ComponentChildren }, { error: Error | null; n: number }> {
  state = { error: null as Error | null, n: 0 };
  static getDerivedStateFromError(error: unknown) { return { error: error instanceof Error ? error : new Error(String(error)) }; }
  componentDidCatch(error: unknown) {
    console.error(`[${this.props.name}]`, error);
    // kept in the Activity tab (and so in Report a problem), as BetterSPICE sinks it to its Console
    activity.value = [...activity.peek(), { at: Date.now(), text: `${this.props.name} stopped: ${error instanceof Error ? error.message : String(error)}`, kind: 'error' }];
  }
  render() {
    const { error, n } = this.state;
    if (error) return (
      <div class="panel-error" role="alert" data-panel={this.props.name}>
        <b>{this.props.name} stopped after an error</b>
        <span class="panel-error-msg" title={error.message}>{error.message.slice(0, 200)}</span>
        <button class="btn2 sm" onClick={() => this.setState({ error: null, n: n + 1 })}>Reload panel</button>
      </div>
    );
    return <Fragment key={n}>{this.props.children}</Fragment>;
  }
}
