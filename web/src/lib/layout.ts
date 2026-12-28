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
  | 'index_3x5'
  | 'label_100x150'
  | 'label_100x100'
  | 'label_75x100'
  | 'label_80x80'
  | 'label_50x30'
  | 'label_62x100'
  | 'label_62x150'
  | 'label_62x29'
  | 'label_38x90'
  | 'roll_80x200'
  | 'roll_80x100'
  | 'roll_58x200'
  | 'roll_58x100';

export type Fit = 'fit' | 'fill' | 'actual';
export type Orientation = 'auto' | 'portrait' | 'landscape';
export type Rotation = 0 | 90 | 180 | 270; // clockwise
export type PaperGroup = 'standard' | 'envelope' | 'thermal';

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
  zhName?: string;
  zhNote?: string;
}

const mmPaper = (
  name: string,
  pwg: string,
  wMm: number,
  hMm: number,
  group: PaperGroup = 'standard',
  note?: string,
  zhName?: string,
  zhNote?: string,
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
  zhName,
  zhNote,
});

const inPaper = (
  name: string,
  pwg: string,
  wIn: number,
  hIn: number,
  mm: string,
  group: PaperGroup = 'standard',
  note?: string,
  zhName?: string,
  zhNote?: string,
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
  zhName,
  zhNote,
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
    undefined,
    'A6：将 105 mm 短边朝前装入。LBP2900 使用自定义尺寸，需实测走纸。',
  ),
  b5: mmPaper(
    'B5 (JIS)',
    'jis_b5_182x257mm',
    182,
    257,
    'standard',
    'JIS B5 (182 × 257 mm): chỉnh thanh dẫn khay giấy khít cạnh trước khi in.',
    undefined,
    'JIS B5（182 × 257 mm）：打印前将纸盒导纸板调至贴紧纸边。',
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
    undefined,
    'Legal 加长纸（356 mm）：必要时拉出纸盒的延长托纸板。',
  ),
  executive: inPaper('Executive', 'na_executive_7.25x10.5in', 7.25, 10.5, '184 × 267 mm'),
  prc16k: mmPaper(
    '16K',
    'prc_16k_146x215mm',
    146,
    215,
    'standard',
    'Khổ 16K (146 × 215 mm): cần thử kéo giấy thực tế.',
    undefined,
    '16K（146 × 215 mm）：需实测走纸。',
  ),
  env_dl: mmPaper(
    'Phong bì DL',
    'iso_dl_110x220mm',
    110,
    220,
    'envelope',
    'Phong bì DL (110 × 220 mm): nạp từng chiếc qua khe nạp tay, bật chế độ sấy phong bì.',
    'DL 信封',
    'DL 信封（110 × 220 mm）：逐张从手动进纸槽送入，并开启信封烘干模式。',
  ),
  env_c5: mmPaper(
    'Phong bì C5',
    'iso_c5_162x229mm',
    162,
    229,
    'envelope',
    'Phong bì C5 (162 × 229 mm): nạp qua khe nạp tay và chỉnh thanh dẫn khít.',
    'C5 信封',
    'C5 信封（162 × 229 mm）：从手动进纸槽送入并调紧导纸板。',
  ),
  env_10: inPaper(
    'Phong bì #10',
    'na_number-10_4.125x9.5in',
    4.125,
    9.5,
    '105 × 241 mm',
    'envelope',
    'Phong bì Com #10: nạp qua khe nạp tay, cần thử thực tế trên máy in.',
    '#10 信封',
    'Com #10 信封：从手动进纸槽送入，需要在打印机上实测。',
  ),
  env_monarch: inPaper(
    'Monarch',
    'na_monarch_3.875x7.5in',
    3.875,
    7.5,
    '98 × 191 mm',
    'envelope',
    'Phong bì Monarch (98 × 191 mm): nạp qua khe nạp tay.',
    undefined,
    'Monarch 信封（98 × 191 mm）：从手动进纸槽送入。',
  ),
  index_3x5: inPaper(
    'Thẻ 3×5"',
    'na_index-3x5_3x5in',
    3,
    5,
    '76 × 127 mm',
    'envelope',
    'Thẻ 3×5 inch (76 × 127 mm): nạp cạnh ngắn qua khe nạp tay, cần thử thực tế.',
    '3×5 英寸卡片',
    '3×5 英寸卡片（76 × 127 mm）：短边朝前从手动进纸槽送入，需实测。',
  ),
  label_100x150: mmPaper(
    'Tem 100×150',
    'oe_4x6_4x6in',
    100,
    150,
    'thermal',
    'Tem vận đơn A6 Shopee / TikTok / GHN / GHTK (TSPL 203 dpi).',
    '标签 100×150',
    'A6 面单标签：Shopee / TikTok / GHN / GHTK（TSPL 203 dpi）。',
  ),
  label_100x100: mmPaper('Tem 100×100', 'om_100x100_100x100mm', 100, 100, 'thermal', undefined, '标签 100×100'),
  label_75x100: mmPaper('Tem 75×100', 'om_75x100_75x100mm', 75, 100, 'thermal', undefined, '标签 75×100'),
  label_80x80: mmPaper('Tem 80×80', 'om_80x80_80x80mm', 80, 80, 'thermal', undefined, '标签 80×80'),
  label_50x30: mmPaper('Tem 50×30', 'om_50x30_50x30mm', 50, 30, 'thermal', undefined, '标签 50×30'),
  label_62x100: mmPaper(
    'Cuộn 62×100',
    'om_62x100_62x100mm',
    62,
    100,
    'thermal',
    'Cuộn liên tục Brother QL DK-22205 62 mm (cắt 100 mm, 300 dpi).',
    '卷纸 62×100',
    'Brother QL DK-22205 62 mm 连续卷纸（裁切长度 100 mm，300 dpi）。',
  ),
  label_62x150: mmPaper(
    'Cuộn 62×150',
    'om_62x150_62x150mm',
    62,
    150,
    'thermal',
    'Cuộn liên tục Brother QL DK-22205 62 mm (cắt 150 mm, 300 dpi).',
    '卷纸 62×150',
    'Brother QL DK-22205 62 mm 连续卷纸（裁切长度 150 mm，300 dpi）。',
  ),
  label_62x29: mmPaper(
    'Tem 62×29',
    'om_62x29_62x29mm',
    62,
    29,
    'thermal',
    'Tem địa chỉ Brother QL 62 × 29 mm.',
    '标签 62×29',
    'Brother QL 地址标签 62 × 29 mm。',
  ),
  label_38x90: mmPaper(
    'Tem 38×90',
    'om_38x90_38x90mm',
    38,
    90,
    'thermal',
    'Tem địa chỉ lớn Brother QL 38 × 90 mm.',
    '标签 38×90',
    'Brother QL 大号地址标签 38 × 90 mm。',
  ),
  roll_80x200: mmPaper(
    'Hóa đơn 80mm',
    'om_80x200_80x200mm',
    72,
    200,
    'thermal',
    'Khổ giấy nhiệt K80 (576 chấm @ 203 dpi), tự cắt bỏ phần trắng thừa.',
    '小票纸 80mm',
    'K80 热敏纸（203 dpi 下 576 点），自动裁掉多余空白。',
  ),
  roll_80x100: mmPaper('Hóa đơn 80 ngắn', 'om_80x100_80x100mm', 72, 100, 'thermal', undefined, '小票纸 80 短'),
  roll_58x200: mmPaper(
    'Hóa đơn 58mm',
    'om_58x200_58x200mm',
    48,
    200,
    'thermal',
    'Khổ giấy nhiệt K58 (384 chấm @ 203 dpi), tự cắt bỏ phần trắng thừa.',
    '小票纸 58mm',
    'K58 热敏纸（203 dpi 下 384 点），自动裁掉多余空白。',
  ),
  roll_58x100: mmPaper('Hóa đơn 58 ngắn', 'om_58x100_58x100mm', 48, 100, 'thermal', undefined, '小票纸 58 短'),
};

// Localized paper name/note: Chinese uses the zh fields when present; vi/en keep the original fields.
export function paperName(id: PaperId, lang: string): string {
  const p = PAPERS[id];
  return lang === 'zh' && p.zhName ? p.zhName : p.name;
}

export function paperNote(id: PaperId, lang: string): string | undefined {
  const p = PAPERS[id];
  return lang === 'zh' && p.zhNote ? p.zhNote : p.note;
}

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
