import { lossMarks } from '@/state/missing';
/** What a span misses, next to its name. */
export const LossMarks = ({ s }: { s: Parameters<typeof lossMarks>[0] }) => <>{lossMarks(s).map(m => <em key={m.cls} class={m.cls} title={m.title}>{m.text}</em>)}</>;
