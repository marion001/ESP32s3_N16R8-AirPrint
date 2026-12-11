// Pure print-option helpers (no relative imports so Node test runner can import directly).

export type PageSubset = 'all' | 'odd' | 'even';
export type NupCount = 1 | 2 | 4;
export type MarginMode = 'normal' | 'narrow' | 'wide';

export interface Rect {
  x: number;
  y: number;
  w: number;
  h: number;
}

// Filters a 0-based page list by 1-based odd/even page numbers and optional reverse order.
export function selectPages(pages: number[], subset: PageSubset, reverse: boolean): number[] {
  let out = pages.filter((p) => {
    const num = p + 1;
    if (subset === 'odd') return num % 2 === 1;
    if (subset === 'even') return num % 2 === 0;
    return true;
  });
  if (reverse) out = [...out].reverse();
  return out;
}

// Groups ordered page indices into N-up physical sheets.
export function nupSheets(pages: number[], nup: NupCount): number[][] {
  if (nup === 1) return pages.map((p) => [p]);
  const sheets: number[][] = [];
  for (let i = 0; i < pages.length; i += nup) {
    sheets.push(pages.slice(i, i + nup));
  }
  return sheets;
}

// Computes the target rectangle (in points) for a slot inside the printable area.
export function nupSlotRect(slot: number, nup: NupCount, area: Rect, gap: number): Rect {
  if (nup === 1) return { ...area };
  if (nup === 2) {
    const h = (area.h - gap) / 2;
    return {
      x: area.x,
      y: area.y + (slot === 0 ? 0 : h + gap),
      w: area.w,
      h,
    };
  }
  const cols = 2;
  const rows = 2;
  const col = slot % cols;
  const row = Math.floor(slot / cols) % rows;
  const w = (area.w - gap) / cols;
  const h = (area.h - gap) / rows;
  return {
    x: area.x + col * (w + gap),
    y: area.y + row * (h + gap),
    w,
    h,
  };
}

// Builds a 256-entry tone LUT for monochrome/color darkness and contrast tweaks.
// darkness: -30 (lighter) .. +30 (darker ink), contrast: -30 .. +30.
// Keeps pure white (255) untouched so page backgrounds never fog gray.
export function buildToneLut(darkness: number, contrast: number): Uint8Array | null {
  const d = Math.max(-30, Math.min(30, Math.round(darkness)));
  const c = Math.max(-30, Math.min(30, Math.round(contrast)));
  if (d === 0 && c === 0) return null;
  const lut = new Uint8Array(256);
  const slope = 1 + c / 45;
  const shift = -d * 2.2;
  for (let i = 0; i < 255; i++) {
    const v = (i - 128) * slope + 128 + shift;
    lut[i] = Math.max(0, Math.min(255, Math.round(v)));
  }
  lut[255] = 255;
  return lut;
}

export function applyToneToImageData(rgba: Uint8ClampedArray, lut: Uint8Array): void {
  for (let i = 0; i < rgba.length; i += 4) {
    rgba[i] = lut[rgba[i]];
    rgba[i + 1] = lut[rgba[i + 1]];
    rgba[i + 2] = lut[rgba[i + 2]];
  }
}
