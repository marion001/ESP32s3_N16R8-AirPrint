// Printing from the browser: pages are rendered here, one band of lines at a
// time (phones limit the canvas size), compressed to URF and sent to the
// device as an IPP Print-Job, which streams them straight to the printer.

import { decodeResponse, printJobRequest, statusOk, statusText, WEB_PRINT_PATH } from './ipp';
import { localizeServerMessage, t } from './i18n.svelte';
import {
  MM,
  paperPixels,
  place,
  placeInRect,
  printableArea,
  type Fit,
  type Orientation,
  type PaperId,
} from './layout';
import {
  applyToneToImageData,
  buildToneLut,
  nupSheets,
  nupSlotRect,
  type MarginMode,
  type NupCount,
} from './print-options';
import type { Source } from './source';
import { UrfLineEncoder, urfFileHeader, urfPageHeader } from './urf';

export interface PrintOptions {
  paper: PaperId;
  fit: Fit;
  orientation: Orientation;
  pages: number[]; // 0-based, in print order
  copies: number;
  gray: boolean;
  dpi: 300 | 600;
  nup?: NupCount;
  border?: boolean;
  marginMode?: MarginMode;
  darkness?: number;
  contrast?: number;
}

const BAND_PIXELS = 2_500_000; // per band canvas
export { batchPrintPlan, PRINT_BATCH_PAGES, type PrintBatch } from './print-batch';

export type Progress = (done: number, total: number) => void;

// The URF document. Copies reuse the rendered sheets.
export async function renderJob(src: Source, o: PrintOptions, progress: Progress, signal: AbortSignal): Promise<Blob> {
  const { w: W, h: H } = paperPixels(o.paper, o.dpi);
  const k = o.dpi / 72;
  const band = Math.max(16, Math.floor(BAND_PIXELS / W));
  const canvas = document.createElement('canvas');
  canvas.width = W;
  canvas.height = band;
  const ctx = canvas.getContext('2d', { willReadFrequently: true, alpha: false })!;
  const header = urfPageHeader({ width: W, height: H, dpi: o.dpi, gray: o.gray });
  const nup: NupCount = o.nup ?? 1;
  const marginMode: MarginMode = o.marginMode ?? 'normal';
  const lut = buildToneLut(o.darkness ?? 0, o.contrast ?? 0);
  const sheets = nupSheets(o.pages, nup);
  const area = printableArea(o.paper, marginMode);
  const gap = 4 * MM;

  const renderedSheets: Blob[] = [];
  let done = 0;

  for (const sheetPages of sheets) {
    const placements = sheetPages.map((pageIndex, slot) => {
      const ps = src.pages[pageIndex];
      const box = nup > 1 ? nupSlotRect(slot, nup, area, gap) : null;
      const pl = box
        ? placeInRect(ps.w, ps.h, box, o.fit === 'actual' ? 'fit' : o.fit, o.orientation)
        : place(ps.w, ps.h, o.paper, o.fit, o.orientation, marginMode);
      return { pageIndex, box, pl };
    });

    const top = Math.max(
      0,
      Math.floor(Math.min(...placements.map(({ pl, box }) => (box ? Math.min(pl.y, box.y) : pl.y))) * k) - 2,
    );
    const bottom = Math.min(
      H,
      Math.ceil(
        Math.max(...placements.map(({ pl, box }) => (box ? Math.max(pl.y + pl.h, box.y + box.h) : pl.y + pl.h))) * k,
      ) + 2,
    );

    const enc = new UrfLineEncoder(W, o.gray);
    const parts: BlobPart[] = [header as BlobPart];

    for (let y0 = 0; y0 < H; y0 += band) {
      if (signal.aborted) throw new DOMException('canceled', 'AbortError');
      const rows = Math.min(band, H - y0);
      if (y0 + rows <= top || y0 >= bottom) {
        enc.addWhite(rows);
      } else {
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.fillStyle = '#fff';
        ctx.fillRect(0, 0, W, band);

        for (const { pageIndex, box, pl } of placements) {
          const itemTop = (box ? Math.min(pl.y, box.y) : pl.y) * k;
          const itemBottom = (box ? Math.max(pl.y + pl.h, box.y + box.h) : pl.y + pl.h) * k;
          if (y0 + rows < itemTop - 2 || y0 > itemBottom + 2) continue;

          ctx.save();
          if (box) {
            ctx.beginPath();
            ctx.rect(box.x * k, box.y * k - y0, box.w * k, box.h * k);
            ctx.clip();
          }
          await src.draw(canvas, pageIndex, pl.rot, pl.scale * k, pl.x * k, pl.y * k - y0, true);
          ctx.restore();

          if (o.border) {
            const bx = (box ? box.x : pl.x) * k;
            const by = (box ? box.y : pl.y) * k - y0;
            const bw = (box ? box.w : pl.w) * k;
            const bh = (box ? box.h : pl.h) * k;
            ctx.setTransform(1, 0, 0, 1, 0, 0);
            ctx.strokeStyle = '#666';
            ctx.lineWidth = Math.max(1, k * 0.6);
            ctx.strokeRect(bx + 0.5, by + 0.5, bw - 1, bh - 1);
          }
        }

        const img = ctx.getImageData(0, 0, W, rows);
        if (lut) applyToneToImageData(img.data, lut);
        enc.addRows(img.data, rows);
      }
      for (const c of enc.take()) parts.push(c as BlobPart);
      progress(done + (y0 + rows) / H, sheets.length);
      await new Promise((r) => setTimeout(r)); // keep the page responsive
    }

    for (const c of enc.finish()) parts.push(c as BlobPart);
    renderedSheets.push(new Blob(parts));
    parts.length = 0;
    for (const pageIndex of sheetPages) src.cleanupPage?.(pageIndex);
    done++;
  }

  canvas.width = canvas.height = 1;
  const all: BlobPart[] = [urfFileHeader(renderedSheets.length * o.copies) as BlobPart];
  for (let c = 0; c < o.copies; c++) all.push(...renderedSheets);
  return new Blob(all);
}

export interface SendResult {
  jobId: number;
  queued: boolean;
}

// POSTs the job; upload(fraction) follows the transfer, which runs at the
// printer's pace for immediate jobs. A queued response confirms storage
// and returns a job ID for tracking in the printer view.
export function sendJob(
  doc: Blob,
  name: string,
  upload: (fraction: number) => void,
  signal: AbortSignal,
): Promise<SendResult> {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', WEB_PRINT_PATH);
    xhr.setRequestHeader('Content-Type', 'application/ipp');
    xhr.responseType = 'arraybuffer';
    xhr.upload.onprogress = (e) => e.lengthComputable && upload(e.loaded / e.total);
    xhr.onload = () => {
      if (xhr.status !== 200) return reject(new Error(t('errPrinterHttp', { status: xhr.status })));
      try {
        const r = decodeResponse(xhr.response);
        if (!statusOk(r.status)) return reject(new Error(localizeServerMessage(statusText(r))));
        const state = Number(r.attrs['job-state']?.[0]);
        if (state === 7) return reject(new DOMException('canceled', 'AbortError'));
        if (state === 8) return reject(new Error(t('errPrintJobFailed')));
        resolve({ jobId: Number(r.attrs['job-id']?.[0] || 0), queued: state === 3 || state === 4 || state === 5 });
      } catch (e) {
        reject(e);
      }
    };
    xhr.onerror = () => reject(new Error(t('errPrinterLost')));
    xhr.onabort = () => reject(new DOMException('canceled', 'AbortError'));
    signal.addEventListener('abort', () => xhr.abort());
    xhr.send(new Blob([printJobRequest(name, 'image/urf') as BlobPart, doc]));
  });
}
