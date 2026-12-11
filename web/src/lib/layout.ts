// Paper sizes and where content goes on the sheet. Units: PostScript points
// (1/72 in), origin top left, y down.

export type PaperId =
  | 'a4'
  | 'letter'
  | 'legal'
  | 'b5'
  | 'executive'
  | 'a5'
  | 'a6'
  | 'prc16k'
  | 'env_dl'
  | 'env_c5'
  | 'env_10'
  | 'env_monarch'
  | 'index_3x5';

export type Fit = 'fit' | 'fill' | 'actual';
export type Orientation = 'auto' | 'portrait' | 'landscape';
export type Rotation = 0 | 90 | 180 | 270; // clockwise
export type PaperGroup = 'standard' | 'envelope';

export interface PaperSpec {
  name: string;
  pwg: string;
  mm: string;
  group: PaperGroup;
  w: number;
  h: number;
  wIn: number;
  hIn: number;
  note?: string;
}

const mmPaper = (
  name: string,
  pwg: string,
  wMm: number,
  hMm: number,
  group: PaperGroup = 'standard',
  note?: string,
): PaperSpec => ({
  name,
  pwg,
  mm: `${wMm} × ${hMm} mm`,
  group,
  w: (wMm / 25.4) * 72,
  h: (hMm / 25.4) * 72,
  wIn: wMm / 25.4,
  hIn: hMm / 25.4,
  note,
});

const inPaper = (
  name: string,
  pwg: string,
  wIn: number,
  hIn: number,
  mm: string,
  group: PaperGroup = 'standard',
  note?: string,
): PaperSpec => ({
  name,
  pwg,
  mm,
  group,
  w: wIn * 72,
  h: hIn * 72,
  wIn,
  hIn,
  note,
});

export const PAPERS: Record<PaperId, PaperSpec> = {
  a4: mmPaper('A4', 'iso_a4_210x297mm', 210, 297),
  a5: mmPaper('A5', 'iso_a5_148x210mm', 148, 210),
  a6: mmPaper(
    'A6',
    'iso_a6_105x148mm',
    105,
    148,
    'standard',
    'A6: nạp cạnh ngắn 105 mm vào trước. LBP2900 dùng kích thước tùy chỉnh, cần thử kéo giấy thực tế.',
  ),
  b5: mmPaper(
    'B5 (JIS)',
    'jis_b5_182x257mm',
    182,
    257,
    'standard',
    'JIS B5 (182 × 257 mm): chỉnh thanh dẫn khay giấy khít cạnh trước khi in.',
  ),
  letter: inPaper('Letter', 'na_letter_8.5x11in', 8.5, 11, '216 × 279 mm'),
  legal: inPaper(
    'Legal',
    'na_legal_8.5x14in',
    8.5,
    14,
    '216 × 356 mm',
    'standard',
    'Khổ dài Legal (356 mm): mở phần đỡ giấy kéo dài phía khay nạp nếu cần.',
  ),
  executive: inPaper('Executive', 'na_executive_7.25x10.5in', 7.25, 10.5, '184 × 267 mm'),
  prc16k: mmPaper('16K', 'prc_16k_146x215mm', 146, 215, 'standard', 'Khổ 16K (146 × 215 mm): cần thử kéo giấy thực tế.'),
  env_dl: mmPaper(
    'Phong bì DL',
    'iso_dl_110x220mm',
    110,
    220,
    'envelope',
    'Phong bì DL (110 × 220 mm): nạp từng chiếc qua khe nạp tay, bật chế độ sấy phong bì.',
  ),
  env_c5: mmPaper(
    'Phong bì C5',
    'iso_c5_162x229mm',
    162,
    229,
    'envelope',
    'Phong bì C5 (162 × 229 mm): nạp qua khe nạp tay và chỉnh thanh dẫn khít.',
  ),
  env_10: inPaper(
    'Phong bì #10',
    'na_number-10_4.125x9.5in',
    4.125,
    9.5,
    '105 × 241 mm',
    'envelope',
    'Phong bì Com #10: nạp qua khe nạp tay, cần thử thực tế trên máy in.',
  ),
  env_monarch: inPaper(
    'Monarch',
    'na_monarch_3.875x7.5in',
    3.875,
    7.5,
    '98 × 191 mm',
    'envelope',
    'Phong bì Monarch (98 × 191 mm): nạp qua khe nạp tay.',
  ),
  index_3x5: inPaper(
    'Thẻ 3×5"',
    'na_index-3x5_3x5in',
    3,
    5,
    '76 × 127 mm',
    'envelope',
    'Thẻ 3×5 inch (76 × 127 mm): nạp cạnh ngắn qua khe nạp tay, cần thử thực tế.',
  ),
};

// LBP2900 non-printable margins: left 5 mm, right 4.5 mm, top/bottom 4 mm.
export const MARGINS = { left: (5 * 72) / 25.4, right: (4.5 * 72) / 25.4, top: (4 * 72) / 25.4, bottom: (4 * 72) / 25.4 };

// ID-1 cards (bank cards, most ID cards)
export const CARD_MM = { w: 85.6, h: 53.98 };
export const MM = 72 / 25.4;

export function printableArea(paper: PaperId, marginMode: 'normal' | 'narrow' | 'wide' = 'normal') {
  const P = PAPERS[paper];
  const extra = marginMode === 'wide' ? 8 * MM : marginMode === 'narrow' ? -2 * MM : 0;
  const left = Math.max(2 * MM, MARGINS.left + extra);
  const right = Math.max(2 * MM, MARGINS.right + extra);
  const top = Math.max(2 * MM, MARGINS.top + extra);
  const bottom = Math.max(2 * MM, MARGINS.bottom + extra);
  return {
    x: left,
    y: top,
    w: Math.max(20, P.w - left - right),
    h: Math.max(20, P.h - top - bottom),
  };
}

// The raster size the server expects (canon_bjl: A4 4961 x 7016 at 600 dpi).
export function paperPixels(paper: PaperId, dpi: number): { w: number; h: number } {
  const p = PAPERS[paper];
  return { w: Math.round(p.wIn * dpi), h: Math.round(p.hIn * dpi) };
}

// A4 everywhere, whatever the browser's language
export function defaultPaper(): PaperId {
  return 'a4';
}

export interface Placement {
  rot: Rotation;
  scale: number; // content units -> points
  x: number; // top left of the rotated, scaled content on the sheet
  y: number;
  w: number; // rotated, scaled size
  h: number;
}

export function rotatedSize(w: number, h: number, rot: Rotation): [number, number] {
  return rot === 90 || rot === 270 ? [h, w] : [w, h];
}

// Place content inside an arbitrary target rectangle on the sheet (used by N-up and full-page).
export function placeInRect(
  w: number,
  h: number,
  box: { x: number; y: number; w: number; h: number },
  fit: Fit,
  orientation: Orientation,
): Placement {
  const boxLandscape = box.w > box.h * 1.02;
  const contentLandscape = w > h * 1.02;
  const landscape =
    orientation === 'landscape' ||
    (orientation === 'auto' && contentLandscape !== boxLandscape);
  const rot: Rotation = landscape ? 270 : 0;
  const [rw, rh] = rotatedSize(w, h, rot);
  let scale: number, x: number, y: number;
  if (fit === 'fit') {
    scale = Math.min(box.w / rw, box.h / rh);
    x = box.x + (box.w - rw * scale) / 2;
    y = box.y + (box.h - rh * scale) / 2;
  } else if (fit === 'fill') {
    scale = Math.max(box.w / rw, box.h / rh);
    x = box.x + (box.w - rw * scale) / 2;
    y = box.y + (box.h - rh * scale) / 2;
  } else {
    scale = 1;
    x = Math.max(box.x, box.x + (box.w - rw) / 2);
    y = Math.max(box.y, box.y + (box.h - rh) / 2);
    if (rw > box.w) x = box.x;
    if (rh > box.h) y = box.y;
  }
  return { rot, scale, x, y, w: rw * scale, h: rh * scale };
}

// content: w x h points (as the source says, e.g. a PDF page or a scan at its dpi)
export function place(
  w: number,
  h: number,
  paper: PaperId,
  fit: Fit,
  orientation: Orientation,
  marginMode: 'normal' | 'narrow' | 'wide' = 'normal',
): Placement {
  const P = PAPERS[paper];
  const landscape = orientation === 'landscape' || (orientation === 'auto' && w > h * 1.02);
  // landscape: turned a quarter counter-clockwise, as PostScript does
  const rot: Rotation = landscape ? 270 : 0;
  const [rw, rh] = rotatedSize(w, h, rot);
  const area = printableArea(paper, marginMode);
  let scale: number, x: number, y: number;
  if (fit === 'fit') {
    scale = Math.min(area.w / rw, area.h / rh);
    x = area.x + (area.w - rw * scale) / 2;
    y = area.y + (area.h - rh * scale) / 2;
  } else if (fit === 'fill') {
    scale = Math.max(P.w / rw, P.h / rh);
    x = (P.w - rw * scale) / 2;
    y = (P.h - rh * scale) / 2;
  } else {
    // actual size: a full-page scan lands exactly where the original was
    scale = 1;
    x = Math.max(0, (P.w - rw) / 2);
    y = Math.max(0, (P.h - rh) / 2);
    if (rw > P.w) x = 0;
    if (rh > P.h) y = 0;
  }
  return { rot, scale, x, y, w: rw * scale, h: rh * scale };
}

// 2D matrix [a, b, c, d, e, f] taking content units to sheet pixels at k px/pt
export function contentMatrix(
  rot: Rotation,
  cw: number,
  ch: number,
  pl: { scale: number; x: number; y: number },
  k: number,
  yOffset = 0,
): [number, number, number, number, number, number] {
  const s = pl.scale * k;
  const ex = pl.x * k;
  const ey = pl.y * k - yOffset;
  switch (rot) {
    case 90:
      return [0, s, -s, 0, ex + ch * s, ey];
    case 180:
      return [-s, 0, 0, -s, ex + cw * s, ey + ch * s];
    case 270:
      return [0, -s, s, 0, ex, ey + cw * s];
    default:
      return [s, 0, 0, s, ex, ey];
  }
}

// "1-3, 5" -> [0, 1, 2, 4] (0-based, in order, within count); null if invalid
export function parseRanges(text: string, count: number): number[] | null {
  const t = text.trim();
  if (!t) return Array.from({ length: count }, (_, i) => i);
  const out: number[] = [];
  for (const part of t.split(',')) {
    const m = part.trim().match(/^(\d+)\s*(?:-\s*(\d*))?$/);
    if (!m) return null;
    const a = parseInt(m[1], 10);
    const b = m[2] === undefined ? a : m[2] === '' ? count : parseInt(m[2], 10);
    if (a < 1 || b < a || a > count) return null;
    for (let i = a; i <= Math.min(b, count); i++) out.push(i - 1);
  }
  return out;
}
