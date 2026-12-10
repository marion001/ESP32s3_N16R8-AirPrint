import assert from 'node:assert/strict';
import test from 'node:test';
import { batchPrintPlan, PRINT_BATCH_PAGES } from '../src/lib/print-batch.ts';

test('small jobs remain a single IPP print job with copies preserved', () => {
  assert.deepEqual(batchPrintPlan([0, 1], 3), [{ pages: [0, 1], copies: 3 }]);
  assert.deepEqual(batchPrintPlan([0, 1, 2, 3], 2), [{ pages: [0, 1, 2, 3], copies: 2 }]);
});

test('large multi-page jobs split into bounded collated batches', () => {
  const pages = Array.from({ length: PRINT_BATCH_PAGES * 2 + 1 }, (_, i) => i);
  const plan = batchPrintPlan(pages, 2);
  assert.equal(plan.length, 6);
  assert.deepEqual(plan.map((b) => b.pages), [
    [0, 1, 2, 3],
    [4, 5, 6, 7],
    [8],
    [0, 1, 2, 3],
    [4, 5, 6, 7],
    [8],
  ]);
  assert.ok(plan.every((b) => b.copies === 1));
});
