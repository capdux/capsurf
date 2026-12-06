// src/js/shim/canvas2d.js (core 2D classes sunk to src/js/impl/canvas2d_impl.cp)
const VALID_PNG_BASE64 = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR42mNgAAAAAgAB5Sfe/AAAAABJRU5ErkJggg==";
function encodePngBase64(width, height, rgba) {
  return typeof global.__capsurf_encode_png_data_url === "function"
    ? global.__capsurf_encode_png_data_url(width, height, rgba)
    : VALID_PNG_BASE64;
}

function OffscreenCanvas(width, height) {
  if (new.target === undefined) {
    throw new TypeError("Failed to construct 'OffscreenCanvas': Please use the 'new' operator");
  }
  if (arguments.length < 2) {
    throw new TypeError("Failed to construct 'OffscreenCanvas': 2 arguments required, but only " + arguments.length + " present.");
  }
  if (typeof EventTarget === "function") {
    try { EventTarget.call(this); } catch (e) {}
  }
  let canvas = null;
  if (typeof document !== "undefined" && typeof document.createElement === "function") {
    canvas = document.createElement("canvas");
  }
  const w = (Number(width) >>> 0) || 0;
  const h = (Number(height) >>> 0) || 0;
  if (canvas) {
    canvas.width = w;
    canvas.height = h;
  }
  this._width = w;
  this._height = h;
  this.__backingCanvas = canvas;
  this._ctx2d = null;
}
if (typeof EventTarget === "function" && EventTarget.prototype) {
  OffscreenCanvas.prototype = Object.create(EventTarget.prototype);
  OffscreenCanvas.prototype.constructor = OffscreenCanvas;
}

function OffscreenCanvasRenderingContext2D() {
  throw new TypeError("Illegal constructor");
}
OffscreenCanvasRenderingContext2D.prototype = Object.create(CanvasRenderingContext2D.prototype);
OffscreenCanvasRenderingContext2D.prototype.constructor = OffscreenCanvasRenderingContext2D;
Object.defineProperty(OffscreenCanvasRenderingContext2D.prototype, Symbol.toStringTag, {
  value: "OffscreenCanvasRenderingContext2D",
  configurable: true,
});
markNative(OffscreenCanvasRenderingContext2D, "OffscreenCanvasRenderingContext2D");
if (typeof global !== "undefined") global.OffscreenCanvasRenderingContext2D = OffscreenCanvasRenderingContext2D;
if (typeof window !== "undefined") window.OffscreenCanvasRenderingContext2D = OffscreenCanvasRenderingContext2D;
if (typeof globalThis !== "undefined") globalThis.OffscreenCanvasRenderingContext2D = OffscreenCanvasRenderingContext2D;

OffscreenCanvas.prototype.getContext = function (contextType, attributes) {
  const t = String(contextType).toLowerCase();
  if (t === "webgl" || t === "webgl2" || t === "experimental-webgl") {
    return null;
  }
  if (t === "2d") {
    if (!this._ctx2d) {
      let ctx;
      if (this.__backingCanvas && typeof this.__backingCanvas.getContext === "function") {
        ctx = this.__backingCanvas.getContext(contextType, attributes);
      } else {
        ctx = globalThis.__capsurf_createCanvasRenderingContext2D(this);
      }
      if (ctx) {
        try { Object.setPrototypeOf(ctx, OffscreenCanvasRenderingContext2D.prototype); } catch (e) {}
      }
      this._ctx2d = ctx;
    }
    return this._ctx2d;
  }
  return null;
};

Object.defineProperty(OffscreenCanvas.prototype, "width", {
  configurable: true,
  enumerable: true,
  get: function () {
    return this.__backingCanvas ? this.__backingCanvas.width : (this._width || 0);
  },
  set: function (v) {
    const n = (Number(v) >>> 0) || 0;
    this._width = n;
    if (this.__backingCanvas) this.__backingCanvas.width = n;
  },
});

Object.defineProperty(OffscreenCanvas.prototype, "height", {
  configurable: true,
  enumerable: true,
  get: function () {
    return this.__backingCanvas ? this.__backingCanvas.height : (this._height || 0);
  },
  set: function (v) {
    const n = (Number(v) >>> 0) || 0;
    this._height = n;
    if (this.__backingCanvas) this.__backingCanvas.height = n;
  },
});

OffscreenCanvas.prototype.convertToBlob = function (options) {
  if (this._width === 0 || this._height === 0) {
    const err = typeof DOMException !== "undefined"
      ? new DOMException("Index or size is negative or greater than the allowed amount", "IndexSizeError")
      : new Error("Index or size is negative or greater than the allowed amount");
    return Promise.reject(err);
  }
  const type = (options && options.type) || "image/png";
  const b64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR42mNgAAAAAgAB5Sfe/AAAAABJRU5ErkJggg==";
  if (typeof Blob !== "undefined") {
    const bin = typeof atob === "function" ? atob(b64) : "";
    const u8 = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i);
    return Promise.resolve(new Blob([u8], { type: type }));
  }
  return Promise.resolve({ type: type, size: 67 });
};

OffscreenCanvas.prototype.transferToImageBitmap = function () {
  return {};
};

Object.defineProperty(OffscreenCanvas.prototype, Symbol.toStringTag, {
  value: "OffscreenCanvas",
  configurable: true,
});

markNative(OffscreenCanvas, "OffscreenCanvas");
markNative(OffscreenCanvas.prototype.getContext, "getContext");
markNative(OffscreenCanvas.prototype.convertToBlob, "convertToBlob");
markNative(OffscreenCanvas.prototype.transferToImageBitmap, "transferToImageBitmap");

if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_encode_png_base64 = encodePngBase64;
  globalThis.__capsurf_get_canvas_bitmaps = function () {
    const canvases = (typeof document !== "undefined" && document.querySelectorAll) ? document.querySelectorAll("canvas") : [];
    const parts = [];
    for (let i = 0; i < canvases.length; i++) {
      const c = canvases[i];
      const nid = (typeof c._nid === "number") ? c._nid : 0;
      const ctx = c._ctx2d;
      if (nid > 0 && ctx && ctx._bitmap && ctx._bitmapWidth > 0 && ctx._bitmapHeight > 0) {
        const w = ctx._bitmapWidth;
        const h = ctx._bitmapHeight;
        const bm = ctx._bitmap;
        const len = w * h * 4;
        let binStr = "";
        for (let j = 0; j < len; j++) {
          binStr += String.fromCharCode(bm[j]);
        }
        const b64 = (typeof btoa === "function") ? btoa(binStr) : base64Encode(bm.subarray(0, len));
        parts.push(nid + ":" + w + ":" + h + ":" + b64);
      }
    }
    return parts.join(";");
  };
}
