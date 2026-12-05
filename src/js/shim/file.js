// src/js/shim/file.js
// Aligned with WHATWG File API specification
// Provides Blob and File implementations, UTF-8 conversion, MIME normalization,
// and Content-Type preservation for Request/Response .blob()

function normalizeBlobType(type) {
  if (type === undefined || type === null) return "";
  const str = String(type);
  for (let i = 0; i < str.length; i++) {
    const code = str.charCodeAt(i);
    if (code < 0x20 || code > 0x7e) {
      return "";
    }
  }
  return str.toLowerCase();
}

function stringToUtf8(str) {
  const bytes = [];
  for (let i = 0; i < str.length; i++) {
    let codePoint = str.charCodeAt(i);
    if (codePoint >= 0xd800 && codePoint <= 0xdbff) {
      if (i + 1 < str.length) {
        const next = str.charCodeAt(i + 1);
        if (next >= 0xdc00 && next <= 0xdfff) {
          codePoint = ((codePoint - 0xd800) << 10) + (next - 0xdc00) + 0x10000;
          i++;
        } else {
          codePoint = 0xfffd;
        }
      } else {
        codePoint = 0xfffd;
      }
    } else if (codePoint >= 0xdc00 && codePoint <= 0xdfff) {
      codePoint = 0xfffd;
    }
    if (codePoint < 0x80) {
      bytes.push(codePoint);
    } else if (codePoint < 0x800) {
      bytes.push(0xc0 | (codePoint >> 6));
      bytes.push(0x80 | (codePoint & 0x3f));
    } else if (codePoint < 0x10000) {
      bytes.push(0xe0 | (codePoint >> 12));
      bytes.push(0x80 | ((codePoint >> 6) & 0x3f));
      bytes.push(0x80 | (codePoint & 0x3f));
    } else {
      bytes.push(0xf0 | (codePoint >> 18));
      bytes.push(0x80 | ((codePoint >> 12) & 0x3f));
      bytes.push(0x80 | ((codePoint >> 6) & 0x3f));
      bytes.push(0x80 | (codePoint & 0x3f));
    }
  }
  return new Uint8Array(bytes);
}

function utf8ToString(bytes) {
  let str = "";
  let i = 0;
  while (i < bytes.length) {
    const b1 = bytes[i++];
    if (b1 < 0x80) {
      str += String.fromCharCode(b1);
    } else if ((b1 >> 5) === 0x06) {
      const b2 = bytes[i++];
      str += String.fromCharCode(((b1 & 0x1f) << 6) | (b2 & 0x3f));
    } else if ((b1 >> 4) === 0x0e) {
      const b2 = bytes[i++];
      const b3 = bytes[i++];
      str += String.fromCharCode(((b1 & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f));
    } else if ((b1 >> 3) === 0x1e) {
      const b2 = bytes[i++];
      const b3 = bytes[i++];
      const b4 = bytes[i++];
      let cp = ((b1 & 0x07) << 18) | ((b2 & 0x3f) << 12) | ((b3 & 0x3f) << 6) | (b4 & 0x3f);
      cp -= 0x10000;
      str += String.fromCharCode((cp >> 10) + 0xd800, (cp & 0x3ff) + 0xdc00);
    } else {
      str += String.fromCharCode(b1);
    }
  }
  return str;
}

function normalizeNativeEndings(str) {
  return str.replace(/\r\n?/g, "\n");
}

function collectBlobPartsRaw(blobParts) {
  const rawParts = [];
  if (blobParts === undefined) {
    return rawParts;
  }
  if (blobParts === null || (typeof blobParts !== "object" && typeof blobParts !== "function")) {
    throw new TypeError("Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
  }
  const iterMethod = blobParts[Symbol.iterator];
  if (typeof iterMethod !== "function") {
    throw new TypeError("Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
  }
  const it = iterMethod.call(blobParts);
  let step;
  while (!(step = it.next()).done) {
    const part = step.value;
    if (typeof part === "string") {
      rawParts.push({ kind: "str", val: part });
    } else if (part instanceof ArrayBuffer) {
      let u8;
      if (part.detached) {
        u8 = new Uint8Array(0);
      } else {
        try { u8 = new Uint8Array(part.slice(0)); } catch (_e) { u8 = new Uint8Array(0); }
      }
      rawParts.push({ kind: "bytes", val: u8 });
    } else if (ArrayBuffer.isView(part)) {
      let u8;
      if (part.buffer && part.buffer.detached) {
        u8 = new Uint8Array(0);
      } else {
        try { u8 = new Uint8Array(part.buffer.slice(part.byteOffset, part.byteOffset + part.byteLength)); } catch (_e) { u8 = new Uint8Array(0); }
      }
      rawParts.push({ kind: "bytes", val: u8 });
    } else if (part && part._bytes instanceof Uint8Array) {
      rawParts.push({ kind: "bytes", val: part._bytes });
    } else {
      rawParts.push({ kind: "str", val: String(part) });
    }
  }
  return rawParts;
}

function encodeRawBlobParts(rawParts, endings) {
  const isNativeEndings = endings === "native";
  const chunks = [];
  let totalLength = 0;

  for (let i = 0; i < rawParts.length; i++) {
    const rp = rawParts[i];
    const u8 = rp.kind === "bytes"
      ? rp.val
      : stringToUtf8(isNativeEndings ? normalizeNativeEndings(rp.val) : rp.val);
    chunks.push(u8);
    totalLength += u8.length;
  }

  const result = new Uint8Array(totalLength);
  let offset = 0;
  for (let i = 0; i < chunks.length; i++) {
    result.set(chunks[i], offset);
    offset += chunks[i].length;
  }
  return result;
}

function toClampedInt64(val, fallback) {
  if (val === undefined) return fallback;
  const n = Number(val);
  if (Number.isNaN(n)) return 0;
  if (!Number.isFinite(n)) return n;
  const fl = Math.floor(n);
  const frac = n - fl;
  if (frac === 0.5) return (fl % 2 === 0) ? fl : fl + 1;
  return Math.round(n);
}

function Blob(blobParts = undefined, options = undefined) {
  if (!(this instanceof Blob)) {
    throw new TypeError("Failed to construct 'Blob': Please use the 'new' operator.");
  }
  const rawParts = collectBlobPartsRaw(blobParts);
  if (options !== undefined && options !== null && typeof options !== "object" && typeof options !== "function") {
    throw new TypeError("Failed to construct 'Blob': parameter 2 is not an object.");
  }
  options = options || {};
  const endings = options.endings !== undefined ? String(options.endings) : "transparent";
  if (endings !== "transparent" && endings !== "native") {
    throw new TypeError("Failed to construct 'Blob': The provided value '" + endings + "' is not a valid enum value of type EndingType.");
  }

  if (options._rawType != null) {
    this._type = String(options._rawType);
  } else {
    this._type = normalizeBlobType(options.type);
  }

  this._bytes = encodeRawBlobParts(rawParts, endings);
}

Object.defineProperty(Blob.prototype, "size", {
  get: function () { return this._bytes.length; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Blob.prototype, "type", {
  get: function () { return this._type; },
  configurable: true,
  enumerable: true,
});

Blob.prototype.slice = function (start, end, contentType) {
  const size = this._bytes.length;
  const relativeStart = toClampedInt64(start, 0);
  const relativeEnd = toClampedInt64(end, size);

  let spanStart;
  if (relativeStart < 0) {
    spanStart = Math.max(size + relativeStart, 0);
  } else {
    spanStart = Math.min(relativeStart, size);
  }

  let spanEnd;
  if (relativeEnd < 0) {
    spanEnd = Math.max(size + relativeEnd, 0);
  } else {
    spanEnd = Math.min(relativeEnd, size);
  }

  const span = Math.max(spanEnd - spanStart, 0);
  const slicedBytes = this._bytes.subarray(spanStart, spanStart + span);

  const newBlob = new Blob([], {
    type: contentType !== undefined ? String(contentType) : "",
  });
  newBlob._bytes = new Uint8Array(slicedBytes);
  return newBlob;
};

Blob.prototype.text = function () {
  try {
    return Promise.resolve(new TextDecoder().decode(this._bytes));
  } catch (e) {
    return Promise.reject(e);
  }
};

Blob.prototype.arrayBuffer = function () {
  try {
    const buffer = this._bytes.buffer.slice(
      this._bytes.byteOffset,
      this._bytes.byteOffset + this._bytes.byteLength
    );
    return Promise.resolve(buffer);
  } catch (e) {
    return Promise.reject(e);
  }
};

Blob.prototype.bytes = function () {
  try {
    return Promise.resolve(new Uint8Array(this._bytes));
  } catch (e) {
    return Promise.reject(e);
  }
};

Blob.prototype.stream = function () {
  const bytes = this._bytes;
  if (typeof ReadableStream !== "undefined") {
    return new ReadableStream({
      start(controller) {
        controller.enqueue(bytes);
        controller.close();
      }
    });
  }
  throw new Error("ReadableStream not implemented");
};

Object.defineProperty(Blob.prototype, Symbol.toStringTag, {
  value: "Blob",
  configurable: true,
});

markNative(Blob, "Blob");
markNative(Blob.prototype.slice, "slice");
markNative(Blob.prototype.text, "text");
markNative(Blob.prototype.arrayBuffer, "arrayBuffer");
markNative(Blob.prototype.bytes, "bytes");
markNative(Blob.prototype.stream, "stream");

function File(fileBits, fileName, options) {
  if (!(this instanceof File)) {
    throw new TypeError("Failed to construct 'File': Please use the 'new' operator.");
  }
  if (arguments.length < 2) {
    throw new TypeError("Failed to construct 'File': 2 arguments required, but only " + arguments.length + " present.");
  }
  if (options !== undefined && options !== null && typeof options !== "object" && typeof options !== "function") {
    throw new TypeError("Failed to construct 'File': parameter 3 is not an object.");
  }
  options = options || {};
  Blob.call(this, fileBits, options);

  this._name = String(fileName);
  this._lastModified = options.lastModified != null ? Number(options.lastModified) : Date.now();
  this._webkitRelativePath = (options && options.webkitRelativePath) ? String(options.webkitRelativePath) : "";
}

File.prototype = Object.create(Blob.prototype);
File.prototype.constructor = File;

Object.defineProperty(File.prototype, "name", {
  get: function () { return this._name; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(File.prototype, "lastModified", {
  get: function () { return this._lastModified; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(File.prototype, "webkitRelativePath", {
  get: function () { return this._webkitRelativePath || ""; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(File.prototype, Symbol.toStringTag, {
  value: "File",
  configurable: true,
});

markNative(File, "File");

// WHATWG MIME parsing, extraction & serialization
function parseWhatwgMimeType(rawInput) {
  const input = String(rawInput).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
  const slashIdx = input.indexOf("/");
  if (slashIdx <= 0) return null;
  const typeStr = input.slice(0, slashIdx).toLowerCase();
  if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(typeStr)) return null;
  const afterSlash = input.slice(slashIdx + 1);
  const semiIdx = afterSlash.indexOf(";");
  const subRaw = semiIdx === -1 ? afterSlash : afterSlash.slice(0, semiIdx);
  const subStr = subRaw.replace(/[ \t\r\n]+$/g, "").toLowerCase();
  if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(subStr)) return null;
  const essence = typeStr + "/" + subStr;
  const params = new Map();
  if (semiIdx !== -1) {
    let rest = afterSlash.slice(semiIdx + 1);
    while (rest.length > 0) {
      rest = rest.replace(/^[ \t\r\n]+/, "");
      if (!rest) break;
      const pSemi = rest.indexOf(";");
      const pEq = rest.indexOf("=");
      if (pEq === -1 || (pSemi !== -1 && pSemi < pEq)) {
        if (pSemi === -1) break;
        rest = rest.slice(pSemi + 1);
        continue;
      }
      const pk = rest.slice(0, pEq).toLowerCase();
      rest = rest.slice(pEq + 1);
      let pv = "";
      let wasQuoted = false;
      if (rest.startsWith('"')) {
        wasQuoted = true;
        let qi = 1;
        while (qi < rest.length) {
          if (rest[qi] === "\\" && qi + 1 < rest.length) {
            pv += rest[qi + 1];
            qi += 2;
          } else if (rest[qi] === '"') {
            qi++;
            break;
          } else {
            pv += rest[qi];
            qi++;
          }
        }
        const nextSemi = rest.indexOf(";", qi);
        rest = nextSemi === -1 ? "" : rest.slice(nextSemi + 1);
      } else {
        const nextSemi = rest.indexOf(";");
        const rawVal = nextSemi === -1 ? rest : rest.slice(0, nextSemi);
        pv = rawVal.replace(/[ \t\r\n]+$/g, "");
        rest = nextSemi === -1 ? "" : rest.slice(nextSemi + 1);
      }
      if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(pk)) continue;
      if (!wasQuoted && pv === "") continue;
      if (/[\x00-\x08\x0A-\x1F\x7F]/.test(pv)) continue;
      if (!params.has(pk)) params.set(pk, pv);
    }
  }
  return { type: typeStr, subtype: subStr, essence: essence, params: params };
}

function serializeWhatwgMimeType(mimeObj) {
  if (!mimeObj) return "";
  let out = mimeObj.essence;
  mimeObj.params.forEach(function (pv, pk) {
    const needsQuote = pv === "" || !/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(pv);
    out += ";" + pk + "=" + (needsQuote ? ('"' + pv.replace(/([\\"])/g, "\\$1") + '"') : pv);
  });
  return out;
}

function extractWhatwgMimeInfo(rawContentType) {
  if (!rawContentType) return { mimeType: "", essence: "", charset: null };
  const s = String(rawContentType);
  const candidates = [];
  let cur = "";
  let inQuotes = false;
  for (let i = 0; i < s.length; i++) {
    const ch = s[i];
    if (inQuotes) {
      if (ch === "\\" && i + 1 < s.length) {
        cur += ch + s[i + 1];
        i++;
      } else {
        if (ch === '"') inQuotes = false;
        cur += ch;
      }
    } else {
      if (ch === '"') {
        inQuotes = true;
        cur += ch;
      } else if (ch === ",") {
        candidates.push(cur);
        cur = "";
      } else {
        cur += ch;
      }
    }
  }
  candidates.push(cur);

  let chosen = null;
  let prevEssence = null;
  let curCharset = null;
  for (let ci = 0; ci < candidates.length; ci++) {
    const parsed = parseWhatwgMimeType(candidates[ci]);
    if (!parsed || parsed.essence === "*/*") continue;
    chosen = parsed;
    if (parsed.essence !== prevEssence) {
      curCharset = parsed.params.has("charset") ? parsed.params.get("charset") : null;
    } else {
      if (parsed.params.has("charset")) {
        curCharset = parsed.params.get("charset");
      } else if (curCharset !== null) {
        parsed.params.set("charset", curCharset);
      }
    }
    prevEssence = parsed.essence;
  }
  if (!chosen) return { mimeType: "", essence: "", charset: null };
  return {
    mimeType: serializeWhatwgMimeType(chosen),
    essence: chosen.essence,
    charset: curCharset,
  };
}

if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_extractMimeInfo = extractWhatwgMimeInfo;
}

function parseAndSerializeMimeType(contentType) {
  return extractWhatwgMimeInfo(contentType).mimeType;
}

function extractMimeFromHeaders(headers) {
  if (!headers) return "";
  let ct = null;
  if (typeof headers.get === "function") {
    ct = headers.get("content-type");
  } else if (typeof headers === "object") {
    for (const k of Object.keys(headers)) {
      if (k.toLowerCase() === "content-type") {
        ct = headers[k];
        break;
      }
    }
  }
  return ct ? parseAndSerializeMimeType(ct) : "";
}

// Request & Response support for .blob() Content-Type passthrough
function Headers(init) {
  this._map = new Map();
  this._setCookies = [];
  this._guard = "none";
  if (init === undefined) {
    return;
  }
  if (typeof init !== "object" || init === null) {
    throw new TypeError(
      "Failed to construct 'Headers': The provided value is not of type '(sequence<sequence<ByteString>> or record<ByteString, ByteString>)'"
    );
  }

  const iterMethod = init[Symbol.iterator];
  if (typeof iterMethod === "function") {
    if (init instanceof Headers && iterMethod === Headers.prototype[Symbol.iterator]) {
      init._map.forEach(function (v, k) {
        if (k === "set-cookie" && init._setCookies && init._setCookies.length > 0) {
          for (let j = 0; j < init._setCookies.length; j++) {
            this.append("set-cookie", init._setCookies[j]);
          }
        } else {
          this.append(k, v);
        }
      }, this);
      return;
    }
    const it = iterMethod.call(init);
    if (!it || typeof it !== "object") {
      throw new TypeError("Failed to construct 'Headers': The provided value is not iterable");
    }
    const nextMethod = it.next;
    if (typeof nextMethod !== "function") {
      throw new TypeError("Failed to construct 'Headers': The provided value is not iterable");
    }
    while (true) {
      const step = nextMethod.call(it);
      if (step.done) break;
      const item = step.value;
      let pair = null;
      if (Array.isArray(item)) {
        pair = item;
      } else if (item && typeof item === "object" && typeof item[Symbol.iterator] === "function") {
        const subIt = item[Symbol.iterator]();
        if (!subIt || typeof subIt !== "object") {
          throw new TypeError("Failed to construct 'Headers': Value in sequence is not iterable");
        }
        const subNext = subIt.next;
        if (typeof subNext !== "function") {
          throw new TypeError("Failed to construct 'Headers': Value in sequence is not iterable");
        }
        const items = [];
        while (true) {
          const subStep = subNext.call(subIt);
          if (subStep.done) break;
          items.push(subStep.value);
          if (items.length > 2) break;
        }
        pair = items;
      } else {
        throw new TypeError("Failed to construct 'Headers': Value in sequence is not a sequence");
      }

      if (pair.length !== 2) {
        throw new TypeError("Failed to construct 'Headers': Each header entry must be a 2-element sequence");
      }
      this.append(pair[0], pair[1]);
    }
    return;
  }

  // Plain record / dictionary: iterate own enumerable properties in Reflect.ownKeys order
  const keys = Reflect.ownKeys(init);
  for (let i = 0; i < keys.length; i++) {
    const k = keys[i];
    const desc = Object.getOwnPropertyDescriptor(init, k);
    if (!desc || !desc.enumerable) continue;
    const keyStr = String(k);
    validateHeaderName(keyStr);
    this.append(keyStr, String(init[k]));
  }
}

function validateHeaderName(k) {
  const s = String(k);
  if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(s)) {
    throw new TypeError("Failed to execute on 'Headers': Invalid name '" + s + "'");
  }
  return s.toLowerCase();
}

function normalizeHeaderValue(v) {
  const s = String(v).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
  for (let i = 0; i < s.length; i++) {
    const c = s.charCodeAt(i);
    if (c === 0 || c === 10 || c === 13 || c > 255) {
      throw new TypeError("Failed to execute on 'Headers': Invalid value");
    }
  }
  return s;
}

function getSortedHeaderEntries(headers) {
  const keys = Array.from(headers._map.keys()).sort();
  const out = [];
  for (let i = 0; i < keys.length; i++) {
    const k = keys[i];
    if (k === "set-cookie" && headers._setCookies && headers._setCookies.length > 0) {
      for (let j = 0; j < headers._setCookies.length; j++) {
        out.push(["set-cookie", headers._setCookies[j]]);
      }
    } else {
      out.push([k, headers._map.get(k)]);
    }
  }
  return out;
}

const _FORBIDDEN_REQUEST_HEADERS = new Set([
  "accept-charset", "accept-encoding", "access-control-request-headers",
  "access-control-request-method", "connection", "content-length", "cookie",
  "cookie2", "date", "dnt", "expect", "host", "keep-alive", "origin",
  "referer", "set-cookie", "te", "trailer", "transfer-encoding", "upgrade", "via"
]);

function isForbiddenRequestHeader(key, val) {
  if (_FORBIDDEN_REQUEST_HEADERS.has(key) || key.startsWith("proxy-") || key.startsWith("sec-")) {
    return true;
  }
  if (key === "x-http-method" || key === "x-http-method-override" || key === "x-method-override") {
    if (val === undefined) return true;
    const parts = String(val).split(",");
    for (let i = 0; i < parts.length; i++) {
      const m = parts[i].trim().toUpperCase();
      if (m === "CONNECT" || m === "TRACE" || m === "TRACK") return true;
    }
  }
  return false;
}

function hasCorsUnsafeRequestHeaderByte(val) {
  for (let i = 0; i < val.length; i++) {
    const c = val.charCodeAt(i);
    if ((c < 0x20 && c !== 0x09) || c === 0x22 || c === 0x28 || c === 0x29 ||
        c === 0x3a || c === 0x3c || c === 0x3e || c === 0x3f || c === 0x40 ||
        (c >= 0x5b && c <= 0x5d) || c === 0x7b || c === 0x7d || c === 0x7f) {
      return true;
    }
  }
  return false;
}

function isNoCorsSafelistedHeader(key, val) {
  if (val.length > 128) return false;
  if (key === "accept") {
    return !hasCorsUnsafeRequestHeaderByte(val);
  }
  if (key === "accept-language" || key === "content-language") {
    return /^[0-9A-Za-z *,\-.;=]*$/.test(val);
  }
  if (key === "content-type") {
    if (hasCorsUnsafeRequestHeaderByte(val)) return false;
    const mime = val.split(";")[0].trim().toLowerCase();
    return mime === "application/x-www-form-urlencoded" || mime === "multipart/form-data" || mime === "text/plain";
  }
  if (key === "range") {
    return /^bytes=\d+-\d*$/.test(val);
  }
  return false;
}

Headers.prototype.append = function (k, v) {
  if (this._guard === "immutable") {
    throw new TypeError("Failed to execute 'append' on 'Headers': Headers are immutable");
  }
  const key = validateHeaderName(k);
  const val = normalizeHeaderValue(v);
  if (this._guard === "request" && isForbiddenRequestHeader(key, val)) {
    return;
  }
  const existing = this._map.get(key);
  const combined = existing !== undefined ? existing + ", " + val : val;
  if (this._guard === "request-no-cors" && !isNoCorsSafelistedHeader(key, combined)) {
    return;
  }
  if (this._guard === "response" && (key === "set-cookie" || key === "set-cookie2")) {
    return;
  }
  if (key === "set-cookie") {
    this._setCookies.push(val);
    this._map.set(key, this._setCookies.join(", "));
    return;
  }
  this._map.set(key, combined);
};

Headers.prototype.set = function (k, v) {
  if (this._guard === "immutable") {
    throw new TypeError("Failed to execute 'set' on 'Headers': Headers are immutable");
  }
  const key = validateHeaderName(k);
  const val = normalizeHeaderValue(v);
  if (this._guard === "request" && isForbiddenRequestHeader(key, val)) {
    return;
  }
  if (this._guard === "request-no-cors" && !isNoCorsSafelistedHeader(key, val)) {
    return;
  }
  if (this._guard === "response" && (key === "set-cookie" || key === "set-cookie2")) {
    return;
  }
  if (key === "set-cookie") {
    this._setCookies = [val];
  }
  this._map.set(key, val);
};

Headers.prototype.get = function (k) {
  const key = validateHeaderName(k);
  return this._map.has(key) ? this._map.get(key) : null;
};

Headers.prototype.getSetCookie = function () {
  return this._setCookies ? this._setCookies.slice() : [];
};

Headers.prototype.has = function (k) {
  return this._map.has(validateHeaderName(k));
};

Headers.prototype.delete = function (k) {
  if (this._guard === "immutable") {
    throw new TypeError("Failed to execute 'delete' on 'Headers': Headers are immutable");
  }
  const key = validateHeaderName(k);
  if (this._guard === "request" && isForbiddenRequestHeader(key, undefined)) {
    return;
  }
  if (this._guard === "request-no-cors" && !isNoCorsSafelistedHeader(key, "") && key !== "content-type" && key !== "range") {
    return;
  }
  if (this._guard === "response" && (key === "set-cookie" || key === "set-cookie2")) {
    return;
  }
  if (key === "set-cookie") {
    this._setCookies = [];
  }
  this._map.delete(key);
};

Headers.prototype.forEach = function (cb, thisArg) {
  if (typeof cb !== "function") {
    throw new TypeError("Failed to execute 'forEach' on 'Headers': parameter 1 is not of type 'Function'.");
  }
  const sorted = getSortedHeaderEntries(this);
  for (let i = 0; i < sorted.length; i++) {
    cb.call(thisArg, sorted[i][1], sorted[i][0], this);
  }
};

const _headersBaseIterProto = Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]()));
const HeadersIteratorPrototype = Object.create(_headersBaseIterProto);
Object.defineProperty(HeadersIteratorPrototype, "next", {
  value: function () {
    const list = getSortedHeaderEntries(this._h);
    if (this._i >= list.length) {
      return { value: undefined, done: true };
    }
    const entry = list[this._i++];
    const val = this._k === "keys" ? entry[0] : (this._k === "values" ? entry[1] : entry);
    return { value: val, done: false };
  },
  writable: true,
  enumerable: true,
  configurable: true,
});

function createHeadersIterator(headers, kind) {
  const it = Object.create(HeadersIteratorPrototype);
  Object.defineProperty(it, "_h", { value: headers });
  Object.defineProperty(it, "_k", { value: kind });
  Object.defineProperty(it, "_i", { value: 0, writable: true });
  return it;
}

Headers.prototype.entries = function () {
  return createHeadersIterator(this, "entries");
};

Headers.prototype.keys = function () {
  return createHeadersIterator(this, "keys");
};

Headers.prototype.values = function () {
  return createHeadersIterator(this, "values");
};

Headers.prototype[Symbol.iterator] = Headers.prototype.entries;

markNative(Headers, "Headers");
markNative(Headers.prototype.append, "append");
markNative(Headers.prototype.set, "set");
markNative(Headers.prototype.get, "get");
markNative(Headers.prototype.has, "has");
markNative(Headers.prototype.delete, "delete");
markNative(Headers.prototype.forEach, "forEach");
markNative(Headers.prototype.entries, "entries");
markNative(Headers.prototype.keys, "keys");
markNative(Headers.prototype.values, "values");

const VALID_REFERRER_POLICIES = new Set([
  "",
  "no-referrer",
  "no-referrer-when-downgrade",
  "same-origin",
  "origin",
  "strict-origin",
  "origin-when-cross-origin",
  "strict-origin-when-cross-origin",
  "unsafe-url",
]);

function resolveRequestReferrer(rawRef) {
  const s = String(rawRef);
  if (s === "" || s === "no-referrer") return "";
  if (s === "client" || s === "about:client") return "about:client";
  try {
    const loc = (typeof location !== "undefined" && location) || (typeof globalThis !== "undefined" && globalThis.location);
    const base = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
    const parsed = new URL(s, base);
    const curOrigin = (loc && loc.origin && loc.origin !== "null") ? loc.origin : "";
    if (curOrigin && parsed.origin !== curOrigin) {
      return "about:client";
    }
    return parsed.href;
  } catch (e) {
    throw new TypeError("Failed to construct 'Request': Invalid referrer URL '" + s + "'");
  }
}

function Request(input, init) {
  if (arguments.length < 1) {
    throw new TypeError("Failed to construct 'Request': 1 argument required, but only 0 present.");
  }
  const isReq = input && typeof input === "object" && input instanceof Request;
  init = init || {};
  if ("window" in init && init.window !== undefined && init.window !== null) {
    throw new TypeError("Failed to construct 'Request': 'window' must be null.");
  }
  const rawUrl = isReq ? input.url : String(input);
  const loc = (typeof location !== "undefined" && location) || (typeof globalThis !== "undefined" && globalThis.location);
  const base = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
  const parsedReqUrl = new URL(rawUrl, base);
  if (parsedReqUrl.username !== "" || parsedReqUrl.password !== "") {
    throw new TypeError("Failed to construct 'Request': Request cannot be constructed from a URL that includes credentials.");
  }
  const resolvedUrl = parsedReqUrl.href;
  this._url = resolvedUrl;
  if (isReq && input._blobObj !== undefined) {
    this._blobObj = input._blobObj;
  } else if (resolvedUrl.startsWith("blob:") && typeof globalThis !== "undefined" && globalThis.__capsurf_blob_registry) {
    this._blobObj = globalThis.__capsurf_blob_registry.get(resolvedUrl.split("#")[0]) || null;
  } else {
    this._blobObj = null;
  }
  const rawMethod = String(init.method !== undefined ? init.method : (isReq ? input.method : "GET"));
  if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(rawMethod)) {
    throw new TypeError("Failed to construct 'Request': '" + rawMethod + "' is not a valid HTTP method.");
  }
  const upperMethod = rawMethod.toUpperCase();
  if (upperMethod === "CONNECT" || upperMethod === "TRACE" || upperMethod === "TRACK") {
    throw new TypeError("Failed to construct 'Request': '" + rawMethod + "' HTTP method is unsupported.");
  }
  this._method = (upperMethod === "DELETE" || upperMethod === "GET" || upperMethod === "HEAD" || upperMethod === "OPTIONS" || upperMethod === "POST" || upperMethod === "PUT") ? upperMethod : rawMethod;
  const modeVal = init.mode !== undefined ? String(init.mode) : (isReq ? input.mode : "cors");
  if (modeVal !== "cors" && modeVal !== "no-cors" && modeVal !== "same-origin") {
    throw new TypeError("Failed to construct 'Request': The provided value '" + modeVal + "' is not a valid enum value of type RequestMode.");
  }
  this._mode = modeVal;
  if (this._mode === "no-cors" && this._method !== "GET" && this._method !== "HEAD" && this._method !== "POST") {
    throw new TypeError("Failed to construct 'Request': no-cors mode only supports GET, HEAD, POST.");
  }
  this._headers = new Headers();
  this._headers._guard = this._mode === "no-cors" ? "request-no-cors" : "request";
  const hdrSrc = init.headers !== undefined ? init.headers : (isReq ? input.headers : undefined);
  if (hdrSrc !== undefined) {
    const tmp = new Headers(hdrSrc);
    const tmpEntries = getSortedHeaderEntries(tmp);
    for (let hi = 0; hi < tmpEntries.length; hi++) {
      this._headers.append(tmpEntries[hi][0], tmpEntries[hi][1]);
    }
  }
  let initBody = null;
  let pendingTeeStream = null;
  if (init.body !== undefined) {
    initBody = init.body === null ? null : init.body;
  } else if (isReq && input._body !== null && input._body !== undefined) {
    if (input._bodyUsed) {
      throw new TypeError("Failed to construct 'Request': Cannot construct a Request with a Request object that has already been used.");
    }
    const reqStream = input._bodyStream || (typeof ReadableStream === "function" && input._body instanceof ReadableStream ? input._body : null);
    if (reqStream) {
      if (reqStream.locked || reqStream._disturbed) {
        throw new TypeError("Failed to construct 'Request': Cannot construct a Request with a locked ReadableStream body.");
      }
      pendingTeeStream = reqStream;
      initBody = reqStream;
    } else {
      initBody = input._body;
    }
  }
  this._body = initBody;
  this._bodyStream = (typeof ReadableStream === "function" && initBody instanceof ReadableStream) ? initBody : null;
  if (!pendingTeeStream && this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed)) {
    throw new TypeError("Failed to construct 'Request': Cannot construct a Request with a locked or disturbed ReadableStream body.");
  }
  if (init.duplex !== undefined && String(init.duplex) !== "half") {
    throw new TypeError("Failed to construct 'Request': The provided value '" + String(init.duplex) + "' is not a valid enum value of type RequestDuplex.");
  }
  if (init.body !== undefined && this._bodyStream && init.duplex !== "half") {
    throw new TypeError("Failed to construct 'Request': The `duplex` member must be specified for a request with a streaming body");
  }
  this._duplex = init.duplex !== undefined ? String(init.duplex) : (isReq && input._duplex ? input._duplex : "half");
  if ((this._method === "GET" || this._method === "HEAD") && this._body !== null && this._body !== undefined) {
    throw new TypeError("Failed to construct 'Request': Request with GET/HEAD method cannot have body.");
  }
  if (init.body !== undefined && init.body !== null) {
    if (typeof init.body === "string") {
      if (!this._headers.has("content-type")) this._headers.set("content-type", "text/plain;charset=UTF-8");
    } else if (typeof URLSearchParams === "function" && init.body instanceof URLSearchParams) {
      if (!this._headers.has("content-type")) this._headers.set("content-type", "application/x-www-form-urlencoded;charset=UTF-8");
    } else if (typeof Blob === "function" && init.body instanceof Blob) {
      if (init.body.type && !this._headers.has("content-type")) {
        this._headers.set("content-type", init.body.type);
      }
    } else if (typeof FormData === "function" && init.body instanceof FormData) {
      const ser = serializeFormDataBody(init.body);
      this._body = ser.body;
      if (!this._headers.has("content-type")) this._headers.set("content-type", ser.contentType);
    } else if (!(init.body instanceof ArrayBuffer) && !ArrayBuffer.isView(init.body) && !(typeof ReadableStream === "function" && init.body instanceof ReadableStream)) {
      this._body = String(init.body);
      if (!this._headers.has("content-type")) this._headers.set("content-type", "text/plain;charset=UTF-8");
    }
  }
  this._rawMimeType = extractMimeFromHeaders(this._headers);
  this._bodyUsed = false;
  this._keepalive = init.keepalive !== undefined ? Boolean(init.keepalive) : (isReq ? Boolean(input.keepalive) : false);
  if (this._keepalive && this._bodyStream) {
    throw new TypeError("Failed to construct 'Request': Cannot construct a Request with keepalive and a ReadableStream body.");
  }
  if (init.priority !== undefined) {
    const pr = String(init.priority);
    if (pr !== "high" && pr !== "low" && pr !== "auto") {
      throw new TypeError("Failed to construct 'Request': Invalid priority '" + pr + "'.");
    }
    this._priority = pr;
  } else {
    this._priority = isReq && input._priority ? input._priority : "auto";
  }
  this._destination = isReq ? input.destination : "";
  this._integrity = init.integrity !== undefined ? String(init.integrity) : (isReq ? input.integrity : "");
  this._isReloadNavigation = isReq ? Boolean(input.isReloadNavigation) : false;
  this._isHistoryNavigation = isReq ? Boolean(input.isHistoryNavigation) : false;
  const credVal = init.credentials !== undefined ? String(init.credentials) : (isReq ? input.credentials : "same-origin");
  if (credVal !== "omit" && credVal !== "same-origin" && credVal !== "include") {
    throw new TypeError("Failed to construct 'Request': The provided value '" + credVal + "' is not a valid enum value of type RequestCredentials.");
  }
  this._credentials = credVal;
  const cacheVal = init.cache !== undefined ? String(init.cache) : (isReq ? input.cache : "default");
  if (cacheVal !== "default" && cacheVal !== "no-store" && cacheVal !== "reload" && cacheVal !== "no-cache" && cacheVal !== "force-cache" && cacheVal !== "only-if-cached") {
    throw new TypeError("Failed to construct 'Request': The provided value '" + cacheVal + "' is not a valid enum value of type RequestCache.");
  }
  this._cache = cacheVal;
  if (this._cache === "only-if-cached" && this._mode !== "same-origin") {
    throw new TypeError("Failed to construct 'Request': Cannot construct a Request with a cache mode of 'only-if-cached' and a mode of '" + this._mode + "'");
  }
  const redirVal = init.redirect !== undefined ? String(init.redirect) : (isReq ? input.redirect : "follow");
  if (redirVal !== "follow" && redirVal !== "error" && redirVal !== "manual") {
    throw new TypeError("Failed to construct 'Request': The provided value '" + redirVal + "' is not a valid enum value of type RequestRedirect.");
  }
  this._redirect = redirVal;

  const rp = init.referrerPolicy !== undefined ? String(init.referrerPolicy) : (isReq ? input.referrerPolicy : "");
  if (!VALID_REFERRER_POLICIES.has(rp)) {
    throw new TypeError("Failed to construct 'Request': The provided value '" + rp + "' is not a valid enum value of type ReferrerPolicy.");
  }
  this._referrerPolicy = rp;

  if (init.referrer !== undefined) {
    this._referrer = resolveRequestReferrer(init.referrer);
  } else if (isReq) {
    this._referrer = input.referrer;
  } else {
    this._referrer = "about:client";
  }
  if (pendingTeeStream) {
    const teed = pendingTeeStream.tee();
    input._body = teed[0];
    input._bodyUsed = true;
    this._body = teed[1];
    this._bodyStream = teed[1];
  } else if (isReq && input._body !== null && input._body !== undefined) {
    input._bodyUsed = true;
  }
  const hasSig = Object.prototype.hasOwnProperty.call(init, "signal");
  const baseSig = (typeof AbortController === "function") ? new AbortController().signal : {};
  let srcSig = null;
  if (hasSig) {
    if (init.signal !== null && init.signal !== undefined) {
      if (typeof AbortSignal === "function" && !(init.signal instanceof AbortSignal)) {
        throw new TypeError("Failed to construct 'Request': Failed to read the 'signal' property from 'RequestInit': Failed to convert value to 'AbortSignal'.");
      }
      srcSig = init.signal;
    }
  } else if (isReq && input.signal) {
    srcSig = input.signal;
  }
  if (srcSig) {
    if (srcSig.aborted) {
      if (typeof baseSig._abort === "function") baseSig._abort(srcSig.reason);
    } else if (Array.isArray(srcSig._dependents)) {
      srcSig._dependents.push(baseSig);
    } else if (typeof srcSig.addEventListener === "function") {
      srcSig.addEventListener("abort", function () {
        if (typeof baseSig._abort === "function") baseSig._abort(srcSig.reason);
      });
    }
  }
  this._signal = baseSig;
}

Object.defineProperty(Request.prototype, "url", {
  get: function () { return this._url; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "method", {
  get: function () { return this._method; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "headers", {
  get: function () { return this._headers; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "signal", {
  get: function () { return this._signal; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "mode", {
  get: function () { return this._mode; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "credentials", {
  get: function () { return this._credentials; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "cache", {
  get: function () { return this._cache; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "redirect", {
  get: function () { return this._redirect; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "referrerPolicy", {
  get: function () { return this._referrerPolicy; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "referrer", {
  get: function () { return this._referrer; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "keepalive", {
  get: function () { return Boolean(this._keepalive); },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "destination", {
  get: function () { return this._destination || ""; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "integrity", {
  get: function () { return this._integrity || ""; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "isReloadNavigation", {
  get: function () { return Boolean(this._isReloadNavigation); },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "isHistoryNavigation", {
  get: function () { return Boolean(this._isHistoryNavigation); },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "duplex", {
  get: function () { return this._duplex || "half"; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "body", {
  get: function () {
    if (this._body === null || this._body === undefined) return null;
    if (this._bodyStream) return this._bodyStream;
    if (typeof ReadableStream !== "function") return null;
    const rawBody = this._body;
    const rsOpts = Object.create(null);
    rsOpts.type = "bytes";
    rsOpts.start = function (controller) {
      if (rawBody instanceof Uint8Array) {
        if (rawBody.byteLength > 0) controller.enqueue(rawBody);
        controller.close();
        return;
      }
      if (rawBody instanceof ArrayBuffer) {
        const u8 = new Uint8Array(rawBody);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      if (ArrayBuffer.isView(rawBody)) {
        const u8 = new Uint8Array(rawBody.buffer, rawBody.byteOffset, rawBody.byteLength);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      if (typeof rawBody === "string") {
        const u8 = stringToUtf8(rawBody);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      readBodyAsUint8Array(rawBody).then(function (u8) {
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
      }, function (e) {
        controller.error(e);
      });
    };
    this._bodyStream = new ReadableStream(rsOpts, Object.create(null));
    return this._bodyStream;
  },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Request.prototype, "bodyUsed", {
  get: function () { return Boolean(this._bodyUsed || (this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed))); },
  configurable: true,
  enumerable: true,
});

Request.prototype._consumeBytes = function () {
  if (this._bodyUsed || (this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed))) {
    return Promise.reject(new TypeError("Failed to execute on 'Request': body stream already read"));
  }
  if (this._body === null || this._body === undefined) {
    return Promise.resolve(new Uint8Array(0));
  }
  this._bodyUsed = true;
  return readBodyAsUint8Array(this._body);
};

Request.prototype.clone = function () {
  if (this._bodyUsed || (this._bodyStream && this._bodyStream.locked)) {
    throw new TypeError("Failed to execute 'clone' on 'Request': Request body is already used");
  }
  let clonedBody = this._body;
  const stream = this._bodyStream || (typeof ReadableStream === "function" && this._body instanceof ReadableStream ? this._body : null);
  if (stream) {
    const teed = stream.tee();
    this._body = teed[0];
    this._bodyStream = teed[0];
    clonedBody = teed[1];
  }
  const cloned = new Request(this._url, {
    method: this._method,
    headers: new Headers(this._headers),
    mode: this._mode,
    credentials: this._credentials,
    cache: this._cache,
    redirect: this._redirect,
    referrerPolicy: this._referrerPolicy,
    signal: this._signal,
  });
  cloned._body = clonedBody;
  cloned._bodyStream = (typeof ReadableStream === "function" && clonedBody instanceof ReadableStream) ? clonedBody : null;
  cloned._rawMimeType = this._rawMimeType;
  cloned._referrer = this._referrer;
  cloned._blobObj = this._blobObj;
  return cloned;
};

Request.prototype.blob = function () {
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const hasCt = self._headers && typeof self._headers.has === "function" ? self._headers.has("content-type") : true;
    const mime = extractMimeFromHeaders(self._headers) || (hasCt ? self._rawMimeType : "") || "";
    return new Blob([u8], { _rawType: mime, type: mime });
  });
};

Request.prototype.text = function () {
  return this._consumeBytes().then(function (u8) {
    return decodeUtf8Bytes(u8);
  });
};

Request.prototype.json = function () {
  return this.text().then(function (t) { return JSON.parse(t); });
};

Request.prototype.arrayBuffer = function () {
  return this._consumeBytes().then(function (u8) {
    return u8.buffer.slice(u8.byteOffset, u8.byteOffset + u8.byteLength);
  });
};

Request.prototype.bytes = function () {
  return this._consumeBytes();
};

Response.prototype.formData = function () {
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const ct = self._rawMimeType || self._headers.get("content-type") || "";
    return parseFormDataFromBytes(u8, ct);
  });
};

Request.prototype.formData = function () {
  if (typeof FormData !== "function") {
    return Promise.reject(new TypeError("FormData is not defined"));
  }
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const ct = (self._headers && typeof self._headers.get === "function") ? String(self._headers.get("content-type") || "") : "";
    return parseFormDataFromBytes(u8, ct);
  });
};

markNative(Request, "Request");
markNative(Request.prototype.clone, "clone");
markNative(Request.prototype.blob, "blob");
markNative(Request.prototype.text, "text");
markNative(Request.prototype.json, "json");
markNative(Request.prototype.arrayBuffer, "arrayBuffer");
markNative(Request.prototype.bytes, "bytes");
markNative(Request.prototype.formData, "formData");

function validateResponseStatusText(st) {
  const s = String(st);
  for (let i = 0; i < s.length; i++) {
    const c = s.charCodeAt(i);
    if (c === 0 || c === 10 || c === 13 || c > 255) {
      throw new TypeError("Failed to construct 'Response': Invalid statusText");
    }
  }
  return s;
}

function normalizeFdCRLF(s) {
  return String(s).replace(/\r\n?|\n/g, "\r\n");
}

function escFdParam(s) {
  return String(s).replace(/\r/g, "%0D").replace(/\n/g, "%0A").replace(/"/g, "%22");
}

function serializeFormDataBody(fd) {
  const boundary = "----CapSurfFormBoundary" + Math.random().toString(36).slice(2);
  const chunks = [];
  let totalLen = 0;
  function pushBytes(u8) {
    if (u8 && u8.byteLength > 0) {
      chunks.push(u8);
      totalLen += u8.byteLength;
    }
  }
  function pushStr(s) {
    pushBytes(stringToUtf8(s));
  }
  const crlf = stringToUtf8("\r\n");
  fd.forEach(function (val, key) {
    pushStr("--" + boundary + "\r\n");
    const kEsc = escFdParam(normalizeFdCRLF(key));
    if (typeof File === "function" && val instanceof File) {
      const fname = val.name != null ? escFdParam(val.name) : "blob";
      pushStr('Content-Disposition: form-data; name="' + kEsc + '"; filename="' + fname + '"\r\n');
      pushStr("Content-Type: " + (val.type || "application/octet-stream") + "\r\n\r\n");
      if (val._bytes instanceof Uint8Array) pushBytes(val._bytes);
      else if (val._parts) pushStr(val._parts.join(""));
      pushBytes(crlf);
    } else if (typeof Blob === "function" && val instanceof Blob) {
      pushStr('Content-Disposition: form-data; name="' + kEsc + '"; filename="blob"\r\n');
      pushStr("Content-Type: " + (val.type || "application/octet-stream") + "\r\n\r\n");
      if (val._bytes instanceof Uint8Array) pushBytes(val._bytes);
      else if (val._parts) pushStr(val._parts.join(""));
      pushBytes(crlf);
    } else {
      pushStr('Content-Disposition: form-data; name="' + kEsc + '"\r\n\r\n');
      pushStr(normalizeFdCRLF(val) + "\r\n");
    }
  });
  pushStr("--" + boundary + "--\r\n");
  const out = new Uint8Array(totalLen);
  let off = 0;
  for (let i = 0; i < chunks.length; i++) {
    out.set(chunks[i], off);
    off += chunks[i].byteLength;
  }
  return { body: out, contentType: "multipart/form-data; boundary=" + boundary };
}

function readBodyStreamToBytes(body, onSuccess, onError) {
  let reader;
  try {
    reader = body.getReader();
  } catch (e) {
    onError(e);
    return;
  }
  const chunks = [];
  let totalLen = 0;
  function finish() {
    const out = new Uint8Array(totalLen);
    let off = 0;
    for (let i = 0; i < chunks.length; i++) {
      out.set(chunks[i], off);
      off += chunks[i].byteLength;
    }
    onSuccess(out);
  }
  if (typeof reader._readRequest === "function") {
    function pumpReq() {
      reader._readRequest(
        function (v) {
          if (!(v instanceof Uint8Array)) {
            const err = new TypeError("Body stream chunk must be a Uint8Array");
            try { reader.cancel(err); } catch (_) {}
            onError(err);
            return;
          }
          chunks.push(v);
          totalLen += v.byteLength;
          pumpReq();
        },
        finish,
        onError
      );
    }
    pumpReq();
    return;
  }
  function pump() {
    reader.read().then(function (step) {
      if (step.done) {
        finish();
        return;
      }
      const v = step.value;
      if (!(v instanceof Uint8Array)) {
        const err = new TypeError("Body stream chunk must be a Uint8Array");
        try { reader.cancel(err); } catch (_) {}
        onError(err);
        return;
      }
      chunks.push(v);
      totalLen += v.byteLength;
      pump();
    }, onError);
  }
  pump();
}

function readBodyAsUint8Array(body) {
  if (body === null || body === undefined) {
    return Promise.resolve(new Uint8Array(0));
  }
  if ((typeof ReadableStream === "function" && body instanceof ReadableStream) ||
      (body && typeof body === "object" && typeof body.getReader === "function" && typeof body.tee === "function")) {
    return new Promise(function (resolve, reject) {
      readBodyStreamToBytes(body, resolve, reject);
    });
  }
  if (typeof Blob === "function" && body instanceof Blob) {
    if (typeof body.arrayBuffer === "function") {
      return body.arrayBuffer().then(function (ab) { return new Uint8Array(ab); });
    }
  }
  if (body instanceof ArrayBuffer) {
    return Promise.resolve(new Uint8Array(body.slice(0)));
  }
  if (ArrayBuffer.isView(body)) {
    const view = new Uint8Array(body.buffer, body.byteOffset, body.byteLength);
    const copy = new Uint8Array(view.byteLength);
    copy.set(view);
    return Promise.resolve(copy);
  }
  return Promise.resolve(stringToUtf8(String(body)));
}

function decodeUtf8Bytes(u8) {
  if (typeof TextDecoder === "function") {
    return new TextDecoder("utf-8").decode(u8);
  }
  let s = "";
  for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]);
  return s;
}

function Response(body, init) {
  init = init || Object.create(null);
  const hasInit = function (k) { return Object.prototype.hasOwnProperty.call(init, k); };
  const status = (hasInit("status") && init.status !== undefined) ? Number(init.status) : 200;
  if (!(hasInit("_allowAnyStatus") && init._allowAnyStatus) && (!Number.isFinite(status) || status < 200 || status > 599)) {
    throw new RangeError("Failed to construct 'Response': The status provided (" + status + ") is outside the range [200, 599].");
  }
  const statusText = (hasInit("statusText") && init.statusText !== undefined) ? validateResponseStatusText(init.statusText) : "";
  if ((status === 204 || status === 205 || status === 304) && body !== undefined && body !== null) {
    throw new TypeError("Failed to construct 'Response': Response with null body status cannot have body");
  }
  this._status = status;
  this._statusText = statusText;
  this._realmUint8Array = Uint8Array;
  this._signal = (hasInit("_signal") && init._signal) ? init._signal : null;
  this._ok = this._status >= 200 && this._status < 300;
  this._type = (hasInit("type") && init.type !== undefined) ? String(init.type) : "default";
  this._url = (hasInit("url") && init.url !== undefined) ? String(init.url) : "";
  this._redirected = Boolean(hasInit("redirected") && init.redirected);
  this._headers = new Headers();
  this._headers._guard = "response";
  if (hasInit("headers") && init.headers !== undefined) {
    const tmpHeaders = new Headers(init.headers);
    const selfHeaders = this._headers;
    if (tmpHeaders._map instanceof Map && selfHeaders._map instanceof Map) {
      tmpHeaders._map.forEach(function (v, k) {
        selfHeaders._map.set(k, v);
      });
      if (Array.isArray(tmpHeaders._setCookies) && tmpHeaders._setCookies.length > 0) {
        selfHeaders._setCookies = tmpHeaders._setCookies.slice();
      }
    } else {
      tmpHeaders.forEach(function (v, k) {
        selfHeaders.append(k, v);
      });
    }
  }
  this._bodyUsed = false;
  this._bodyStream = null;

  if (body === undefined || body === null) {
    this._body = null;
  } else if (typeof URLSearchParams === "function" && body instanceof URLSearchParams) {
    this._body = body.toString();
    if (!this._headers.has("content-type")) {
      this._headers.set("content-type", "application/x-www-form-urlencoded;charset=UTF-8");
    }
  } else if (typeof FormData === "function" && body instanceof FormData) {
    const serialized = serializeFormDataBody(body);
    this._body = serialized.body;
    if (!this._headers.has("content-type")) {
      this._headers.set("content-type", serialized.contentType);
    }
  } else if (typeof Blob === "function" && body instanceof Blob) {
    this._body = body;
    if (!this._headers.has("content-type") && body.type) {
      this._headers.set("content-type", body.type);
    }
  } else if (typeof body === "string") {
    this._body = body;
    if (!this._headers.has("content-type")) {
      this._headers.set("content-type", "text/plain;charset=UTF-8");
    }
  } else if (body instanceof ArrayBuffer || ArrayBuffer.isView(body)) {
    if (body instanceof ArrayBuffer) {
      this._body = new Uint8Array(body.slice(0));
    } else {
      const view = new Uint8Array(body.buffer, body.byteOffset, body.byteLength);
      const copy = new Uint8Array(view.byteLength);
      copy.set(view);
      this._body = copy;
    }
  } else if ((typeof ReadableStream === "function" && body instanceof ReadableStream) ||
             (body && typeof body === "object" && typeof body.getReader === "function" && typeof body.tee === "function")) {
    if (body.locked || body._disturbed) {
      throw new TypeError("Failed to construct 'Response': ReadableStream is locked or disturbed");
    }
    this._body = body;
    this._bodyStream = body;
  } else {
    this._body = String(body);
    if (!this._headers.has("content-type")) {
      this._headers.set("content-type", "text/plain;charset=UTF-8");
    }
  }
  if (init._immutableHeaders) {
    this._headers._guard = "immutable";
  }
  this._rawMimeType = extractMimeFromHeaders(this._headers);
}

Response.error = function () {
  return new Response(null, {
    status: 0,
    statusText: "",
    type: "error",
    _allowAnyStatus: true,
    _immutableHeaders: true,
  });
};

Response.redirect = function (url, status) {
  const st = status === undefined ? 302 : Number(status);
  if (st !== 301 && st !== 302 && st !== 303 && st !== 307 && st !== 308) {
    throw new RangeError("Failed to execute 'redirect' on 'Response': Invalid status code");
  }
  let resolved = String(url);
  try {
    const loc = (typeof location !== "undefined" && location) || (typeof globalThis !== "undefined" && globalThis.location);
    const base = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
    resolved = new URL(resolved, base).href;
  } catch (e) {
    throw new TypeError("Failed to execute 'redirect' on 'Response': Invalid URL");
  }
  return new Response(null, {
    status: st,
    headers: { location: resolved },
    _immutableHeaders: true,
  });
};

Response.json = function (data, init) {
  const jsonStr = JSON.stringify(data);
  if (jsonStr === undefined) {
    throw new TypeError("Failed to execute 'json' on 'Response': The data is not JSON-serializable");
  }
  const opts = init ? Object.assign({}, init) : {};
  const headers = new Headers(opts.headers);
  if (!headers.has("content-type")) {
    headers.set("content-type", "application/json");
  }
  opts.headers = headers;
  return new Response(jsonStr, opts);
};

Object.defineProperty(Response.prototype, "status", {
  get: function () { return this._status; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "statusText", {
  get: function () { return this._statusText; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "ok", {
  get: function () { return this._ok; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "type", {
  get: function () { return this._type; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "url", {
  get: function () { return this._url; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "redirected", {
  get: function () { return this._redirected; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "headers", {
  get: function () { return this._headers; },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "bodyUsed", {
  get: function () { return Boolean(this._bodyUsed || (this._bodyStream && this._bodyStream._disturbed)); },
  configurable: true,
  enumerable: true,
});
Object.defineProperty(Response.prototype, "body", {
  get: function () {
    if (this._body === null) return null;
    if (this._bodyStream) return this._bodyStream;
    if (typeof ReadableStream !== "function") return null;
    const rawBody = this._body;
    const rsOpts = Object.create(null);
    rsOpts.type = "bytes";
    rsOpts.start = function (controller) {
      if (rawBody instanceof Uint8Array) {
        if (rawBody.byteLength > 0) controller.enqueue(rawBody);
        controller.close();
        return;
      }
      if (rawBody instanceof ArrayBuffer) {
        const u8 = new Uint8Array(rawBody);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      if (ArrayBuffer.isView(rawBody)) {
        const u8 = new Uint8Array(rawBody.buffer, rawBody.byteOffset, rawBody.byteLength);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      if (typeof rawBody === "string") {
        const u8 = stringToUtf8(rawBody);
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
        return;
      }
      readBodyAsUint8Array(rawBody).then(function (u8) {
        if (u8.byteLength > 0) controller.enqueue(u8);
        controller.close();
      }, function (e) {
        controller.error(e);
      });
    };
    this._bodyStream = new ReadableStream(rsOpts, Object.create(null));
    return this._bodyStream;
  },
  configurable: true,
  enumerable: true,
});

Response.prototype._consumeBytes = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  if (this._bodyUsed || (this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed))) {
    return Promise.reject(new TypeError("Failed to execute on 'Response': body stream already read"));
  }
  if (this._body === null) {
    return Promise.resolve(new Uint8Array(0));
  }
  const stream = this.body;
  this._bodyUsed = true;
  return readBodyAsUint8Array(stream || this._body);
};

Response.prototype.clone = function () {
  if (this._bodyUsed || (this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed))) {
    throw new TypeError("Failed to execute 'clone' on 'Response': Response body is already used");
  }
  let clonedBody = this._body;
  const stream = this._bodyStream || (typeof ReadableStream === "function" && this._body instanceof ReadableStream ? this._body : null);
  if (stream) {
    const teed = stream.tee();
    this._body = teed[0];
    this._bodyStream = teed[0];
    clonedBody = teed[1];
  }
  const clonedHeaders = new Headers(this._headers);
  return new Response(clonedBody, {
    status: this._status,
    statusText: this._statusText,
    type: this._type,
    url: this._url,
    redirected: this._redirected,
    headers: clonedHeaders,
    _allowAnyStatus: this._type === "error" || this._type === "opaque" || this._type === "opaqueredirect",
    _immutableHeaders: this._headers._guard === "immutable",
    _signal: this._signal,
  });
};

Response.prototype.blob = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const hasCt = self._headers && typeof self._headers.has === "function" ? self._headers.has("content-type") : true;
    const mime = extractMimeFromHeaders(self._headers) || (hasCt ? self._rawMimeType : "") || "";
    const blob = new Blob([u8], { _rawType: mime, type: mime });
    return blob;
  });
};

Response.prototype.bytes = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  const RealmU8 = (this && this._realmUint8Array) || Uint8Array;
  return this._consumeBytes().then(function (u8) {
    if (RealmU8 === Uint8Array) return u8;
    const out = new RealmU8(u8.byteLength);
    out.set(u8);
    return out;
  });
};

Response.prototype.text = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason);
  }
  if (this._bodyUsed || (this._bodyStream && (this._bodyStream.locked || this._bodyStream._disturbed))) {
    return Promise.reject(new TypeError("Failed to execute 'text' on 'Response': body stream already read"));
  }
  if (this._body === null) {
    return Promise.resolve("");
  }
  const stream = this.body;
  this._bodyUsed = true;
  if (stream) {
    return new Promise((resolve, reject) => {
      readBodyStreamToBytes(stream, function (u8) {
        let s = decodeUtf8Bytes(u8);
        if (s.charCodeAt(0) === 0xFEFF) s = s.slice(1);
        resolve(s);
      }, reject);
    });
  }
  return this._consumeBytes().then(function (u8) {
    let s = decodeUtf8Bytes(u8);
    if (s.charCodeAt(0) === 0xFEFF) s = s.slice(1);
    return s;
  });
};

Response.prototype.json = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  return this.text().then(function (s) {
    return JSON.parse(s);
  });
};

Response.prototype.arrayBuffer = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  return this._consumeBytes().then(function (u8) {
    return u8.buffer.slice(u8.byteOffset, u8.byteOffset + u8.byteLength);
  });
};

Response.prototype.formData = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const ct = self._rawMimeType || self._headers.get("content-type") || "";
    return parseFormDataFromBytes(u8, ct);
  });
};

Response.prototype.textStream = function () {
  if (this._bodyUsed) {
    throw new TypeError("Failed to execute 'textStream' on 'Response': body stream already read");
  }
  if (this._bodyStream && this._bodyStream.locked) {
    throw new TypeError("Failed to execute 'textStream' on 'Response': body stream is locked");
  }
  if (this._body === null) {
    return new ReadableStream({
      start: function (controller) { controller.close(); },
    });
  }
  this._bodyUsed = true;
  if (typeof ReadableStream === "function" && this._body instanceof ReadableStream) {
    const reader = this._body.getReader();
    return new ReadableStream({
      pull: function (controller) {
        return reader.read().then(function (step) {
          if (step.done) {
            controller.close();
            return;
          }
          const v = step.value;
          const u8 = v instanceof Uint8Array ? v : (v instanceof ArrayBuffer ? new Uint8Array(v) : (ArrayBuffer.isView(v) ? new Uint8Array(v.buffer, v.byteOffset, v.byteLength) : stringToUtf8(String(v))));
          const txt = decodeUtf8Bytes(u8);
          if (txt.length > 0) controller.enqueue(txt);
        });
      },
    });
  }
  const rawBody = this._body;
  return new ReadableStream({
    start: function (controller) {
      readBodyAsUint8Array(rawBody).then(function (u8) {
        if (u8.byteLength > 0) {
          const txt = decodeUtf8Bytes(u8);
          if (txt.length > 0) controller.enqueue(txt);
        }
        controller.close();
      }, function (e) {
        controller.error(e);
      });
    },
  });
};

function parseFormDataFromBytes(u8, ct) {
  const bodyStr = decodeUtf8Bytes(u8);
  const fd = new FormData();
  if (ct.toLowerCase().indexOf("application/x-www-form-urlencoded") !== -1) {
    const sp = new URLSearchParams(bodyStr);
    sp.forEach(function (v, k) { fd.append(k, v); });
    return fd;
  }
  let boundary = "";
  const bm = /boundary=(?:"([^"]+)"|([^;\s]+))/i.exec(ct);
  if (bm) {
    boundary = bm[1] || bm[2] || "";
  } else if (bodyStr.startsWith("--") && ct.toLowerCase().indexOf("multipart/form-data") !== -1) {
    const eol = bodyStr.indexOf("\n");
    if (eol > 2) boundary = bodyStr.slice(2, eol).replace(/\r$/, "");
  }
  if (!boundary || ct.toLowerCase().indexOf("multipart/form-data") === -1) {
    throw new TypeError("Invalid MIME type for formData()");
  }
  const delim = "--" + boundary;
  if (bodyStr.indexOf(delim) === -1) {
    throw new TypeError("Invalid multipart/form-data body");
  }
  const parts = bodyStr.split(delim);
  let sawClose = false;
  for (let i = 1; i < parts.length; i++) {
    let part = parts[i];
    if (part.startsWith("--")) {
      sawClose = true;
      break;
    }
    if (!part.startsWith("\r\n") && !part.startsWith("\n")) {
      throw new TypeError("Invalid multipart/form-data body");
    }
    if (part.startsWith("\r\n")) part = part.slice(2);
    else if (part.startsWith("\n")) part = part.slice(1);
    let sepIdx = part.indexOf("\r\n\r\n");
    let sepLen = 4;
    if (sepIdx === -1) { sepIdx = part.indexOf("\n\n"); sepLen = 2; }
    if (sepIdx === -1) throw new TypeError("Invalid multipart/form-data body");
    const hdrRaw = part.slice(0, sepIdx);
    let val = part.slice(sepIdx + sepLen);
    if (val.endsWith("\r\n")) val = val.slice(0, -2);
    else if (val.endsWith("\n")) val = val.slice(0, -1);
    const nm = /(?:^|;\s*)name="([^"]*)"/i.exec(hdrRaw);
    if (!nm) continue;
    const fieldName = nm[1];
    const fnm = /(?:^|;\s*)filename="([^"]*)"/i.exec(hdrRaw);
    if (fnm && typeof File === "function") {
      const ctm = /content-type:\s*([^\r\n]+)/i.exec(hdrRaw);
      fd.append(fieldName, new File([val], fnm[1], { type: ctm ? ctm[1].trim() : "application/octet-stream" }));
    } else {
      fd.append(fieldName, val);
    }
  }
  if (!sawClose) {
    throw new TypeError("Invalid multipart/form-data body");
  }
  return fd;
}

Response.prototype.formData = function () {
  if (this._signal && this._signal.aborted) {
    return Promise.reject(this._signal.reason !== undefined ? this._signal.reason : new DOMException("The operation was aborted.", "AbortError"));
  }
  if (typeof FormData !== "function") {
    return Promise.reject(new TypeError("FormData is not defined"));
  }
  const self = this;
  return this._consumeBytes().then(function (u8) {
    const ct = (self._headers && typeof self._headers.get === "function") ? String(self._headers.get("content-type") || "") : "";
    return parseFormDataFromBytes(u8, ct);
  });
};

markNative(Response, "Response");
markNative(Response.error, "error");
markNative(Response.redirect, "redirect");
markNative(Response.json, "json");
markNative(Response.prototype.clone, "clone");
markNative(Response.prototype.blob, "blob");
markNative(Response.prototype.bytes, "bytes");
markNative(Response.prototype.text, "text");
markNative(Response.prototype.json, "json");
markNative(Response.prototype.arrayBuffer, "arrayBuffer");
markNative(Response.prototype.textStream, "textStream");
markNative(Response.prototype.formData, "formData");

// If Request or Response were already defined by environment, enhance their .blob()
function patchExistingBodyBlob(Ctor) {
  if (Ctor && Ctor.prototype && typeof Ctor.prototype.blob === "function") {
    const origBlob = Ctor.prototype.blob;
    Ctor.prototype.blob = function () {
      const self = this;
      return origBlob.call(self).then(function (b) {
        const hasCt = self.headers && typeof self.headers.has === "function" ? self.headers.has("content-type") : true;
        if (!hasCt) {
          b._type = "";
        } else if (self._rawMimeType != null) {
          b._type = self._rawMimeType;
        } else {
          try {
            const ct = self.headers && self.headers.get ? self.headers.get("content-type") : null;
            if (ct) {
              const mime = parseAndSerializeMimeType(ct);
              if (mime) b._type = mime;
            }
          } catch (e) {}
        }
        return b;
      });
    };
  }
}

// ... (existing code, added at the end)

const _TEXT_DECODER_LABELS = {
  "utf-8": "utf-8", "utf8": "utf-8", "unicode-1-1-utf-8": "utf-8", "unicode11utf8": "utf-8", "unicode20utf8": "utf-8", "x-unicode20utf8": "utf-8",
  "utf-16le": "utf-16le", "utf-16": "utf-16le", "ucs-2": "utf-16le", "unicode": "utf-16le", "csunicode": "utf-16le", "iso-10646-ucs-2": "utf-16le",
  "utf-16be": "utf-16be", "unicodefffe": "utf-16be",
  "windows-1252": "windows-1252", "iso-8859-1": "windows-1252", "iso_8859-1": "windows-1252", "latin1": "windows-1252", "l1": "windows-1252",
  "ascii": "windows-1252", "us-ascii": "windows-1252", "cp1252": "windows-1252", "x-cp1252": "windows-1252",
  "iso-8859-2": "iso-8859-2", "iso_8859-2": "iso-8859-2", "iso8859-2": "iso-8859-2", "iso88592": "iso-8859-2", "latin2": "iso-8859-2", "l2": "iso-8859-2", "csisolatin2": "iso-8859-2", "iso-ir-101": "iso-8859-2",
  "gbk": "gbk", "gb2312": "gbk", "x-gbk": "gbk",
  "gb18030": "gb18030",
  "shift_jis": "shift_jis", "shift-jis": "shift_jis", "sjis": "shift_jis", "x-sjis": "shift_jis",
  "euc-jp": "euc-jp", "x-euc-jp": "euc-jp",
  "big5": "big5", "big5-hkscs": "big5",
  "iso-2022-jp": "iso-2022-jp", "csiso2022jp": "iso-2022-jp",
  "iso-8859-14": "iso-8859-14", "iso8859-14": "iso-8859-14", "iso885914": "iso-8859-14", "iso_8859-14": "iso-8859-14", "iso-ir-199": "iso-8859-14", "latin8": "iso-8859-14", "l8": "iso-8859-14", "iso-celtic": "iso-8859-14"
};

function TextDecoder(label, options) {
  const raw = (label === undefined ? "utf-8" : String(label)).trim().toLowerCase();
  const enc = _TEXT_DECODER_LABELS[raw];
  if (!enc) {
    throw new RangeError("Failed to construct 'TextDecoder': The encoding label provided ('" + label + "') is invalid.");
  }
  this.label = enc;
  this.encoding = enc;
  this.fatal = options ? !!options.fatal : false;
  this.ignoreBOM = options ? !!options.ignoreBOM : false;
  this._bomSeen = false;
  this._pending = [];
}

TextDecoder.prototype.decode = function(input, options) {
  let bytes;
  if (input === undefined) {
    bytes = new Uint8Array(0);
  } else if (input instanceof ArrayBuffer) {
    try {
      bytes = new Uint8Array(input);
    } catch (_eDet) {
      bytes = new Uint8Array(0);
    }
  } else if (ArrayBuffer.isView(input)) {
    try {
      bytes = new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
    } catch (_eDet2) {
      bytes = new Uint8Array(0);
    }
  } else {
    throw new TypeError("Failed to execute 'decode' on 'TextDecoder': The provided value is not of type '(ArrayBufferView or ArrayBuffer)'");
  }
  const stream = !!(options && options.stream);
  const enc = this.encoding;

  if (enc === "utf-8") {
    const buf = this._pending.length > 0 ? this._pending.concat(Array.from(bytes)) : bytes;
    this._pending = [];
    let str = "";
    let i = 0;
    const len = buf.length;
    while (i < len) {
      const b1 = buf[i];
      if (b1 < 0x80) {
        str += String.fromCharCode(b1);
        i++;
      } else if (b1 >= 0xc2 && b1 <= 0xdf) {
        if (i + 1 >= len) {
          if (stream) { this._pending = Array.from(buf.slice(i)); break; }
          if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD"; i++;
        } else {
          const b2 = buf[i + 1];
          if ((b2 & 0xc0) !== 0x80) {
            if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i++;
          } else {
            str += String.fromCharCode(((b1 & 0x1f) << 6) | (b2 & 0x3f));
            i += 2;
          }
        }
      } else if (b1 >= 0xe0 && b1 <= 0xef) {
        if (i + 1 < len) {
          const b2 = buf[i + 1];
          const lo2 = b1 === 0xe0 ? 0xa0 : 0x80;
          const hi2 = b1 === 0xed ? 0x9f : 0xbf;
          if (b2 < lo2 || b2 > hi2) {
            if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i++; continue;
          }
        }
        if (i + 2 >= len) {
          if (stream) { this._pending = Array.from(buf.slice(i)); break; }
          if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD";
          i += (i + 1 < len && (buf[i + 1] & 0xc0) === 0x80) ? 2 : 1;
        } else {
          const b2 = buf[i + 1];
          const b3 = buf[i + 2];
          if ((b3 & 0xc0) !== 0x80) {
            if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i += 2;
          } else {
            const cp = ((b1 & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f);
            str += String.fromCharCode(cp);
            i += 3;
          }
        }
      } else if (b1 >= 0xf0 && b1 <= 0xf4) {
        if (i + 1 < len) {
          const b2 = buf[i + 1];
          const lo2 = b1 === 0xf0 ? 0x90 : 0x80;
          const hi2 = b1 === 0xf4 ? 0x8f : 0xbf;
          if (b2 < lo2 || b2 > hi2) {
            if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i++; continue;
          }
        }
        if (i + 2 < len && (buf[i + 2] & 0xc0) !== 0x80) {
          if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD"; i += 2; continue;
        }
        if (i + 3 >= len) {
          if (stream) { this._pending = Array.from(buf.slice(i)); break; }
          if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD";
          i = len;
        } else {
          const b2 = buf[i + 1];
          const b3 = buf[i + 2];
          const b4 = buf[i + 3];
          if ((b4 & 0xc0) !== 0x80) {
            if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i += 3;
          } else {
            let cp = ((b1 & 0x07) << 18) | ((b2 & 0x3f) << 12) | ((b3 & 0x3f) << 6) | (b4 & 0x3f);
            cp -= 0x10000;
            str += String.fromCharCode((cp >> 10) + 0xd800, (cp & 0x3ff) + 0xdc00);
            i += 4;
          }
        }
      } else {
        if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
        str += "\uFFFD";
        i++;
      }
    }
    if (!this.ignoreBOM && !this._bomSeen && str.length > 0) {
      this._bomSeen = true;
      if (str.charCodeAt(0) === 0xfeff) str = str.slice(1);
    }
    if (!stream) {
      this._bomSeen = false;
      this._pending = [];
    }
    return str;
  }

  if (enc === "iso-2022-jp") {
    let buf = bytes;
    if (this._pending.length > 0) {
      buf = new Uint8Array(this._pending.length + bytes.length);
      buf.set(this._pending, 0);
      buf.set(bytes, this._pending.length);
    }
    this._pending = [];
    let state = this._isoState || 0; // 0: ASCII, 1: Roman, 2: Katakana, 3: LeadByte, 4: EscStart, 5: EscDollar
    let out = "";
    for (let i = 0; i < buf.length; i++) {
      const b = buf[i];
      if (state === 4) {
        if (b === 0x24) { state = 5; continue; }
        if (b === 0x28) { state = 6; continue; }
        if (this.fatal) { this._pending = []; this._isoState = 0; throw new TypeError("The encoded data was not valid."); }
        out += "\uFFFD";
        state = 0;
        i--;
        continue;
      }
      if (state === 5) {
        if (b === 0x40 || b === 0x42) { state = 3; continue; }
        if (this.fatal) { this._pending = []; this._isoState = 0; throw new TypeError("The encoded data was not valid."); }
        out += "\uFFFD";
        state = 0;
        continue;
      }
      if (state === 6) {
        if (b === 0x42 || b === 0x4A) { state = b === 0x4A ? 1 : 0; continue; }
        if (b === 0x49) { state = 2; continue; }
        if (this.fatal) { this._pending = []; this._isoState = 0; throw new TypeError("The encoded data was not valid."); }
        out += "\uFFFD";
        state = 0;
        continue;
      }
      if (b === 0x1B) { state = 4; continue; }
      if (b === 0x0E || b === 0x0F || b > 0x7F) {
        if (this.fatal) { this._pending = []; this._isoState = 0; throw new TypeError("The encoded data was not valid."); }
        out += "\uFFFD";
        continue;
      }
      if (state === 2 && b >= 0x21 && b <= 0x5F) {
        out += String.fromCharCode(0xFF61 + (b - 0x21));
      } else if (state === 1 && b === 0x5C) {
        out += "\u00A5";
      } else if (state === 1 && b === 0x7E) {
        out += "\u203E";
      } else {
        out += String.fromCharCode(b);
      }
    }
    if (!stream && (state === 4 || state === 5 || state === 6)) {
      if (this.fatal) { this._pending = []; this._isoState = 0; throw new TypeError("The encoded data was not valid."); }
      out += "\uFFFD";
      state = 0;
    }
    this._isoState = stream ? state : 0;
    return out;
  }

  if (enc === "utf-16le" || enc === "utf-16be") {
    const be = enc === "utf-16be";
    let buf = bytes;
    if (this._pending.length > 0) {
      buf = new Uint8Array(this._pending.length + bytes.length);
      buf.set(this._pending, 0);
      buf.set(bytes, this._pending.length);
    }
    this._pending = [];
    let str = "";
    let i = 0;
    const evenLen = buf.length & ~1;
    while (i < evenLen) {
      const cu = be ? ((buf[i] << 8) | buf[i + 1]) : (buf[i] | (buf[i + 1] << 8));
      if (cu >= 0xD800 && cu <= 0xDBFF) {
        if (i + 2 < evenLen) {
          const nextCu = be ? ((buf[i + 2] << 8) | buf[i + 3]) : (buf[i + 2] | (buf[i + 3] << 8));
          if (nextCu >= 0xDC00 && nextCu <= 0xDFFF) {
            str += String.fromCharCode(cu, nextCu);
            i += 4;
            continue;
          }
        } else if (stream && evenLen === buf.length) {
          this._pending = [buf[i], buf[i + 1]];
          i += 2;
          break;
        }
        if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
        str += "\uFFFD";
        i += 2;
      } else if (cu >= 0xDC00 && cu <= 0xDFFF) {
        if (this.fatal) { this._pending = []; this._bomSeen = false; throw new TypeError("The encoded data was not valid."); }
        str += "\uFFFD";
        i += 2;
      } else {
        str += String.fromCharCode(cu);
        i += 2;
      }
    }
    if (i < buf.length) {
      if (stream) {
        for (let k = i; k < buf.length; k++) this._pending.push(buf[k]);
      } else if (this.fatal) {
        this._pending = [];
        this._bomSeen = false;
        throw new TypeError("The encoded data was not valid.");
      } else {
        str += "\uFFFD";
      }
    }
    if (!this.ignoreBOM && !this._bomSeen && str.length > 0) {
      this._bomSeen = true;
      if (str.charCodeAt(0) === 0xfeff) str = str.slice(1);
    }
    if (!stream) {
      this._bomSeen = false;
      this._pending = [];
    }
    return str;
  }

  if (enc === "iso-8859-2") {
    const _iso2 = [
      0x00A0,0x0104,0x02D8,0x0141,0x00A4,0x013D,0x015A,0x00A7,0x00A8,0x0160,0x015E,0x0164,0x0179,0x00AD,0x017D,0x017B,
      0x00B0,0x0105,0x02DB,0x0142,0x00B4,0x013E,0x015B,0x02C7,0x00B8,0x0161,0x015F,0x0165,0x017A,0x02DD,0x017E,0x017C,
      0x0154,0x00C1,0x00C2,0x0102,0x00C4,0x0139,0x0106,0x00C7,0x010C,0x00C9,0x0118,0x00CB,0x011A,0x00CD,0x00CE,0x010E,
      0x0110,0x0143,0x0147,0x00D3,0x00D4,0x0150,0x00D6,0x00D7,0x0158,0x016E,0x00DA,0x0170,0x00DC,0x00DD,0x0162,0x00DF,
      0x0155,0x00E1,0x00E2,0x0103,0x00E4,0x013A,0x0107,0x00E7,0x010D,0x00E9,0x0119,0x00EB,0x011B,0x00ED,0x00EE,0x010F,
      0x0111,0x0144,0x0148,0x00F3,0x00F4,0x0151,0x00F6,0x00F7,0x0159,0x016F,0x00FA,0x0171,0x00FC,0x00FD,0x0163,0x02D9
    ];
    let str = "";
    for (let i = 0; i < bytes.length; i++) {
      const b = bytes[i];
      str += String.fromCharCode(b < 0xA0 ? b : _iso2[b - 0xA0]);
    }
    return str;
  }

  if (enc === "iso-8859-14") {
    const _iso14 = [
      0x00A0,0x1E02,0x1E03,0x00A3,0x010A,0x010B,0x1E0A,0x00A7,0x1E80,0x00A9,0x1E82,0x1E0B,0x1EF2,0x00AD,0x00AE,0x0178,
      0x1E1E,0x1E1F,0x0120,0x0121,0x1E40,0x1E41,0x00B6,0x1E56,0x1E81,0x1E57,0x1E83,0x1E60,0x1EF3,0x1E84,0x1E85,0x1E61,
      0x00C0,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x00C7,0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
      0x0174,0x00D1,0x00D2,0x00D3,0x00D4,0x00D5,0x00D6,0x1E6A,0x00D8,0x00D9,0x00DA,0x00DB,0x00DC,0x00DD,0x0176,0x00DF,
      0x00E0,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x00E7,0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
      0x0175,0x00F1,0x00F2,0x00F3,0x00F4,0x00F5,0x00F6,0x1E6B,0x00F8,0x00F9,0x00FA,0x00FB,0x00FC,0x00FD,0x0177,0x00FF
    ];
    let str = "";
    for (let i = 0; i < bytes.length; i++) {
      const b = bytes[i];
      str += String.fromCharCode(b < 0xA0 ? b : _iso14[b - 0xA0]);
    }
    return str;
  }

  if (enc === "windows-1252") {
    const _w1252 = [
      0x20ac, 0x81, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8d, 0x017d, 0x8f,
      0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x9d, 0x017e, 0x0178
    ];
    let str = "";
    for (let i = 0; i < bytes.length; i++) {
      const b = bytes[i];
      str += String.fromCharCode(b >= 0x80 && b <= 0x9f ? _w1252[b - 0x80] : b);
    }
    return str;
  }

  if (enc === "shift_jis" || enc === "gbk" || enc === "gb18030") {
    const buf = this._pending.length > 0 ? this._pending.concat(Array.from(bytes)) : bytes;
    this._pending = [];
    let str = "";
    let i = 0;
    const len = buf.length;
    if (enc === "shift_jis") {
      const SJIS_MAP = { 0x93fa: 0x65e5, 0x967b: 0x672c, 0x8cea: 0x8a9e, 0x9085: 0x6c34 };
      while (i < len) {
        const b1 = buf[i];
        if (b1 < 0x80) {
          str += String.fromCharCode(b1);
          i++;
        } else if (b1 >= 0xa1 && b1 <= 0xdf) {
          str += String.fromCharCode(0xff61 + (b1 - 0xa1));
          i++;
        } else if ((b1 >= 0x81 && b1 <= 0x9f) || (b1 >= 0xe0 && b1 <= 0xfc)) {
          if (i + 1 >= len) {
            if (stream) { this._pending = [b1]; break; }
            if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i++;
          } else {
            const b2 = buf[i + 1];
            if ((b2 >= 0x40 && b2 <= 0x7e) || (b2 >= 0x80 && b2 <= 0xfc)) {
              const key = (b1 << 8) | b2;
              if (b1 === 0x82 && b2 >= 0x9f && b2 <= 0xf1) {
                str += String.fromCharCode(0x3041 + (b2 - 0x9f));
              } else if (b1 === 0x83 && b2 >= 0x40 && b2 <= 0x96 && b2 !== 0x7f) {
                str += String.fromCharCode(0x30a1 + (b2 - 0x40) - (b2 > 0x7f ? 1 : 0));
              } else if (SJIS_MAP[key]) {
                str += String.fromCharCode(SJIS_MAP[key]);
              } else {
                str += "\uFFFD";
              }
              i += 2;
            } else {
              if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
              str += "\uFFFD"; i++;
            }
          }
        } else {
          if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD"; i++;
        }
      }
    } else {
      const GBK_MAP = { 0xd6d0: 0x4e2d, 0xcec4: 0x6587 };
      while (i < len) {
        const b1 = buf[i];
        if (b1 < 0x80) {
          str += String.fromCharCode(b1);
          i++;
        } else if (b1 === 0x80) {
          str += "\u20AC";
          i++;
        } else if (b1 >= 0x81 && b1 <= 0xfe) {
          if (i + 1 >= len) {
            if (stream) { this._pending = [b1]; break; }
            if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
            str += "\uFFFD"; i++;
          } else {
            const b2 = buf[i + 1];
            if (enc === "gb18030" && b2 >= 0x30 && b2 <= 0x39) {
              if (i + 3 >= len) {
                if (stream) { this._pending = Array.from(buf.slice(i)); break; }
                if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
                str += "\uFFFD"; i++;
              } else {
                const b3 = buf[i + 2], b4 = buf[i + 3];
                if (b3 >= 0x81 && b3 <= 0xfe && b4 >= 0x30 && b4 <= 0x39) {
                  const ptr = (((b1 - 0x81) * 10 + (b2 - 0x30)) * 126 + (b3 - 0x81)) * 10 + (b4 - 0x30);
                  if (ptr === 39263) str += "\uFEFF";
                  else if (ptr >= 189000 && ptr <= 1237575) {
                    const cp = ptr - 189000 + 0x10000 - 0x10000;
                    str += String.fromCharCode((cp >> 10) + 0xd800, (cp & 0x3ff) + 0xdc00);
                  } else {
                    str += "\uFFFD";
                  }
                  i += 4;
                } else {
                  if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
                  str += "\uFFFD"; i++;
                }
              }
            } else if ((b2 >= 0x40 && b2 <= 0x7e) || (b2 >= 0x80 && b2 <= 0xfe)) {
              const key = (b1 << 8) | b2;
              str += GBK_MAP[key] ? String.fromCharCode(GBK_MAP[key]) : "\uFFFD";
              i += 2;
            } else {
              if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
              str += "\uFFFD"; i++;
            }
          }
        } else {
          if (this.fatal) { this._pending = []; throw new TypeError("The encoded data was not valid."); }
          str += "\uFFFD"; i++;
        }
      }
    }
    if (!stream) this._pending = [];
    return str;
  }

  // Basic fallback for CJK encodings (ascii + replacement)
  let str = "";
  for (let i = 0; i < bytes.length; i++) {
    str += String.fromCharCode(bytes[i]);
  }
  return str;
};

markNative(TextDecoder, "TextDecoder");
markNative(TextDecoder.prototype.decode, "decode");

function TextEncoder() {
  this.encoding = "utf-8";
}
TextEncoder.prototype.encode = function (input = "") {
  return stringToUtf8(String(input));
};
TextEncoder.prototype.encodeInto = function (source, destination) {
  if (arguments.length < 2) {
    throw new TypeError("Failed to execute 'encodeInto' on 'TextEncoder': 2 arguments required, but only " + arguments.length + " present.");
  }
  if (!(destination instanceof Uint8Array)) {
    throw new TypeError("Failed to execute 'encodeInto' on 'TextEncoder': parameter 2 is not of type 'Uint8Array'.");
  }
  const str = String(source);
  const destLen = destination.length;
  let read = 0;
  let written = 0;
  for (let i = 0; i < str.length; i++) {
    let cp = str.charCodeAt(i);
    let step = 1;
    if (cp >= 0xd800 && cp <= 0xdbff) {
      if (i + 1 < str.length) {
        const next = str.charCodeAt(i + 1);
        if (next >= 0xdc00 && next <= 0xdfff) {
          cp = ((cp - 0xd800) << 10) + (next - 0xdc00) + 0x10000;
          step = 2;
        } else {
          cp = 0xfffd;
        }
      } else {
        cp = 0xfffd;
      }
    } else if (cp >= 0xdc00 && cp <= 0xdfff) {
      cp = 0xfffd;
    }
    const need = cp < 0x80 ? 1 : (cp < 0x800 ? 2 : (cp < 0x10000 ? 3 : 4));
    if (written + need > destLen) break;
    if (need === 1) {
      destination[written++] = cp;
    } else if (need === 2) {
      destination[written++] = 0xc0 | (cp >> 6);
      destination[written++] = 0x80 | (cp & 0x3f);
    } else if (need === 3) {
      destination[written++] = 0xe0 | (cp >> 12);
      destination[written++] = 0x80 | ((cp >> 6) & 0x3f);
      destination[written++] = 0x80 | (cp & 0x3f);
    } else {
      destination[written++] = 0xf0 | (cp >> 18);
      destination[written++] = 0x80 | ((cp >> 12) & 0x3f);
      destination[written++] = 0x80 | ((cp >> 6) & 0x3f);
      destination[written++] = 0x80 | (cp & 0x3f);
    }
    read += step;
    if (step === 2) i++;
  }
  return { read: read, written: written };
};
markNative(TextEncoder, "TextEncoder");
markNative(TextEncoder.prototype.encode, "encode");
markNative(TextEncoder.prototype.encodeInto, "encodeInto");

// -------------------------------------------------------------
// FileReader
// -------------------------------------------------------------
const _b64chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
function base64Encode(bytes) {
  let result = "";
  let i = 0;
  const len = bytes.length;
  for (; i + 2 < len; i += 3) {
    result += _b64chars[bytes[i] >> 2];
    result += _b64chars[((bytes[i] & 3) << 4) | (bytes[i + 1] >> 4)];
    result += _b64chars[((bytes[i + 1] & 15) << 2) | (bytes[i + 2] >> 6)];
    result += _b64chars[bytes[i + 2] & 63];
  }
  if (i < len) {
    result += _b64chars[bytes[i] >> 2];
    if (i + 1 < len) {
      result += _b64chars[((bytes[i] & 3) << 4) | (bytes[i + 1] >> 4)];
      result += _b64chars[(bytes[i + 1] & 15) << 2];
      result += "=";
    } else {
      result += _b64chars[(bytes[i] & 3) << 4];
      result += "==";
    }
  }
  return result;
}

function _safeQueueMicrotask(fn) {
  if (typeof queueMicrotask === "function") {
    queueMicrotask(fn);
  } else {
    Promise.resolve().then(fn);
  }
}

function FileReader() {
  if (!(this instanceof FileReader)) {
    throw new TypeError("Failed to construct 'FileReader': Please use the 'new' operator.");
  }
  EventTarget.call(this);
  this._gen = 0;
  this.readyState = 0;
  this.result = null;
  this.error = null;
  this.onloadstart = null;
  this.onprogress = null;
  this.onload = null;
  this.onabort = null;
  this.onerror = null;
  this.onloadend = null;
}

FileReader.EMPTY = 0;
FileReader.LOADING = 1;
FileReader.DONE = 2;

FileReader.prototype = Object.create(EventTarget.prototype);
FileReader.prototype.constructor = FileReader;

FileReader.prototype.EMPTY = 0;
FileReader.prototype.LOADING = 1;
FileReader.prototype.DONE = 2;

FileReader.prototype._fire = function (type, detail) {
  let event;
  try {
    event = new Event(type, { bubbles: false, cancelable: false });
    if (detail) {
      for (const k in detail) {
        if (Object.prototype.hasOwnProperty.call(detail, k)) {
          event[k] = detail[k];
        }
      }
    }
  } catch (e) {
    event = { type: type, bubbles: false, cancelable: false };
    if (detail) {
      for (const k in detail) {
        if (Object.prototype.hasOwnProperty.call(detail, k)) {
          event[k] = detail[k];
        }
      }
    }
  }
  const handler = this["on" + type];
  if (typeof handler === "function") {
    try {
      handler.call(this, event);
    } catch (e) {
      if (typeof console !== "undefined" && console.error) console.error(e);
    }
  }
  try {
    this.dispatchEvent(event);
  } catch (e) {}
};

FileReader.prototype._read = function (blob, readType, encoding) {
  if (this.readyState === 1) {
    throw new DOMException("Failed to execute read on 'FileReader': The object is already busy reading Blobs.", "InvalidStateError");
  }
  const readGeneration = ++this._gen;
  const later = (callback) => {
    setTimeout(() => {
      setTimeout(() => {
        if (this._gen !== readGeneration) return;
        callback();
      }, 0);
    }, 0);
  };
  const fireLoadendLater = () => later(() => this._fire("loadend"));

  if (blob == null || typeof blob.arrayBuffer !== "function") {
    let error;
    const DOMEx = (typeof window !== "undefined" && window.DOMException) ||
                  (typeof globalThis !== "undefined" && globalThis.DOMException);
    if (typeof DOMEx === "function") {
      error = new DOMEx("Argument is not a Blob", "TypeError");
    } else {
      error = new TypeError("FileReader: argument is not a Blob");
    }
    this.error = error;
    this.readyState = 2; // DONE
    _safeQueueMicrotask(() => {
      if (this._gen !== readGeneration) return;
      this._fire("error");
      fireLoadendLater();
    });
    return;
  }

  this.readyState = 1; // LOADING
  this.result = null;
  this.error = null;

  _safeQueueMicrotask(() => {
    if (this._gen !== readGeneration) return;
    this._fire("loadstart");
  });

  Promise.resolve()
    .then(() => blob.arrayBuffer())
    .then((buffer) => {
      if (this._gen !== readGeneration) return;
      const bytes = new Uint8Array(buffer);
      let result;
      if (readType === "arrayBuffer") {
        result = buffer;
      } else if (readType === "text") {
        let resolvedEnc = null;
        if (encoding !== undefined && encoding !== null && String(encoding) !== "") {
          try { new TextDecoder(String(encoding)); resolvedEnc = String(encoding); } catch (_e) {}
        }
        if (!resolvedEnc && blob && blob.type) {
          const m = /;\s*charset\s*=\s*(?:"([^"]*)"|([^;\s]*))/i.exec(String(blob.type));
          const cs = m ? (m[1] !== undefined ? m[1] : m[2]) : null;
          if (cs) {
            try { new TextDecoder(cs); resolvedEnc = cs; } catch (_e) {}
          }
        }
        if (!resolvedEnc) {
          if (bytes.length >= 3 && bytes[0] === 0xef && bytes[1] === 0xbb && bytes[2] === 0xbf) resolvedEnc = "utf-8";
          else if (bytes.length >= 2 && bytes[0] === 0xfe && bytes[1] === 0xff) resolvedEnc = "utf-16be";
          else if (bytes.length >= 2 && bytes[0] === 0xff && bytes[1] === 0xfe) resolvedEnc = "utf-16le";
          else resolvedEnc = "utf-8";
        }
        try {
          const decoder = new TextDecoder(resolvedEnc);
          result = decoder.decode(bytes);
        } catch (e) {
          result = "";
        }
      } else if (readType === "binaryString") {
        let binaryString = "";
        for (let i = 0; i < bytes.length; i++) {
          binaryString += String.fromCharCode(bytes[i]);
        }
        result = binaryString;
      } else {
        let binaryString = "";
        for (let i = 0; i < bytes.length; i++) {
          binaryString += String.fromCharCode(bytes[i]);
        }
        const base64 = (typeof btoa === "function") ? btoa(binaryString) : base64Encode(bytes);
        const mediaType = (blob.type && String(blob.type)) || "application/octet-stream";
        result = "data:" + mediaType + ";base64," + base64;
      }

      if (bytes.length > 0) {
        this._fire("progress", {
          lengthComputable: true,
          loaded: bytes.length,
          total: bytes.length,
        });
      }

      later(() => {
        this.result = result;
        this.readyState = 2; // DONE
        this._fire("load");
        fireLoadendLater();
      });
    })
    .catch((error) => {
      if (this._gen !== readGeneration) return;
      this.error = error;
      this.readyState = 2; // DONE
      this._fire("error");
      fireLoadendLater();
    });
};

FileReader.prototype.readAsText = function (blob, encoding) {
  this._read(blob, "text", encoding);
};
FileReader.prototype.readAsArrayBuffer = function (blob) {
  this._read(blob, "arrayBuffer");
};
FileReader.prototype.readAsDataURL = function (blob) {
  this._read(blob, "dataURL");
};
FileReader.prototype.readAsBinaryString = function (blob) {
  this._read(blob, "binaryString");
};

FileReader.prototype.abort = function () {
  if (this.readyState === 0) {
    this.result = null;
    return;
  }
  if (this.readyState === 2) return;
  this._gen++;
  this.readyState = 2;
  this.result = null;
  this._fire("abort");
  this._fire("loadend");
};

markNative(FileReader, "FileReader");
markNative(FileReader.prototype.readAsText, "readAsText");
markNative(FileReader.prototype.readAsArrayBuffer, "readAsArrayBuffer");
markNative(FileReader.prototype.readAsDataURL, "readAsDataURL");
markNative(FileReader.prototype.readAsBinaryString, "readAsBinaryString");
markNative(FileReader.prototype.abort, "abort");

// -------------------------------------------------------------
// FileList, DataTransferItem, DataTransferItemList, DataTransfer
// -------------------------------------------------------------
function FileList() {
  throw new TypeError("Illegal constructor");
}

FileList.prototype.item = function (index) {
  const files = this._files || [];
  const i = Number(index) >>> 0;
  return i < files.length ? files[i] : null;
};

Object.defineProperty(FileList.prototype, "length", {
  get: function () {
    return this._files ? this._files.length : 0;
  },
  configurable: true,
  enumerable: true,
});

FileList.prototype[Symbol.iterator] = function () {
  const files = this._files ? this._files.slice() : [];
  return files[Symbol.iterator]();
};

Object.defineProperty(FileList.prototype, Symbol.toStringTag, {
  value: "FileList",
  configurable: true,
});

markNative(FileList, "FileList");
markNative(FileList.prototype.item, "item");

function createFileList(initialFiles) {
  const target = Object.create(FileList.prototype);
  target._files = Array.isArray(initialFiles) ? initialFiles.slice() : [];
  return new Proxy(target, {
    get: function (t, prop, receiver) {
      if (typeof prop === "string" && /^\d+$/.test(prop)) {
        const idx = Number(prop);
        return idx < t._files.length ? t._files[idx] : undefined;
      }
      if (prop === "length") return t._files.length;
      const val = Reflect.get(t, prop, t);
      return typeof val === "function" ? val.bind(t) : val;
    },
    has: function (t, prop) {
      if (typeof prop === "string" && /^\d+$/.test(prop)) {
        return Number(prop) < t._files.length;
      }
      return Reflect.has(t, prop);
    },
    ownKeys: function (t) {
      const keys = [];
      for (let i = 0; i < t._files.length; i++) keys.push(String(i));
      return keys;
    },
    getOwnPropertyDescriptor: function (t, prop) {
      if (typeof prop === "string" && /^\d+$/.test(prop)) {
        const idx = Number(prop);
        if (idx < t._files.length) {
          return {
            value: t._files[idx],
            writable: false,
            enumerable: true,
            configurable: true,
          };
        }
      }
      return Reflect.getOwnPropertyDescriptor(t, prop);
    },
  });
}

function normalizeDataTransferFormat(format) {
  const lower = String(format == null ? "" : format).toLowerCase();
  if (lower === "text") return "text/plain";
  if (lower === "url") return "text/uri-list";
  return lower;
}

const _dtiState = new WeakMap();
const _dtilState = new WeakMap();
const _dtState = new WeakMap();
const _dtInternalToken = {};

function DataTransferItem() {
  if (arguments[3] !== _dtInternalToken) {
    throw new TypeError("Illegal constructor");
  }
  _dtiState.set(this, { kind: arguments[0], type: arguments[1], payload: arguments[2] });
}

Object.defineProperty(DataTransferItem.prototype, "kind", {
  get: function () { const st = _dtiState.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.kind; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(DataTransferItem.prototype, "type", {
  get: function () { const st = _dtiState.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.type; },
  configurable: true,
  enumerable: true,
});

DataTransferItem.prototype.getAsFile = function () {
  const st = _dtiState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  return st.kind === "file" ? st.payload : null;
};

DataTransferItem.prototype.getAsString = function (callback) {
  const st = _dtiState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  if (st.kind !== "string" || typeof callback !== "function") return;
  const data = String(st.payload || "");
  setTimeout(function () {
    callback(data);
  }, 0);
};

Object.defineProperty(DataTransferItem.prototype, Symbol.toStringTag, {
  value: "DataTransferItem",
  configurable: true,
});
markNative(DataTransferItem, "DataTransferItem");

function DataTransferItemList() {
  if (arguments[1] !== _dtInternalToken) {
    throw new TypeError("Illegal constructor");
  }
  _dtilState.set(this, arguments[0]);
}

Object.defineProperty(DataTransferItemList.prototype, "length", {
  get: function () { const dt = _dtilState.get(this); if (!dt) throw new TypeError("Illegal invocation"); return _dtState.get(dt).items.length; },
  configurable: true,
  enumerable: true,
});

DataTransferItemList.prototype.add = function (data) {
  const dt = _dtilState.get(this);
  if (!dt) throw new TypeError("Illegal invocation");
  const dtSt = _dtState.get(dt);
  if (arguments.length === 0) {
    throw new TypeError("Failed to execute 'add' on 'DataTransferItemList': 1 argument required, but only 0 present.");
  }
  if (arguments.length === 1) {
    if (!(data instanceof File)) {
      throw new TypeError("Failed to execute 'add' on 'DataTransferItemList': parameter 1 is not of type 'File'.");
    }
    const item = new DataTransferItem("file", data.type || "", data, _dtInternalToken);
    dtSt.items.push(item);
    return item;
  }
  const type = arguments[1];
  const norm = normalizeDataTransferFormat(type);
  const str = String(data);
  for (let i = 0; i < dtSt.items.length; i++) {
    if (dtSt.items[i].kind === "string" && dtSt.items[i].type === norm) {
      const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
      throw new DOMEx("An item already exists for type '" + norm + "'.", "NotSupportedError");
    }
  }
  const item = new DataTransferItem("string", norm, str, _dtInternalToken);
  dtSt.items.push(item);
  dtSt.dataMap.set(norm, str);
  return item;
};

DataTransferItemList.prototype.remove = function (index) {
  const dt = _dtilState.get(this);
  if (!dt) throw new TypeError("Illegal invocation");
  const dtSt = _dtState.get(dt);
  const i = Number(index) >>> 0;
  if (i >= dtSt.items.length) return;
  const removed = dtSt.items.splice(i, 1)[0];
  if (removed && removed.kind === "string") {
    dtSt.dataMap.delete(removed.type);
  }
};

DataTransferItemList.prototype.clear = function () {
  const dt = _dtilState.get(this);
  if (!dt) throw new TypeError("Illegal invocation");
  const dtSt = _dtState.get(dt);
  dtSt.items.length = 0;
  dtSt.dataMap.clear();
};

DataTransferItemList.prototype[Symbol.iterator] = function () {
  const dt = _dtilState.get(this);
  if (!dt) throw new TypeError("Illegal invocation");
  return _dtState.get(dt).items.slice()[Symbol.iterator]();
};

Object.defineProperty(DataTransferItemList.prototype, Symbol.toStringTag, {
  value: "DataTransferItemList",
  configurable: true,
});
markNative(DataTransferItemList, "DataTransferItemList");

function createDataTransferItemList(dt) {
  const target = new DataTransferItemList(dt, _dtInternalToken);
  return new Proxy(target, {
    get: function (t, prop) {
      const dtObj = _dtilState.get(t);
      const dtSt = dtObj ? _dtState.get(dtObj) : null;
      if (dtSt && typeof prop === "string" && /^\d+$/.test(prop)) {
        const idx = Number(prop);
        return idx < dtSt.items.length ? dtSt.items[idx] : undefined;
      }
      if (dtSt && prop === "length") return dtSt.items.length;
      const val = Reflect.get(t, prop, t);
      return typeof val === "function" ? val.bind(t) : val;
    },
  });
}

function DataTransfer() {
  if (!(this instanceof DataTransfer)) {
    throw new TypeError("Failed to construct 'DataTransfer': Please use the 'new' operator.");
  }
  _dtState.set(this, {
    items: [],
    dataMap: new Map(),
    itemList: createDataTransferItemList(this),
    dropEffect: "none",
    effectAllowed: "uninitialized",
  });
}

const _validDropEffects = new Set(["none", "copy", "link", "move"]);
const _validEffectAllowed = new Set(["none", "copy", "copyLink", "copyMove", "link", "linkMove", "move", "all", "uninitialized"]);

Object.defineProperty(DataTransfer.prototype, "dropEffect", {
  get: function () { const st = _dtState.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.dropEffect; },
  set: function (v) { const st = _dtState.get(this); if (!st) throw new TypeError("Illegal invocation"); const s = String(v); if (_validDropEffects.has(s)) st.dropEffect = s; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(DataTransfer.prototype, "effectAllowed", {
  get: function () { const st = _dtState.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.effectAllowed; },
  set: function (v) { const st = _dtState.get(this); if (!st) throw new TypeError("Illegal invocation"); const s = String(v); if (_validEffectAllowed.has(s)) st.effectAllowed = s; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(DataTransfer.prototype, "items", {
  get: function () { const st = _dtState.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.itemList; },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(DataTransfer.prototype, "files", {
  get: function () {
    const st = _dtState.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    if (!st.fileList) st.fileList = createFileList([]);
    const targetFiles = st.fileList._files;
    targetFiles.length = 0;
    for (let i = 0; i < st.items.length; i++) {
      if (st.items[i].kind === "file") {
        targetFiles.push(st.items[i].getAsFile());
      }
    }
    return st.fileList;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(DataTransfer.prototype, "types", {
  get: function () {
    const st = _dtState.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    const out = [];
    let hasFiles = false;
    for (let i = 0; i < st.items.length; i++) {
      const it = st.items[i];
      if (it.kind === "file") {
        hasFiles = true;
      } else if (out.indexOf(it.type) === -1) {
        out.push(it.type);
      }
    }
    st.dataMap.forEach(function (_v, k) {
      if (out.indexOf(k) === -1) out.push(k);
    });
    if (hasFiles && out.indexOf("Files") === -1) {
      out.push("Files");
    }
    return out;
  },
  configurable: true,
  enumerable: true,
});

DataTransfer.prototype.setData = function (format, data) {
  const st = _dtState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  const norm = normalizeDataTransferFormat(format);
  const str = String(data == null ? "" : data);
  st.dataMap.set(norm, str);
  for (let i = 0; i < st.items.length; i++) {
    if (st.items[i].kind === "string" && st.items[i].type === norm) {
      const itemSt = _dtiState.get(st.items[i]);
      if (itemSt) itemSt.payload = str;
      return;
    }
  }
  st.items.push(new DataTransferItem("string", norm, str, _dtInternalToken));
};

DataTransfer.prototype.getData = function (format) {
  const st = _dtState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  const norm = normalizeDataTransferFormat(format);
  return st.dataMap.has(norm) ? st.dataMap.get(norm) : "";
};

DataTransfer.prototype.clearData = function (format) {
  const st = _dtState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  if (format === undefined) {
    st.dataMap.clear();
    st.items = st.items.filter(function (it) { return it.kind !== "string"; });
    return;
  }
  const norm = normalizeDataTransferFormat(format);
  st.dataMap.delete(norm);
  st.items = st.items.filter(function (it) { return !(it.kind === "string" && it.type === norm); });
};

DataTransfer.prototype.setDragImage = function () {};

Object.defineProperty(DataTransfer.prototype, Symbol.toStringTag, {
  value: "DataTransfer",
  configurable: true,
});

markNative(DataTransfer, "DataTransfer");
markNative(DataTransfer.prototype.setData, "setData");
markNative(DataTransfer.prototype.getData, "getData");
markNative(DataTransfer.prototype.clearData, "clearData");

// Expose globals
global.Blob = Blob;
global.File = File;
global.FileList = FileList;
global.DataTransfer = DataTransfer;
global.DataTransferItem = DataTransferItem;
global.DataTransferItemList = DataTransferItemList;
global.FileReader = FileReader;
global.TextDecoder = TextDecoder;
global.TextEncoder = TextEncoder;

global.Headers = Headers;
if (!global.Request) global.Request = Request; else patchExistingBodyBlob(global.Request);
if (!global.Response) global.Response = Response; else patchExistingBodyBlob(global.Response);

if (typeof window !== "undefined") {
  window.Blob = Blob;
  window.File = File;
  window.FileList = FileList;
  window.DataTransfer = DataTransfer;
  window.DataTransferItem = DataTransferItem;
  window.DataTransferItemList = DataTransferItemList;
  window.FileReader = FileReader;
  window.TextDecoder = TextDecoder;
  window.TextEncoder = TextEncoder;
  window.Headers = Headers;
  window.Request = Request;
  window.Response = Response;
}
if (typeof globalThis !== "undefined") {
  globalThis.Blob = Blob;
  globalThis.File = File;
  globalThis.FileList = FileList;
  globalThis.DataTransfer = DataTransfer;
  globalThis.DataTransferItem = DataTransferItem;
  globalThis.DataTransferItemList = DataTransferItemList;
  globalThis.FileReader = FileReader;
  globalThis.TextDecoder = TextDecoder;
  globalThis.TextEncoder = TextEncoder;
  globalThis.Headers = Headers;
  globalThis.Request = Request;
  globalThis.Response = Response;
}

