// Why there is no link, what to do about it, and the one button that does it. Pure, tests/linkwhy.test.mjs.
export interface LinkWhy { title: string; fix: string; act: 'retry' | 'connect' }

/** `error`: what the link said. `where`: the unit that was tried, null when not known. */
export function linkWhy(error: string, where: string | null): LinkWhy {
  const at = where && where !== 'demo' ? where : 'the unit';
  if (error.startsWith('The unit is open in another page.')) return { title: 'The unit is open in another page.', fix: 'Close that page.', act: 'retry' };
  if (/^No (live stream|samples) from the unit/.test(error)) return { title: 'The unit answers but sends no samples.', fix: 'Restart the unit.', act: 'retry' };
  if (/^No link to the unit/.test(error)) return { title: `No answer from ${at}.`, fix: 'Check power and network.', act: 'retry' };
  if (/^Link lost/.test(error)) return { title: `Link to ${at} lost.`, fix: 'Check power and network.', act: 'retry' };
  if (error === 'Disconnected.') return { title: 'Disconnected.', fix: '', act: 'connect' };
  return { title: error.replace(/\.*$/, '.'), fix: '', act: 'connect' };
}
