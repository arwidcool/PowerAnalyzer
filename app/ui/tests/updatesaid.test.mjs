// What the desktop app says after an update that was cut off.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, settle } from './dom.mjs';
import { built, state } from './app.mjs';

test('files that could not be put back are told, and a start that is needed', { skip: !built && 'wasm pkg not built' }, async () => {
  let recovered = null;
  const was = globalThis.__TAURI_INTERNALS__;
  globalThis.__TAURI_INTERNALS__ = { transformCallback: () => 0, async invoke(cmd) { return cmd === 'update_status' ? { version: '0.2.0', server: false, webapp: {}, recovered } : null; } };
  try {
    await state();
    const { UpdatePanel } = await import('../src/update/UpdatePanel.tsx?real');
    const { updateOpen } = await import('../src/update/state.ts');
    const said = async r => { recovered = r; updateOpen.value = false; const root = await draw(UpdatePanel); await new Promise(x => setTimeout(x, 2100)); updateOpen.value = true; await settle(); await settle(); return root.textContent; };
    assert.match(await said({ rolled_back: null, finished: null, not_put_back: { version: '0.3.0', from: '0.2.0', files: ['poweranalyzer.exe: in use'] } }), /Update to 0\.3\.0 was cut off\. 1 file is not back\. Start the app again\./);
    assert.match(await said({ rolled_back: '0.3.0', finished: null, start_again: true }), /The old version was put back\. Start the app again\./);
    assert.match(await said({ rolled_back: '0.3.0', finished: null }), /The old version was put back\./);
  } finally { globalThis.__TAURI_INTERNALS__ = was; }
});
