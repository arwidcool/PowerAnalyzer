// The filled traces on the graphics card: one box per column and part, drawn in one go and laid over the grid of the plot.
// As paths of the 2D canvas they were the largest part of a drawing. One WebGL2 canvas for every plot of the page. The page
// of the unit is plain HTTP: WebGL2 is there, WebGPU is not. Without it, or when the card takes it away, plot.ts draws the
// same boxes itself.
const FLOATS = 5;
/** Boxes of one trace: left, right, top, bottom in pixels of the screen, and how strong. */
export interface Boxes { c: string; /** Top and bottom of its pane, pixels of the screen. */ clip: [number, number]; from: number; to: number }

const VERT = `#version 300 es
layout(location=0) in vec4 r; layout(location=1) in float a; uniform vec2 size; uniform vec2 clip; out float s; flat out vec2 y;
void main() { y = vec2(max(r.z, clip.x), min(r.w, clip.y)); s = a;
  vec2 p = vec2((gl_VertexID & 1) == 0 ? r.x : r.y, (gl_VertexID & 2) == 0 ? floor(y.x) : ceil(y.y));
  gl_Position = y.y > y.x ? vec4(p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0, 1) : vec4(2, 2, 2, 1); }`;
// An edge between two pixels fills its part of the pixel, as the 2D canvas does.
const FRAG = `#version 300 es
precision highp float; in float s; flat in vec2 y; uniform vec4 color; uniform float high; out vec4 o;
void main() { float t = high - gl_FragCoord.y - 0.5; o = color * (s * clamp(min(t + 1.0, y.y) - max(t, y.x), 0.0, 1.0)); }`;

export class GlTraces {
  private gl: WebGL2RenderingContext | null = null; private cv: HTMLCanvasElement | null = null;
  private prog: WebGLProgram | null = null; private ready = false; private soon: { COMPLETION_STATUS_KHR: number } | null = null;
  private u: Record<string, WebGLUniformLocation | null> = {}; private room = 0;
  private data = new Float32Array(FLOATS * 8192); private n = 0; private list: Boxes[] = [];
  /** Why the 2D canvas draws, '' while the card does. */
  why = '';

  private build() {
    const gl = this.gl!, p = this.prog = gl.createProgram()!;
    this.ready = false; this.room = 0; this.soon = gl.getExtension('KHR_parallel_shader_compile') as never;
    for (const [k, t] of [[gl.VERTEX_SHADER, VERT], [gl.FRAGMENT_SHADER, FRAG]] as const) { const s = gl.createShader(k)!; gl.shaderSource(s, t); gl.compileShader(s); gl.attachShader(p, s); }
    gl.linkProgram(p);
  }
  private open() {
    if (this.cv) return;
    this.cv = document.createElement('canvas');
    const gl = this.gl = this.cv.getContext('webgl2', { alpha: true, antialias: false, depth: false, premultipliedAlpha: true, failIfMajorPerformanceCaveat: true });
    if (!gl) { this.why = 'none'; return; }
    this.cv.addEventListener('webglcontextlost', e => { e.preventDefault(); this.ready = false; this.why = 'lost'; });
    this.cv.addEventListener('webglcontextrestored', () => { this.why = ''; this.build(); });
    this.build();
  }
  /** Starts a drawing. False: the 2D canvas draws. The program is built beside the page: until it is there too. */
  begin(): boolean {
    this.open(); const gl = this.gl;
    if (!gl || this.why || !this.prog || gl.isContextLost()) return false;
    if (!this.ready) {
      if (this.soon && !gl.getProgramParameter(this.prog, this.soon.COMPLETION_STATUS_KHR)) return false;
      if (!gl.getProgramParameter(this.prog, gl.LINK_STATUS)) { if (!gl.isContextLost()) { this.why = gl.getProgramInfoLog(this.prog) || 'program'; console.warn('Plot drawn without WebGL:', this.why); } return false; }
      gl.useProgram(this.prog); for (const k of ['size', 'clip', 'color', 'high']) this.u[k] = gl.getUniformLocation(this.prog, k);
      gl.bindVertexArray(gl.createVertexArray()); gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
      for (const k of [0, 1]) { gl.enableVertexAttribArray(k); gl.vertexAttribDivisor(k, 1); }
      gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA); gl.clearColor(0, 0, 0, 0);
      this.ready = true;
    }
    this.n = 0; this.list = [];
    return true;
  }
  /** The boxes added from here on are one trace. */
  trace(c: string, clip: [number, number]) { this.list.push({ c, clip, from: this.n, to: this.n }); }
  box(x0: number, x1: number, y0: number, y1: number, a: number) {
    let d = this.data; const o = this.n * FLOATS;
    if (o + FLOATS > d.length) { const was = d; d = this.data = new Float32Array(was.length * 2); d.set(was); }
    d[o] = x0; d[o + 1] = x1; d[o + 2] = y0; d[o + 3] = y1; d[o + 4] = a; this.list[this.list.length - 1].to = ++this.n;
  }
  /** Draws them and lays them over `g`, a canvas of `w` by `h` pixels. False: nothing was drawn. */
  put(g: CanvasRenderingContext2D, w: number, h: number): boolean {
    const gl = this.gl!, cv = this.cv!;
    if (!this.n) return true;
    if (gl.isContextLost()) return false;
    // It only grows: the plots of a page have different sizes, a new one each time would be made anew.
    if (cv.width < w || cv.height < h) { cv.width = Math.max(cv.width, w); cv.height = Math.max(cv.height, h); }
    const W = cv.width, H = cv.height, u = this.u;
    gl.viewport(0, 0, W, H); gl.clear(gl.COLOR_BUFFER_BIT); gl.uniform2f(u.size, W, H); gl.uniform1f(u.high, H);
    const part = this.data.subarray(0, this.n * FLOATS);
    if (this.room < part.length) { this.room = this.data.length; gl.bufferData(gl.ARRAY_BUFFER, this.room * 4, gl.STREAM_DRAW); }
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, part);
    for (const t of this.list) {
      if (t.to === t.from) continue;
      const [r, b, l, a] = rgba(t.c), at = t.from * FLOATS * 4;
      gl.uniform4f(u.color, r * a, b * a, l * a, a); gl.uniform2f(u.clip, t.clip[0], t.clip[1]);
      gl.vertexAttribPointer(0, 4, gl.FLOAT, false, FLOATS * 4, at); gl.vertexAttribPointer(1, 1, gl.FLOAT, false, FLOATS * 4, at + 16);
      gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, t.to - t.from);
    }
    if (gl.isContextLost()) return false;
    g.save(); g.setTransform(1, 0, 0, 1, 0, 0); g.globalAlpha = 1; g.drawImage(cv, 0, 0, w, h, 0, 0, w, h); g.restore();
    return true;
  }
}

const known = new Map<string, [number, number, number, number]>(); let tiny: CanvasRenderingContext2D | null = null;
/** A colour of the style sheet as shares of 1. */
function rgba(c: string): [number, number, number, number] {
  let v = known.get(c); if (v) return v;
  const h = /^#([0-9a-f]{6})$/i.exec(c);
  if (h) { const n = parseInt(h[1], 16); v = [(n >> 16) / 255, (n >> 8 & 255) / 255, (n & 255) / 255, 1]; }
  else {
    if (!tiny) { const cv = document.createElement('canvas'); cv.width = cv.height = 1; tiny = cv.getContext('2d', { willReadFrequently: true })!; }
    tiny.clearRect(0, 0, 1, 1); tiny.fillStyle = c; tiny.fillRect(0, 0, 1, 1); const d = tiny.getImageData(0, 0, 1, 1).data; v = [d[0] / 255, d[1] / 255, d[2] / 255, d[3] / 255];
  }
  if (known.size > 200) known.clear();
  known.set(c, v); return v;
}
