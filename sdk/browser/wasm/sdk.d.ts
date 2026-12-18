import type { ModelFile, OcrModes, OneOCR } from "./oneocr.js";

export interface OCROptions {
  /** Defaults to at most four logical cores. Values from 1 through 16 are accepted. */
  threads?: number;
  modes?: Omit<OcrModes, "webgpu">;
}

/** Load the WebAssembly CPU package with a directory selection or locally supplied file buffers. */
export declare function createOCR(files: FileList | ModelFile[], options?: OCROptions): Promise<OneOCR>;
