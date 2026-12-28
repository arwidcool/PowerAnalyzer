import { test } from 'node:test';
import assert from 'node:assert/strict';
import { job, startJob, Cancelled } from '../src/state/job.ts';

test('the share shows in whole percent steps', () => {
  const j = startJob('Opening a');
  assert.equal(job.value.share, null);
  j.at(0.5); j.at(0.502);
  assert.equal(job.value.share, 0.5);
  j.at(2);
  assert.equal(job.value.share, 1);
  j.end();
  assert.equal(job.value, null);
});
test('Cancel stops the work at its next report', () => {
  const j = startJob('Cropping b');
  j.at(0.1);
  job.value.cancel();
  assert.equal(job.value.asked, true);
  assert.throws(() => j.at(0.2), Cancelled);
  j.end();
  assert.equal(job.value, null);
});
test('a job that ends late leaves the newer one on screen', () => {
  const a = startJob('a'), b = startJob('b');
  a.end(); a.at(0.5);
  assert.equal(job.value.text, 'b');
  b.end();
});
