export const PRINT_BATCH_PAGES = 4; // cap rendered URF Blobs held in browser RAM at once

export interface PrintBatch {
  pages: number[];
  copies: number;
}

// Small documents print as a single IPP job; large multi-page documents split
// into bounded batches while preserving collated copy order so phones do not
// accumulate dozens of rendered page Blobs in RAM before uploading.
export function batchPrintPlan(pages: number[], copies: number, batchSize = PRINT_BATCH_PAGES): PrintBatch[] {
  if (pages.length <= batchSize) return [{ pages, copies }];
  const batches: PrintBatch[] = [];
  for (let c = 0; c < copies; c++) {
    for (let i = 0; i < pages.length; i += batchSize) {
      batches.push({ pages: pages.slice(i, i + batchSize), copies: 1 });
    }
  }
  return batches;
}
