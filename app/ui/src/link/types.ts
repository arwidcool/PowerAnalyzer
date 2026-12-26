/** How the UI reaches the unit. Three ways, one contract:
 *  desktop: Tauri commands to Rust (pa-link), which talks SCPI 5025 and stream 5026 over Ethernet (USB 3.0 later)
 *  device:  the web app served by the unit itself, WebSockets back to the same unit (docs/DEVICE-WEB.md)
 *  demo:    made-up PAS1 frames, no unit, for development and the mockups */
export type LinkKind = 'desktop' | 'device' | 'demo';

export interface Link {
  kind: LinkKind;
  /** Where it is connected, for the status bar. */
  where: string;
  /** The same unit as before: its stream goes on after the history. */
  kept?: boolean;
  /** Its number in the live core. */
  id: number;
  /** The unit takes settings from this link while another client drives it. */
  takes?: boolean;
  /** Send one SCPI line. Queries (ending in ?) resolve with the answer, commands with "". */
  scpi(line: string): Promise<string>;
  /** Raw PAS1 stream bytes, any chunk size. Returns a stop function. */
  onStream(cb: (bytes: Uint8Array) => void): () => void;
  /** Runs when the unit says that a setting changed, at its front panel or by another program. */
  onChange?(cb: () => void): void;
  /** Runs when the stream stops coming, judged where the bytes arrive. */
  onLost?(cb: () => void): void;
  close(): void;
}
