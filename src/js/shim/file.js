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
  return typeof globalThis.__capsurf_utf8_encode === "function" ? globalThis.__capsurf_utf8_encode(String(str)) : new Uint8Array(0);
}

function utf8ToString(bytes) {
  return typeof globalThis.__capsurf_utf8_decode === "function" ? globalThis.__capsurf_utf8_decode(bytes) : "";
}


function base64Encode(bytes) {
  return typeof globalThis.__capsurf_base64_encode === "function" ? globalThis.__capsurf_base64_encode(bytes) : "";
}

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

// Expose remaining FileList/DataTransfer globals
global.FileList = FileList;
global.DataTransfer = DataTransfer;
global.DataTransferItem = DataTransferItem;
global.DataTransferItemList = DataTransferItemList;

if (typeof window !== "undefined") {
  window.FileList = FileList;
  window.DataTransfer = DataTransfer;
  window.DataTransferItem = DataTransferItem;
  window.DataTransferItemList = DataTransferItemList;
}
if (typeof globalThis !== "undefined") {
  globalThis.FileList = FileList;
  globalThis.DataTransfer = DataTransfer;
  globalThis.DataTransferItem = DataTransferItem;
  globalThis.DataTransferItemList = DataTransferItemList;
}

