// The Send view after another program, or the Console tab, gave the bus other settings: its own go out again first. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('UART: another speed set from elsewhere does not stay for the next bytes', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), U = await import('../src/state/unit.ts'), L = await import('../src/state/logic.ts');
  let conf = '9600,8,N,1', mode = 'OFF'; const wrote = [];
  const one = c => c === 'DIG:UART:CONF?' ? conf : c === 'DIG:MODE?' ? mode : c === 'DIG:ENAB?' ? '1' : c === 'DIG:LIST?' ? 'OFF' : c.endsWith('?') ? '0' : (c.startsWith('DIG:UART:CONF ') ? conf = c.slice(14) : c.startsWith('DIG:MODE ') ? mode = c.slice(9) : c.startsWith('DIG:UART:WRIT') && wrote.push(conf), null);
  S.link.value = { id: 7, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, scpi: async line => line.split(';').map(one).filter(x => x !== null).join(';') };
  U.caps.value = new Set(['DIGIO', 'DIGBUS', 'DIGLIST']);
  const send = () => L.transfer('UART', ['DIG:UART:WRIT 41'], [0x41], 'none');
  assert.equal(await send(), true, JSON.stringify(L.log.value));
  await S.link.value.scpi('DIG:UART:CONF 9600,8,N,1'); // a script, or typed in the Console tab
  assert.equal(await send(), true);
  assert.deepEqual(wrote, ['115200,8,N,1', '115200,8,N,1']);
});
