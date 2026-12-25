// Several questions in one line. A question the unit refuses gives no answer and would shift the others: after such a line
// each is asked alone, and the refused ones stay alone from then on. They are asked on, their reason can go away.
const JOIN = 6;

export class Joined {
  private alone = new Set<string>();

  /** The answers in the order of `qs`, null for none. */
  async ask(qs: string[], one: (line: string) => Promise<string | null>): Promise<(string | null)[]> {
    const got = new Map<string, string | null>(), join = qs.filter(q => !this.alone.has(q));
    for (let i = 0; i < join.length; i += JOIN) {
      const part = join.slice(i, i + JOIN), a = part.length > 1 ? (await one(part.join(';')))?.split(';') : undefined;
      if (a?.length === part.length) { part.forEach((q, k) => got.set(q, a[k].trim())); continue; }
      for (const q of part) got.set(q, await one(q));
      const no = part.filter(q => got.get(q) === null);
      if (no.length < part.length) for (const q of no) this.alone.add(q); // all of them: the link, not the questions
    }
    for (const q of qs) if (!got.has(q)) {
      const a = await one(q); got.set(q, a);
      if (a !== null) this.alone.delete(q);
    }
    return qs.map(q => got.get(q) ?? null);
  }
}
