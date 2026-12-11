import { test } from 'node:test';
import assert from 'node:assert/strict';
import {
  applyToneToImageData,
  buildToneLut,
  nupSheets,
  nupSlotRect,
  selectPages,
} from '../src/lib/print-options.ts';

test('selectPages filters odd/even by 1-based page number and reverses cleanly', () => {
  const pages = [0, 1, 2, 3, 4];
  assert.deepEqual(selectPages(pages, 'all', false), [0, 1, 2, 3, 4]);
  assert.deepEqual(selectPages(pages, 'all', true), [4, 3, 2, 1, 0]);
  assert.deepEqual(selectPages(pages, 'odd', false), [0, 2, 4]);
  assert.deepEqual(selectPages(pages, 'even', false), [1, 3]);
  assert.deepEqual(selectPages(pages, 'even', true), [3, 1]);
  assert.deepEqual(selectPages([1, 2, 3, 4], 'odd', false), [2, 4]);
});

test('nupSheets groups pages into 1, 2, and 4 per sheet', () => {
  assert.deepEqual(nupSheets([0, 1, 2], 1), [[0], [1], [2]]);
  assert.deepEqual(nupSheets([0, 1, 2], 2), [[0, 1], [2]]);
  assert.deepEqual(nupSheets([0, 1, 2, 3, 4], 4), [[0, 1, 2, 3], [4]]);
});

test('nupSlotRect splits printable area without overlap', () => {
  const area = { x: 10, y: 20, w: 200, h: 300 };
  const s0 = nupSlotRect(0, 2, area, 10);
  const s1 = nupSlotRect(1, 2, area, 10);
  assert.equal(s0.h, 145);
  assert.equal(s1.y, 20 + 145 + 10);
  assert.equal(s1.y + s1.h, area.y + area.h);

  const q0 = nupSlotRect(0, 4, area, 10);
  const q3 = nupSlotRect(3, 4, area, 10);
  assert.equal(q0.w, 95);
  assert.equal(q0.h, 145);
  assert.equal(q3.x + q3.w, area.x + area.w);
  assert.equal(q3.y + q3.h, area.y + area.h);
});

test('buildToneLut returns null for neutral and preserves pure white', () => {
  assert.equal(buildToneLut(0, 0), null);
  const darker = buildToneLut(20, 15)!;
  assert.equal(darker[255], 255);
  assert.ok(darker[160] < 160, 'positive darkness must darken midtones');
  const px = new Uint8ClampedArray([255, 255, 255, 255, 160, 160, 160, 255]);
  applyToneToImageData(px, darker);
  assert.deepEqual([...px.slice(0, 4)], [255, 255, 255, 255]);
  assert.ok(px[4] < 160 && px[7] === 255);
});
