// src/js/shim/window.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/window.ts

function installWindow(global) {
  const _Array = Array;
  const _isArray = Array.isArray;
  const _arrayFrom = Array.from;
  const _arraySlice = Array.prototype.slice;
  const _ne = global.__capsurf_nativeEvents || {};
  const _NativeEventCtor = _ne.Event || (typeof Event !== "undefined" ? Event : global.Event);
  const _NativeMouseEvent = _ne.MouseEvent || (typeof MouseEvent !== "undefined" ? MouseEvent : global.MouseEvent);
  const _NativePointerEvent = _ne.PointerEvent || (typeof PointerEvent !== "undefined" ? PointerEvent : global.PointerEvent);
  const _NativeWheelEvent = _ne.WheelEvent || (typeof WheelEvent !== "undefined" ? WheelEvent : global.WheelEvent);
  const _NativeInputEvent = _ne.InputEvent || (typeof InputEvent !== "undefined" ? InputEvent : global.InputEvent);
  const _NativeKeyboardEvent = _ne.KeyboardEvent || (typeof KeyboardEvent !== "undefined" ? KeyboardEvent : global.KeyboardEvent);
  const _NativeMessageEvent = _ne.MessageEvent || (typeof MessageEvent !== "undefined" ? MessageEvent : global.MessageEvent);

  let lastQueriedNode = null;
  global.__capsurf_setLastQueriedNode = function (node) {
    lastQueriedNode = node;
  };
  global.__capsurf_getLastQueriedNode = function () {
    return lastQueriedNode;
  };

  function NativeEvent(type, init) {
    _NativeEventCtor.call(this, type, init);
    this._isHarnessEvent = true;
    const target = lastQueriedNode;
    let fallbackDispatched = false;
    Object.defineProperty(this, "_scheduleTrustedFallback", {
      value: function () {
        if (!fallbackDispatched && target) {
          fallbackDispatched = true;
          if (typeof queueMicrotask === "function") {
            queueMicrotask(function () {
              const tev = new _NativeMouseEvent(type, Object.assign({}, init, { bubbles: true, cancelable: true }));
              if (typeof dispatchTrustedEvent === "function") {
                dispatchTrustedEvent(target, tev);
              } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
                global.__capsurf_dispatchTrustedEvent(target, tev);
              }
            });
          }
        }
      },
      writable: true,
      configurable: true,
    });
  }
  NativeEvent.prototype = Object.create(Event.prototype);
  NativeEvent.prototype.constructor = NativeEvent;
  global.__NativeEvent = NativeEvent;
  if (typeof globalThis !== "undefined") {
    globalThis.__NativeEvent = NativeEvent;
  }

  // 0. DOMException & WHATWG URL Implementation
  // DOMException -> native CP (src/js/impl/core_events_impl.cp)

  function Window() {
    throw new TypeError("Illegal constructor");
  }
  markNative(Window, "Window");
  const _activeWinCtor = typeof global.Window === "function" ? global.Window : Window;
  try {
    const _wDesc = Object.getOwnPropertyDescriptor(global, "Window");
    if (!_wDesc || (_wDesc.enumerable && _wDesc.configurable)) {
      Object.defineProperty(global, "Window", { value: _activeWinCtor, writable: true, enumerable: false, configurable: true });
    }
  } catch (e) {}
  const ActiveWindow = global.Window;
  if (!ActiveWindow.prototype || ActiveWindow.prototype === Object.prototype) {
    ActiveWindow.prototype = Object.create(EventTarget.prototype);
  } else if (typeof EventTarget === "function" && EventTarget.prototype && Object.getPrototypeOf(ActiveWindow.prototype) === Object.prototype) {
    try { Object.setPrototypeOf(ActiveWindow.prototype, EventTarget.prototype); } catch (e) {}
  }
  Object.defineProperty(ActiveWindow.prototype, "constructor", {
    value: ActiveWindow,
    writable: true,
    enumerable: false,
    configurable: true,
  });
  try {
    Object.defineProperty(ActiveWindow.prototype, Symbol.toStringTag, {
      value: "Window",
      configurable: true,
    });
  } catch (e) {}
  const _windowEventDesc = {
    get: function () { return typeof _currentEvent !== "undefined" ? _currentEvent : undefined; },
    set: function (v) { _currentEvent = v; },
    configurable: true,
    enumerable: false,
  };
  try { Object.defineProperty(ActiveWindow.prototype, "event", _windowEventDesc); } catch (e) {}
  for (const _wt of [global, typeof window !== "undefined" ? window : null, typeof globalThis !== "undefined" ? globalThis : null]) {
    if (!_wt || typeof _wt !== "object") continue;
    try { Object.defineProperty(_wt, "event", _windowEventDesc); } catch (e) {}
    try {
      Object.setPrototypeOf(_wt, ActiveWindow.prototype);
      if (Object.prototype.hasOwnProperty.call(_wt, "constructor")) {
        delete _wt.constructor;
      }
      if (Object.prototype.hasOwnProperty.call(_wt, Symbol.toStringTag)) {
        delete _wt[Symbol.toStringTag];
      }
    } catch (e) {}
  }
  if (typeof window !== "undefined") {
    try {
      const _wd = Object.getOwnPropertyDescriptor(window, "Window");
      if (!_wd || (_wd.enumerable && _wd.configurable)) {
        Object.defineProperty(window, "Window", { value: ActiveWindow || Window, writable: true, enumerable: false, configurable: true });
      }
    } catch (e) {}
  }
  if (typeof globalThis !== "undefined") {
    try {
      const _gd = Object.getOwnPropertyDescriptor(globalThis, "Window");
      if (!_gd || (_gd.enumerable && _gd.configurable)) {
        Object.defineProperty(globalThis, "Window", { value: ActiveWindow || Window, writable: true, enumerable: false, configurable: true });
      }
    } catch (e) {}
  }
  function checkGlobalThis(thisVal) {
    if (thisVal === undefined || thisVal === null) return global;
    if (thisVal !== global && (typeof globalThis === "undefined" || thisVal !== globalThis) && (typeof window === "undefined" || thisVal !== window)) {
      throw new TypeError("Illegal invocation");
    }
    return thisVal;
  }

  if (!global.self) global.self = global;
  if (typeof window !== "undefined" && !window.self) window.self = window;
  if (typeof globalThis !== "undefined" && !globalThis.self) globalThis.self = globalThis;
  if (!global.parent) global.parent = global;
  if (!global.top) global.top = global;
  if (!global.frames) global.frames = global;
  if (typeof global.opener === "undefined") global.opener = null;
  if (typeof global.frameElement === "undefined") global.frameElement = null;
  if (typeof global.isSecureContext === "undefined") {
    const isSecDesc = {
      get: function () {
        try {
          const loc = global.location;
          if (!loc) return true;
          const proto = String(loc.protocol || "").toLowerCase();
          if (proto === "https:" || proto === "file:") return true;
          const host = String(loc.hostname || "").toLowerCase();
          return host === "127.0.0.1" || host === "localhost" || host === "[::1]" || host.endsWith(".localhost");
        } catch (e) {
          return true;
        }
      },
      configurable: true,
      enumerable: true,
    };
    Object.defineProperty(global, "isSecureContext", isSecDesc);
    if (typeof window !== "undefined" && window !== global) {
      try { Object.defineProperty(window, "isSecureContext", isSecDesc); } catch (e) {}
    }
    if (typeof globalThis !== "undefined" && globalThis !== global) {
      try { Object.defineProperty(globalThis, "isSecureContext", isSecDesc); } catch (e) {}
    }
  }
  if (typeof window !== "undefined") {
    if (!window.parent) window.parent = window;
    if (!window.top) window.top = window;
    if (!window.frames) window.frames = window;
    if (typeof window.opener === "undefined") window.opener = null;
    if (typeof window.frameElement === "undefined") window.frameElement = null;
  }

  // URL & URLSearchParams -> native CP (src/js/impl/url_impl.cp)

  // DOMPointReadOnly, DOMPoint, DOMRectReadOnly, DOMRect, DOMRectList -> native CP (src/js/impl/geometry_impl.cp)

  // CSS Custom Highlight API -> native CP (src/js/impl/highlight_scheduler_impl.cp)

  const blobUrlRegistry = new Map();
  let blobUrlCounter = 1;
  global.__capsurf_blob_registry = blobUrlRegistry;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_blob_registry = blobUrlRegistry;

  URL.createObjectURL = markNative(function (obj) {
    if (!obj || typeof obj !== "object") {
      throw new TypeError("Failed to execute 'createObjectURL' on 'URL': Overload resolution failed.");
    }
    let orig = "null";
    const stack = global.__capsurf_active_window_stack;
    if (Array.isArray(stack) && stack.length > 0) {
      const topWin = stack[stack.length - 1];
      if (topWin && (topWin._opaqueSandbox || (topWin.frameElement && topWin.frameElement._opaqueSandbox))) {
        orig = "null";
      } else if (topWin && topWin.location && topWin.location.origin && topWin.location.origin !== "null" && topWin.location.origin !== "about:") {
        orig = String(topWin.location.origin);
      }
    } else {
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") {
        orig = String(loc.origin);
      }
    }
    const id = "00000000-0000-4000-8000-" + String(blobUrlCounter++).padStart(12, "0");
    const url = "blob:" + orig + "/" + id;
    blobUrlRegistry.set(url, obj);
    return url;
  }, "createObjectURL");

  URL.revokeObjectURL = markNative(function (url) {
    blobUrlRegistry.delete(String(url));
  }, "revokeObjectURL");

  markNative(URL, "URL");
  global.URL = URL;
  if (typeof window !== "undefined") window.URL = URL;
  if (typeof globalThis !== "undefined") globalThis.URL = URL;

  const HistoryURL = URL;
  const historyOriginGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "origin").get;
  const historyHrefGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "href").get;
  const historyProtoGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "protocol").get;

  // 1. Storage -> native CP (src/js/impl/storage_impl.cp)
  if (typeof global.__capsurf_register_indexeddb_classes === "function") global.__capsurf_register_indexeddb_classes();

  // WebIDL interface objects with proper name & Symbol.toStringTag shape
  if (typeof global.__capsurf_register_web_apis_misc_classes === "function") global.__capsurf_register_web_apis_misc_classes();
  const lockManagerObj = global.__capsurf_lock_manager || null;

  // CookieStore & cookieStore sunk to src/js/impl/web_apis_misc_impl.cp

  // 2. Navigator: modern lightweight shield & Client Hints
  const navigatorObj = Object.assign(Object.create(typeof global.Navigator === "function" ? global.Navigator.prototype : Object.prototype), {
    locks: lockManagerObj,
    userAgent: "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0",
    appVersion: "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0",
    platform: "Linux x86_64",
    appName: "Netscape",
    appCodeName: "Mozilla",
    product: "Gecko",
    productSub: "20030107",
    vendor: "Google Inc.",
    vendorSub: "",
    language: "en-US",
    languages: ["en-US", "en"],
    onLine: true,
    cookieEnabled: true,
    hardwareConcurrency: 8,
    deviceMemory: 8,
    maxTouchPoints: 0,
    webdriver: true,
    pdfViewerEnabled: true,
    geolocation: global.__capsurf_geolocation_instance || null,
    sendBeacon: markNative(function (url, data) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'sendBeacon' on 'Navigator': 1 argument required, but only 0 present.");
      }
      const base = (global.document && global.document.URL) || (global.location && global.location.href) || currentHref || "about:blank";
      const fullUrl = new URL(String(url), base).href;
      const bodyBytes = bodyToPostBytes(data);
      let byteLen = 0;
      if (typeof bodyBytes === "string") {
        byteLen = encodePostUtf8(bodyBytes).byteLength;
      } else if (bodyBytes && typeof bodyBytes.byteLength === "number") {
        byteLen = bodyBytes.byteLength;
      } else if (bodyBytes && typeof bodyBytes.length === "number") {
        byteLen = bodyBytes.length;
      }
      const curInFlight = global.__capsurf_inFlightBeaconBytes || 0;
      if (curInFlight + byteLen > 65536) {
        return false;
      }
      global.__capsurf_inFlightBeaconBytes = curInFlight + byteLen;
      if (typeof queueMicrotask === "function") {
        queueMicrotask(function () {
          global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
        });
      } else if (typeof setTimeout === "function") {
        setTimeout(function () {
          global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
        }, 0);
      } else {
        global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
      }
      if (typeof __capsurf_native_record_fetch === "function") {
        __capsurf_native_record_fetch(fullUrl, "text/plain", "POST", bodyBytes);
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_record_fetch === "function") {
        globalThis.__capsurf_native_record_fetch(fullUrl, "text/plain", "POST", bodyBytes);
      }
      return true;
    }, "sendBeacon"),
  });

  function encodePostUtf8(str) {
    if (typeof TextEncoder === "function") {
      return new TextEncoder().encode(str);
    }
    if (typeof stringToUtf8 === "function") {
      return stringToUtf8(str);
    }
    const len = str.length;
    const out = new Uint8Array(len);
    for (let i = 0; i < len; i++) {
      out[i] = str.charCodeAt(i) & 0xff;
    }
    return out;
  }

  function bodyToPostBytes(data) {
    if (data === undefined || data === null) return null;
    if (typeof data === "string") return data;
    if (typeof FormData === "function" && data instanceof FormData) {
      const bnd = (data._boundary && String(data._boundary)) || "----CapSurfFormBoundary7d9f";
      const chunks = [];
      let totalLength = 0;
      const pushChunk = function (u8) {
        if (u8 && u8.byteLength > 0) {
          chunks.push(u8);
          totalLength += u8.byteLength;
        }
      };
      const escFd = function (s) { return String(s).replace(/\r/g, "%0D").replace(/\n/g, "%0A").replace(/"/g, "%22"); };
      data.forEach(function (val, key) {
        const kEsc = escFd(key);
        if ((typeof File === "function" && val instanceof File) || (typeof Blob === "function" && val instanceof Blob)) {
          const fname = (val.name !== undefined && val.name !== null) ? escFd(val.name) : "blob";
          const ctype = val.type || "application/octet-stream";
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"; filename=\"" + fname + "\"\r\nContent-Type: " + ctype + "\r\n\r\n"));
          const inner = bodyToPostBytes(val);
          if (inner instanceof Uint8Array) {
            pushChunk(inner);
          } else if (typeof inner === "string" && inner.length > 0) {
            pushChunk(encodePostUtf8(inner));
          }
          pushChunk(encodePostUtf8("\r\n"));
        } else {
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"\r\n\r\n" + String(val) + "\r\n"));
        }
      });
      pushChunk(encodePostUtf8("--" + bnd + "--\r\n"));
      const out = new Uint8Array(totalLength);
      let offset = 0;
      for (let i = 0; i < chunks.length; i++) {
        out.set(chunks[i], offset);
        offset += chunks[i].byteLength;
      }
      return out;
    }
    if (data instanceof Uint8Array) return data;
    if (data._bytes && data._bytes.BYTES_PER_ELEMENT) {
      return data._bytes instanceof Uint8Array
        ? data._bytes
        : new Uint8Array(data._bytes.buffer, data._bytes.byteOffset, data._bytes.byteLength);
    }
    if (ArrayBuffer.isView(data)) {
      return new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    }
    if (data instanceof ArrayBuffer) {
      return new Uint8Array(data);
    }
    if (typeof Blob === "function" && data instanceof Blob) {
      if (data._text !== undefined) {
        return encodePostUtf8(String(data._text));
      }
      return new Uint8Array(0);
    }
    return String(data);
  }

  function bodyToPostString(data) {
    if (data === undefined || data === null) return null;
    if (typeof data === "string") return data;
    if (typeof FormData === "function" && data instanceof FormData) {
      const bnd = "----CapSurfFormBoundary7d9f";
      const chunks = [];
      const escFd = function (s) { return String(s).replace(/\r/g, "%0D").replace(/\n/g, "%0A").replace(/"/g, "%22"); };
      data.forEach(function (val, key) {
        const kEsc = escFd(key);
        if (typeof File === "function" && val instanceof File) {
          const inner = bodyToPostString(val) || "";
          const fname = (val.name !== undefined && val.name !== null) ? escFd(val.name) : "blob";
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"; filename=\"" + fname + "\"\r\nContent-Type: " + (val.type || "application/octet-stream") + "\r\n\r\n" + inner + "\r\n");
        } else {
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"\r\n\r\n" + String(val) + "\r\n");
        }
      });
      chunks.push("--" + bnd + "--\r\n");
      return chunks.join("");
    }
    if (data._bytes && data._bytes.BYTES_PER_ELEMENT) {
      return typeof TextDecoder === "function" ? new TextDecoder().decode(data._bytes) : String.fromCharCode.apply(null, data._bytes);
    }
    if (ArrayBuffer.isView(data) || data instanceof ArrayBuffer) {
      const u8 = data instanceof ArrayBuffer ? new Uint8Array(data) : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
      return typeof TextDecoder === "function" ? new TextDecoder().decode(u8) : String.fromCharCode.apply(null, u8);
    }
    return String(data);
  }

  function setUserAgent(ua) {
    const rawUa = ua ? String(ua) : "";
    if (!rawUa) {
      const defUa = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0";
      const defVer = "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0";
      navigatorObj.userAgent = defUa;
      navigatorObj.appVersion = defVer;
      delete navigatorObj.userAgentData;
      if (global.navigator) {
        global.navigator.userAgent = defUa;
        global.navigator.appVersion = defVer;
        delete global.navigator.userAgentData;
      }
      if (typeof window !== "undefined" && window.navigator) {
        window.navigator.userAgent = defUa;
        window.navigator.appVersion = defVer;
        delete window.navigator.userAgentData;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        globalThis.navigator.userAgent = defUa;
        globalThis.navigator.appVersion = defVer;
        delete globalThis.navigator.userAgentData;
      }
      return;
    }

    navigatorObj.userAgent = rawUa;
    navigatorObj.appVersion = rawUa.startsWith("Mozilla/") ? rawUa.slice(8) : rawUa;
    if (global.navigator) {
      global.navigator.userAgent = navigatorObj.userAgent;
      global.navigator.appVersion = navigatorObj.appVersion;
    }
    if (typeof window !== "undefined" && window.navigator) {
      window.navigator.userAgent = navigatorObj.userAgent;
      window.navigator.appVersion = navigatorObj.appVersion;
    }
    if (typeof globalThis !== "undefined" && globalThis.navigator) {
      globalThis.navigator.userAgent = navigatorObj.userAgent;
      globalThis.navigator.appVersion = navigatorObj.appVersion;
    }

    const chromeMatch = rawUa.match(/\bChrome\/(\d+)(?:\.([0-9.]+))?/);
    if (chromeMatch) {
      const majorVersion = chromeMatch[1];
      const fullVersion = chromeMatch[1] + (chromeMatch[2] ? ("." + chromeMatch[2]) : "");

      let plat = "Linux";
      if (/Windows/i.test(rawUa)) plat = "Windows";
      else if (/Mac OS X|Macintosh/i.test(rawUa)) plat = "macOS";
      else if (/Android/i.test(rawUa)) plat = "Android";
      else if (/CrOS/i.test(rawUa)) plat = "Chrome OS";

      let arch = "x86";
      if (/aarch64|arm/i.test(rawUa)) {
        arch = "arm";
      }

      const isMobile = /Mobile|Android/i.test(rawUa);

      const brands = [
        { brand: "Not A(Brand", version: "8" },
        { brand: "Chromium", version: majorVersion },
        { brand: "Google Chrome", version: majorVersion },
      ];

      const uad = {
        brands: brands,
        mobile: isMobile,
        platform: plat,
        toJSON: markNative(function () {
          return {
            brands: this.brands,
            mobile: this.mobile,
            platform: this.platform,
          };
        }, "toJSON"),
        getHighEntropyValues: markNative(function (hints) {
          const res = {
            brands: brands,
            mobile: isMobile,
            platform: plat,
            architecture: arch,
            bitness: "64",
            model: "",
            platformVersion: "6.5.0",
            uaFullVersion: fullVersion,
            fullVersionList: [
              { brand: "Not A(Brand", version: "8.0.0.0" },
              { brand: "Chromium", version: fullVersion },
              { brand: "Google Chrome", version: fullVersion },
            ],
          };
          return Promise.resolve(res);
        }, "getHighEntropyValues"),
      };

      navigatorObj.userAgentData = uad;
      if (global.navigator) {
        global.navigator.userAgentData = uad;
      }
      if (typeof window !== "undefined" && window.navigator) {
        window.navigator.userAgentData = uad;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        globalThis.navigator.userAgentData = uad;
      }
    } else {
      delete navigatorObj.userAgentData;
      if (global.navigator) {
        delete global.navigator.userAgentData;
      }
      if (typeof window !== "undefined" && window.navigator) {
        delete window.navigator.userAgentData;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        delete globalThis.navigator.userAgentData;
      }
    }
  }

  global.__capsurf_set_user_agent = setUserAgent;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_set_user_agent = setUserAgent;
  }
  try {
    Object.defineProperty(global, "navigator", {
      get: function () { checkGlobalThis(this); return navigatorObj; },
      configurable: false,
      enumerable: true,
    });
  } catch (e) {
    try {
      if (global.navigator && typeof global.navigator === "object") {
        Object.assign(global.navigator, navigatorObj);
      } else {
        global.navigator = navigatorObj;
      }
    } catch (e2) {}
  }
  try {
    Object.defineProperty(global, "clientInformation", {
      get: function () { checkGlobalThis(this); return navigatorObj; },
      set: function (v) {
        Object.defineProperty(this, "clientInformation", { value: v, writable: true, enumerable: true, configurable: true });
      },
      configurable: true,
      enumerable: true,
    });
  } catch (_eci) {}

  Object.defineProperty(navigatorObj, "clipboard", { get: function () { return global.__capsurf_clipboard_instance || null; }, configurable: true, enumerable: true });

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_history_location_classes === "function") globalThis.__capsurf_register_history_location_classes();
  // 4. Screen & ScreenOrientation -> native CP (src/js/impl/navigator_impl.cp)
  // 5. Performance & Timers
  const nativeDateNow = (typeof Date !== "undefined" && typeof Date.now === "function")
    ? Date.now.bind(Date)
    : function () { return +new Date(); };

  if (typeof global.__capsurf_register_timers_raf === "function") global.__capsurf_register_timers_raf();
  const enqueueMessageTask = (fn) => global.__capsurf_enqueue_message_task(fn);

  if (typeof Promise === "function" && Promise.prototype && typeof Promise.prototype.then === "function") {
    const origPromiseThen = Promise.prototype.then;
    const wrapIsoMicroCb = function (cb) {
      if (typeof cb !== "function") return cb;
      return function (v) {
        const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
        let restoredNode = false;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = true;
          if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
            globalThis.Node = globalThis.__capsurf_orig_Node;
            restoredNode = true;
          }
        }
        try {
          return cb.call(this, v);
        } finally {
          if (restoredNode && typeof globalThis !== "undefined") {
            delete globalThis.Node;
          }
          if (typeof globalThis !== "undefined") {
            globalThis.__capsurf_in_isolated = prevIso;
          }
        }
      };
    };
    Promise.prototype.then = markNative(function (onFulfilled, onRejected) {
      const isIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      if (!isIso) {
        return origPromiseThen.call(this, onFulfilled, onRejected);
      }
      return origPromiseThen.call(this, wrapIsoMicroCb(onFulfilled), wrapIsoMicroCb(onRejected));
    }, "then");
  }

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_abort_classes === "function") globalThis.__capsurf_register_abort_classes();

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_highlight_scheduler_classes === "function") globalThis.__capsurf_register_highlight_scheduler_classes();

  // 5.2 Structured Clone & MessagePort & MessageChannel
  const _detachedBuffers = typeof WeakSet !== "undefined" ? new WeakSet() : null;

  function _detachArrayBuffer(ab) {
    if (typeof ab.transfer === "function") {
      return ab.transfer();
    }
    const copy = new ArrayBuffer(ab.byteLength);
    new Uint8Array(copy).set(new Uint8Array(ab));
    if (_detachedBuffers) _detachedBuffers.add(ab);
    try {
      Object.defineProperty(ab, "byteLength", {
        get: function () { return 0; },
        configurable: true,
      });
    } catch (e) {}
    return copy;
  }

  function _isDetachedBuffer(ab) {
    if (_detachedBuffers && _detachedBuffers.has(ab)) return true;
    if (typeof ab.detached === "boolean" && ab.detached) return true;
    return false;
  }

  if (typeof enqueueMessageTask === "function") global.__capsurf_enqueue_message_task = enqueueMessageTask;
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_messaging_classes === "function") globalThis.__capsurf_register_messaging_classes();
  // 5.3 Fetch API
  const FORBIDDEN_REQUEST_HEADERS = new Set([
    "accept-charset",
    "accept-encoding",
    "access-control-request-headers",
    "access-control-request-method",
    "connection",
    "content-length",
    "cookie",
    "cookie2",
    "date",
    "dnt",
    "expect",
    "host",
    "keep-alive",
    "origin",
    "referer",
    "set-cookie",
    "te",
    "trailer",
    "transfer-encoding",
    "upgrade",
    "via",
  ]);
  const _origMapForEach = Map.prototype.forEach;
  const _origReflectApply = Reflect.apply;
  const _origHeadersCtor = typeof Headers === "function" ? Headers : null;

  function isForbiddenRequestHeader(nameLower, rawVal) {
    return globalThis.__capsurf_net_is_forbidden_req_header(nameLower, rawVal);
  }

  function applyPageHeader(reqHeaders, rawName, rawVal, seenPageHeaders) {
    const lk = typeof validateHeaderName === "function" ? validateHeaderName(rawName) : String(rawName).toLowerCase();
    const valStr = typeof normalizeHeaderValue === "function" ? normalizeHeaderValue(rawVal) : String(rawVal);
    if (isForbiddenRequestHeader(lk, valStr)) return;
    if (seenPageHeaders) {
      if (seenPageHeaders.has(lk) && Object.prototype.hasOwnProperty.call(reqHeaders, lk)) {
        reqHeaders[lk] = reqHeaders[lk] + ", " + valStr;
      } else {
        reqHeaders[lk] = valStr;
        seenPageHeaders.add(lk);
      }
    } else {
      reqHeaders[lk] = valStr;
    }
  }

  function copyHeadersInto(reqHeaders, hdrs) {
    if (!hdrs) return;
    const seen = new Set();
    if (_origHeadersCtor && hdrs instanceof _origHeadersCtor && hdrs._map instanceof Map) {
      _origReflectApply(_origMapForEach, hdrs._map, [function (v, k) {
        applyPageHeader(reqHeaders, k, v, seen);
      }]);
    } else if (typeof Headers !== "undefined" && hdrs instanceof Headers) {
      try {
        hdrs.forEach(function (v, k) {
          applyPageHeader(reqHeaders, k, v, seen);
        });
      } catch (e) {}
    } else if (Array.isArray(hdrs)) {
      for (let i = 0; i < hdrs.length; i++) {
        const pair = hdrs[i];
        if (pair && pair.length >= 2) {
          applyPageHeader(reqHeaders, pair[0], pair[1], seen);
        }
      }
    } else if (typeof hdrs === "object") {
      const ks = Object.keys(hdrs);
      for (let i = 0; i < ks.length; i++) {
        applyPageHeader(reqHeaders, ks[i], hdrs[ks[i]], seen);
      }
    }
  }

  function isLoopbackHostname(host) {
    if (!host) return false;
    const h = String(host).toLowerCase().replace(/^\[|\]$/g, "");
    if (h === "localhost" || h.endsWith(".localhost")) return true;
    if (h === "::1" || h === "0:0:0:0:0:0:0:1") return true;
    if (h === "127.0.0.1" || /^127\.\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(h)) return true;
    if (h === "0.0.0.0" || h === "::") return true;
    return false;
  }

  function isPublicPageLocation(loc) {
    if (!loc || !loc.href) return false;
    try {
      const u = new URL(String(loc.href));
      if (u.protocol !== "http:" && u.protocol !== "https:") return false;
      return !isLoopbackHostname(u.hostname);
    } catch (e) {
      return false;
    }
  }

  function getFetchAbortError(signal) {
    if (signal && signal.reason !== undefined) return signal.reason;
    return new DOMException("This operation was aborted", "AbortError");
  }

  function computeBodyByteLength(body) {
    if (body === undefined || body === null) return null;
    if (typeof body === "string") {
      if (typeof stringToUtf8 === "function") return stringToUtf8(body).byteLength;
      if (typeof TextEncoder !== "undefined") return new TextEncoder().encode(body).byteLength;
      return body.length;
    }
    if (body instanceof ArrayBuffer) return body.byteLength;
    if (ArrayBuffer.isView(body)) return body.byteLength;
    if (typeof Blob !== "undefined" && body instanceof Blob) return body.size;
    if (typeof FormData === "function" && body instanceof FormData) {
      const fdBytes = bodyToPostBytes(body);
      return fdBytes ? fdBytes.byteLength : 0;
    }
    const s = String(body);
    if (typeof stringToUtf8 === "function") return stringToUtf8(s).byteLength;
    return s.length;
  }

  // Minimal 1x1 red PNG (68 bytes) for slow-red.png / slow-headers-red.png fixtures
  const RED_PNG_BYTES = new Uint8Array([
    137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82,
    0, 0, 0, 1, 0, 0, 0, 1, 8, 2, 0, 0, 0, 144, 119, 83,
    222, 0, 0, 0, 12, 73, 68, 65, 84, 8, 215, 99, 248, 207, 192, 0,
    0, 3, 1, 1, 0, 24, 221, 141, 176, 0, 0, 0, 0, 73, 69, 78,
    68, 174, 66, 96, 130
  ]);
  const ADD_WASM_BYTES = new Uint8Array([
    0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x07, 0x01, 0x60, 0x02, 0x7f, 0x7f, 0x01,
    0x7f, 0x03, 0x02, 0x01, 0x00, 0x07, 0x07, 0x01, 0x03, 0x61, 0x64, 0x64, 0x00, 0x00, 0x0a, 0x09,
    0x01, 0x07, 0x00, 0x20, 0x00, 0x20, 0x01, 0x6a, 0x0b
  ]);

  function makeFetchedResponse(body, opts) {
    const respInit = Object.assign({ _immutableHeaders: true }, opts || {});
    if (typeof Response !== "undefined") {
      return new Response(body, respInit);
    }
    const hdrs = (typeof Headers !== "undefined") ? new Headers(respInit.headers) : null;
    if (hdrs) hdrs._guard = "immutable";
    const st = respInit.status !== undefined ? respInit.status : 200;
    return {
      status: st,
      statusText: respInit.statusText !== undefined ? respInit.statusText : "OK",
      ok: st >= 200 && st < 300,
      type: respInit.type || "default",
      url: respInit.url || "",
      redirected: Boolean(respInit.redirected),
      headers: hdrs,
      text: function () { return Promise.resolve(String(body)); },
      json: function () { return Promise.resolve(JSON.parse(String(body))); },
      arrayBuffer: function () {
        if (body instanceof ArrayBuffer) return Promise.resolve(body.slice(0));
        if (ArrayBuffer.isView(body)) {
          const copy = new Uint8Array(body.byteLength);
          copy.set(new Uint8Array(body.buffer, body.byteOffset, body.byteLength));
          return Promise.resolve(copy.buffer);
        }
        return Promise.resolve(new Uint8Array(0).buffer);
      },
    };
  }

  const corsPreflightCache = new Map();

  function verifyCorsPreflightResponse(preflightRes, expectedOrigin, reqMethodNorm, isSimpleMethod, acrhList, reqCredentials) {
    if (preflightRes === null || preflightRes === undefined) {
      return { ok: false, ttlMs: 0 };
    }
    let meta = null;
    if (typeof preflightRes === "object") {
      meta = preflightRes;
    } else if (typeof preflightRes === "string") {
      const trimmed = preflightRes.trim();
      if (trimmed.length > 0 && trimmed[0] === "{") {
        try {
          const parsed = JSON.parse(trimmed);
          if (parsed && typeof parsed === "object" && (parsed.status !== undefined || parsed.headers !== undefined || parsed.headersJson !== undefined)) {
            meta = parsed;
          }
        } catch (e) {}
      }
    }
    if (!meta) {
      return { ok: true, ttlMs: 5000 };
    }
    if (meta.status !== undefined) {
      const st = Number(meta.status);
      if (!(st >= 200 && st < 300)) {
        return { ok: false, ttlMs: 0 };
      }
    }
    let rawHdrs = meta.headers || null;
    if (!rawHdrs && meta.headersJson) {
      try {
        rawHdrs = typeof meta.headersJson === "string" ? JSON.parse(meta.headersJson) : meta.headersJson;
      } catch (e) {}
    }
    if (!rawHdrs || typeof rawHdrs !== "object") {
      return { ok: true, ttlMs: 5000 };
    }
    const hdrMap = {};
    const hKeys = Object.keys(rawHdrs);
    for (let i = 0; i < hKeys.length; i++) {
      hdrMap[String(hKeys[i]).toLowerCase()] = String(rawHdrs[hKeys[i]]);
    }
    const acao = hdrMap["access-control-allow-origin"] !== undefined ? hdrMap["access-control-allow-origin"].trim() : null;
    const acac = hdrMap["access-control-allow-credentials"] !== undefined ? hdrMap["access-control-allow-credentials"].trim() : null;
    const acaoOk = (reqCredentials === "include")
      ? (acao !== null && acao !== "*" && acao === expectedOrigin && acac === "true")
      : (acao !== null && (acao === "*" || acao === expectedOrigin));
    if (!acaoOk) {
      return { ok: false, ttlMs: 0 };
    }
    if (!isSimpleMethod) {
      const acamRaw = hdrMap["access-control-allow-methods"] || "";
      const acamSet = new Set(acamRaw.split(",").map(function (s) { return s.trim().toUpperCase(); }).filter(Boolean));
      const allowAnyMethod = acamSet.has("*") && reqCredentials !== "include";
      if (!allowAnyMethod && !acamSet.has(reqMethodNorm)) {
        return { ok: false, ttlMs: 0 };
      }
    }
    if (acrhList.length > 0) {
      const acahRaw = hdrMap["access-control-allow-headers"] || "";
      const acahSet = new Set(acahRaw.split(",").map(function (s) { return s.trim().toLowerCase(); }).filter(Boolean));
      const allowAnyHeader = acahSet.has("*") && reqCredentials !== "include";
      for (let hi = 0; hi < acrhList.length; hi++) {
        const hName = acrhList[hi];
        if (!acahSet.has(hName) && (!allowAnyHeader || hName === "authorization")) {
          return { ok: false, ttlMs: 0 };
        }
      }
    }
    let ttlMs = 5000;
    if (hdrMap["access-control-max-age"] !== undefined) {
      const maxAgeSec = Number(hdrMap["access-control-max-age"]);
      if (Number.isFinite(maxAgeSec) && maxAgeSec >= 0) {
        ttlMs = Math.min(maxAgeSec * 1000, 7200000);
      } else if (Number.isFinite(maxAgeSec) && maxAgeSec < 0) {
        ttlMs = 0;
      }
    }
    return { ok: true, ttlMs: ttlMs };
  }

  const fetchFn = markNative(function (resource, init) {
    init = init || {};
    const fetchMethodCheck = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
    if ((fetchMethodCheck === "GET" || fetchMethodCheck === "HEAD") && init && init.body !== undefined && init.body !== null) {
      return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Request with GET/HEAD method cannot have body."));
    }
    if (init && init.priority !== undefined) {
      const pr = String(init.priority);
      if (pr !== "high" && pr !== "low" && pr !== "auto") {
        return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Invalid priority '" + pr + "'."));
      }
    }
    const hasInitWindow = Object.prototype.hasOwnProperty.call(init, "window");
    if (hasInitWindow && init.window !== null && init.window !== undefined) {
      return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': 'window' option must be null."));
    }
    if (!(typeof Request !== "undefined" && resource instanceof Request) && !init._redirected && !init._intercepted) {
      try {
        const fBase = (this && this.location && this.location.href && this.location.href !== "about:blank")
          ? this.location.href
          : ((this && this.parent && this.parent.location && this.parent.location.href && this.parent.location.href !== "about:blank")
            ? this.parent.location.href
            : ((typeof location !== "undefined" && location && location.href && location.href !== "about:blank") ? location.href : "http://web-platform.test:8000/"));
        const chkU = new URL(String(resource || ""), fBase);
        if (chkU.username !== "" || chkU.password !== "") {
          return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Request cannot be constructed from a URL that includes credentials."));
        }
      } catch (uErr) {
        return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Failed to parse URL from " + String(resource)));
      }
      if (typeof Request === "function") {
        try {
          const valInit = Object.assign({}, init, { body: undefined, signal: undefined });
          if (valInit._isNavigation && valInit.mode === "navigate") {
            delete valInit.mode;
          }
          if (init.mode === "no-cors" && fetchMethodCheck !== "GET" && fetchMethodCheck !== "HEAD" && fetchMethodCheck !== "POST") {
            throw new TypeError("Failed to execute 'fetch': no-cors mode only supports GET, HEAD, POST.");
          }
          new Request("http://localhost/", valInit);
        } catch (reqValErr) {
          return Promise.reject(reqValErr);
        }
      }
    }
    if (typeof Request !== "undefined" && resource instanceof Request && !init._redirected) {
      if (resource._body !== null && resource._body !== undefined) {
        if (resource.bodyUsed) {
          return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Cannot fetch with a Request whose body has already been used."));
        }
        resource._bodyUsed = true;
        if (resource._bodyStream) resource._bodyStream._disturbed = true;
      }
    }
    const signal = (init && Object.prototype.hasOwnProperty.call(init, "signal") && init.signal !== undefined)
      ? init.signal
      : (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);
    if (signal && signal.aborted) {
      const abortErr = getFetchAbortError(signal);
      const rawBody = (init && init.body !== undefined) ? init.body : (typeof Request !== "undefined" && resource instanceof Request ? resource._body : null);
      if (rawBody && typeof ReadableStream === "function" && rawBody instanceof ReadableStream && typeof rawBody.cancel === "function") {
        try { rawBody.cancel(abortErr); } catch (e) {}
      }
      return Promise.reject(abortErr);
    }
    const p = fetchFnImpl.call(this, resource, init);
    if (!signal || typeof signal.addEventListener !== "function") {
      return p;
    }
    return new Promise(function (resolve, reject) {
      let settled = false;
      function onAbort() {
        if (settled) return;
        settled = true;
        reject(getFetchAbortError(signal));
      }
      signal.addEventListener("abort", onAbort, { once: true });
      p.then(function (resp) {
        if (settled) return;
        if (signal.aborted) {
          settled = true;
          reject(getFetchAbortError(signal));
          return;
        }
        settled = true;
        if (resp && typeof resp === "object") resp._signal = signal;
        resolve(resp);
      }, function (err) {
        if (settled) return;
        settled = true;
        reject(err);
      });
    });
  }, "fetch");

  if (typeof global.__capsurf_register_fetch_core === "function") global.__capsurf_register_fetch_core();
  function fetchFnImpl(resource, init) {
    return globalThis.__capsurf_native_fetch(resource, init);
  }

  function wrapFetchForHeaders(fn) {
    if (typeof fn !== "function" || fn.__capsurf_headers_wrapped) return fn;
    const wrapped = function (resource, init) {
      const sig = (init && Object.prototype.hasOwnProperty.call(init, "signal") && init.signal !== undefined)
        ? init.signal
        : (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);
      if (sig && sig.aborted) {
        return fn.apply(this, arguments);
      }
      const p = fn.apply(this, arguments);
      if (p && typeof p.then === "function") {
        return p.then(function (res) {
          if (res && typeof res === "object" && res.headers && typeof res.headers.keys !== "function") {
            const origHdrs = res.headers;
            if (typeof Headers === "function") {
              const h = new Headers();
              if (res.type !== "opaque" && res.type !== "opaqueredirect" && origHdrs) {
                if (typeof origHdrs.forEach === "function") {
                  origHdrs.forEach(function (v, k) {
                    if (v !== null && v !== undefined) h.append(k, String(v));
                  });
                } else if (typeof origHdrs.entries === "function") {
                  const it = origHdrs.entries();
                  let step = it.next();
                  while (!step.done) {
                    const entry = step.value;
                    if (entry && entry.length >= 2 && entry[1] !== null && entry[1] !== undefined) {
                      h.append(entry[0], String(entry[1]));
                    }
                    step = it.next();
                  }
                } else if (typeof Symbol === "function" && Symbol.iterator && typeof origHdrs[Symbol.iterator] === "function") {
                  const it = origHdrs[Symbol.iterator]();
                  let step = it.next();
                  while (!step.done) {
                    const entry = step.value;
                    if (entry && entry.length >= 2 && entry[1] !== null && entry[1] !== undefined) {
                      h.append(entry[0], String(entry[1]));
                    }
                    step = it.next();
                  }
                } else if (typeof origHdrs === "object" && typeof origHdrs.get !== "function") {
                  const ks = Object.keys(origHdrs);
                  for (let i = 0; i < ks.length; i++) {
                    const v = origHdrs[ks[i]];
                    if (v !== null && v !== undefined) h.set(ks[i], String(v));
                  }
                } else if (typeof origHdrs.get === "function") {
                  const common = ["content-type", "content-length", "cache-control", "location", "etag", "last-modified"];
                  for (let i = 0; i < common.length; i++) {
                    const v = origHdrs.get(common[i]);
                    if (v !== null && v !== undefined) h.set(common[i], String(v));
                  }
                }
              }
              h._guard = "immutable";
              try {
                res.headers = h;
              } catch (e) {
                Object.defineProperty(res, "headers", { value: h, configurable: true, enumerable: true });
              }
            }
          }
          return res;
        });
      }
      return p;
    };
    wrapped.__capsurf_headers_wrapped = true;
    return wrapped;
  }

  let _currentFetchFn = fetchFn;
  function installFetchAccessor(obj) {
    if (!obj || typeof obj !== "object") return;
    try {
      Object.defineProperty(obj, "fetch", {
        get: function () { return _currentFetchFn; },
        set: function (v) { _currentFetchFn = wrapFetchForHeaders(v); },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {
      obj.fetch = _currentFetchFn;
    }
  }

  global.__capsurf_native_fetch = fetchFn;
  installFetchAccessor(global);
  if (typeof window !== "undefined" && window !== global) {
    installFetchAccessor(window);
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_native_fetch = fetchFn;
    if (globalThis !== global && globalThis !== (typeof window !== "undefined" ? window : null)) {
      installFetchAccessor(globalThis);
    }
  }

  // WebSocket sunk to src/js/impl/locks_ws_impl.cp
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_xhr_sse_classes === "function") globalThis.__capsurf_register_xhr_sse_classes();


  // =============================================================
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_performance_classes === "function") globalThis.__capsurf_register_performance_classes();


  // 6. Modern Observers -> native CP (src/js/impl/observer_impl.cp)

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_navigator_classes === "function") {
    globalThis.__capsurf_register_navigator_classes();
  }
  function evaluateSupportsCondition(cond) { if (typeof CSS !== "undefined" && typeof CSS.supports === "function") return CSS.supports(String(cond || "").trim()); return true; }
  function evaluateMediaQuery(query) { return typeof matchMedia === "function" ? matchMedia(query).matches : true; }

  // AudioContext sunk to src/js/impl/geo_audio_impl.cp
  // 9. User Interaction Prompts -> native CP (web_apis_misc_impl.cp)

  // 10-10.5 CSSOM getComputedStyle, Typed OM, Lifecycle & Document sunk to CP (window_css_* & window_lifecycle_doc_impl.cp)
  if (typeof global.__capsurf_install_css_typed_om === "function") global.__capsurf_install_css_typed_om();
  if (typeof global.__capsurf_install_window_lifecycle_doc === "function") global.__capsurf_install_window_lifecycle_doc();

  // 11. Unforgeable window properties (WHATWG Window IDL: [LegacyUnforgeable, Readonly])
  if (global.document) {
    try {
      const docRef = global.document;
      const dDesc = Object.getOwnPropertyDescriptor(global, "document");
      if (!dDesc || dDesc.configurable) {
        Object.defineProperty(global, "document", {
          get: function () {
            checkGlobalThis(this);
            if (typeof global.__capsurf_active_window_stack !== "undefined" && global.__capsurf_active_window_stack.length > 0) {
              const aw = global.__capsurf_active_window_stack[global.__capsurf_active_window_stack.length - 1];
              if (aw && aw !== global && aw.document) return aw.document;
            }
            return docRef;
          },
          configurable: false,
          enumerable: true,
        });
      }
    } catch (e) {}
  }
  try {
    const wDesc = Object.getOwnPropertyDescriptor(global, "window");
    if (!wDesc || wDesc.configurable) {
      Object.defineProperty(global, "window", {
        get: function () { checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}
  try {
    const tDesc = Object.getOwnPropertyDescriptor(global, "top");
    if (!tDesc || tDesc.configurable) {
      Object.defineProperty(global, "top", {
        get: function () { checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}

  // 12-13. kitesurf internals & nodeName conformance -> native CP (web_apis_misc_impl.cp)
  if (typeof global.__capsurf_install_window_misc_tail === "function") global.__capsurf_install_window_misc_tail();


  // 13-14 + Hit/Pointer + Worker/WebRTC + Tail Globals sunk to CP (window_kbd_focus_impl.cp, window_hit_pointer_impl.cp, window_tail_globals_impl.cp)
  if (typeof global.__capsurf_install_window_kbd_focus === "function") global.__capsurf_install_window_kbd_focus();
  if (typeof global.__capsurf_install_window_hit_pointer === "function") global.__capsurf_install_window_hit_pointer();
  if (typeof global.__capsurf_install_window_tail_globals === "function") global.__capsurf_install_window_tail_globals();
}
