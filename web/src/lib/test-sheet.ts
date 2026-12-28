// Generates a crisp 1-page diagnostic & calibration sheet directly in the
// browser and encodes it as URF so users can trigger a test print wirelessly.

import { paperName, paperPixels, PAPERS, type PaperId } from './layout';
import { i18n, locale } from './i18n.svelte';
import { UrfLineEncoder, urfFileHeader, urfPageHeader } from './urf';

export async function renderTestSheet(opts: {
  printerName: string;
  model: string;
  paper?: PaperId;
  dpi?: 300 | 600;
}): Promise<Blob> {
  const paper: PaperId = opts.paper ?? 'a4';
  const dpi: 300 | 600 = opts.dpi ?? 300;
  const { w: W, h: H } = paperPixels(paper, dpi);
  const s = dpi / 300; // scale relative to 300 dpi
  const canvas = document.createElement('canvas');
  canvas.width = W;
  canvas.height = H;
  const ctx = canvas.getContext('2d', { willReadFrequently: true, alpha: false })!;
  // vi/en keep the original Vietnamese test sheet text; zh renders a Chinese sheet.
  const zh = i18n.lang === 'zh';
  const sans = zh ? 'system-ui, "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", sans-serif' : 'system-ui, sans-serif';
  const sansBold = zh ? 'system-ui, "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", sans-serif' : 'system-ui, sans-serif';
  const T = zh
    ? {
        title: 'AIRPRINT ESP · 测试页',
        printer: '打印设备',
        model: '机型 / 驱动',
        paper: '纸张与分辨率',
        mono: '黑白',
        time: '打印时间',
        server: '服务器地址',
        density: '墨粉浓度与半色调测试条（0% → 100%）',
        typography: '文字清晰度与中文字符测试',
        sample: '简体中文清晰显示：永东国际汉字 · 0123456789 · AirPrint ESP',
        lines: '细线与对齐检查',
      }
    : {
        title: 'AIRPRINT ESP · TRANG KIỂM TRA',
        printer: 'Thiết bị in',
        model: 'Dòng máy / Driver',
        paper: 'Khổ giấy & Độ phân giải',
        mono: 'Đen trắng',
        time: 'Thời gian in',
        server: 'Địa chỉ máy chủ',
        density: 'Thang kiểm tra mật độ mực & nửa tông (0% → 100%)',
        typography: 'Kiểm tra độ nét chữ & dấu tiếng Việt',
        sample: 'Tiếng Việt rõ nét: Ă Â Đ Ê Ô Ơ Ư · á à ả ã ạ · 0123456789 · AirPrint ESP',
        lines: 'Kiểm tra đường kẻ mảnh & canh lề',
      };

  ctx.fillStyle = '#ffffff';
  ctx.fillRect(0, 0, W, H);

  const m = Math.round(90 * s);
  const innerW = W - m * 2;
  const innerH = H - m * 2;

  // Outer alignment frame + corner crosshairs
  ctx.strokeStyle = '#111111';
  ctx.lineWidth = Math.max(2, Math.round(3 * s));
  ctx.strokeRect(m, m, innerW, innerH);

  const tick = Math.round(36 * s);
  ctx.lineWidth = Math.max(2, Math.round(2 * s));
  for (const [cx, cy] of [
    [m, m],
    [W - m, m],
    [m, H - m],
    [W - m, H - m],
  ]) {
    ctx.beginPath();
    ctx.moveTo(cx - tick, cy);
    ctx.lineTo(cx + tick, cy);
    ctx.moveTo(cx, cy - tick);
    ctx.lineTo(cx, cy + tick);
    ctx.stroke();
  }

  // Top header block
  const pad = Math.round(64 * s);
  const bx = m + pad;
  let y = m + pad;
  const bw = innerW - pad * 2;

  ctx.fillStyle = '#111111';
  ctx.fillRect(bx, y, bw, Math.round(130 * s));
  ctx.fillStyle = '#ffffff';
  ctx.font = `700 ${Math.round(52 * s)}px ${sansBold}`;
  ctx.fillText(T.title, bx + Math.round(34 * s), y + Math.round(82 * s));
  y += Math.round(175 * s);

  // Printer metadata table
  ctx.fillStyle = '#111111';
  const rows: [string, string][] = [
    [T.printer, opts.printerName || 'AirPrint ESP'],
    [T.model, opts.model || 'Canon LBP2900 (CAPT)'],
    [T.paper, `${paperName(paper, i18n.lang)} (${PAPERS[paper].mm}) · ${dpi} DPI · ${T.mono}`],
    [T.time, new Date().toLocaleString(zh ? locale() : 'vi-VN')],
    [T.server, location.origin],
  ];
  for (const [k, v] of rows) {
    ctx.font = `700 ${Math.round(30 * s)}px ${sans}`;
    ctx.fillText(k, bx, y);
    ctx.font = `400 ${Math.round(30 * s)}px ui-monospace, Consolas, monospace`;
    ctx.fillText(v, bx + Math.round(520 * s), y);
    y += Math.round(16 * s);
    ctx.strokeStyle = '#cccccc';
    ctx.lineWidth = Math.max(1, Math.round(1.5 * s));
    ctx.beginPath();
    ctx.moveTo(bx, y);
    ctx.lineTo(bx + bw, y);
    ctx.stroke();
    y += Math.round(48 * s);
  }

  y += Math.round(36 * s);

  // 8-step monochrome density ramp
  ctx.fillStyle = '#111111';
  ctx.font = `700 ${Math.round(30 * s)}px ${sans}`;
  ctx.fillText(T.density, bx, y);
  y += Math.round(28 * s);

  const steps = 8;
  const sw = bw / steps;
  const sh = Math.round(120 * s);
  for (let i = 0; i < steps; i++) {
    const shade = Math.round(255 - (i / (steps - 1)) * 255);
    ctx.fillStyle = `rgb(${shade},${shade},${shade})`;
    ctx.fillRect(bx + i * sw, y, sw, sh);
    ctx.strokeStyle = '#111111';
    ctx.lineWidth = Math.max(1, Math.round(2 * s));
    ctx.strokeRect(bx + i * sw, y, sw, sh);
    ctx.fillStyle = i >= 4 ? '#ffffff' : '#111111';
    ctx.font = `700 ${Math.round(24 * s)}px ui-monospace, monospace`;
    ctx.fillText(`${Math.round((i / (steps - 1)) * 100)}%`, bx + i * sw + Math.round(16 * s), y + Math.round(70 * s));
  }
  y += sh + Math.round(80 * s);

  // Typography & Vietnamese sharpness check
  ctx.fillStyle = '#111111';
  ctx.font = `700 ${Math.round(30 * s)}px ${sans}`;
  ctx.fillText(T.typography, bx, y);
  y += Math.round(54 * s);

  const sample = T.sample;
  for (const pt of [18, 14, 11, 9, 7]) {
    const px = Math.round((pt / 72) * dpi);
    ctx.font = `400 ${px}px ${sans}`;
    ctx.fillText(`${pt}pt — ${sample}`, bx, y);
    y += Math.round(px * 1.65);
  }

  y += Math.round(48 * s);
  // Fine horizontal & vertical line sharpness pattern
  ctx.fillStyle = '#111111';
  ctx.font = `700 ${Math.round(28 * s)}px ${sans}`;
  ctx.fillText(T.lines, bx, y);
  y += Math.round(32 * s);
  const boxH = Math.round(200 * s);
  ctx.strokeStyle = '#111111';
  for (let i = 0; i < 16; i++) {
    ctx.lineWidth = Math.max(1, Math.round((1 + (i % 4)) * s));
    const lx = bx + Math.round((i / 16) * (bw * 0.45));
    ctx.beginPath();
    ctx.moveTo(lx, y);
    ctx.lineTo(lx, y + boxH);
    ctx.stroke();
  }
  for (let i = 0; i < 12; i++) {
    ctx.lineWidth = Math.max(1, Math.round((1 + (i % 3)) * s));
    const ly = y + Math.round((i / 11) * boxH);
    ctx.beginPath();
    ctx.moveTo(bx + bw * 0.52, ly);
    ctx.lineTo(bx + bw, ly);
    ctx.stroke();
  }

  // Encode to URF line by line in bands so memory stays light
  const enc = new UrfLineEncoder(W, true);
  const parts: BlobPart[] = [
    urfFileHeader(1) as BlobPart,
    urfPageHeader({ width: W, height: H, dpi, gray: true }) as BlobPart,
  ];
  const band = 256;
  for (let y0 = 0; y0 < H; y0 += band) {
    const rows = Math.min(band, H - y0);
    enc.addRows(ctx.getImageData(0, y0, W, rows).data, rows);
    for (const c of enc.take()) parts.push(c as BlobPart);
  }
  for (const c of enc.finish()) parts.push(c as BlobPart);
  canvas.width = canvas.height = 1;
  return new Blob(parts);
}
