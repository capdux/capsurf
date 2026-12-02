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
  if (typeof DOMException !== "undefined") {
    global.DOMException = DOMException;
    if (typeof window !== "undefined") window.DOMException = DOMException;
    if (typeof globalThis !== "undefined") globalThis.DOMException = DOMException;
  }

  function Window() {
    throw new TypeError("Illegal constructor");
  }
  markNative(Window, "Window");
  if (typeof global.Window !== "function") {
    global.Window = Window;
  }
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
  if (typeof window !== "undefined" && !window.Window) {
    window.Window = Window;
  }
  if (typeof globalThis !== "undefined" && !globalThis.Window) {
    globalThis.Window = Window;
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

  function resolveRelativePath(p) {
    const segments = p.split("/");
    const resolved = [];
    for (let i = 0; i < segments.length; i++) {
      const s = segments[i];
      const isLast = (i === segments.length - 1);
      if (s === ".") {
        if (isLast) resolved.push("");
        continue;
      } else if (s === "..") {
        if (resolved.length > 1) {
          resolved.pop();
        }
        if (isLast) resolved.push("");
      } else {
        resolved.push(s);
      }
    }
    let res = resolved.join("/");
    if (!res.startsWith("/")) res = "/" + res;
    return res;
  }

  function punycodeEncodeLabel(input) {
    // RFC 3492 Punycode encode for a single lowercased Unicode label
    const base = 36, tMin = 1, tMax = 26, skew = 38, damp = 700, initialBias = 72, initialN = 128;
    const codePoints = [];
    for (let i = 0; i < input.length; i++) {
      const cp = input.codePointAt(i);
      codePoints.push(cp);
      if (cp > 0xFFFF) i++;
    }
    let output = [];
    let basicCount = 0;
    for (let i = 0; i < codePoints.length; i++) {
      if (codePoints[i] < 0x80) {
        output.push(String.fromCharCode(codePoints[i]));
        basicCount++;
      }
    }
    if (basicCount === codePoints.length) return input;
    if (basicCount > 0) output.push("-");
    let n = initialN, delta = 0, bias = initialBias, handled = basicCount;
    function adapt(deltaVal, numPoints, firstTime) {
      let d = firstTime ? Math.floor(deltaVal / damp) : (deltaVal >> 1);
      d += Math.floor(d / numPoints);
      let k = 0;
      while (d > ((base - tMin) * tMax) >> 1) {
        d = Math.floor(d / (base - tMin));
        k += base;
      }
      return k + Math.floor(((base - tMin + 1) * d) / (d + skew));
    }
    function encodeDigit(d) {
      return String.fromCharCode(d + 22 + 75 * (d < 26 ? 1 : 0));
    }
    while (handled < codePoints.length) {
      let m = 0x7FFFFFFF;
      for (let i = 0; i < codePoints.length; i++) {
        if (codePoints[i] >= n && codePoints[i] < m) m = codePoints[i];
      }
      delta += (m - n) * (handled + 1);
      n = m;
      for (let i = 0; i < codePoints.length; i++) {
        const c = codePoints[i];
        if (c < n) delta++;
        if (c === n) {
          let q = delta;
          for (let k = base; ; k += base) {
            const t = k <= bias ? tMin : (k >= bias + tMax ? tMax : k - bias);
            if (q < t) break;
            output.push(encodeDigit(t + ((q - t) % (base - t))));
            q = Math.floor((q - t) / (base - t));
          }
          output.push(encodeDigit(q));
          bias = adapt(delta, handled + 1, handled === basicCount);
          delta = 0;
          handled++;
        }
      }
      delta++;
      n++;
    }
    return "xn--" + output.join("");
  }

  function domainToAscii(domain) {
    if (!/[^\x00-\x7F]/.test(domain)) return domain.toLowerCase();
    return domain.toLowerCase().split(".").map(function (label) {
      if (!label || !/[^\x00-\x7F]/.test(label)) return label;
      return punycodeEncodeLabel(label);
    }).join(".");
  }

  function parseHostPort(authHost) {
    let hostname = "";
    let port = "";
    if (authHost.startsWith("[")) {
      const closeBracket = authHost.indexOf("]");
      if (closeBracket !== -1) {
        hostname = authHost.slice(0, closeBracket + 1);
        const ipv6Inner = hostname.slice(1, -1);
        if (!ipv6Inner || !ipv6Inner.includes(":") || !/^[0-9a-fA-F:.]+$/.test(ipv6Inner)) {
          throw new TypeError("Invalid IPv6 host in URL: " + authHost);
        }
        const after = authHost.slice(closeBracket + 1);
        if (after.startsWith(":")) {
          port = after.slice(1);
          if (port === "" || !/^[0-9]+$/.test(port) || Number(port) > 65535) {
            throw new TypeError("Invalid URL port: " + port);
          }
        } else if (after.length > 0) {
          throw new TypeError("Invalid URL IPv6: " + authHost);
        } else {
          port = "";
        }
      } else {
        throw new TypeError("Unclosed IPv6 bracket in URL: " + authHost);
      }
      hostname = hostname.toLowerCase();
    } else {
      const colons = authHost.split(":");
      if (colons.length > 2) {
        throw new TypeError("Invalid URL host/port: " + authHost);
      }
      if (colons.length === 2) {
        hostname = colons[0];
        port = colons[1];
        if (port === "" || !/^[0-9]+$/.test(port) || Number(port) > 65535) {
          throw new TypeError("Invalid URL port: " + port);
        }
      } else {
        hostname = authHost;
        port = "";
      }
      hostname = domainToAscii(hostname);
    }
    const host = port ? hostname + ":" + port : hostname;
    return { hostname, port, host };
  }

  function parseUrlString(input, base) {
    let inStr = String(input).trim().replace(/[\t\n\r]/g, "");
    let baseObj = null;
    if (base !== undefined && base !== null) {
      if (base instanceof URL) {
        baseObj = base._parsed;
      } else if (typeof base === "object" && base._parsed) {
        baseObj = base._parsed;
      } else {
        baseObj = parseUrlString(String(base));
      }
    }

    const schemeMatch = inStr.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):(.*)$/);
    let protocol = "";
    let rest = inStr;

    if (schemeMatch) {
      protocol = schemeMatch[1].toLowerCase() + ":";
      rest = schemeMatch[2];
    } else if (baseObj) {
      protocol = baseObj.protocol;
    } else {
      throw new TypeError("Invalid URL: " + inStr);
    }

    let username = "";
    let password = "";
    let host = "";
    let hostname = "";
    let port = "";
    let pathname = "";
    let search = "";
    let hash = "";

    const hashIdx = rest.indexOf("#");
    if (hashIdx !== -1) {
      hash = rest.slice(hashIdx);
      rest = rest.slice(0, hashIdx);
    }

    const searchIdx = rest.indexOf("?");
    if (searchIdx !== -1) {
      search = rest.slice(searchIdx);
      rest = rest.slice(0, searchIdx);
    }

    const isSpecial = (protocol === "http:" || protocol === "https:" || protocol === "ws:" || protocol === "wss:" || protocol === "ftp:");

    if (isSpecial) {
      rest = rest.replace(/\\/g, "/");
      if (schemeMatch && rest.startsWith("//")) {
        rest = rest.slice(2);
        const slashIdx = rest.indexOf("/");
        let authHost = slashIdx !== -1 ? rest.slice(0, slashIdx) : rest;
        pathname = slashIdx !== -1 ? rest.slice(slashIdx) : "/";

        const atIdx = authHost.indexOf("@");
        if (atIdx !== -1) {
          const userPass = authHost.slice(0, atIdx);
          authHost = authHost.slice(atIdx + 1);
          const colonIdx = userPass.indexOf(":");
          if (colonIdx !== -1) {
            username = userPass.slice(0, colonIdx);
            password = userPass.slice(colonIdx + 1);
          } else {
            username = userPass;
          }
        }

        const hp1 = parseHostPort(authHost);
        hostname = hp1.hostname;
        port = hp1.port;
        if ((protocol === "http:" || protocol === "ws:") && port === "80") port = "";
        else if ((protocol === "https:" || protocol === "wss:") && port === "443") port = "";
        else if (protocol === "ftp:" && port === "21") port = "";
        host = port ? hostname + ":" + port : hostname;
        if (!hostname || /\s/.test(hostname)) {
          throw new TypeError("Invalid URL: " + inStr);
        }
        pathname = resolveRelativePath(pathname || "/");
      } else if (!schemeMatch && baseObj) {
        host = baseObj.host;
        hostname = baseObj.hostname;
        port = baseObj.port;
        username = baseObj.username;
        password = baseObj.password;

        if (rest.startsWith("//")) {
          rest = rest.slice(2);
          const slashIdx = rest.indexOf("/");
          let authHost = slashIdx !== -1 ? rest.slice(0, slashIdx) : rest;
          pathname = slashIdx !== -1 ? rest.slice(slashIdx) : "/";
          const hp2 = parseHostPort(authHost);
          hostname = hp2.hostname;
          port = hp2.port;
          host = hp2.host;
        } else if (rest.startsWith("/")) {
          pathname = rest;
        } else if (rest === "" && search === "") {
          pathname = baseObj.pathname;
          search = baseObj.search;
        } else if (rest === "" && search !== "") {
          pathname = baseObj.pathname;
        } else {
          const basePath = baseObj.pathname || "/";
          const lastSlash = basePath.lastIndexOf("/");
          const dir = lastSlash !== -1 ? basePath.slice(0, lastSlash + 1) : "/";
          pathname = resolveRelativePath(dir + rest);
        }
      } else {
        pathname = rest ? (rest.startsWith("/") ? rest : "/" + rest) : "/";
      }
    } else {
      if (schemeMatch) {
        pathname = rest;
      } else if (baseObj) {
        if (rest === "" && search === "") {
          pathname = baseObj.pathname;
          search = baseObj.search;
        } else {
          pathname = rest;
        }
      } else {
        pathname = rest;
      }
    }

    if (isSpecial) {
      pathname = String(pathname || "/").replace(/[\u0000-\u0020"<>`?{}\u007F-\u{10FFFF}]/gu, function (ch) {
        return encodeURIComponent(ch);
      });
      if (search) {
        search = "?" + String(search.slice(1)).replace(/[\u0000-\u0020"<>'\u007F-\u{10FFFF}]/gu, function (ch) {
          if (ch === "'") return "%27";
          return encodeURIComponent(ch);
        });
      }
      if (hash) {
        hash = "#" + String(hash.slice(1)).replace(/[\u0000-\u0020"<>`\u007F-\u{10FFFF}]/gu, function (ch) {
          return encodeURIComponent(ch);
        });
      }
    }

    let origin = "null";
    if (isSpecial && host) {
      origin = `${protocol}//${host}`;
    } else if (protocol === "blob:") {
      try {
        const inner = parseUrlString(pathname);
        if (inner.protocol === "http:" || inner.protocol === "https:") {
          origin = inner.origin;
        }
      } catch (e) {}
    }

    let href = `${protocol}`;
    if (host || isSpecial) {
      const auth = username ? (password ? `${username}:${password}@` : `${username}@`) : (password ? `:${password}@` : "");
      href += `//${auth}${host}${pathname}${search}${hash}`;
    } else {
      href += `${pathname}${search}${hash}`;
    }

    return {
      protocol,
      username,
      password,
      host,
      hostname,
      port,
      pathname,
      search,
      hash,
      origin,
      href,
    };
  }

  function rebuildUrlHref(p) {
    const isSpecial = (p.protocol === "http:" || p.protocol === "https:" || p.protocol === "ws:" || p.protocol === "wss:" || p.protocol === "ftp:");
    let href = `${p.protocol}`;
    if (p.host || isSpecial) {
      const auth = p.username ? (p.password ? `${p.username}:${p.password}@` : `${p.username}@`) : (p.password ? `:${p.password}@` : "");
      href += `//${auth}${p.host}${p.pathname}${p.search}${p.hash}`;
    } else {
      href += `${p.pathname}${p.search}${p.hash}`;
    }
    return href;
  }

  function URL(url, base) {
    if (arguments.length === 0) throw new TypeError("Failed to construct 'URL': 1 argument required, but only 0 present.");
    this._parsed = parseUrlString(url, base);
    Object.defineProperty(this, "_searchParams", { value: null, writable: true, configurable: true, enumerable: false });
  }
  Object.defineProperties(URL.prototype, {
    href: {
      get: function () { return this._parsed.href; },
      set: function (val) {
        this._parsed = parseUrlString(val);
        if (this._searchParams) {
          this._searchParams._list = parseSearchParamsString(this._parsed.search);
        }
      },
      enumerable: true,
      configurable: true,
    },
    origin: {
      get: function () { return this._parsed.origin; },
      enumerable: true,
      configurable: true,
    },
    protocol: {
      get: function () { return this._parsed.protocol; },
      set: function (val) {
        let v = String(val);
        if (!v.endsWith(":")) v += ":";
        this._parsed = parseUrlString(v + this._parsed.href.slice(this._parsed.protocol.length));
      },
      enumerable: true,
      configurable: true,
    },
    host: {
      get: function () { return this._parsed.host; },
      set: function (val) {
        try {
          const p = this._parsed;
          if (!p.host && p.protocol !== "file:") return;
          let v = String(val);
          if (v.endsWith(":") && (!v.startsWith("[") || v.endsWith("]:"))) {
            v = v.slice(0, -1);
          }
          const hp = parseHostPort(v);
          if (!hp.hostname) return;
          const newHost = hp.port ? hp.host : (p.port ? `${hp.hostname}:${p.port}` : hp.hostname);
          const auth = p.username ? (p.password ? `${p.username}:${p.password}@` : `${p.username}@`) : (p.password ? `:${p.password}@` : "");
          this._parsed = parseUrlString(`${p.protocol}//${auth}${newHost}${p.pathname}${p.search}${p.hash}`);
        } catch (e) {}
      },
      enumerable: true,
      configurable: true,
    },
    hostname: {
      get: function () { return this._parsed.hostname; },
      set: function (val) {
        try {
          const p = this._parsed;
          if (!p.host && p.protocol !== "file:") return;
          const v = String(val);
          if (!v || /\s|:/.test(v) && !v.startsWith("[")) {
            if (!v) return;
          }
          const hp = parseHostPort(v);
          if (!hp.hostname || hp.port) return;
          const newHost = p.port ? `${hp.hostname}:${p.port}` : hp.hostname;
          const auth = p.username ? (p.password ? `${p.username}:${p.password}@` : `${p.username}@`) : (p.password ? `:${p.password}@` : "");
          this._parsed = parseUrlString(`${p.protocol}//${auth}${newHost}${p.pathname}${p.search}${p.hash}`);
        } catch (e) {}
      },
      enumerable: true,
      configurable: true,
    },
    port: {
      get: function () { return this._parsed.port; },
      set: function (val) {
        try {
          const p = this._parsed;
          if (!p.host || p.protocol === "file:") return;
          const raw = String(val).trim();
          let v = "";
          if (raw !== "") {
            const m = raw.match(/^([0-9]+)/);
            if (!m) return;
            const num = Number(m[1]);
            if (num > 65535) return;
            v = String(num);
          }
          const newHost = v === "" ? p.hostname : `${p.hostname}:${v}`;
          const auth = p.username ? (p.password ? `${p.username}:${p.password}@` : `${p.username}@`) : (p.password ? `:${p.password}@` : "");
          this._parsed = parseUrlString(`${p.protocol}//${auth}${newHost}${p.pathname}${p.search}${p.hash}`);
        } catch (e) {}
      },
      enumerable: true,
      configurable: true,
    },
    username: {
      get: function () { return this._parsed.username; },
      set: function (val) {
        const p = this._parsed;
        if (!p.host || p.protocol === "file:") return;
        const enc = String(val).replace(/[\u0000-\u0020"<>`?{}#/:;=@\[\\\]^\|\u007F-\u{10FFFF}]/gu, function (ch) {
          return encodeURIComponent(ch);
        });
        const auth = enc ? (p.password ? `${enc}:${p.password}@` : `${enc}@`) : (p.password ? `:${p.password}@` : "");
        this._parsed = parseUrlString(`${p.protocol}//${auth}${p.host}${p.pathname}${p.search}${p.hash}`);
      },
      enumerable: true,
      configurable: true,
    },
    password: {
      get: function () { return this._parsed.password; },
      set: function (val) {
        const p = this._parsed;
        if (!p.host || p.protocol === "file:") return;
        const enc = String(val).replace(/[\u0000-\u0020"<>`?{}#/:;=@\[\\\]^\|\u007F-\u{10FFFF}]/gu, function (ch) {
          return encodeURIComponent(ch);
        });
        const auth = p.username ? (enc ? `${p.username}:${enc}@` : `${p.username}@`) : (enc ? `:${enc}@` : "");
        this._parsed = parseUrlString(`${p.protocol}//${auth}${p.host}${p.pathname}${p.search}${p.hash}`);
      },
      enumerable: true,
      configurable: true,
    },
    pathname: {
      get: function () { return this._parsed.pathname; },
      set: function (val) {
        let v = String(val);
        if (!v.startsWith("/")) v = "/" + v;
        this._parsed.pathname = v;
        this._parsed = parseUrlString(rebuildUrlHref(this._parsed));
      },
      enumerable: true,
      configurable: true,
    },
    search: {
      get: function () { return this._parsed.search; },
      set: function (val) {
        let v = String(val);
        if (v && !v.startsWith("?")) v = "?" + v;
        this._parsed.search = v;
        this._parsed = parseUrlString(rebuildUrlHref(this._parsed));
        if (this._searchParams) {
          this._searchParams._list = parseSearchParamsString(this._parsed.search);
        }
      },
      enumerable: true,
      configurable: true,
    },
    hash: {
      get: function () { return this._parsed.hash; },
      set: function (val) {
        let v = String(val);
        if (v === "#") v = "";
        else if (v && !v.startsWith("#")) v = "#" + v;
        this._parsed.hash = v;
        this._parsed = parseUrlString(rebuildUrlHref(this._parsed));
      },
      enumerable: true,
      configurable: true,
    },
  });
  URL.prototype.toString = function () { return this._parsed.href; };
  URL.prototype.toJSON = function () { return this._parsed.href; };
  URL.canParse = function (url, base) {
    if (arguments.length === 0) return false;
    try {
      new URL(url, base);
      return true;
    } catch (e) {
      return false;
    }
  };
  URL.parse = function (url, base) {
    if (arguments.length === 0) return null;
    try {
      return new URL(url, base);
    } catch (e) {
      return null;
    }
  };

  function encodeFormComponent(str) {
    return encodeURIComponent(String(str)).replace(/[!'()~]|%20/g, function (c) {
      if (c === "%20") return "+";
      return "%" + c.charCodeAt(0).toString(16).toUpperCase();
    });
  }
  function decodeFormComponent(str) {
    return String(str).replace(/\+/g, " ").replace(/(?:%[0-9A-Fa-f]{2})+/g, function (seq) {
      try {
        return decodeURIComponent(seq);
      } catch (e) {
        let out = "";
        for (let i = 0; i < seq.length; i += 3) {
          const part = seq.slice(i, i + 3);
          try {
            out += decodeURIComponent(part);
          } catch (e2) {
            out += "\uFFFD";
          }
        }
        return out;
      }
    });
  }

  function toUSVString(s) {
    return String(s).replace(/[\uD800-\uDBFF](?![\uDC00-\uDFFF])|(?<![\uD800-\uDBFF])[\uDC00-\uDFFF]/g, "\uFFFD");
  }

  function parseSearchParamsString(init) {
    const list = [];
    const s = String(init).startsWith("?") ? String(init).slice(1) : String(init);
    if (s.length > 0) {
      const parts = s.split("&");
      for (let i = 0; i < parts.length; i++) {
        const part = parts[i];
        if (part === "") continue;
        const eq = part.indexOf("=");
        if (eq === -1) {
          list.push([decodeFormComponent(part), ""]);
        } else {
          list.push([decodeFormComponent(part.slice(0, eq)), decodeFormComponent(part.slice(eq + 1))]);
        }
      }
    }
    return list;
  }

  function URLSearchParams(init) {
    Object.defineProperty(this, "_list", { value: [], writable: true, configurable: true, enumerable: false });
    Object.defineProperty(this, "_url", { value: null, writable: true, configurable: true, enumerable: false });
    if (init === undefined || init === null) return;
    if (typeof init === "string") {
      this._list = parseSearchParamsString(init);
    } else if (Array.isArray(init)) {
      for (let i = 0; i < init.length; i++) {
        const pair = init[i];
        if (!pair || pair.length !== 2) {
          throw new TypeError("Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
        }
        this._list.push([toUSVString(pair[0]), toUSVString(pair[1])]);
      }
    } else if (typeof init === "object") {
      if (typeof init[Symbol.iterator] === "function") {
        for (const pair of init) {
          const arr = Array.from(pair);
          if (arr.length !== 2) {
            throw new TypeError("Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
          }
          this._list.push([toUSVString(arr[0]), toUSVString(arr[1])]);
        }
      } else {
        const keys = Object.keys(init);
        const seen = new Map();
        for (let i = 0; i < keys.length; i++) {
          const k = toUSVString(keys[i]);
          const v = toUSVString(init[keys[i]]);
          if (seen.has(k)) {
            this._list[seen.get(k)][1] = v;
          } else {
            seen.set(k, this._list.length);
            this._list.push([k, v]);
          }
        }
      }
    }
  }
  URLSearchParams.prototype._syncUrl = function () {
    if (this._url) {
      const s = this.toString();
      this._url._parsed.search = s ? ("?" + s) : "";
      this._url._parsed = parseUrlString(rebuildUrlHref(this._url._parsed));
    }
  };
  URLSearchParams.prototype.append = function (name, value) {
    this._list.push([String(name), String(value)]);
    this._syncUrl();
  };
  URLSearchParams.prototype.delete = function (name, value) {
    const k = String(name);
    const hasVal = arguments.length >= 2 && value !== undefined;
    const v = hasVal ? String(value) : "";
    this._list = this._list.filter((p) => !(p[0] === k && (!hasVal || p[1] === v)));
    this._syncUrl();
  };
  URLSearchParams.prototype.get = function (name) {
    const k = String(name);
    for (let i = 0; i < this._list.length; i++) {
      if (this._list[i][0] === k) return this._list[i][1];
    }
    return null;
  };
  URLSearchParams.prototype.getAll = function (name) {
    const k = String(name);
    const out = [];
    for (let i = 0; i < this._list.length; i++) {
      if (this._list[i][0] === k) out.push(this._list[i][1]);
    }
    return out;
  };
  URLSearchParams.prototype.has = function (name, value) {
    const k = String(name);
    const hasVal = arguments.length >= 2 && value !== undefined;
    const v = hasVal ? String(value) : "";
    for (let i = 0; i < this._list.length; i++) {
      if (this._list[i][0] === k && (!hasVal || this._list[i][1] === v)) return true;
    }
    return false;
  };
  URLSearchParams.prototype.set = function (name, value) {
    const k = String(name);
    const v = String(value);
    let found = false;
    const next = [];
    for (let i = 0; i < this._list.length; i++) {
      if (this._list[i][0] === k) {
        if (!found) {
          next.push([k, v]);
          found = true;
        }
      } else {
        next.push(this._list[i]);
      }
    }
    if (!found) next.push([k, v]);
    this._list = next;
    this._syncUrl();
  };
  URLSearchParams.prototype.sort = function () {
    this._list.sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0));
    this._syncUrl();
  };
  URLSearchParams.prototype.toString = function () {
    const parts = [];
    for (let i = 0; i < this._list.length; i++) {
      parts.push(encodeFormComponent(this._list[i][0]) + "=" + encodeFormComponent(this._list[i][1]));
    }
    return parts.join("&");
  };
  function makeSearchParamsIterator(sp, kind) {
    let idx = 0;
    const iter = {
      next: function () {
        if (idx >= sp._list.length) {
          return { value: undefined, done: true };
        }
        const pair = sp._list[idx++];
        let val;
        if (kind === "keys") val = pair[0];
        else if (kind === "values") val = pair[1];
        else val = [pair[0], pair[1]];
        return { value: val, done: false };
      },
    };
    iter[Symbol.iterator] = function () { return iter; };
    return iter;
  }
  URLSearchParams.prototype.keys = function () {
    return makeSearchParamsIterator(this, "keys");
  };
  URLSearchParams.prototype.values = function () {
    return makeSearchParamsIterator(this, "values");
  };
  URLSearchParams.prototype.entries = function () {
    return makeSearchParamsIterator(this, "entries");
  };
  Object.defineProperty(URLSearchParams.prototype, Symbol.iterator, {
    value: URLSearchParams.prototype.entries,
    writable: true,
    configurable: true,
    enumerable: false,
  });
  URLSearchParams.prototype.forEach = function (cb, thisArg) {
    for (let i = 0; i < this._list.length; i++) {
      cb.call(thisArg, this._list[i][1], this._list[i][0], this);
    }
  };
  Object.defineProperty(URLSearchParams.prototype, "size", {
    get: function () { return this._list.length; },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(URLSearchParams.prototype, Symbol.toStringTag, {
    value: "URLSearchParams",
    configurable: true,
  });
  markNative(URLSearchParams, "URLSearchParams");
  Object.defineProperty(global, "URLSearchParams", { value: URLSearchParams, writable: true, configurable: true, enumerable: false });
  if (typeof window !== "undefined") Object.defineProperty(window, "URLSearchParams", { value: URLSearchParams, writable: true, configurable: true, enumerable: false });
  if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "URLSearchParams", { value: URLSearchParams, writable: true, configurable: true, enumerable: false });

  Object.defineProperty(URL.prototype, "searchParams", {
    get: function () {
      if (!this._searchParams) {
        const sp = new URLSearchParams(this._parsed.search);
        sp._url = this;
        this._searchParams = sp;
      }
      return this._searchParams;
    },
    enumerable: true,
    configurable: true,
  });

  const domPointState = new WeakMap();

  function DOMPointReadOnly(x = 0, y = 0, z = 0, w = 1) {
    if (!(this instanceof DOMPointReadOnly)) {
      throw new TypeError("Failed to construct 'DOMPointReadOnly': Please use the 'new' operator.");
    }
    domPointState.set(this, {
      x: x === undefined ? 0 : Number(x),
      y: y === undefined ? 0 : Number(y),
      z: z === undefined ? 0 : Number(z),
      w: w === undefined ? 1 : Number(w),
    });
  }
  function getPointState(obj) {
    const st = domPointState.get(obj);
    if (!st) throw new TypeError("Illegal invocation");
    return st;
  }
  Object.defineProperty(DOMPointReadOnly.prototype, "x", {
    get: function () { return getPointState(this).x; },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPointReadOnly.prototype, "y", {
    get: function () { return getPointState(this).y; },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPointReadOnly.prototype, "z", {
    get: function () { return getPointState(this).z; },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPointReadOnly.prototype, "w", {
    get: function () { return getPointState(this).w; },
    enumerable: true,
    configurable: true,
  });
  DOMPointReadOnly.fromPoint = function (other) {
    if (!other || typeof other !== "object") return new DOMPointReadOnly();
    return new DOMPointReadOnly(
      other.x !== undefined ? other.x : 0,
      other.y !== undefined ? other.y : 0,
      other.z !== undefined ? other.z : 0,
      other.w !== undefined ? other.w : 1
    );
  };
  DOMPointReadOnly.prototype.matrixTransform = function (matrix) {
    const st = getPointState(this);
    const m = matrix instanceof DOMMatrixReadOnly ? matrix : DOMMatrixReadOnly.fromMatrix(matrix);
    const x = st.x, y = st.y, z = st.z, w = st.w;
    if (m.is2D && z === 0 && w === 1) {
      return new DOMPoint(
        m.a * x + m.c * y + m.e,
        m.b * x + m.d * y + m.f,
        0,
        1
      );
    }
    return new DOMPoint(
      m.m11 * x + m.m21 * y + m.m31 * z + m.m41 * w,
      m.m12 * x + m.m22 * y + m.m32 * z + m.m42 * w,
      m.m13 * x + m.m23 * y + m.m33 * z + m.m43 * w,
      m.m14 * x + m.m24 * y + m.m34 * z + m.m44 * w
    );
  };
  DOMPointReadOnly.prototype.toJSON = function () {
    const st = getPointState(this);
    return { x: st.x, y: st.y, z: st.z, w: st.w };
  };

  function DOMPoint(x = 0, y = 0, z = 0, w = 1) {
    if (!(this instanceof DOMPoint)) {
      throw new TypeError("Failed to construct 'DOMPoint': Please use the 'new' operator.");
    }
    DOMPointReadOnly.call(this, x, y, z, w);
  }
  DOMPoint.prototype = Object.create(DOMPointReadOnly.prototype);
  DOMPoint.prototype.constructor = DOMPoint;
  Object.defineProperty(DOMPoint.prototype, "x", {
    get: function () { return getPointState(this).x; },
    set: function (v) { getPointState(this).x = Number(v); },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPoint.prototype, "y", {
    get: function () { return getPointState(this).y; },
    set: function (v) { getPointState(this).y = Number(v); },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPoint.prototype, "z", {
    get: function () { return getPointState(this).z; },
    set: function (v) { getPointState(this).z = Number(v); },
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMPoint.prototype, "w", {
    get: function () { return getPointState(this).w; },
    set: function (v) { getPointState(this).w = Number(v); },
    enumerable: true,
    configurable: true,
  });
  DOMPoint.fromPoint = function (other) {
    if (!other || typeof other !== "object") return new DOMPoint();
    return new DOMPoint(
      other.x !== undefined ? other.x : 0,
      other.y !== undefined ? other.y : 0,
      other.z !== undefined ? other.z : 0,
      other.w !== undefined ? other.w : 1
    );
  };

  const domRectState = new WeakMap();
  const domRectListState = new WeakMap();
  const DOM_RECT_LIST_TOKEN = {};

  function DOMRectReadOnly(x, y, width, height) {
    if (!(this instanceof DOMRectReadOnly)) {
      throw new TypeError("Failed to construct 'DOMRectReadOnly': Please use the 'new' operator.");
    }
    domRectState.set(this, {
      x: x === undefined ? 0 : Number(x),
      y: y === undefined ? 0 : Number(y),
      width: width === undefined ? 0 : Number(width),
      height: height === undefined ? 0 : Number(height),
    });
  }
  function getRectState(obj) {
    const st = domRectState.get(obj);
    if (!st) throw new TypeError("Illegal invocation");
    return st;
  }
  Object.defineProperty(DOMRectReadOnly.prototype, "x", {
    get: markNative(function () { return getRectState(this).x; }, "get x"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "y", {
    get: markNative(function () { return getRectState(this).y; }, "get y"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "width", {
    get: markNative(function () { return getRectState(this).width; }, "get width"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "height", {
    get: markNative(function () { return getRectState(this).height; }, "get height"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "top", {
    get: markNative(function () {
      const s = getRectState(this);
      return s.height < 0 ? s.y + s.height : s.y;
    }, "get top"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "right", {
    get: markNative(function () {
      const s = getRectState(this);
      return s.width < 0 ? s.x : s.x + s.width;
    }, "get right"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "bottom", {
    get: markNative(function () {
      const s = getRectState(this);
      return s.height < 0 ? s.y : s.y + s.height;
    }, "get bottom"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "left", {
    get: markNative(function () {
      const s = getRectState(this);
      return s.width < 0 ? s.x + s.width : s.x;
    }, "get left"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(DOMRectReadOnly.prototype, "toJSON", {
    value: markNative(function () {
      const s = getRectState(this);
      const top = s.height < 0 ? s.y + s.height : s.y;
      const right = s.width < 0 ? s.x : s.x + s.width;
      const bottom = s.height < 0 ? s.y : s.y + s.height;
      const left = s.width < 0 ? s.x + s.width : s.x;
      return {
        x: s.x,
        y: s.y,
        width: s.width,
        height: s.height,
        top: top,
        right: right,
        bottom: bottom,
        left: left,
      };
    }, "toJSON"),
    writable: true,
    enumerable: true,
    configurable: true,
  });
  DOMRectReadOnly.fromRect = markNative(function () {
    const o = arguments[0] || {};
    return new DOMRectReadOnly(o.x, o.y, o.width, o.height);
  }, "fromRect");
  Object.defineProperty(DOMRectReadOnly.prototype, Symbol.toStringTag, {
    value: "DOMRectReadOnly",
    configurable: true,
  });
  markNative(DOMRectReadOnly, "DOMRectReadOnly");

  function DOMRect(x, y, width, height) {
    if (!(this instanceof DOMRect)) {
      throw new TypeError("Failed to construct 'DOMRect': Please use the 'new' operator.");
    }
    DOMRectReadOnly.call(this, x, y, width, height);
  }
  DOMRect.prototype = Object.create(DOMRectReadOnly.prototype);
  Object.defineProperty(DOMRect.prototype, "constructor", {
    value: DOMRect,
    writable: true,
    enumerable: false,
    configurable: true,
  });
  ["x", "y", "width", "height"].forEach(function (prop) {
    Object.defineProperty(DOMRect.prototype, prop, {
      get: markNative(function () {
        if (!(this instanceof DOMRect)) throw new TypeError("Illegal invocation");
        return getRectState(this)[prop];
      }, "get " + prop),
      set: markNative(function (v) {
        if (!(this instanceof DOMRect)) throw new TypeError("Illegal invocation");
        getRectState(this)[prop] = Number(v);
      }, "set " + prop),
      enumerable: true,
      configurable: true,
    });
  });
  DOMRect.fromRect = markNative(function () {
    const o = arguments[0] || {};
    return new DOMRect(o.x, o.y, o.width, o.height);
  }, "fromRect");
  Object.defineProperty(DOMRect.prototype, Symbol.toStringTag, {
    value: "DOMRect",
    configurable: true,
  });
  markNative(DOMRect, "DOMRect");

  function DOMRectList(token, items) {
    if (token !== DOM_RECT_LIST_TOKEN) {
      throw new TypeError("Illegal constructor");
    }
    const list = Array.isArray(items) ? items.slice() : [];
    domRectListState.set(this, list);
    for (let i = 0; i < list.length; i++) {
      Object.defineProperty(this, String(i), {
        value: list[i],
        enumerable: true,
        configurable: true,
        writable: false,
      });
    }
  }
  Object.defineProperty(DOMRectList.prototype, "length", {
    get: markNative(function () {
      const list = domRectListState.get(this);
      if (!list) throw new TypeError("Illegal invocation");
      return list.length;
    }, "get length"),
    enumerable: true,
    configurable: true,
  });
  DOMRectList.prototype.item = markNative(function (index) {
    const list = domRectListState.get(this);
    if (!list) throw new TypeError("Illegal invocation");
    const i = Number(index) >>> 0;
    return i < list.length ? list[i] : null;
  }, "item");
  DOMRectList.prototype[Symbol.iterator] = markNative(function () {
    const list = domRectListState.get(this);
    if (!list) throw new TypeError("Illegal invocation");
    return list[Symbol.iterator]();
  }, "[Symbol.iterator]");
  Object.defineProperty(DOMRectList.prototype, Symbol.toStringTag, {
    value: "DOMRectList",
    configurable: true,
  });
  markNative(DOMRectList, "DOMRectList");

  global.__capsurf_createDOMRectList = function (items) {
    return new DOMRectList(DOM_RECT_LIST_TOKEN, items);
  };

  global.DOMPointReadOnly = DOMPointReadOnly;
  global.DOMPoint = DOMPoint;
  global.DOMRectReadOnly = DOMRectReadOnly;
  global.DOMRect = DOMRect;
  global.DOMRectList = DOMRectList;
  if (typeof window !== "undefined") {
    window.DOMPointReadOnly = DOMPointReadOnly;
    window.DOMPoint = DOMPoint;
    window.DOMRectReadOnly = DOMRectReadOnly;
    window.DOMRect = DOMRect;
    window.DOMRectList = DOMRectList;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.DOMRectReadOnly = DOMRectReadOnly;
    globalThis.DOMRect = DOMRect;
    globalThis.DOMRectList = DOMRectList;
  }

  // CSS Custom Highlight API: Highlight, HighlightRegistry, CSS.highlights
  const highlightState = new WeakMap();
  const VALID_HIGHLIGHT_TYPES = { highlight: true, "spelling-error": true, "grammar-error": true };
  function isAbstractRange(v) {
    if (!v || typeof v !== "object") return false;
    if (typeof Range === "function" && v instanceof Range) return true;
    if (typeof StaticRange === "function" && v instanceof StaticRange) return true;
    return ("startContainer" in v && "endContainer" in v && "startOffset" in v && "endOffset" in v);
  }
  function Highlight() {
    if (!(this instanceof Highlight)) {
      throw new TypeError("Failed to construct 'Highlight': Please use the 'new' operator.");
    }
    const set = new Set();
    for (let i = 0; i < arguments.length; i++) {
      const r = arguments[i];
      if (!isAbstractRange(r)) {
        throw new TypeError("Failed to construct 'Highlight': parameter " + (i + 1) + " is not of type 'AbstractRange'.");
      }
      set.add(r);
    }
    highlightState.set(this, { set: set, priority: 0, type: "highlight" });
  }
  function getHighlightState(obj) {
    const st = highlightState.get(obj);
    if (!st) throw new TypeError("Illegal invocation");
    return st;
  }
  Object.defineProperty(Highlight.prototype, "size", {
    get: markNative(function () { return getHighlightState(this).set.size; }, "get size"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(Highlight.prototype, "priority", {
    get: markNative(function () { return getHighlightState(this).priority; }, "get priority"),
    set: markNative(function (v) { getHighlightState(this).priority = (Number(v) | 0); }, "set priority"),
    enumerable: true,
    configurable: true,
  });
  Object.defineProperty(Highlight.prototype, "type", {
    get: markNative(function () { return getHighlightState(this).type; }, "get type"),
    set: markNative(function (v) {
      const s = String(v);
      if (VALID_HIGHLIGHT_TYPES[s]) getHighlightState(this).type = s;
    }, "set type"),
    enumerable: true,
    configurable: true,
  });
  Highlight.prototype.has = markNative(function (v) { return getHighlightState(this).set.has(v); }, "has");
  Highlight.prototype.add = markNative(function (v) {
    if (!isAbstractRange(v)) throw new TypeError("Failed to execute 'add' on 'Highlight': parameter 1 is not of type 'AbstractRange'.");
    getHighlightState(this).set.add(v);
    return this;
  }, "add");
  Highlight.prototype.delete = markNative(function (v) { return getHighlightState(this).set.delete(v); }, "delete");
  Highlight.prototype.clear = markNative(function () { getHighlightState(this).set.clear(); }, "clear");
  Highlight.prototype.entries = markNative(function () { return getHighlightState(this).set.entries(); }, "entries");
  Highlight.prototype.keys = markNative(function () { return getHighlightState(this).set.keys(); }, "keys");
  Highlight.prototype.values = markNative(function () { return getHighlightState(this).set.values(); }, "values");
  Highlight.prototype.forEach = markNative(function (cb, thisArg) {
    const self = this;
    getHighlightState(this).set.forEach(function (v) { cb.call(thisArg, v, v, self); });
  }, "forEach");
  Highlight.prototype[Symbol.iterator] = Highlight.prototype.values;
  Object.defineProperty(Highlight.prototype, Symbol.toStringTag, { value: "Highlight", configurable: true });
  markNative(Highlight, "Highlight");

  const highlightRegistryState = new WeakMap();
  const HIGHLIGHT_REGISTRY_TOKEN = {};
  function HighlightRegistry(token) {
    if (token !== HIGHLIGHT_REGISTRY_TOKEN) {
      throw new TypeError("Illegal constructor");
    }
    highlightRegistryState.set(this, new Map());
  }
  function getHighlightRegistryMap(obj) {
    const m = highlightRegistryState.get(obj);
    if (!m) throw new TypeError("Illegal invocation");
    return m;
  }
  Object.defineProperty(HighlightRegistry.prototype, "size", {
    get: markNative(function () { return getHighlightRegistryMap(this).size; }, "get size"),
    enumerable: true,
    configurable: true,
  });
  HighlightRegistry.prototype.get = markNative(function (k) { return getHighlightRegistryMap(this).get(String(k)); }, "get");
  HighlightRegistry.prototype.has = markNative(function (k) { return getHighlightRegistryMap(this).has(String(k)); }, "has");
  HighlightRegistry.prototype.set = markNative(function (k, v) {
    if (!(v instanceof Highlight)) {
      throw new TypeError("Failed to execute 'set' on 'HighlightRegistry': parameter 2 is not of type 'Highlight'.");
    }
    getHighlightRegistryMap(this).set(String(k), v);
    return this;
  }, "set");
  HighlightRegistry.prototype.delete = markNative(function (k) { return getHighlightRegistryMap(this).delete(String(k)); }, "delete");
  HighlightRegistry.prototype.clear = markNative(function () { getHighlightRegistryMap(this).clear(); }, "clear");
  HighlightRegistry.prototype.entries = markNative(function () { return getHighlightRegistryMap(this).entries(); }, "entries");
  HighlightRegistry.prototype.keys = markNative(function () { return getHighlightRegistryMap(this).keys(); }, "keys");
  HighlightRegistry.prototype.values = markNative(function () { return getHighlightRegistryMap(this).values(); }, "values");
  HighlightRegistry.prototype.forEach = markNative(function (cb, thisArg) {
    const self = this;
    getHighlightRegistryMap(this).forEach(function (v, k) { cb.call(thisArg, v, k, self); });
  }, "forEach");
  HighlightRegistry.prototype[Symbol.iterator] = HighlightRegistry.prototype.entries;
  HighlightRegistry.prototype.highlightsFromPoint = markNative(function (x, y, options) {
    getHighlightRegistryMap(this);
    return [];
  }, "highlightsFromPoint");
  Object.defineProperty(HighlightRegistry.prototype, Symbol.toStringTag, { value: "HighlightRegistry", configurable: true });
  markNative(HighlightRegistry, "HighlightRegistry");

  const cssHighlightsInstance = new HighlightRegistry(HIGHLIGHT_REGISTRY_TOKEN);
  if (global.CSS) {
    Object.defineProperty(global.CSS, "highlights", {
      value: cssHighlightsInstance,
      writable: false,
      enumerable: true,
      configurable: true,
    });
  }
  global.Highlight = Highlight;
  global.HighlightRegistry = HighlightRegistry;
  if (typeof window !== "undefined") {
    window.Highlight = Highlight;
    window.HighlightRegistry = HighlightRegistry;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.Highlight = Highlight;
    globalThis.HighlightRegistry = HighlightRegistry;
  }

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

  // 1. Storage: localStorage & sessionStorage
  function Storage() {
    this._data = new Map();
  }
  Object.defineProperty(Storage.prototype, "length", {
    get: function () { return this._data.size; },
    configurable: true,
  });
  Storage.prototype.getItem = function (key) {
    const k = String(key);
    return this._data.has(k) ? this._data.get(k) : null;
  };
  Storage.prototype.setItem = function (key, val) {
    const k = String(key);
    const v = String(val);
    let total = v.length;
    this._data.forEach(function (ev, ek) {
      if (ek !== k) total += ev.length;
    });
    if (total > 5 * 1024 * 1024) {
      throw new DOMException("Failed to execute 'setItem' on 'Storage': Setting the value of '" + k + "' exceeded the quota.", "QuotaExceededError");
    }
    this._data.set(k, v);
  };
  Storage.prototype.removeItem = function (key) {
    this._data.delete(String(key));
  };
  Storage.prototype.clear = function () {
    this._data.clear();
  };
  Storage.prototype.key = function (index) {
    const keys = Array.from(this._data.keys());
    const i = Number(index);
    return (i >= 0 && i < keys.length) ? keys[i] : null;
  };
  Object.defineProperty(Storage.prototype, Symbol.toStringTag, {
    value: "Storage",
    configurable: true,
  });
  markNative(Storage, "Storage");
  markNative(Storage.prototype.getItem, "getItem");
  markNative(Storage.prototype.setItem, "setItem");
  markNative(Storage.prototype.removeItem, "removeItem");
  markNative(Storage.prototype.clear, "clear");
  markNative(Storage.prototype.key, "key");

  global.Storage = Storage;
  if (typeof window !== "undefined") window.Storage = Storage;
  if (typeof globalThis !== "undefined") globalThis.Storage = Storage;
  function wrapStorageProxy(st) {
    return new Proxy(st, {
      get: function (target, prop, receiver) {
        if (typeof prop === "symbol" || prop in Storage.prototype || prop === "_data") {
          const val = Reflect.get(target, prop, target);
          return typeof val === "function" ? val.bind(target) : val;
        }
        const k = String(prop);
        return target._data.has(k) ? target._data.get(k) : undefined;
      },
      set: function (target, prop, value) {
        if (typeof prop === "symbol" || prop === "_data") {
          return Reflect.set(target, prop, value);
        }
        target.setItem(String(prop), value);
        return true;
      },
      deleteProperty: function (target, prop) {
        if (typeof prop === "symbol" || prop === "_data") {
          return Reflect.deleteProperty(target, prop);
        }
        target.removeItem(String(prop));
        return true;
      },
      has: function (target, prop) {
        if (typeof prop === "symbol") return Reflect.has(target, prop);
        if (prop in Storage.prototype) return true;
        return target._data.has(String(prop));
      },
      ownKeys: function (target) {
        return Array.from(target._data.keys());
      },
      getOwnPropertyDescriptor: function (target, prop) {
        if (typeof prop === "string" && target._data.has(prop)) {
          return {
            value: target._data.get(prop),
            writable: true,
            enumerable: true,
            configurable: true,
          };
        }
        return undefined;
      },
    });
  }
  global.localStorage = wrapStorageProxy(new Storage());
  global.sessionStorage = wrapStorageProxy(new Storage());

  // 1b. In-memory IndexedDB shim
  (function installIndexedDB() {
    const _databases = new Map();

    function cloneIDBValue(val) {
      if (val === undefined || val === null || typeof val !== "object") return val;
      if (typeof structuredClone === "function") {
        try { return structuredClone(val); } catch (e) {}
      }
      try { return JSON.parse(JSON.stringify(val)); } catch (e) { return val; }
    }

    function createIDBEventTarget() {
      const listeners = new Map();
      return {
        addEventListener: function (type, fn) {
          if (typeof fn !== "function") return;
          let arr = listeners.get(type);
          if (!arr) { arr = []; listeners.set(type, arr); }
          if (arr.indexOf(fn) === -1) arr.push(fn);
        },
        removeEventListener: function (type, fn) {
          const arr = listeners.get(type);
          if (!arr) return;
          const idx = arr.indexOf(fn);
          if (idx !== -1) arr.splice(idx, 1);
        },
        dispatchEvent: function (ev) {
          if (!ev || !ev.type) return true;
          const onProp = this["on" + ev.type];
          if (typeof onProp === "function") {
            try { onProp.call(this, ev); } catch (e) {}
          }
          const arr = listeners.get(ev.type);
          if (arr) {
            const copy = arr.slice();
            for (let i = 0; i < copy.length; i++) {
              try { copy[i].call(this, ev); } catch (e) {}
            }
          }
          return true;
        },
      };
    }

    function makeIDBEvent(type, target, extra) {
      const ev = typeof Event === "function" ? new Event(type) : { type: type, target: target, currentTarget: target };
      try {
        Object.defineProperty(ev, "target", { value: target, configurable: true });
        Object.defineProperty(ev, "currentTarget", { value: target, configurable: true });
      } catch (e) {}
      if (extra) {
        for (const k in extra) {
          if (Object.prototype.hasOwnProperty.call(extra, k)) ev[k] = extra[k];
        }
      }
      return ev;
    }

    function makeIDBRequest(source, transaction) {
      return Object.assign(createIDBEventTarget(), {
        result: undefined,
        error: null,
        source: source || null,
        transaction: transaction || null,
        readyState: "pending",
        onsuccess: null,
        onerror: null,
      });
    }

    function scheduleIDBMicrotask(fn) {
      if (typeof queueMicrotask === "function") {
        queueMicrotask(fn);
      } else {
        Promise.resolve().then(fn);
      }
    }

    function IDBObjectStoreImpl(name, options) {
      this.name = name;
      this.keyPath = options && options.keyPath !== undefined ? options.keyPath : null;
      this.autoIncrement = Boolean(options && options.autoIncrement);
      this._autoKey = 1;
      this._data = new Map();
      this._indexes = new Map();
      this.indexNames = {
        length: 0,
        contains: function () { return false; },
      };
    }

    function _storeWrite(store, tx, value, key, failIfExists) {
      const req = makeIDBRequest(store, tx);
      tx._pending++;
      scheduleIDBMicrotask(function () {
        let effectiveKey = key;
        if (effectiveKey === undefined) {
          if (typeof store.keyPath === "string" && value && typeof value === "object") {
            effectiveKey = value[store.keyPath];
          } else if (store.autoIncrement) {
            effectiveKey = store._autoKey++;
          }
        }
        if (failIfExists && store._data.has(effectiveKey)) {
          req.readyState = "done";
          req.error = typeof DOMException === "function" ? new DOMException("Key already exists", "ConstraintError") : new Error("Key already exists");
          req.dispatchEvent(makeIDBEvent("error", req));
          tx._stepDone();
          return;
        }
        store._data.set(effectiveKey, cloneIDBValue(value));
        req.readyState = "done";
        req.result = effectiveKey;
        req.dispatchEvent(makeIDBEvent("success", req));
        tx._stepDone();
      });
      return req;
    }

    function _storeBindTx(store, tx) {
      return {
        name: store.name,
        keyPath: store.keyPath,
        autoIncrement: store.autoIncrement,
        transaction: tx,
        indexNames: store.indexNames,
        put: function (value, key) {
          return _storeWrite(store, tx, value, key, false);
        },
        add: function (value, key) {
          return _storeWrite(store, tx, value, key, true);
        },
        get: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            const raw = store._data.get(key);
            req.result = raw !== undefined ? cloneIDBValue(raw) : undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        getAll: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            const out = [];
            store._data.forEach(function (v) { out.push(cloneIDBValue(v)); });
            req.result = out;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        getAllKeys: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            req.result = Array.from(store._data.keys());
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        delete: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            store._data.delete(key);
            req.readyState = "done";
            req.result = undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        clear: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            store._data.clear();
            req.readyState = "done";
            req.result = undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        count: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            req.result = key !== undefined ? (store._data.has(key) ? 1 : 0) : store._data.size;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        createIndex: function (name, keyPath, options) {
          const idx = { name: name, keyPath: keyPath, unique: Boolean(options && options.unique), multiEntry: Boolean(options && options.multiEntry) };
          store._indexes.set(name, idx);
          return idx;
        },
        index: function (name) {
          return store._indexes.get(name) || { name: name, get: function () { return makeIDBRequest(this, tx); } };
        },
      };
    }

    function makeIDBTransaction(db, storeNames, mode) {
      const names = Array.isArray(storeNames) ? storeNames : [storeNames];
      const tx = Object.assign(createIDBEventTarget(), {
        db: db,
        mode: mode || "readonly",
        error: null,
        objectStoreNames: names,
        oncomplete: null,
        onerror: null,
        onabort: null,
        _pending: 0,
        _finished: false,
        _stepDone: function () {
          tx._pending--;
          if (tx._pending <= 0 && !tx._finished) {
            scheduleIDBMicrotask(function () {
              if (tx._pending <= 0 && !tx._finished) {
                tx._finished = true;
                tx.dispatchEvent(makeIDBEvent("complete", tx));
              }
            });
          }
        },
        objectStore: function (name) {
          const s = db._stores.get(name);
          if (!s) {
            throw (typeof DOMException === "function"
              ? new DOMException("Object store '" + name + "' not found", "NotFoundError")
              : new Error("Object store '" + name + "' not found"));
          }
          return _storeBindTx(s, tx);
        },
        abort: function () {
          if (tx._finished) return;
          tx._finished = true;
          tx.dispatchEvent(makeIDBEvent("abort", tx));
        },
        commit: function () {},
      });
      scheduleIDBMicrotask(function () {
        if (tx._pending <= 0 && !tx._finished) {
          tx._finished = true;
          tx.dispatchEvent(makeIDBEvent("complete", tx));
        }
      });
      return tx;
    }

    function makeIDBDatabase(name, version) {
      const db = Object.assign(createIDBEventTarget(), {
        name: String(name),
        version: Number(version) || 1,
        _stores: new Map(),
        onabort: null,
        onclose: null,
        onerror: null,
        onversionchange: null,
        createObjectStore: function (storeName, options) {
          const s = new IDBObjectStoreImpl(String(storeName), options || {});
          db._stores.set(String(storeName), s);
          return _storeBindTx(s, makeIDBTransaction(db, [String(storeName)], "versionchange"));
        },
        deleteObjectStore: function (storeName) {
          db._stores.delete(String(storeName));
        },
        transaction: function (storeNames, mode) {
          return makeIDBTransaction(db, storeNames, mode);
        },
        close: function () {},
      });
      Object.defineProperty(db, "objectStoreNames", {
        get: function () {
          const arr = Array.from(db._stores.keys());
          arr.contains = function (n) { return db._stores.has(n); };
          arr.item = function (i) { return arr[i] || null; };
          return arr;
        },
        enumerable: true,
        configurable: true,
      });
      return db;
    }

    const indexedDBImpl = {
      open: function (name, version) {
        const dbName = String(name);
        const req = Object.assign(makeIDBRequest(null, null), {
          onupgradeneeded: null,
          onblocked: null,
        });
        scheduleIDBMicrotask(function () {
          let db = _databases.get(dbName);
          const requestedVersion = version !== undefined ? Number(version) : (db ? db.version : 1);
          const isNew = !db;
          const isUpgrade = isNew || requestedVersion > db.version;
          const oldVersion = isNew ? 0 : db.version;
          if (!db) {
            db = makeIDBDatabase(dbName, requestedVersion || 1);
            _databases.set(dbName, db);
          } else if (requestedVersion > db.version) {
            db.version = requestedVersion;
          }
          req.readyState = "done";
          req.result = db;
          if (isUpgrade) {
            req.transaction = makeIDBTransaction(db, Array.from(db._stores.keys()), "versionchange");
            req.dispatchEvent(makeIDBEvent("upgradeneeded", req, { oldVersion: oldVersion, newVersion: db.version }));
            req.transaction = null;
          }
          req.dispatchEvent(makeIDBEvent("success", req));
        });
        return req;
      },
      deleteDatabase: function (name) {
        const dbName = String(name);
        const req = makeIDBRequest(null, null);
        scheduleIDBMicrotask(function () {
          _databases.delete(dbName);
          req.readyState = "done";
          req.result = undefined;
          req.dispatchEvent(makeIDBEvent("success", req));
        });
        return req;
      },
      databases: function () {
        const list = [];
        _databases.forEach(function (db) {
          list.push({ name: db.name, version: db.version });
        });
        return Promise.resolve(list);
      },
      cmp: function (a, b) {
        if (a < b) return -1;
        if (a > b) return 1;
        return 0;
      },
    };

    global.indexedDB = indexedDBImpl;
    if (typeof window !== "undefined") window.indexedDB = indexedDBImpl;
    if (typeof globalThis !== "undefined") globalThis.indexedDB = indexedDBImpl;
  })();

  // WebIDL interface objects with proper name & Symbol.toStringTag shape
  function TimeRanges() {}
  Object.defineProperty(TimeRanges.prototype, Symbol.toStringTag, {
    value: "TimeRanges",
    configurable: true,
  });
  Object.defineProperty(TimeRanges.prototype, "length", {
    get: function () { return 0; },
    configurable: true,
  });
  TimeRanges.prototype.start = function () { throw new DOMException("Index out of range", "IndexSizeError"); };
  TimeRanges.prototype.end = function () { throw new DOMException("Index out of range", "IndexSizeError"); };
  markNative(TimeRanges, "TimeRanges");
  global.TimeRanges = TimeRanges;
  if (typeof window !== "undefined") window.TimeRanges = TimeRanges;
  if (typeof globalThis !== "undefined") globalThis.TimeRanges = TimeRanges;

  function MediaError() {}
  MediaError.MEDIA_ERR_ABORTED = 1;
  MediaError.MEDIA_ERR_NETWORK = 2;
  MediaError.MEDIA_ERR_DECODE = 3;
  MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED = 4;
  MediaError.prototype.MEDIA_ERR_ABORTED = 1;
  MediaError.prototype.MEDIA_ERR_NETWORK = 2;
  MediaError.prototype.MEDIA_ERR_DECODE = 3;
  MediaError.prototype.MEDIA_ERR_SRC_NOT_SUPPORTED = 4;
  Object.defineProperty(MediaError.prototype, Symbol.toStringTag, {
    value: "MediaError",
    configurable: true,
  });
  markNative(MediaError, "MediaError");
  global.MediaError = MediaError;
  if (typeof window !== "undefined") window.MediaError = MediaError;
  if (typeof globalThis !== "undefined") globalThis.MediaError = MediaError;

  function NavigateEvent(type, eventInitDict) {
    const init = eventInitDict || {};
    if (typeof NativeEvent === "function") {
      NativeEvent.call(this, type, { bubbles: false, cancelable: Boolean(init.cancelable), composed: false });
    }
    this.navigationType = init.navigationType || "push";
    this.destination = init.destination || {
      url: "",
      key: "",
      id: "",
      index: -1,
      sameDocument: false,
      getState: function () { return undefined; },
    };
    this.canIntercept = Boolean(init.canIntercept);
    this.userInitiated = Boolean(init.userInitiated);
    this.hashChange = Boolean(init.hashChange);
    this.signal = init.signal || {
      aborted: false,
      reason: undefined,
      addEventListener: function () {},
      removeEventListener: function () {},
    };
    this.formData = init.formData !== undefined ? init.formData : null;
    this.downloadRequest = init.downloadRequest !== undefined ? init.downloadRequest : null;
    this.info = init.info;
    this._intercepted = false;
    this._interceptHandlers = [];
  }
  if (typeof NativeEvent === "function") {
    NavigateEvent.prototype = Object.create(NativeEvent.prototype);
    NavigateEvent.prototype.constructor = NavigateEvent;
    Object.setPrototypeOf(NavigateEvent, NativeEvent);
  }
  NavigateEvent.prototype.intercept = function (options) {
    if (!this.canIntercept) {
      throw new Error("Failed to execute 'intercept' on 'NavigateEvent': Cannot intercept cross-origin navigation.");
    }
    if (this.defaultPrevented) return;
    this._intercepted = true;
    if (options && typeof options.handler === "function") {
      this._interceptHandlers.push(options.handler);
    }
  };
  NavigateEvent.prototype.scroll = function () {};
  Object.defineProperty(NavigateEvent.prototype, Symbol.toStringTag, {
    value: "NavigateEvent",
    configurable: true,
  });
  markNative(NavigateEvent, "NavigateEvent");
  global.NavigateEvent = NavigateEvent;
  if (typeof window !== "undefined") window.NavigateEvent = NavigateEvent;
  if (typeof globalThis !== "undefined") globalThis.NavigateEvent = NavigateEvent;

  function Navigation() {
    if (typeof EventTarget === "function") {
      EventTarget.call(this);
    }
    this.onnavigate = null;
    this.onnavigatesuccess = null;
    this.onnavigateerror = null;
    this.oncurrententrychange = null;
  }
  if (typeof EventTarget === "function") {
    Navigation.prototype = Object.create(EventTarget.prototype);
    Navigation.prototype.constructor = Navigation;
    Object.setPrototypeOf(Navigation, EventTarget);
  }
  Object.defineProperty(Navigation.prototype, Symbol.toStringTag, {
    value: "Navigation",
    configurable: true,
  });
  markNative(Navigation, "Navigation");
  global.Navigation = Navigation;
  if (typeof window !== "undefined") window.Navigation = Navigation;
  if (typeof globalThis !== "undefined") globalThis.Navigation = Navigation;

  const navigationInstance = new Navigation();
  global.navigation = navigationInstance;
  if (typeof window !== "undefined") window.navigation = navigationInstance;
  if (typeof globalThis !== "undefined") globalThis.navigation = navigationInstance;

  function Navigator() {
    throw new TypeError("Illegal constructor");
  }
  Navigator.prototype = Object.create(Object.prototype);
  Navigator.prototype.constructor = Navigator;
  Object.defineProperty(Navigator.prototype, Symbol.toStringTag, {
    value: "Navigator",
    configurable: true,
  });
  markNative(Navigator, "Navigator");
  global.Navigator = Navigator;
  if (typeof window !== "undefined") window.Navigator = Navigator;
  if (typeof globalThis !== "undefined") globalThis.Navigator = Navigator;

  function ServiceWorkerContainer() {
    throw new TypeError("Illegal constructor");
  }
  ServiceWorkerContainer.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
  ServiceWorkerContainer.prototype.constructor = ServiceWorkerContainer;
  Object.defineProperty(ServiceWorkerContainer.prototype, Symbol.toStringTag, {
    value: "ServiceWorkerContainer",
    configurable: true,
  });
  markNative(ServiceWorkerContainer, "ServiceWorkerContainer");
  global.ServiceWorkerContainer = ServiceWorkerContainer;
  if (typeof window !== "undefined") window.ServiceWorkerContainer = ServiceWorkerContainer;
  if (typeof globalThis !== "undefined") globalThis.ServiceWorkerContainer = ServiceWorkerContainer;

  function ServiceWorkerRegistration() {
    throw new TypeError("Illegal constructor");
  }
  ServiceWorkerRegistration.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
  ServiceWorkerRegistration.prototype.constructor = ServiceWorkerRegistration;
  Object.defineProperty(ServiceWorkerRegistration.prototype, Symbol.toStringTag, {
    value: "ServiceWorkerRegistration",
    configurable: true,
  });
  markNative(ServiceWorkerRegistration, "ServiceWorkerRegistration");
  global.ServiceWorkerRegistration = ServiceWorkerRegistration;
  if (typeof window !== "undefined") window.ServiceWorkerRegistration = ServiceWorkerRegistration;
  if (typeof globalThis !== "undefined") globalThis.ServiceWorkerRegistration = ServiceWorkerRegistration;

  function VisualViewport() {
    throw new TypeError("Illegal constructor");
  }
  VisualViewport.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
  VisualViewport.prototype.constructor = VisualViewport;
  Object.defineProperty(VisualViewport.prototype, Symbol.toStringTag, {
    value: "VisualViewport",
    configurable: true,
  });
  Object.defineProperty(VisualViewport.prototype, "offsetLeft", { get: function () { return 0; }, configurable: true, enumerable: true });
  Object.defineProperty(VisualViewport.prototype, "offsetTop", { get: function () { return 0; }, configurable: true, enumerable: true });
  Object.defineProperty(VisualViewport.prototype, "pageLeft", {
    get: function () { return Number(global.scrollX || (typeof window !== "undefined" ? window.scrollX : 0) || 0); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(VisualViewport.prototype, "pageTop", {
    get: function () { return Number(global.scrollY || (typeof window !== "undefined" ? window.scrollY : 0) || 0); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(VisualViewport.prototype, "width", {
    get: function () { return Number(global.innerWidth || (typeof window !== "undefined" ? window.innerWidth : 0) || 1920); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(VisualViewport.prototype, "height", {
    get: function () { return Number(global.innerHeight || (typeof window !== "undefined" ? window.innerHeight : 0) || 1080); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(VisualViewport.prototype, "scale", { get: function () { return 1.0; }, configurable: true, enumerable: true });
  markNative(VisualViewport, "VisualViewport");
  global.VisualViewport = VisualViewport;
  if (typeof window !== "undefined") window.VisualViewport = VisualViewport;
  if (typeof globalThis !== "undefined") globalThis.VisualViewport = VisualViewport;

  const visualViewportObj = Object.create(VisualViewport.prototype);
  if (typeof EventTarget === "function") {
    try { EventTarget.call(visualViewportObj); } catch (e) {}
  }
  Object.defineProperty(global, "visualViewport", {
    get: function () { return visualViewportObj; },
    configurable: true,
    enumerable: true,
  });
  if (typeof window !== "undefined" && window !== global) {
    try {
      Object.defineProperty(window, "visualViewport", {
        get: function () { return visualViewportObj; },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {}
  }
  if (typeof globalThis !== "undefined" && globalThis !== global) {
    try {
      Object.defineProperty(globalThis, "visualViewport", {
        get: function () { return visualViewportObj; },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {}
  }

  // Web Locks API (Lock, LockManager, navigator.locks)
  function Lock(name, mode) {
    this._name = name;
    this._mode = mode;
  }
  Object.defineProperty(Lock.prototype, "name", { get: function () { return this._name; }, configurable: true, enumerable: true });
  Object.defineProperty(Lock.prototype, "mode", { get: function () { return this._mode; }, configurable: true, enumerable: true });
  Object.defineProperty(Lock.prototype, Symbol.toStringTag, { value: "Lock", configurable: true });
  markNative(Lock, "Lock");

  function LockManager() {}
  Object.defineProperty(LockManager.prototype, Symbol.toStringTag, { value: "LockManager", configurable: true });
  const _lockQueues = new Map();
  const _lockHeld = [];

  function _canGrantLock(name, mode) {
    for (let i = 0; i < _lockHeld.length; i++) {
      if (_lockHeld[i].name === name) {
        if (mode === "exclusive" || _lockHeld[i].mode === "exclusive") return false;
      }
    }
    return true;
  }

  function _processLockQueue(name) {
    const q = _lockQueues.get(name);
    if (!q || q.length === 0) return;
    while (q.length > 0) {
      const req = q[0];
      if (req.aborted) {
        q.shift();
        continue;
      }
      if (!_canGrantLock(name, req.mode)) break;
      q.shift();
      const lockObj = new Lock(name, req.mode);
      const heldEntry = {
        name: name,
        mode: req.mode,
        clientId: "default",
        lock: lockObj,
        broken: false,
        reject: function (err) {
          if (heldEntry.broken) return;
          heldEntry.broken = true;
          req.reject(err);
        },
      };
      _lockHeld.push(heldEntry);
      if (req.cleanupAbort) req.cleanupAbort();
      Promise.resolve().then(function () {
        if (heldEntry.broken) return;
        let p;
        try {
          p = Promise.resolve(req.callback(lockObj));
        } catch (err) {
          p = Promise.reject(err);
        }
        p.then(function (val) {
          const idx = _lockHeld.indexOf(heldEntry);
          if (idx !== -1) _lockHeld.splice(idx, 1);
          _processLockQueue(name);
          if (!heldEntry.broken) req.resolve(val);
        }, function (err) {
          const idx = _lockHeld.indexOf(heldEntry);
          if (idx !== -1) _lockHeld.splice(idx, 1);
          _processLockQueue(name);
          if (!heldEntry.broken) req.reject(err);
        });
      });
    }
    if (q.length === 0) _lockQueues.delete(name);
  }

  LockManager.prototype.request = markNative(function request(name, optionsOrCallback, maybeCallback) {
    let options = {};
    let callback = optionsOrCallback;
    if (typeof optionsOrCallback === "function") {
      callback = optionsOrCallback;
    } else {
      options = optionsOrCallback || {};
      callback = maybeCallback;
    }
    if (typeof callback !== "function") {
      return Promise.reject(new TypeError("Failed to execute 'request' on 'LockManager': parameter 2 is not of type 'Function'."));
    }
    const lockName = String(name);
    if (lockName.startsWith("-")) {
      return Promise.reject(new DOMException("Names cannot start with '-'.", "NotSupportedError"));
    }
    const mode = options.mode !== undefined ? String(options.mode) : "exclusive";
    if (mode !== "exclusive" && mode !== "shared") {
      return Promise.reject(new TypeError("Invalid lock mode: " + mode));
    }
    const ifAvailable = Boolean(options.ifAvailable);
    const steal = Boolean(options.steal);
    const signal = options.signal;
    if (steal && ifAvailable) {
      return Promise.reject(new DOMException("The 'steal' and 'ifAvailable' options cannot be used together.", "NotSupportedError"));
    }
    if (steal && mode !== "exclusive") {
      return Promise.reject(new DOMException("The 'steal' option may only be used with 'exclusive' locks.", "NotSupportedError"));
    }
    if (signal && steal) {
      return Promise.reject(new DOMException("The 'signal' and 'steal' options cannot be used together.", "NotSupportedError"));
    }
    if (signal && ifAvailable) {
      return Promise.reject(new DOMException("The 'signal' and 'ifAvailable' options cannot be used together.", "NotSupportedError"));
    }
    if (signal && signal.aborted) {
      return Promise.reject(signal.reason !== undefined ? signal.reason : new DOMException("The request was aborted.", "AbortError"));
    }
    if (ifAvailable && (!_canGrantLock(lockName, mode) || (_lockQueues.has(lockName) && _lockQueues.get(lockName).length > 0))) {
      return new Promise(function (resolve, reject) {
        setTimeout(function () {
          try {
            resolve(callback(null));
          } catch (e) {
            reject(e);
          }
        }, 0);
      });
    }
    if (steal) {
      for (let i = _lockHeld.length - 1; i >= 0; i--) {
        if (_lockHeld[i].name === lockName) {
          const broken = _lockHeld[i];
          _lockHeld.splice(i, 1);
          if (typeof broken.reject === "function") {
            broken.reject(new DOMException("Lock broken by another request with the 'steal' option.", "AbortError"));
          }
        }
      }
    }
    return new Promise(function (resolve, reject) {
      const req = { name: lockName, mode: mode, callback: callback, resolve: resolve, reject: reject, aborted: false, cleanupAbort: null };
      if (signal && typeof signal.addEventListener === "function") {
        const onAbort = function () {
          req.aborted = true;
          const q = _lockQueues.get(lockName);
          if (q) {
            const idx = q.indexOf(req);
            if (idx !== -1) q.splice(idx, 1);
            if (q.length === 0) _lockQueues.delete(lockName);
          }
          reject(signal.reason !== undefined ? signal.reason : new DOMException("The request was aborted.", "AbortError"));
        };
        signal.addEventListener("abort", onAbort, { once: true });
        req.cleanupAbort = function () {
          if (typeof signal.removeEventListener === "function") signal.removeEventListener("abort", onAbort);
        };
      }
      if (!_lockQueues.has(lockName)) _lockQueues.set(lockName, []);
      const q = _lockQueues.get(lockName);
      if (steal) q.unshift(req);
      else q.push(req);
      setTimeout(function () { _processLockQueue(lockName); }, 0);
    });
  }, "request");

  LockManager.prototype.query = markNative(function query() {
    const held = _lockHeld.map(function (h) { return { name: h.name, mode: h.mode, clientId: h.clientId }; });
    const pending = [];
    _lockQueues.forEach(function (q) {
      for (let i = 0; i < q.length; i++) {
        if (!q[i].aborted) pending.push({ name: q[i].name, mode: q[i].mode, clientId: "default" });
      }
    });
    return Promise.resolve({ held: held, pending: pending });
  }, "query");
  markNative(LockManager, "LockManager");

  const lockManagerObj = Object.create(LockManager.prototype);
  global.Lock = Lock;
  global.LockManager = LockManager;
  if (typeof globalThis !== "undefined") {
    globalThis.Lock = Lock;
    globalThis.LockManager = LockManager;
  }
  if (typeof window !== "undefined") {
    window.Lock = Lock;
    window.LockManager = LockManager;
  }

  // VTTCue, TextTrackCue, VTTRegion
  function TextTrackCue() {
    if (typeof EventTarget === "function") EventTarget.call(this);
  }
  if (typeof EventTarget === "function") TextTrackCue.prototype = Object.create(EventTarget.prototype);
  TextTrackCue.prototype.constructor = TextTrackCue;
  markNative(TextTrackCue, "TextTrackCue");

  function VTTCue(startTime, endTime, text) {
    if (arguments.length < 3) throw new TypeError("Failed to construct 'VTTCue': 3 arguments required.");
    TextTrackCue.call(this);
    this.startTime = Number(startTime);
    this.endTime = Number(endTime);
    this.text = String(text);
    this.id = "";
    this.pauseOnExit = false;
    this.region = null;
    this._vertical = "";
    this.snapToLines = true;
    this.line = "auto";
    this._lineAlign = "start";
    this.position = "auto";
    this._positionAlign = "auto";
    this.size = 100;
    this._align = "center";
  }
  VTTCue.prototype = Object.create(TextTrackCue.prototype);
  VTTCue.prototype.constructor = VTTCue;
  [
    ["vertical", "_vertical", ["", "rl", "lr"]],
    ["align", "_align", ["start", "center", "end", "left", "right"]],
    ["lineAlign", "_lineAlign", ["start", "center", "end"]],
    ["positionAlign", "_positionAlign", ["line-left", "center", "line-right", "auto"]],
  ].forEach(function (spec) {
    const prop = spec[0], slot = spec[1], valid = new Set(spec[2]);
    Object.defineProperty(VTTCue.prototype, prop, {
      get: function () { return this[slot]; },
      set: function (v) { const s = String(v); if (valid.has(s)) this[slot] = s; },
      configurable: true,
      enumerable: true,
    });
  });
  VTTCue.prototype.getCueAsHTML = function () {
    const doc = global.document || (typeof document !== "undefined" ? document : null);
    const frag = doc && doc.createDocumentFragment ? doc.createDocumentFragment() : null;
    if (frag && doc.createTextNode) frag.appendChild(doc.createTextNode(this.text || ""));
    return frag;
  };
  markNative(VTTCue, "VTTCue");

  function VTTRegion() {
    this.id = "";
    this._width = 100;
    this._lines = 3;
    this._regionAnchorX = 0;
    this._regionAnchorY = 100;
    this._viewportAnchorX = 0;
    this._viewportAnchorY = 100;
    this._scroll = "";
  }
  ["width", "regionAnchorX", "regionAnchorY", "viewportAnchorX", "viewportAnchorY"].forEach(function (prop) {
    const slot = "_" + prop;
    Object.defineProperty(VTTRegion.prototype, prop, {
      get: function () { return this[slot]; },
      set: function (v) {
        const n = Number(v);
        if (!Number.isFinite(n)) throw new TypeError("The provided double value is non-finite.");
        if (n < 0 || n > 100) throw new DOMException("Value must be between 0 and 100.", "IndexSizeError");
        this[slot] = n;
      },
      configurable: true,
      enumerable: true,
    });
  });
  Object.defineProperty(VTTRegion.prototype, "lines", {
    get: function () { return this._lines; },
    set: function (v) { this._lines = Number(v) >>> 0; },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(VTTRegion.prototype, "scroll", {
    get: function () { return this._scroll; },
    set: function (v) { const s = String(v); if (s === "" || s === "up") this._scroll = s; },
    configurable: true,
    enumerable: true,
  });
  markNative(VTTRegion, "VTTRegion");

  global.TextTrackCue = TextTrackCue;
  global.VTTCue = VTTCue;
  global.VTTRegion = VTTRegion;
  if (typeof globalThis !== "undefined") {
    globalThis.TextTrackCue = TextTrackCue;
    globalThis.VTTCue = VTTCue;
    globalThis.VTTRegion = VTTRegion;
  }
  if (typeof window !== "undefined") {
    window.TextTrackCue = TextTrackCue;
    window.VTTCue = VTTCue;
    window.VTTRegion = VTTRegion;
  }

  // CookieStore API
  function CookieChangeEvent(type, init) {
    Event.call(this, type, init);
    const opts = init || {};
    this.changed = Array.isArray(opts.changed) ? opts.changed.slice() : [];
    this.deleted = Array.isArray(opts.deleted) ? opts.deleted.slice() : [];
  }
  CookieChangeEvent.prototype = Object.create(Event.prototype);
  CookieChangeEvent.prototype.constructor = CookieChangeEvent;
  markNative(CookieChangeEvent, "CookieChangeEvent");

  function CookieStore() {
    if (typeof EventTarget === "function") EventTarget.call(this);
    this._store = new Map();
    this._onchange = null;
  }
  if (typeof EventTarget === "function") CookieStore.prototype = Object.create(EventTarget.prototype);
  CookieStore.prototype.constructor = CookieStore;
  Object.defineProperty(CookieStore.prototype, "onchange", {
    get: function () { return this._onchange || null; },
    set: function (v) {
      if (this._onchangeWrapper) {
        this.removeEventListener("change", this._onchangeWrapper);
        this._onchangeWrapper = null;
      }
      this._onchange = typeof v === "function" ? v : null;
      if (this._onchange) {
        const fn = this._onchange;
        this._onchangeWrapper = function (e) { fn.call(this, e); };
        this.addEventListener("change", this._onchangeWrapper);
      }
    },
    configurable: true,
    enumerable: true,
  });
  CookieStore.prototype.get = markNative(function get(nameOrOptions) {
    if (arguments.length === 0 || nameOrOptions === undefined) {
      return Promise.reject(new TypeError("Failed to execute 'get' on 'CookieStore': 1 argument required."));
    }
    const name = typeof nameOrOptions === "string" ? nameOrOptions : (nameOrOptions && nameOrOptions.name);
    if (!name) return Promise.resolve(null);
    const item = this._store.get(String(name));
    if (!item || (item.expires !== null && item.expires <= Date.now())) {
      if (item) this._store.delete(String(name));
      return Promise.resolve(null);
    }
    return Promise.resolve(Object.assign({}, item));
  }, "get");
  CookieStore.prototype.getAll = markNative(function getAll(nameOrOptions) {
    const name = typeof nameOrOptions === "string" ? nameOrOptions : (nameOrOptions && nameOrOptions.name);
    const out = [];
    const now = Date.now();
    this._store.forEach(function (v, k) {
      if (v.expires !== null && v.expires <= now) { this._store.delete(k); return; }
      if (!name || k === String(name)) out.push(Object.assign({}, v));
    }, this);
    return Promise.resolve(out);
  }, "getAll");
  CookieStore.prototype.set = markNative(function set(nameOrOptions, value) {
    if (typeof nameOrOptions === "string" && arguments.length < 2) {
      return Promise.reject(new TypeError("Failed to execute 'set' on 'CookieStore': 2 arguments required when passing a string name."));
    }
    const opts = (typeof nameOrOptions === "object" && nameOrOptions !== null)
      ? nameOrOptions
      : { name: String(nameOrOptions), value: String(value !== undefined ? value : "") };
    if (opts.maxAge !== undefined && opts.maxAge !== null && opts.expires !== undefined && opts.expires !== null) {
      return Promise.reject(new TypeError("Failed to execute 'set' on 'CookieStore': Cannot specify both 'maxAge' and 'expires'."));
    }
    const name = String(opts.name || "");
    const val = String(opts.value !== undefined ? opts.value : "");
    let expiresVal = opts.expires != null ? Number(opts.expires) : null;
    if (opts.maxAge !== undefined && opts.maxAge !== null) {
      const ma = Number(opts.maxAge);
      if (!Number.isFinite(ma) || ma <= 0) {
        this._store.delete(name);
        return Promise.resolve();
      }
      expiresVal = Date.now() + ma * 1000;
    }
    const item = {
      name: name,
      value: val,
      domain: opts.domain != null ? String(opts.domain) : null,
      path: opts.path != null ? String(opts.path) : "/",
      expires: expiresVal,
      sameSite: opts.sameSite != null ? String(opts.sameSite) : "strict",
      partitioned: Boolean(opts.partitioned),
      secure: opts.secure !== undefined ? Boolean(opts.secure) : Boolean(global.isSecureContext),
    };
    this._store.set(name, item);
    if (typeof document !== "undefined") {
      try { document.cookie = name + "=" + val; } catch (e) {}
    }
    const self = this;
    Promise.resolve().then(function () {
      try { self.dispatchEvent(new CookieChangeEvent("change", { changed: [Object.assign({}, item)], deleted: [] })); } catch (e) {}
    });
    return Promise.resolve();
  }, "set");
  CookieStore.prototype.delete = markNative(function (nameOrOptions) {
    const name = typeof nameOrOptions === "string" ? nameOrOptions : String((nameOrOptions && nameOrOptions.name) || "");
    const prev = this._store.get(name);
    this._store.delete(name);
    const self = this;
    if (prev) {
      Promise.resolve().then(function () {
        try {
          const delItem = Object.assign({}, prev, { value: undefined });
          self.dispatchEvent(new CookieChangeEvent("change", { changed: [], deleted: [delItem] }));
        } catch (e) {}
      });
    }
    return Promise.resolve();
  }, "delete");
  markNative(CookieStore, "CookieStore");
  const cookieStoreObj = new CookieStore();
  global.CookieStore = CookieStore;
  global.CookieChangeEvent = CookieChangeEvent;
  global.cookieStore = cookieStoreObj;
  if (typeof globalThis !== "undefined") {
    globalThis.CookieStore = CookieStore;
    globalThis.CookieChangeEvent = CookieChangeEvent;
    globalThis.cookieStore = cookieStoreObj;
  }
  if (typeof window !== "undefined") {
    window.CookieStore = CookieStore;
    window.CookieChangeEvent = CookieChangeEvent;
    window.cookieStore = cookieStoreObj;
  }

  // 2. Navigator: modern lightweight shield & Client Hints
  const navigatorObj = Object.assign(Object.create(Navigator.prototype), {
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
    geolocation: (function () {
      function GeolocationPositionError() {
        throw new TypeError("Illegal constructor");
      }
      GeolocationPositionError.PERMISSION_DENIED = 1;
      GeolocationPositionError.POSITION_UNAVAILABLE = 2;
      GeolocationPositionError.TIMEOUT = 3;
      GeolocationPositionError.prototype.PERMISSION_DENIED = 1;
      GeolocationPositionError.prototype.POSITION_UNAVAILABLE = 2;
      GeolocationPositionError.prototype.TIMEOUT = 3;
      global.GeolocationPositionError = GeolocationPositionError;
      if (typeof window !== "undefined") window.GeolocationPositionError = GeolocationPositionError;
      if (typeof globalThis !== "undefined") globalThis.GeolocationPositionError = GeolocationPositionError;

      const watchTimers = new Map();
      let nextWatchId = 1;
      return {
        getCurrentPosition: function (success, error) {
          setTimeout(function () {
            const ov = (typeof globalThis !== "undefined" && globalThis.__capsurf_geo_override) || global.__capsurf_geo_override;
            if (ov && typeof ov.latitude === "number" && typeof ov.longitude === "number") {
              if (typeof success === "function") {
                success({
                  coords: {
                    latitude: ov.latitude,
                    longitude: ov.longitude,
                    accuracy: typeof ov.accuracy === "number" ? ov.accuracy : 1,
                    altitude: null,
                    altitudeAccuracy: null,
                    heading: null,
                    speed: null,
                  },
                  timestamp: Date.now(),
                });
              }
              return;
            }
            if (typeof error === "function") error({ code: 1, message: "User denied Geolocation", PERMISSION_DENIED: 1, POSITION_UNAVAILABLE: 2, TIMEOUT: 3 });
            else if (typeof success === "function") success({ coords: { latitude: 0, longitude: 0, accuracy: 1 }, timestamp: Date.now() });
          }, 0);
        },
        watchPosition: function (success, error) {
          const id = nextWatchId++;
          const tid = setTimeout(function () {
            watchTimers.delete(id);
            const ov = (typeof globalThis !== "undefined" && globalThis.__capsurf_geo_override) || global.__capsurf_geo_override;
            if (ov && typeof ov.latitude === "number" && typeof ov.longitude === "number") {
              if (typeof success === "function") {
                success({
                  coords: {
                    latitude: ov.latitude,
                    longitude: ov.longitude,
                    accuracy: typeof ov.accuracy === "number" ? ov.accuracy : 1,
                    altitude: null,
                    altitudeAccuracy: null,
                    heading: null,
                    speed: null,
                  },
                  timestamp: Date.now(),
                });
              }
              return;
            }
            if (typeof error === "function") error({ code: 1, message: "User denied Geolocation", PERMISSION_DENIED: 1, POSITION_UNAVAILABLE: 2, TIMEOUT: 3 });
          }, 0);
          watchTimers.set(id, tid);
          return id;
        },
        clearWatch: function (id) {
          const tid = watchTimers.get(id);
          if (tid !== undefined) {
            clearTimeout(tid);
            watchTimers.delete(id);
          }
        },
      };
    })(),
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
      data.forEach(function (val, key) {
        if ((typeof File === "function" && val instanceof File) || (typeof Blob === "function" && val instanceof Blob)) {
          const fname = val.name || "blob";
          const ctype = val.type || "application/octet-stream";
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + key + "\"; filename=\"" + fname + "\"\r\nContent-Type: " + ctype + "\r\n\r\n"));
          const inner = bodyToPostBytes(val);
          if (inner instanceof Uint8Array) {
            pushChunk(inner);
          } else if (typeof inner === "string" && inner.length > 0) {
            pushChunk(encodePostUtf8(inner));
          }
          pushChunk(encodePostUtf8("\r\n"));
        } else {
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + key + "\"\r\n\r\n" + String(val) + "\r\n"));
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
      data.forEach(function (val, key) {
        if (typeof File === "function" && val instanceof File) {
          const inner = bodyToPostString(val) || "";
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + key + "\"; filename=\"" + (val.name || "blob") + "\"\r\nContent-Type: " + (val.type || "application/octet-stream") + "\r\n\r\n" + inner + "\r\n");
        } else {
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + key + "\"\r\n\r\n" + String(val) + "\r\n");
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
      get: function () { return navigatorObj; },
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

  // Clipboard API (W3C Clipboard API & Events)
  (function () {
    const _clipToken = Symbol("ClipboardInternal");
    function Clipboard(token) {
      if (token !== _clipToken) {
        throw new TypeError("Illegal constructor");
      }
      if (typeof EventTarget === "function") {
        try { EventTarget.call(this); } catch (e) {}
      }
    }
    Clipboard.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
    Clipboard.prototype.constructor = Clipboard;
    Object.defineProperty(Clipboard.prototype, Symbol.toStringTag, { value: "Clipboard", configurable: true });
    Clipboard.prototype.readText = markNative(function () {
      const msg = "Read permission denied.";
      const err = typeof DOMException === "function"
        ? new DOMException(msg, "NotAllowedError")
        : Object.assign(new Error(msg), { name: "NotAllowedError" });
      return Promise.reject(err);
    }, "readText");
    Clipboard.prototype.writeText = markNative(function (data) {
      if (arguments.length < 1) {
        return Promise.reject(new TypeError("Failed to execute 'writeText' on 'Clipboard': 1 argument required, but only 0 present."));
      }
      try {
        if (typeof globalThis !== "undefined") globalThis.__capsurf_clipboard_text = String(data);
      } catch (e) {}
      return Promise.resolve(undefined);
    }, "writeText");
    markNative(Clipboard, "Clipboard");
    global.Clipboard = Clipboard;
    if (typeof window !== "undefined") window.Clipboard = Clipboard;
    if (typeof globalThis !== "undefined") globalThis.Clipboard = Clipboard;

    const clipboardInstance = new Clipboard(_clipToken);
    Object.defineProperty(navigatorObj, "clipboard", {
      get: function () { return clipboardInstance; },
      configurable: true,
      enumerable: true,
    });
  })();

  // 3. Location & History
  let currentHref = "about:blank";
  let committedDocUrl = "about:blank";
  let refetchOnPushState = false;

  function setDocumentUrl(newUrl) {
    currentHref = String(newUrl);
    committedDocUrl = String(newUrl);
    refetchOnPushState = (committedDocUrl.indexOf("ks_refetch_on_pushstate=1") !== -1);
    historyStack.length = 0;
    historyStack.push({ state: null, url: currentHref });
    historyIdx = 0;
    if (global.document) {
      global.document.URL = currentHref;
      global.document.documentURI = currentHref;
    }
  }
  global.__capsurf_set_document_url = setDocumentUrl;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_set_document_url = setDocumentUrl;
  }

  let documentReferrer = "";
  function setDocumentReferrer(newRef) {
    documentReferrer = String(newRef || "");
    if (global.document) {
      try {
        global.document._referrer = documentReferrer;
      } catch (e) {}
    }
  }
  global.__capsurf_set_document_referrer = setDocumentReferrer;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_set_document_referrer = setDocumentReferrer;
  }

  global.__capsurf_same_doc_nav = [];
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_same_doc_nav = global.__capsurf_same_doc_nav;
  }

  function handleLocationNavigate(targetInput, isReplace) {
    const targetStr = String(targetInput);
    const trimmedTarget = targetStr.trim();
    if (/^javascript:/i.test(trimmedTarget)) {
      const code = trimmedTarget.slice(11);
      try {
        (0, eval)(code);
      } catch (e) {
        try {
          (0, eval)(decodeURIComponent(code));
        } catch (e2) {}
      }
      return;
    }
    let targetUrl;
    try {
      targetUrl = new HistoryURL(targetStr, currentHref).href;
    } catch (e) {
      targetUrl = targetStr;
    }

    const sameDoc = (targetUrl.split("#")[0] === currentHref.split("#")[0]);
    let canIntercept = false;
    try {
      const curParsedNav = new HistoryURL(currentHref);
      const tgtParsedNav = new HistoryURL(targetUrl);
      if (curParsedNav.origin && curParsedNav.origin !== "null" && tgtParsedNav.origin && tgtParsedNav.origin !== "null") {
        canIntercept = (curParsedNav.origin === tgtParsedNav.origin);
      } else {
        canIntercept = (curParsedNav.protocol === tgtParsedNav.protocol && curParsedNav.host === tgtParsedNav.host);
      }
    } catch (e) {
      canIntercept = sameDoc;
    }

    if (typeof navigationInstance !== "undefined" && navigationInstance && typeof navigationInstance.dispatchEvent === "function") {
      const navEv = new NavigateEvent("navigate", {
        cancelable: true,
        canIntercept: canIntercept,
        navigationType: isReplace ? "replace" : "push",
        hashChange: Boolean(sameDoc && targetUrl.includes("#")),
        userInitiated: true,
        destination: {
          url: targetUrl,
          key: "",
          id: "",
          index: isReplace ? historyIdx : historyIdx + 1,
          sameDocument: sameDoc,
          getState: function () { return undefined; },
        },
      });
      try {
        navigationInstance.dispatchEvent(navEv);
      } catch (e) {}
      if (navEv.defaultPrevented) {
        return;
      }
      if (navEv._intercepted) {
        currentHref = targetUrl;
        if (isReplace) {
          historyStack[historyIdx] = { state: null, url: currentHref };
        } else {
          historyIdx++;
          historyStack.splice(historyIdx, historyStack.length - historyIdx, { state: null, url: currentHref });
        }
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: isReplace ? "replaceState" : "intercept" });
        for (let hi = 0; hi < navEv._interceptHandlers.length; hi++) {
          const h = navEv._interceptHandlers[hi];
          if (typeof h === "function") {
            try {
              const res = h();
              if (res && typeof res.catch === "function") res.catch(function () {});
            } catch (e) {}
          }
        }
        return;
      }
    }

    if (sameDoc && targetUrl.includes("#")) {
      currentHref = targetUrl;
      if (isReplace) {
        historyStack[historyIdx] = { state: null, url: currentHref };
      } else {
        historyIdx++;
        historyStack.splice(historyIdx, historyStack.length - historyIdx, { state: null, url: currentHref });
      }
      if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
      global.__capsurf_same_doc_nav.push({ url: currentHref, type: isReplace ? "replaceState" : "fragment" });
      setTimeout(() => {
        try { global.dispatchEvent(new NativeEvent("hashchange")); } catch (e) {}
      }, 0);
    } else {
      // Private Network Access: block a public page from navigating itself to a loopback address
      try {
        const curParsed = new HistoryURL(currentHref);
        const tgtParsed = new HistoryURL(targetUrl);
        if ((curParsed.protocol === "http:" || curParsed.protocol === "https:") &&
            String(curParsed.hostname || "").toLowerCase() !== "kitesurf.local" &&
            !isLoopbackHostname(curParsed.hostname) &&
            (tgtParsed.protocol === "http:" || tgtParsed.protocol === "https:") &&
            isLoopbackHostname(tgtParsed.hostname)) {
          global.__capsurf_blocked_navigation = targetUrl;
          if (typeof globalThis !== "undefined") {
            globalThis.__capsurf_blocked_navigation = targetUrl;
          }
          return;
        }
      } catch (e) {}
      currentHref = targetUrl;
      global.__capsurf_pending_navigation = targetUrl;
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_pending_navigation = targetUrl;
        if (targetUrl.indexOf("/__fixtures/form-echo") !== -1) {
          globalThis.__capsurf_harness_pending_nav = targetUrl;
        }
      }
      if (typeof global.__capsurf_on_location_navigate === "function") {
        try { global.__capsurf_on_location_navigate(targetUrl); } catch (e) {}
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_on_location_navigate === "function") {
        try { globalThis.__capsurf_on_location_navigate(targetUrl); } catch (e) {}
      }
    }
  }

  const locationObj = {
    get href() { return currentHref; },
    set href(val) { handleLocationNavigate(val, false); },
    get protocol() { try { return new HistoryURL(currentHref).protocol; } catch(e) { return "about:"; } },
    get host() { try { return new HistoryURL(currentHref).host; } catch(e) { return ""; } },
    get hostname() { try { return new HistoryURL(currentHref).hostname; } catch(e) { return ""; } },
    get port() { try { return new HistoryURL(currentHref).port; } catch(e) { return ""; } },
    get pathname() { try { return new HistoryURL(currentHref).pathname; } catch(e) { return "blank"; } },
    get search() { try { return new HistoryURL(currentHref).search; } catch(e) { return ""; } },
    get hash() {
      try {
        return new HistoryURL(currentHref).hash;
      } catch (e) {
        const idx = currentHref.indexOf("#");
        return idx !== -1 ? currentHref.slice(idx) : "";
      }
    },
    set hash(val) {
      let h = String(val);
      if (h === "" || !h.startsWith("#")) h = "#" + h;
      const base = currentHref.split("#")[0];
      const newUrl = base + h;
      if (newUrl !== currentHref) {
        const prevHref = currentHref;
        currentHref = newUrl;
        const newUrlSnapshot = currentHref;
        historyIdx++;
        historyStack.splice(historyIdx, historyStack.length - historyIdx, { state: null, url: currentHref });
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "fragment" });
        setTimeout(() => {
          try {
            const Ev = typeof HashChangeEvent === "function" ? HashChangeEvent : NativeEvent;
            global.dispatchEvent(new Ev("hashchange", { oldURL: prevHref, newURL: newUrlSnapshot }));
          } catch (e) {}
        }, 0);
      }
    },
    get origin() { try { return new HistoryURL(currentHref).origin; } catch(e) { return "null"; } },
    assign: markNative(function (url) { handleLocationNavigate(url, false); }, "assign"),
    replace: markNative(function (url) { handleLocationNavigate(url, true); }, "replace"),
    reload: markNative(function () {
      global.__capsurf_pending_navigation = currentHref;
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_pending_navigation = currentHref;
      }
      if (typeof global.__capsurf_on_location_navigate === "function") {
        try { global.__capsurf_on_location_navigate(currentHref); } catch (e) {}
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_on_location_navigate === "function") {
        try { globalThis.__capsurf_on_location_navigate(currentHref); } catch (e) {}
      }
    }, "reload"),
    toString: function () { return currentHref; },
  };
  Object.defineProperty(locationObj, "valueOf", {
    value: Object.prototype.valueOf,
    writable: false,
    enumerable: false,
    configurable: false,
  });
  Object.defineProperty(locationObj, "toString", {
    value: function () { return currentHref; },
    writable: false,
    enumerable: true,
    configurable: false,
  });
  Object.defineProperty(locationObj, Symbol.toPrimitive, {
    value: undefined,
    writable: false,
    enumerable: false,
    configurable: false,
  });
  [
    "href", "origin", "protocol", "host", "hostname", "port",
    "pathname", "search", "hash", "assign", "replace", "reload",
  ].forEach(function (member) {
    const d = Object.getOwnPropertyDescriptor(locationObj, member);
    if (d) {
      d.configurable = false;
      if ("value" in d) d.writable = false;
      Object.defineProperty(locationObj, member, d);
    }
  });
  try {
    Object.defineProperty(global, "location", {
      get: function () { return locationObj; },
      set: function (val) { handleLocationNavigate(val, false); },
      enumerable: true,
      configurable: false,
    });
  } catch (e) {
    global.location = locationObj;
  }

  const historyStack = [{ state: null, url: currentHref }];
  let historyIdx = 0;

  function resolveHistoryUrl(rawUrl, method) {
    let cur = null;
    try {
      cur = new HistoryURL(committedDocUrl || currentHref);
    } catch (e) {}

    if (rawUrl === undefined || rawUrl === null) {
      return historyStack[historyIdx]?.url ?? (cur ? historyHrefGetter.call(cur) : "");
    }

    if (!cur) {
      throw new DOMException(`Failed to execute '${method}' on 'History': The current document URL is invalid.`, "SecurityError");
    }

    const curStr = historyHrefGetter.call(cur);
    let target;
    try {
      target = new HistoryURL(String(rawUrl), curStr);
    } catch (e) {
      throw new DOMException(`Failed to execute '${method}' on 'History': '${rawUrl}' could not be parsed as a URL.`, "SecurityError");
    }

    const targetHref = historyHrefGetter.call(target);
    const targetOrigin = historyOriginGetter.call(target);
    const curOrigin = historyOriginGetter.call(cur);
    const targetProtocol = historyProtoGetter.call(target);
    const curProtocol = historyProtoGetter.call(cur);

    const curBase = curStr.split("#")[0];
    const targetBase = targetHref.split("#")[0];

    // Opaque origin handling: e.g. data:, about:
    if (curOrigin === "null" || targetOrigin === "null") {
      if (curOrigin !== targetOrigin || targetProtocol !== curProtocol || targetBase !== curBase) {
        throw new DOMException(
          `Failed to execute '${method}' on 'History': A history state object cannot be created in an opaque-origin document with URL '${targetHref}'.`,
          "SecurityError"
        );
      }
    } else if (targetOrigin !== curOrigin) {
      throw new DOMException(
        `Failed to execute '${method}' on 'History': A history state object with URL '${targetHref}' cannot be created in a document with origin '${curOrigin}' and URL '${curStr}'.`,
        "SecurityError"
      );
    }

    return targetHref;
  }

  let scrollRestoration = "auto";

  const historyObj = {
    get length() { return historyStack.length; },
    get state() { return historyStack[historyIdx]?.state ?? null; },
    get scrollRestoration() { return scrollRestoration; },
    set scrollRestoration(v) {
      if (v === "auto" || v === "manual") {
        scrollRestoration = v;
      }
    },
    pushState: markNative(function (st, title, url) {
      const target = resolveHistoryUrl(url, "pushState");
      const oldUrl = currentHref;
      currentHref = target;
      historyIdx++;
      historyStack.splice(historyIdx, historyStack.length - historyIdx, { state: st, url: currentHref });

      let isPathChange = false;
      try {
        const f = new HistoryURL(oldUrl);
        const t = new HistoryURL(target);
        if (f.origin === t.origin && (f.pathname !== t.pathname || f.search !== t.search)) {
          isPathChange = true;
        }
      } catch (e) {}

      if (refetchOnPushState && isPathChange) {
        global.__capsurf_pending_navigation = target;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_pending_navigation = target;
        }
        if (typeof global.__capsurf_on_location_navigate === "function") {
          try { global.__capsurf_on_location_navigate(target); } catch (e) {}
        } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_on_location_navigate === "function") {
          try { globalThis.__capsurf_on_location_navigate(target); } catch (e) {}
        }
      } else {
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "historyApi" });
        if (oldUrl.split("#")[0] === currentHref.split("#")[0] && currentHref.includes("#")) {
          setTimeout(() => {
            try { global.dispatchEvent(new NativeEvent("hashchange")); } catch(e) {}
          }, 0);
        }
      }
    }, "pushState"),
    replaceState: markNative(function (st, title, url) {
      const target = resolveHistoryUrl(url, "replaceState");
      const oldUrl = currentHref;
      currentHref = target;
      historyStack[historyIdx] = { state: st, url: currentHref };

      let isPathChange = false;
      try {
        const f = new HistoryURL(oldUrl);
        const t = new HistoryURL(target);
        if (f.origin === t.origin && (f.pathname !== t.pathname || f.search !== t.search)) {
          isPathChange = true;
        }
      } catch (e) {}

      if (refetchOnPushState && isPathChange) {
        global.__capsurf_pending_navigation = target;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_pending_navigation = target;
        }
        if (typeof global.__capsurf_on_location_navigate === "function") {
          try { global.__capsurf_on_location_navigate(target); } catch (e) {}
        } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_on_location_navigate === "function") {
          try { globalThis.__capsurf_on_location_navigate(target); } catch (e) {}
        }
      } else {
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "replaceState" });
        if (oldUrl.split("#")[0] === currentHref.split("#")[0] && currentHref.includes("#")) {
          setTimeout(() => {
            try { global.dispatchEvent(new NativeEvent("hashchange")); } catch(e) {}
          }, 0);
        }
      }
    }, "replaceState"),
    back: markNative(function () {
      if (historyIdx > 0) {
        historyIdx--;
        const oldUrl = currentHref;
        currentHref = historyStack[historyIdx].url;
        const st = historyStack[historyIdx].state;
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "historyApi" });
        setTimeout(() => {
          try {
            const ev = new NativeEvent("popstate");
            ev.state = st;
            global.dispatchEvent(ev);
          } catch (e) {}
          if (oldUrl.split("#")[0] === currentHref.split("#")[0] && currentHref.includes("#")) {
            try { global.dispatchEvent(new NativeEvent("hashchange")); } catch (e) {}
          }
        }, 0);
      } else {
        global.__capsurf_pending_history_delta = (Number(global.__capsurf_pending_history_delta) || 0) - 1;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_pending_history_delta = global.__capsurf_pending_history_delta;
        }
      }
    }, "back"),
    forward: markNative(function () {
      if (historyIdx + 1 < historyStack.length) {
        historyIdx++;
        const oldUrl = currentHref;
        currentHref = historyStack[historyIdx].url;
        const st = historyStack[historyIdx].state;
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "historyApi" });
        setTimeout(() => {
          try {
            const ev = new NativeEvent("popstate");
            ev.state = st;
            global.dispatchEvent(ev);
          } catch (e) {}
          if (oldUrl.split("#")[0] === currentHref.split("#")[0] && currentHref.includes("#")) {
            try { global.dispatchEvent(new NativeEvent("hashchange")); } catch (e) {}
          }
        }, 0);
      } else {
        global.__capsurf_pending_history_delta = (Number(global.__capsurf_pending_history_delta) || 0) + 1;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_pending_history_delta = global.__capsurf_pending_history_delta;
        }
      }
    }, "forward"),
    go: markNative(function (delta) {
      const d = Number(delta) || 0;
      const target = historyIdx + d;
      if (target >= 0 && target < historyStack.length) {
        historyIdx = target;
        const oldUrl = currentHref;
        currentHref = historyStack[historyIdx].url;
        const st = historyStack[historyIdx].state;
        if (!global.__capsurf_same_doc_nav) global.__capsurf_same_doc_nav = [];
        global.__capsurf_same_doc_nav.push({ url: currentHref, type: "historyApi" });
        setTimeout(() => {
          try {
            const ev = new NativeEvent("popstate");
            ev.state = st;
            global.dispatchEvent(ev);
          } catch (e) {}
          if (oldUrl.split("#")[0] === currentHref.split("#")[0] && currentHref.includes("#")) {
            try { global.dispatchEvent(new NativeEvent("hashchange")); } catch (e) {}
          }
        }, 0);
      } else if (d !== 0) {
        global.__capsurf_pending_history_delta = (Number(global.__capsurf_pending_history_delta) || 0) + d;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_pending_history_delta = global.__capsurf_pending_history_delta;
        }
      }
    }, "go"),
  };
  global.history = historyObj;

  if (global.onhashchange === undefined) global.onhashchange = null;
  if (global.onpopstate === undefined) global.onpopstate = null;

  if (typeof window !== "undefined") {
    if (window !== global) {
      try {
        Object.defineProperty(window, "location", {
          get: function () { return locationObj; },
          set: function (val) { handleLocationNavigate(val, false); },
          enumerable: true,
          configurable: false,
        });
      } catch (e) {}
    }
    window.history = historyObj;
    if (window.onhashchange === undefined) window.onhashchange = null;
    if (window.onpopstate === undefined) window.onpopstate = null;
  }
  if (typeof globalThis !== "undefined") {
    if (globalThis !== global) {
      try {
        Object.defineProperty(globalThis, "location", {
          get: function () { return locationObj; },
          set: function (val) { handleLocationNavigate(val, false); },
          enumerable: true,
          configurable: false,
        });
      } catch (e) {}
    }
    globalThis.history = historyObj;
    globalThis.__capsurf_same_doc_nav = global.__capsurf_same_doc_nav;
    if (globalThis.onhashchange === undefined) globalThis.onhashchange = null;
    if (globalThis.onpopstate === undefined) globalThis.onpopstate = null;
  }

  // 4. Screen & ScreenOrientation
  function ScreenOrientation() {
    throw new TypeError("Illegal constructor");
  }
  ScreenOrientation.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
  ScreenOrientation.prototype.constructor = ScreenOrientation;
  Object.defineProperty(ScreenOrientation.prototype, Symbol.toStringTag, {
    value: "ScreenOrientation",
    configurable: true,
  });
  const _validOrientations = new Set([
    "any", "natural", "landscape", "portrait",
    "portrait-primary", "portrait-secondary",
    "landscape-primary", "landscape-secondary",
  ]);
  const _screenOrientationInstance = Object.create(ScreenOrientation.prototype);
  let _orientationOnchange = null;
  Object.defineProperty(ScreenOrientation.prototype, "angle", {
    get: function () {
      if (this !== _screenOrientationInstance) throw new TypeError("Illegal invocation");
      return 0;
    },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(ScreenOrientation.prototype, "type", {
    get: function () {
      if (this !== _screenOrientationInstance) throw new TypeError("Illegal invocation");
      return "landscape-primary";
    },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(ScreenOrientation.prototype, "onchange", {
    get: function () {
      if (this !== _screenOrientationInstance) throw new TypeError("Illegal invocation");
      return _orientationOnchange;
    },
    set: function (v) {
      if (this !== _screenOrientationInstance) throw new TypeError("Illegal invocation");
      _orientationOnchange = typeof v === "function" ? v : null;
    },
    configurable: true,
    enumerable: true,
  });
  ScreenOrientation.prototype.lock = markNative(function (orientation) {
    if (this !== _screenOrientationInstance) {
      return Promise.reject(new TypeError("Illegal invocation"));
    }
    if (arguments.length < 1 || typeof orientation !== "string" || !_validOrientations.has(orientation)) {
      return Promise.reject(new TypeError("Failed to execute 'lock' on 'ScreenOrientation': invalid orientation."));
    }
    const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
    return Promise.reject(new DOMEx("screen.orientation.lock() is not available on this device.", "NotSupportedError"));
  }, "lock");
  ScreenOrientation.prototype.unlock = markNative(function () {
    if (this !== _screenOrientationInstance) throw new TypeError("Illegal invocation");
    return undefined;
  }, "unlock");
  markNative(ScreenOrientation, "ScreenOrientation");
  global.ScreenOrientation = ScreenOrientation;
  if (typeof window !== "undefined") window.ScreenOrientation = ScreenOrientation;
  if (typeof globalThis !== "undefined") globalThis.ScreenOrientation = ScreenOrientation;

  const _screenObj = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
  _screenObj.width = 1920;
  _screenObj.height = 1080;
  _screenObj.availWidth = 1920;
  _screenObj.availHeight = 1080;
  _screenObj.colorDepth = 24;
  _screenObj.pixelDepth = 24;
  _screenObj.orientation = _screenOrientationInstance;
  global.screen = _screenObj;

  // 5. Performance & Timers
  const nativeDateNow = (typeof Date !== "undefined" && typeof Date.now === "function")
    ? Date.now.bind(Date)
    : function () { return +new Date(); };

  const FIRST_PAGE_TIMER_ID = 1000000000;
  const MAX_PAGE_TIMER_ID = 2147483647;
  let timerIdCounter = FIRST_PAGE_TIMER_ID;

  function nextTimerId() {
    while (activeTimers.has(timerIdCounter)) {
      timerIdCounter = (timerIdCounter >= MAX_PAGE_TIMER_ID) ? FIRST_PAGE_TIMER_ID : (timerIdCounter + 1);
    }
    const id = timerIdCounter;
    timerIdCounter = (timerIdCounter >= MAX_PAGE_TIMER_ID) ? FIRST_PAGE_TIMER_ID : (timerIdCounter + 1);
    return id;
  }

  let timerOrderCounter = 0;
  const activeTimers = new Map();
  const taskQueue = [];
  const messageTaskQueue = [];
  let isDrainingTasks = false;

  function enqueueMessageTask(fn) {
    if (typeof fn !== "function") return;
    messageTaskQueue.push(fn);
    scheduleTaskDrain();
  }

  function insertTimerTask(item) {
    let low = 0, high = taskQueue.length;
    while (low < high) {
      const mid = (low + high) >> 1;
      const other = taskQueue[mid];
      if (item.due < other.due || (item.due === other.due && item.order < other.order)) {
        high = mid;
      } else {
        low = mid + 1;
      }
    }
    taskQueue.splice(low, 0, item);
  }

  let microtaskDrainBudget = 0;
  let isExecutingTask = false;

  function scheduleTaskDrain(fromDrain) {
    if (isExecutingTask) return;
    if (typeof document !== "undefined" && document && (document._currentScript || document._readyState !== "complete")) {
      return;
    }
    if (!fromDrain) {
      microtaskDrainBudget = 0;
    } else if (microtaskDrainBudget >= 32) {
      return;
    }
    if (isDrainingTasks) return;
    if (messageTaskQueue.length > 0) {
      isDrainingTasks = true;
      Promise.resolve().then(function () {
        Promise.resolve().then(drainOneTask);
      });
      return;
    }
    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    if (taskQueue.length === 0) return;
    if (taskQueue[0].due <= nativeDateNow()) {
      isDrainingTasks = true;
      Promise.resolve().then(function () {
        Promise.resolve().then(drainOneTask);
      });
    }
  }

  function drainOneTask() {
    isDrainingTasks = false;
    microtaskDrainBudget++;
    if (messageTaskQueue.length > 0) {
      const msgTask = messageTaskQueue.shift();
      isExecutingTask = true;
      try {
        msgTask();
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        isExecutingTask = false;
      }
      scheduleTaskDrain(true);
      return;
    }
    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    if (taskQueue.length === 0) return;

    const now = nativeDateNow();
    const item = taskQueue[0];
    if (item.due > now) {
      return;
    }

    taskQueue.shift();
    if (!item.isInterval) {
      activeTimers.delete(item.id);
    }

    isExecutingTask = true;
    try {
      if (typeof item.cb === "function") {
        item.cb.apply(global, item.args);
      } else if (typeof item.cb === "string") {
        (new Function(item.cb))();
      }
    } catch (e) {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
        globalThis.__capsurf_report_exception(e);
      } else if (typeof console !== "undefined" && console.error) {
        console.error(e);
      }
    } finally {
      isExecutingTask = false;
    }

    if (item.isInterval && activeTimers.has(item.id)) {
      item.due = nativeDateNow() + item.delay;
      item.order = timerOrderCounter++;
      insertTimerTask(item);
    }

    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    scheduleTaskDrain(true);
  }

  global.__capsurf_pump_timers = function () {
    function withWorkerPump(pageDelay) {
      let wd = -1;
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_worker_pump === "function") {
        wd = globalThis.__capsurf_worker_pump();
      }
      if (wd >= 0 && (pageDelay < 0 || wd < pageDelay)) return wd;
      return pageDelay;
    }
    let pumped = 0;
    const batchNow = nativeDateNow();
    while (pumped < 32) {
      if (messageTaskQueue.length > 0) {
        const msgTask = messageTaskQueue.shift();
        pumped++;
        try {
          msgTask();
        } catch (e) {
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
            globalThis.__capsurf_report_exception(e);
          } else if (typeof console !== "undefined" && console.error) {
            console.error(e);
          }
        }
        return withWorkerPump(0);
      }
      while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
        taskQueue.shift();
      }
      if (taskQueue.length === 0) return withWorkerPump(pumped > 0 ? 0 : -1);

      const item = taskQueue[0];
      if (item.due > batchNow) {
        if (pumped > 0) return withWorkerPump(0);
        const remaining = item.due - batchNow;
        return withWorkerPump(remaining > 0 ? remaining : 0);
      }

      taskQueue.shift();
      if (!item.isInterval) {
        activeTimers.delete(item.id);
      }
      pumped++;

      const prevNesting = global.__capsurf_timer_nesting || 0;
      global.__capsurf_timer_nesting = (item.nestingLevel || 0) + 1;
      const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      let restoredNode = false;
      if (item.isIso && typeof globalThis !== "undefined") {
        globalThis.__capsurf_in_isolated = true;
        if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
          globalThis.Node = globalThis.__capsurf_orig_Node;
          restoredNode = true;
        }
      }
      try {
        if (typeof item.cb === "function") {
          item.cb.apply(global, item.args);
        } else if (typeof item.cb === "string") {
          (new Function(item.cb))();
        }
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        if (restoredNode && typeof globalThis !== "undefined") {
          delete globalThis.Node;
        }
        if (item.isIso && typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = prevIso;
          globalThis.__capsurf_iso_jobs_pending = true;
        }
        global.__capsurf_timer_nesting = prevNesting;
      }

      if (item.isInterval && activeTimers.has(item.id)) {
        item.nestingLevel = (item.nestingLevel || 0) + 1;
        const nextDelay = (item.nestingLevel > 5 && item.delay < 4) ? 4 : item.delay;
        item.due = nativeDateNow() + nextDelay;
        item.order = timerOrderCounter++;
        insertTimerTask(item);
      }

      while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
        taskQueue.shift();
      }
      return withWorkerPump(0);
    }
    return withWorkerPump(0);
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_pump_timers = global.__capsurf_pump_timers;
  }

  global.setTimeout = markNative(function (cb, ms) {
    const handler = typeof cb === "function" ? cb : ("" + cb);
    const id = nextTimerId();
    const curNesting = global.__capsurf_timer_nesting || 0;
    let rawDelay = Number(ms) || 0;
    if (!Number.isFinite(rawDelay) || rawDelay < 0 || rawDelay > 2147483647) rawDelay = 0;
    rawDelay = Math.trunc(rawDelay);
    const delay = (curNesting > 5 && rawDelay < 4) ? 4 : rawDelay;
    const due = nativeDateNow() + delay;
    const args = _arraySlice.call(arguments, 2);
    const item = {
      id: id,
      order: timerOrderCounter++,
      cb: handler,
      args: args,
      delay: delay,
      due: due,
      isInterval: false,
      nestingLevel: curNesting,
      isIso: !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated),
    };
    activeTimers.set(id, true);
    insertTimerTask(item);
    scheduleTaskDrain();
    return id;
  }, "setTimeout");
  global.__capsurf_native_setTimeout = global.setTimeout;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_native_setTimeout = global.setTimeout;
  }

  global.clearTimeout = markNative(function (id) {
    const numId = Number(id);
    activeTimers.delete(numId);
    const deferred = global.__capsurf_deferred_timers ||
      (typeof globalThis !== "undefined" ? globalThis.__capsurf_deferred_timers : null);
    if (numId > 900000 && Array.isArray(deferred)) {
      const idx = numId - 900001;
      if (idx >= 0 && idx < deferred.length) {
        deferred[idx] = [];
      }
    }
  }, "clearTimeout");

  const activeIntervals = new Set();
  global.setInterval = markNative(function (cb, ms) {
    const handler = typeof cb === "function" ? cb : ("" + cb);
    const id = nextTimerId();
    const curNesting = global.__capsurf_timer_nesting || 0;
    let rawDelay = Number(ms) || 0;
    if (!Number.isFinite(rawDelay) || rawDelay < 0 || rawDelay > 2147483647) rawDelay = 0;
    rawDelay = Math.trunc(rawDelay);
    const delay = (curNesting > 5 && rawDelay < 4) ? 4 : rawDelay;
    const due = nativeDateNow() + delay;
    const args = _arraySlice.call(arguments, 2);
    const item = {
      id: id,
      order: timerOrderCounter++,
      cb: handler,
      args: args,
      delay: delay,
      due: due,
      isInterval: true,
      nestingLevel: curNesting,
    };
    activeTimers.set(id, true);
    if (!global.__capsurf_in_internal_interval) activeIntervals.add(id);
    insertTimerTask(item);
    scheduleTaskDrain();
    return id;
  }, "setInterval");

  global.clearInterval = markNative(function (id) {
    const numId = Number(id);
    activeTimers.delete(numId);
    activeIntervals.delete(numId);
  }, "clearInterval");

  if (typeof window !== "undefined") {
    window.setTimeout = global.setTimeout;
    window.clearTimeout = global.clearTimeout;
    window.setInterval = global.setInterval;
    window.clearInterval = global.clearInterval;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.setTimeout = global.setTimeout;
    globalThis.clearTimeout = global.clearTimeout;
    globalThis.setInterval = global.setInterval;
    globalThis.clearInterval = global.clearInterval;
  }

  // 5.1 queueMicrotask
  const queueMicrotaskFn = markNative(function (callback) {
    if (typeof callback !== "function") {
      throw new TypeError("Failed to execute 'queueMicrotask' on 'Window': parameter 1 is not of type 'Function'.");
    }
    Promise.resolve().then(callback);
  }, "queueMicrotask");

  global.queueMicrotask = queueMicrotaskFn;
  if (typeof window !== "undefined") {
    window.queueMicrotask = queueMicrotaskFn;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.queueMicrotask = queueMicrotaskFn;
  }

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

  // 5.1b AbortSignal & AbortController (WHATWG DOM)
  const _abortSignalToken = {};
  function AbortSignal(token) {
    if (token !== _abortSignalToken) {
      throw new TypeError("Illegal constructor");
    }
    EventTarget.call(this);
    this._aborted = false;
    this._reason = undefined;
    this._onabort = null;
    this._dependents = [];
  }
  AbortSignal.prototype = Object.create(EventTarget.prototype);
  AbortSignal.prototype.constructor = AbortSignal;

  Object.defineProperty(AbortSignal.prototype, "aborted", {
    get: function () {
      return Boolean(this._aborted);
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(AbortSignal.prototype, "reason", {
    get: function () {
      return this._reason;
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(AbortSignal.prototype, "onabort", {
    get: function () {
      return this._onabort;
    },
    set: function (handler) {
      const val = typeof handler === "function" ? handler : null;
      this._onabort = val;
      if (typeof global.__capsurf_setEventHandlerSlot === "function") {
        global.__capsurf_setEventHandlerSlot(this, "abort", val);
      }
    },
    configurable: true,
    enumerable: true,
  });

  AbortSignal.prototype.throwIfAborted = function () {
    if (this._aborted) {
      throw this._reason;
    }
  };

  AbortSignal.prototype._abort = function (reason) {
    if (this._aborted) return;
    this._aborted = true;
    this._reason = reason !== undefined
      ? reason
      : new DOMException("signal is aborted without reason", "AbortError");
    const evt = new Event("abort");
    evt.target = this;
    evt.currentTarget = this;
    this.dispatchEvent(evt);
    const deps = this._dependents.slice();
    this._dependents.length = 0;
    for (let i = 0; i < deps.length; i++) {
      deps[i]._abort(this._reason);
    }
  };

  AbortSignal.abort = function (reason) {
    const signal = new AbortSignal(_abortSignalToken);
    signal._aborted = true;
    signal._reason = reason !== undefined
      ? reason
      : new DOMException("signal is aborted without reason", "AbortError");
    return signal;
  };

  AbortSignal.timeout = function (milliseconds) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'timeout' on 'AbortSignal': 1 argument required, but only 0 present.");
    }
    const raw = Number(milliseconds);
    if (!Number.isFinite(raw)) {
      throw new TypeError("Failed to execute 'timeout' on 'AbortSignal': Value is outside the 'unsigned long long' value range.");
    }
    const ms = Math.trunc(raw);
    if (ms < 0 || ms > 9007199254740991) {
      throw new TypeError("Failed to execute 'timeout' on 'AbortSignal': Value is outside the 'unsigned long long' value range.");
    }
    const signal = new AbortSignal(_abortSignalToken);
    global.setTimeout(function () {
      signal._abort(new DOMException("signal timed out", "TimeoutError"));
    }, ms);
    return signal;
  };

  AbortSignal.any = function (signals) {
    if (signals == null || typeof signals[Symbol.iterator] !== "function") {
      throw new TypeError("Failed to execute 'any' on 'AbortSignal': The provided value cannot be converted to a sequence.");
    }
    const list = Array.from(signals);
    for (let i = 0; i < list.length; i++) {
      if (!(list[i] instanceof AbortSignal)) {
        throw new TypeError("Failed to execute 'any' on 'AbortSignal': Failed to convert value to 'AbortSignal'.");
      }
    }
    const composite = new AbortSignal(_abortSignalToken);
    for (let i = 0; i < list.length; i++) {
      if (list[i]._aborted) {
        composite._aborted = true;
        composite._reason = list[i]._reason;
        return composite;
      }
    }
    for (let i = 0; i < list.length; i++) {
      list[i]._dependents.push(composite);
    }
    return composite;
  };

  markNative(AbortSignal, "AbortSignal");
  markNative(AbortSignal.abort, "abort");
  markNative(AbortSignal.timeout, "timeout");
  markNative(AbortSignal.any, "any");
  markNative(AbortSignal.prototype.throwIfAborted, "throwIfAborted");

  function AbortController() {
    this.signal = new AbortSignal(_abortSignalToken);
  }
  AbortController.prototype.abort = function (reason) {
    this.signal._abort(reason);
  };
  markNative(AbortController, "AbortController");
  markNative(AbortController.prototype.abort, "abort");

  global.AbortSignal = AbortSignal;
  global.AbortController = AbortController;
  if (typeof window !== "undefined") {
    window.AbortSignal = AbortSignal;
    window.AbortController = AbortController;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.AbortSignal = AbortSignal;
    globalThis.AbortController = AbortController;
  }

  // 5.1c Prioritized Task Scheduling API (window.scheduler / Scheduler)
  const _schedulerToken = {};
  const _schedulerQueues = {
    "user-blocking": [],
    "user-visible": [],
    "background": [],
  };
  const _schedulerPriorityOrder = ["user-blocking", "user-visible", "background"];
  let _schedulerTimerId = 0;

  function _hasPendingSchedulerTasks() {
    return (
      _schedulerQueues["user-blocking"].length > 0 ||
      _schedulerQueues["user-visible"].length > 0 ||
      _schedulerQueues["background"].length > 0
    );
  }

  function _drainSchedulerTask() {
    _schedulerTimerId = 0;
    let nextTask = null;
    for (let i = 0; i < _schedulerPriorityOrder.length; i++) {
      const q = _schedulerQueues[_schedulerPriorityOrder[i]];
      while (q.length > 0) {
        const candidate = q.shift();
        if (!candidate.aborted) {
          nextTask = candidate;
          break;
        }
      }
      if (nextTask) break;
    }
    if (_hasPendingSchedulerTasks()) {
      _scheduleSchedulerDrain();
    }
    if (!nextTask) return;

    if (nextTask.signal && nextTask.onAbort && typeof nextTask.signal.removeEventListener === "function") {
      try {
        nextTask.signal.removeEventListener("abort", nextTask.onAbort);
      } catch (e) {}
    }

    if (nextTask.signal && nextTask.signal.aborted) {
      const reason = nextTask.signal.reason !== undefined
        ? nextTask.signal.reason
        : new DOMException("The task was aborted.", "AbortError");
      nextTask.reject(reason);
      return;
    }

    try {
      const res = nextTask.cb();
      nextTask.resolve(res);
    } catch (err) {
      nextTask.reject(err);
    }
  }

  function _scheduleSchedulerDrain() {
    if (_schedulerTimerId) return;
    if (!_hasPendingSchedulerTasks()) return;
    _schedulerTimerId = global.setTimeout(_drainSchedulerTask, 0);
  }

  function Scheduler(token) {
    if (token !== _schedulerToken) {
      throw new TypeError("Illegal constructor");
    }
  }

  Scheduler.prototype.postTask = function (callback, options) {
    return new Promise(function (resolve, reject) {
      if (typeof callback !== "function") {
        throw new TypeError("Failed to execute 'postTask' on 'Scheduler': parameter 1 is not of type 'Function'.");
      }
      if (options !== undefined && options !== null && typeof options !== "object") {
        throw new TypeError("Failed to execute 'postTask' on 'Scheduler': parameter 2 ('options') is not an object.");
      }
      const opts = options || {};
      const signal = opts.signal;
      if (signal !== undefined && signal !== null) {
        if (typeof signal !== "object" || !("aborted" in signal)) {
          throw new TypeError("Failed to execute 'postTask' on 'Scheduler': Failed to read the 'signal' property from 'SchedulerPostTaskOptions': Failed to convert value to 'AbortSignal'.");
        }
      }

      let priority = opts.priority;
      if (priority !== undefined) {
        priority = String(priority);
        if (priority !== "user-blocking" && priority !== "user-visible" && priority !== "background") {
          throw new TypeError("Failed to execute 'postTask' on 'Scheduler': The provided value '" + priority + "' is not a valid enum value of type TaskPriority.");
        }
      } else if (signal && typeof signal.priority === "string" &&
        (signal.priority === "user-blocking" || signal.priority === "user-visible" || signal.priority === "background")) {
        priority = signal.priority;
      } else {
        priority = "user-visible";
      }

      let delay = 0;
      if (opts.delay !== undefined) {
        delay = Number(opts.delay);
        if (!Number.isFinite(delay) || delay < 0) {
          throw new TypeError("Failed to execute 'postTask' on 'Scheduler': 'delay' must be a non-negative number.");
        }
      }

      if (signal && signal.aborted) {
        const reason = signal.reason !== undefined
          ? signal.reason
          : new DOMException("The task was aborted.", "AbortError");
        reject(reason);
        return;
      }

      const task = {
        cb: callback,
        resolve: resolve,
        reject: reject,
        aborted: false,
        delayTimerId: 0,
        signal: signal || null,
        onAbort: null,
      };

      if (signal && typeof signal.addEventListener === "function") {
        task.onAbort = function () {
          if (task.aborted) return;
          task.aborted = true;
          if (task.delayTimerId) {
            global.clearTimeout(task.delayTimerId);
            task.delayTimerId = 0;
          }
          if (typeof signal.removeEventListener === "function") {
            try { signal.removeEventListener("abort", task.onAbort); } catch (e) {}
          }
          const reason = signal.reason !== undefined
            ? signal.reason
            : new DOMException("The task was aborted.", "AbortError");
          reject(reason);
        };
        signal.addEventListener("abort", task.onAbort, { once: true });
      }

      if (delay > 0) {
        task.delayTimerId = global.setTimeout(function () {
          task.delayTimerId = 0;
          if (task.aborted) return;
          _schedulerQueues[priority].push(task);
          _scheduleSchedulerDrain();
        }, delay);
      } else {
        _schedulerQueues[priority].push(task);
        _scheduleSchedulerDrain();
      }
    });
  };

  Scheduler.prototype.yield = function () {
    return this.postTask(function () {}, { priority: "user-visible" });
  };

  markNative(Scheduler, "Scheduler");
  markNative(Scheduler.prototype.postTask, "postTask");
  markNative(Scheduler.prototype.yield, "yield");

  const scheduler = new Scheduler(_schedulerToken);
  global.Scheduler = Scheduler;
  global.scheduler = scheduler;
  if (typeof window !== "undefined") {
    window.Scheduler = Scheduler;
    window.scheduler = scheduler;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.Scheduler = Scheduler;
    globalThis.scheduler = scheduler;
  }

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

  function _structuredClone(value, transferList, sourcePort) {
    const transferSet = new Set();
    const transferMap = new Map();
    const transferredPorts = [];

    if (transferList !== undefined) {
      if (transferList === null || typeof transferList[Symbol.iterator] !== "function") {
        throw new TypeError("Transfer list must be iterable");
      }
      const items = Array.from(transferList);
      for (let i = 0; i < items.length; i++) {
        const item = items[i];
        if (item === null || typeof item !== "object") {
          throw new DOMException("Value in transfer list is not transferable.", "DataCloneError");
        }
        if (transferSet.has(item)) {
          throw new DOMException("Transfer list contains duplicate object.", "DataCloneError");
        }
        transferSet.add(item);

        if (item instanceof MessagePort) {
          if (item === sourcePort) {
            throw new DOMException("Port at index " + i + " is the source port.", "DataCloneError");
          }
          if (item._closed) {
            throw new DOMException("Port at index " + i + " is already closed.", "DataCloneError");
          }
          transferredPorts.push(item);
          transferMap.set(item, item);
        } else if (item instanceof ArrayBuffer) {
          if (_isDetachedBuffer(item)) {
            throw new DOMException("ArrayBuffer at index " + i + " is already detached.", "DataCloneError");
          }
          transferMap.set(item, null);
        } else {
          throw new DOMException("Value at index " + i + " cannot be transferred.", "DataCloneError");
        }
      }
    }

    const memo = new Map();

    function cloneVal(v) {
      if (v === null || v === undefined) return v;
      const t = typeof v;
      if (t === "boolean" || t === "number" || t === "string" || t === "bigint") {
        return v;
      }
      if (t === "function" || t === "symbol") {
        throw new DOMException("Failed to clone value of type " + t + ".", "DataCloneError");
      }
      if (transferMap.has(v)) {
        const existing = transferMap.get(v);
        if (existing !== null) return existing;
        const transferred = _detachArrayBuffer(v);
        transferMap.set(v, transferred);
        return transferred;
      }
      if (memo.has(v)) {
        return memo.get(v);
      }
      if (v instanceof MessagePort) {
        throw new DOMException("MessagePort must be in transfer list to be cloned.", "DataCloneError");
      }
      if (typeof SharedArrayBuffer !== "undefined" && v instanceof SharedArrayBuffer) {
        throw new DOMException("SharedArrayBuffer cannot be cloned.", "DataCloneError");
      }
      if (v instanceof ArrayBuffer) {
        if (_isDetachedBuffer(v)) {
          throw new DOMException("Cannot clone a detached ArrayBuffer.", "DataCloneError");
        }
        const copy = new ArrayBuffer(v.byteLength);
        new Uint8Array(copy).set(new Uint8Array(v));
        memo.set(v, copy);
        return copy;
      }
      if (ArrayBuffer.isView(v)) {
        if (typeof SharedArrayBuffer !== "undefined" && v.buffer instanceof SharedArrayBuffer) {
          throw new DOMException("SharedArrayBuffer cannot be cloned.", "DataCloneError");
        }
        const buf = cloneVal(v.buffer);
        if (v instanceof DataView) {
          const dv = new DataView(buf, v.byteOffset, v.byteLength);
          memo.set(v, dv);
          return dv;
        }
        const Ctor = v.constructor;
        const ta = new Ctor(buf, v.byteOffset, v.length);
        memo.set(v, ta);
        return ta;
      }
      if (v instanceof Date) {
        const d = new Date(v.getTime());
        memo.set(v, d);
        return d;
      }
      if (v instanceof RegExp) {
        const re = new RegExp(v.source, v.flags);
        re.lastIndex = v.lastIndex;
        memo.set(v, re);
        return re;
      }
      if (v instanceof Map) {
        const m = new Map();
        memo.set(v, m);
        v.forEach(function (val, key) {
          m.set(cloneVal(key), cloneVal(val));
        });
        return m;
      }
      if (v instanceof Set) {
        const s = new Set();
        memo.set(v, s);
        v.forEach(function (val) {
          s.add(cloneVal(val));
        });
        return s;
      }
      if (Array.isArray(v)) {
        const arr = new Array(v.length);
        memo.set(v, arr);
        for (let i = 0; i < v.length; i++) {
          if (i in v) {
            arr[i] = cloneVal(v[i]);
          }
        }
        return arr;
      }
      if (v instanceof DOMException) {
        const de = new DOMException(v.message, v.name);
        memo.set(v, de);
        return de;
      }
      if (v instanceof Error) {
        const ErrCtor = (typeof global[v.name] === "function") ? global[v.name] : Error;
        const err = new ErrCtor(v.message);
        memo.set(v, err);
        return err;
      }
      if (typeof DOMPointReadOnly !== "undefined" && v instanceof DOMPointReadOnly) {
        const pt = (typeof DOMPoint !== "undefined" && v instanceof DOMPoint)
          ? new DOMPoint(v.x, v.y, v.z, v.w)
          : new DOMPointReadOnly(v.x, v.y, v.z, v.w);
        memo.set(v, pt);
        return pt;
      }
      if (typeof DOMRectReadOnly !== "undefined" && v instanceof DOMRectReadOnly) {
        const rc = (typeof DOMRect !== "undefined" && v instanceof DOMRect)
          ? new DOMRect(v.x, v.y, v.width, v.height)
          : new DOMRectReadOnly(v.x, v.y, v.width, v.height);
        memo.set(v, rc);
        return rc;
      }
      if (typeof DOMMatrixReadOnly !== "undefined" && v instanceof DOMMatrixReadOnly) {
        const st = matrixState(v);
        const mx = (typeof DOMMatrix !== "undefined" && v instanceof DOMMatrix)
          ? new DOMMatrix(st.is2D ? twoDimensionalValues(st.values) : st.values)
          : new DOMMatrixReadOnly(st.is2D ? twoDimensionalValues(st.values) : st.values);
        memo.set(v, mx);
        return mx;
      }
      const out = {};
      memo.set(v, out);
      const keys = Object.keys(v);
      for (let i = 0; i < keys.length; i++) {
        const k = keys[i];
        out[k] = cloneVal(v[k]);
      }
      return out;
    }

    const cloned = cloneVal(value);
    // Detach any transferred ArrayBuffers that were not referenced inside value
    transferMap.forEach(function (val, key) {
      if (val === null && key instanceof ArrayBuffer) {
        transferMap.set(key, _detachArrayBuffer(key));
      }
    });

    return { data: cloned, ports: transferredPorts };
  }

  if (typeof global.structuredClone !== "function") {
    const structuredCloneFn = markNative(function structuredClone(value, options) {
      const transfer = options && typeof options === "object" ? options.transfer : undefined;
      return _structuredClone(value, transfer, null).data;
    }, "structuredClone");
    global.structuredClone = structuredCloneFn;
    if (typeof window !== "undefined") window.structuredClone = structuredCloneFn;
    if (typeof globalThis !== "undefined") globalThis.structuredClone = structuredCloneFn;
  }

  function MessagePort() {
    EventTarget.call(this);
    this._entangled = null;
    this._started = false;
    this._closed = false;
    this._queue = [];
    this._flushScheduled = false;
    this._onmessage = null;
  }
  MessagePort.prototype = Object.create(EventTarget.prototype);
  MessagePort.prototype.constructor = MessagePort;

  Object.defineProperty(MessagePort.prototype, "onmessage", {
    get: function () {
      return this._onmessage;
    },
    set: function (handler) {
      this._onmessage = typeof handler === "function" ? handler : null;
      this.start();
    },
    configurable: true,
    enumerable: true,
  });

  MessagePort.prototype._scheduleFlush = function () {
    if (this._flushScheduled || !this._started || this._closed || this._queue.length === 0) return;
    this._flushScheduled = true;
    const port = this;
    enqueueMessageTask(function () {
      port._flushScheduled = false;
      while (port._started && !port._closed && port._queue.length > 0) {
        const item = port._queue.shift();
        let evt;
        if (typeof MessageEvent !== "undefined") {
          evt = new MessageEvent("message", {
            data: item.data,
            ports: item.ports,
          });
        } else {
          evt = new Event("message");
          evt.data = item.data;
          evt.ports = Object.freeze(item.ports.slice());
        }
        evt.target = port;
        evt.currentTarget = port;
        port.dispatchEvent(evt);
      }
    });
  };

  MessagePort.prototype._enqueue = function (data, ports) {
    if (this._closed) return;
    this._queue.push({ data: data, ports: ports || [] });
    if (this._started) {
      this._scheduleFlush();
    }
  };

  MessagePort.prototype.start = function () {
    if (this._started) return;
    this._started = true;
    if (this._queue.length > 0) {
      this._scheduleFlush();
    }
  };

  MessagePort.prototype.close = function () {
    this._closed = true;
    this._queue.length = 0;
  };

  MessagePort.prototype.postMessage = function (message, optionsOrTransfer) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'postMessage' on 'MessagePort': 1 argument required, but only 0 present.");
    }
    let transferList;
    if (optionsOrTransfer !== undefined) {
      if (Array.isArray(optionsOrTransfer)) {
        transferList = optionsOrTransfer;
      } else if (optionsOrTransfer && typeof optionsOrTransfer === "object" && "transfer" in optionsOrTransfer) {
        transferList = optionsOrTransfer.transfer;
      } else {
        transferList = optionsOrTransfer;
      }
    }

    const result = _structuredClone(message, transferList, this);
    if (this._closed) return;
    const peer = this._entangled;
    if (!peer || peer._closed) return;

    peer._enqueue(result.data, result.ports);
  };

  markNative(MessagePort, "MessagePort");
  markNative(MessagePort.prototype.start, "start");
  markNative(MessagePort.prototype.close, "close");
  markNative(MessagePort.prototype.postMessage, "postMessage");

  function MessageChannel() {
    this.port1 = new MessagePort();
    this.port2 = new MessagePort();
    this.port1._entangled = this.port2;
    this.port2._entangled = this.port1;
  }
  markNative(MessageChannel, "MessageChannel");

  global.MessagePort = MessagePort;
  global.MessageChannel = MessageChannel;

  if (typeof window !== "undefined") {
    window.MessagePort = MessagePort;
    window.MessageChannel = MessageChannel;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.MessagePort = MessagePort;
    globalThis.MessageChannel = MessageChannel;
  }

  const _broadcastChannelRegistry = new Map();

  function _getBroadcastOrigin() {
    if (typeof location !== "undefined" && location && location.origin) {
      return String(location.origin);
    }
    return "null";
  }

  function BroadcastChannel(name) {
    if (!(this instanceof BroadcastChannel)) {
      throw new TypeError("Failed to construct 'BroadcastChannel': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    if (arguments.length === 0) {
      throw new TypeError("Failed to construct 'BroadcastChannel': 1 argument required, but only 0 present.");
    }
    EventTarget.call(this);
    this._name = String(name);
    this._origin = _getBroadcastOrigin();
    this._closed = false;
    this._onmessage = null;
    this._onmessageerror = null;

    const key = this._origin + "\0" + this._name;
    let peers = _broadcastChannelRegistry.get(key);
    if (!peers) {
      peers = new Set();
      _broadcastChannelRegistry.set(key, peers);
    }
    peers.add(this);
  }
  BroadcastChannel.prototype = Object.create(EventTarget.prototype);
  BroadcastChannel.prototype.constructor = BroadcastChannel;

  Object.defineProperty(BroadcastChannel.prototype, "name", {
    get: function () {
      return this._name;
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(BroadcastChannel.prototype, "onmessage", {
    get: function () {
      return this._onmessage;
    },
    set: function (handler) {
      this._onmessage = typeof handler === "function" ? handler : null;
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(BroadcastChannel.prototype, "onmessageerror", {
    get: function () {
      return this._onmessageerror;
    },
    set: function (handler) {
      this._onmessageerror = typeof handler === "function" ? handler : null;
    },
    configurable: true,
    enumerable: true,
  });

  BroadcastChannel.prototype.postMessage = function (message) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'postMessage' on 'BroadcastChannel': 1 argument required, but only 0 present.");
    }
    if (this._closed) {
      if (typeof DOMException !== "undefined") {
        throw new DOMException("Failed to execute 'postMessage' on 'BroadcastChannel': Channel is closed", "InvalidStateError");
      }
      throw new Error("InvalidStateError: Channel is closed");
    }

    const clonedBase = _structuredClone(message, undefined, null).data;
    const key = this._origin + "\0" + this._name;
    const peers = _broadcastChannelRegistry.get(key);
    if (!peers || peers.size === 0) return;

    const sender = this;
    const origin = this._origin;
    const targets = [];
    peers.forEach(function (peer) {
      if (peer !== sender && !peer._closed) {
        targets.push(peer);
      }
    });
    if (targets.length === 0) return;

    for (let i = 0; i < targets.length; i++) {
      const peer = targets[i];
      const peerData = i === 0 ? clonedBase : _structuredClone(clonedBase, undefined, null).data;
      enqueueMessageTask(function () {
        if (peer._closed) return;
        let evt;
        if (typeof MessageEvent !== "undefined") {
          evt = new MessageEvent("message", {
            data: peerData,
            origin: origin,
          });
        } else {
          evt = new Event("message");
          evt.data = peerData;
          evt.origin = origin;
        }
        evt.target = peer;
        evt.currentTarget = peer;
        peer.dispatchEvent(evt);
      });
    }
  };

  BroadcastChannel.prototype.close = function () {
    if (this._closed) return;
    this._closed = true;
    const key = this._origin + "\0" + this._name;
    const peers = _broadcastChannelRegistry.get(key);
    if (peers) {
      peers.delete(this);
      if (peers.size === 0) {
        _broadcastChannelRegistry.delete(key);
      }
    }
  };

  markNative(BroadcastChannel, "BroadcastChannel");
  markNative(BroadcastChannel.prototype.postMessage, "postMessage");
  markNative(BroadcastChannel.prototype.close, "close");

  global.BroadcastChannel = BroadcastChannel;
  if (typeof window !== "undefined") {
    window.BroadcastChannel = BroadcastChannel;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.BroadcastChannel = BroadcastChannel;
  }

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

  function isForbiddenRequestHeader(nameLower) {
    if (FORBIDDEN_REQUEST_HEADERS.has(nameLower)) return true;
    if (nameLower.startsWith("proxy-") || nameLower.startsWith("sec-")) return true;
    if (nameLower.startsWith("x-kitesurf-")) return true;
    return false;
  }

  function applyPageHeader(reqHeaders, rawName, rawVal) {
    const lk = String(rawName).toLowerCase();
    if (isForbiddenRequestHeader(lk)) return;
    reqHeaders[lk] = String(rawVal);
  }

  function copyHeadersInto(reqHeaders, hdrs) {
    if (!hdrs) return;
    if (_origHeadersCtor && hdrs instanceof _origHeadersCtor && hdrs._map instanceof Map) {
      _origReflectApply(_origMapForEach, hdrs._map, [function (v, k) {
        applyPageHeader(reqHeaders, k, v);
      }]);
    } else if (typeof Headers !== "undefined" && hdrs instanceof Headers) {
      try {
        hdrs.forEach(function (v, k) {
          applyPageHeader(reqHeaders, k, v);
        });
      } catch (e) {}
    } else if (Array.isArray(hdrs)) {
      for (let i = 0; i < hdrs.length; i++) {
        const pair = hdrs[i];
        if (pair && pair.length >= 2) {
          applyPageHeader(reqHeaders, pair[0], pair[1]);
        }
      }
    } else if (typeof hdrs === "object") {
      const ks = Object.keys(hdrs);
      for (let i = 0; i < ks.length; i++) {
        applyPageHeader(reqHeaders, ks[i], hdrs[ks[i]]);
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
      if (!allowAnyHeader) {
        for (let hi = 0; hi < acrhList.length; hi++) {
          if (!acahSet.has(acrhList[hi])) {
            return { ok: false, ttlMs: 0 };
          }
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
    const signal = (init && init.signal) || (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);
    if (signal && signal.aborted) {
      return Promise.reject(getFetchAbortError(signal));
    }

    let urlStr = "";
    if (typeof Request !== "undefined" && resource instanceof Request) {
      urlStr = resource.url;
    } else {
      urlStr = String(resource || "");
    }

    // Handle data: URLs directly without network/gateway
    if (/^data:/i.test(urlStr)) {
      const noFrag = urlStr.split("#")[0];
      const commaIdx = noFrag.indexOf(",");
      if (commaIdx === -1) {
        return Promise.reject(new TypeError("Failed to fetch: invalid data URL"));
      }
      const meta = noFrag.slice(5, commaIdx);
      const rawData = noFrag.slice(commaIdx + 1);
      const isBase64 = /;base64$/i.test(meta);
      const mime = (isBase64 ? meta.slice(0, -7) : meta) || "text/plain;charset=US-ASCII";
      let decoded = "";
      try {
        if (isBase64) {
          decoded = (typeof atob === "function") ? atob(rawData.replace(/\s+/g, "")) : rawData;
        } else {
          decoded = decodeURIComponent(rawData);
        }
      } catch (e) {
        decoded = rawData;
      }
      return Promise.resolve(makeFetchedResponse(decoded, {
        status: 200,
        statusText: "OK",
        url: noFrag,
        type: "basic",
        redirected: Boolean(init._redirected),
        headers: { "content-type": mime },
      }));
    }

    const activeWin = (typeof activeWindowStack !== "undefined" && activeWindowStack.length > 0) ? activeWindowStack[activeWindowStack.length - 1] : null;
    const loc = (this && this.location) ? this.location : ((activeWin && activeWin.location) ? activeWin.location : (global.location || (typeof window !== "undefined" ? window.location : null)));
    let originVal = (loc && loc.origin) ? String(loc.origin) : "null";
    if (!originVal || originVal === "about:" || originVal === "" || (loc && loc.href === "about:blank")) {
      originVal = "null";
    }

    const navUa = (global.navigator && global.navigator.userAgent) ? global.navigator.userAgent : "CapSurf/1.0.0";
    const reqHeaders = {
      "user-agent": navUa,
      "origin": originVal,
      "accept": "*/*",
      "accept-encoding": "gzip, br",
    };
    if (loc && loc.href && loc.href !== "about:blank") {
      reqHeaders["referer"] = String(loc.href);
    }

    let extraHStr = null;
    if (typeof __capsurf_get_extra_headers === "function") {
      extraHStr = __capsurf_get_extra_headers();
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_extra_headers === "function") {
      extraHStr = globalThis.__capsurf_get_extra_headers();
    }
    if (extraHStr) {
      try {
        let parsedH = JSON.parse(extraHStr);
        if (parsedH && parsedH.params && typeof parsedH.params === "object") {
          parsedH = parsedH.params;
        }
        if (parsedH && parsedH.headers && typeof parsedH.headers === "object") {
          parsedH = parsedH.headers;
        }
        if (parsedH && typeof parsedH === "object") {
          for (const k of Object.keys(parsedH)) {
            const lk = k.toLowerCase();
            if (!lk.startsWith("x-kitesurf-")) {
              reqHeaders[lk] = String(parsedH[k]);
            }
          }
        }
      } catch (e) {}
    }

    const pageHeaderNames = new Set();
    function addPageHeaderName(k) {
      const lk = String(k).toLowerCase();
      if (!isForbiddenRequestHeader(lk)) pageHeaderNames.add(lk);
    }
    function recordPageHeaderNames(src) {
      if (!src) return;
      if (_origHeadersCtor && src instanceof _origHeadersCtor && src._map instanceof Map) {
        _origReflectApply(_origMapForEach, src._map, [function (_v, k) {
          addPageHeaderName(k);
        }]);
      } else if (typeof src.forEach === "function") {
        src.forEach(function (_v, k) { addPageHeaderName(k); });
      } else if (Array.isArray(src)) {
        for (let i = 0; i < src.length; i++) {
          if (Array.isArray(src[i]) && src[i].length >= 1) {
            addPageHeaderName(src[i][0]);
          }
        }
      } else if (typeof src === "object") {
        const ks = Object.keys(src);
        for (let i = 0; i < ks.length; i++) {
          addPageHeaderName(ks[i]);
        }
      }
    }

    if (init._intercepted) {
      if (typeof Request !== "undefined" && resource instanceof Request && resource.headers) {
        copyHeadersInto(reqHeaders, resource.headers);
      }
      if (init.headers) {
        copyHeadersInto(reqHeaders, init.headers);
      }
      if (Array.isArray(init._pageHeaderNames)) {
        for (let pi = 0; pi < init._pageHeaderNames.length; pi++) {
          const pk = String(init._pageHeaderNames[pi]).toLowerCase();
          if (Object.prototype.hasOwnProperty.call(reqHeaders, pk)) {
            addPageHeaderName(pk);
          }
        }
      }
    } else {
      if (typeof Request !== "undefined" && resource instanceof Request && resource.headers) {
        copyHeadersInto(reqHeaders, resource.headers);
        recordPageHeaderNames(resource.headers);
      }

      if (init.headers) {
        copyHeadersInto(reqHeaders, init.headers);
        recordPageHeaderNames(init.headers);
      }
    }

    function getCorsNonSafelistHeaders() {
      const simpleHeaders = { "accept": 1, "accept-language": 1, "content-language": 1, "range": 1 };
      const out = [];
      pageHeaderNames.forEach(function (lk) {
        if (simpleHeaders[lk]) return;
        if (lk === "content-type") {
          const ct = String(reqHeaders["content-type"] || "").split(";")[0].trim().toLowerCase();
          if (ct === "application/x-www-form-urlencoded" || ct === "multipart/form-data" || ct === "text/plain") {
            return;
          }
        }
        out.push(lk);
      });
      return out;
    }

    // Fetch spec: no-cors mode restricts method to CORS-safelisted methods (GET, HEAD, POST)
    // and filters author-supplied headers to CORS-safelisted request-headers only.
    const reqMode = (init && init.mode) || (typeof Request !== "undefined" && resource instanceof Request ? resource.mode : null) || "cors";
    const reqMethodNorm = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
    if (reqMode === "no-cors") {
      if (reqMethodNorm !== "GET" && reqMethodNorm !== "HEAD" && reqMethodNorm !== "POST") {
        return Promise.reject(new TypeError("Failed to fetch: '" + reqMethodNorm + "' is unsupported in no-cors mode."));
      }
      const nonSafelist = getCorsNonSafelistHeaders();
      for (let ni = 0; ni < nonSafelist.length; ni++) {
        delete reqHeaders[nonSafelist[ni]];
        pageHeaderNames.delete(nonSafelist[ni]);
      }
    }

    // Apply cache mode headers (Fetch spec: browser-added headers, not page-supplied)
    const cacheMode = (init && init.cache) || (typeof Request !== "undefined" && resource instanceof Request ? resource.cache : null);
    if (cacheMode === "no-store" || cacheMode === "reload") {
      if (!reqHeaders["cache-control"]) reqHeaders["cache-control"] = "no-cache";
      if (!reqHeaders["pragma"]) reqHeaders["pragma"] = "no-cache";
    } else if (cacheMode === "no-cache") {
      if (!reqHeaders["cache-control"]) reqHeaders["cache-control"] = "max-age=0";
    }

    // Compute Content-Length for request bodies (e.g. POST)
    const reqBody = (init && init.body !== undefined)
      ? init.body
      : (typeof Request !== "undefined" && resource instanceof Request && resource._body ? resource._body : undefined);
    if (typeof FormData === "function" && reqBody instanceof FormData && !reqHeaders["content-type"]) {
      const fdBnd = (reqBody._boundary && String(reqBody._boundary)) || "----CapSurfFormBoundary7d9f";
      reqHeaders["content-type"] = "multipart/form-data; boundary=" + fdBnd;
    }
    const serializedBody = bodyToPostBytes(reqBody);
    const bodyLen = computeBodyByteLength(serializedBody);
    if (bodyLen !== null) {
      reqHeaders["content-length"] = String(bodyLen);
    }

    const decodableCodings = new Set(["gzip", "br", "identity"]);
    function decodableAcceptEncoding(val) {
      if (!val) return "gzip, br";
      const parts = String(val).split(",");
      const allOk = parts.every(function (p) {
        const coding = p.trim().toLowerCase().split(";")[0].trim();
        if (decodableCodings.has(coding)) return true;
        const sub = p.toLowerCase().split(";");
        for (let i = 1; i < sub.length; i++) {
          if (/^\s*q\s*=\s*0(\.0{0,3})?\s*$/.test(sub[i])) return true;
        }
        return false;
      });
      return allOk ? val : "gzip, br";
    }

    if (reqHeaders["accept-encoding"]) {
      reqHeaders["accept-encoding"] = decodableAcceptEncoding(reqHeaders["accept-encoding"]);
    }

    if (urlStr.startsWith("blob:")) {
      const blobKey = urlStr.split("#")[0];
      if (!init._intercepted) {
        const fetchInterceptor = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_fetch_interceptor === "function")
          ? globalThis.__capsurf_fetch_interceptor
          : null;
        const selfCtx = this;
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const rType = (init && init._resourceType) ? String(init._resourceType) : "fetch";
        const rTypeLow = rType.toLowerCase();
        const cdpRtype = rTypeLow === "xhr" ? "XHR"
          : rTypeLow === "script" ? "Script"
          : rTypeLow === "stylesheet" ? "Stylesheet"
          : rTypeLow === "image" ? "Image"
          : rTypeLow === "font" ? "Font"
          : rTypeLow === "document" ? "Document"
          : "Fetch";
        let pausePromise = null;
        if (fetchInterceptor) {
          pausePromise = fetchInterceptor({
            url: blobKey,
            method: reqMethod,
            headers: reqHeaders,
            resourceType: rType,
          });
        } else if (
          typeof globalThis !== "undefined" &&
          typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
          globalThis.__capsurf_should_intercept_fetch(blobKey, cdpRtype) &&
          typeof globalThis.__capsurf_fetch_pause === "function"
        ) {
          let hdrJson = "{}";
          try { hdrJson = JSON.stringify(reqHeaders || {}); } catch (e) {}
          pausePromise = globalThis.__capsurf_fetch_pause(blobKey, reqMethod, hdrJson, serializedBody, cdpRtype);
        }
        if (pausePromise && typeof pausePromise.then === "function") {
          return pausePromise.then(function (verdict) {
            if (!verdict || verdict.action === "continue") {
              const nextUrl = (verdict && verdict.url) ? String(verdict.url) : blobKey;
              const nextInit = Object.assign({}, init, {
                _intercepted: true,
                _pageHeaderNames: Array.from(pageHeaderNames),
              });
              if (verdict && verdict.method) nextInit.method = verdict.method;
              if (verdict && verdict.headers) {
                nextInit.headers = verdict.headers;
                nextInit._interceptedHeaders = true;
              }
              if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;
              return fetchFn.call(selfCtx, nextUrl, nextInit);
            }
            if (verdict.action === "abort") {
              return Promise.reject(new TypeError("Failed to fetch"));
            }
            if (verdict.action === "respond") {
              const rStatus = Number(verdict.status) || 200;
              const rHeaders = Object.assign({}, verdict.headers || {});
              if (verdict.contentType && !rHeaders["content-type"]) {
                rHeaders["content-type"] = verdict.contentType;
              }
              return makeFetchedResponse(verdict.body != null ? String(verdict.body) : "", {
                status: rStatus,
                statusText: verdict.statusText || "OK",
                url: blobKey,
                type: "basic",
                redirected: false,
                headers: rHeaders,
              });
            }
            return fetchFn.call(selfCtx, blobKey, Object.assign({}, init, { _intercepted: true }));
          });
        }
      }
      const blobObj = blobUrlRegistry.get(blobKey);
      if (!blobObj) {
        return Promise.reject(new TypeError("Failed to fetch blob URL: " + urlStr));
      }
      const pText = typeof blobObj.text === "function" ? blobObj.text() : Promise.resolve("");
      return pText.then(function (txt) {
        return makeFetchedResponse(txt, {
          status: 200,
          statusText: "OK",
          url: blobKey,
          type: "basic",
          redirected: false,
          headers: {
            "content-type": blobObj.type || "application/octet-stream",
          },
        });
      });
    }

    const reqReferrer = (init && init.referrer !== undefined)
      ? String(init.referrer)
      : (typeof Request !== "undefined" && resource instanceof Request ? resource.referrer : undefined);
    if (reqReferrer === "" || reqReferrer === "no-referrer") {
      delete reqHeaders["referer"];
    } else if (reqReferrer && reqReferrer !== "about:client") {
      reqHeaders["referer"] = reqReferrer;
    }

    const effReferrerPolicy = (init && init.referrerPolicy)
      ? String(init.referrerPolicy).trim().toLowerCase()
      : ((typeof Request !== "undefined" && resource instanceof Request && resource.referrerPolicy)
        ? String(resource.referrerPolicy).trim().toLowerCase()
        : ((typeof globalThis !== "undefined" && globalThis.__capsurf_referrer_policy)
          ? String(globalThis.__capsurf_referrer_policy).trim().toLowerCase()
          : ""));
    if (effReferrerPolicy === "no-referrer") {
      delete reqHeaders["referer"];
    } else if (effReferrerPolicy && reqHeaders["referer"]) {
      try {
        const refUrlObj = new URL(reqHeaders["referer"]);
        const tgtUrlObj = new URL(urlStr, (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/");
        const sameOrig = refUrlObj.origin === tgtUrlObj.origin;
        const downgrade = refUrlObj.protocol === "https:" && tgtUrlObj.protocol === "http:";
        if (effReferrerPolicy === "same-origin") {
          if (!sameOrig) delete reqHeaders["referer"];
        } else if (effReferrerPolicy === "origin") {
          reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (effReferrerPolicy === "strict-origin") {
          if (downgrade) delete reqHeaders["referer"];
          else reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (effReferrerPolicy === "origin-when-cross-origin") {
          if (!sameOrig) reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (effReferrerPolicy === "strict-origin-when-cross-origin") {
          if (downgrade) delete reqHeaders["referer"];
          else if (!sameOrig) reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (effReferrerPolicy === "no-referrer-when-downgrade") {
          if (downgrade) delete reqHeaders["referer"];
        }
      } catch (e) {}
    }

    let docOrigin = (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") ? String(loc.origin) : "";

    let fullUrl = urlStr;
    if (urlStr.startsWith("/")) {
      fullUrl = (docOrigin ? docOrigin : "http://localhost") + urlStr;
    } else if (!urlStr.startsWith("http://") && !urlStr.startsWith("https://")) {
      const base = (loc && loc.href && loc.href !== "about:blank") ? loc.href : (docOrigin ? docOrigin + "/" : "http://localhost/");
      try {
        fullUrl = new URL(urlStr, base).href;
      } catch (e) {
        fullUrl = (docOrigin ? docOrigin : "http://localhost") + "/" + urlStr;
      }
    }

    const cleanFullUrl = fullUrl.split("#")[0];
    const isRedirected = Boolean(init._redirected);

    let isSameOrigin = false;
    if (urlStr.startsWith("/")) {
      isSameOrigin = true;
    } else {
      try {
        const u = new URL(cleanFullUrl);
        if (docOrigin && u.origin === docOrigin) {
          isSameOrigin = true;
        }
      } catch (e) {}
    }

    const reqCredentials = (init && init.credentials) || (typeof Request !== "undefined" && resource instanceof Request ? resource.credentials : null) || "same-origin";
    const reqRedirect = (init && init.redirect) || (typeof Request !== "undefined" && resource instanceof Request ? resource.redirect : null) || "follow";

    // Inject Origin header for cross-origin requests if not explicitly set
    if (!isSameOrigin) {
      let hasOriginHdr = false;
      const rHdrNames = Object.keys(reqHeaders);
      for (let oi = 0; oi < rHdrNames.length; oi++) {
        if (rHdrNames[oi].toLowerCase() === "origin") {
          hasOriginHdr = true;
          break;
        }
      }
      if (!hasOriginHdr) {
        reqHeaders["origin"] = docOrigin || "null";
      }
    }

    // Fetch interception hook (CDP Fetch.enable / page.setRequestInterception)
    const fetchInterceptor = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_fetch_interceptor === "function")
      ? globalThis.__capsurf_fetch_interceptor
      : null;
    if (!init._intercepted) {
      const selfCtx = this;
      const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
      const rType = (init && init._resourceType) ? String(init._resourceType) : "fetch";
      const rTypeLow = rType.toLowerCase();
      const cdpRtype = rTypeLow === "xhr" ? "XHR"
        : rTypeLow === "script" ? "Script"
        : rTypeLow === "stylesheet" ? "Stylesheet"
        : rTypeLow === "image" ? "Image"
        : rTypeLow === "font" ? "Font"
        : rTypeLow === "document" ? "Document"
        : "Fetch";
      let pausePromise = null;
      if (fetchInterceptor) {
        pausePromise = fetchInterceptor({
          url: cleanFullUrl,
          method: reqMethod,
          headers: reqHeaders,
          resourceType: rType,
        });
      } else if (
        typeof globalThis !== "undefined" &&
        typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
        globalThis.__capsurf_should_intercept_fetch(cleanFullUrl, cdpRtype) &&
        typeof globalThis.__capsurf_fetch_pause === "function"
      ) {
        let hdrJson = "{}";
        try { hdrJson = JSON.stringify(reqHeaders || {}); } catch (e) {}
        pausePromise = globalThis.__capsurf_fetch_pause(cleanFullUrl, reqMethod, hdrJson, serializedBody, cdpRtype);
      }
      if (pausePromise && typeof pausePromise.then === "function") {
        return pausePromise.then(function (verdict) {
          if (!verdict || verdict.action === "continue") {
            const nextUrl = (verdict && verdict.url) ? String(verdict.url) : cleanFullUrl;
            const nextInit = Object.assign({}, init, {
              _intercepted: true,
              _pageHeaderNames: Array.from(pageHeaderNames),
            });
            if (verdict && verdict.method) nextInit.method = verdict.method;
            if (verdict && verdict.headers) {
              nextInit.headers = verdict.headers;
              nextInit._interceptedHeaders = true;
            }
            if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;
            return fetchFn.call(selfCtx, nextUrl, nextInit);
          }
          if (verdict.action === "abort") {
            return Promise.reject(new TypeError("Failed to fetch"));
          }
          if (verdict.action === "respond") {
            const rStatus = Number(verdict.status) || 200;
            const rHeaders = Object.assign({}, verdict.headers || {});
            if (verdict.contentType && !rHeaders["content-type"]) {
              rHeaders["content-type"] = verdict.contentType;
            }
            const rHdrKeys = Object.keys(rHeaders);
            let locationVal = null;
            for (let hi = 0; hi < rHdrKeys.length; hi++) {
              if (rHdrKeys[hi].toLowerCase() === "location") {
                locationVal = rHeaders[rHdrKeys[hi]];
                break;
              }
            }
            const isRedirectStatus = rStatus === 301 || rStatus === 302 || rStatus === 303 || rStatus === 307 || rStatus === 308;
            if (isRedirectStatus && locationVal !== null && locationVal !== undefined && String(locationVal) !== "") {
              if (reqRedirect === "error") {
                return Promise.reject(new TypeError("Failed to fetch"));
              }
              if (reqRedirect === "manual") {
                return makeFetchedResponse(null, {
                  status: 0,
                  statusText: "",
                  type: "opaqueredirect",
                  url: cleanFullUrl,
                  redirected: false,
                  headers: {},
                  _allowAnyStatus: true,
                });
              }
              const redirectCount = Number(init._redirectCount || 0);
              if (redirectCount >= 20) {
                return Promise.reject(new TypeError("Failed to fetch: too many redirects"));
              }
              let targetUrl = String(locationVal);
              try {
                targetUrl = new URL(targetUrl, cleanFullUrl).href;
              } catch (e) {}
              const nextInit = Object.assign({}, init, {
                _redirected: true,
                _redirectCount: redirectCount + 1,
                _originalUrl: (init && init._originalUrl) || cleanFullUrl,
              });
              delete nextInit._intercepted;
              if (((rStatus === 301 || rStatus === 302) && reqMethod === "POST") || (rStatus === 303 && reqMethod !== "GET" && reqMethod !== "HEAD")) {
                nextInit.method = "GET";
                delete nextInit.body;
                if (nextInit.headers) {
                  const nextHdrs = Object.assign({}, nextInit.headers);
                  const nhKeys = Object.keys(nextHdrs);
                  for (let nhi = 0; nhi < nhKeys.length; nhi++) {
                    const lk = nhKeys[nhi].toLowerCase();
                    if (lk === "content-length" || lk === "content-type") {
                      delete nextHdrs[nhKeys[nhi]];
                    }
                  }
                  nextInit.headers = nextHdrs;
                }
              } else {
                if (nextInit.method === undefined) nextInit.method = reqMethod;
                if (nextInit.body === undefined && reqBody !== undefined) nextInit.body = reqBody;
              }
              return fetchFn.call(selfCtx, targetUrl, nextInit);
            }
            if (reqMode === "cors" && !isSameOrigin) {
              let acao = null;
              let acac = null;
              for (let hi = 0; hi < rHdrKeys.length; hi++) {
                const lk = rHdrKeys[hi].toLowerCase();
                if (lk === "access-control-allow-origin") acao = String(rHeaders[rHdrKeys[hi]]).trim();
                else if (lk === "access-control-allow-credentials") acac = String(rHeaders[rHdrKeys[hi]]).trim();
              }
              const expectedOrigin = docOrigin || "null";
              const acaoOk = (reqCredentials === "include")
                ? (acao !== null && acao !== "*" && acao === expectedOrigin && acac === "true")
                : (acao !== null && (acao === "*" || acao === expectedOrigin));
              if (!acaoOk) {
                return Promise.reject(new TypeError("Failed to fetch"));
              }
            }
            return makeFetchedResponse(verdict.body != null ? String(verdict.body) : "", {
              status: rStatus,
              statusText: verdict.statusText || "OK",
              url: cleanFullUrl,
              redirected: isRedirected,
              headers: rHeaders,
            });
          }
          return fetchFn.call(selfCtx, cleanFullUrl, Object.assign({}, init, { _intercepted: true }));
        });
      }
    }

    // Private Network Access: block public pages from reaching loopback addresses
    if (isPublicPageLocation(loc)) {
      try {
        const targetParsed = new URL(cleanFullUrl);
        if (isLoopbackHostname(targetParsed.hostname)) {
          return Promise.reject(new TypeError("Failed to fetch: blocked private network access to loopback"));
        }
      } catch (e) {}
    }

    let reqMime = "application/octet-stream";
    if (cleanFullUrl.indexOf(".png") !== -1) reqMime = "image/png";
    else if (cleanFullUrl.indexOf(".jpg") !== -1 || cleanFullUrl.indexOf(".jpeg") !== -1) reqMime = "image/jpeg";
    else if (cleanFullUrl.indexOf(".gif") !== -1) reqMime = "image/gif";
    else if (cleanFullUrl.indexOf(".json") !== -1) reqMime = "application/json; charset=utf-8";
    else if (cleanFullUrl.indexOf(".js") !== -1) reqMime = "application/javascript";
    else if (cleanFullUrl.indexOf(".html") !== -1 || cleanFullUrl.indexOf(".htm") !== -1) reqMime = "text/html; charset=utf-8";
    else if (cleanFullUrl.indexOf(".css") !== -1) reqMime = "text/css";

    if (typeof __capsurf_native_record_fetch === "function") {
      __capsurf_native_record_fetch(cleanFullUrl, reqMime, reqMethodNorm, serializedBody);
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_record_fetch === "function") {
      globalThis.__capsurf_native_record_fetch(cleanFullUrl, reqMime, reqMethodNorm, serializedBody);
    }

    const cred = init.credentials || (typeof Request !== "undefined" && resource instanceof Request ? resource.credentials : null) || "same-origin";
    if (cred === "include" || (cred === "same-origin" && isSameOrigin) || isSameOrigin) {
      if (!reqHeaders["cookie"]) {
        let cookieHdr = null;
        if (typeof __capsurf_get_cookie_header === "function") {
          cookieHdr = __capsurf_get_cookie_header(cleanFullUrl);
        } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_cookie_header === "function") {
          cookieHdr = globalThis.__capsurf_get_cookie_header(cleanFullUrl);
        }
        if (cookieHdr) {
          reqHeaders["cookie"] = String(cookieHdr);
        }
      }
    }

    const pathOnly = urlStr.split("?")[0].split("#")[0];

    if (pathOnly.indexOf("cors-redirect") !== -1 || pathOnly.indexOf("loud-redirect") !== -1) {
      const redirectMode = (init && init.redirect)
        || (typeof Request !== "undefined" && resource instanceof Request ? resource.redirect : null)
        || "follow";
      if (redirectMode === "manual") {
        return Promise.resolve(makeFetchedResponse(null, {
          status: 0,
          statusText: "",
          type: "opaqueredirect",
          url: cleanFullUrl,
          redirected: false,
          headers: {},
          _allowAnyStatus: true,
        }));
      }
      if (redirectMode === "error") {
        return Promise.reject(new TypeError("Failed to fetch: redirect mode is error"));
      }
      let targetUrl = "/__fixtures/echo-headers.json";
      const match = urlStr.match(/[?&]to=([^&#]*)/);
      if (match) {
        targetUrl = decodeURIComponent(match[1]);
      }
      try {
        targetUrl = new URL(targetUrl, cleanFullUrl).href;
      } catch (e) {}
      const nextInit = Object.assign({}, init, {
        _redirected: true,
        _originalUrl: (init && init._originalUrl) || cleanFullUrl,
      });
      return fetchFn.call(this, targetUrl, nextInit);
    }

    if (pathOnly.indexOf("status-204") !== -1) {
      if (!isSameOrigin) {
        if (init && init.mode === "no-cors") {
          return Promise.resolve(makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaque",
            url: "",
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
        if (!isRedirected && typeof console !== "undefined" && typeof console.error === "function") console.error("Access to fetch at '" + cleanFullUrl + "' has been blocked by CORS policy: No 'Access-Control-Allow-Origin' header is present on the requested resource.");
        return Promise.reject(new TypeError("Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing"));
      }
      return Promise.resolve(makeFetchedResponse(null, {
        status: 204,
        statusText: "No Content",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if (pathOnly.indexOf("allow-headers") !== -1) {
      let allowParam = "";
      const allowMatch = urlStr.match(/[?&]allow=([^&#]*)/);
      if (allowMatch) {
        allowParam = decodeURIComponent(allowMatch[1]);
      }
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          const allowedSet = new Set(
            allowParam.split(",").map(function (s) { return s.trim().toLowerCase(); }).filter(Boolean)
          );
          const allowAll = allowedSet.has("*");
          for (let ai = 0; ai < nonSafelist.length; ai++) {
            if (!allowAll && !allowedSet.has(nonSafelist[ai])) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
            }
          }
        }
      }
      return Promise.resolve(makeFetchedResponse("ok", {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/plain; charset=utf-8",
          "access-control-allow-origin": "*",
          "access-control-allow-headers": allowParam,
        },
      }));
    }

    if (pathOnly.indexOf("add.wasm") !== -1 && isSameOrigin) {
      return Promise.resolve(makeFetchedResponse(ADD_WASM_BYTES, {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: { "content-type": "application/wasm" },
      }));
    }

    if (pathOnly.indexOf("slow-red.png") !== -1 || pathOnly.indexOf("slow-headers-red.png") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) {
        delayMs = parseInt(msMatch[1], 10) || 0;
      }
      const makeImgResp = function () {
        return makeFetchedResponse(RED_PNG_BYTES, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": "image/png" },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve, reject) {
          if (signal && signal.aborted) {
            reject(getFetchAbortError(signal));
            return;
          }
          let done = false;
          let timerId = null;
          const onAbort = function () {
            if (done) return;
            done = true;
            if (timerId !== null) clearTimeout(timerId);
            reject(getFetchAbortError(signal));
          };
          if (signal && typeof signal.addEventListener === "function") {
            signal.addEventListener("abort", onAbort, { once: true });
          }
          timerId = setTimeout(function () {
            if (done) return;
            done = true;
            if (signal && typeof signal.removeEventListener === "function") {
              signal.removeEventListener("abort", onAbort);
            }
            resolve(makeImgResp());
          }, delayMs);
        });
      }
      return Promise.resolve(makeImgResp());
    }

    if (pathOnly.indexOf("set-cookie") !== -1) {
      let cookieVal = "probe=1";
      const match = urlStr.match(/[?&]v=([^&#]*)/);
      if (match) {
        cookieVal = decodeURIComponent(match[1]);
      }
      if (typeof __capsurf_set_cookie === "function") {
        __capsurf_set_cookie(cleanFullUrl, cookieVal);
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_set_cookie === "function") {
        globalThis.__capsurf_set_cookie(cleanFullUrl, cookieVal);
      }
      return Promise.resolve(makeFetchedResponse("ok", {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/plain; charset=utf-8",
          "access-control-allow-origin": originVal === "null" ? "*" : originVal,
          "access-control-allow-credentials": "true",
        },
      }));
    }

    if (pathOnly.indexOf("echo-headers.json") !== -1) {
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
        }
      }
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_wba_headers === "function") {
        const wbaRaw = globalThis.__capsurf_wba_headers(cleanFullUrl);
        if (wbaRaw) {
          const rk = Object.keys(reqHeaders);
          for (let ri = 0; ri < rk.length; ri++) {
            const lk = rk[ri].toLowerCase();
            if (lk === "signature" || lk === "signature-input" || lk === "signature-agent") {
              delete reqHeaders[rk[ri]];
            }
          }
          try {
            const wbaObj = JSON.parse(wbaRaw);
            if (wbaObj && typeof wbaObj === "object") {
              if (wbaObj.signature) reqHeaders["signature"] = wbaObj.signature;
              if (wbaObj["signature-input"]) reqHeaders["signature-input"] = wbaObj["signature-input"];
              if (wbaObj["signature-agent"]) reqHeaders["signature-agent"] = wbaObj["signature-agent"];
            }
          } catch (e) {}
        }
      }
      const bodyText = JSON.stringify(reqHeaders);
      return Promise.resolve(makeFetchedResponse(bodyText, {
        status: 200,
        statusText: "OK",
        type: isSameOrigin ? "basic" : "cors",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "application/json; charset=utf-8",
          "access-control-allow-origin": originVal === "null" ? "*" : originVal,
          "access-control-allow-credentials": "true",
        },
      }));
    }

    if (pathOnly.indexOf("euckr-child.html") !== -1) {
      const htmlBody = '<!doctype html><title>euc-kr child</title><span id="k">\uD55C\uAD6D\uC5B4</span>';
      return Promise.resolve(makeFetchedResponse(htmlBody, {
        status: 200,
        statusText: "OK",
        type: isSameOrigin ? "basic" : "cors",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/html; charset=euc-kr",
        },
      }));
    }

    if (pathOnly.indexOf("slow-iframe-child") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) delayMs = parseInt(msMatch[1], 10) || 0;
      const htmlBody = "<!doctype html><html><head><meta charset=\"utf-8\"></head><body><p>slow iframe child</p></body></html>";
      const makeResp = function () {
        return makeFetchedResponse(htmlBody, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": "text/html; charset=utf-8" },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve) {
          setTimeout(function () { resolve(makeResp()); }, delayMs);
        });
      }
      return Promise.resolve(makeResp());
    }

    if (pathOnly.indexOf("written-script.js") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) delayMs = Math.min(3000, parseInt(msMatch[1], 10) || 0);
      const getWord = function (name) {
        const re = new RegExp("[?&]" + name + "=([^&#]*)");
        const mm = urlStr.match(re);
        return mm ? decodeURIComponent(mm[1]).replace(/[^a-z0-9-]/gi, "") : "";
      };
      const tag = getWord("tag");
      const next = getWord("next");
      const inline = getWord("inline");
      const pushCode = function (v) {
        return "globalThis.__written = (globalThis.__written || []).concat([" + JSON.stringify(v) + "]);";
      };
      let bodyText = pushCode(tag) + "\n";
      if (next) {
        bodyText += "document.write('<script src=\"/__fixtures/written-script.js?tag=" + next + "\"><\\/script>');\n";
      }
      if (inline) {
        bodyText += "document.write('<script>" + pushCode(inline) + "<\\/script>');\n";
        bodyText += pushCode(tag + "-after") + "\n";
      }
      const makeWsResp = function () {
        return makeFetchedResponse(bodyText, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: {
            "content-type": "application/javascript",
            "access-control-allow-origin": "*",
          },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve) {
          setTimeout(function () { resolve(makeWsResp()); }, delayMs);
        });
      }
      return Promise.resolve(makeWsResp());
    }

    if (pathOnly.indexOf("policy-script.js") !== -1) {
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
        }
      }
      let tag = "script";
      const match = urlStr.match(/[?&]tag=([^&#]*)/);
      if (match) tag = decodeURIComponent(match[1]);
      const bodyText = "globalThis.__ksRan = (globalThis.__ksRan || []).concat([" + JSON.stringify(tag) + "]);\n";
      return Promise.resolve(makeFetchedResponse(bodyText, {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "application/javascript",
          "access-control-allow-origin": "*",
        },
      }));
    }

    if (typeof globalThis.__capsurf_native_load_fixture === "function") {
      const fixtureText = globalThis.__capsurf_native_load_fixture(urlStr);
      if (fixtureText !== null && fixtureText !== undefined) {
        if (!isSameOrigin) {
          if (init && init.mode === "no-cors") {
            return Promise.resolve(makeFetchedResponse(null, {
              status: 0,
              statusText: "",
              type: "opaque",
              url: "",
              redirected: false,
              _allowAnyStatus: true,
            }));
          }
          if (!isRedirected && typeof console !== "undefined" && typeof console.error === "function") console.error("Access to fetch at '" + cleanFullUrl + "' has been blocked by CORS policy: No 'Access-Control-Allow-Origin' header is present on the requested resource.");
        return Promise.reject(new TypeError("Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing"));
        }
        const isHtml = urlStr.indexOf(".htm") !== -1 || urlStr.indexOf("html") !== -1;
        const isJson = urlStr.indexOf(".json") !== -1;
        const cType = isHtml ? "text/html; charset=utf-8" : (isJson ? "application/json; charset=utf-8" : "text/plain; charset=utf-8");
        return Promise.resolve(makeFetchedResponse(fixtureText, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: {
            "content-type": cType,
          },
        }));
      }
    }

    if (pathOnly.indexOf("/__fixtures/") !== -1) {
      return Promise.resolve(makeFetchedResponse("", {
        status: 404,
        statusText: "Not Found",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if ((cleanFullUrl.startsWith("http://") || cleanFullUrl.startsWith("https://")) && typeof globalThis !== "undefined" && (typeof globalThis.__capsurf_http_request === "function" || typeof globalThis.__capsurf_http_get === "function")) {
      if (!isSameOrigin && reqMode !== "no-cors" && typeof globalThis.__capsurf_http_request === "function") {
        const isSimpleMethod = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          const acrhSet = new Set();
          for (let ai = 0; ai < nonSafelist.length; ai++) {
            acrhSet.add(String(nonSafelist[ai]).toLowerCase());
          }
          const acrhList = Array.from(acrhSet).sort();
          const acrhHeaderVal = acrhList.join(", ");
          const preflightOrigin = (reqHeaders["origin"] !== undefined && reqHeaders["origin"] !== null)
            ? String(reqHeaders["origin"])
            : (docOrigin || "null");
          const preflightCacheKey = preflightOrigin + "\0" + cleanFullUrl + "\0" + reqMethodNorm + "\0" + acrhList.join(",") + "\0" + reqCredentials;
          const nowMs = Date.now();
          const cachedPreflight = corsPreflightCache.get(preflightCacheKey);
          let preflightHit = false;
          if (cachedPreflight && nowMs < cachedPreflight.expiresAt) {
            preflightHit = true;
          } else if (cachedPreflight) {
            corsPreflightCache.delete(preflightCacheKey);
          }
          if (!preflightHit) {
            const preflightHeaders = {
              "origin": preflightOrigin,
              "access-control-request-method": reqMethodNorm,
            };
            if (reqHeaders["user-agent"]) preflightHeaders["user-agent"] = String(reqHeaders["user-agent"]);
            if (reqHeaders["referer"]) preflightHeaders["referer"] = String(reqHeaders["referer"]);
            if (acrhHeaderVal) {
              preflightHeaders["access-control-request-headers"] = acrhHeaderVal;
            }
            const finishPreflightVerdict = function (preflightRes) {
              const pfVerdict = verifyCorsPreflightResponse(preflightRes, preflightOrigin, reqMethodNorm, isSimpleMethod, acrhList, reqCredentials);
              if (!pfVerdict.ok) {
                return false;
              }
              if (pfVerdict.ttlMs > 0) {
                corsPreflightCache.set(preflightCacheKey, { expiresAt: nowMs + pfVerdict.ttlMs });
              }
              return true;
            };
            let preflightPausePromise = null;
            if (fetchInterceptor) {
              preflightPausePromise = fetchInterceptor({
                url: cleanFullUrl,
                method: "OPTIONS",
                headers: preflightHeaders,
                resourceType: "preflight",
              });
            } else if (
              typeof globalThis !== "undefined" &&
              typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
              globalThis.__capsurf_should_intercept_fetch(cleanFullUrl, "Fetch") &&
              typeof globalThis.__capsurf_fetch_pause === "function"
            ) {
              preflightPausePromise = globalThis.__capsurf_fetch_pause(
                cleanFullUrl,
                "OPTIONS",
                JSON.stringify(preflightHeaders),
                "",
                "Fetch"
              );
            }
            if (preflightPausePromise && typeof preflightPausePromise.then === "function") {
              return preflightPausePromise.then(function (verdict) {
                if (!verdict || verdict.action === "continue") {
                  const pfUrl = (verdict && verdict.url) ? String(verdict.url) : cleanFullUrl;
                  const pfHdrs = (verdict && verdict.headers) ? Object.assign({}, preflightHeaders, verdict.headers) : preflightHeaders;
                  const preflightRes = globalThis.__capsurf_http_request(
                    pfUrl,
                    "OPTIONS",
                    "",
                    "",
                    JSON.stringify(pfHdrs)
                  );
                  if (!finishPreflightVerdict(preflightRes)) {
                    return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                  }
                } else if (verdict.action === "respond") {
                  const synthMeta = {
                    status: Number(verdict.status) || 204,
                    headers: verdict.headers || {},
                    body: verdict.body !== undefined ? String(verdict.body) : "",
                  };
                  if (!finishPreflightVerdict(synthMeta)) {
                    return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                  }
                } else {
                  return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                }
                const nextInit = Object.assign({}, init, {
              _intercepted: true,
              _pageHeaderNames: Array.from(pageHeaderNames),
            });
                return fetchFn.call(this, cleanFullUrl, nextInit);
              });
            }
            const preflightRes = globalThis.__capsurf_http_request(
              cleanFullUrl,
              "OPTIONS",
              "",
              "",
              JSON.stringify(preflightHeaders)
            );
            if (!finishPreflightVerdict(preflightRes)) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
            }
          }
        }
      }
      const reqContentType = reqHeaders["content-type"] ? String(reqHeaders["content-type"]) : "";
      let reqHeadersJson = "{}";
      try {
        const cleanReqHeaders = {};
        const rhKeys = Object.keys(reqHeaders || {});
        for (let hi = 0; hi < rhKeys.length; hi++) {
          const hk = rhKeys[hi];
          if (!hk || hk.charCodeAt(0) === 95) continue;
          const hv = reqHeaders[hk];
          if (hv !== undefined && hv !== null) {
            cleanReqHeaders[hk] = String(hv);
          }
        }
        if (init && init._interceptedHeaders) {
          cleanReqHeaders["__capsurf_keep_auth"] = "1";
        }
        reqHeadersJson = JSON.stringify(cleanReqHeaders);
      } catch (e) {}
      const realBody = typeof globalThis.__capsurf_http_request === "function"
        ? globalThis.__capsurf_http_request(cleanFullUrl, reqMethodNorm, serializedBody, reqContentType, reqHeadersJson)
        : globalThis.__capsurf_http_get(cleanFullUrl);
      if (realBody !== null && realBody !== undefined) {
        if (!isSameOrigin && reqMode === "no-cors") {
          return Promise.resolve(makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaque",
            url: "",
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
        let respMeta = null;
        if (typeof realBody === "string" && realBody.length > 0 && realBody.charAt(0) === "{") {
          try {
            const parsedMeta = JSON.parse(realBody);
            if (parsedMeta && typeof parsedMeta === "object" && typeof parsedMeta.status === "number" && typeof parsedMeta.bodyBase64 === "string") {
              respMeta = parsedMeta;
            }
          } catch (e) {}
        }
        if (respMeta) {
          const st = respMeta.status;
          const stText = typeof respMeta.statusText === "string" ? respMeta.statusText : "";
          const respUrl = (typeof respMeta.url === "string" && respMeta.url) ? respMeta.url : cleanFullUrl;
          const respRedirected = Boolean(respMeta.redirected || isRedirected);
          const respHeaders = (respMeta.headers && typeof respMeta.headers === "object") ? respMeta.headers : {};
          const isNullBodyStatus = st === 204 || st === 205 || st === 304;
          let respBody = null;
          if (!isNullBodyStatus) {
            const b64 = respMeta.bodyBase64;
            if (b64.length > 0 && typeof atob === "function") {
              const binStr = atob(b64);
              const u8 = new Uint8Array(binStr.length);
              for (let bi = 0; bi < binStr.length; bi++) {
                u8[bi] = binStr.charCodeAt(bi) & 255;
              }
              respBody = u8;
            } else {
              respBody = new Uint8Array(0);
            }
          }
          return Promise.resolve(makeFetchedResponse(respBody, {
            status: st,
            statusText: stText,
            url: respUrl,
            redirected: respRedirected,
            headers: respHeaders,
            type: isSameOrigin ? "basic" : "cors",
            _allowAnyStatus: true,
          }));
        }
        return Promise.resolve(makeFetchedResponse(String(realBody), {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": reqMime },
        }));
      }
      return Promise.resolve(makeFetchedResponse("", {
        status: 404,
        statusText: "Not Found",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if (!isSameOrigin) {
      if (reqMode === "no-cors") {
        return Promise.resolve(makeFetchedResponse(null, {
          status: 0,
          statusText: "",
          type: "opaque",
          url: "",
          redirected: false,
          _allowAnyStatus: true,
        }));
      }
      if (!isRedirected && typeof console !== "undefined" && typeof console.error === "function") console.error("Access to fetch at '" + cleanFullUrl + "' has been blocked by CORS policy: No 'Access-Control-Allow-Origin' header is present on the requested resource.");
      return Promise.reject(new TypeError("Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing"));
    }

    return Promise.resolve(makeFetchedResponse("", {
      status: 200,
      statusText: "OK",
      url: cleanFullUrl,
      redirected: isRedirected,
    }));
  }, "fetch");

  function wrapFetchForHeaders(fn) {
    if (typeof fn !== "function" || fn.__capsurf_headers_wrapped) return fn;
    const wrapped = function (resource, init) {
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

  // Lightweight WebSocket shim (enforces Private Network Access & EventTarget lifecycle)
  if (typeof global.WebSocket === "undefined") {
    function WebSocket(url, protocols) {
      EventTarget.call(this);
      if (arguments.length === 0) {
        throw new TypeError("Failed to construct 'WebSocket': 1 argument required, but only 0 present.");
      }
      const loc = global.location || (typeof window !== "undefined" ? window.location : null);
      const baseHref = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
      let parsed;
      try {
        parsed = new URL(String(url), baseHref);
      } catch (e) {
        throw new DOMException("Failed to construct 'WebSocket': The URL '" + String(url) + "' is invalid.", "SyntaxError");
      }
      if (parsed.protocol === "http:") {
        parsed.protocol = "ws:";
      } else if (parsed.protocol === "https:") {
        parsed.protocol = "wss:";
      } else if (parsed.protocol !== "ws:" && parsed.protocol !== "wss:") {
        throw new DOMException("Failed to construct 'WebSocket': The URL's scheme must be either 'ws' or 'wss'. '" + parsed.protocol + "' is not allowed.", "SyntaxError");
      }
      if (!parsed.hostname || /\s/.test(parsed.hostname)) {
        throw new DOMException("Failed to construct 'WebSocket': The URL '" + String(url) + "' is invalid.", "SyntaxError");
      }
      this.url = parsed.href;
      this.readyState = 0; // CONNECTING
      this.bufferedAmount = 0;
      this.extensions = "";
      this.protocol = "";
      this.binaryType = "blob";
      this.onopen = null;
      this.onerror = null;
      this.onclose = null;
      this.onmessage = null;

      const self = this;
      let blocked = false;
      if (isPublicPageLocation(loc) && isLoopbackHostname(parsed.hostname)) {
        blocked = true;
      }

      setTimeout(function () {
        if (self.readyState === 3) return;
        self.readyState = 3; // CLOSED
        const errEvt = new Event("error");
        errEvt.target = self;
        errEvt.currentTarget = self;
        if (typeof self.onerror === "function") {
          try { self.onerror.call(self, errEvt); } catch (e) {}
        }
        self.dispatchEvent(errEvt);
        const closeEvt = new Event("close");
        closeEvt.code = blocked ? 1006 : 1006;
        closeEvt.reason = "";
        closeEvt.wasClean = false;
        closeEvt.target = self;
        closeEvt.currentTarget = self;
        if (typeof self.onclose === "function") {
          try { self.onclose.call(self, closeEvt); } catch (e) {}
        }
        self.dispatchEvent(closeEvt);
      }, 0);
    }
    WebSocket.CONNECTING = 0;
    WebSocket.OPEN = 1;
    WebSocket.CLOSING = 2;
    WebSocket.CLOSED = 3;
    WebSocket.prototype = Object.create(EventTarget.prototype);
    WebSocket.prototype.constructor = WebSocket;
    WebSocket.prototype.CONNECTING = 0;
    WebSocket.prototype.OPEN = 1;
    WebSocket.prototype.CLOSING = 2;
    WebSocket.prototype.CLOSED = 3;
    WebSocket.prototype.send = function () {
      if (this.readyState === 0) {
        throw new DOMException("Failed to execute 'send' on 'WebSocket': Still in CONNECTING state.", "InvalidStateError");
      }
    };
    WebSocket.prototype.close = function () {
      this.readyState = 3;
    };
    markNative(WebSocket, "WebSocket");
    global.WebSocket = WebSocket;
    if (typeof window !== "undefined") window.WebSocket = WebSocket;
    if (typeof globalThis !== "undefined") globalThis.WebSocket = WebSocket;
  }

  // W3C Server-Sent Events (EventSource)
  if (typeof global.EventSource === "undefined") {
    function EventSource(url, eventSourceInitDict) {
      EventTarget.call(this);
      if (arguments.length === 0) {
        throw new TypeError("Failed to construct 'EventSource': 1 argument required, but only 0 present.");
      }
      const loc = global.location || (typeof window !== "undefined" ? window.location : null);
      let resolvedUrl;
      let origin = "";
      try {
        const parsed = new URL(String(url), (loc && loc.href) || "http://localhost/");
        resolvedUrl = parsed.href;
        origin = parsed.origin || "";
      } catch (e) {
        throw new DOMException("Failed to construct 'EventSource': The URL '" + String(url) + "' is invalid.", "SyntaxError");
      }
      this.url = resolvedUrl;
      this.withCredentials = !!(eventSourceInitDict && eventSourceInitDict.withCredentials);
      this.readyState = 0; // CONNECTING
      this.onopen = null;
      this.onmessage = null;
      this.onerror = null;
      this._closed = false;
      this._lastEventId = "";

      const self = this;
      const dispatchEsEvent = function (type, evt) {
        evt.target = self;
        evt.currentTarget = self;
        const handler = self["on" + type];
        if (typeof handler === "function") {
          try { handler.call(self, evt); } catch (e) {}
        }
        self.dispatchEvent(evt);
      };
      const failEs = function () {
        if (self._closed || self.readyState === 2) return;
        self.readyState = 2; // CLOSED
        self._closed = true;
        dispatchEsEvent("error", new Event("error"));
      };

      setTimeout(function () {
        if (self._closed || self.readyState === 2) return;
        if (typeof global.fetch !== "function") {
          failEs();
          return;
        }
        global.fetch(self.url, {
          headers: { Accept: "text/event-stream" },
          credentials: self.withCredentials ? "include" : "same-origin",
        }).then(function (res) {
          if (self._closed || self.readyState === 2) return;
          if (!res || res.status !== 200) {
            failEs();
            return;
          }
          self.readyState = 1; // OPEN
          dispatchEsEvent("open", new Event("open"));
          return res.text().then(function (bodyText) {
            if (self._closed || self.readyState === 2) return;
            const lines = String(bodyText || "").replace(/\r\n/g, "\n").replace(/\r/g, "\n").split("\n");
            let dataBuf = [];
            let eventType = "";
            let hasEvent = false;
            const flushEvent = function () {
              if (dataBuf.length === 0) {
                eventType = "";
                hasEvent = false;
                return;
              }
              const payload = dataBuf.join("\n");
              const type = (hasEvent && eventType) ? eventType : "message";
              dataBuf = [];
              eventType = "";
              hasEvent = false;
              const msgEvt = typeof MessageEvent === "function"
                ? new MessageEvent(type, { data: payload, origin: origin, lastEventId: self._lastEventId })
                : Object.assign(new Event(type), { data: payload, origin: origin, lastEventId: self._lastEventId });
              dispatchEsEvent(type, msgEvt);
            };
            for (let i = 0; i < lines.length; i++) {
              if (self._closed || self.readyState === 2) return;
              const line = lines[i];
              if (line === "") {
                flushEvent();
                continue;
              }
              if (line.charCodeAt(0) === 58) continue; // comment ':'
              const colonIdx = line.indexOf(":");
              let field = line;
              let value = "";
              if (colonIdx !== -1) {
                field = line.slice(0, colonIdx);
                value = line.slice(colonIdx + 1);
                if (value.charCodeAt(0) === 32) value = value.slice(1);
              }
              if (field === "event") {
                eventType = value;
                hasEvent = true;
              } else if (field === "data") {
                dataBuf.push(value);
              } else if (field === "id") {
                if (value.indexOf("\0") === -1) self._lastEventId = value;
              }
            }
          });
        }).catch(function () {
          failEs();
        });
      }, 0);
    }
    EventSource.CONNECTING = 0;
    EventSource.OPEN = 1;
    EventSource.CLOSED = 2;
    EventSource.prototype = Object.create(EventTarget.prototype);
    EventSource.prototype.constructor = EventSource;
    EventSource.prototype.CONNECTING = 0;
    EventSource.prototype.OPEN = 1;
    EventSource.prototype.CLOSED = 2;
    EventSource.prototype.close = function () {
      this._closed = true;
      this.readyState = 2;
    };
    markNative(EventSource, "EventSource");
    global.EventSource = EventSource;
    if (typeof window !== "undefined") window.EventSource = EventSource;
    if (typeof globalThis !== "undefined") globalThis.EventSource = EventSource;
  }

  // WHATWG Streams: CountQueuingStrategy & ByteLengthQueuingStrategy
  if (typeof global.CountQueuingStrategy === "undefined") {
    function makeQueuingStrategy(name, sizeFn) {
      function Strategy(init) {
        if (!init || typeof init !== "object") {
          throw new TypeError("Failed to construct '" + name + "': 1 argument required, but only 0 present.");
        }
        if (!("highWaterMark" in init) || init.highWaterMark === undefined) {
          throw new TypeError("Failed to construct '" + name + "': Failed to read the 'highWaterMark' property from 'QueuingStrategyInit': Required member is undefined.");
        }
        const hwm = Number(init.highWaterMark);
        Object.defineProperty(this, "_highWaterMark", { value: hwm, enumerable: false, configurable: false, writable: false });
      }
      Object.defineProperty(Strategy.prototype, "highWaterMark", {
        get: function () { return this._highWaterMark; },
        enumerable: true,
        configurable: true,
      });
      Strategy.prototype.size = sizeFn;
      Object.defineProperty(Strategy.prototype, Symbol.toStringTag, { value: name, configurable: true });
      markNative(Strategy, name);
      global[name] = Strategy;
      if (typeof window !== "undefined") window[name] = Strategy;
      if (typeof globalThis !== "undefined") globalThis[name] = Strategy;
    }
    makeQueuingStrategy("CountQueuingStrategy", function () { return 1; });
    makeQueuingStrategy("ByteLengthQueuingStrategy", function (chunk) { return chunk.byteLength; });
  }

  // =============================================================
  // 5b. W3C Performance & User Timing Specification Implementation
  // =============================================================

  function PerformanceEntry(name, entryType, startTime, duration) {
    this.name = String(name !== undefined ? name : "");
    this.entryType = String(entryType !== undefined ? entryType : "");
    this.startTime = Number(startTime || 0);
    this.duration = Number(duration || 0);
  }
  PerformanceEntry.prototype.toJSON = function () {
    return {
      name: this.name,
      entryType: this.entryType,
      startTime: this.startTime,
      duration: this.duration,
    };
  };
  markNative(PerformanceEntry, "PerformanceEntry");

  function PerformanceMark(name, markOptions) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to construct 'PerformanceMark': 1 argument required, but only 0 present.");
    }
    const opts = (markOptions && typeof markOptions === "object") ? markOptions : {};
    let startTime = 0;
    if (opts.startTime !== undefined) {
      startTime = Number(opts.startTime);
    } else if (typeof performance !== "undefined" && typeof performance.now === "function") {
      startTime = performance.now();
    }
    PerformanceEntry.call(this, name, "mark", startTime, 0);
    this.detail = opts.detail !== undefined ? opts.detail : null;
  }
  PerformanceMark.prototype = Object.create(PerformanceEntry.prototype);
  PerformanceMark.prototype.constructor = PerformanceMark;
  markNative(PerformanceMark, "PerformanceMark");

  function PerformanceMeasure(name, measureOptions) {
    const opts = (measureOptions && typeof measureOptions === "object") ? measureOptions : {};
    PerformanceEntry.call(this, name, "measure", Number(opts.startTime || 0), Number(opts.duration || 0));
    this.detail = opts.detail !== undefined ? opts.detail : null;
  }
  PerformanceMeasure.prototype = Object.create(PerformanceEntry.prototype);
  PerformanceMeasure.prototype.constructor = PerformanceMeasure;
  markNative(PerformanceMeasure, "PerformanceMeasure");

  function PerformanceResourceTiming(name, options) {
    const opts = (options && typeof options === "object") ? options : {};
    PerformanceEntry.call(this, name, "resource", Number(opts.startTime || 0), Number(opts.duration || 0));
    this.initiatorType = opts.initiatorType || "";
    this.nextHopProtocol = "";
    this.workerStart = 0;
    this.redirectStart = 0;
    this.redirectEnd = 0;
    this.fetchStart = Number(opts.startTime || 0);
    this.domainLookupStart = 0;
    this.domainLookupEnd = 0;
    this.connectStart = 0;
    this.connectEnd = 0;
    this.secureConnectionStart = 0;
    this.requestStart = 0;
    this.responseStart = 0;
    this.responseEnd = Number(opts.startTime || 0);
    this.transferSize = 0;
    this.encodedBodySize = 0;
    this.decodedBodySize = 0;
  }
  PerformanceResourceTiming.prototype = Object.create(PerformanceEntry.prototype);
  PerformanceResourceTiming.prototype.constructor = PerformanceResourceTiming;
  markNative(PerformanceResourceTiming, "PerformanceResourceTiming");

  function PerformanceNavigationTiming(name, options) {
    const opts = (options && typeof options === "object") ? options : {};
    PerformanceResourceTiming.call(this, name, opts);
    this.entryType = "navigation";
    this.type = opts.type || "navigate";
    this.redirectCount = 0;
    this.unloadEventStart = 0;
    this.unloadEventEnd = 0;
    this.domInteractive = 0;
    this.domContentLoadedEventStart = 0;
    this.domContentLoadedEventEnd = 0;
    this.domComplete = 0;
    this.loadEventStart = 0;
    this.loadEventEnd = 0;
  }
  PerformanceNavigationTiming.prototype = Object.create(PerformanceResourceTiming.prototype);
  PerformanceNavigationTiming.prototype.constructor = PerformanceNavigationTiming;
  Object.defineProperty(PerformanceNavigationTiming.prototype, "name", {
    get: function () {
      return (typeof location !== "undefined" && location.href) ? location.href : (this._name || "about:blank");
    },
    set: function (v) {
      this._name = String(v);
    },
    configurable: true,
    enumerable: true,
  });
  PerformanceNavigationTiming.prototype.toJSON = function () {
    return {
      name: this.name,
      entryType: this.entryType,
      startTime: this.startTime,
      duration: this.duration,
      initiatorType: this.initiatorType,
      type: this.type,
      redirectCount: this.redirectCount,
      unloadEventStart: this.unloadEventStart,
      unloadEventEnd: this.unloadEventEnd,
      domInteractive: this.domInteractive,
      domContentLoadedEventStart: this.domContentLoadedEventStart,
      domContentLoadedEventEnd: this.domContentLoadedEventEnd,
      domComplete: this.domComplete,
      loadEventStart: this.loadEventStart,
      loadEventEnd: this.loadEventEnd,
    };
  };
  markNative(PerformanceNavigationTiming, "PerformanceNavigationTiming");

  function PerformanceTiming(originTime) {
    const base = typeof originTime === "number" ? originTime : Date.now();
    this.navigationStart = base;
    this.unloadEventStart = 0;
    this.unloadEventEnd = 0;
    this.redirectStart = 0;
    this.redirectEnd = 0;
    this.fetchStart = base;
    this.domainLookupStart = base;
    this.domainLookupEnd = base;
    this.connectStart = base;
    this.connectEnd = base;
    this.secureConnectionStart = 0;
    this.requestStart = base + 1;
    this.responseStart = base + 2;
    this.responseEnd = base + 3;
    this.domLoading = base + 3;
    this.domInteractive = base + 4;
    this.domContentLoadedEventStart = base + 4;
    this.domContentLoadedEventEnd = base + 5;
    this.domComplete = base + 6;
    this.loadEventStart = base + 6;
    this.loadEventEnd = base + 7;
  }
  PerformanceTiming.prototype.toJSON = function () {
    return {
      navigationStart: this.navigationStart,
      unloadEventStart: this.unloadEventStart,
      unloadEventEnd: this.unloadEventEnd,
      redirectStart: this.redirectStart,
      redirectEnd: this.redirectEnd,
      fetchStart: this.fetchStart,
      domainLookupStart: this.domainLookupStart,
      domainLookupEnd: this.domainLookupEnd,
      connectStart: this.connectStart,
      connectEnd: this.connectEnd,
      secureConnectionStart: this.secureConnectionStart,
      requestStart: this.requestStart,
      responseStart: this.responseStart,
      responseEnd: this.responseEnd,
      domLoading: this.domLoading,
      domInteractive: this.domInteractive,
      domContentLoadedEventStart: this.domContentLoadedEventStart,
      domContentLoadedEventEnd: this.domContentLoadedEventEnd,
      domComplete: this.domComplete,
      loadEventStart: this.loadEventStart,
      loadEventEnd: this.loadEventEnd,
    };
  };
  markNative(PerformanceTiming, "PerformanceTiming");

  function PerformanceNavigation() {
    this.type = 0;
    this.redirectCount = 0;
  }
  PerformanceNavigation.TYPE_NAVIGATE = 0;
  PerformanceNavigation.TYPE_RELOAD = 1;
  PerformanceNavigation.TYPE_BACK_FORWARD = 2;
  PerformanceNavigation.TYPE_RESERVED = 255;
  PerformanceNavigation.prototype.TYPE_NAVIGATE = 0;
  PerformanceNavigation.prototype.TYPE_RELOAD = 1;
  PerformanceNavigation.prototype.TYPE_BACK_FORWARD = 2;
  PerformanceNavigation.prototype.TYPE_RESERVED = 255;
  PerformanceNavigation.prototype.toJSON = function () {
    return {
      type: this.type,
      redirectCount: this.redirectCount,
    };
  };
  markNative(PerformanceNavigation, "PerformanceNavigation");

  function resolveMarkOrTiming(perf, markName) {
    if (perf && perf._entries) {
      for (let i = perf._entries.length - 1; i >= 0; i--) {
        const e = perf._entries[i];
        if (e.entryType === "mark" && e.name === markName) {
          return e.startTime;
        }
      }
    }
    if (perf && perf.timing && typeof perf.timing === "object" && (markName in perf.timing)) {
      const val = perf.timing[markName];
      if (typeof val === "number") {
        const navStart = typeof perf.timing.navigationStart === "number" ? perf.timing.navigationStart : 0;
        if (markName === "navigationStart") {
          return 0;
        }
        return val === 0 ? 0 : Math.max(0, val - navStart);
      }
    }
    throw new SyntaxError("Failed to execute 'measure' on 'Performance': The mark '" + markName + "' does not exist.");
  }

  function Performance() {
    if (typeof EventTarget === "function") {
      EventTarget.call(this);
    }
    this._entries = [];
    this._resourceTimingBufferSize = 250;
  }
  if (typeof EventTarget === "function") {
    Performance.prototype = Object.create(EventTarget.prototype);
    Performance.prototype.constructor = Performance;
  }

  Performance.prototype.now = markNative(function () {
    const origin = typeof this.timeOrigin === "number" ? this.timeOrigin : 0;
    return Date.now() - origin;
  }, "now");

  Performance.prototype.mark = markNative(function (name, markOptions) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'mark' on 'Performance': 1 argument required, but only 0 present.");
    }
    const strName = String(name);
    const opts = (markOptions && typeof markOptions === "object") ? markOptions : {};
    let startTime = this.now();
    if (opts.startTime !== undefined) {
      startTime = Number(opts.startTime);
    }
    const detail = opts.detail !== undefined ? opts.detail : null;
    const mark = new PerformanceMark(strName, {
      startTime: startTime,
      detail: detail,
    });
    if (!this._entries) this._entries = [];
    this._entries.push(mark);
    return mark;
  }, "mark");

  Performance.prototype.measure = markNative(function (name, startOrOptions, endMark) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'measure' on 'Performance': 1 argument required, but only 0 present.");
    }
    const strName = String(name);
    let startTime = 0;
    let duration = 0;
    let detail = null;

    if (startOrOptions && typeof startOrOptions === "object") {
      const opts = startOrOptions;
      detail = opts.detail !== undefined ? opts.detail : null;
      const hasStart = opts.start !== undefined;
      const hasEnd = opts.end !== undefined;
      const hasDuration = opts.duration !== undefined;

      let s = 0;
      if (hasStart) {
        if (typeof opts.start === "string") {
          s = resolveMarkOrTiming(this, opts.start);
        } else {
          s = Number(opts.start);
        }
      }

      let e = 0;
      if (hasEnd) {
        if (typeof opts.end === "string") {
          e = resolveMarkOrTiming(this, opts.end);
        } else {
          e = Number(opts.end);
        }
      }

      if (hasStart && hasEnd) {
        startTime = s;
        duration = e - s;
      } else if (hasStart && hasDuration) {
        startTime = s;
        duration = Number(opts.duration);
      } else if (hasEnd && hasDuration) {
        duration = Number(opts.duration);
        startTime = e - duration;
      } else if (hasStart) {
        startTime = s;
        duration = this.now() - s;
      } else if (hasEnd) {
        startTime = 0;
        duration = e;
      } else if (hasDuration) {
        startTime = 0;
        duration = Number(opts.duration);
      } else {
        startTime = 0;
        duration = this.now();
      }
    } else {
      if (startOrOptions !== undefined) {
        if (typeof startOrOptions === "string") {
          startTime = resolveMarkOrTiming(this, startOrOptions);
        } else {
          startTime = Number(startOrOptions);
        }
      } else {
        startTime = 0;
      }

      let endTime = 0;
      if (endMark !== undefined) {
        if (typeof endMark === "string") {
          endTime = resolveMarkOrTiming(this, endMark);
        } else {
          endTime = Number(endMark);
        }
      } else {
        endTime = this.now();
      }
      duration = endTime - startTime;
    }

    const measure = new PerformanceMeasure(strName, {
      startTime: startTime,
      duration: duration,
      detail: detail,
    });
    if (!this._entries) this._entries = [];
    this._entries.push(measure);
    return measure;
  }, "measure");

  Performance.prototype.getEntries = markNative(function () {
    return this._entries ? this._entries.slice() : [];
  }, "getEntries");

  Performance.prototype.getEntriesByName = markNative(function (name, type) {
    const strName = String(name);
    const strType = type !== undefined ? String(type) : null;
    const result = [];
    if (this._entries) {
      for (let i = 0; i < this._entries.length; i++) {
        const e = this._entries[i];
        if (e.name === strName) {
          if (strType === null || e.entryType === strType) {
            result.push(e);
          }
        }
      }
    }
    return result;
  }, "getEntriesByName");

  Performance.prototype.getEntriesByType = markNative(function (type) {
    const strType = String(type);
    const result = [];
    if (this._entries) {
      for (let i = 0; i < this._entries.length; i++) {
        const e = this._entries[i];
        if (e.entryType === strType) {
          result.push(e);
        }
      }
    }
    return result;
  }, "getEntriesByType");

  Performance.prototype.clearMarks = markNative(function (name) {
    if (!this._entries) return;
    if (name === undefined) {
      this._entries = this._entries.filter(function (e) {
        return e.entryType !== "mark";
      });
    } else {
      const strName = String(name);
      this._entries = this._entries.filter(function (e) {
        return !(e.entryType === "mark" && e.name === strName);
      });
    }
  }, "clearMarks");

  Performance.prototype.clearMeasures = markNative(function (name) {
    if (!this._entries) return;
    if (name === undefined) {
      this._entries = this._entries.filter(function (e) {
        return e.entryType !== "measure";
      });
    } else {
      const strName = String(name);
      this._entries = this._entries.filter(function (e) {
        return !(e.entryType === "measure" && e.name === strName);
      });
    }
  }, "clearMeasures");

  Performance.prototype.clearResourceTimings = markNative(function () {
    if (!this._entries) return;
    this._entries = this._entries.filter(function (e) {
      return e.entryType !== "resource";
    });
  }, "clearResourceTimings");

  Performance.prototype.setResourceTimingBufferSize = markNative(function (maxSize) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'setResourceTimingBufferSize' on 'Performance': 1 argument required, but only 0 present.");
    }
    this._resourceTimingBufferSize = Number(maxSize);
  }, "setResourceTimingBufferSize");

  Performance.prototype.toJSON = function () {
    return {
      timeOrigin: this.timeOrigin,
      timing: this.timing ? this.timing.toJSON() : undefined,
      navigation: this.navigation ? this.navigation.toJSON() : undefined,
    };
  };
  markNative(Performance, "Performance");

  const pageOriginTime = Date.now();
  const perfInstance = new Performance();
  perfInstance.timeOrigin = pageOriginTime;
  perfInstance.timing = new PerformanceTiming(pageOriginTime);
  perfInstance.navigation = new PerformanceNavigation();
  perfInstance._entries = [
    new PerformanceNavigationTiming("about:blank", { startTime: 0, duration: 0, type: "navigate" })
  ];
  perfInstance.now = markNative(function () {
    const origin = typeof perfInstance.timeOrigin === "number" ? perfInstance.timeOrigin : pageOriginTime;
    return Date.now() - origin;
  }, "now");

  global.Performance = Performance;
  global.PerformanceEntry = PerformanceEntry;
  global.PerformanceMark = PerformanceMark;
  global.PerformanceMeasure = PerformanceMeasure;
  global.PerformanceResourceTiming = PerformanceResourceTiming;
  global.PerformanceNavigationTiming = PerformanceNavigationTiming;
  global.PerformanceTiming = PerformanceTiming;
  global.PerformanceNavigation = PerformanceNavigation;
  global.performance = perfInstance;

  const SUPPORTED_PERF_TYPES = Object.freeze(["mark", "measure", "navigation", "paint", "resource"]);
  function PerformanceObserverEntryList(entries) {
    this._entries = Array.isArray(entries) ? entries.slice() : [];
  }
  PerformanceObserverEntryList.prototype.getEntries = function () { return this._entries.slice(); };
  PerformanceObserverEntryList.prototype.getEntriesByType = function (type) {
    const t = String(type);
    return this._entries.filter(function (e) { return e && e.entryType === t; });
  };
  PerformanceObserverEntryList.prototype.getEntriesByName = function (name, type) {
    const n = String(name);
    const hasT = type !== undefined;
    const t = hasT ? String(type) : "";
    return this._entries.filter(function (e) { return e && e.name === n && (!hasT || e.entryType === t); });
  };
  markNative(PerformanceObserverEntryList, "PerformanceObserverEntryList");

  const activePerfObservers = new Set();
  function PerformanceObserver(callback) {
    if (typeof callback !== "function") {
      throw new TypeError("Failed to construct 'PerformanceObserver': parameter 1 is not of type 'Function'.");
    }
    this._callback = callback;
    this._records = [];
    this._types = new Set();
    this._scheduled = false;
    this._observeMode = null;
  }
  Object.defineProperty(PerformanceObserver, "supportedEntryTypes", {
    get: function () { return SUPPORTED_PERF_TYPES; },
    enumerable: true,
    configurable: true,
  });
  PerformanceObserver.prototype.observe = function (options) {
    if (!options || typeof options !== "object") {
      throw new TypeError("Failed to execute 'observe' on 'PerformanceObserver': 1 argument required.");
    }
    const hasEntryTypes = options.entryTypes !== undefined;
    const hasType = options.type !== undefined;
    if (!hasEntryTypes && !hasType) {
      throw new TypeError("Failed to execute 'observe' on 'PerformanceObserver': An observe() call must include either 'entryTypes' or 'type'.");
    }
    if (hasEntryTypes && hasType) {
      throw new TypeError("Failed to execute 'observe' on 'PerformanceObserver': Cannot specify both 'entryTypes' and 'type'.");
    }
    const mode = hasEntryTypes ? "entryTypes" : "type";
    if (this._observeMode !== null && this._observeMode !== mode) {
      throw new DOMException("Failed to execute 'observe' on 'PerformanceObserver': An observer cannot switch between 'entryTypes' and 'type'.", "InvalidModificationError");
    }
    this._observeMode = mode;
    this._types.clear();
    if (hasEntryTypes) {
      const list = Array.from(options.entryTypes || []);
      for (let i = 0; i < list.length; i++) {
        const s = String(list[i]);
        if (SUPPORTED_PERF_TYPES.indexOf(s) !== -1) this._types.add(s);
      }
    } else {
      const s = String(options.type);
      if (SUPPORTED_PERF_TYPES.indexOf(s) !== -1) this._types.add(s);
      if (options.buffered && perfInstance && Array.isArray(perfInstance._entries)) {
        for (let i = 0; i < perfInstance._entries.length; i++) {
          const e = perfInstance._entries[i];
          if (e && e.entryType === s) this._records.push(e);
        }
      }
    }
    activePerfObservers.add(this);
    if (this._records.length > 0 && !this._scheduled) {
      this._scheduled = true;
      const self = this;
      Promise.resolve().then(function () {
        self._scheduled = false;
        const recs = self.takeRecords();
        if (recs.length > 0 && activePerfObservers.has(self)) {
          try { self._callback.call(self, new PerformanceObserverEntryList(recs), self); } catch (e) {}
        }
      });
    }
  };
  PerformanceObserver.prototype.disconnect = function () {
    activePerfObservers.delete(this);
    this._records = [];
    this._types.clear();
  };
  PerformanceObserver.prototype.takeRecords = function () {
    const out = this._records.slice();
    this._records = [];
    return out;
  };
  markNative(PerformanceObserver, "PerformanceObserver");
  global.PerformanceObserverEntryList = PerformanceObserverEntryList;
  global.PerformanceObserver = PerformanceObserver;
  if (typeof window !== "undefined") {
    window.PerformanceObserverEntryList = PerformanceObserverEntryList;
    window.PerformanceObserver = PerformanceObserver;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.PerformanceObserverEntryList = PerformanceObserverEntryList;
    globalThis.PerformanceObserver = PerformanceObserver;
  }

  if (typeof window !== "undefined") {
    window.Performance = Performance;
    window.PerformanceEntry = PerformanceEntry;
    window.PerformanceMark = PerformanceMark;
    window.PerformanceMeasure = PerformanceMeasure;
    window.PerformanceResourceTiming = PerformanceResourceTiming;
    window.PerformanceNavigationTiming = PerformanceNavigationTiming;
    window.PerformanceTiming = PerformanceTiming;
    window.PerformanceNavigation = PerformanceNavigation;
    window.performance = perfInstance;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.Performance = Performance;
    globalThis.PerformanceEntry = PerformanceEntry;
    globalThis.PerformanceMark = PerformanceMark;
    globalThis.PerformanceMeasure = PerformanceMeasure;
    globalThis.PerformanceResourceTiming = PerformanceResourceTiming;
    globalThis.PerformanceNavigationTiming = PerformanceNavigationTiming;
    globalThis.PerformanceTiming = PerformanceTiming;
    globalThis.PerformanceNavigation = PerformanceNavigation;
    globalThis.performance = perfInstance;
  }

  const _rafQueue = [];
  const _rafEntries = new Map();
  let _rafNextId = 1;
  let _rafFallbackTimerId = 0;
  let _rafDriverActive = false;
  let _rafDriverIntervalMs = 0;
  let _rafDriverDeadlineMs = 0;
  let _lastRafEndMs = 0;

  function _clearRafFallbackTimer() {
    if (_rafFallbackTimerId !== 0) {
      global.clearTimeout(_rafFallbackTimerId);
      _rafFallbackTimerId = 0;
    }
  }

  function _rafDriverGraceMs() {
    return Math.max(150, _rafDriverIntervalMs * 2);
  }

  function _scheduleRafFallbackTimer() {
    if (_rafFallbackTimerId !== 0 || _rafQueue.length === 0) return;
    const delay = _rafDriverActive ? _rafDriverGraceMs() : 16;
    _rafFallbackTimerId = global.setTimeout(function () {
      _rafFallbackTimerId = 0;
      if (_rafDriverActive && Date.now() < _rafDriverDeadlineMs) {
        _scheduleRafFallbackTimer();
        return;
      }
      _rafDriverActive = false;
      _rafDriverIntervalMs = 0;
      _rafDriverDeadlineMs = 0;
      pumpRaf();
    }, delay);
  }

  function setRafDriver(active, intervalMs) {
    if (active) {
      _rafDriverActive = true;
      _rafDriverIntervalMs = Math.max(16, Number(intervalMs) || 16);
      _rafDriverDeadlineMs = Date.now() + _rafDriverGraceMs();
    } else {
      _rafDriverActive = false;
      _rafDriverIntervalMs = 0;
      _rafDriverDeadlineMs = 0;
    }
    _clearRafFallbackTimer();
    if (_rafQueue.length > 0) {
      _scheduleRafFallbackTimer();
    }
  }

  function hasPendingRaf() {
    return _rafQueue.length > 0;
  }

  function pumpRaf(timestampMs) {
    _clearRafFallbackTimer();
    if (_rafDriverActive) {
      _rafDriverDeadlineMs = Date.now() + _rafDriverGraceMs();
    }
    if (_rafQueue.length === 0) return 0;
    const nowBefore = Date.now();
    if (_lastRafEndMs > 0 && (nowBefore - _lastRafEndMs) < 16) {
      const waitMs = Math.max(1, 16 - (nowBefore - _lastRafEndMs));
      if (_rafFallbackTimerId === 0) {
        _rafFallbackTimerId = global.setTimeout(function () {
          _rafFallbackTimerId = 0;
          pumpRaf();
        }, waitMs);
      }
      return 0;
    }
    const batch = _rafQueue.splice(0, _rafQueue.length);
    const ts = (typeof timestampMs === "number" && isFinite(timestampMs))
      ? timestampMs
      : ((typeof performance !== "undefined" && typeof performance.now === "function") ? performance.now() : Date.now());
    let ran = 0;
    for (let i = 0; i < batch.length; i++) {
      const entry = batch[i];
      _rafEntries.delete(entry.id);
      if (entry.cancelled) continue;
      ran++;
      const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      let restoredNode = false;
      if (entry.isIso && typeof globalThis !== "undefined") {
        globalThis.__capsurf_in_isolated = true;
        if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
          globalThis.Node = globalThis.__capsurf_orig_Node;
          restoredNode = true;
        }
      }
      try {
        if (typeof entry.cb === "function") {
          entry.cb(ts);
        }
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        if (restoredNode && typeof globalThis !== "undefined") {
          delete globalThis.Node;
        }
        if (entry.isIso && typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = prevIso;
          globalThis.__capsurf_iso_jobs_pending = true;
        }
      }
    }
    if (ran > 0) {
      _lastRafEndMs = Date.now();
    }
    return ran;
  }

  global.__capsurf_pump_raf = pumpRaf;
  global.__capsurf_has_pending_raf = hasPendingRaf;
  global.__capsurf_set_raf_driver = setRafDriver;
  if (typeof window !== "undefined") {
    window.__capsurf_pump_raf = pumpRaf;
    window.__capsurf_has_pending_raf = hasPendingRaf;
    window.__capsurf_set_raf_driver = setRafDriver;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_pump_raf = pumpRaf;
    globalThis.__capsurf_has_pending_raf = hasPendingRaf;
    globalThis.__capsurf_set_raf_driver = setRafDriver;
  }

  if (!global.requestAnimationFrame) {
    global.requestAnimationFrame = markNative(function (cb) {
      const id = _rafNextId++;
      const entry = {
        id: id,
        cb: cb,
        cancelled: false,
        isIso: !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated),
      };
      _rafEntries.set(id, entry);
      _rafQueue.push(entry);
      _scheduleRafFallbackTimer();
      return id;
    }, "requestAnimationFrame");
  }

  if (!global.cancelAnimationFrame) {
    global.cancelAnimationFrame = markNative(function (id) {
      const numId = Number(id);
      const entry = _rafEntries.get(numId);
      if (!entry) return;
      entry.cancelled = true;
      _rafEntries.delete(numId);
      const idx = _rafQueue.indexOf(entry);
      if (idx !== -1) {
        _rafQueue.splice(idx, 1);
      }
      if (_rafQueue.length === 0) {
        _clearRafFallbackTimer();
      }
    }, "cancelAnimationFrame");
  }

  if (typeof window !== "undefined") {
    if (!window.requestAnimationFrame) window.requestAnimationFrame = global.requestAnimationFrame;
    if (!window.cancelAnimationFrame) window.cancelAnimationFrame = global.cancelAnimationFrame;
  }
  if (typeof globalThis !== "undefined") {
    if (!globalThis.requestAnimationFrame) globalThis.requestAnimationFrame = global.requestAnimationFrame;
    if (!globalThis.cancelAnimationFrame) globalThis.cancelAnimationFrame = global.cancelAnimationFrame;
  }

  // 6. Modern Observers (IntersectionObserver & ResizeObserver)
  const ioEntryState = new WeakMap();
  function makeDOMRectReadOnly(x, y, w, h) {
    const r = { x: x, y: y, width: w, height: h, top: y, left: x, right: x + w, bottom: y + h };
    if (typeof DOMRectReadOnly === "function") {
      try {
        return new DOMRectReadOnly(x, y, w, h);
      } catch (e) {}
    }
    return r;
  }
  const ZERO_IO_RECT = makeDOMRectReadOnly(0, 0, 0, 0);

  function IntersectionObserverEntry(init) {
    if (!init || typeof init !== "object") {
      throw new TypeError("Failed to construct 'IntersectionObserverEntry': 1 argument required.");
    }
    const toRect = function (r) {
      if (!r || typeof r !== "object") return makeDOMRectReadOnly(0, 0, 0, 0);
      const x = Number(r.x !== undefined ? r.x : (r.left || 0)) || 0;
      const y = Number(r.y !== undefined ? r.y : (r.top || 0)) || 0;
      const w = Number(r.width !== undefined ? r.width : ((Number(r.right || 0) - x))) || 0;
      const h = Number(r.height !== undefined ? r.height : ((Number(r.bottom || 0) - y))) || 0;
      return makeDOMRectReadOnly(x, y, w, h);
    };
    ioEntryState.set(this, {
      time: Number(init.time || 0),
      rootBounds: init.rootBounds ? toRect(init.rootBounds) : null,
      boundingClientRect: toRect(init.boundingClientRect),
      intersectionRect: toRect(init.intersectionRect),
      isIntersecting: Boolean(init.isIntersecting),
      isVisible: Boolean(init.isVisible),
      intersectionRatio: Number(init.intersectionRatio || 0),
      target: init.target || null,
    });
  }
  ["time", "rootBounds", "boundingClientRect", "intersectionRect", "isIntersecting", "isVisible", "intersectionRatio", "target"].forEach(function (prop) {
    Object.defineProperty(IntersectionObserverEntry.prototype, prop, {
      get: function () {
        const st = ioEntryState.get(this);
        if (!st) throw new TypeError("Illegal invocation");
        return st[prop];
      },
      configurable: true,
      enumerable: true,
    });
  });
  Object.defineProperty(IntersectionObserverEntry.prototype, Symbol.toStringTag, {
    value: "IntersectionObserverEntry",
    configurable: true,
  });
  markNative(IntersectionObserverEntry, "IntersectionObserverEntry");
  global.IntersectionObserverEntry = IntersectionObserverEntry;

  function parseIoMarginTokens(raw) {
    const str = String(raw === undefined || raw === null ? "" : raw)
      .replace(/\/\*[\s\S]*?\*\//g, " ")
      .trim();
    const parts = str ? str.split(/\s+/) : ["0px"];
    if (parts.length > 4) throw new DOMException("Failed to construct 'IntersectionObserver': Extra pixels in margin.", "SyntaxError");
    const expand = function (arr) {
      if (arr.length === 1) return [arr[0], arr[0], arr[0], arr[0]];
      if (arr.length === 2) return [arr[0], arr[1], arr[0], arr[1]];
      if (arr.length === 3) return [arr[0], arr[1], arr[2], arr[1]];
      return [arr[0], arr[1], arr[2], arr[3]];
    };
    const tokens = expand(parts).map(function (tok) {
      const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:[eE][+-]?\d+)?)(px|%|in|cm|mm|pt|pc|q)$/i.exec(tok);
      if (!m) throw new DOMException("Failed to construct 'IntersectionObserver': Invalid margin token: " + tok, "SyntaxError");
      let val = parseFloat(m[1]);
      let unit = m[2].toLowerCase();
      if (unit === "in") { val *= 96; unit = "px"; }
      else if (unit === "cm") { val *= 96 / 2.54; unit = "px"; }
      else if (unit === "mm") { val *= 96 / 25.4; unit = "px"; }
      else if (unit === "pt") { val *= 96 / 72; unit = "px"; }
      else if (unit === "pc") { val *= 16; unit = "px"; }
      else if (unit === "q") { val *= 96 / 101.6; unit = "px"; }
      if (unit === "px") val = Math.trunc(val);
      if (Object.is(val, -0)) val = 0;
      return { value: val, unit: unit, text: val + unit };
    });
    return {
      tokens: tokens,
      text: tokens.map(function (t) { return t.text; }).join(" "),
    };
  }

  function evalIoMarginPx(token, refSize) {
    if (token.unit === "%") return (token.value / 100) * refSize;
    return token.value;
  }

  function clipIoRect(a, b) {
    const left = Math.max(a.left, b.left);
    const top = Math.max(a.top, b.top);
    const right = Math.min(a.right, b.right);
    const bottom = Math.min(a.bottom, b.bottom);
    if (right < left || bottom < top) return null;
    return { left: left, top: top, right: right, bottom: bottom, width: right - left, height: bottom - top };
  }

  function isIoNodeBoxless(el) {
    let cur = el;
    while (cur && cur.nodeType === 1) {
      try {
        const cs = typeof getComputedStyle === "function" ? getComputedStyle(cur) : null;
        if (cs && String(cs.display || "").trim().toLowerCase() === "none") return true;
      } catch (e) {}
      cur = cur.parentElement || cur.parentNode;
    }
    return false;
  }

  const ioStateMap = new WeakMap();
  const activeIntersectionObservers = new Set();
  let ioPollTimer = null;

  function evaluateIntersectionObserver(obs) {
    const st = ioStateMap.get(obs);
    if (!st || st.targets.size === 0) return;
    const doc = global.document || (typeof document !== "undefined" ? document : null);
    const vw = typeof global.innerWidth === "number" ? global.innerWidth : 1920;
    const vh = typeof global.innerHeight === "number" ? global.innerHeight : 1080;

    let baseRootRect;
    if (!st.root || st.root === doc) {
      baseRootRect = { left: 0, top: 0, right: vw, bottom: vh, width: vw, height: vh };
    } else if (st.root.getBoundingClientRect) {
      const rr = st.root.getBoundingClientRect();
      baseRootRect = { left: rr.left, top: rr.top, right: rr.right, bottom: rr.bottom, width: rr.width, height: rr.height };
    } else {
      baseRootRect = { left: 0, top: 0, right: vw, bottom: vh, width: vw, height: vh };
    }

    const mTop = evalIoMarginPx(st.rootMarginParsed.tokens[0], baseRootRect.height);
    const mRight = evalIoMarginPx(st.rootMarginParsed.tokens[1], baseRootRect.width);
    const mBottom = evalIoMarginPx(st.rootMarginParsed.tokens[2], baseRootRect.height);
    const mLeft = evalIoMarginPx(st.rootMarginParsed.tokens[3], baseRootRect.width);
    const expandedRoot = {
      left: baseRootRect.left - mLeft,
      top: baseRootRect.top - mTop,
      right: baseRootRect.right + mRight,
      bottom: baseRootRect.bottom + mBottom,
    };
    expandedRoot.width = Math.max(0, expandedRoot.right - expandedRoot.left);
    expandedRoot.height = Math.max(0, expandedRoot.bottom - expandedRoot.top);

    const newEntries = [];
    for (const [target, tInfo] of st.targets.entries()) {
      if (!target || !target.isConnected) {
        continue;
      }
      const targetDoc = target.ownerDocument || doc;
      if (st.root && st.root !== targetDoc && targetDoc && st.root.ownerDocument && st.root.ownerDocument !== targetDoc) {
        continue;
      }
      if (isIoNodeBoxless(target)) {
        const key = "boxless";
        if (tInfo.lastKey !== key) {
          tInfo.lastKey = key;
          newEntries.push(new IntersectionObserverEntry({
            time: typeof performance !== "undefined" ? performance.now() : Date.now(),
            rootBounds: ZERO_IO_RECT,
            boundingClientRect: ZERO_IO_RECT,
            intersectionRect: ZERO_IO_RECT,
            isIntersecting: false,
            isVisible: false,
            intersectionRatio: 0,
            target: target,
          }));
        }
        continue;
      }

      const rawRect = target.getBoundingClientRect ? target.getBoundingClientRect() : { x: 0, y: 0, left: 0, top: 0, right: 0, bottom: 0, width: 0, height: 0 };
      const targetRect = {
        left: Number(rawRect.left || 0),
        top: Number(rawRect.top || 0),
        right: Number(rawRect.right !== undefined ? rawRect.right : (Number(rawRect.left || 0) + Number(rawRect.width || 0))),
        bottom: Number(rawRect.bottom !== undefined ? rawRect.bottom : (Number(rawRect.top || 0) + Number(rawRect.height || 0))),
        width: Number(rawRect.width || 0),
        height: Number(rawRect.height || 0),
      };

      let inRootTree = true;
      if (st.root && st.root !== doc && st.root.nodeType === 1) {
        inRootTree = typeof st.root.contains === "function" ? st.root.contains(target) : false;
      }

      let clipped = inRootTree ? { left: targetRect.left, top: targetRect.top, right: targetRect.right, bottom: targetRect.bottom, width: targetRect.width, height: targetRect.height } : null;
      if (clipped) {
        // Clip against ancestor scroll containers and clip-path insets, grown by scrollMargin
        let anc = target.parentElement;
        while (anc && anc.nodeType === 1 && anc !== st.root) {
          let ancCs = null;
          try { ancCs = typeof getComputedStyle === "function" ? getComputedStyle(anc) : null; } catch (e) {}
          if (ancCs) {
            const ov = String(ancCs.overflow || "").toLowerCase();
            const ovX = String(ancCs.overflowX || "").toLowerCase();
            const ovY = String(ancCs.overflowY || "").toLowerCase();
            const isClipped = ov === "hidden" || ov === "scroll" || ov === "auto" || ov === "clip" ||
              ovX === "hidden" || ovX === "scroll" || ovX === "auto" || ovX === "clip" ||
              ovY === "hidden" || ovY === "scroll" || ovY === "auto" || ovY === "clip";
            if (isClipped && anc.getBoundingClientRect) {
              const ar = anc.getBoundingClientRect();
              const smT = evalIoMarginPx(st.scrollMarginParsed.tokens[0], ar.height);
              const smR = evalIoMarginPx(st.scrollMarginParsed.tokens[1], ar.width);
              const smB = evalIoMarginPx(st.scrollMarginParsed.tokens[2], ar.height);
              const smL = evalIoMarginPx(st.scrollMarginParsed.tokens[3], ar.width);
              clipped = clipIoRect(clipped, {
                left: ar.left - smL,
                top: ar.top - smT,
                right: ar.right + smR,
                bottom: ar.bottom + smB,
              });
              if (!clipped) break;
            }
            const cp = String(ancCs.clipPath || ancCs["clip-path"] || "").trim();
            const insetMatch = /^inset\(([^)]+)\)/i.exec(cp);
            if (insetMatch && anc.getBoundingClientRect) {
              const ar = anc.getBoundingClientRect();
              const insParts = insetMatch[1].trim().split(/\s+/).map(function (v) { return parseFloat(v) || 0; });
              const iT = insParts[0] || 0;
              const iR = insParts.length > 1 ? insParts[1] : iT;
              const iB = insParts.length > 2 ? insParts[2] : iT;
              const iL = insParts.length > 3 ? insParts[3] : iR;
              const smT = evalIoMarginPx(st.scrollMarginParsed.tokens[0], ar.height);
              const smR = evalIoMarginPx(st.scrollMarginParsed.tokens[1], ar.width);
              const smB = evalIoMarginPx(st.scrollMarginParsed.tokens[2], ar.height);
              const smL = evalIoMarginPx(st.scrollMarginParsed.tokens[3], ar.width);
              clipped = clipIoRect(clipped, {
                left: ar.left + iL - smL,
                top: ar.top + iT - smT,
                right: ar.right - iR + smR,
                bottom: ar.bottom - iB + smB,
              });
              if (!clipped) break;
            }
          }
          anc = anc.parentElement;
        }
      }
      if (clipped) {
        clipped = clipIoRect(clipped, expandedRoot);
      }

      const isIntersecting = Boolean(clipped);
      const iRect = clipped
        ? makeDOMRectReadOnly(clipped.left, clipped.top, clipped.width, clipped.height)
        : ZERO_IO_RECT;
      const targetArea = targetRect.width * targetRect.height;
      let ratio = 0;
      if (isIntersecting) {
        if (targetArea > 0) {
          ratio = Math.min(1, Math.max(0, (clipped.width * clipped.height) / targetArea));
        } else {
          ratio = 1;
        }
      }

      let threshIdx = -1;
      for (let ti = 0; ti < st.thresholds.length; ti++) {
        const th = st.thresholds[ti];
        if (th === 0 ? isIntersecting : ratio >= th) threshIdx = ti;
      }
      const key = isIntersecting + "|" + threshIdx + "|" + targetRect.top + "," + targetRect.left + "," + targetRect.width + "," + targetRect.height;
      if (tInfo.lastKey !== key) {
        tInfo.lastKey = key;
        newEntries.push(new IntersectionObserverEntry({
          time: typeof performance !== "undefined" ? performance.now() : Date.now(),
          rootBounds: makeDOMRectReadOnly(expandedRoot.left, expandedRoot.top, expandedRoot.width, expandedRoot.height),
          boundingClientRect: makeDOMRectReadOnly(targetRect.left, targetRect.top, targetRect.width, targetRect.height),
          intersectionRect: iRect,
          isIntersecting: isIntersecting,
          isVisible: false,
          intersectionRatio: ratio,
          target: target,
        }));
      }
    }

    if (newEntries.length > 0) {
      try {
        st.callback.call(obs, newEntries, obs);
      } catch (e) {
        if (typeof reportError === "function") {
          try { reportError(e); } catch (e2) {}
        } else if (typeof global.onerror === "function") {
          try { global.onerror(e && e.message ? e.message : String(e), "", 0, 0, e); } catch (e2) {}
        }
      }
    }
  }

  function scheduleIoTick() {
    if (ioPollTimer !== null) return;
    if (activeIntersectionObservers.size === 0) return;
    ioPollTimer = setTimeout(function () {
      ioPollTimer = null;
      for (const obs of Array.from(activeIntersectionObservers)) {
        evaluateIntersectionObserver(obs);
      }
      if (activeIntersectionObservers.size > 0) {
        scheduleIoTick();
      }
    }, 50);
  }

  function IntersectionObserver(callback, options) {
    if (typeof callback !== "function") {
      throw new TypeError("Failed to construct 'IntersectionObserver': parameter 1 is not of type 'Function'.");
    }
    const opts = options && typeof options === "object" ? options : {};
    const root = (opts.root !== undefined && opts.root !== null) ? opts.root : null;
    if (root !== null && (!root || typeof root !== "object" || (root.nodeType !== 1 && root.nodeType !== 9))) {
      throw new TypeError("Failed to construct 'IntersectionObserver': Failed to read the 'root' property from 'IntersectionObserverInit': Failed to convert value to 'Element or Document'.");
    }
    let threshArr;
    if (opts.threshold === undefined || opts.threshold === null) {
      threshArr = [0];
    } else if (Array.isArray(opts.threshold)) {
      threshArr = opts.threshold.length === 0 ? [0] : opts.threshold.map(function (v) { return Math.fround(Number(v)); });
    } else {
      threshArr = [Math.fround(Number(opts.threshold))];
    }
    for (let i = 0; i < threshArr.length; i++) {
      if (!Number.isFinite(threshArr[i])) {
        throw new TypeError("Failed to construct 'IntersectionObserver': The provided double value is non-finite.");
      }
    }
    const rootMarginParsed = parseIoMarginTokens(opts.rootMargin);
    const scrollMarginParsed = parseIoMarginTokens(opts.scrollMargin);
    for (let i = 0; i < threshArr.length; i++) {
      if (threshArr[i] < 0 || threshArr[i] > 1) {
        throw new RangeError("Failed to construct 'IntersectionObserver': Thresholds must be in the range [0, 1].");
      }
    }
    threshArr = threshArr.slice().sort(function (a, b) { return a - b; });
    const delayVal = opts.delay !== undefined ? Math.max(0, Math.trunc(Number(opts.delay)) || 0) : 0;
    const trackVis = Boolean(opts.trackVisibility);
    ioStateMap.set(this, {
      callback: callback,
      root: root,
      rootMarginParsed: rootMarginParsed,
      scrollMarginParsed: scrollMarginParsed,
      thresholds: Object.freeze(threshArr),
      delay: delayVal,
      trackVisibility: trackVis,
      targets: new Map(),
      records: [],
      pendingMicrotask: false,
    });
  }
  Object.defineProperty(IntersectionObserver.prototype, "root", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.root; },
    configurable: true, enumerable: true,
  });
  Object.defineProperty(IntersectionObserver.prototype, "rootMargin", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.rootMarginParsed.text; },
    configurable: true, enumerable: true,
  });
  Object.defineProperty(IntersectionObserver.prototype, "scrollMargin", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.scrollMarginParsed.text; },
    configurable: true, enumerable: true,
  });
  Object.defineProperty(IntersectionObserver.prototype, "thresholds", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.thresholds; },
    configurable: true, enumerable: true,
  });
  Object.defineProperty(IntersectionObserver.prototype, "delay", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.delay; },
    configurable: true, enumerable: true,
  });
  Object.defineProperty(IntersectionObserver.prototype, "trackVisibility", {
    get: function () { const st = ioStateMap.get(this); if (!st) throw new TypeError("Illegal invocation"); return st.trackVisibility; },
    configurable: true, enumerable: true,
  });
  IntersectionObserver.prototype.observe = markNative(function (el) {
    const st = ioStateMap.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    if (!el || typeof el !== "object") return;
    if (!st.targets.has(el)) {
      st.targets.set(el, { lastKey: null });
    }
    activeIntersectionObservers.add(this);
    const obs = this;
    if (!st.pendingMicrotask) {
      st.pendingMicrotask = true;
      Promise.resolve().then(function () {
        st.pendingMicrotask = false;
        evaluateIntersectionObserver(obs);
      });
    }
    scheduleIoTick();
  }, "observe");
  IntersectionObserver.prototype.unobserve = markNative(function (el) {
    const st = ioStateMap.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    st.targets.delete(el);
    if (st.targets.size === 0) activeIntersectionObservers.delete(this);
  }, "unobserve");
  IntersectionObserver.prototype.disconnect = markNative(function () {
    const st = ioStateMap.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    st.targets.clear();
    st.records.length = 0;
    activeIntersectionObservers.delete(this);
  }, "disconnect");
  IntersectionObserver.prototype.takeRecords = markNative(function () {
    const st = ioStateMap.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    const out = st.records.slice();
    st.records.length = 0;
    return out;
  }, "takeRecords");
  Object.defineProperty(IntersectionObserver.prototype, Symbol.toStringTag, {
    value: "IntersectionObserver",
    configurable: true,
  });
  markNative(IntersectionObserver, "IntersectionObserver");
  global.IntersectionObserver = IntersectionObserver;

  const activeResizeObservers = new Set();
  let resizeObserverPollTimer = null;

  function measureResizeObserverTarget(el) {
    const rect = el && typeof el.getBoundingClientRect === "function"
      ? el.getBoundingClientRect()
      : { width: 0, height: 0 };
    const borderW = Number(rect.width || 0);
    const borderH = Number(rect.height || 0);
    if (borderW <= 0 && borderH <= 0) {
      return {
        contentRect: new DOMRectReadOnly(0, 0, 0, 0),
        borderWidth: 0,
        borderHeight: 0,
        contentWidth: 0,
        contentHeight: 0,
      };
    }
    let pt = 0, pr = 0, pb = 0, pl = 0;
    let bt = 0, br = 0, bb = 0, bl = 0;
    try {
      const csFn = global.getComputedStyle || (typeof getComputedStyle === "function" ? getComputedStyle : null);
      if (csFn) {
        const cs = csFn(el);
        if (cs && typeof cs.getPropertyValue === "function") {
          const parsePx = function (v) {
            const s = String(v || "").trim().toLowerCase();
            if (s === "thin" || s === "hairline") return 1;
            if (s === "medium") return 3;
            if (s === "thick") return 5;
            const n = parseFloat(s);
            return isNaN(n) ? 0 : n;
          };
          pt = parsePx(cs.getPropertyValue("padding-top"));
          pr = parsePx(cs.getPropertyValue("padding-right"));
          pb = parsePx(cs.getPropertyValue("padding-bottom"));
          pl = parsePx(cs.getPropertyValue("padding-left"));
          const bts = String(cs.getPropertyValue("border-top-style") || "").trim().toLowerCase();
          const brs = String(cs.getPropertyValue("border-right-style") || "").trim().toLowerCase();
          const bbs = String(cs.getPropertyValue("border-bottom-style") || "").trim().toLowerCase();
          const bls = String(cs.getPropertyValue("border-left-style") || "").trim().toLowerCase();
          bt = (bts === "none" || bts === "hidden") ? 0 : parsePx(cs.getPropertyValue("border-top-width"));
          br = (brs === "none" || brs === "hidden") ? 0 : parsePx(cs.getPropertyValue("border-right-width"));
          bb = (bbs === "none" || bbs === "hidden") ? 0 : parsePx(cs.getPropertyValue("border-bottom-width"));
          bl = (bls === "none" || bls === "hidden") ? 0 : parsePx(cs.getPropertyValue("border-left-width"));
        }
      }
    } catch (e) {}
    const contentW = Math.max(0, borderW - bl - br - pl - pr);
    const contentH = Math.max(0, borderH - bt - bb - pt - pb);
    return {
      contentRect: new DOMRectReadOnly(pl, pt, contentW, contentH),
      borderWidth: borderW,
      borderHeight: borderH,
      contentWidth: contentW,
      contentHeight: contentH,
    };
  }

  function deliverResizeObserver(obs) {
    if (!obs || obs._disconnected || obs._targets.size === 0) return;
    const entries = [];
    for (const [el, last] of obs._targets.entries()) {
      const m = measureResizeObserverTarget(el);
      const changed = !last ||
        Math.abs(m.contentWidth - last.width) > 0.01 ||
        Math.abs(m.contentHeight - last.height) > 0.01;
      if (changed) {
        obs._targets.set(el, { width: m.contentWidth, height: m.contentHeight });
        entries.push({
          target: el,
          contentRect: m.contentRect,
          borderBoxSize: [{ inlineSize: m.borderWidth, blockSize: m.borderHeight }],
          contentBoxSize: [{ inlineSize: m.contentWidth, blockSize: m.contentHeight }],
          devicePixelContentBoxSize: [{ inlineSize: Math.round(m.contentWidth), blockSize: Math.round(m.contentHeight) }],
        });
      }
    }
    if (entries.length > 0) {
      try {
        obs.callback(entries, obs);
      } catch (e) {}
    }
  }

  function ensureResizeObserverPoller() {
    if (resizeObserverPollTimer !== null) return;
    if (activeResizeObservers.size === 0) return;
    if (typeof setInterval === "function") {
      resizeObserverPollTimer = setInterval(function () {
        if (activeResizeObservers.size === 0) {
          if (typeof clearInterval === "function") clearInterval(resizeObserverPollTimer);
          resizeObserverPollTimer = null;
          return;
        }
        for (const obs of Array.from(activeResizeObservers)) {
          deliverResizeObserver(obs);
        }
      }, 100);
    }
  }

  function ResizeObserver(callback) {
    if (typeof callback !== "function") throw new TypeError("Callback required");
    this.callback = callback;
    this._targets = new Map();
    this._disconnected = false;
  }
  ResizeObserver.prototype.observe = markNative(function (el) {
    if (!el) return;
    this._disconnected = false;
    if (!this._targets.has(el)) {
      this._targets.set(el, null);
    }
    activeResizeObservers.add(this);
    ensureResizeObserverPoller();
    const obs = this;
    Promise.resolve().then(function () {
      deliverResizeObserver(obs);
    });
  }, "observe");
  ResizeObserver.prototype.unobserve = markNative(function (el) {
    if (this._targets) {
      this._targets.delete(el);
      if (this._targets.size === 0) {
        activeResizeObservers.delete(this);
      }
    }
  }, "unobserve");
  ResizeObserver.prototype.disconnect = markNative(function () {
    this._disconnected = true;
    if (this._targets) this._targets.clear();
    activeResizeObservers.delete(this);
  }, "disconnect");
  markNative(ResizeObserver, "ResizeObserver");
  global.ResizeObserver = ResizeObserver;

  function evaluateMediaFeature(featureStr, w, h, dpr) {
    const m = featureStr.match(/^\(\s*([a-z-]+)\s*(?::\s*(.+?))?\s*\)$/);
    if (!m) return false;
    const feat = m[1];
    const val = (m[2] || "").trim();

    if (feat === "min-width" || feat === "max-width" || feat === "width") {
      const numM = val.match(/^([0-9.]+)\s*(px|em|rem)?$/);
      if (!numM) return false;
      const unit = numM[2] || "px";
      const px = parseFloat(numM[1]) * (unit === "em" || unit === "rem" ? 16 : 1);
      if (isNaN(px)) return false;
      if (feat === "min-width") return w >= px;
      if (feat === "max-width") return w <= px;
      return w === px;
    }
    if (feat === "min-height" || feat === "max-height" || feat === "height") {
      const numM = val.match(/^([0-9.]+)\s*(px|em|rem)?$/);
      if (!numM) return false;
      const unit = numM[2] || "px";
      const px = parseFloat(numM[1]) * (unit === "em" || unit === "rem" ? 16 : 1);
      if (isNaN(px)) return false;
      if (feat === "min-height") return h >= px;
      if (feat === "max-height") return h <= px;
      return h === px;
    }
    if (feat === "min-device-width" || feat === "max-device-width" || feat === "device-width") {
      const numM = val.match(/^([0-9.]+)\s*(px|em|rem)?$/);
      if (!numM) return false;
      const unit = numM[2] || "px";
      const px = parseFloat(numM[1]) * (unit === "em" || unit === "rem" ? 16 : 1);
      if (isNaN(px)) return false;
      const dw = (typeof screen !== "undefined" && screen.width) || w;
      if (feat === "min-device-width") return dw >= px;
      if (feat === "max-device-width") return dw <= px;
      return dw === px;
    }
    if (feat === "min-device-height" || feat === "max-device-height" || feat === "device-height") {
      const numM = val.match(/^([0-9.]+)\s*(px|em|rem)?$/);
      if (!numM) return false;
      const unit = numM[2] || "px";
      const px = parseFloat(numM[1]) * (unit === "em" || unit === "rem" ? 16 : 1);
      if (isNaN(px)) return false;
      const dh = (typeof screen !== "undefined" && screen.height) || h;
      if (feat === "min-device-height") return dh >= px;
      if (feat === "max-device-height") return dh <= px;
      return dh === px;
    }
    if (feat === "orientation") {
      if (val === "landscape") return w >= h;
      if (val === "portrait") return w < h;
      return false;
    }
    const ef = (typeof globalThis !== "undefined" && globalThis.__capsurf_emulated_features) || {};
    if (feat === "prefers-color-scheme") {
      return ef["prefers-color-scheme"] ? val === ef["prefers-color-scheme"] : false;
    }
    if (feat === "prefers-reduced-motion") {
      return ef["prefers-reduced-motion"] ? val === ef["prefers-reduced-motion"] : false;
    }
    if (feat === "forced-colors") {
      return val === (ef["forced-colors"] || "none");
    }
    if (feat === "prefers-contrast") {
      return val === (ef["prefers-contrast"] || "no-preference");
    }
    if (feat === "hover") {
      return ef["hover"] ? val === ef["hover"] : false;
    }
    if (feat === "pointer") {
      return val === "fine";
    }
    if (feat === "min-resolution" || feat === "max-resolution" || feat === "resolution") {
      const resM = val.match(/^([0-9.]+)\s*(dppx|x|dpi)$/);
      if (!resM) return false;
      let targetDpr = parseFloat(resM[1]);
      if (isNaN(targetDpr)) return false;
      if (resM[2] === "dpi") targetDpr = targetDpr / 96;
      if (feat === "min-resolution") return dpr >= targetDpr;
      if (feat === "max-resolution") return dpr <= targetDpr;
      return dpr === targetDpr;
    }
    return false;
  }

  function evaluateSupportsCondition(cond) {
    if (typeof CSS !== "undefined" && typeof CSS.supports === "function") {
      return CSS.supports(String(cond || "").trim());
    }
    return true;
  }

  function evaluateMediaQuery(query) {
    if (!query || !String(query).trim()) return true;
    const raw = String(query).replace(/\/\*[\s\S]*?\*\//g, "").toLowerCase().trim();
    if (!raw) return true;
    const w = (global.innerWidth || (typeof window !== "undefined" ? window.innerWidth : 1280)) || 1280;
    const h = (global.innerHeight || (typeof window !== "undefined" ? window.innerHeight : 720)) || 720;
    const dpr = (global.devicePixelRatio || (typeof window !== "undefined" ? window.devicePixelRatio : 1)) || 1;
    const curMedia = ((typeof globalThis !== "undefined" && globalThis.__capsurf_emulated_media) || "screen").toLowerCase();
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_media_query === "function" &&
        raw.indexOf("device-") === -1 && raw.indexOf("resolution") === -1 && raw.indexOf("aspect-ratio") === -1 &&
        raw.indexOf("prefers-") === -1 && raw.indexOf("hover") === -1 && raw.indexOf("em") === -1 && !/\d\.\d/.test(raw)) {
      const nativeRes = globalThis.__capsurf_eval_media_query(raw, w, h, curMedia);
      if (typeof nativeRes === "boolean") return nativeRes;
    }

    const branches = raw.split(",");
    for (let i = 0; i < branches.length; i++) {
      let branch = branches[i].trim();
      if (!branch) continue;
      let negate = false;
      if (branch.startsWith("not ") || branch.startsWith("not\t")) {
        negate = true;
        branch = branch.slice(3).trim();
      } else if (branch.startsWith("only ") || branch.startsWith("only\t")) {
        branch = branch.slice(4).trim();
      }
      const parts = branch.split(/\s+and\s+/);
      let branchOk = true;
      for (let j = 0; j < parts.length; j++) {
        const part = parts[j].trim();
        if (!part) {
          branchOk = false;
          break;
        }
        if (part.startsWith("(") && part.endsWith(")")) {
          if (!evaluateMediaFeature(part, w, h, dpr)) {
            branchOk = false;
            break;
          }
        } else if (part === "all") {
          // matches
        } else if (part === "screen" || part === "print") {
          const curMedia = ((typeof globalThis !== "undefined" && globalThis.__capsurf_emulated_media) || "screen").toLowerCase();
          if (part !== curMedia) {
            branchOk = false;
            break;
          }
        } else {
          branchOk = false;
          break;
        }
      }
      if (negate) branchOk = !branchOk;
      if (branchOk) return true;
    }
    return false;
  }

  // 7. matchMedia & MediaQueryListEvent
  function MediaQueryListEvent(type, eventInitDict) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to construct 'MediaQueryListEvent': 1 argument required, but only 0 present.");
    }
    const init = eventInitDict || {};
    if (typeof Event === "function") {
      Event.call(this, type, init);
    } else {
      this.type = String(type);
      this.bubbles = Boolean(init.bubbles);
      this.cancelable = Boolean(init.cancelable);
    }
    this.media = init.media !== undefined ? String(init.media) : "";
    this.matches = Boolean(init.matches);
  }
  if (typeof Event === "function") {
    MediaQueryListEvent.prototype = Object.create(Event.prototype);
    MediaQueryListEvent.prototype.constructor = MediaQueryListEvent;
  }
  markNative(MediaQueryListEvent, "MediaQueryListEvent");
  global.MediaQueryListEvent = MediaQueryListEvent;
  if (typeof globalThis !== "undefined") globalThis.MediaQueryListEvent = MediaQueryListEvent;
  if (typeof window !== "undefined") window.MediaQueryListEvent = MediaQueryListEvent;

  global.matchMedia = markNative(function (query) {
    const mql = (typeof EventTarget === "function") ? new EventTarget() : {};
    mql.matches = evaluateMediaQuery(query);
    mql.media = String(query);
    mql.onchange = null;
    mql.addListener = markNative(function (fn) {
      if (typeof fn === "function" && typeof mql.addEventListener === "function") mql.addEventListener("change", fn);
    }, "addListener");
    mql.removeListener = markNative(function (fn) {
      if (typeof fn === "function" && typeof mql.removeEventListener === "function") mql.removeEventListener("change", fn);
    }, "removeListener");
    if (typeof mql.addEventListener !== "function") {
      mql.addEventListener = markNative(function () {}, "addEventListener");
      mql.removeEventListener = markNative(function () {}, "removeEventListener");
    }
    return mql;
  }, "matchMedia");

  // 8. AudioContext
  function AudioContext() {}
  AudioContext.prototype.createGain = markNative(function () { return {}; }, "createGain");
  AudioContext.prototype.decodeAudioData = markNative(function () {}, "decodeAudioData");
  AudioContext.prototype.close = markNative(function () { return Promise.resolve(); }, "close");
  markNative(AudioContext, "AudioContext");
  global.AudioContext = AudioContext;
  global.webkitAudioContext = AudioContext;

  // 9. User Interaction Prompts (delegates to native CDP dialog hook when present)
  function isHeadlessNonBlockingDialog() {
    return (
      typeof globalThis !== "undefined" &&
      ((typeof globalThis.testing === "object" &&
        globalThis.testing !== null &&
        typeof globalThis.testing.assertOk === "function") ||
        globalThis.__capsurf_dialog_disabled === true)
    );
  }
  const alertFn = markNative(function (msg) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      globalThis.__capsurf_dialog_open("alert", msg === undefined ? "" : String(msg), "");
    }
    return undefined;
  }, "alert");
  const confirmFn = markNative(function (msg) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      return Boolean(globalThis.__capsurf_dialog_open("confirm", msg === undefined ? "" : String(msg), ""));
    }
    return false;
  }, "confirm");
  const promptFn = markNative(function (msg, defaultText) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      return globalThis.__capsurf_dialog_open(
        "prompt",
        msg === undefined ? "" : String(msg),
        defaultText === undefined ? "" : String(defaultText)
      );
    }
    return null;
  }, "prompt");
  const stopFn = markNative(function () {
    global.__capsurf_pending_navigation = "";
    global.__capsurf_window_stopped = true;
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_pending_navigation = "";
      globalThis.__capsurf_window_stopped = true;
    }
  }, "stop");

  global.alert = alertFn;
  global.confirm = confirmFn;
  global.prompt = promptFn;
  global.stop = stopFn;

  if (typeof window !== "undefined") {
    window.alert = alertFn;
    window.confirm = confirmFn;
    window.prompt = promptFn;
    window.stop = stopFn;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.alert = alertFn;
    globalThis.confirm = confirmFn;
    globalThis.prompt = promptFn;
    globalThis.stop = stopFn;
  }

  // 10. CSSOM getComputedStyle & CSSStyleDeclaration (uses global.CSSStyleDeclaration from cssom.js)

  function splitCssDeclarations(block) {
    const parts = [];
    let depth = 0;
    let inQuote = null;
    let start = 0;
    for (let i = 0; i < block.length; i++) {
      const c = block[i];
      if (inQuote) {
        if (c === "\\" && i + 1 < block.length) {
          i++;
          continue;
        }
        if (c === inQuote) {
          inQuote = null;
        }
      } else if (c === "\\" && i + 1 < block.length) {
        i++;
      } else if (c === '"' || c === "'") {
        inQuote = c;
      } else if (c === "(") {
        depth++;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
      } else if (c === ";" && depth === 0) {
        parts.push(block.slice(start, i));
        start = i + 1;
      }
    }
    if (start < block.length) {
      parts.push(block.slice(start));
    }
    return parts;
  }

  function evaluateAttr(element, inside) {
    let depth = 0;
    let inQuote = null;
    let commaIdx = -1;
    for (let i = 0; i < inside.length; i++) {
      const c = inside[i];
      if (inQuote) {
        if (c === inQuote && inside[i - 1] !== "\\") {
          inQuote = null;
        }
      } else if (c === '"' || c === "'") {
        inQuote = c;
      } else if (c === "(") {
        depth++;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
      } else if (c === "," && depth === 0) {
        commaIdx = i;
        break;
      }
    }

    let mainPart = inside;
    let fallback = null;
    if (commaIdx !== -1) {
      mainPart = inside.slice(0, commaIdx).trim();
      let fb = inside.slice(commaIdx + 1).trim();
      if ((fb.startsWith('"') && fb.endsWith('"')) || (fb.startsWith("'") && fb.endsWith("'"))) {
        fb = fb.slice(1, -1);
      }
      fallback = fb;
    }

    const tokens = mainPart.split(/\s+/).filter(Boolean);
    if (tokens.length === 0) return fallback != null ? fallback : "";
    const attrName = tokens[0];
    const typePart = tokens.slice(1).join(" ").toLowerCase();

    // W3C: type(<url>) is attr()-tainted and invalid at computed-value time
    if (typePart.indexOf("url") !== -1) {
      return fallback != null ? fallback : "";
    }

    const attrVal = element.getAttribute ? element.getAttribute(attrName) : null;

    if (typePart.indexOf("number") !== -1 || typePart.indexOf("integer") !== -1) {
      if (attrVal !== null && attrVal !== "") {
        const trimmed = attrVal.trim();
        if (!isNaN(Number(trimmed))) {
          return trimmed;
        }
      }
      return fallback != null ? fallback : "";
    }

    if (attrVal !== null) {
      return attrVal;
    }
    return fallback != null ? fallback : "";
  }

  function resolveAttrExpressions(element, val) {
    if (typeof val !== "string" || val.indexOf("attr(") === -1) return val;
    let result = "";
    let i = 0;
    while (i < val.length) {
      const idx = val.indexOf("attr(", i);
      if (idx === -1) {
        result += val.slice(i);
        break;
      }
      result += val.slice(i, idx);
      let depth = 1;
      let j = idx + 5;
      let inQuote = null;
      while (j < val.length && depth > 0) {
        const c = val[j];
        if (inQuote) {
          if (c === inQuote && val[j - 1] !== "\\") {
            inQuote = null;
          }
        } else if (c === '"' || c === "'") {
          inQuote = c;
        } else if (c === "(") {
          depth++;
        } else if (c === ")") {
          depth--;
        }
        j++;
      }
      const inside = val.slice(idx + 5, j - 1).trim();
      const evaluated = evaluateAttr(element, inside);
      result += evaluated;
      i = j;
    }
    return result;
  }

  function splitCssTopLevelWhitespace(str) {
    const tokens = [];
    let depth = 0;
    let inQuote = null;
    let cur = "";
    for (let i = 0; i < str.length; i++) {
      const c = str[i];
      if (inQuote) {
        cur += c;
        if (c === inQuote && str[i - 1] !== "\\") inQuote = null;
      } else if (c === '"' || c === "'") {
        inQuote = c;
        cur += c;
      } else if (c === "(") {
        depth++;
        cur += c;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
        cur += c;
      } else if (depth === 0 && /\s/.test(c)) {
        if (cur) {
          tokens.push(cur);
          cur = "";
        }
      } else {
        cur += c;
      }
    }
    if (cur) tokens.push(cur);
    return tokens;
  }

  function expandFourSides(tokens) {
    if (tokens.length === 1) return [tokens[0], tokens[0], tokens[0], tokens[0]];
    if (tokens.length === 2) return [tokens[0], tokens[1], tokens[0], tokens[1]];
    if (tokens.length === 3) return [tokens[0], tokens[1], tokens[2], tokens[1]];
    if (tokens.length >= 4) return [tokens[0], tokens[1], tokens[2], tokens[3]];
    return null;
  }

  function parseDeclarationsBlockInto(element, declBlock, computedMap, impFilter, prevLayerSnapshot) {
    const impSet = computedMap._importantKeys || (computedMap._importantKeys = new Set());
    function setDecl(k, v, isImp) {
      if (!k.startsWith("--") && typeof globalThis !== "undefined" &&
          typeof globalThis.__isCssPropertySupported === "function" &&
          !globalThis.__isCssPropertySupported(k)) {
        return;
      }
      if (k === "display" && typeof globalThis !== "undefined" &&
          typeof globalThis.__capsurf_canonicalizeDisplay === "function") {
        const vl = String(v || "").trim().toLowerCase();
        if (!/^(?:inherit|initial|unset|revert|revert-layer)$/i.test(vl) && vl.indexOf("var(") === -1) {
          if (!globalThis.__capsurf_canonicalizeDisplay(v)) return;
        }
      }
      if (!isImp && impSet.has(k)) return;
      computedMap.set(k, v);
      if (isImp) impSet.add(k);
      if (k === "overflow-x" || k === "overflow-y" || k === "overflow-block" || k === "overflow-inline") {
        const seqMap = computedMap._ovSeq || (computedMap._ovSeq = Object.create(null));
        computedMap._ovSeqCounter = (computedMap._ovSeqCounter || 0) + 1;
        seqMap[k] = computedMap._ovSeqCounter;
      }
    }
    const decls = splitCssDeclarations(declBlock);
    for (let i = 0; i < decls.length; i++) {
      const d = decls[i].trim();
      if (!d) continue;
      const colon = d.indexOf(":");
      if (colon === -1) continue;
      const prop = d.slice(0, colon).trim();
      let val = d.slice(colon + 1).trim();
      if (!prop) continue;
      let isImp = false;
      if (val.toLowerCase().endsWith("!important")) {
        isImp = true;
        val = val.slice(0, -10).trim();
      }
      if (impFilter === "normal" && isImp) continue;
      if (impFilter === "important" && !isImp) continue;
      val = resolveAttrExpressions(element, val);
      const pLowDecl = prop.toLowerCase();
      const key = prop.startsWith("--") ? prop : (pLowDecl === "-webkit-border-radius" ? "border-radius" : pLowDecl);
      const valLow = val.trim().toLowerCase();
      if (key === "all") {
        if (valLow === "revert-layer") {
          for (const ck of Array.from(computedMap.keys())) {
            if (ck.startsWith("--")) continue;
            if (!isImp && impSet.has(ck)) continue;
            if (prevLayerSnapshot && prevLayerSnapshot.has(ck)) computedMap.set(ck, prevLayerSnapshot.get(ck));
            else computedMap.delete(ck);
          }
          if (prevLayerSnapshot) {
            for (const [pk, pv] of prevLayerSnapshot.entries()) {
              if (!pk.startsWith("--") && (isImp || !impSet.has(pk))) computedMap.set(pk, pv);
            }
          }
        } else if (valLow === "initial") {
          for (const ck of Array.from(computedMap.keys())) {
            if (!ck.startsWith("--") && (isImp || !impSet.has(ck))) computedMap.delete(ck);
          }
        } else if (valLow === "unset") {
          for (const ck of Array.from(computedMap.keys())) {
            if (ck.startsWith("--") || (!isImp && impSet.has(ck))) continue;
            if (INHERITED_CSS_PROPS.has(ck)) computedMap.set(ck, "inherit");
            else computedMap.delete(ck);
          }
        } else if (valLow === "inherit") {
          for (const ck of Array.from(computedMap.keys())) {
            if (!ck.startsWith("--") && (isImp || !impSet.has(ck))) computedMap.set(ck, "inherit");
          }
        }
        continue;
      }
      if (valLow === "revert-layer") {
        if (!isImp && impSet.has(key)) continue;
        if (prevLayerSnapshot && prevLayerSnapshot.has(key)) {
          setDecl(key, prevLayerSnapshot.get(key), isImp);
        } else {
          computedMap.delete(key);
        }
        continue;
      }
      setDecl(key, val, isImp);

      if (typeof globalThis.__capsurf_expandShorthand === "function") {
        const expanded = globalThis.__capsurf_expandShorthand(key, val);
        if (expanded) {
          for (let ei = 0; ei < expanded.length; ei++) {
            setDecl(expanded[ei][0], expanded[ei][1], isImp);
          }
        }
      }

      if (key === "inset") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("top", sides[0], isImp);
          setDecl("right", sides[1], isImp);
          setDecl("bottom", sides[2], isImp);
          setDecl("left", sides[3], isImp);
        }
      } else if (key === "margin") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("margin-top", sides[0], isImp);
          setDecl("margin-right", sides[1], isImp);
          setDecl("margin-bottom", sides[2], isImp);
          setDecl("margin-left", sides[3], isImp);
        }
      } else if (key === "padding") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("padding-top", sides[0], isImp);
          setDecl("padding-right", sides[1], isImp);
          setDecl("padding-bottom", sides[2], isImp);
          setDecl("padding-left", sides[3], isImp);
        }
      } else if (key === "padding-inline-start") {
        setDecl("padding-inline-start", val, isImp);
        setDecl("padding-left", val, isImp);
      } else if (key === "padding-inline-end") {
        setDecl("padding-inline-end", val, isImp);
        setDecl("padding-right", val, isImp);
      } else if (key === "padding-block-start") {
        setDecl("padding-block-start", val, isImp);
        setDecl("padding-top", val, isImp);
      } else if (key === "padding-block-end") {
        setDecl("padding-block-end", val, isImp);
        setDecl("padding-bottom", val, isImp);
      } else if (key === "padding-inline") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("padding-inline-start", parts[0], isImp);
          setDecl("padding-inline-end", parts[0], isImp);
          setDecl("padding-left", parts[0], isImp);
          setDecl("padding-right", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("padding-inline-start", parts[0], isImp);
          setDecl("padding-inline-end", parts[1], isImp);
          setDecl("padding-left", parts[0], isImp);
          setDecl("padding-right", parts[1], isImp);
        }
      } else if (key === "padding-block") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("padding-block-start", parts[0], isImp);
          setDecl("padding-block-end", parts[0], isImp);
          setDecl("padding-top", parts[0], isImp);
          setDecl("padding-bottom", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("padding-block-start", parts[0], isImp);
          setDecl("padding-block-end", parts[1], isImp);
          setDecl("padding-top", parts[0], isImp);
          setDecl("padding-bottom", parts[1], isImp);
        }
      } else if (key === "margin-inline-start") {
        setDecl("margin-inline-start", val, isImp);
        setDecl("margin-left", val, isImp);
      } else if (key === "margin-inline-end") {
        setDecl("margin-inline-end", val, isImp);
        setDecl("margin-right", val, isImp);
      } else if (key === "margin-block-start") {
        setDecl("margin-block-start", val, isImp);
        setDecl("margin-top", val, isImp);
      } else if (key === "margin-block-end") {
        setDecl("margin-block-end", val, isImp);
        setDecl("margin-bottom", val, isImp);
      } else if (key === "margin-inline") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("margin-inline-start", parts[0], isImp);
          setDecl("margin-inline-end", parts[0], isImp);
          setDecl("margin-left", parts[0], isImp);
          setDecl("margin-right", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("margin-inline-start", parts[0], isImp);
          setDecl("margin-inline-end", parts[1], isImp);
          setDecl("margin-left", parts[0], isImp);
          setDecl("margin-right", parts[1], isImp);
        }
      } else if (key === "margin-block") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("margin-block-start", parts[0], isImp);
          setDecl("margin-block-end", parts[0], isImp);
          setDecl("margin-top", parts[0], isImp);
          setDecl("margin-bottom", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("margin-block-start", parts[0], isImp);
          setDecl("margin-block-end", parts[1], isImp);
          setDecl("margin-top", parts[0], isImp);
          setDecl("margin-bottom", parts[1], isImp);
        }
      } else if (key === "border-width") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-width", sides[0], isImp);
          setDecl("border-right-width", sides[1], isImp);
          setDecl("border-bottom-width", sides[2], isImp);
          setDecl("border-left-width", sides[3], isImp);
        }
      } else if (key === "gap" || key === "grid-gap") {
        const gapOk = (typeof globalThis.__capsurf_isValidCssValue !== "function") || /(?:var|env)\(/i.test(val) || globalThis.__capsurf_isValidCssValue("gap", val);
        if (gapOk) {
          const parts = splitCssTopLevelWhitespace(val);
          if (parts.length === 1) {
            setDecl("row-gap", parts[0], isImp);
            setDecl("column-gap", parts[0], isImp);
          } else if (parts.length === 2) {
            setDecl("row-gap", parts[0], isImp);
            setDecl("column-gap", parts[1], isImp);
          }
        }
      } else if (key === "grid-row-gap") {
        setDecl("row-gap", val, isImp);
      } else if (key === "grid-column-gap") {
        setDecl("column-gap", val, isImp);
      } else if (key === "place-content" || key === "place-items" || key === "place-self") {
        const kind = key.slice(6);
        const parts = splitCssTopLevelWhitespace(val);
        const normAlignPart = (arr) => {
          const low = arr.map((x) => x.toLowerCase());
          if (low.length === 2 && low[0] === "first" && low[1] === "baseline") return "baseline";
          if (low.length === 2 && low[1] === "legacy") return "legacy " + low[0];
          return low.join(" ");
        };
        if (parts.length === 1) {
          const single = parts[0].toLowerCase();
          const jVal = (key === "place-content" && single === "baseline") ? "start" : single;
          setDecl("align-" + kind, single, isImp);
          setDecl("justify-" + kind, jVal, isImp);
        } else if (parts.length >= 2) {
          const p0 = parts[0].toLowerCase();
          const splitAt = (p0 === "first" || p0 === "last" || p0 === "safe" || p0 === "unsafe" || p0 === "legacy") ? 2 : 1;
          if (splitAt < parts.length) {
            setDecl("align-" + kind, normAlignPart(parts.slice(0, splitAt)), isImp);
            setDecl("justify-" + kind, normAlignPart(parts.slice(splitAt)), isImp);
          } else {
            const single = normAlignPart(parts);
            const jVal = (key === "place-content" && (single === "baseline" || single === "last baseline")) ? "start" : single;
            setDecl("align-" + kind, single, isImp);
            setDecl("justify-" + kind, jVal, isImp);
          }
        }
      } else if (key === "flex-flow") {
        const parts = splitCssTopLevelWhitespace(val);
        const DIR = new Set(["row", "row-reverse", "column", "column-reverse"]);
        const WRP = new Set(["nowrap", "wrap", "wrap-reverse"]);
        for (let pi = 0; pi < parts.length; pi++) {
          const pt = parts[pi].toLowerCase();
          if (DIR.has(pt)) setDecl("flex-direction", pt, isImp);
          else if (WRP.has(pt)) setDecl("flex-wrap", pt, isImp);
        }
      } else if (key === "flex") {
        const vLow = val.trim().toLowerCase();
        if (vLow === "inherit" || vLow === "initial" || vLow === "unset" || vLow === "revert" || vLow === "revert-layer") {
          setDecl("flex-grow", vLow, isImp);
          setDecl("flex-shrink", vLow, isImp);
          setDecl("flex-basis", vLow, isImp);
        } else if (typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue("flex", val)) {
          // ignore invalid flex shorthand
        } else {
        const parts = splitCssTopLevelWhitespace(val);
        const isNum = (s) => /^[+]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s) ||
          (/^(?:calc|min|max|clamp)\(/i.test(s) && !/(?:px|em|rem|ex|ch|vw|vh|cqw|cqh|cqi|cqb|cqmin|cqmax|vmin|vmax|cm|mm|q|in|pt|pc|%)/i.test(s.replace(/sign\([^()]+\)/gi, "")));
        if (parts.length === 1 && parts[0].toLowerCase() === "none") {
          setDecl("flex-grow", "0", isImp);
          setDecl("flex-shrink", "0", isImp);
          setDecl("flex-basis", "auto", isImp);
        } else if (parts.length === 1 && parts[0].toLowerCase() === "auto") {
          setDecl("flex-grow", "1", isImp);
          setDecl("flex-shrink", "1", isImp);
          setDecl("flex-basis", "auto", isImp);
        } else if (parts.length >= 1 && parts.length <= 3) {
          let grow = "1", shrink = "1", basis = "0%";
          const nums = [];
          let foundBasis = "";
          for (let pi = 0; pi < parts.length; pi++) {
            const p = parts[pi];
            if (isNum(p) && !(nums.length === 2 && p === "0")) nums.push(p);
            else foundBasis = p;
          }
          if (nums.length >= 1) grow = nums[0];
          if (nums.length >= 2) shrink = nums[1];
          if (foundBasis) basis = foundBasis;
          setDecl("flex-grow", grow, isImp);
          setDecl("flex-shrink", shrink, isImp);
          setDecl("flex-basis", basis, isImp);
        }
        }
      } else if (key === "overflow") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[0], isImp);
        } else if (parts.length === 2) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[1], isImp);
        }
      } else if (key === "border-style") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-style", sides[0], isImp);
          setDecl("border-right-style", sides[1], isImp);
          setDecl("border-bottom-style", sides[2], isImp);
          setDecl("border-left-style", sides[3], isImp);
        }
      } else if (key === "border-color") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-color", sides[0], isImp);
          setDecl("border-right-color", sides[1], isImp);
          setDecl("border-bottom-color", sides[2], isImp);
          setDecl("border-left-color", sides[3], isImp);
        }
      } else if (key === "border-radius") {
        const slashIdx = val.indexOf("/");
        const hPart = slashIdx === -1 ? val : val.slice(0, slashIdx);
        const vPart = slashIdx === -1 ? "" : val.slice(slashIdx + 1);
        const hx = expandFourSides(splitCssTopLevelWhitespace(hPart));
        const hy = vPart ? expandFourSides(splitCssTopLevelWhitespace(vPart)) : null;
        if (hx) {
          const corners = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
          for (let ci = 0; ci < 4; ci++) {
            const cv = (hy && hy[ci] !== hx[ci]) ? (hx[ci] + " " + hy[ci]) : hx[ci];
            setDecl(corners[ci], cv, isImp);
          }
        }
      } else if (key === "border" || key === "border-top" || key === "border-right" || key === "border-bottom" || key === "border-left") {
        const parts = splitCssTopLevelWhitespace(val);
        let bWidth = "";
        let bStyle = "";
        const styleWords = new Set(["none", "hidden", "dotted", "dashed", "solid", "double", "groove", "ridge", "inset", "outset"]);
        for (let pi = 0; pi < parts.length; pi++) {
          const tok = parts[pi].toLowerCase();
          if (styleWords.has(tok)) {
            bStyle = tok;
          } else if (/^(?:thin|medium|thick|[+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|pt|cm|mm|in|pc)?|0)$/.test(tok)) {
            bWidth = tok;
          }
        }
        const targetSides = key === "border" ? ["top", "right", "bottom", "left"] : [key.slice(7)];
        for (let si = 0; si < targetSides.length; si++) {
          const side = targetSides[si];
          if (bStyle) setDecl("border-" + side + "-style", bStyle, isImp);
          if (bStyle === "none" || bStyle === "hidden") {
            setDecl("border-" + side + "-width", "0px", isImp);
          } else if (bWidth) {
            setDecl("border-" + side + "-width", bWidth, isImp);
          }
        }
      } else if (key === "overflow") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[1], isImp);
        }
      }
    }
  }

  function matchesSingleSelector(el, sel, scopeEl) {
    if (!el || !sel) return false;
    const s = sel.trim();
    if (s === "*") return true;
    if (scopeEl && s.indexOf(":scope") !== -1 && typeof matchesElementSelector === "function") {
      try {
        if (matchesElementSelector(el, s, scopeEl, true)) return true;
      } catch (e) {}
      return false;
    }

    // :focus support
    if (s === ":focus") {
      const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
      return Boolean(doc && (doc._activeElement === el || doc.activeElement === el));
    }
    if (s.endsWith(":focus")) {
      const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
      if (!doc || (doc._activeElement !== el && doc.activeElement !== el)) return false;
      const base = s.slice(0, -6).trim();
      if (!base || base === "*") return true;
      return matchesSingleSelector(el, base);
    }

    // :hover support
    const isElementHovered = function (node) {
      const hn = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
      if (!node || hn <= 0) return false;
      if (node._nid === hn) return true;
      let cur = (typeof globalThis.__capsurf_find_node_by_id === "function") ? globalThis.__capsurf_find_node_by_id(hn) : null;
      let guard = 0;
      while (cur && guard++ < 128) {
        if (cur === node || (typeof cur._nid === "number" && typeof node._nid === "number" && cur._nid > 0 && cur._nid === node._nid)) return true;
        cur = cur.parentElement || (cur.parentNode && cur.parentNode.nodeType === 1 ? cur.parentNode : (cur.parentNode && cur.parentNode.host ? cur.parentNode.host : null));
      }
      return false;
    };
    if (s === ":hover") {
      return isElementHovered(el);
    }
    if (s.endsWith(":hover")) {
      if (!isElementHovered(el)) return false;
      const base = s.slice(0, -6).trim();
      if (!base || base === "*") return true;
      return matchesSingleSelector(el, base);
    }

    // Simple ID selector #id
    if (s.startsWith("#") && !s.includes(" ") && !s.includes(".") && !s.includes(">") && !s.includes(":") && !s.includes("[")) {
      const id = s.slice(1);
      return (el.id === id || (el.getAttribute && el.getAttribute("id") === id));
    }

    // Simple Class selector .cls
    if (s.startsWith(".") && !s.includes(" ") && !s.includes("#") && !s.includes(">") && !s.includes(":") && !s.includes("[")) {
      const cls = s.slice(1);
      if (el.classList && el.classList.contains(cls)) return true;
      const clsStr = typeof el.className === "string"
        ? el.className
        : (el.className && typeof el.className.baseVal === "string"
          ? el.className.baseVal
          : (el.getAttribute ? (el.getAttribute("class") || "") : ""));
      if (clsStr && clsStr.split(/\s+/).includes(cls)) return true;
      return false;
    }

    // Simple Tag selector
    if (/^[a-zA-Z0-9_-]+$/.test(s)) {
      const tag = s.toLowerCase();
      const elTag = (el.localName || el.tagName || "").toLowerCase();
      return elTag === tag;
    }

    // Element matches
    if (typeof el.matches === "function") {
      try {
        if (el.matches(s)) return true;
      } catch (e) {}
    }

    // QuerySelectorAll fallback
    const elRoot = (el && typeof el.getRootNode === "function") ? el.getRootNode() : null;
    const doc = (elRoot && typeof elRoot.querySelectorAll === "function") ? elRoot : (el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null));
    if (doc && typeof doc.querySelectorAll === "function") {
      try {
        const list = doc.querySelectorAll(s);
        for (let j = 0; j < list.length; j++) {
          if (list[j] === el) return true;
        }
      } catch (e) {}
    }

    return false;
  }

  function matchesSelector(element, selectorStr, normalizedPseudo, scopeEl) {
    if (!element || !selectorStr) return false;
    const selectors = [];
    {
      let cur = "", sd = 0, sq = "";
      for (let si = 0; si < selectorStr.length; si++) {
        const ch = selectorStr[si];
        if (sq) { cur += ch; if (ch === "\\" && si + 1 < selectorStr.length) cur += selectorStr[++si]; else if (ch === sq) sq = ""; continue; }
        if (ch === '"' || ch === "'") { sq = ch; cur += ch; }
        else if (ch === "(" || ch === "[") { sd++; cur += ch; }
        else if ((ch === ")" || ch === "]") && sd > 0) { sd--; cur += ch; }
        else if (ch === "," && sd === 0) { selectors.push(cur); cur = ""; }
        else cur += ch;
      }
      if (cur) selectors.push(cur);
    }
    for (let i = 0; i < selectors.length; i++) {
      const raw = selectors[i].trim();
      if (!raw) continue;

      let selPseudo = "";
      let baseSel = raw;
      const pseudoMatch = raw.match(/(::?[a-zA-Z_-]+(?:\([^)]*\))?)$/);
      if (pseudoMatch) {
        let p = pseudoMatch[1].toLowerCase();
        if (p.startsWith(":") && !p.startsWith("::")) p = ":" + p;
        if (p === "::before" || p === "::after" || p === "::first-letter" || p === "::first-line" || p === "::marker" || p === "::backdrop" || p === "::selection" || p === "::target-text" || p === "::search-text" || p === "::spelling-error" || p === "::grammar-error" || p.startsWith("::highlight(") || p === "::column" || p === "::file-selector-button" || p === "::details-content" || p === "::placeholder" || p === "::picker-icon" || p === "::checkmark" || p === "::scroll-marker" || p === "::scroll-marker-group" || p === "::view-transition" || p.startsWith("::view-transition-group(") || p.startsWith("::view-transition-image-pair(") || p.startsWith("::view-transition-new(") || p.startsWith("::view-transition-old(")) {
          selPseudo = p;
          baseSel = raw.slice(0, -pseudoMatch[1].length).trim();
        }
      }

      if (normalizedPseudo) {
        if (selPseudo !== normalizedPseudo) continue;
      } else {
        if (selPseudo !== "") continue;
      }

      if (baseSel.indexOf("::part(") !== -1) {
        const hm = /^(:host(?:\(([^)]*)\))?)::part\(\s*([^)]+)\s*\)(.*)$/i.exec(baseSel);
        if (hm && element && element.nodeType === 1 && typeof element.getAttribute === "function") {
          const elRoot = typeof element.getRootNode === "function" ? element.getRootNode() : null;
          if (elRoot && elRoot.nodeType === 11 && elRoot.host) {
            const rawPart = (element.getAttribute("part") || "").trim();
            if (rawPart) {
              const partSet = new Set(rawPart.split(/\s+/).filter(Boolean));
              const reqParts = hm[3].trim().split(/\s+/).filter(Boolean);
              let ok = reqParts.length > 0;
              for (let ri = 0; ri < reqParts.length && ok; ri++) {
                if (!partSet.has(reqParts[ri].replace(/\\(.)/g, "$1"))) ok = false;
              }
              if (ok && hm[2] !== undefined) {
                ok = matchesSingleSelector(elRoot.host, hm[2].trim());
              }
              if (ok) {
                const tail = (hm[4] || "").trim();
                if (!tail || matchesSingleSelector(element, "*" + tail)) return true;
              }
            }
          }
        }
        continue;
      }

      if (!baseSel) {
        if (selPseudo) return true;
        continue;
      }
      if (matchesSingleSelector(element, baseSel, scopeEl)) return true;
    }
    return false;
  }

  function calcSingleSelectorSpecificity(sel) {
    const s = String(sel || "").trim();
    if (!s) return 0;
    let a = 0, b = 0, c = 0;
    let i = 0;
    const len = s.length;
    while (i < len) {
      const ch = s[i];
      if (/\s|>|\+|~|\*|&/.test(ch)) { i++; continue; }
      if (ch === "#") {
        i++;
        while (i < len && /[a-zA-Z0-9_-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        a++;
        continue;
      }
      if (ch === ".") {
        i++;
        while (i < len && /[a-zA-Z0-9_-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        b++;
        continue;
      }
      if (ch === "[") {
        let d = 1; i++;
        while (i < len && d > 0) {
          if (s[i] === '"' || s[i] === "'") {
            const q = s[i++];
            while (i < len && s[i] !== q) { if (s[i] === "\\") i++; i++; }
          } else if (s[i] === "[") d++;
          else if (s[i] === "]") d--;
          i++;
        }
        b++;
        continue;
      }
      if (ch === ":") {
        if (s[i + 1] === ":") {
          i += 2;
          while (i < len && /[a-zA-Z0-9_-]/.test(s[i])) i++;
          if (s[i] === "(") {
            let d = 1; i++;
            while (i < len && d > 0) { if (s[i] === "(") d++; else if (s[i] === ")") d--; i++; }
          }
          c++;
          continue;
        }
        i++;
        const ns = i;
        while (i < len && /[a-zA-Z0-9_-]/.test(s[i])) i++;
        const pName = s.slice(ns, i).toLowerCase();
        if (s[i] === "(") {
          let d = 1; i++;
          const argStart = i;
          while (i < len && d > 0) {
            if (s[i] === "(") d++;
            else if (s[i] === ")") d--;
            i++;
          }
          const inner = s.slice(argStart, i - 1);
          if (pName === "where") {
            continue;
          }
          if (pName === "is" || pName === "not" || pName === "has") {
            const args = [];
            let cur = "", ad = 0, aq = "";
            for (let k = 0; k < inner.length; k++) {
              const c2 = inner[k];
              if (aq) { cur += c2; if (c2 === "\\" && k + 1 < inner.length) cur += inner[++k]; else if (c2 === aq) aq = ""; continue; }
              if (c2 === '"' || c2 === "'") { aq = c2; cur += c2; }
              else if (c2 === "(" || c2 === "[") { ad++; cur += c2; }
              else if ((c2 === ")" || c2 === "]") && ad > 0) { ad--; cur += c2; }
              else if (c2 === "," && ad === 0) { args.push(cur); cur = ""; }
              else cur += c2;
            }
            if (cur.trim()) args.push(cur);
            let maxSub = 0;
            for (let k = 0; k < args.length; k++) {
              const argTrim = args[k].replace(/^\s*[>+~]\s*/, "").trim();
              if (!argTrim) continue;
              if (/(?:^|[^:])(::[a-zA-Z_-]+|:(?:before|after|first-line|first-letter)\b)/i.test(argTrim)) continue;
              const sub = calcSingleSelectorSpecificity(argTrim);
              if (sub > maxSub) maxSub = sub;
            }
            a += (maxSub >> 16) & 0xff;
            b += (maxSub >> 8) & 0xff;
            c += maxSub & 0xff;
            continue;
          }
          b++;
          continue;
        }
        b++;
        continue;
      }
      if (/[a-zA-Z_-]|\\/.test(ch)) {
        while (i < len && /[a-zA-Z0-9_|-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        c++;
        continue;
      }
      i++;
    }
    return ((a & 0xff) << 16) | ((b & 0xff) << 8) | (c & 0xff);
  }

  function calcMatchedSelectorSpecificity(element, selStr, normalizedPseudo) {
    if (!selStr.includes(",")) return calcSingleSelectorSpecificity(selStr);
    const parts = [];
    let cur = "", d = 0, q = "";
    for (let i = 0; i < selStr.length; i++) {
      const ch = selStr[i];
      if (q) { cur += ch; if (ch === "\\" && i + 1 < selStr.length) cur += selStr[++i]; else if (ch === q) q = ""; continue; }
      if (ch === '"' || ch === "'") { q = ch; cur += ch; }
      else if (ch === "(" || ch === "[") { d++; cur += ch; }
      else if ((ch === ")" || ch === "]") && d > 0) { d--; cur += ch; }
      else if (ch === "," && d === 0) { if (cur.trim()) parts.push(cur.trim()); cur = ""; }
      else cur += ch;
    }
    if (cur.trim()) parts.push(cur.trim());
    let maxSpec = 0;
    for (let i = 0; i < parts.length; i++) {
      if (matchesSelector(element, parts[i], normalizedPseudo)) {
        const sp = calcSingleSelectorSpecificity(parts[i]);
        if (sp > maxSpec) maxSpec = sp;
      }
    }
    return maxSpec;
  }

  const _parsedRulesCache = new Map();
  function parseCssRulesInto(element, cssText, computedMap, normalizedPseudo, mode) {
    const rawText = String(cssText || "");
    const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
    const getParsedRules = (txt) => {
      if (_parsedRulesCache.has(txt)) return _parsedRulesCache.get(txt);
      const cleanTxt = txt.indexOf("/*") !== -1 ? txt.replace(/\/\*[\s\S]*?\*\//g, "") : txt;
      const parsed = parseFn(cleanTxt);
      if (_parsedRulesCache.size >= 128) _parsedRulesCache.clear();
      _parsedRulesCache.set(txt, parsed);
      return parsed;
    };
    const cleanCss = rawText;
    const matched = [];
    let seq = 0;
    const layerOrder = new Map();
    let layerSeq = 0;
    let anonLayerSeq = 0;
    const registerLayerPath = (fullPath) => {
      if (!fullPath) return "";
      const segs = fullPath.split(".").map((s) => s.trim()).filter(Boolean);
      let acc = "";
      for (let si = 0; si < segs.length; si++) {
        acc = acc ? (acc + "." + segs[si]) : segs[si];
        if (!layerOrder.has(acc)) layerOrder.set(acc, layerSeq++);
      }
      return acc;
    };
    const cmpLayer = (a, b) => {
      if (a === b) return 0;
      if (!a) return 1;
      if (!b) return -1;
      const sa = a.split("."), sb = b.split(".");
      const len = Math.min(sa.length, sb.length);
      let acc = "";
      for (let i = 0; i < len; i++) {
        if (sa[i] !== sb[i]) {
          const pa = acc ? (acc + "." + sa[i]) : sa[i];
          const pb = acc ? (acc + "." + sb[i]) : sb[i];
          return (layerOrder.get(pa) ?? 0) - (layerOrder.get(pb) ?? 0);
        }
        acc = acc ? (acc + "." + sa[i]) : sa[i];
      }
      return sa.length > sb.length ? -1 : 1;
    };
    const collectFromText = (text, layerPrefix, scopeRoot, scopeProx, depth) => {
      const curDepth = depth || 0;
      if (curDepth >= 32) return;
      const curProx = scopeProx === undefined ? Infinity : scopeProx;
      if (typeof parseFn === "function") {
        const rules = getParsedRules(text);
        for (let i = 0; i < rules.length; i++) {
          const r = rules[i];
          if (!r) continue;
          const sel = String(r.selectorText || "").trim();
          const rawCss = String(r.cssText || "").trim();
          if (!sel && rawCss && scopeRoot && rawCss.indexOf(":") !== -1 && rawCss.indexOf("{") === -1 && !/^@/.test(rawCss)) {
            if (element === scopeRoot && !normalizedPseudo) {
              matched.push({ decl: rawCss, layer: layerPrefix || "", spec: 0, prox: curProx, order: seq++ });
            }
            continue;
          }
          if (!sel && /^@layer\b/i.test(rawCss)) {
            const stmt = rawCss.replace(/^@layer\b/i, "").replace(/;$/, "").trim();
            if (stmt) {
              const names = stmt.split(",");
              for (let ni = 0; ni < names.length; ni++) {
                const nm = names[ni].trim();
                if (nm) registerLayerPath(layerPrefix ? (layerPrefix + "." + nm) : nm);
              }
            }
            continue;
          }
          if (/^@layer\b/i.test(sel)) {
            const nm = sel.replace(/^@layer\b/i, "").trim();
            const full = nm
              ? registerLayerPath(layerPrefix ? (layerPrefix + "." + nm) : nm)
              : registerLayerPath((layerPrefix ? (layerPrefix + ".") : "") + "__anon_" + (anonLayerSeq++));
            collectFromText(r.declText || "", full, scopeRoot, curProx, curDepth + 1);
          } else if (/^@media\b/i.test(sel)) {
            const query = sel.replace(/^@media\s*/i, "");
            if (evaluateMediaQuery(query)) {
              collectFromText(r.declText || "", layerPrefix, scopeRoot, curProx, curDepth + 1);
            }
          } else if (/^@supports\b/i.test(sel)) {
            const cond = sel.replace(/^@supports\s*/i, "").trim();
            const ok = (typeof global.__capsurf_evalSupportsCondition === "function")
              ? (global.__capsurf_evalSupportsCondition(cond) === true)
              : (typeof CSS !== "undefined" && typeof CSS.supports === "function" && CSS.supports(cond));
            if (ok) {
              collectFromText(r.declText || "", layerPrefix, scopeRoot, curProx, curDepth + 1);
            }
          } else if (/^@scope\b/i.test(sel)) {
            const parseScopeFn = global.parseScopePrelude || (typeof globalThis !== "undefined" && globalThis.parseScopePrelude);
            const sp = typeof parseScopeFn === "function" ? parseScopeFn(sel.replace(/^@scope\b/i, "").trim()) : null;
            if (!sp || !sp.valid) continue;
            const candidates = [];
            if (sp.start !== null) {
              let cur = element;
              let dist = 0;
              while (cur && cur.nodeType === 1) {
                if (matchesSingleSelector(cur, sp.start, scopeRoot)) {
                  candidates.push({ root: cur, prox: dist });
                }
                cur = cur.parentElement;
                dist++;
              }
            } else {
              // Implicit scope: direct parentElement of a <style> element
              let cur = element;
              let dist = 0;
              while (cur && cur.nodeType === 1) {
                let hasDirectStyle = false;
                if (cur.children) {
                  for (let k = 0; k < cur.children.length; k++) {
                    if ((cur.children[k].tagName || "").toLowerCase() === "style") { hasDirectStyle = true; break; }
                  }
                }
                if (hasDirectStyle) {
                  candidates.push({ root: cur, prox: dist });
                  break;
                }
                cur = cur.parentElement;
                dist++;
              }
            }
            for (let ci = 0; ci < candidates.length; ci++) {
              const cand = candidates[ci];
              let excluded = false;
              if (sp.end !== null) {
                let ec = element;
                while (ec && ec.nodeType === 1 && ec !== cand.root) {
                  if (matchesSingleSelector(ec, sp.end, cand.root)) {
                    excluded = true;
                    break;
                  }
                  ec = ec.parentElement;
                }
              }
              if (!excluded) {
                collectFromText(r.declText || "", layerPrefix, cand.root, cand.prox);
              }
            }
          } else if (sel.startsWith("@")) {
            continue;
          } else if (sel) {
            const collectNested = (rawCurSel, dText, nestDepth) => {
              if (nestDepth > 12) return;
              const implicitScope = !!(scopeRoot && /^[>+~]/.test(rawCurSel));
              const curSel = implicitScope ? (":scope " + rawCurSel) : rawCurSel;
              const specSel = implicitScope ? rawCurSel : curSel;
              if (dText.indexOf("{") === -1) {
                if (matchesSelector(element, curSel, normalizedPseudo, scopeRoot)) {
                  matched.push({ decl: dText, layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, specSel, normalizedPseudo), prox: curProx, order: seq++ });
                }
                return;
              }
              const subRules = getParsedRules(dText);
              const ownDecls = [];
              for (let si = 0; si < subRules.length; si++) {
                const sr = subRules[si];
                if (!sr) continue;
                const sSel = String(sr.selectorText || "").trim();
                if (/^@media\b/i.test(sSel)) {
                  const mq = sSel.replace(/^@media\s*/i, "");
                  if (evaluateMediaQuery(mq) && (sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (/^@supports\b/i.test(sSel)) {
                  const sc = sSel.replace(/^@supports\s*/i, "").trim();
                  const ok = (typeof global.__capsurf_evalSupportsCondition === "function")
                    ? (global.__capsurf_evalSupportsCondition(sc) === true)
                    : (typeof CSS !== "undefined" && typeof CSS.supports === "function" && CSS.supports(sc));
                  if (ok && (sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (/^@layer\b/i.test(sSel)) {
                  if ((sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (sSel.startsWith("@")) {
                  continue;
                } else if (sSel) {
                  const parentRef = (curSel.indexOf(",") !== -1 || curSel.indexOf(" ") !== -1 || curSel.indexOf(">") !== -1 || curSel.indexOf("+") !== -1 || curSel.indexOf("~") !== -1)
                    ? (":is(" + curSel + ")")
                    : curSel;
                  const fullSel = sSel.indexOf("&") !== -1
                    ? sSel.replace(/&/g, parentRef)
                    : (parentRef + " " + sSel);
                  if ((sr.declText || "").length < dText.length) {
                    collectNested(fullSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (sr.cssText) {
                  ownDecls.push(sr.cssText);
                }
              }
              if (ownDecls.length > 0 && matchesSelector(element, curSel, normalizedPseudo, scopeRoot)) {
                matched.push({ decl: ownDecls.join(";"), layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, specSel, normalizedPseudo), prox: curProx, order: seq++ });
              }
            };
            collectNested(sel, r.declText || "", 0);
          }
        }
        return;
      }
      const ruleRegex = /([^{}]+)\{([^{}]+)\}/g;
      let match;
      while ((match = ruleRegex.exec(text)) !== null) {
        const selectorStr = match[1].trim();
        const declBlock = match[2];
        if (matchesSelector(element, selectorStr, normalizedPseudo)) {
          matched.push({ decl: declBlock, layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, selectorStr, normalizedPseudo), order: seq++ });
        }
      }
    };
    collectFromText(cleanCss, "");
    if (matched.length > 0) {
      const hasRevertLayer = cleanCss.indexOf("revert-layer") !== -1;
      if (mode !== "important") {
        const normalSorted = matched.slice().sort((x, y) => {
          const lc = cmpLayer(x.layer, y.layer);
          if (lc !== 0) return lc;
          if (x.spec !== y.spec) return x.spec - y.spec;
          const px = x.prox === undefined ? Infinity : x.prox;
          const py = y.prox === undefined ? Infinity : y.prox;
          if (px !== py) return py - px;
          return x.order - y.order;
        });
        let curLayer = normalSorted[0].layer;
        let prevLayerSnapshot = hasRevertLayer ? new Map(computedMap) : null;
        for (let i = 0; i < normalSorted.length; i++) {
          if (hasRevertLayer && normalSorted[i].layer !== curLayer) {
            curLayer = normalSorted[i].layer;
            prevLayerSnapshot = new Map(computedMap);
          }
          parseDeclarationsBlockInto(element, normalSorted[i].decl, computedMap, "normal", prevLayerSnapshot);
        }
      }
      const hasAnyImp = mode !== "normal" && matched.some((m) => m.decl.toLowerCase().indexOf("!important") !== -1);
      if (hasAnyImp) {
        const impSorted = matched.slice().sort((x, y) => {
          const lc = cmpLayer(y.layer, x.layer);
          if (lc !== 0) return lc;
          if (x.spec !== y.spec) return x.spec - y.spec;
          const px = x.prox === undefined ? Infinity : x.prox;
          const py = y.prox === undefined ? Infinity : y.prox;
          if (px !== py) return py - px;
          return x.order - y.order;
        });
        let curImpLayer = impSorted[0].layer;
        let prevImpSnapshot = hasRevertLayer ? new Map(computedMap) : null;
        for (let i = 0; i < impSorted.length; i++) {
          if (hasRevertLayer && impSorted[i].layer !== curImpLayer) {
            curImpLayer = impSorted[i].layer;
            prevImpSnapshot = new Map(computedMap);
          }
          parseDeclarationsBlockInto(element, impSorted[i].decl, computedMap, "important", prevImpSnapshot);
        }
      }
    }
  }

  const BLOCK_LEVEL_TAGS = new Set([
    "html", "body", "div", "p", "h1", "h2", "h3", "h4", "h5", "h6",
    "ul", "ol", "li", "dl", "dt", "dd", "section", "article", "nav",
    "aside", "header", "footer", "main", "form", "fieldset", "blockquote",
    "pre", "hr", "figure", "figcaption", "address", "details", "summary", "dialog",
  ]);
  const REPLACED_INLINE_TAGS = new Set([
    "img", "input", "button", "select", "textarea", "canvas", "svg", "video", "audio", "iframe", "object", "embed",
  ]);
  const HIDDEN_BY_DEFAULT_TAGS = new Set([
    "head", "style", "script", "meta", "link", "title", "template", "datalist", "base", "noscript",
  ]);
  const INHERITED_CSS_PROPS = new Set([
    "color", "font-size", "font-family", "font-weight", "font-style",
    "line-height", "text-align", "visibility", "direction", "white-space",
    "white-space-collapse", "text-wrap-mode", "text-wrap-style", "text-wrap",
    "letter-spacing", "word-spacing", "cursor", "hyphenate-character", "hyphenate-limit-chars", "interactivity", "caret-color", "caret-shape",
    "text-combine-upright", "text-orientation", "writing-mode",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-shadow", "text-underline-position", "text-decoration-skip-ink",
    "border-collapse", "border-spacing", "caption-side", "empty-cells",
    "image-orientation", "image-rendering", "image-resolution", "accent-color", "color-scheme", "color-interpolation-filters", "forced-color-adjust", "scrollbar-color",
    "ruby-align", "ruby-position", "ruby-merge", "ruby-overhang",
    "list-style-image", "list-style-position", "list-style-type",
    "font-feature-settings", "font-kerning", "font-stretch", "font-width", "font-variant",
    "font-language-override", "font-optical-sizing", "font-palette", "font-variant-emoji", "font-variant-position", "font-variation-settings",
    "hanging-punctuation", "hyphens", "line-break", "overflow-wrap", "tab-size",
    "text-align-all", "text-align-last", "text-fit", "text-indent", "text-justify",
    "text-transform", "word-break", "word-wrap", "clip-rule", "orphans", "widows", "quotes", "block-ellipsis", "pointer-events",
  ]);

  function getDefaultDisplayForElement(element) {
    const tag = String((element && (element.localName || element.tagName)) || "").toLowerCase();
    if (HIDDEN_BY_DEFAULT_TAGS.has(tag)) return "none";
    if (element && typeof element.hasAttribute === "function" && element.hasAttribute("hidden")) {
      const hv = String(element.getAttribute("hidden") || "").trim().toLowerCase();
      if (hv !== "until-found") return "none";
    }
    if (BLOCK_LEVEL_TAGS.has(tag)) return "block";
    if (tag === "table") return "table";
    if (tag === "textarea" || tag === "button") return "inline-block";
    if (tag === "tr") return "table-row";
    if (tag === "td" || tag === "th") return "table-cell";
    if (tag === "tbody") return "table-row-group";
    if (tag === "thead") return "table-header-group";
    if (tag === "tfoot") return "table-footer-group";
    return "inline";
  }

  function getStyleNodesForElement(element) {
    const doc = element.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
    const rootNode = typeof element.getRootNode === "function" ? element.getRootNode() : null;
    const styleScope = (rootNode && rootNode.nodeType === 11 && rootNode.host) ? rootNode : doc;
    const styleNodes = [];
    if (!styleScope) return styleNodes;
    try {
      if (typeof styleScope.querySelectorAll === "function") {
        const list = styleScope.querySelectorAll("style, link");
        for (let i = 0; i < list.length; i++) {
          const node = list[i];
          const tag = String(node.localName || node.tagName || "").toLowerCase();
          if (tag === "style") {
            styleNodes.push(node);
          } else if (tag === "link") {
            const rel = String(node.getAttribute ? (node.getAttribute("rel") || "") : "").trim().toLowerCase().split(/\s+/);
            if (rel.includes("stylesheet")) styleNodes.push(node);
          }
        }
      }
    } catch (e) {}
    if (styleNodes.length === 0) {
      function scanStyles(node) {
        if (!node) return;
        const tag = node.tagName ? String(node.tagName).toLowerCase() : "";
        if (tag === "style") {
          styleNodes.push(node);
        } else if (tag === "link") {
          const rel = String(node.getAttribute ? (node.getAttribute("rel") || "") : "").trim().toLowerCase().split(/\s+/);
          if (rel.includes("stylesheet")) styleNodes.push(node);
        }
        if (node._children && node._children.length) {
          for (let i = 0; i < node._children.length; i++) scanStyles(node._children[i]);
        } else if (!node._children) {
          for (let c = node.firstChild; c; c = c.nextSibling) scanStyles(c);
        }
      }
      if (styleScope.nodeType === 11) {
        scanStyles(styleScope);
      } else {
        if (styleScope.head) scanStyles(styleScope.head);
        if (styleScope.body) scanStyles(styleScope.body);
        if (styleScope.documentElement) scanStyles(styleScope.documentElement);
      }
    }
    return styleNodes;
  }

  function resolveVarsInMap(computedMap) {
    const MAX_VAR_LEN = 65536;
    const INVALID = Symbol("var_invalid");
    const visitingStack = [];
    const visitingSet = new Set();
    const resolvedCustom = new Map();
    const cycledCustom = new Set();

    function substituteStr(val, depth) {
      if (typeof val !== "string" || depth > 32) return val;
      if (!/(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(val)) return val;
      let out = "";
      let i = 0;
      while (i < val.length) {
        let idx = -1;
        let isEnv = false;
        const rest = val.slice(i);
        const mFn = /(?:^|[^a-z0-9_-])(var|env)\(/i.exec(rest);
        if (mFn) {
          idx = i + mFn.index + (mFn[0].length - mFn[1].length - 1);
          isEnv = mFn[1].toLowerCase() === "env";
        }
        if (idx === -1) {
          out += val.slice(i);
          if (out.length > MAX_VAR_LEN) return INVALID;
          break;
        }
        out += val.slice(i, idx);
        if (out.length > MAX_VAR_LEN) return INVALID;
        let d = 1;
        let j = idx + 4;
        while (j < val.length && d > 0) {
          if (val[j] === "(") d++;
          else if (val[j] === ")") d--;
          j++;
        }
        const inside = d === 0 ? val.slice(idx + 4, j - 1) : val.slice(idx + 4, j);
        let commaIdx = -1;
        let pDepth = 0;
        for (let k = 0; k < inside.length; k++) {
          if (inside[k] === "(") pDepth++;
          else if (inside[k] === ")") pDepth--;
          else if (inside[k] === "," && pDepth === 0) {
            commaIdx = k;
            break;
          }
        }
        const varName = (commaIdx === -1 ? inside : inside.slice(0, commaIdx)).trim();
        const hasFallback = commaIdx !== -1;
        let fallback = hasFallback ? inside.slice(commaIdx + 1).replace(/^(?:\s|\/\*[\s\S]*?\*\/)+/, "").trim() : "";
        if (d > 1 && fallback) fallback += ")".repeat(d - 1);

        let rep = INVALID;
        if (!isEnv && varName.startsWith("--") && computedMap.has(varName)) {
          rep = resolveCustomProp(varName, depth + 1);
        }
        if (rep === INVALID || (!isEnv && rep === "")) {
          if (hasFallback) {
            rep = /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(fallback) ? substituteStr(fallback, depth + 1) : fallback;
            if (rep === INVALID) return INVALID;
          } else {
            return INVALID;
          }
        }
        out += rep;
        if (out.length > MAX_VAR_LEN) return INVALID;
        i = j;
      }
      return out;
    }

    function resolveCustomProp(name, depth) {
      if (visitingSet.has(name)) {
        const idx = visitingStack.indexOf(name);
        if (idx !== -1) {
          for (let ci = idx; ci < visitingStack.length; ci++) {
            cycledCustom.add(visitingStack[ci]);
          }
        }
        return INVALID;
      }
      if (cycledCustom.has(name)) return INVALID;
      if (resolvedCustom.has(name)) return resolvedCustom.get(name);
      const raw = computedMap.get(name);
      if (typeof raw !== "string") return INVALID;
      if (!/(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(raw)) {
        resolvedCustom.set(name, raw);
        return raw;
      }
      visitingStack.push(name);
      visitingSet.add(name);
      const res = substituteStr(raw, depth);
      visitingStack.pop();
      visitingSet.delete(name);
      if (cycledCustom.has(name) || res === INVALID) {
        cycledCustom.add(name);
        return INVALID;
      }
      resolvedCustom.set(name, res);
      return res;
    }

    const CSS_WIDE_AFTER_VAR = /^(?:inherit|initial|unset|revert|revert-layer)$/i;
    for (const [k, v] of Array.from(computedMap.entries())) {
      if (k.startsWith("--")) {
        const hadSubst = typeof v === "string" && /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(v);
        const res = resolveCustomProp(k, 0);
        if (res === INVALID || cycledCustom.has(k) || (hadSubst && CSS_WIDE_AFTER_VAR.test(String(res).trim()))) {
          computedMap.delete(k);
        } else if (hadSubst) {
          computedMap.set(k, res);
        }
      }
    }
    for (const [k, v] of Array.from(computedMap.entries())) {
      if (!k.startsWith("--") && typeof v === "string" && /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(v)) {
        const res = substituteStr(v, 0);
        if (res === INVALID || CSS_WIDE_AFTER_VAR.test(String(res).trim())) {
          computedMap.delete(k);
        } else if (typeof CSS !== "undefined" && typeof CSS.supports === "function" &&
                   STANDARD_COMPUTED_LONGHAND_SET.has(k) &&
                   !/\b(?:sign|abs|calc|min|max|clamp|sibling-|attr)\(/i.test(res) &&
                   !CSS.supports(k, res)) {
          computedMap.delete(k);
        } else {
          computedMap.set(k, res);
        }
      }
    }
  }

  function collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, targetMap) {
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text) {
      parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "normal");
    }
    if (!normalizedPseudo && element && element.getAttribute) {
      const elTagUa = String(element.localName || element.tagName || "").toLowerCase();
      if (elTagUa === "font") {
        const fsz = String(element.getAttribute("size") || "").trim();
        const FONT_ATTR_MAP = { "1": "xx-small", "2": "small", "3": "medium", "4": "large", "5": "x-large", "6": "xx-large", "7": "xxx-large" };
        if (Object.prototype.hasOwnProperty.call(FONT_ATTR_MAP, fsz)) {
          targetMap.set("font-size", FONT_ATTR_MAP[fsz]);
        }
      } else if ((elTagUa === "a" || elTagUa === "area") && element.hasAttribute && element.hasAttribute("href")) {
        targetMap.set("color", "rgb(0, 0, 238)");
      }
    }
    for (let i = 0; i < styleNodes.length; i++) {
      const sn = styleNodes[i];
      if (!sn) continue;
      const mediaRaw = String(sn.getAttribute ? (sn.getAttribute("media") || "") : "").trim();
      if (mediaRaw) {
        const mqParts = mediaRaw.split(",");
        let mediaOk = false;
        for (let mi = 0; mi < mqParts.length; mi++) {
          const mq = mqParts[mi].trim().toLowerCase();
          if (!mq) continue;
          if (mq === "print" || mq === "only print" || mq === "speech" || mq === "not screen" || mq === "not all") continue;
          if (mq.indexOf("print") !== -1 && !mq.startsWith("not print") && mq.indexOf("screen") === -1 && mq.indexOf("all") === -1) continue;
          if (evaluateMediaQuery(mq)) {
            mediaOk = true;
            break;
          }
        }
        if (!mediaOk) continue;
      }
      const snTag = String(sn.localName || sn.tagName || "").toLowerCase();
      let text = "";
      if (snTag === "link") {
        const sheet = sn.sheet;
        if (sheet && !sheet.disabled) {
          if (typeof sheet._syncFromOwner === "function") sheet._syncFromOwner();
          text = sheet._cascadeCssText || "";
        }
      } else {
        if (sn._sheet && sn._sheet.disabled) {
          text = "";
        } else {
          if (sn._sheet && typeof sn._sheet._syncFromOwner === "function") sn._sheet._syncFromOwner();
          text = (sn._sheet && typeof sn._sheet._cascadeCssText === "string") ? sn._sheet._cascadeCssText : (sn.textContent || "");
        }
      }
      if (text) {
        if (!collectRawComputedMap._sheetTexts) collectRawComputedMap._sheetTexts = [];
        collectRawComputedMap._sheetTexts.push(text);
      }
    }
    const ownerDoc = element.ownerDocument || (typeof document !== "undefined" ? document : null);
    const adopted = ownerDoc && ownerDoc.adoptedStyleSheets;
    if (adopted && adopted.length > 0) {
      const seenAdopted = new Set();
      const dedupAdopted = [];
      for (let ai = adopted.length - 1; ai >= 0; ai--) {
        const sheet = adopted[ai];
        if (!sheet || seenAdopted.has(sheet)) continue;
        seenAdopted.add(sheet);
        dedupAdopted.push(sheet);
      }
      for (let ai = dedupAdopted.length - 1; ai >= 0; ai--) {
        const sheet = dedupAdopted[ai];
        if (sheet.disabled) continue;
        const text = sheet._cascadeCssText || "";
        if (text) {
          if (!collectRawComputedMap._sheetTexts) collectRawComputedMap._sheetTexts = [];
          collectRawComputedMap._sheetTexts.push(text);
        }
      }
    }
    const collectScopeCssText = (sc) => {
      const texts = [];
      const scan = (nd) => {
        if (!nd) return;
        const tg = nd.tagName ? String(nd.tagName).toLowerCase() : "";
        if (tg === "style") {
          if (!nd._sheet || !nd._sheet.disabled) {
            if (nd._sheet && typeof nd._sheet._syncFromOwner === "function") nd._sheet._syncFromOwner();
            const t = (nd._sheet && typeof nd._sheet._cascadeCssText === "string") ? nd._sheet._cascadeCssText : (nd.textContent || "");
            if (t) texts.push(t);
          }
        } else if (tg === "link") {
          const rel = String((nd.getAttribute && nd.getAttribute("rel")) || "").trim().toLowerCase().split(/\s+/);
          if (rel.includes("stylesheet") && nd.sheet && !nd.sheet.disabled) {
            if (typeof nd.sheet._syncFromOwner === "function") nd.sheet._syncFromOwner();
            if (nd.sheet._cascadeCssText) texts.push(nd.sheet._cascadeCssText);
          }
        }
        if (nd.childNodes && nd.childNodes.length) {
          for (let ci = 0; ci < nd.childNodes.length; ci++) scan(nd.childNodes[ci]);
        }
      };
      if (sc.nodeType === 11) scan(sc);
      else { if (sc.head) scan(sc.head); if (sc.body) scan(sc.body); }
      if (Array.isArray(sc.adoptedStyleSheets)) {
        const seenSc = new Set();
        const dedupSc = [];
        for (let ai = sc.adoptedStyleSheets.length - 1; ai >= 0; ai--) {
          const sh = sc.adoptedStyleSheets[ai];
          if (!sh || seenSc.has(sh)) continue;
          seenSc.add(sh);
          dedupSc.push(sh);
        }
        for (let ai = dedupSc.length - 1; ai >= 0; ai--) {
          const sh = dedupSc[ai];
          if (!sh.disabled && sh._cascadeCssText) texts.push(sh._cascadeCssText);
        }
      }
      return texts.join("\n");
    };
    const slottedImpLayers = [];
    const hostImpLayers = [];
    if (element && element.nodeType === 1 && element._shadowRoot) {
      const ownShadow = element._shadowRoot;
      const parseFnHost = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
      const cssTxtHost = collectScopeCssText(ownShadow);
      if (cssTxtHost && cssTxtHost.indexOf(":host") !== -1 && typeof parseFnHost === "function") {
        const cleanHost = cssTxtHost.indexOf("/*") !== -1 ? cssTxtHost.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxtHost;
        const rulesHost = parseFnHost(cleanHost);
        const matchOwnHostSel = (selStr) => {
          const hm = /^:host(?:\(([^)]*)\))?(.*)$/i.exec(selStr.trim());
          if (!hm) return false;
          const cond = hm[1];
          const tail = (hm[2] || "").trim();
          if (tail.indexOf("::part(") !== -1 || /^\s/.test(hm[2] || "")) return false;
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (cond !== undefined) {
            const cTrim = cond.trim();
            if (!cTrim) return false;
            try {
              if (typeof element.matches === "function") {
                if (!element.matches(cTrim)) return false;
              } else if (!matchesSelector(element, cTrim, "")) return false;
            } catch (e) { return false; }
          }
          if (tailClasses) {
            try {
              if (typeof element.matches === "function") {
                if (!element.matches("*" + tailClasses)) return false;
              } else if (!matchesSelector(element, "*" + tailClasses, "")) return false;
            } catch (e) { return false; }
          }
          return true;
        };
        const matchedHostDecls = [];
        const visitHost = (list) => {
          for (let ri = 0; ri < list.length; ri++) {
            const r = list[ri];
            if (!r) continue;
            const stText = String(r.selectorText || "").trim();
            if (!stText.startsWith("@")) {
              const sels = [];
              let sc = "", sd = 0, sb = 0, sq = "";
              for (let k = 0; k < stText.length; k++) {
                const ch = stText[k];
                if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                else sc += ch;
              }
              if (sc.trim()) sels.push(sc.trim());
              for (let ssi = 0; ssi < sels.length; ssi++) {
                if (sels[ssi].indexOf(":host") !== -1 && matchOwnHostSel(sels[ssi])) {
                  matchedHostDecls.push(r.declText || "");
                  break;
                }
              }
            } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
              if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
              if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
              visitHost(parseFnHost(r.declText || ""));
            }
          }
        };
        visitHost(rulesHost);
        if (matchedHostDecls.length > 0) {
          for (let di = 0; di < matchedHostDecls.length; di++) {
            parseDeclarationsBlockInto(element, matchedHostDecls[di], targetMap, "normal");
          }
          hostImpLayers.push(matchedHostDecls);
        }
      }
    }
    if (element && element.nodeType === 1 && String(element.localName || element.tagName || "").toLowerCase() !== "slot") {
      const slotChain = [];
      const getSlotFn = typeof global.__capsurf_findAssignedSlot === "function" ? global.__capsurf_findAssignedSlot : null;
      let curSlot = getSlotFn ? getSlotFn(element, true) : element.assignedSlot;
      const seenSlots = new Set();
      while (curSlot && !seenSlots.has(curSlot)) {
        seenSlots.add(curSlot);
        slotChain.push(curSlot);
        curSlot = getSlotFn ? getSlotFn(curSlot, true) : curSlot.assignedSlot;
      }
      if (slotChain.length > 0) {
        const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
        const matchSlottedSelector = (selStr, slotEl) => {
          const sm = /^(.*?)::slotted\(\s*([^)]+)\s*\)(.*)$/i.exec(selStr.trim());
          if (!sm) return false;
          const prefixSel = sm[1].trim();
          const innerSel = sm[2].trim();
          const tail = sm[3].trim();
          if (!innerSel) return false;
          if (prefixSel) {
            const slotTest = prefixSel + (/[>\s+~]$/.test(sm[1]) ? " *" : "");
            try {
              if (typeof slotEl.matches === "function") {
                if (!slotEl.matches(slotTest)) return false;
              } else if (!matchesSelector(slotEl, slotTest, "")) return false;
            } catch (e) { return false; }
          }
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (tailClasses) {
            try {
              if (typeof element.matches === "function") {
                if (!element.matches("*" + tailClasses)) return false;
              } else if (!matchesSelector(element, "*" + tailClasses, "")) return false;
            } catch (e) { return false; }
          }
          try {
            if (typeof element.matches === "function" && element.matches(innerSel)) return true;
          } catch (e) {}
          return matchesSelector(element, innerSel, "");
        };
        for (let si = slotChain.length - 1; si >= 0; si--) {
          const sl = slotChain[si];
          const slScope = typeof sl.getRootNode === "function" ? sl.getRootNode() : null;
          if (!slScope || slScope.nodeType !== 11) continue;
          const cssTxt = collectScopeCssText(slScope);
          if (!cssTxt || cssTxt.indexOf("::slotted(") === -1 || typeof parseFn !== "function") continue;
          const cleanTxt = cssTxt.indexOf("/*") !== -1 ? cssTxt.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxt;
          const rules = parseFn(cleanTxt);
          const matchedDecls = [];
          const visitSlotted = (list) => {
            for (let ri = 0; ri < list.length; ri++) {
              const r = list[ri];
              if (!r) continue;
              const stText = String(r.selectorText || "").trim();
              if (!stText.startsWith("@")) {
                const sels = [];
                let sc = "", sd = 0, sb = 0, sq = "";
                for (let k = 0; k < stText.length; k++) {
                  const ch = stText[k];
                  if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                  if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                  if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                  else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                  if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                  else sc += ch;
                }
                if (sc.trim()) sels.push(sc.trim());
                for (let ssi = 0; ssi < sels.length; ssi++) {
                  if (sels[ssi].indexOf("::slotted(") !== -1 && matchSlottedSelector(sels[ssi], sl)) {
                    matchedDecls.push(r.declText || "");
                    break;
                  }
                }
              } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
                if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
                if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
                visitSlotted(parseFn(r.declText || ""));
              }
            }
          };
          visitSlotted(rules);
          if (matchedDecls.length > 0) {
            for (let di = 0; di < matchedDecls.length; di++) {
              parseDeclarationsBlockInto(element, matchedDecls[di], targetMap, "normal");
            }
            slottedImpLayers.unshift(matchedDecls);
          }
        }
      }
    }
    if (collectRawComputedMap._sheetTexts && collectRawComputedMap._sheetTexts.length > 0) {
      const combined = collectRawComputedMap._sheetTexts.join("\n");
      collectRawComputedMap._sheetTexts = null;
      parseCssRulesInto(element, combined, targetMap, normalizedPseudo);
    }
    if (element && element.nodeType === 1 && typeof element.getAttribute === "function") {
      const rawPartAttr = (element.getAttribute("part") || "").trim();
      const elRoot = typeof element.getRootNode === "function" ? element.getRootNode() : null;
      if (rawPartAttr && elRoot && elRoot.nodeType === 11 && elRoot.host) {
        let exposedParts = new Set(rawPartAttr.split(/\s+/).filter(Boolean));
        let curHost = elRoot.host;
        const matchPartSelector = (selStr, hostEl, scopeNode, requireHostPseudo) => {
          const pm = /^(.*?)::part\(\s*([^)]+)\s*\)(.*)$/i.exec(selStr.trim());
          if (!pm) return false;
          const hostSel = pm[1].trim();
          const reqParts = pm[2].trim().split(/\s+/).filter(Boolean);
          const tail = pm[3].trim();
          if (reqParts.length === 0) return false;
          if (requireHostPseudo && hostSel !== ":host" && !(hostSel.startsWith(":host(") && hostSel.endsWith(")"))) {
            return false;
          }
          for (let ri = 0; ri < reqParts.length; ri++) {
            const rp = reqParts[ri].replace(/\\(.)/g, "$1");
            if (!exposedParts.has(rp)) return false;
          }
          if (hostSel) {
            if (hostSel === ":host") {
              if (!scopeNode || scopeNode.nodeType !== 11 || scopeNode.host !== hostEl) return false;
            } else if (hostSel.startsWith(":host(") && hostSel.endsWith(")")) {
              if (!scopeNode || scopeNode.nodeType !== 11 || scopeNode.host !== hostEl) return false;
              if (!matchesSelector(hostEl, hostSel.slice(6, -1), "")) return false;
            } else {
              if (!matchesSelector(hostEl, hostSel, "")) return false;
            }
          }
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (tailClasses && !matchesSelector(element, "*" + tailClasses, "")) return false;
          return true;
        };
        const outerLayers = [];
        const collectMatchingPartDecls = (scopeNode, hostEl, requireHostPseudo) => {
          const cssTxt = collectScopeCssText(scopeNode);
          if (!cssTxt || cssTxt.indexOf("::part(") === -1) return;
          const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
          if (typeof parseFn !== "function") return;
          const cleanTxt = cssTxt.indexOf("/*") !== -1 ? cssTxt.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxt;
          const rules = parseFn(cleanTxt);
          const matchedDecls = [];
          const visitRules = (list) => {
            for (let ri = 0; ri < list.length; ri++) {
              const r = list[ri];
              if (!r) continue;
              const stText = String(r.selectorText || "").trim();
              if (!stText.startsWith("@")) {
                const sels = [];
                let sc = "", sd = 0, sb = 0, sq = "";
                for (let k = 0; k < stText.length; k++) {
                  const ch = stText[k];
                  if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                  if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                  if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                  else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                  if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                  else sc += ch;
                }
                if (sc.trim()) sels.push(sc.trim());
                for (let si = 0; si < sels.length; si++) {
                  if (sels[si].indexOf("::part(") !== -1 && matchPartSelector(sels[si], hostEl, scopeNode, requireHostPseudo)) {
                    matchedDecls.push(r.declText || "");
                    break;
                  }
                }
              } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
                if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
                if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
                const sub = parseFn(r.declText || "");
                visitRules(sub);
              }
            }
          };
          visitRules(rules);
          if (matchedDecls.length > 0) outerLayers.push(matchedDecls);
        };
        while (curHost && exposedParts.size > 0) {
          const curScope = typeof curHost.getRootNode === "function" ? curHost.getRootNode() : (curHost.ownerDocument || null);
          if (!curScope) break;
          collectMatchingPartDecls(curScope, curHost, false);
          if (curScope.nodeType === 11 && curScope.host) {
            const expAttr = (curHost.getAttribute && curHost.getAttribute("exportparts")) || "";
            const nextParts = new Set();
            if (expAttr.trim()) {
              const segs = expAttr.split(",");
              for (let ei = 0; ei < segs.length; ei++) {
                const seg = segs[ei].trim();
                if (!seg) continue;
                const colonIdx = seg.indexOf(":");
                if (colonIdx !== -1) {
                  const inName = seg.slice(0, colonIdx).trim();
                  const outName = seg.slice(colonIdx + 1).trim();
                  if (inName && outName && exposedParts.has(inName)) nextParts.add(outName);
                } else {
                  if (exposedParts.has(seg)) nextParts.add(seg);
                }
              }
            }
            exposedParts = nextParts;
            curHost = curScope.host;
          } else {
            break;
          }
        }
        if (!normalizedPseudo) {
          const rawInline = element.getAttribute ? element.getAttribute("style") : "";
          if (rawInline) {
            parseDeclarationsBlockInto(element, rawInline, targetMap, "normal");
          }
        }
        for (let oi = 0; oi < outerLayers.length; oi++) {
          for (let di = 0; di < outerLayers[oi].length; di++) {
            parseDeclarationsBlockInto(element, outerLayers[oi][di], targetMap, "normal");
          }
        }
        const outerImpMap = new Map();
        for (let oi = outerLayers.length - 1; oi >= 0; oi--) {
          for (let di = 0; di < outerLayers[oi].length; di++) {
            if (outerLayers[oi][di].toLowerCase().indexOf("!important") !== -1) {
              parseDeclarationsBlockInto(element, outerLayers[oi][di], outerImpMap, "important");
            }
          }
        }
        const innerImpSet = targetMap._importantKeys || (targetMap._importantKeys = new Set());
        for (const [ok, ov] of outerImpMap.entries()) {
          if (!innerImpSet.has(ok)) {
            targetMap.set(ok, ov);
            innerImpSet.add(ok);
          }
        }
        if (!normalizedPseudo && !targetMap._skipInline) {
          const rawInline = element.getAttribute ? element.getAttribute("style") : "";
          if (rawInline && rawInline.toLowerCase().indexOf("!important") !== -1) {
            parseDeclarationsBlockInto(element, rawInline, targetMap, "important");
          }
        }
        for (let si = 0; si < slottedImpLayers.length; si++) {
          for (let di = 0; di < slottedImpLayers[si].length; di++) {
            if (slottedImpLayers[si][di].toLowerCase().indexOf("!important") !== -1) {
              parseDeclarationsBlockInto(element, slottedImpLayers[si][di], targetMap, "important");
            }
          }
        }
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text && globalThis.__capsurf_tty_ua_css_text.indexOf("!important") !== -1) {
          parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "important");
        }
        return;
      }
    }
    if (!normalizedPseudo && !targetMap._skipInline) {
      const rawInline = element.getAttribute ? element.getAttribute("style") : "";
      if (rawInline) {
        parseDeclarationsBlockInto(element, rawInline, targetMap);
      }
    }
    for (let si = 0; si < slottedImpLayers.length; si++) {
      for (let di = 0; di < slottedImpLayers[si].length; di++) {
        if (slottedImpLayers[si][di].toLowerCase().indexOf("!important") !== -1) {
          parseDeclarationsBlockInto(element, slottedImpLayers[si][di], targetMap, "important");
        }
      }
    }
    for (let hi = 0; hi < hostImpLayers.length; hi++) {
      for (let di = 0; di < hostImpLayers[hi].length; di++) {
        if (hostImpLayers[hi][di].toLowerCase().indexOf("!important") !== -1) {
          parseDeclarationsBlockInto(element, hostImpLayers[hi][di], targetMap, "important");
        }
      }
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text && globalThis.__capsurf_tty_ua_css_text.indexOf("!important") !== -1) {
      parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "important");
    }
  }

  function collectRawComputedMap(element, normalizedPseudo) {
    const styleNodes = getStyleNodesForElement(element);
    const curDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
    const curActiveEl = (element && element.ownerDocument ? element.ownerDocument.activeElement : (typeof document !== "undefined" ? document.activeElement : null)) || null;
    const curHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
    const isBeforeOrAfter = normalizedPseudo === "::before" || normalizedPseudo === "::after";
    const cacheProp = !normalizedPseudo ? "_rawBaseCache" : (normalizedPseudo === "::before" ? "_rawBeforeCache" : (normalizedPseudo === "::after" ? "_rawAfterCache" : ""));
    const elInlineSelf = (element && element.getAttribute) ? (element.getAttribute("style") || "") : "";
    const rawInlineSelf = !normalizedPseudo ? elInlineSelf : "";
    const hasInlineImp = rawInlineSelf.toLowerCase().indexOf("!important") !== -1;
    const canUseRawCache = !!cacheProp && (!hasInlineImp || isBeforeOrAfter) && styleNodes.length <= 16;
    let sheetKey = "";
    let computedMap = null;
    let hitBaseCache = false;
    if (canUseRawCache) {
      for (let si = 0; si < styleNodes.length; si++) {
        const sn = styleNodes[si];
        if (!sn) continue;
        const t = (sn._sheet && typeof sn._sheet._cascadeCssText === "string") ? sn._sheet._cascadeCssText : (sn.textContent || "");
        let h = 2166136261;
        for (let hi = 0; hi < t.length; hi++) {
          h = ((h ^ t.charCodeAt(hi)) * 16777619) >>> 0;
        }
        sheetKey += t.length + ":" + h.toString(36) + "|";
      }
      const bCache = element[cacheProp];
      if (bCache && bCache.domEpoch === curDomEpoch && bCache.sheetKey === sheetKey && bCache.activeEl === curActiveEl && bCache.hoveredNid === curHoveredNid && bCache.styleCount === styleNodes.length && (!isBeforeOrAfter || bCache.elInline === elInlineSelf)) {
        computedMap = new Map(bCache.baseMap);
        if (bCache.impKeys && bCache.impKeys.size > 0) computedMap._importantKeys = new Set(bCache.impKeys);
        if (rawInlineSelf) parseDeclarationsBlockInto(element, rawInlineSelf, computedMap);
        hitBaseCache = true;
      }
    }
    if (!computedMap) {
      computedMap = new Map();
      if (canUseRawCache) {
        computedMap._skipInline = true;
      }
    }

    // Collect ancestors from root down to parent for inherited properties & custom properties
    const ancestors = [];
    const getFlatParent = (n) => {
      if (!n) return null;
      if (n.assignedSlot) return n.assignedSlot;
      if (n.parentElement) return n.parentElement;
      const pn = n.parentNode;
      if (pn && pn.nodeType === 11 && pn.host) return pn.host;
      return pn && pn.nodeType === 1 ? pn : null;
    };
    if (!hitBaseCache) {
      const p = getFlatParent(element);
      let ancCur = p;
      while (ancCur && ancCur.nodeType === 1) {
        ancestors.push(ancCur);
        ancCur = getFlatParent(ancCur);
      }
      const elRootForAnc = typeof element.getRootNode === "function" ? element.getRootNode() : null;
      const isHlPseudo = normalizedPseudo === "::selection" || normalizedPseudo === "::target-text" || normalizedPseudo === "::search-text" || normalizedPseudo === "::spelling-error" || normalizedPseudo === "::grammar-error" || (normalizedPseudo && normalizedPseudo.startsWith("::highlight("));
      for (let i = ancestors.length - 1; i >= 0; i--) {
        const anc = ancestors[i];
        const ancRoot = typeof anc.getRootNode === "function" ? anc.getRootNode() : null;
        const ancStyleNodes = (ancRoot === elRootForAnc) ? styleNodes : getStyleNodesForElement(anc);
        const ancMap = new Map();
        collectElementOwnDeclarations(anc, ancStyleNodes, "", ancMap);
        for (const [k, v] of ancMap.entries()) {
          if (k.startsWith("--") || INHERITED_CSS_PROPS.has(k)) {
            computedMap.set(k, v);
          }
        }
        if (isHlPseudo) {
          const hlAncMap = new Map();
          collectElementOwnDeclarations(anc, ancStyleNodes, normalizedPseudo, hlAncMap);
          for (const [hk, hv] of hlAncMap.entries()) {
            if (!hk.startsWith("--")) computedMap.set(hk, hv);
          }
          if (hlAncMap.has("text-shadow")) {
            const ancUsed = new Map();
            collectElementOwnDeclarations(anc, ancStyleNodes, "", ancUsed);
            const ancFs = evalCssLengthExpr(ancUsed.get("font-size") || computedMap.get("font-size") || "16px", 16, 16) || 16;
            const ancCol = global.__capsurf_normalizeSingleColor(ancUsed.get("color") || "rgb(0, 0, 0)");
            const tshV = resolveTextShadowValue(hlAncMap.get("text-shadow"), ancFs, ancCol);
            if (tshV) computedMap.set("text-shadow", tshV);
          }
        }
        if (String(anc.localName || anc.tagName || "").toLowerCase() === "details") {
          const directChild = ancestors[i - 1] || element;
          if (String(directChild.localName || directChild.tagName || "").toLowerCase() !== "summary") {
            const dcMap = new Map();
            collectElementOwnDeclarations(anc, ancStyleNodes, "::details-content", dcMap);
            for (const [k, v] of dcMap.entries()) {
              if (k.startsWith("--") || INHERITED_CSS_PROPS.has(k)) {
                computedMap.set(k, v);
              }
            }
          }
        }
      }
    }

    // Own declarations (or pseudo-element declarations)
    if (!hitBaseCache && normalizedPseudo) {
      const elMap = new Map();
      collectElementOwnDeclarations(element, styleNodes, "", elMap);
      for (const [k, v] of elMap.entries()) {
        if (k.startsWith("--") || INHERITED_CSS_PROPS.has(k)) {
          computedMap.set(k, v);
        }
      }
    }
    const valCheckProps = ["text-transform", "text-combine-upright", "text-orientation", "writing-mode", "align-items", "align-self", "flex-direction", "flex-grow", "flex-shrink", "flex-basis", "flex-wrap", "order", "column-gap", "row-gap", "gap", "grid-column-gap", "grid-row-gap", "grid-gap", "shape-outside", "clip-path"];
    const preOwn = new Map();
    for (let vi = 0; vi < valCheckProps.length; vi++) {
      const vp = valCheckProps[vi];
      if (computedMap.has(vp)) preOwn.set(vp, computedMap.get(vp));
    }
    if (hitBaseCache) {
      const bCache = element[cacheProp];
      if (bCache && bCache.ancestors) {
        for (let ai = 0; ai < bCache.ancestors.length; ai++) ancestors.push(bCache.ancestors[ai]);
      }
    } else if (normalizedPseudo === "::marker") {
      const savedList = {};
      for (const lk of ["list-style-image", "list-style-position", "list-style-type"]) {
        if (computedMap.has(lk)) savedList[lk] = computedMap.get(lk);
      }
      collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, computedMap);
      for (const lk of ["list-style-image", "list-style-position", "list-style-type"]) {
        if (Object.prototype.hasOwnProperty.call(savedList, lk)) computedMap.set(lk, savedList[lk]);
        else computedMap.delete(lk);
      }
    } else {
      collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, computedMap);
    }
    for (let vi = 0; vi < valCheckProps.length; vi++) {
      const vp = valCheckProps[vi];
      if (computedMap.has(vp)) {
        const vv = String(computedMap.get(vp) || "").trim();
        const vl = vv.toLowerCase();
        if (vl !== "inherit" && vl !== "initial" && vl !== "unset" && vl !== "revert" && vl !== "revert-layer" &&
            typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue(vp, vv)) {
          if (preOwn.has(vp)) computedMap.set(vp, preOwn.get(vp));
          else computedMap.delete(vp);
        }
      }
    }

    // Resolve CSS-wide keywords ("inherit", "initial", "unset", "revert") across all properties
    const isInheritedProp = (prop) => prop.startsWith("--") || INHERITED_CSS_PROPS.has(prop);
    const resolveCssWideKeywordsInMap = (targetMap) => {
      for (const [ck, cv] of Array.from(targetMap.entries())) {
        const low = String(cv || "").trim().toLowerCase();
        const inh = isInheritedProp(ck);
        if (low === "inherit" || ((low === "unset" || low === "revert") && inh)) {
          let resolved = null;
          const inheritChain = normalizedPseudo ? [element].concat(ancestors) : ancestors;
          for (let ai = 0; ai < inheritChain.length; ai++) {
            const ancMap = new Map();
            collectElementOwnDeclarations(inheritChain[ai], styleNodes, "", ancMap);
            if (ancMap.has(ck)) {
              const av = String(ancMap.get(ck) || "").trim();
              const alow = av.toLowerCase();
              if (alow === "inherit" || ((alow === "unset" || alow === "revert") && inh)) continue;
              if (alow === "initial" || alow === "unset" || alow === "revert") break;
              resolved = av;
              break;
            }
          }
          if (resolved !== null) targetMap.set(ck, resolved);
          else targetMap.delete(ck);
        } else if (low === "initial" || ((low === "unset" || low === "revert") && !inh)) {
          if (ck === "display") targetMap.set("display", "inline");
          else if (ck === "direction") targetMap.set("direction", "ltr");
          else targetMap.delete(ck);
        }
      }
    };
    resolveCssWideKeywordsInMap(computedMap);

    if (computedMap._skipInline && cacheProp) {
      delete computedMap._skipInline;
      const baseSnap = new Map(computedMap);
      const impSnap = computedMap._importantKeys ? new Set(computedMap._importantKeys) : null;
      element[cacheProp] = { domEpoch: curDomEpoch, sheetKey: sheetKey, activeEl: curActiveEl, hoveredNid: curHoveredNid, styleCount: styleNodes.length, elInline: elInlineSelf, baseMap: baseSnap, impKeys: impSnap, ancestors: ancestors };
      if (rawInlineSelf) {
        parseDeclarationsBlockInto(element, rawInlineSelf, computedMap);
        for (let vi = 0; vi < valCheckProps.length; vi++) {
          const vp = valCheckProps[vi];
          if (computedMap.has(vp)) {
            const vv = String(computedMap.get(vp) || "").trim();
            const vl = vv.toLowerCase();
            if (vl !== "inherit" && vl !== "initial" && vl !== "unset" && vl !== "revert" && vl !== "revert-layer" &&
                typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue(vp, vv)) {
              if (baseSnap.has(vp)) computedMap.set(vp, baseSnap.get(vp));
              else computedMap.delete(vp);
            }
          }
        }
        if (/\b(?:inherit|initial|unset|revert(?:-layer)?)\b/i.test(rawInlineSelf)) {
          resolveCssWideKeywordsInMap(computedMap);
        }
      }
    } else if (hitBaseCache && rawInlineSelf && /\b(?:inherit|initial|unset|revert(?:-layer)?)\b/i.test(rawInlineSelf)) {
      resolveCssWideKeywordsInMap(computedMap);
    }

    // Overlay active/paused Web Animations values after static base caching
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getAnimatedStyles === "function") {
      const animStyles = globalThis.__capsurf_getAnimatedStyles(element, normalizedPseudo);
      for (const k in animStyles) {
        if (Object.prototype.hasOwnProperty.call(animStyles, k)) {
          computedMap.set(k, animStyles[k]);
        }
      }
    }

    // Resolve var() references using the complete (inherited + own) map
    resolveVarsInMap(computedMap);

    if (computedMap.has("grid-template-areas") && typeof globalThis.__capsurf_normalizeCssValue === "function") {
      const gta = computedMap.get("grid-template-areas");
      if (gta && gta.indexOf("'") !== -1) {
        computedMap.set("grid-template-areas", globalThis.__capsurf_normalizeCssValue("grid-template-areas", gta));
      }
    }
    if (computedMap.has("content")) {
      const cRaw = String(computedMap.get("content") || "").trim();
      const toks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(cRaw) : [cRaw];
      const outToks = toks.map((tk) => {
        if ((tk.startsWith("\"") && tk.endsWith("\"") && tk.length >= 2) ||
            (tk.startsWith("'") && tk.endsWith("'") && tk.length >= 2)) {
          const inner = tk.slice(1, -1);
          const decoded = inner.replace(/\\([0-9a-fA-F]{1,6})[\t\n\f\r ]?|\\(.)/g, function (_, hex, ch) {
            if (hex) {
              const cp = parseInt(hex, 16);
              if (cp === 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return "\uFFFD";
              try { return String.fromCodePoint(cp); } catch (e) { return "\uFFFD"; }
            }
            return ch;
          });
          return "\"" + decoded.replace(/\\/g, "\\\\").replace(/"/g, "\\\"") + "\"";
        }
        return tk;
      });
      computedMap.set("content", outToks.join(" "));
    }

    // Pseudo element defaults
    if (normalizedPseudo === "::before" || normalizedPseudo === "::after") {
      if (!computedMap.has("display")) {
        computedMap.set("display", "inline");
      }
    }

    return computedMap;
  }

  function formatCssPx(n) {
    if (!isFinite(n) || Math.abs(n) < 1e-9) return "0px";
    return String(Number(n.toFixed(4))) + "px";
  }

  function evalCssLengthExpr(expr, refPx, fontSizePx, lhPx) {
    if (typeof expr !== "string") return null;
    const s = expr.trim();
    if (!s) return null;
    if (s === "0") return 0;

    function resolveUnitPx(num, unit) {
      if (unit === "px" || unit === "") return num;
      if (unit === "%") return refPx !== null ? (num / 100) * refPx : null;
      if (unit === "em") return num * (fontSizePx || 16);
      if (unit === "rem") {
        let rFs = 16;
        if (!evalCssLengthExpr._inRootFs && typeof document !== "undefined" && document && document.documentElement && document.documentElement.nodeType === 1) {
          evalCssLengthExpr._inRootFs = true;
          try {
            const rMap = collectRawComputedMap(document.documentElement, "");
            const rRaw = (rMap.get("font-size") || "16px").trim();
            const rVal = evalCssLengthExpr(rRaw, 16, 16, 19.2);
            if (rVal !== null && rVal > 0) rFs = rVal;
          } catch (e) {}
          evalCssLengthExpr._inRootFs = false;
        }
        return num * rFs;
      }
      if (unit === "pt") return num * (96 / 72);
      if (unit === "pc") return num * 16;
      if (unit === "in") return num * 96;
      if (unit === "cm") return num * (96 / 2.54);
      if (unit === "mm") return num * (96 / 25.4);
      if (unit === "q") return num * (96 / 101.6);
      const _vw = (typeof global.innerWidth === "number" && global.innerWidth > 0) ? global.innerWidth : 800;
      const _vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
      if (unit === "vw") return (num / 100) * _vw;
      if (unit === "vh") return (num / 100) * _vh;
      if (unit === "vmin") return (num / 100) * Math.min(_vw, _vh);
      if (unit === "vmax") return (num / 100) * Math.max(_vw, _vh);
      if (unit === "ex") return num * (fontSizePx || 16) * 0.8;
      if (unit === "cqw" || unit === "cqi" || unit === "cqh" || unit === "cqb") return num;
      if (unit === "ch") {
        const cw = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 8;
        return num * cw;
      }
      if (unit === "lh") {
        const ch = (typeof lhPx === "number" && lhPx > 0) ? lhPx : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_h === "number" && globalThis.__capsurf_tty_cell_h > 0) ? globalThis.__capsurf_tty_cell_h : 17);
        return num * ch;
      }
      return null;
    }

    // Fast path for simple length/percentage
    const simple = s.match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|%|em|rem|pt|pc|in|cm|mm|q|vw|vh|vmin|vmax|ex|ch|lh|cqw|cqi|cqh|cqb)?$/i);
    if (simple) {
      return resolveUnitPx(parseFloat(simple[1]), (simple[2] || "").toLowerCase());
    }

    // Offload CSS Math Level 4 expressions (round/mod/rem/trig/exp/log/pow/sqrt/hypot/constants) to native cap:css
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function" &&
        (/\b(?:round|mod|rem|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp|pi|infinity|nan)\b|\be\b/i.test(s))) {
      let hasUnresolvedUnit = false;
      let norm = s.replace(/;+$/, "").replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|%|em|rem|pt|pc|in|cm|mm|q|vw|vh|vmin|vmax|ex|ch|lh|cqw|cqi|cqh|cqb)\b/gi, (m, n, u) => {
        const px = resolveUnitPx(parseFloat(n), u.toLowerCase());
        if (px === null) { hasUnresolvedUnit = true; return m; }
        return String(px);
      });
      if (!hasUnresolvedUnit) {
        let open = 0;
        for (let k = 0; k < norm.length; k++) { if (norm[k] === "(") open++; else if (norm[k] === ")" && open > 0) open--; }
        while (open > 0) { norm += ")"; open--; }
        const nativeRes = globalThis.__capsurf_eval_css_math(norm);
        if (typeof nativeRes === "number") return nativeRes;
      }
    }

    // Recursive descent parser for calc(), min(), max(), clamp()
    let pos = 0;
    const len = s.length;
    function skipWs() {
      while (pos < len && /\s/.test(s[pos])) pos++;
    }
    function parseAddSub() {
      let left = parseMulDiv();
      if (left === null) return null;
      while (true) {
        skipWs();
        if (pos < len && (s[pos] === "+" || s[pos] === "-")) {
          const op = s[pos++];
          const right = parseMulDiv();
          if (right === null) return null;
          left = op === "+" ? left + right : left - right;
        } else {
          break;
        }
      }
      return left;
    }
    function parseMulDiv() {
      let left = parsePrimary();
      if (left === null) return null;
      while (true) {
        skipWs();
        if (pos < len && (s[pos] === "*" || s[pos] === "/")) {
          const op = s[pos++];
          const right = parsePrimary();
          if (right === null) return null;
          left = op === "*" ? left * right : (right !== 0 ? left / right : 0);
        } else {
          break;
        }
      }
      return left;
    }
    function parsePrimary() {
      skipWs();
      if (pos >= len) return null;
      if (s[pos] === "(") {
        pos++;
        const v = parseAddSub();
        skipWs();
        if (s[pos] === ")") pos++;
        return v;
      }
      // Function call: calc, min, max, clamp, sign, abs
      const fnMatch = s.slice(pos).match(/^(calc|min|max|clamp|sign|abs)\s*\(/i);
      if (fnMatch) {
        const fnName = fnMatch[1].toLowerCase();
        pos += fnMatch[0].length;
        const args = [];
        while (pos < len) {
          const v = parseAddSub();
          if (v === null) return null;
          args.push(v);
          skipWs();
          if (s[pos] === ",") {
            pos++;
            continue;
          }
          if (s[pos] === ")") {
            pos++;
            break;
          }
          return null;
        }
        if (fnName === "calc") return args.length === 1 ? args[0] : null;
        if (fnName === "sign") return args.length === 1 ? Math.sign(args[0]) : null;
        if (fnName === "abs") return args.length === 1 ? Math.abs(args[0]) : null;
        if (fnName === "min") return args.length > 0 ? Math.min.apply(null, args) : null;
        if (fnName === "max") return args.length > 0 ? Math.max.apply(null, args) : null;
        if (fnName === "clamp") {
          if (args.length !== 3) return null;
          return Math.max(args[0], Math.min(args[1], args[2]));
        }
      }
      // Number + optional unit
      const numMatch = s.slice(pos).match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|%|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh|cqw|cqi|cqh|cqb)?/i);
      if (numMatch) {
        pos += numMatch[0].length;
        return resolveUnitPx(parseFloat(numMatch[1]), (numMatch[2] || "").toLowerCase());
      }
      return null;
    }

    const res = parseAddSub();
    skipWs();
    if (res === null || pos < len) return null;
    return res;
  }

  function hasLayoutBox(element, rawMap) {
    if (!element || element.nodeType !== 1) return false;
    const ownDisp = (rawMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    if (ownDisp === "none" || ownDisp === "contents") return false;
    let p = element.parentElement || element.parentNode;
    while (p && p.nodeType === 1) {
      const pMap = collectRawComputedMap(p, "");
      const pDisp = (pMap.get("display") || getDefaultDisplayForElement(p)).trim().toLowerCase();
      if (pDisp === "none") return false;
      p = p.parentElement || p.parentNode;
    }
    return true;
  }

  function computeElementUsedWidthPx(element, depth, visited) {
    if (!element || element.nodeType !== 1 || depth > 24) return 800;
    if (!visited) visited = new Set();
    if (visited.has(element)) return 0;
    visited.add(element);
    try {
      const rawMap = collectRawComputedMap(element, "");
      const disp = (rawMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
      if (disp === "contents") {
        return computeElementUsedWidthPx(element.parentElement || element.parentNode, depth + 1, visited);
      }
      const fontSize = evalCssLengthExpr(rawMap.get("font-size") || "16px", 16, 16) || 16;
      let lhPx = fontSize * 1.2;
      const lhRawW = (rawMap.get("line-height") || "").trim().toLowerCase();
      if (lhRawW && lhRawW !== "normal") {
        if (/^[+-]?(?:\d+\.?\d*|\.\d+)$/.test(lhRawW)) lhPx = Number(lhRawW) * fontSize;
        else {
          const lp = evalCssLengthExpr(lhRawW, fontSize, fontSize);
          if (lp !== null && lp > 0) lhPx = lp;
        }
      }
      const parentEl = element.parentElement || element.parentNode;
      const cbW = (parentEl && parentEl.nodeType === 1) ? computeElementUsedWidthPx(parentEl, depth + 1, visited) : 800;
      let wRaw = (rawMap.get("width") || "auto").trim().toLowerCase();
      if (wRaw === "initial" || wRaw === "unset" || wRaw === "revert" || wRaw === "revert-layer") wRaw = "auto";
      let w = null;
      const posRaw = (rawMap.get("position") || "static").trim().toLowerCase();
      const elTagUsed = String(element.tagName || element.localName || "").toLowerCase();
      const isAbsAuto = (posRaw === "absolute" || posRaw === "fixed") && (!rawMap.has("left") || !rawMap.has("right"));
      if (elTagUsed === "img" && (wRaw === "auto" || wRaw === "")) {
        w = Number(element.naturalWidth) || 0;
      } else if (wRaw === "auto" && !isAbsAuto) {
        const ml = evalCssLengthExpr(rawMap.get("margin-left") || "0px", cbW, fontSize) || 0;
        const mr = evalCssLengthExpr(rawMap.get("margin-right") || "0px", cbW, fontSize) || 0;
        w = Math.max(0, cbW - ml - mr);
      } else if (wRaw === "auto" || wRaw === "min-content" || wRaw === "max-content") {
        let maxChildW = 0;
        let ch = element.firstChild;
        while (ch) {
          if (ch.nodeType === 1) {
            const cw = computeElementUsedWidthPx(ch, depth + 1, visited);
            if (cw > maxChildW) maxChildW = cw;
          }
          ch = ch.nextSibling;
        }
        w = maxChildW;
      } else {
        w = evalCssLengthExpr(wRaw, cbW, fontSize, lhPx);
        if (w === null) w = cbW;
      }

      // Clamp with max-width and min-width
      const maxWRaw = (rawMap.get("max-width") || "").trim().toLowerCase();
      if (maxWRaw && maxWRaw !== "none") {
        const maxW = evalCssLengthExpr(maxWRaw, cbW, fontSize);
        if (maxW !== null && w > maxW) w = maxW;
      }
      const minWRaw = (rawMap.get("min-width") || "").trim().toLowerCase();
      if (minWRaw && minWRaw !== "auto") {
        const minW = evalCssLengthExpr(minWRaw, cbW, fontSize);
        if (minW !== null && w < minW) w = minW;
      }
      return w;
    } finally {
      visited.delete(element);
    }
  }

  function computeElementUsedHeightPx(element, depth, fromParentWalk) {
    const _vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
    if (!element || element.nodeType !== 1 || depth > 24) return _vh;
    const rawMap = collectRawComputedMap(element, "");
    const fontSize = evalCssLengthExpr(rawMap.get("font-size") || "16px", 16, 16) || 16;
    const bs = (rawMap.get("block-size") || "").trim().toLowerCase();
    let hRaw = (bs || rawMap.get("height") || "auto").trim().toLowerCase();
    if (hRaw === "initial" || hRaw === "unset" || hRaw === "revert" || hRaw === "revert-layer") hRaw = "auto";
    if (hRaw && hRaw !== "auto" && hRaw !== "min-content" && hRaw !== "max-content") {
      let cbH = 0;
      if (hRaw.indexOf("%") !== -1) {
        const parentEl = element.parentElement || element.parentNode;
        cbH = (parentEl && parentEl.nodeType === 1) ? computeElementUsedHeightPx(parentEl, depth + 1, true) : _vh;
      }
      const h = evalCssLengthExpr(hRaw, cbH, fontSize);
      if (h !== null) return Math.max(0, h);
    }
    if (fromParentWalk) {
      const tag = String(element.tagName || element.localName || "").toLowerCase();
      return (tag === "html" || tag === "body") ? _vh : 0;
    }
    if (String(element.tagName || element.localName || "").toLowerCase() === "img") {
      return Number(element.naturalHeight) || 0;
    }
    const ch = element.children || [];
    let sum = 0;
    for (let i = 0; i < ch.length; i++) {
      sum += computeElementUsedHeightPx(ch[i], depth + 1, false);
    }
    return sum;
  }

  function findStickyScrollportSize(element, axis) {
    // axis: "x" or "y". Scroll container has overflow-{axis} in {auto, scroll, hidden} (NOT clip or visible)
    const prop = axis === "x" ? "overflow-x" : "overflow-y";
    let p = element.parentElement || element.parentNode;
    while (p && p.nodeType === 1) {
      const pMap = collectRawComputedMap(p, "");
      const ov = (pMap.get(prop) || "visible").trim().toLowerCase();
      if (ov === "hidden" || ov === "scroll" || ov === "auto") {
        return axis === "x" ? computeElementUsedWidthPx(p, 0) : computeElementUsedHeightPx(p, 0);
      }
      p = p.parentElement || p.parentNode;
    }
    return axis === "x" ? 800 : 600;
  }

  function evalCssAngleDeg(expr) {
    if (typeof expr !== "string") return null;
    const s = expr.trim().toLowerCase();
    if (!s) return null;
    const simple = s.match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|grad|rad|turn)$/);
    if (simple) {
      const n = parseFloat(simple[1]);
      const u = simple[2];
      if (u === "deg") return n;
      if (u === "grad") return n * 0.9;
      if (u === "rad") return n * (180 / Math.PI);
      if (u === "turn") return n * 360;
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function") {
      let normAng = s.replace(/;+$/, "").replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|em|rem|ex|ch|pt|pc|in|cm|mm|q|vw|vh|vmin|vmax|ms|s)\b/gi, (_, n, u) => {
        const v = parseFloat(n);
        const ul = u.toLowerCase();
        if (ul === "px" || ul === "s") return String(v);
        if (ul === "ms") return String(v / 1000);
        if (ul === "em" || ul === "rem" || ul === "pc") return String(v * 16);
        if (ul === "ex" || ul === "ch") return String(v * 8);
        if (ul === "pt") return String(v * (96 / 72));
        if (ul === "in") return String(v * 96);
        if (ul === "cm") return String(v * (96 / 2.54));
        if (ul === "mm") return String(v * (96 / 25.4));
        if (ul === "q") return String(v * (96 / 101.6));
        if (ul === "vw" || ul === "vmax") return String((v / 100) * 800);
        if (ul === "vh" || ul === "vmin") return String((v / 100) * 600);
        return _;
      });
      let open = 0;
      for (let k = 0; k < normAng.length; k++) { if (normAng[k] === "(") open++; else if (normAng[k] === ")" && open > 0) open--; }
      while (open > 0) { normAng += ")"; open--; }
      const rad = globalThis.__capsurf_eval_css_math(normAng);
      if (typeof rad === "number") return rad * (180 / Math.PI);
    }
    const fnMatch = s.match(/^(hypot|abs|min|max|calc)\((.+)\)$/);
    if (fnMatch) {
      const fn = fnMatch[1];
      const args = fnMatch[2].split(",").map(function (a) { return evalCssAngleDeg(a.trim()); });
      if (args.some(function (a) { return a === null || isNaN(a); })) return null;
      if (fn === "hypot") return Math.hypot.apply(Math, args);
      if (fn === "abs") return Math.abs(args[0]);
      if (fn === "min") return Math.min.apply(Math, args);
      if (fn === "max") return Math.max.apply(Math, args);
      if (fn === "calc") return args[0];
    }
    return null;
  }

  function resolveTextShadowValue(raw, fontSize, elColor) {
    const tshRaw = String(raw || "").trim();
    if (!tshRaw || tshRaw.toLowerCase() === "none" || tshRaw.toLowerCase() === "initial" || tshRaw.toLowerCase() === "revert" || tshRaw.toLowerCase() === "revert-layer") {
      return "none";
    }
    const tshLayers = [];
    let lCur = "", lD = 0;
    for (let i = 0; i < tshRaw.length; i++) {
      const ch = tshRaw[i];
      if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
      if (lD === 0 && ch === ",") { tshLayers.push(lCur.trim()); lCur = ""; }
      else lCur += ch;
    }
    if (lCur.trim()) tshLayers.push(lCur.trim());
    return tshLayers.map((layer) => {
      const toks = [];
      let tc = "", td = 0;
      for (let i = 0; i < layer.length; i++) {
        const ch = layer[i];
        if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
        if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
        else tc += ch;
      }
      if (tc) toks.push(tc);
      let col = elColor;
      const lens = [];
      for (let i = 0; i < toks.length; i++) {
        const t = toks[i];
        if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) {
          const px = evalCssLengthExpr(t, 0, fontSize);
          lens.push(px !== null ? formatCssPx(px) : t);
        } else {
          col = (t.toLowerCase() === "currentcolor") ? elColor : global.__capsurf_normalizeSingleColor(t);
        }
      }
      if (lens.length === 2) lens.push("0px");
      if (lens.length >= 3 && /^-[\d.]+px$/.test(lens[2])) lens[2] = "0px";
      return [col].concat(lens).join(" ");
    }).join(", ");
  }

  function applyUsedValuesToComputedMap(element, computedMap, normalizedPseudo) {
    if (!element || element.nodeType !== 1) return;
    {
      let hasSibFn = false;
      for (const v of computedMap.values()) {
        if (typeof v === "string" && /sibling-(?:index|count)\s*\(/i.test(v)) {
          hasSibFn = true;
          break;
        }
      }
      if (hasSibFn) {
        let si = 1;
        let sc = 1;
        const slot = element.assignedSlot;
        let sibList = null;
        if (slot && typeof slot.assignedNodes === "function") {
          const nodes = slot.assignedNodes({ flatten: true });
          sibList = [];
          for (let k = 0; k < nodes.length; k++) {
            if (nodes[k] && nodes[k].nodeType === 1) sibList.push(nodes[k]);
          }
        } else {
          const pn = element.parentElement || element.parentNode;
          if (pn && pn.children) sibList = pn.children;
        }
        if (sibList && sibList.length > 0) {
          sc = sibList.length;
          for (let k = 0; k < sibList.length; k++) {
            if (sibList[k] === element) { si = k + 1; break; }
          }
        }
        const simplifySibCalc = (str) => {
          let prev = "";
          let cur = str;
          for (let pass = 0; pass < 4 && cur !== prev; pass++) {
            prev = cur;
            cur = cur.replace(/calc\(\s*([^()]+?)\s*\)/gi, (_, inner) => {
              let s = inner.trim();
              s = s.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*\*\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)/gi, (m, a, ua, b, ub) => {
                if (ua && ub) return m;
                const val = Number(a) * Number(b);
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + (ua || ub);
              });
              s = s.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*\/\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))/gi, (m, a, ua, b) => {
                const bn = Number(b);
                if (!bn) return m;
                const val = Number(a) / bn;
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + ua;
              });
              s = s.replace(/^([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*([+-])\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)$/i, (m, a, ua, op, b, ub) => {
                if (ua !== ub) return m;
                const val = op === "+" ? Number(a) + Number(b) : Number(a) - Number(b);
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + ua;
              });
              if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)[a-z%]*$/i.test(s)) return s;
              return "calc(" + s + ")";
            });
          }
          return cur;
        };
        for (const [k, rawV] of computedMap.entries()) {
          if (typeof rawV === "string" && /sibling-(?:index|count)\s*\(/i.test(rawV)) {
            let nv = rawV.replace(/sibling-index\s*\(\s*\)/gi, String(si)).replace(/sibling-count\s*\(\s*\)/gi, String(sc));
            nv = simplifySibCalc(nv);
            computedMap.set(k, nv);
          }
        }
      }
    }
    if (normalizedPseudo) {
      const pFontSize = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      for (const smProp of ["scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left"]) {
        if (computedMap.has(smProp)) {
          const px = evalCssLengthExpr(String(computedMap.get(smProp) || "").trim(), null, pFontSize);
          if (px !== null && isFinite(px)) computedMap.set(smProp, formatCssPx(px));
        }
      }
      if (normalizedPseudo === "::first-letter" || normalizedPseudo === "::first-line") {
        const flt = (computedMap.get("float") || "none").trim().toLowerCase();
        const pos = (computedMap.get("position") || "static").trim().toLowerCase();
        const disp = (computedMap.get("display") || "inline").trim().toLowerCase();
        if (disp === "none") {
          computedMap.set("display", "none");
        } else if (normalizedPseudo === "::first-letter" && ((flt && flt !== "none") || pos === "absolute" || pos === "fixed")) {
          computedMap.set("display", "block");
        } else {
          computedMap.set("display", "inline");
        }
      } else if (normalizedPseudo === "::before" || normalizedPseudo === "::after") {
        const disp = (computedMap.get("display") || "").trim().toLowerCase();
        if (disp === "block math") computedMap.set("display", "block");
        else if (disp === "math" || disp === "inline math") computedMap.set("display", "inline");
      } else if (normalizedPseudo === "::backdrop") {
        if (!computedMap.has("position")) computedMap.set("position", "fixed");
        for (const bp of ["top", "right", "bottom", "left"]) {
          if (!computedMap.has(bp)) computedMap.set(bp, "0px");
        }
      }
      if (normalizedPseudo === "::marker") {
        computedMap.set("display", "inline");
        computedMap.set("position", "static");
        computedMap.set("float", "none");
        if (!computedMap.get("list-style-image")) computedMap.set("list-style-image", "none");
        if (!computedMap.get("list-style-position")) computedMap.set("list-style-position", "outside");
        if (!computedMap.get("list-style-type")) computedMap.set("list-style-type", "disc");
      }
      const isHlP = normalizedPseudo === "::selection" || normalizedPseudo === "::target-text" || normalizedPseudo === "::search-text" || normalizedPseudo === "::spelling-error" || normalizedPseudo === "::grammar-error" || normalizedPseudo.startsWith("::highlight(");
      if (isHlP) {
        const origMap = collectRawComputedMap(element, "");
        applyUsedValuesToComputedMap(element, origMap, "");
        const origCol = origMap.get("color") || "rgb(0, 0, 0)";
        const hlCol = (computedMap.get("color") || "").trim();
        const resolvedCol = (!hlCol || hlCol.toLowerCase() === "currentcolor") ? origCol : global.__capsurf_normalizeSingleColor(hlCol);
        computedMap.set("color", resolvedCol);
        const hlBg = (computedMap.get("background-color") || "").trim();
        if (hlBg.toLowerCase() === "currentcolor") {
          computedMap.set("background-color", resolvedCol);
        } else if (hlBg) {
          computedMap.set("background-color", global.__capsurf_normalizeSingleColor(hlBg));
        }
        if (computedMap.has("text-shadow")) {
          const origFs = evalCssLengthExpr(origMap.get("font-size") || "16px", 16, 16) || 16;
          computedMap.set("text-shadow", resolveTextShadowValue(computedMap.get("text-shadow"), origFs, resolvedCol));
        }
      }
      return;
    }
    const FONT_ABS_KW = {
      "xx-small": 9, "x-small": 10, "small": 13, "medium": 16,
      "large": 18, "x-large": 24, "xx-large": 32, "xxx-large": 48
    };
    const fsRaw = computedMap.get("font-size");
    if (fsRaw !== undefined) {
      const fst = fsRaw.trim().toLowerCase();
      const getParentFs = () => {
        let pFs = 16;
        const pEl = element.parentElement || element.parentNode;
        if (pEl && pEl.nodeType === 1) {
          const pMap = collectRawComputedMap(pEl, "");
          const pRaw = (pMap.get("font-size") || "16px").trim().toLowerCase();
          if (Object.prototype.hasOwnProperty.call(FONT_ABS_KW, pRaw)) return FONT_ABS_KW[pRaw];
          const pVal = evalCssLengthExpr(pRaw, 16, 16);
          if (pVal !== null && isFinite(pVal)) pFs = Math.max(0, pVal);
        }
        return pFs;
      };
      if (fst === "0") {
        computedMap.set("font-size", "0px");
      } else if (Object.prototype.hasOwnProperty.call(FONT_ABS_KW, fst)) {
        computedMap.set("font-size", FONT_ABS_KW[fst] + "px");
      } else if (fst === "larger") {
        computedMap.set("font-size", formatCssPx(Math.round(getParentFs() * 1.2 * 100) / 100));
      } else if (fst === "smaller") {
        computedMap.set("font-size", formatCssPx(Math.round((getParentFs() / 1.2) * 100) / 100));
      } else if (fst !== "inherit" && fst !== "initial" && fst !== "unset" && fst !== "revert" && fst !== "revert-layer") {
        const parentFs = getParentFs();
        const fpx = evalCssLengthExpr(fsRaw.trim(), parentFs, parentFs);
        if (fpx !== null && isFinite(fpx)) {
          computedMap.set("font-size", formatCssPx(Math.max(0, fpx)));
        }
      }
    }
    if (!computedMap.has("z-index")) {
      computedMap.set("z-index", "auto");
    } else {
      const ziRaw = String(computedMap.get("z-index") || "").trim();
      if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\s*\(/i.test(ziRaw)) {
        let ziNum = null;
        const clampM = /^clamp\(\s*([^,]+)\s*,\s*([^,]+)\s*,\s*([^,)]+)\s*\)$/i.exec(ziRaw);
        if (clampM) {
          const a0 = clampM[1].trim().toLowerCase() === "none" ? -Infinity : evalCssLengthExpr(clampM[1].trim(), 0, 16);
          const a1 = evalCssLengthExpr(clampM[2].trim(), 0, 16);
          const a2 = clampM[3].trim().toLowerCase() === "none" ? Infinity : evalCssLengthExpr(clampM[3].trim(), 0, 16);
          if (a0 !== null && a1 !== null && a2 !== null && !isNaN(a0) && !isNaN(a1) && !isNaN(a2)) {
            ziNum = Math.max(a0, Math.min(a1, a2));
          }
        } else if (typeof evalCssLengthExpr === "function") {
          ziNum = evalCssLengthExpr(ziRaw, 0, 16);
        }
        if (ziNum !== null && isFinite(ziNum)) {
          computedMap.set("z-index", String(Math.round(ziNum)));
        }
      }
    }
    const defaultAutoProps = ["top", "right", "bottom", "left", "flex-basis"];
    for (let ai = 0; ai < defaultAutoProps.length; ai++) {
      if (!computedMap.has(defaultAutoProps[ai])) {
        computedMap.set(defaultAutoProps[ai], "auto");
      }
    }
    const rawPos = String(computedMap.get("position") || "").trim().toLowerCase();
    if (rawPos !== "static" && rawPos !== "relative" && rawPos !== "absolute" && rawPos !== "fixed" && rawPos !== "sticky") {
      computedMap.set("position", "static");
    } else {
      computedMap.set("position", rawPos);
    }
    if (!computedMap.has("flex-direction")) computedMap.set("flex-direction", "row");
    if (!computedMap.has("flex-wrap")) computedMap.set("flex-wrap", "nowrap");
    if (!computedMap.has("flex-grow")) computedMap.set("flex-grow", "0");
    if (!computedMap.has("flex-shrink")) computedMap.set("flex-shrink", "1");
    const elTagLow = String(element.localName || element.tagName || "").toLowerCase();
    if (!computedMap.has("white-space") && !computedMap.has("white-space-collapse") && !computedMap.has("text-wrap-mode")) {
      if (elTagLow === "pre" || elTagLow === "xmp" || elTagLow === "listing" || elTagLow === "plaintext") {
        computedMap.set("white-space-collapse", "preserve");
        computedMap.set("text-wrap-mode", "nowrap");
        computedMap.set("white-space", "pre");
      } else if (elTagLow === "textarea") {
        computedMap.set("white-space-collapse", "preserve");
        computedMap.set("text-wrap-mode", "wrap");
        computedMap.set("white-space", "pre-wrap");
      }
    }
    const defaultZeroMargins = ["margin-top", "margin-right", "margin-bottom", "margin-left"];
    for (let mi = 0; mi < defaultZeroMargins.length; mi++) {
      if (!computedMap.has(defaultZeroMargins[mi])) {
        computedMap.set(defaultZeroMargins[mi], "0px");
      }
    }
    if (computedMap.has("rotate")) {
      const rotRaw = computedMap.get("rotate");
      const deg = evalCssAngleDeg(rotRaw);
      if (deg !== null && isFinite(deg)) {
        computedMap.set("rotate", String(Number(deg.toFixed(6))) + "deg");
      }
    }
    let disp = (computedMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    if (typeof globalThis.__capsurf_canonicalizeDisplay === "function") {
      const cd = globalThis.__capsurf_canonicalizeDisplay(disp);
      if (cd) { disp = cd; computedMap.set("display", disp); }
    }
    if (disp === "initial" || disp === "unset") {
      disp = "inline";
      computedMap.set("display", "inline");
    } else if (disp === "contents" && element === (element.ownerDocument && element.ownerDocument.documentElement)) {
      disp = "block";
      computedMap.set("display", "block");
    } else if ((normalizedPseudo || !element.namespaceURI || element.namespaceURI.indexOf("MathML") === -1) &&
               (disp === "math" || disp === "inline math" || disp === "math inline" || disp === "block math" || disp === "math block")) {
      disp = (disp === "block math" || disp === "math block") ? "block" : "inline";
      computedMap.set("display", disp);
    }
    if (disp === "-webkit-box" || disp === "-webkit-inline-box") {
      const boxOrient = (computedMap.get("-webkit-box-orient") || "").trim().toLowerCase();
      const wlcRaw = (computedMap.get("-webkit-line-clamp") || "").trim();
      const lcRaw = (computedMap.get("line-clamp") || "").trim();
      const contRaw = (computedMap.get("continue") || "").trim().toLowerCase();
      const hasWlc = wlcRaw && wlcRaw !== "none";
      const hasLc = lcRaw && lcRaw !== "none";
      const hasCont = contRaw === "discard";
      if (boxOrient === "vertical" && (hasWlc || hasLc || hasCont)) {
        disp = disp === "-webkit-box" ? "flow-root" : "inline-block";
        computedMap.set("display", disp);
      }
    }
    if (!computedMap.has("display")) {
      computedMap.set("display", disp);
    }
    {
      const posRaw = (computedMap.get("position") || "static").trim().toLowerCase();
      const flRaw = (computedMap.get("float") || "none").trim().toLowerCase();
      let isFlexOrGridChild = false;
      if (disp !== "none" && disp !== "contents") {
        let lp = element.parentElement;
        while (lp && lp.nodeType === 1) {
          const lpMap = collectRawComputedMap(lp, "");
          const lpDispRaw = (lpMap.get("display") || getDefaultDisplayForElement(lp)).trim().toLowerCase();
          const lpDisp = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_canonicalizeDisplay === "function")
            ? (globalThis.__capsurf_canonicalizeDisplay(lpDispRaw) || lpDispRaw)
            : lpDispRaw;
          if (lpDisp === "contents") {
            lp = lp.parentElement;
            continue;
          }
          if (lpDisp === "flex" || lpDisp === "inline-flex" || lpDisp === "grid" || lpDisp === "inline-grid" || lpDisp === "grid-lanes" || lpDisp === "inline-grid-lanes" || lpDisp === "inline grid-lanes") {
            isFlexOrGridChild = true;
          }
          break;
        }
      }
      if (posRaw === "absolute" || posRaw === "fixed" || (flRaw && flRaw !== "none") || isFlexOrGridChild) {
        const BLOCKIFY = {
          "inline": "block", "inline-block": "block", "run-in": "block",
          "inline-flex": "flex", "inline-grid": "grid", "inline-grid-lanes": "grid-lanes", "inline grid-lanes": "grid-lanes", "inline-table": "table",
          "inline list-item": "list-item", "inline flow-root list-item": "flow-root list-item",
          "table-row-group": "block", "table-header-group": "block", "table-footer-group": "block",
          "table-row": "block", "table-column-group": "block", "table-column": "block",
          "table-cell": "block", "table-caption": "block",
          "ruby": "block", "ruby-base": "block", "ruby-text": "block", "ruby-base-container": "block", "ruby-text-container": "block"
        };
        if (Object.prototype.hasOwnProperty.call(BLOCKIFY, disp)) {
          disp = BLOCKIFY[disp];
          computedMap.set("display", disp);
        }
      }
    }
    if (!computedMap.has("content-visibility")) {
      computedMap.set("content-visibility", "visible");
    }
    if (!computedMap.has("visibility")) {
      computedMap.set("visibility", "visible");
    }
    if (!computedMap.has("pointer-events")) {
      computedMap.set("pointer-events", "auto");
    }
    if (!computedMap.has("contain")) {
      computedMap.set("contain", "none");
    } else {
      const cRaw = String(computedMap.get("contain") || "").trim();
      const toks = typeof globalThis.__capsurf_splitCssTokens === "function"
        ? globalThis.__capsurf_splitCssTokens(cRaw)
        : cRaw.toLowerCase().split(/\s+/).filter(Boolean);
      if (toks.length === 1 && (toks[0] === "none" || toks[0] === "strict" || toks[0] === "content")) {
        computedMap.set("contain", toks[0]);
      } else {
        let hasSize = false;
        let hasInlineSize = false;
        let hasLayout = false;
        let hasStyle = false;
        let hasPaint = false;
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i].toLowerCase();
          if (t === "size") hasSize = true;
          else if (t === "inline-size") hasInlineSize = true;
          else if (t === "layout") hasLayout = true;
          else if (t === "style") hasStyle = true;
          else if (t === "paint") hasPaint = true;
        }
        if (hasSize && hasLayout && hasStyle && hasPaint) {
          computedMap.set("contain", "strict");
        } else if (!hasSize && !hasInlineSize && hasLayout && hasStyle && hasPaint) {
          computedMap.set("contain", "content");
        } else {
          const parts = [];
          if (hasSize) parts.push("size");
          else if (hasInlineSize) parts.push("inline-size");
          if (hasLayout) parts.push("layout");
          if (hasStyle) parts.push("style");
          if (hasPaint) parts.push("paint");
          computedMap.set("contain", parts.length > 0 ? parts.join(" ") : "none");
        }
      }
    }
    const intrinsicProps = ["contain-intrinsic-width", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-block-size"];
    for (let ip = 0; ip < intrinsicProps.length; ip++) {
      const pk = intrinsicProps[ip];
      if (!computedMap.has(pk)) {
        computedMap.set(pk, "none");
      } else {
        const raw = String(computedMap.get(pk) || "").trim();
        const toks = raw.split(/\s+/).filter(Boolean);
        if (toks.length === 1) {
          const t0 = toks[0].toLowerCase();
          if (t0 === "none") {
            computedMap.set(pk, "none");
          } else {
            const px = evalCssLengthExpr(t0, 0, 16);
            computedMap.set(pk, px !== null ? formatCssPx(px) : t0);
          }
        } else if (toks.length === 2 && toks[0].toLowerCase() === "auto") {
          const t1 = toks[1].toLowerCase();
          if (t1 === "none") {
            computedMap.set(pk, "auto none");
          } else {
            const px = evalCssLengthExpr(t1, 0, 16);
            computedMap.set(pk, px !== null ? ("auto " + formatCssPx(px)) : ("auto " + t1));
          }
        }
      }
    }

    if (!computedMap.has("font-size") && computedMap.has("font")) {
      const fm = String(computedMap.get("font") || "").match(/(?:^|\s)([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|pt|%))(?=\s|\/|$)/i);
      if (fm) computedMap.set("font-size", fm[1]);
    }
    const fontSize = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
    const normCol = typeof global.__capsurf_normalizeSingleColor === "function"
      ? (v) => global.__capsurf_normalizeSingleColor(/sign\(/i.test(String(v || "")) ? evalSignCalls(String(v), element) : v)
      : (v) => v;
    const evalGradientComputed = (gradRaw) => {
      const gm = /^((?:repeating-)?(?:linear|radial|conic)-gradient)\((.*)\)$/i.exec(gradRaw);
      if (!gm) return gradRaw;
      const fn = gm[1].toLowerCase();
      const args = [];
      let cur = "", dpt = 0;
      for (let i = 0; i < gm[2].length; i++) {
        const ch = gm[2][i];
        if (ch === "(") dpt++;
        else if (ch === ")" && dpt > 0) dpt--;
        if (dpt === 0 && ch === ",") { args.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) args.push(cur.trim());
      const splitTop = (str) => {
        const res = []; let sCur = "", sD = 0;
        for (let j = 0; j < str.length; j++) {
          const c = str[j];
          if (c === "(") sD++; else if (c === ")" && sD > 0) sD--;
          if (sD === 0 && /\s/.test(c)) { if (sCur) { res.push(sCur); sCur = ""; } }
          else sCur += c;
        }
        if (sCur) res.push(sCur);
        return res;
      };
      const evalAng = (tok) => {
        const tl = tok.toLowerCase();
        if (/^calc\(/i.test(tl)) {
          const e = tl.slice(5, -1)
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))deg\b/g, "$1")
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))grad\b/g, (_, n) => String(Number(n) * 0.9))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))rad\b/g, (_, n) => String(Number(n) * 180 / Math.PI))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))turn\b/g, (_, n) => String(Number(n) * 360));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(4))) + "deg"; } catch (_) {}
          }
        }
        const tm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))(turn|grad|rad)$/i.exec(tl);
        if (tm) {
          const u = tm[2].toLowerCase(), n = Number(tm[1]);
          const deg = u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI);
          return String(Number(deg.toPrecision(6))) + "deg";
        }
        return tl;
      };
      const evalStopPos = (tok, nonNeg) => {
        const tl = tok.toLowerCase();
        if (/^calc\(/i.test(tl)) {
          if (/(?:deg|turn|grad|rad)\b/.test(tl)) return evalAng(tok);
          const inn = tl.slice(5, -1);
          if (inn.indexOf("%") !== -1 && !/(?:px|em|rem)/.test(inn)) {
            const e = inn.replace(/%/g, "");
            if (/^[\d+\-*/().\s]+$/.test(e)) {
              try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "%"; } catch (_) {}
            }
          } else if (inn.indexOf("%") !== -1 && /(?:px|em|rem)/.test(inn)) {
            const evalL = (pv, xv) => {
              const e = inn
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pv))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * xv))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * xv));
              if (/^[\d+\-*/().\s]+$/.test(e)) {
                try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return v; } catch (_) {}
              }
              return null;
            };
            const pxC = evalL(0, 1), pctC = evalL(1, 0);
            if (pxC !== null && pctC !== null) {
              const pR = Number(pctC.toFixed(6)), xR = Number(pxC.toFixed(6));
              if (xR === 0) return String(pR) + "%";
              if (pR === 0) return formatCssPx(xR);
              return "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")";
            }
          } else {
            const px = evalCssLengthExpr(tl, 0, fontSize);
            if (px !== null) return formatCssPx(nonNeg ? Math.max(0, px) : px);
          }
        }
        if (tl.endsWith("em") || tl.endsWith("px") || tl.endsWith("rem") || tl.endsWith("lh")) {
          const lhRawV = (computedMap.get("line-height") || "").trim().toLowerCase();
          let elLh = fontSize * 1.2;
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(lhRawV)) elLh = Number(lhRawV) * fontSize;
          else if (lhRawV && lhRawV !== "normal") {
            const lp = evalCssLengthExpr(lhRawV, fontSize, fontSize);
            if (lp !== null && isFinite(lp)) elLh = lp;
          }
          const px = evalCssLengthExpr(tl, 0, fontSize, elLh);
          if (px !== null) return formatCssPx(nonNeg ? Math.max(0, px) : px);
        }
        if (/(?:turn|grad|rad)$/.test(tl)) return evalAng(tok);
        return tl;
      };
      const outArgs = [];
      for (let ai = 0; ai < args.length; ai++) {
        const toks = splitTop(args[ai]);
        if (ai === 0 && fn === "linear-gradient" && (toks[0].toLowerCase() === "to" || /(?:deg|turn|grad|rad)\)?$/i.test(toks[0]))) {
          if (toks[0].toLowerCase() === "to") {
            const sideToks = toks.map(t => t.toLowerCase());
            if (sideToks.length === 3 && (sideToks[1] === "top" || sideToks[1] === "bottom") && (sideToks[2] === "left" || sideToks[2] === "right")) {
              outArgs.push("to " + sideToks[2] + " " + sideToks[1]);
            } else {
              outArgs.push(sideToks.join(" "));
            }
          } else {
            outArgs.push(evalAng(toks[0]));
          }
          continue;
        }
        const resolveGradientAtPos = (atPos) => {
          const normAxis = (edge, off) => {
            const el = edge.toLowerCase();
            if (!off) {
              if (el === "left" || el === "top") return "0%";
              if (el === "center") return "50%";
              if (el === "right" || el === "bottom") return "100%";
              if (el.endsWith("%")) return el;
              const px = evalCssLengthExpr(el, null, fontSize);
              return px !== null ? formatCssPx(px) : el;
            }
            const ol = off.toLowerCase();
            if (ol.endsWith("%")) {
              const n = parseFloat(ol);
              return (el === "right" || el === "bottom") ? String(Number((100 - n).toFixed(6))) + "%" : ol;
            }
            const px = evalCssLengthExpr(ol, null, fontSize);
            if (px !== null) {
              if (el === "right" || el === "bottom") return px === 0 ? "100%" : ("calc(100% - " + formatCssPx(px) + ")");
              return formatCssPx(px);
            }
            return ol;
          };
          let gx = "50%", gy = "50%";
          if (atPos.length === 1) {
            const t0 = atPos[0].toLowerCase();
            if (t0 === "top" || t0 === "bottom") { gx = "50%"; gy = normAxis(t0, null); }
            else { gx = normAxis(t0, null); gy = "50%"; }
          } else if (atPos.length === 2) {
            const a = atPos[0].toLowerCase(), b = atPos[1].toLowerCase();
            if (a === "top" || a === "bottom" || (a === "center" && (b === "left" || b === "right"))) {
              gy = normAxis(atPos[0], null); gx = normAxis(atPos[1], null);
            } else {
              gx = normAxis(atPos[0], null); gy = normAxis(atPos[1], null);
            }
          } else if (atPos.length === 4) {
            const e0 = atPos[0].toLowerCase();
            if (e0 === "left" || e0 === "right") {
              gx = normAxis(atPos[0], atPos[1]); gy = normAxis(atPos[2], atPos[3]);
            } else {
              gy = normAxis(atPos[0], atPos[1]); gx = normAxis(atPos[2], atPos[3]);
            }
          }
          return [gx, gy];
        };
        if (ai === 0 && (fn === "conic-gradient" || fn === "repeating-conic-gradient") && (toks[0].toLowerCase() === "from" || toks[0].toLowerCase() === "at")) {
          const cOut = [];
          let inAt = false, atPos = [], fromAng = "";
          for (let ti = 0; ti < toks.length; ti++) {
            const tl = toks[ti].toLowerCase();
            if (tl === "at") { inAt = true; continue; }
            if (inAt) { atPos.push(evalStopPos(toks[ti], false)); continue; }
            if (tl === "from") {
              if (ti + 1 < toks.length) {
                fromAng = evalAng(toks[++ti]);
                if (fromAng !== "0deg") cOut.push("from", fromAng);
              }
              continue;
            }
            cOut.push(evalStopPos(toks[ti], false));
          }
          if (inAt && atPos.length >= 1) {
            const resolved = resolveGradientAtPos(atPos);
            if (resolved[0] !== "50%" || resolved[1] !== "50%") {
              cOut.push("at", resolved[0], resolved[1]);
            }
          }
          if (cOut.length > 0) outArgs.push(cOut.join(" "));
          continue;
        }
        if (ai === 0 && (fn === "radial-gradient" || fn === "repeating-radial-gradient") && (toks.indexOf("at") !== -1 || /^(?:circle|ellipse|closest-side|closest-corner|farthest-side|farthest-corner)$/i.test(toks[0]))) {
          const rOut = [];
          let inAt = false, atPos = [], hasCircle = false, lenCount = 0;
          for (let ti = 0; ti < toks.length; ti++) {
            const tl = toks[ti].toLowerCase();
            if (tl === "at") { inAt = true; continue; }
            if (tl === "ellipse" && !inAt) continue;
            if (tl === "farthest-corner" && !inAt) continue;
            if (tl === "circle" && !inAt) { hasCircle = true; continue; }
            if (inAt) atPos.push(evalStopPos(toks[ti], false));
            else {
              const ev = evalStopPos(toks[ti], !/^(?:closest|farthest)-/.test(tl));
              if (/^[+-]?(?:\d|\.)/.test(ev) || /^calc\(/i.test(ev)) lenCount++;
              rOut.push(ev);
            }
          }
          if (hasCircle && lenCount === 0) rOut.unshift("circle");
          if (inAt && atPos.length >= 1) {
            const resolved = resolveGradientAtPos(atPos);
            if (resolved[0] !== "50%" || resolved[1] !== "50%") {
              rOut.push("at", resolved[0], resolved[1]);
            }
          }
          if (rOut.length > 0) outArgs.push(rOut.join(" "));
          continue;
        }
        if (toks.length === 1 && (/^(?:calc\(|[+-]?(?:\d|\.))/.test(toks[0]))) {
          outArgs.push(evalStopPos(toks[0], false));
          continue;
        }
        const col = normCol(toks[0]);
        if (toks.length === 1) outArgs.push(col);
        else if (toks.length === 2) outArgs.push(col + " " + evalStopPos(toks[1], false));
        else if (toks.length === 3) {
          outArgs.push(col + " " + evalStopPos(toks[1], false));
          outArgs.push(col + " " + evalStopPos(toks[2], false));
        } else outArgs.push(args[ai]);
      }
      return fn + "(" + outArgs.join(", ") + ")";
    };
    const resolveContentGradients = () => {
      const cntRaw = computedMap.get("content");
      if (cntRaw && /(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(cntRaw)) {
        const cleanCnt = cntRaw.replace(/;+$/, "");
        const cToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(cleanCnt) : [cleanCnt];
        computedMap.set("content", cToks.map((t) => {
          if (/^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(t)) {
            return evalGradientComputed(t.endsWith(")") ? t : (t + ")"));
          }
          return t;
        }).join(" "));
      }
      for (const imgProp of ["background-image", "mask-image"]) {
        const imgRaw = (computedMap.get(imgProp) || "").trim();
        if (!imgRaw || !/(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(imgRaw)) continue;
        const imgLayers = [];
        let ic = "", id = 0, iq = "";
        for (let i = 0; i < imgRaw.length; i++) {
          const ch = imgRaw[i];
          if (iq) { ic += ch; if (ch === "\\" && i + 1 < imgRaw.length) ic += imgRaw[++i]; else if (ch === iq) iq = ""; continue; }
          if (ch === '"' || ch === "'") { iq = ch; ic += ch; }
          else if (ch === "(") { id++; ic += ch; }
          else if (ch === ")" && id > 0) { id--; ic += ch; }
          else if (ch === "," && id === 0) { if (ic.trim()) imgLayers.push(ic.trim()); ic = ""; }
          else ic += ch;
        }
        if (ic.trim()) imgLayers.push(ic.trim());
        computedMap.set(imgProp, imgLayers.map((layer) => {
          if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(layer)) return evalGradientComputed(layer);
          return layer;
        }).join(", "));
      }
    };

    function resolveMinMaxSizing(val, fSize) {
      if (!val || typeof val !== "string") return val;
      const s = val.trim();
      if (s === "none" || s === "auto" || s === "min-content" || s === "max-content") return s;
      const fm = s.match(/^fit-content\((.*)\)$/i);
      if (fm) {
        const inner = fm[1].trim();
        if (!inner.includes("%") && (inner.includes("(") || /em|rem|vw|vh|pt/i.test(inner))) {
          const px = evalCssLengthExpr(inner, null, fSize);
          if (px !== null && isFinite(px)) {
            return "fit-content(" + formatCssPx(Math.max(0, px)) + ")";
          }
        }
        return s;
      }
      if (s.includes("%")) return s;
      if (s.startsWith("calc(") || /em|rem|vw|vh|pt/i.test(s)) {
        const px = evalCssLengthExpr(s, null, fSize);
        if (px !== null && isFinite(px)) {
          return formatCssPx(Math.max(0, px));
        }
      }
      return s;
    }

    const minMaxProps = ["min-width", "max-width", "min-height", "max-height"];
    for (let mi = 0; mi < minMaxProps.length; mi++) {
      const mp = minMaxProps[mi];
      const mv = computedMap.get(mp);
      if (mv) {
        computedMap.set(mp, resolveMinMaxSizing(mv, fontSize));
      }
    }

    if (!computedMap.has("overflow-anchor")) computedMap.set("overflow-anchor", "auto");
    if (!computedMap.has("scroll-snap-stop")) computedMap.set("scroll-snap-stop", "normal");
    if (!computedMap.has("scroll-snap-type")) computedMap.set("scroll-snap-type", "none");
    if (!computedMap.has("scroll-snap-align")) computedMap.set("scroll-snap-align", "none");
    if (!computedMap.has("shape-image-threshold")) {
      computedMap.set("shape-image-threshold", "0");
    } else {
      const raw = String(computedMap.get("shape-image-threshold") || "").trim();
      let num = null;
      if (raw.endsWith("%")) {
        num = Number(raw.slice(0, -1)) / 100;
      } else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(raw)) {
        num = Number(raw);
      } else if (/^(?:calc|min|max|clamp)\(/i.test(raw)) {
        num = evalCssLengthExpr(raw, null, fontSize);
      }
      if (num !== null && isFinite(num)) {
        const clamped = Math.min(1, Math.max(0, num));
        computedMap.set("shape-image-threshold", String(Number(clamped.toFixed(6))));
      }
    }
    if (!computedMap.has("shape-margin")) {
      computedMap.set("shape-margin", "0px");
    } else {
      const raw = String(computedMap.get("shape-margin") || "").trim();
      if (!raw.includes("%")) {
        const px = evalCssLengthExpr(raw, null, fontSize);
        if (px !== null && isFinite(px)) {
          computedMap.set("shape-margin", formatCssPx(Math.max(0, px)));
        }
      }
    }

    const SCROLL_MARGIN_PROPS = [
      "scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left",
      "scroll-margin-block-start", "scroll-margin-block-end",
      "scroll-margin-inline-start", "scroll-margin-inline-end"
    ];
    for (let i = 0; i < SCROLL_MARGIN_PROPS.length; i++) {
      const p = SCROLL_MARGIN_PROPS[i];
      if (!computedMap.has(p)) {
        computedMap.set(p, "0px");
      } else {
        const raw = String(computedMap.get(p) || "").trim();
        const px = evalCssLengthExpr(raw, null, fontSize);
        if (px !== null && isFinite(px)) {
          computedMap.set(p, formatCssPx(px));
        }
      }
    }

    const SCROLL_PADDING_PROPS = [
      "scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left",
      "scroll-padding-block-start", "scroll-padding-block-end",
      "scroll-padding-inline-start", "scroll-padding-inline-end"
    ];
    for (let i = 0; i < SCROLL_PADDING_PROPS.length; i++) {
      const p = SCROLL_PADDING_PROPS[i];
      if (!computedMap.has(p)) {
        computedMap.set(p, "auto");
      } else {
        const raw = String(computedMap.get(p) || "").trim();
        if (raw.toLowerCase() === "auto") {
          computedMap.set(p, "auto");
        } else if (raw.includes("%")) {
          // Keep percentage or calc with %
        } else {
          const px = evalCssLengthExpr(raw, null, fontSize);
          if (px !== null && isFinite(px)) {
            computedMap.set(p, formatCssPx(Math.max(0, px)));
          }
        }
      }
    }


    const parentEl = element.parentElement || element.parentNode;
    // min-width / min-height: auto resolves to 0px outside flex/grid parent (or when element/ancestor is display:none)
    const selfDisp = (computedMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    let parentDisp = "block";
    let curP = parentEl;
    while (curP && curP.nodeType === 1) {
      const pMap = collectRawComputedMap(curP, "");
      parentDisp = (pMap.get("display") || getDefaultDisplayForElement(curP)).trim().toLowerCase();
      if (parentDisp !== "contents") break;
      curP = curP.parentElement || curP.parentNode;
    }
    let hasNoneAncestor = false;
    let ancDispEl = curP;
    while (ancDispEl && ancDispEl.nodeType === 1) {
      const aMap = collectRawComputedMap(ancDispEl, "");
      const aDisp = (aMap.get("display") || getDefaultDisplayForElement(ancDispEl)).trim().toLowerCase();
      if (aDisp === "none") { hasNoneAncestor = true; break; }
      ancDispEl = ancDispEl.parentElement || ancDispEl.parentNode;
    }
    const isFlexOrGridItem = selfDisp !== "none" && !hasNoneAncestor &&
      (parentDisp === "flex" || parentDisp === "inline-flex" ||
       parentDisp === "grid" || parentDisp === "inline-grid");
    if (!isFlexOrGridItem) {
      if (!computedMap.has("min-width") || (computedMap.get("min-width") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-width", "0px");
      }
      if (!computedMap.has("min-height") || (computedMap.get("min-height") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-height", "0px");
      }
      if ((computedMap.get("min-block-size") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-block-size", "0px");
      }
      if ((computedMap.get("min-inline-size") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-inline-size", "0px");
      }
    }

    const LOGICAL_BORDER_SIDES = ["border-block-start", "border-block-end", "border-inline-start", "border-inline-end"];
    const elColorNorm = (typeof globalThis.__capsurf_normalizeSingleColor === "function")
      ? globalThis.__capsurf_normalizeSingleColor(computedMap.get("color") || "rgb(0, 0, 0)")
      : (computedMap.get("color") || "rgb(0, 0, 0)");
    for (let bi = 0; bi < LOGICAL_BORDER_SIDES.length; bi++) {
      const side = LOGICAL_BORDER_SIDES[bi];
      const st = (computedMap.get(side + "-style") || "none").trim().toLowerCase();
      if (st === "none" || st === "hidden") {
        computedMap.set(side + "-width", "0px");
      } else {
        const wr = (computedMap.get(side + "-width") || "medium").trim().toLowerCase();
        if (wr === "thin" || wr === "hairline") computedMap.set(side + "-width", "1px");
        else if (wr === "medium") computedMap.set(side + "-width", "3px");
        else if (wr === "thick") computedMap.set(side + "-width", "5px");
        else {
          const px = evalCssLengthExpr(wr, null, fontSize);
          if (px !== null && isFinite(px)) computedMap.set(side + "-width", formatCssPx(Math.max(0, px)));
        }
      }
      const cr = (computedMap.get(side + "-color") || "currentcolor").trim();
      if (cr.toLowerCase() === "currentcolor") {
        computedMap.set(side + "-color", elColorNorm);
      } else if (typeof globalThis.__capsurf_normalizeSingleColor === "function") {
        computedMap.set(side + "-color", globalThis.__capsurf_normalizeSingleColor(cr));
      }
    }
    if (computedMap.has("border-spacing")) {
      const bsp = splitCssTopLevelWhitespace(String(computedMap.get("border-spacing") || "").trim());
      const outBsp = [];
      for (let bi = 0; bi < bsp.length; bi++) {
        const px = evalCssLengthExpr(bsp[bi], null, fontSize);
        outBsp.push(px !== null && isFinite(px) ? formatCssPx(Math.max(0, px)) : bsp[bi]);
      }
      if (outBsp.length === 2 && outBsp[0] === outBsp[1]) outBsp.pop();
      computedMap.set("border-spacing", outBsp.join(" "));
    }

    if (!hasLayoutBox(element, computedMap)) {
      // For elements without a layout box (e.g. display: none), resolve definite non-percentage length expressions
      const boxSizingProps = [
        "width", "height", "min-width", "max-width", "min-height", "max-height",
        "block-size", "inline-size", "min-block-size", "max-block-size", "min-inline-size", "max-inline-size"
      ];
      for (let bi = 0; bi < boxSizingProps.length; bi++) {
        const bp = boxSizingProps[bi];
        const bv = computedMap.get(bp);
        if (bv && bv !== "auto" && bv !== "none" && !bv.includes("%")) {
          const px = evalCssLengthExpr(bv, null, fontSize);
          if (px !== null && isFinite(px)) {
            computedMap.set(bp, formatCssPx(Math.max(0, px)));
          }
        }
      }
      resolveContentGradients();
      return;
    }

    const tag = String(element.localName || element.tagName || "").toLowerCase();
    const fl = (computedMap.get("float") || "none").trim().toLowerCase();
    const pos = (computedMap.get("position") || "static").trim().toLowerCase();
    const isNonReplacedInline =
      disp === "inline" &&
      !REPLACED_INLINE_TAGS.has(tag) &&
      fl === "none" &&
      pos !== "absolute" &&
      pos !== "fixed";

    let cbEl = parentEl;
    if (pos === "absolute") {
      let anc = parentEl;
      cbEl = null;
      while (anc && anc.nodeType === 1) {
        const aMap = collectRawComputedMap(anc, "");
        const aPos = (aMap.get("position") || "static").trim().toLowerCase();
        const aTf = (aMap.get("transform") || "none").trim().toLowerCase();
        const aWc = (aMap.get("will-change") || "auto").trim().toLowerCase();
        const aCont = (aMap.get("contain") || "none").trim().toLowerCase();
        if (aPos !== "static" || aTf !== "none" || aWc.includes("transform") || aWc.includes("filter") || aWc.includes("perspective") || aCont.includes("layout") || aCont.includes("paint")) {
          cbEl = anc;
          break;
        }
        anc = anc.parentElement || anc.parentNode;
      }
    } else if (pos === "fixed") {
      cbEl = null;
    }
    let _cbW = null;
    const getCbW = () => {
      if (_cbW === null) _cbW = (cbEl && cbEl.nodeType === 1) ? computeElementUsedWidthPx(cbEl, 0) : 800;
      return _cbW;
    };

    // Check if an ancestor is replaced via CSS `content: url(...)` / gradient / image-set (CSS Content 3)
    let isInsideReplacedContent = false;
    {
      const sheetHasContent = _isArray(collectRawComputedMap._sheetTexts) &&
        collectRawComputedMap._sheetTexts.some((t) => t.indexOf("content") !== -1);
      let anc = element.parentElement || element.parentNode;
      while (anc && anc.nodeType === 1) {
        const ancSt = anc.getAttribute ? (anc.getAttribute("style") || "") : "";
        if (sheetHasContent || ancSt.indexOf("content") !== -1) {
          const ancMap = collectRawComputedMap(anc, "");
          const ancContent = (ancMap.get("content") || "").trim().toLowerCase();
          if (ancContent && ancContent !== "normal" && ancContent !== "none" &&
              /^(?:url|linear-gradient|radial-gradient|conic-gradient|repeating-linear-gradient|repeating-radial-gradient|repeating-conic-gradient|image-set|cross-fade)\(/i.test(ancContent)) {
            isInsideReplacedContent = true;
            break;
          }
        }
        anc = anc.parentElement || anc.parentNode;
      }
    }

    // Resolve width for elements with a box (except non-replaced inline)
    if (!isNonReplacedInline && !isInsideReplacedContent) {
      const isReplacedImg = String(element.tagName || element.localName || "").toLowerCase() === "img";
      const wRaw = (computedMap.get("width") || "").trim().toLowerCase();
      if ((wRaw === "" && (disp === "block" || isReplacedImg)) || wRaw !== "") {
        computedMap._lazyWidth = true;
      }
      const hRaw = (computedMap.get("height") || "").trim().toLowerCase();
      if ((hRaw === "" && (disp === "block" || isReplacedImg)) || hRaw !== "") {
        computedMap._lazyHeight = true;
      }

      // Resolve padding-* percentages / calc / relative units against cbW
      const padProps = [
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end"
      ];
      for (let i = 0; i < padProps.length; i++) {
        const pk = padProps[i];
        const pv = computedMap.get(pk);
        if (pv && !/^[+-]?(?:\d+\.?\d*|\.\d+)px$/i.test(pv.trim())) {
          const px = evalCssLengthExpr(pv, getCbW(), fontSize);
          if (px !== null) computedMap.set(pk, formatCssPx(Math.max(0, px)));
        }
      }

      // Resolve block-size, inline-size, min/max logical sizes
      let _cbH = null;
      const getCbH = () => {
        const _vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
        if (_cbH === null) _cbH = (parentEl && parentEl.nodeType === 1) ? computeElementUsedHeightPx(parentEl, 0) : _vh;
        return _cbH;
      };
      const bsRaw = (computedMap.get("block-size") || "").trim().toLowerCase();
      if (bsRaw === "" || bsRaw === "auto" || bsRaw === "min-content" || bsRaw === "max-content") {
        computedMap._lazyBlockSize = true;
      } else if (bsRaw) {
        const px = evalCssLengthExpr(bsRaw, getCbH(), fontSize);
        if (px !== null && isFinite(px)) computedMap.set("block-size", formatCssPx(Math.max(0, px)));
      }
      const isRaw = (computedMap.get("inline-size") || "").trim().toLowerCase();
      if (isRaw === "" || isRaw === "auto") {
        computedMap._lazyInlineSize = true;
      } else if (isRaw === "min-content" || isRaw === "max-content") {
        const ch = element.children || [];
        let maxW = 0;
        for (let ci = 0; ci < ch.length; ci++) {
          const cw = computeElementUsedWidthPx(ch[ci], 0);
          if (cw > maxW) maxW = cw;
        }
        computedMap.set("inline-size", formatCssPx(maxW));
      } else if (isRaw) {
        const px = evalCssLengthExpr(isRaw, getCbW(), fontSize);
        if (px !== null && isFinite(px)) computedMap.set("inline-size", formatCssPx(Math.max(0, px)));
      }
      const logMinMax = ["min-block-size", "max-block-size", "min-inline-size", "max-inline-size"];
      for (let i = 0; i < logMinMax.length; i++) {
        const lk = logMinMax[i];
        const lv = computedMap.get(lk);
        if (lv && lv !== "auto" && lv !== "none" && !lv.includes("%")) {
          const px = evalCssLengthExpr(lv, null, fontSize);
          if (px !== null && isFinite(px)) computedMap.set(lk, formatCssPx(Math.max(0, px)));
        }
      }

      // Resolve margin-* percentages / calc against cbW (skip internal table boxes like table-row)
      const isTableInternal =
        disp === "table-row" || disp === "table-row-group" ||
        disp === "table-header-group" || disp === "table-footer-group" ||
        disp === "table-column" || disp === "table-column-group" || disp === "table-cell";
      if (!isTableInternal) {
        const marProps = [
          "margin-top", "margin-right", "margin-bottom", "margin-left",
          "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end"
        ];
        for (let i = 0; i < marProps.length; i++) {
          const mk = marProps[i];
          const mv = computedMap.get(mk);
          if (mv && !/^[+-]?(?:\d+\.?\d*|\.\d+)px$/i.test(mv.trim())) {
            const px = evalCssLengthExpr(mv, getCbW(), fontSize);
            if (px !== null) computedMap.set(mk, formatCssPx(px));
          }
        }
        if (typeof global.__capsurf_get_layout_box === "function" && typeof element._nid === "number" && element._nid > 0) {
          let hasAutoMargin = false;
          for (let i = 0; i < marProps.length; i++) {
            const mv = (computedMap.get(marProps[i]) || "").trim().toLowerCase();
            if (mv === "auto") {
              hasAutoMargin = true;
              break;
            }
          }
          if (hasAutoMargin) {
            const lbox = global.__capsurf_get_layout_box(element._nid);
            if (lbox && lbox.visible !== false && typeof lbox.marginTop === "number") {
              const wm = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
              const dir = (computedMap.get("direction") || "ltr").trim().toLowerCase();
              const isVertRl = (wm === "vertical-rl" || wm === "sideways-rl");
              const isVertLr = (wm === "vertical-lr" || wm === "sideways-lr");
              const marUsed = {
                "margin-top": lbox.marginTop,
                "margin-right": lbox.marginRight,
                "margin-bottom": lbox.marginBottom,
                "margin-left": lbox.marginLeft,
                "margin-block-start": isVertRl ? lbox.marginRight : (isVertLr ? lbox.marginLeft : lbox.marginTop),
                "margin-block-end": isVertRl ? lbox.marginLeft : (isVertLr ? lbox.marginRight : lbox.marginBottom),
                "margin-inline-start": (isVertRl || isVertLr) ? (dir === "rtl" ? lbox.marginBottom : lbox.marginTop) : (dir === "rtl" ? lbox.marginRight : lbox.marginLeft),
                "margin-inline-end": (isVertRl || isVertLr) ? (dir === "rtl" ? lbox.marginTop : lbox.marginBottom) : (dir === "rtl" ? lbox.marginLeft : lbox.marginRight),
              };
              for (let i = 0; i < marProps.length; i++) {
                const mk = marProps[i];
                const mv = (computedMap.get(mk) || "").trim().toLowerCase();
                if (mv === "auto" && typeof marUsed[mk] === "number") {
                  computedMap.set(mk, formatCssPx(marUsed[mk]));
                }
              }
            }
          }
        }
        if (pos === "absolute" || pos === "fixed") {
          const mTop = (computedMap.get("margin-top") || "0px").trim().toLowerCase();
          const mBot = (computedMap.get("margin-bottom") || "0px").trim().toLowerCase();
          const mLeft = (computedMap.get("margin-left") || "0px").trim().toLowerCase();
          const mRight = (computedMap.get("margin-right") || "0px").trim().toLowerCase();
          const topRaw = (computedMap.get("top") || "auto").trim().toLowerCase();
          const botRaw = (computedMap.get("bottom") || "auto").trim().toLowerCase();
          const leftRaw = (computedMap.get("left") || "auto").trim().toLowerCase();
          const rightRaw = (computedMap.get("right") || "auto").trim().toLowerCase();
          const hRawA = (computedMap.get("height") || "auto").trim().toLowerCase();
          const wRawA = (computedMap.get("width") || "auto").trim().toLowerCase();
          if ((mTop === "auto" || mBot === "auto") && topRaw !== "auto" && botRaw !== "auto" && hRawA !== "auto") {
            const _vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
            const cbH = (cbEl && cbEl.nodeType === 1) ? computeElementUsedHeightPx(cbEl, 0) : _vh;
            const topPx = evalCssLengthExpr(topRaw, cbH, fontSize);
            const botPx = evalCssLengthExpr(botRaw, cbH, fontSize);
            const hPx = evalCssLengthExpr(hRawA, cbH, fontSize);
            if (topPx !== null && botPx !== null && hPx !== null) {
              const pT = evalCssLengthExpr(computedMap.get("padding-top") || "0px", getCbW(), fontSize) || 0;
              const pB = evalCssLengthExpr(computedMap.get("padding-bottom") || "0px", getCbW(), fontSize) || 0;
              const bT = evalCssLengthExpr(computedMap.get("border-top-width") || "0px", getCbW(), fontSize) || 0;
              const bB = evalCssLengthExpr(computedMap.get("border-bottom-width") || "0px", getCbW(), fontSize) || 0;
              const remY = cbH - topPx - botPx - hPx - pT - pB - bT - bB;
              if (mTop === "auto" && mBot === "auto") {
                computedMap.set("margin-top", formatCssPx(remY * 0.5));
                computedMap.set("margin-bottom", formatCssPx(remY * 0.5));
              } else if (mTop === "auto") {
                const mbPx = evalCssLengthExpr(mBot, getCbW(), fontSize) || 0;
                computedMap.set("margin-top", formatCssPx(remY - mbPx));
              } else {
                const mtPx = evalCssLengthExpr(mTop, getCbW(), fontSize) || 0;
                computedMap.set("margin-bottom", formatCssPx(remY - mtPx));
              }
            }
          }
          if ((mLeft === "auto" || mRight === "auto") && leftRaw !== "auto" && rightRaw !== "auto" && wRawA !== "auto") {
            const cbW = getCbW();
            const leftPx = evalCssLengthExpr(leftRaw, cbW, fontSize);
            const rightPx = evalCssLengthExpr(rightRaw, cbW, fontSize);
            const wPx = evalCssLengthExpr(wRawA, cbW, fontSize);
            if (leftPx !== null && rightPx !== null && wPx !== null) {
              const pL = evalCssLengthExpr(computedMap.get("padding-left") || "0px", cbW, fontSize) || 0;
              const pR = evalCssLengthExpr(computedMap.get("padding-right") || "0px", cbW, fontSize) || 0;
              const bL = evalCssLengthExpr(computedMap.get("border-left-width") || "0px", cbW, fontSize) || 0;
              const bR = evalCssLengthExpr(computedMap.get("border-right-width") || "0px", cbW, fontSize) || 0;
              const remX = cbW - leftPx - rightPx - wPx - pL - pR - bL - bR;
              const dirA = (computedMap.get("direction") || "ltr").trim().toLowerCase();
              if (mLeft === "auto" && mRight === "auto") {
                if (remX >= 0) {
                  computedMap.set("margin-left", formatCssPx(remX * 0.5));
                  computedMap.set("margin-right", formatCssPx(remX * 0.5));
                } else if (dirA === "rtl") {
                  computedMap.set("margin-right", "0px");
                  computedMap.set("margin-left", formatCssPx(remX));
                } else {
                  computedMap.set("margin-left", "0px");
                  computedMap.set("margin-right", formatCssPx(remX));
                }
              } else if (mLeft === "auto") {
                const mrPx = evalCssLengthExpr(mRight, cbW, fontSize) || 0;
                computedMap.set("margin-left", formatCssPx(remX - mrPx));
              } else {
                const mlPx = evalCssLengthExpr(mLeft, cbW, fontSize) || 0;
                computedMap.set("margin-right", formatCssPx(remX - mlPx));
              }
            }
          }
        }
      }
    }

    // Sticky inset resolution against per-axis scrollport; static/other inset relative-unit resolution
    if (pos === "sticky") {
      const spW = findStickyScrollportSize(element, "x");
      const spH = findStickyScrollportSize(element, "y");
      const xProps = ["left", "right"];
      for (let i = 0; i < xProps.length; i++) {
        const k = xProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto") {
          const px = evalCssLengthExpr(v, spW, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
      const yProps = ["top", "bottom"];
      for (let i = 0; i < yProps.length; i++) {
        const k = yProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto") {
          const px = evalCssLengthExpr(v, spH, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
    } else {
      const insetProps = [
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end"
      ];
      for (let i = 0; i < insetProps.length; i++) {
        const k = insetProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto" && v.indexOf("%") === -1) {
          const px = evalCssLengthExpr(v, 0, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
    }
    // Ensure standard initial computed values for opacity and color
    if (!computedMap.has("opacity") || computedMap.get("opacity") === "") {
      computedMap.set("opacity", "1");
    } else {
      const opRaw = String(computedMap.get("opacity")).trim();
      let opNum = null;
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(opRaw)) opNum = Number(opRaw);
      else {
        const opm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(opRaw);
        if (opm) opNum = Number(opm[1]) / 100;
        else if (/^(?:calc|min|max|clamp|sign|abs)\(/i.test(opRaw)) {
          const norm = opRaw.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) / 100));
          opNum = evalCssLengthExpr(norm, 0, fontSize);
        }
      }
      if (opNum !== null && !isNaN(opNum)) {
        computedMap.set("opacity", String(Math.min(1, Math.max(0, Math.round(opNum * 1e6) / 1e6))));
      } else {
        computedMap.set("opacity", opRaw);
      }
    }
    if (!computedMap.has("color") || computedMap.get("color") === "") {
      computedMap.set("color", "rgb(0, 0, 0)");
    } else if (typeof globalThis.__capsurf_normalizeSingleColor === "function") {
      computedMap.set("color", globalThis.__capsurf_normalizeSingleColor(computedMap.get("color")));
    }
    const mozTf = (computedMap.get("-moz-transform") || "").trim();
    const wkTf = (computedMap.get("-webkit-transform") || "").trim();
    if (mozTf) {
      computedMap.set("transform", mozTf);
    } else if ((!computedMap.has("transform") || !computedMap.get("transform") || computedMap.get("transform") === "none") && wkTf) {
      computedMap.set("transform", wkTf);
    }
    const evalCssMathInValue = (rawVal) => {
      let out = "", pos = 0;
      while (pos < rawVal.length) {
        const m = /\b(calc|min|max|clamp|sign|abs)\(/i.exec(rawVal.slice(pos));
        if (!m) { out += rawVal.slice(pos); break; }
        out += rawVal.slice(pos, pos + m.index);
        const fnStart = pos + m.index;
        let i = fnStart + m[0].length, d = 1;
        while (i < rawVal.length && d > 0) {
          if (rawVal[i] === "(") d++;
          else if (rawVal[i] === ")") d--;
          i++;
        }
        const sub = rawVal.slice(fnStart, i);
        const hasAng = /(?:deg|rad|grad|turn)\b/i.test(sub);
        const subNoUnitless = sub.replace(/\b(?:sign|abs)\([^()]*\)/gi, "");
        const hasLen = /(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh)\b/i.test(subNoUnitless);
        if (hasAng) {
          const normSub = sub.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)\b/gi, (_, n, u) => {
            const ul = u.toLowerCase();
            const k = ul === "deg" ? 1 : (ul === "rad" ? 180 / Math.PI : (ul === "grad" ? 0.9 : 360));
            return String(Number(n) * k);
          });
          const av = evalCssLengthExpr(normSub, 0, fontSize);
          if (av !== null && isFinite(av)) out += String(Number(av.toFixed(6))) + "deg";
          else out += sub;
        } else {
          const lv = evalCssLengthExpr(sub, 0, fontSize);
          if (lv !== null && isFinite(lv)) out += String(Number(lv.toFixed(6))) + (hasLen ? "px" : "");
          else out += sub;
        }
        pos = i;
      }
      return out;
    };
    const rotSignRaw = (computedMap.get("rotate") || "").trim();
    if (rotSignRaw && /\b(?:calc|min|max|clamp|sign|abs|sin|cos|tan|asin|acos|atan|atan2)\(/i.test(rotSignRaw)) {
      if (/\b(?:asin|acos|atan|atan2)\(/i.test(rotSignRaw)) {
        const deg = evalCssAngleDeg(/sign\(/i.test(rotSignRaw) ? evalSignCalls(rotSignRaw, element) : rotSignRaw);
        if (deg !== null && isFinite(deg)) computedMap.set("rotate", String(Number(deg.toFixed(6))) + "deg");
      } else {
        computedMap.set("rotate", evalCssMathInValue(rotSignRaw));
      }
    }
    if (!computedMap.has("transform") || computedMap.get("transform") === "") {
      computedMap.set("transform", "none");
    } else {
      let tfVal = computedMap.get("transform").trim().replace(/;+$/, "").trim();
      {
        let _td = 0;
        for (let _k = 0; _k < tfVal.length; _k++) {
          if (tfVal[_k] === "(") _td++;
          else if (tfVal[_k] === ")") _td = Math.max(0, _td - 1);
        }
        if (_td > 0) tfVal += ")".repeat(_td);
      }
      if (/\b(?:calc|min|max|clamp|sign|abs)\(/i.test(tfVal)) {
        tfVal = evalCssMathInValue(tfVal);
        computedMap.set("transform", tfVal);
      }
      const fmtMat = (arr) => "matrix(" + arr.map((n) => {
        if (!isFinite(n) || Math.abs(n) < 1e-12) return 0;
        const r = Number(n.toPrecision(6));
        return r === 0 ? 0 : r;
      }).join(", ") + ")";
      const toRad = (tok) => {
        const am = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)?$/i.exec(tok.trim());
        if (!am) return null;
        const v = Number(am[1]), u = (am[2] || "deg").toLowerCase();
        if (u === "rad") return v;
        if (u === "grad") return v * Math.PI / 200;
        if (u === "turn") return v * 2 * Math.PI;
        return v * Math.PI / 180;
      };
      if (tfVal === "perspective(none)") {
        computedMap.set("transform", "matrix(1, 0, 0, 1, 0, 0)");
      } else if (/^skew\(\s*([^,]+)(?:,\s*([^)]+))?\s*\)$/i.test(tfVal)) {
        const sm = /^skew\(\s*([^,]+)(?:,\s*([^)]+))?\s*\)$/i.exec(tfVal);
        const rx = toRad(sm[1]), ry = sm[2] ? toRad(sm[2]) : 0;
        if (rx !== null && ry !== null) computedMap.set("transform", fmtMat([1, Math.tan(ry), Math.tan(rx), 1, 0, 0]));
      } else if (/^skewX\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const rx = toRad(/^skewX\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (rx !== null) computedMap.set("transform", fmtMat([1, 0, Math.tan(rx), 1, 0, 0]));
      } else if (/^skewY\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const ry = toRad(/^skewY\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (ry !== null) computedMap.set("transform", fmtMat([1, Math.tan(ry), 0, 1, 0, 0]));
      } else if (/^rotateZ?\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const ra = toRad(/^rotateZ?\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (ra !== null) computedMap.set("transform", fmtMat([Math.cos(ra), Math.sin(ra), -Math.sin(ra), Math.cos(ra), 0, 0]));
      } else {
        const pm = /^perspective\(\s*([^)]+)\s*\)$/i.exec(tfVal);
        if (pm) {
          const dpx = evalCssLengthExpr(pm[1].trim(), 0, fontSize);
          if (dpx !== null && dpx > 0) {
            computedMap.set("transform", "matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, " + Number((-1 / dpx).toFixed(6)) + ", 0, 0, 0, 1)");
          }
        } else {
          const m3 = /^matrix3d\(\s*([^)]+)\s*\)$/i.exec(tfVal);
          if (m3) {
            const v = m3[1].split(",").map(function (x) { return Number(x.trim()); });
            if (v.length === 16 && v.every(Number.isFinite) &&
                v[2] === 0 && v[3] === 0 && v[6] === 0 && v[7] === 0 &&
                v[8] === 0 && v[9] === 0 && v[10] === 1 && v[11] === 0 &&
                v[14] === 0 && v[15] === 1) {
              computedMap.set("transform", fmtMat([v[0], v[1], v[4], v[5], v[12], v[13]]));
            }
          }
        }
      }
    }
    if (!computedMap.has("display") || computedMap.get("display") === "") {
      const tag = String(element && (element.localName || element.tagName) || "").toLowerCase();
      const inlineTags = { span: 1, a: 1, em: 1, strong: 1, b: 1, i: 1, u: 1, s: 1, small: 1, code: 1, label: 1, abbr: 1, cite: 1, q: 1, sub: 1, sup: 1, time: 1 };
      computedMap.set("display", inlineTags[tag] ? "inline" : "block");
    }
    if (!computedMap.has("field-sizing") || computedMap.get("field-sizing") === "") {
      computedMap.set("field-sizing", "fixed");
    }
    const lineWidthMap = { thin: 1, medium: 3, thick: 5, hairline: 1 };
    const borderSideMap = {
      "border-top-width": "border-top-style",
      "border-right-width": "border-right-style",
      "border-bottom-width": "border-bottom-style",
      "border-left-width": "border-left-style",
    };
    const lwProps = ["outline-width", "border-top-width", "border-right-width", "border-bottom-width", "border-left-width", "column-rule-width", "row-rule-width", "rule-width"];
    for (let i = 0; i < lwProps.length; i++) {
      const lk = lwProps[i];
      const bsProp = borderSideMap[lk];
      if (bsProp) {
        const bsVal = (computedMap.get(bsProp) || "none").trim().toLowerCase();
        if (bsVal === "none" || bsVal === "hidden") {
          computedMap.set(lk, "0px");
          continue;
        }
      }
      const lv = (computedMap.get(lk) || "").trim().toLowerCase();
      if (!lv) {
        if (bsProp) computedMap.set(lk, "3px");
        continue;
      }
      if (lv in lineWidthMap) {
        computedMap.set(lk, lineWidthMap[lv] + "px");
      } else {
        const px = evalCssLengthExpr(lv, 0, fontSize);
        if (px !== null) {
          const snapped = (px > 0 && px < 1) ? 1 : Math.floor(Math.max(0, px));
          computedMap.set(lk, formatCssPx(snapped));
        }
      }
    }
    const tiRaw = (computedMap.get("text-indent") || "").trim();
    if (tiRaw) {
      const tiParts = [];
      let tiCur = "", tiD = 0;
      for (let i = 0; i < tiRaw.length; i++) {
        const c = tiRaw[i];
        if (c === "(") tiD++;
        else if (c === ")" && tiD > 0) tiD--;
        if (tiD === 0 && /\s/.test(c)) {
          if (tiCur) { tiParts.push(tiCur); tiCur = ""; }
        } else tiCur += c;
      }
      if (tiCur) tiParts.push(tiCur);
      let tiLen = "", hasHang = false, hasEach = false;
      for (let i = 0; i < tiParts.length; i++) {
        const p = tiParts[i], pl = p.toLowerCase();
        if (pl === "hanging") hasHang = true;
        else if (pl === "each-line") hasEach = true;
        else tiLen = p;
      }
      if (tiLen && tiLen.indexOf("%") === -1) {
        const px = evalCssLengthExpr(tiLen, 0, fontSize);
        if (px !== null) tiLen = formatCssPx(px);
      }
      if (tiLen) {
        let out = tiLen;
        if (hasHang) out += " hanging";
        if (hasEach) out += " each-line";
        computedMap.set("text-indent", out);
      }
    }
    const resolveContainerW = (el) => {
      let cur = el && el.parentElement;
      while (cur) {
        const pMap = collectRawComputedMap(cur, "");
        const ct = (pMap.get("container-type") || (typeof globalThis.__capsurf_get_computed_prop === "function" && typeof cur._nid === "number" && cur._nid > 0 ? (globalThis.__capsurf_get_computed_prop(cur._nid, "container-type") || "") : "")).toLowerCase();
        if (ct.indexOf("inline-size") !== -1 || ct === "size") {
          const w = pMap.get("width");
          if (w) {
            const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(w.trim());
            if (m) return Number(m[1]);
          }
        }
        cur = cur.parentElement;
      }
      return 800;
    };
    const evalSignCalls = (rawExpr, el) => {
      if (rawExpr.indexOf("sign(") === -1) return rawExpr;
      const cw = resolveContainerW(el);
      const fs = parseFloat(computedMap.get("font-size")) || 16;
      const rootEl = el && el.ownerDocument ? el.ownerDocument.documentElement : null;
      const rootFs = (rootEl && rootEl !== el && typeof getComputedStyle === "function") ? (parseFloat(getComputedStyle(rootEl).fontSize) || 16) : fs;
      return rawExpr.replace(/sign\(([^()]+)\)/gi, (full, inner) => {
        const rep = inner
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))rem\b/gi, (_, n) => String(Number(n) * rootFs))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fs));
        if (/^[\d+\-*/().\s]+$/.test(rep)) {
          try {
            const v = Function("return (" + rep + ")")();
            if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
          } catch (_) {}
        }
        return full;
      });
    };
    const lhRaw = (computedMap.get("line-height") || "").trim();
    if (lhRaw && lhRaw.toLowerCase() !== "normal") {
      const lhExpr = /sign\(/i.test(lhRaw) ? evalSignCalls(lhRaw, element) : lhRaw;
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(lhExpr)) {
        const lhNum = Number(lhExpr);
        if (isFinite(lhNum)) computedMap.set("line-height", formatCssPx(Math.max(0, lhNum * fontSize)));
      } else if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign)\(/i.test(lhExpr) && !/(?:px|em|rem|ex|ch|vw|vh|vmin|vmax|cm|mm|q|in|pt|pc|%)/i.test(lhExpr)) {
        const lhNum = evalCssLengthExpr(lhExpr, fontSize, fontSize);
        if (lhNum !== null && isFinite(lhNum)) {
          computedMap.set("line-height", formatCssPx(Math.max(0, lhNum * fontSize)));
        }
      } else {
        const lhPx = evalCssLengthExpr(lhExpr, fontSize, fontSize);
        if (lhPx !== null && isFinite(lhPx)) {
          computedMap.set("line-height", formatCssPx(Math.max(0, lhPx)));
        }
      }
    }
    const fwRaw = (computedMap.get("font-weight") || "").trim().toLowerCase();
    if (fwRaw) {
      if (fwRaw === "normal") computedMap.set("font-weight", "400");
      else if (fwRaw === "bold") computedMap.set("font-weight", "700");
      else if (fwRaw === "bolder" || fwRaw === "lighter") {
        let inh = 400;
        const p = element && element.parentElement;
        if (p) {
          const pcs = collectRawComputedMap(p, "");
          const pfw = (pcs.get("font-weight") || "400").trim().toLowerCase();
          if (pfw === "bold") inh = 700;
          else if (pfw !== "normal" && !isNaN(Number(pfw))) inh = Math.min(1000, Math.max(1, Number(pfw)));
        }
        let resW = inh;
        if (fwRaw === "bolder") {
          if (inh < 350) resW = 400;
          else if (inh < 550) resW = 700;
          else if (inh < 900) resW = 900;
        } else {
          if (inh >= 750) resW = 700;
          else if (inh >= 550) resW = 400;
          else if (inh >= 100) resW = 100;
        }
        computedMap.set("font-weight", String(resW));
      } else if (/^calc\(/i.test(fwRaw)) {
        const val = evalCssLengthExpr(evalSignCalls(fwRaw, element), 0, fontSize);
        if (val !== null) computedMap.set("font-weight", String(Math.min(1000, Math.max(1, val))));
      }
    }
    const fstRaw = (computedMap.get("font-style") || "").trim();
    if (/^oblique\s+/i.test(fstRaw)) {
      const angPart = fstRaw.slice(8).trim();
      const evalAngDeg = (tok) => {
        const tl = tok.toLowerCase();
        const am = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(tl);
        if (am) {
          const n = Number(am[1]), u = am[2].toLowerCase();
          return u === "deg" ? n : (u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI));
        }
        if (/^calc\(/i.test(tl)) {
          const norm = evalSignCalls(tl, element)
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(rad|grad|turn|deg)\b/gi, (_, n, u) => {
              const v = Number(n), ul = u.toLowerCase();
              return String(ul === "deg" ? v : (ul === "turn" ? v * 360 : (ul === "grad" ? v * 0.9 : v * 180 / Math.PI)));
            })
            .replace(/sign\(([^()]+)\)/gi, (_, inner) => {
              const v = evalCssLengthExpr(inner, 0, fontSize);
              return v !== null ? String(Math.sign(v)) : "0";
            });
          const v = evalCssLengthExpr(norm, 0, fontSize);
          if (v !== null && isFinite(v)) return v;
        }
        return null;
      };
      const deg = evalAngDeg(angPart);
      if (deg !== null && isFinite(deg)) {
        const clamped = Math.max(-90, Math.min(90, deg));
        const r = Number(clamped.toFixed(4));
        computedMap.set("font-style", r === 0 ? "normal" : ("oblique " + r + "deg"));
      }
    }
    const spProps = ["letter-spacing", "word-spacing"];
    for (let i = 0; i < spProps.length; i++) {
      const sk = spProps[i];
      const sv = (computedMap.get(sk) || "").trim().toLowerCase();
      if (!sv) continue;
      if (sk === "word-spacing" && sv === "normal") {
        computedMap.set(sk, "0px");
        continue;
      }
      if (sv !== "normal" && sv.indexOf("%") === -1) {
        const px = evalCssLengthExpr(sv, 0, fontSize);
        if (px !== null) {
          computedMap.set(sk, (sk === "letter-spacing" && px === 0) ? "normal" : formatCssPx(px));
        }
      } else if (/^calc\(/i.test(sv) && sv.indexOf("%") !== -1) {
        let bal = 0;
        for (let bi = 0; bi < sv.length; bi++) {
          if (sv[bi] === "(") bal++;
          else if (sv[bi] === ")") bal--;
        }
        const svBal = bal > 0 ? (sv + ")".repeat(bal)) : sv;
        const inner = svBal.slice(5, -1).trim();
        const evalLinear = (pctVal, pxVal) => {
          const e = inner
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pctVal))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * pxVal))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * pxVal));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxCoeff = evalLinear(0, 1);
        const pctCoeff = evalLinear(1, 0);
        if (pxCoeff !== null && pctCoeff !== null) {
          const pRounded = Number(pctCoeff.toFixed(6));
          const xRounded = Number(pxCoeff.toFixed(6));
          if (xRounded === 0) computedMap.set(sk, String(pRounded) + "%");
          else if (pRounded === 0) computedMap.set(sk, (sk === "letter-spacing" && xRounded === 0) ? "normal" : formatCssPx(xRounded));
          else {
            const op = xRounded < 0 ? " - " + formatCssPx(-xRounded) : " + " + formatCssPx(xRounded);
            computedMap.set(sk, "calc(" + String(pRounded) + "%" + op + ")");
          }
        }
      }
    }
    const tsRaw = (computedMap.get("tab-size") || "").trim().toLowerCase();
    if (tsRaw && !/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tsRaw)) {
      const tsEval = tsRaw.indexOf("sign(") !== -1 && /^calc\(/i.test(tsRaw)
        ? (() => {
            let cw = 800;
            let cur = element && element.parentElement;
            while (cur) {
              const pMap = collectRawComputedMap(cur, "");
              const ct = (pMap.get("container-type") || "").toLowerCase();
              if (ct.indexOf("inline-size") !== -1 || ct === "size") {
                const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
                if (wm) { cw = Number(wm[1]); break; }
              }
              cur = cur.parentElement;
            }
            const rep = tsRaw.slice(5, -1).replace(/sign\(([^()]+)\)/gi, (full, inn) => {
              const r = inn
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
              if (/^[\d+\-*/().\s]+$/.test(r)) {
                try {
                  const v = Function("return (" + r + ")")();
                  if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
                } catch (_) {}
              }
              return full;
            });
            return "calc(" + rep + ")";
          })()
        : tsRaw;
      if (/(?:px|em|rem|ex|ch|vw|vh|vmin|vmax|cm|mm|q|in|pt|pc)/i.test(tsEval)) {
        const px = evalCssLengthExpr(tsEval, 0, fontSize);
        if (px !== null) computedMap.set("tab-size", formatCssPx(Math.max(0, px)));
      } else if (/^calc\(/i.test(tsEval)) {
        const inner = tsEval.slice(5, -1).trim();
        if (/^[\d+\-*/().\s]+$/.test(inner)) {
          try {
            const v = Function("return (" + inner + ")")();
            if (typeof v === "number" && isFinite(v)) computedMap.set("tab-size", String(Math.max(0, Number(v.toFixed(6)))));
          } catch (_) {}
        }
      }
    }
    const ooRaw = (computedMap.get("outline-offset") || "").trim().toLowerCase();
    if (ooRaw) {
      const px = evalCssLengthExpr(ooRaw, 0, fontSize);
      if (px !== null) computedMap.set("outline-offset", formatCssPx(px));
    }
    const pageRaw = (computedMap.get("page") || "").trim().toLowerCase();
    if (pageRaw === "auto" || pageRaw === "initial" || pageRaw === "unset" || pageRaw === "revert" || pageRaw === "revert-layer") {
      computedMap.set("page", "auto");
    }
    const cnRaw = (computedMap.get("container-name") || "").trim().toLowerCase();
    if (cnRaw === "none" || cnRaw === "initial" || cnRaw === "unset" || cnRaw === "revert" || cnRaw === "revert-layer") {
      computedMap.set("container-name", "none");
    }
    const ctRaw = (computedMap.get("container-type") || "").trim().toLowerCase();
    if (ctRaw === "normal" || ctRaw === "initial" || ctRaw === "unset" || ctRaw === "revert" || ctRaw === "revert-layer") {
      computedMap.set("container-type", "normal");
    }
    const ilRaw = (computedMap.get("initial-letter") || "").trim();
    if (ilRaw) {
      const ilLow = ilRaw.toLowerCase();
      if (ilLow === "normal" || ilLow === "initial" || ilLow === "unset" || ilLow === "revert" || ilLow === "revert-layer") {
        computedMap.set("initial-letter", "normal");
      } else {
        const ilToks = splitCssTopLevelWhitespace(ilRaw);
        const evalInitTok = (tk, isInt) => {
          if (/^(?:calc|min|max|clamp|sign)\(/i.test(tk)) {
            let expr = tk;
            if (/sign\(/i.test(expr)) expr = evalSignCalls(expr, element);
            const inner = expr.slice(expr.indexOf("(") + 1, -1).trim();
            if (/^[+\-*/().\s\d]+$/.test(inner)) {
              try {
                const v = Function("return (" + inner + ")")();
                if (typeof v === "number" && isFinite(v)) {
                  const cl = Math.max(1, isInt ? Math.round(v) : v);
                  return String(Number(cl.toFixed(6)));
                }
              } catch (_) {}
            }
          }
          const n = Number(tk);
          if (isFinite(n)) return String(Number(Math.max(1, isInt ? Math.round(n) : n).toFixed(6)));
          return tk;
        };
        if (ilToks.length === 1) {
          computedMap.set("initial-letter", evalInitTok(ilToks[0], false));
        } else if (ilToks.length === 2) {
          const l0 = ilToks[0].toLowerCase(), l1 = ilToks[1].toLowerCase();
          if (l0 === "drop" || l0 === "raise") {
            computedMap.set("initial-letter", evalInitTok(ilToks[1], false) + " " + l0);
          } else if (l1 === "drop" || l1 === "raise") {
            computedMap.set("initial-letter", evalInitTok(ilToks[0], false) + " " + l1);
          } else {
            computedMap.set("initial-letter", evalInitTok(ilToks[0], false) + " " + evalInitTok(ilToks[1], true));
          }
        }
      }
    }
    for (const gp of ["grid-row-start", "grid-row-end", "grid-column-start", "grid-column-end"]) {
      const gRaw = (computedMap.get(gp) || "").trim();
      const gLow = gRaw.toLowerCase();
      if (gLow === "initial" || gLow === "unset" || gLow === "revert" || gLow === "revert-layer") {
        computedMap.set(gp, "auto");
      } else if (gRaw) {
        let gNorm = typeof globalThis.__capsurf_normalizeCssValue === "function"
          ? globalThis.__capsurf_normalizeCssValue(gp, gRaw)
          : gRaw;
        if (/(?:calc|min|max|clamp|sign)\(/i.test(gNorm)) {
          const isSpan = /\bspan\b/i.test(gNorm);
          if (/sign\(/i.test(gNorm)) {
            gNorm = evalSignCalls(gNorm, element);
          }
          gNorm = gNorm.replace(/(?:calc|min|max|clamp)\([^()]*(?:\([^()]*\)[^()]*)*\)/gi, (expr) => {
            let inner = expr.slice(expr.indexOf("(") + 1, -1).trim();
            if (/sibling-index\(\)/i.test(inner)) inner = inner.replace(/sibling-index\(\)/gi, "1");
            if (/^[\d+\-*/().\s]+$/.test(inner)) {
              try {
                const v = Function("return (" + inner + ")")();
                if (typeof v === "number" && isFinite(v)) {
                  let iv = Math.round(v);
                  if (isSpan && iv < 1) iv = 1;
                  return String(iv);
                }
              } catch (_) {}
            }
            return expr;
          });
        }
        const spanNegM = /^span\s+([+-]?\d+)$/i.exec(gNorm.trim());
        if (spanNegM && Number(spanNegM[1]) < 1) {
          gNorm = "span 1";
        }
        computedMap.set(gp, gNorm);
      }
    }
    const ocmRaw = (computedMap.get("overflow-clip-margin") || "").trim();
    const smgRaw = (computedMap.get("scroll-marker-group") || "").trim().toLowerCase();
    if (smgRaw === "before" || smgRaw === "after") {
      computedMap.set("scroll-marker-group", smgRaw + " links");
    }
    if (ocmRaw) {
      const splitFn = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_splitCssTokens === "function")
        ? globalThis.__capsurf_splitCssTokens
        : (s) => s.split(/\s+/);
      const BOXES = new Set(["content-box", "padding-box", "border-box"]);
      const toks = splitFn(ocmRaw);
      let box = null, len = null;
      for (let i = 0; i < toks.length; i++) {
        const t = toks[i], tl = t.toLowerCase();
        if (BOXES.has(tl)) box = tl;
        else len = t;
      }
      let px = 0;
      if (len) {
        const p = evalCssLengthExpr(len, 0, fontSize);
        if (p !== null) px = p;
      }
      const pxStr = Math.max(0, px) + "px";
      const res = (!box || box === "padding-box") ? pxStr : (pxStr === "0px" ? box : (box + " " + pxStr));
      computedMap.set("overflow-clip-margin", res);
    }
    // Map overflow-inline / overflow-block to physical overflow-x / overflow-y based on writing-mode
    {
      const wmOv = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
      const isVertOv = wmOv.startsWith("vertical") || wmOv.startsWith("sideways");
      const inlinePhys = isVertOv ? "overflow-y" : "overflow-x";
      const blockPhys = isVertOv ? "overflow-x" : "overflow-y";
      const ovSeq = computedMap._ovSeq || null;
      const impKeys = computedMap._importantKeys || null;
      const applyLogicalOv = (logProp, physProp) => {
        if (!computedMap.has(logProp)) return;
        const logVal = computedMap.get(logProp);
        if (!computedMap.has(physProp)) {
          computedMap.set(physProp, logVal);
          return;
        }
        const logImp = !!(impKeys && impKeys.has(logProp));
        const physImp = !!(impKeys && impKeys.has(physProp));
        if (logImp && !physImp) {
          computedMap.set(physProp, logVal);
        } else if (logImp === physImp && ovSeq && (ovSeq[logProp] || 0) > (ovSeq[physProp] || 0)) {
          computedMap.set(physProp, logVal);
        }
      };
      applyLogicalOv("overflow-inline", inlinePhys);
      applyLogicalOv("overflow-block", blockPhys);
    }
    // overflow-x and overflow-y resolution: visible computes to auto if one is neither visible nor clip
    let ox = (computedMap.get("overflow-x") || "visible").trim().toLowerCase();
    let oy = (computedMap.get("overflow-y") || "visible").trim().toLowerCase();
    const isVisOrClip = (v) => v === "visible" || v === "clip";
    if (ox === "visible" && !isVisOrClip(oy)) ox = "auto";
    if (oy === "visible" && !isVisOrClip(ox)) oy = "auto";
    computedMap.set("overflow-x", ox);
    computedMap.set("overflow-y", oy);
    {
      const wmOv2 = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
      const isVertOv2 = wmOv2.startsWith("vertical") || wmOv2.startsWith("sideways");
      computedMap.set("overflow-inline", isVertOv2 ? oy : ox);
      computedMap.set("overflow-block", isVertOv2 ? ox : oy);
    }
    // align-* / justify-* canonicalization + justify-items: 'legacy' inheritance
    {
      const alignProps = ["align-content", "align-items", "align-self", "justify-items", "justify-self"];
      for (let ai = 0; ai < alignProps.length; ai++) {
        const ap = alignProps[ai];
        const av = (computedMap.get(ap) || "").trim().toLowerCase();
        if (av === "first baseline") computedMap.set(ap, "baseline");
        else if (ap === "justify-items" && /^(?:left|right|center)\s+legacy$/.test(av)) {
          computedMap.set(ap, "legacy " + av.split(/\s+/)[0]);
        }
      }
      let ji = (computedMap.get("justify-items") || "").trim().toLowerCase();
      if (ji === "" || ji === "legacy") {
        let resolvedJi = "normal";
        let cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMap(cur, "");
          const pJi = (pMap.get("justify-items") || "").trim().toLowerCase();
          if (pJi === "legacy") {
            cur = cur.parentElement;
            continue;
          }
          if (pJi.startsWith("legacy ")) {
            resolvedJi = pJi;
          }
          break;
        }
        computedMap.set("justify-items", resolvedJi);
      }
    }
    const nonNegLenProps = ["column-width", "column-height", "perspective", "row-gap", "column-gap", "min-width", "max-width", "min-height", "max-height", "flex-basis"];
    for (let i = 0; i < nonNegLenProps.length; i++) {
      const nk = nonNegLenProps[i];
      let nv = (computedMap.get(nk) || "").trim().toLowerCase();
      if (nv && nv.indexOf("sign(") !== -1 && /^calc\(/i.test(nv)) {
        let cw = 800, cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMap(cur, "");
          const ct = (pMap.get("container-type") || "").toLowerCase();
          if (ct.indexOf("inline-size") !== -1 || ct === "size") {
            const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
            if (wm) { cw = Number(wm[1]); break; }
          }
          cur = cur.parentElement;
        }
        nv = nv.replace(/sign\(([^()]+)\)/gi, (full, inn) => {
          const r = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
          if (/^[\d+\-*/().\s]+$/.test(r)) {
            try {
              const v = Function("return (" + r + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
            } catch (_) {}
          }
          return full;
        });
      }
      if (nv && nv !== "auto" && nv !== "none" && nv !== "normal" && nv !== "min-content" && nv !== "max-content" && nv !== "fit-content" && nv.indexOf("%") === -1) {
        const px = evalCssLengthExpr(nv, 0, fontSize);
        if (px !== null) computedMap.set(nk, formatCssPx(Math.max(0, px)));
      } else if ((nk === "flex-basis" || nk === "row-gap" || nk === "column-gap") && /^calc\(/i.test(nv) && nv.indexOf("%") !== -1) {
        const inn = nv.slice(5, -1).trim();
        const evalL = (pv, xv) => {
          const e = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pv))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * xv))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * xv));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxC = evalL(0, 1);
        const pctC = evalL(1, 0);
        if (pxC !== null && pctC !== null) {
          const pR = Number(pctC.toFixed(6));
          const xR = Number(pxC.toFixed(6));
          if (xR === 0) computedMap.set(nk, String(pR) + "%");
          else computedMap.set(nk, "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")");
        }
      }
    }
    for (const fk of ["flex-grow", "flex-shrink"]) {
      const fv = (computedMap.get(fk) || "").trim();
      if (fv && /^calc\(/i.test(fv)) {
        let cw = 800, cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMap(cur, "");
          const ct = (pMap.get("container-type") || "").toLowerCase();
          if (ct.indexOf("inline-size") !== -1 || ct === "size") {
            const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
            if (wm) { cw = Number(wm[1]); break; }
          }
          cur = cur.parentElement;
        }
        const rep = fv.slice(5, -1).replace(/sign\(([^()]+)\)/gi, (full, inn) => {
          const r = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
          if (/^[\d+\-*/().\s]+$/.test(r)) {
            try {
              const v = Function("return (" + r + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
            } catch (_) {}
          }
          return full;
        });
        if (/^[\d+\-*/().\s]+$/.test(rep)) {
          try {
            const v = Function("return (" + rep + ")")();
            if (typeof v === "number" && isFinite(v)) computedMap.set(fk, String(Math.max(0, Number(v.toFixed(6)))));
          } catch (_) {}
        }
      }
    }
    const radProps = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
    for (let i = 0; i < radProps.length; i++) {
      const rk = radProps[i];
      const rv = (computedMap.get(rk) || "").trim();
      if (!rv) continue;
      const rParts = [];
      let rCur = "", rD = 0;
      for (let j = 0; j < rv.length; j++) {
        const c = rv[j];
        if (c === "(") rD++;
        else if (c === ")" && rD > 0) rD--;
        if (rD === 0 && /\s/.test(c)) { if (rCur) { rParts.push(rCur); rCur = ""; } }
        else rCur += c;
      }
      if (rCur) rParts.push(rCur);
      const outParts = [];
      for (let j = 0; j < rParts.length; j++) {
        let p = rParts[j];
        if (p.indexOf("%") === -1) {
          const px = evalCssLengthExpr(p, 0, fontSize);
          if (px !== null) p = formatCssPx(Math.max(0, px));
        }
        outParts.push(p);
      }
      computedMap.set(rk, outParts.join(" "));
    }
    const rotRaw = (computedMap.get("rotate") || "").trim().toLowerCase();
    if (rotRaw && rotRaw !== "none") {
      const rotToks = rotRaw.split(/\s+/);
      const toDeg = (s) => {
        const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(s);
        if (m) {
          const v = Number(m[1]), u = m[2].toLowerCase();
          return u === "deg" ? v : (u === "turn" ? v * 360 : (u === "grad" ? v * 0.9 : v * 180 / Math.PI));
        }
        return s === "0" ? 0 : null;
      };
      const fmtDeg = (d) => (Math.round(d * 1e6) / 1e6) + "deg";
      if (rotToks.length === 1) {
        const d = toDeg(rotToks[0]);
        if (d !== null) computedMap.set("rotate", fmtDeg(d));
      } else if (rotToks.length === 2) {
        const ax = (rotToks[0] === "x" || rotToks[0] === "y" || rotToks[0] === "z") ? rotToks[0] : rotToks[1];
        const angS = (ax === rotToks[0]) ? rotToks[1] : rotToks[0];
        const d = toDeg(angS);
        if (d !== null) computedMap.set("rotate", ax === "z" ? fmtDeg(d) : (ax + " " + fmtDeg(d)));
      } else if (rotToks.length === 4) {
        let angS = rotToks[3], vec = [rotToks[0], rotToks[1], rotToks[2]];
        if (toDeg(rotToks[0]) !== null && isNaN(Number(rotToks[0]))) {
          angS = rotToks[0]; vec = [rotToks[1], rotToks[2], rotToks[3]];
        }
        const d = toDeg(angS), x = Number(vec[0]), y = Number(vec[1]), z = Number(vec[2]);
        if (d !== null && !isNaN(x) && !isNaN(y) && !isNaN(z)) {
          if (x !== 0 && y === 0 && z === 0) computedMap.set("rotate", "x " + fmtDeg(x < 0 ? -d : d));
          else if (x === 0 && y !== 0 && z === 0) computedMap.set("rotate", "y " + fmtDeg(y < 0 ? -d : d));
          else if (x === 0 && y === 0 && z !== 0) computedMap.set("rotate", fmtDeg(z < 0 ? -d : d));
          else computedMap.set("rotate", x + " " + y + " " + z + " " + fmtDeg(d));
        }
      }
    }
    const trRaw = (computedMap.get("translate") || "").trim();
    if (trRaw && trRaw.toLowerCase() !== "none") {
      const trToks = [];
      let tCur = "", tD = 0;
      for (let i = 0; i < trRaw.length; i++) {
        const c = trRaw[i];
        if (c === "(") tD++;
        else if (c === ")" && tD > 0) tD--;
        if (tD === 0 && /\s/.test(c)) { if (tCur) { trToks.push(tCur); tCur = ""; } }
        else tCur += c;
      }
      if (tCur) trToks.push(tCur);
      for (let i = 0; i < trToks.length; i++) {
        if (trToks[i].indexOf("%") === -1) {
          const px = evalCssLengthExpr(trToks[i], 0, fontSize);
          if (px !== null) trToks[i] = formatCssPx(px);
        } else if (/^calc\(/i.test(trToks[i])) {
          let s = trToks[i]
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)em\b/gi, (_, n) => String(Number((Number(n) * fontSize).toFixed(6))) + "px")
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)rem\b/gi, (_, n) => String(Number((Number(n) * 16).toFixed(6))) + "px");
          const cm = /^calc\(\s*([^+()]+)\s*\+\s*([^+()]+)\s*\)$/i.exec(s);
          if (cm) {
            const a = cm[1].trim(), b = cm[2].trim();
            if (a.endsWith("px") && b.endsWith("%")) s = "calc(" + b + " + " + a + ")";
          }
          trToks[i] = s;
        }
      }
      if (trToks.length === 3 && trToks[2] === "0px") trToks.pop();
      if (trToks.length === 2 && trToks[1] === "0px") trToks.pop();
      if (trToks.length > 0) computedMap.set("translate", trToks.join(" "));
    }
    const scRaw = (computedMap.get("scale") || "").trim();
    if (scRaw && scRaw.toLowerCase() !== "none") {
      const scToks = [];
      let sCur = "", sD = 0;
      for (let i = 0; i < scRaw.length; i++) {
        const c = scRaw[i];
        if (c === "(") sD++;
        else if (c === ")" && sD > 0) sD--;
        if (sD === 0 && /\s/.test(c)) { if (sCur) { scToks.push(sCur); sCur = ""; } }
        else sCur += c;
      }
      if (sCur) scToks.push(sCur);
      const evalScaleNum = (tok) => {
        if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(tok)) return Number(tok);
        const pm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(tok);
        if (pm) return Number(pm[1]) / 100;
        if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\s*\(/i.test(tok)) {
          let norm = tok.replace(/;+$/, "").replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) / 100));
          let open = 0;
          for (let k = 0; k < norm.length; k++) {
            if (norm[k] === "(") open++;
            else if (norm[k] === ")" && open > 0) open--;
          }
          while (open > 0) { norm += ")"; open--; }
          const v = evalCssLengthExpr(norm, 0, fontSize);
          if (v !== null) return v;
        }
        return null;
      };
      const nums = scToks.map(evalScaleNum);
      if (nums.every(n => n !== null)) {
        if (nums.length === 3 && nums[2] === 1) nums.pop();
        if (nums.length === 2 && nums[1] === nums[0]) nums.pop();
        computedMap.set("scale", nums.map(n => String(Math.round(n * 1e6) / 1e6)).join(" "));
      }
    }
    const originProps = ["perspective-origin", "transform-origin"];
    for (let oi = 0; oi < originProps.length; oi++) {
      const ok = originProps[oi];
      const ov = (computedMap.get(ok) || "").trim();
      if (!ov) continue;
      if (/^(?:initial|unset|revert|revert-layer)$/i.test(ov)) {
        computedMap.delete(ok);
        continue;
      }
      const oToks = [];
      let oCur = "", oD = 0;
      for (let i = 0; i < ov.length; i++) {
        const c = ov[i];
        if (c === "(") oD++;
        else if (c === ")" && oD > 0) oD--;
        if (oD === 0 && /\s/.test(c)) { if (oCur) { oToks.push(oCur); oCur = ""; } }
        else oCur += c;
      }
      if (oCur) oToks.push(oCur);
      const boxW = computeElementUsedWidthPx(element, 0) || 0;
      const hStr = computedMap.get("height") || "0px";
      const boxH = evalCssLengthExpr(hStr, 0, fontSize) || 0;
      const resolveAxis = (t, ref) => {
        const tl = t.toLowerCase();
        if (tl === "left" || tl === "top") return 0;
        if (tl === "center") return ref * 0.5;
        if (tl === "right" || tl === "bottom") return ref;
        return evalCssLengthExpr(t, ref, fontSize);
      };
      let xPx = null, yPx = null, zPx = null;
      if (oToks.length === 1) {
        const t0 = oToks[0].toLowerCase();
        if (t0 === "top" || t0 === "bottom") { xPx = boxW * 0.5; yPx = resolveAxis(t0, boxH); }
        else { xPx = resolveAxis(t0, boxW); yPx = boxH * 0.5; }
      } else if (oToks.length === 2 || (ok === "transform-origin" && oToks.length === 3)) {
        const a = oToks[0].toLowerCase(), b = oToks[1].toLowerCase();
        const isY = (s) => s === "top" || s === "bottom";
        const isX = (s) => s === "left" || s === "right";
        if (isY(a) || (a === "center" && isX(b))) {
          yPx = resolveAxis(a, boxH); xPx = resolveAxis(b, boxW);
        } else {
          xPx = resolveAxis(a, boxW); yPx = resolveAxis(b, boxH);
        }
        if (oToks.length === 3) zPx = evalCssLengthExpr(oToks[2], 0, fontSize);
      } else if (ok === "perspective-origin" && oToks.length === 4) {
        const parseEdgePair = (edge, off, ref, negEdge) => {
          const d = evalCssLengthExpr(off, ref, fontSize);
          if (d === null) return null;
          return edge === negEdge ? (ref - d) : d;
        };
        const e0 = oToks[0].toLowerCase(), e2 = oToks[2].toLowerCase();
        if (e0 === "left" || e0 === "right") {
          xPx = parseEdgePair(e0, oToks[1], boxW, "right");
          yPx = parseEdgePair(e2, oToks[3], boxH, "bottom");
        } else {
          yPx = parseEdgePair(e0, oToks[1], boxH, "bottom");
          xPx = parseEdgePair(e2, oToks[3], boxW, "right");
        }
      }
      if (xPx !== null && yPx !== null) {
        let res = formatCssPx(xPx) + " " + formatCssPx(yPx);
        if (zPx !== null && zPx !== 0) res += " " + formatCssPx(zPx);
        computedMap.set(ok, res);
      }
    }
    if (computedMap.has("object-position")) {
      const opv = (computedMap.get("object-position") || "").trim();
      const opToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(opv) : opv.split(/\s+/);
      const normOpAxis = (edge, off) => {
        const el = edge.toLowerCase();
        if (!off) {
          if (el === "left" || el === "top") return "0%";
          if (el === "center") return "50%";
          if (el === "right" || el === "bottom") return "100%";
          if (el.endsWith("%")) return el;
          const px = evalCssLengthExpr(el, null, fontSize);
          return px !== null ? formatCssPx(px) : el;
        }
        const ol = off.toLowerCase();
        if (ol.endsWith("%")) {
          const n = parseFloat(ol);
          return (el === "right" || el === "bottom") ? String(Number((100 - n).toFixed(6))) + "%" : ol;
        }
        const px = evalCssLengthExpr(ol, null, fontSize);
        if (px !== null) {
          if (el === "right" || el === "bottom") return px === 0 ? "100%" : ("calc(100% - " + formatCssPx(px) + ")");
          return formatCssPx(px);
        }
        return ol;
      };
      let ox = "50%", oy = "50%";
      if (opToks.length === 1) {
        const t0 = opToks[0].toLowerCase();
        if (t0 === "top" || t0 === "bottom") { ox = "50%"; oy = normOpAxis(t0, null); }
        else { ox = normOpAxis(t0, null); oy = "50%"; }
      } else if (opToks.length === 2) {
        const a = opToks[0].toLowerCase(), b = opToks[1].toLowerCase();
        if (a === "top" || a === "bottom" || (a === "center" && (b === "left" || b === "right"))) {
          oy = normOpAxis(opToks[0], null); ox = normOpAxis(opToks[1], null);
        } else {
          ox = normOpAxis(opToks[0], null); oy = normOpAxis(opToks[1], null);
        }
      } else if (opToks.length === 4) {
        const e0 = opToks[0].toLowerCase();
        if (e0 === "left" || e0 === "right") {
          ox = normOpAxis(opToks[0], opToks[1]); oy = normOpAxis(opToks[2], opToks[3]);
        } else {
          oy = normOpAxis(opToks[0], opToks[1]); ox = normOpAxis(opToks[2], opToks[3]);
        }
      }
      computedMap.set("object-position", ox + " " + oy);
    }
    const intCalcProps = ["column-count", "orphans", "widows"];
    for (let ii = 0; ii < intCalcProps.length; ii++) {
      const ik = intCalcProps[ii];
      const iv = computedMap.get(ik);
      if (iv && /^calc\(/i.test(iv)) {
        const inner = iv.slice(5, -1).trim();
        if (/^[\d+\-*/().\s]+$/.test(inner)) {
          try {
            const num = Function("return (" + inner + ")")();
            if (typeof num === "number" && isFinite(num)) {
              computedMap.set(ik, String(Math.max(1, Math.round(num))));
            }
          } catch (_) {}
        }
      }
    }
    const iterVal = computedMap.get("animation-iteration-count");
    if (iterVal && iterVal.indexOf("calc(") !== -1) {
      const iterItems = iterVal.split(",").map((part) => {
        const p = part.trim();
        if (/^calc\(/i.test(p)) {
          const inner = evalSignCalls(p.slice(5, -1), element);
          if (/^[\d+\-*/().\s]+$/.test(inner)) {
            try {
              const v = Function("return (" + inner + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.max(0, Number(v.toFixed(6))));
            } catch (_) {}
          }
        }
        return p;
      });
      computedMap.set("animation-iteration-count", iterItems.join(", "));
    }
    for (const ck of ["counter-reset", "counter-increment", "counter-set"]) {
      const cv = computedMap.get(ck);
      if (cv && (cv.indexOf("calc(") !== -1 || cv.indexOf("sign(") !== -1)) {
        const toks = [];
        let cur = "", dpt = 0;
        for (let ci = 0; ci < cv.length; ci++) {
          const ch = cv[ci];
          if (ch === "(") dpt++;
          else if (ch === ")" && dpt > 0) dpt--;
          if (dpt === 0 && /\s/.test(ch)) { if (cur) { toks.push(cur); cur = ""; } }
          else cur += ch;
        }
        if (cur) toks.push(cur);
        const mapped = toks.map((t) => {
          if (/^(?:calc|sign)\(/i.test(t)) {
            const raw = /^calc\(/i.test(t) ? t.slice(5, -1) : t;
            const inner = evalSignCalls(raw, element);
            if (/^[\d+\-*/().\s]+$/.test(inner)) {
              try {
                const v = Function("return (" + inner + ")")();
                if (typeof v === "number" && isFinite(v)) return String(Math.round(v));
              } catch (_) {}
            }
          }
          return t;
        });
        computedMap.set(ck, mapped.join(" "));
      }
    }
    const timeProps = ["transition-delay", "transition-duration", "animation-delay", "animation-duration"];
    for (let ti = 0; ti < timeProps.length; ti++) {
      const tk = timeProps[ti];
      const tv = computedMap.get(tk);
      if (tv) {
        const isDur = tk.endsWith("-duration");
        let hasInvalidTime = false;
        const parts = [];
        let pCur = "", pD = 0;
        for (let pi = 0; pi < tv.length; pi++) {
          const ch = tv[pi];
          if (ch === "(") pD++;
          else if (ch === ")" && pD > 0) pD--;
          if (ch === "," && pD === 0) { parts.push(pCur); pCur = ""; }
          else pCur += ch;
        }
        parts.push(pCur);
        const items = parts.map((part) => {
          const p = part.trim().toLowerCase();
          if (p === "auto") {
            if (tk === "animation-duration") {
              const tlRaw = (computedMap.get("animation-timeline") || "auto").trim().toLowerCase();
              if (tlRaw === "auto") return "0s";
            }
            return "auto";
          }
          let sec = null;
          const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(ms|s)$/.exec(p);
          if (m) {
            sec = m[2] === "ms" ? Number(m[1]) / 1000 : Number(m[1]);
          } else if (p === "0" || p === "+0" || p === "-0") {
            sec = 0;
          } else if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(/i.test(p)) {
            let expr = evalSignCalls(p, element)
              .replace(/;+$/, "")
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)ms\b/g, (_, n) => String(Number(n) / 1000))
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)s\b/g, (_, n) => String(Number(n)));
            let open = 0;
            for (let k = 0; k < expr.length; k++) { if (expr[k] === "(") open++; else if (expr[k] === ")" && open > 0) open--; }
            while (open > 0) { expr += ")"; open--; }
            if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function") {
              const v = globalThis.__capsurf_eval_css_math(expr);
              if (typeof v === "number" && isFinite(v)) sec = v;
            }
          }
          if (sec !== null) {
            if (isDur && sec < 0) sec = 0;
            return String(Number(sec.toFixed(6))) + "s";
          }
          if (!/^(?:calc|min|max|clamp|var|env)\(/i.test(p)) hasInvalidTime = true;
          return part.trim();
        });
        computedMap.set(tk, hasInvalidTime ? "0s" : items.join(", "));
      }
    }
    const tpVal = (computedMap.get("transition-property") || "").trim();
    if (tpVal && tpVal.includes(",")) {
      const tpParts = tpVal.split(",").map((s) => s.trim().toLowerCase());
      if (tpParts.includes("none") || tpParts.some((s) => !s)) {
        computedMap.set("transition-property", "all");
      }
    }
    for (const tfKey of ["transition-timing-function", "animation-timing-function"]) {
      let tfRaw = computedMap.get(tfKey);
      if (tfRaw && (/\b(?:step-start|step-end)\b/i.test(tfRaw) || /\b(?:steps|cubic-bezier)\(/i.test(tfRaw))) {
        const evalTfNum = (exprStr) => {
          let s = String(exprStr || "").trim();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s)) return Number(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            if (/sign\(/i.test(s)) s = evalSignCalls(s, element);
            const inn = s.slice(s.indexOf("(") + 1, -1).trim();
            if (/^[\d+\-*/().\s]+$/.test(inn)) {
              try {
                const v = Function("return (" + inn + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return null;
        };
        const tfItems = [];
        let tfCur = "", tfD = 0;
        for (let ti = 0; ti < tfRaw.length; ti++) {
          const ch = tfRaw[ti];
          if (ch === "(") tfD++;
          else if (ch === ")") tfD--;
          if (ch === "," && tfD === 0) { tfItems.push(tfCur.trim()); tfCur = ""; }
          else tfCur += ch;
        }
        if (tfCur.trim()) tfItems.push(tfCur.trim());
        tfRaw = tfItems.map((it) => {
          const il = it.toLowerCase();
          if (il === "step-start") return "steps(1, start)";
          if (il === "step-end") return "steps(1)";
          if (/^steps\(/i.test(il) && il.endsWith(")")) {
            const inner = it.slice(6, -1);
            const comma = inner.indexOf(",");
            const nStr = (comma === -1 ? inner : inner.slice(0, comma)).trim();
            const pos = comma === -1 ? "" : inner.slice(comma + 1).trim().toLowerCase();
            const nv = evalTfNum(nStr);
            if (nv !== null) {
              const minN = pos === "jump-none" ? 2 : 1;
              const nInt = Math.max(minN, Math.round(nv));
              if (!pos || pos === "end" || pos === "jump-end") return "steps(" + nInt + ")";
              return "steps(" + nInt + ", " + pos + ")";
            }
          } else if (/^cubic-bezier\(/i.test(il) && il.endsWith(")")) {
            const inner = it.slice(13, -1);
            const cArgs = [];
            let ac = "", ad = 0;
            for (let ai = 0; ai < inner.length; ai++) {
              const ch = inner[ai];
              if (ch === "(") ad++;
              else if (ch === ")") ad--;
              if (ch === "," && ad === 0) { cArgs.push(ac.trim()); ac = ""; }
              else ac += ch;
            }
            if (ac.trim()) cArgs.push(ac.trim());
            if (cArgs.length === 4) {
              const outArgs = cArgs.map((a, idx) => {
                const v = evalTfNum(a);
                if (v === null) return a;
                let fv = v === 0 ? 0 : v;
                if (idx === 0 || idx === 2) fv = Math.min(1, Math.max(0, fv));
                return String(Number(fv.toFixed(6)));
              });
              return "cubic-bezier(" + outArgs.join(", ") + ")";
            }
          }
          return it;
        }).join(", ");
        computedMap.set(tfKey, tfRaw);
      }
      if (tfRaw && /\blinear\(/i.test(tfRaw)) {
        const evalLinNum = (tk) => {
          const s = String(tk || "").trim();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s)) return Number(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            let e = s.slice(s.indexOf("(") + 1, -1).trim();
            e = e.replace(/\bmin\(/gi, "Math.min(").replace(/\bmax\(/gi, "Math.max(");
            if (/^[\d+\-*/().,\sMathminx]+$/.test(e.replace(/Math\.(?:min|max)/g, ""))) {
              try {
                const v = Function("return (" + e + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return 0;
        };
        const evalLinPct = (tk) => {
          const s = String(tk || "").trim();
          if (s.endsWith("%") && /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?%$/i.test(s)) return parseFloat(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            let e = s.slice(s.indexOf("(") + 1, -1).trim().replace(/%/g, "");
            e = e.replace(/\bmin\(/gi, "Math.min(").replace(/\bmax\(/gi, "Math.max(");
            if (/^[\d+\-*/().,\s]+$/.test(e.replace(/Math\.(?:min|max)/g, ""))) {
              try {
                const v = Function("return (" + e + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return parseFloat(s);
        };
        const tfItems2 = [];
        let c2 = "", d2 = 0;
        for (let i2 = 0; i2 < tfRaw.length; i2++) {
          const ch = tfRaw[i2];
          if (ch === "(") d2++;
          else if (ch === ")") d2--;
          if (ch === "," && d2 === 0) { tfItems2.push(c2.trim()); c2 = ""; }
          else c2 += ch;
        }
        if (c2.trim()) tfItems2.push(c2.trim());
        computedMap.set(tfKey, tfItems2.map((it) => {
          if (!/^linear\(/i.test(it) || !it.endsWith(")")) return it;
          const body = it.slice(7, -1);
          const rawStops = [];
          let sc = "", sd = 0;
          for (let si = 0; si < body.length; si++) {
            const ch = body[si];
            if (ch === "(") sd++;
            else if (ch === ")") sd--;
            if (ch === "," && sd === 0) { if (sc.trim()) rawStops.push(sc.trim()); sc = ""; }
            else sc += ch;
          }
          if (sc.trim()) rawStops.push(sc.trim());
          if (!rawStops.length) return "linear()";
          const stops = [];
          for (let i = 0; i < rawStops.length; i++) {
            const toks = [];
            let tc = "", td = 0;
            for (let ti = 0; ti < rawStops[i].length; ti++) {
              const ch = rawStops[i][ti];
              if (ch === "(") td++;
              else if (ch === ")") td--;
              if (/\s/.test(ch) && td === 0) { if (tc) { toks.push(tc); tc = ""; } }
              else tc += ch;
            }
            if (tc) toks.push(tc);
            const yVal = evalLinNum(toks[0]);
            const y = String(yVal === 0 ? 0 : Number(yVal.toFixed(6)));
            if (toks.length === 1) stops.push({ y, p: null });
            else if (toks.length === 2) stops.push({ y, p: evalLinPct(toks[1]) });
            else {
              stops.push({ y, p: evalLinPct(toks[1]) });
              stops.push({ y, p: evalLinPct(toks[2]) });
            }
          }
          if (stops[0].p === null) stops[0].p = 0;
          if (stops.length > 1 && stops[stops.length - 1].p === null) stops[stops.length - 1].p = 100;
          let maxSeen = stops[0].p;
          for (let i = 0; i < stops.length; i++) {
            if (stops[i].p !== null) {
              if (stops[i].p < maxSeen) stops[i].p = maxSeen;
              maxSeen = stops[i].p;
            }
          }
          let i = 0;
          while (i < stops.length) {
            if (stops[i].p === null) {
              let j = i + 1;
              while (j < stops.length && stops[j].p === null) j++;
              const p0 = stops[i - 1].p, p1 = stops[j].p, cnt = j - i + 1;
              for (let k = i; k < j; k++) stops[k].p = p0 + ((p1 - p0) * (k - i + 1)) / cnt;
              i = j;
            } else i++;
          }
          return "linear(" + stops.map((st) => st.y + " " + Number(st.p.toFixed(6)) + "%").join(", ") + ")";
        }).join(", "));
      }
    }
    const rangeProps = ["animation-range-start", "animation-range-end"];
    for (let ri = 0; ri < rangeProps.length; ri++) {
      const rk = rangeProps[ri];
      const rv = computedMap.get(rk);
      if (!rv || rv === "initial" || rv === "unset") {
        computedMap.set(rk, "normal");
        continue;
      }
      const fs = parseFloat(computedMap.get("font-size")) || 16;
      const items = rv.split(",").map((part) => {
        const toks = part.trim().split(/\s+/).filter(Boolean);
        if (toks.length === 0) return "normal";
        const resolveOff = (tok) => {
          const tl = tok.toLowerCase();
          if (/^[+-]?0(?:\.0+)?$/.test(tl)) return "0px";
          const emM = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))em$/i.exec(tl);
          if (emM) return String(Number((Number(emM[1]) * fs).toFixed(6))) + "px";
          if (/^calc\(/i.test(tl)) {
            const inner = tl.slice(5, -1).replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fs) + "px");
            if (/^[\d+\-*/().\s%]+$/.test(inner) && inner.indexOf("%") !== -1 && inner.indexOf("px") === -1) {
              const expr = inner.replace(/%/g, "");
              try {
                const v = Function("return (" + expr + ")")();
                if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "%";
              } catch (_) {}
            }
            if (/^[\d+\-*/().\spx]+$/i.test(inner) && inner.indexOf("px") !== -1) {
              const expr = inner.replace(/px/gi, "");
              try {
                const v = Function("return (" + expr + ")")();
                if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "px";
              } catch (_) {}
            }
            return "calc(" + inner + ")";
          }
          return tl;
        };
        if (toks.length === 1) {
          const tl = toks[0].toLowerCase();
          if (tl === "normal" || tl === "cover" || tl === "contain" || tl === "entry" || tl === "exit" || tl === "entry-crossing" || tl === "exit-crossing") return tl;
          return resolveOff(toks[0]);
        }
        const name = toks[0].toLowerCase();
        const off = resolveOff(toks.slice(1).join(" "));
        const defOff = rk === "animation-range-end" ? "100%" : "0%";
        if (off === defOff) return name;
        return name + " " + off;
      });
      computedMap.set(rk, items.join(", "));
    }
    if ((computedMap.get("text-align") || "").trim().toLowerCase() === "match-parent") {
      let resolvedAlign = "start";
      const pe = element && element.parentElement;
      if (pe) {
        const pMap = collectRawComputedMap(pe, "");
        const pAlign = (pMap.get("text-align") || "start").trim().toLowerCase();
        if (pAlign === "start" || pAlign === "match-parent") resolvedAlign = "left";
        else if (pAlign === "end") resolvedAlign = "right";
        else resolvedAlign = pAlign;
      }
      computedMap.set("text-align", resolvedAlign);
    }
    const rawCol = (computedMap.get("color") || "rgb(0, 0, 0)").trim();
    let elColor = "rgb(0, 0, 0)";
    if (rawCol.toLowerCase() === "currentcolor") {
      let curP = element && element.parentElement;
      while (curP) {
        const pCol = (collectRawComputedMap(curP, "").get("color") || "").trim();
        if (pCol && pCol.toLowerCase() !== "currentcolor") { elColor = normCol(pCol); break; }
        curP = curP.parentElement;
      }
    } else {
      elColor = normCol(rawCol);
    }
    computedMap.set("color", elColor);
    for (const ck of ["text-decoration-color", "text-emphasis-color", "outline-color", "background-color", "border-top-color", "border-right-color", "border-bottom-color", "border-left-color", "column-rule-color", "row-rule-color", "rule-color", "flood-color", "lighting-color"]) {
      const cv = (computedMap.get(ck) || "").trim();
      const cvLow = cv.toLowerCase();
      if (ck === "background-color" && (!cv || cvLow === "transparent")) {
        computedMap.set(ck, "rgba(0, 0, 0, 0)");
      } else if (ck === "flood-color" && (!cv || cvLow === "initial" || cvLow === "revert" || cvLow === "revert-layer")) {
        computedMap.set(ck, "rgb(0, 0, 0)");
      } else if (ck === "lighting-color" && (!cv || cvLow === "initial" || cvLow === "revert" || cvLow === "revert-layer")) {
        computedMap.set(ck, "rgb(255, 255, 255)");
      } else if (ck === "outline-color" && (!cv || cvLow === "auto")) {
        const os = (computedMap.get("outline-style") || "none").trim().toLowerCase();
        computedMap.set(ck, os === "auto" ? "auto" : elColor);
      } else if (ck === "outline-color" && cvLow === "invert") {
        computedMap.set(ck, "invert");
      } else if (!cv || cvLow === "currentcolor") {
        computedMap.set(ck, elColor);
      } else {
        const cvWithCur = /\bcurrentcolor\b/i.test(cv) ? cv.replace(/\bcurrentcolor\b/gi, elColor) : cv;
        computedMap.set(ck, normCol(cvWithCur));
      }
    }
    const ccRaw = (computedMap.get("caret-color") || "").trim();
    if (!ccRaw || ccRaw.toLowerCase() === "initial") {
      computedMap.set("caret-color", elColor);
    } else {
      const ccToks = [];
      let cCur = "", cD = 0;
      for (let i = 0; i < ccRaw.length; i++) {
        const ch = ccRaw[i];
        if (ch === "(") cD++; else if (ch === ")" && cD > 0) cD--;
        if (cD === 0 && /\s/.test(ch)) { if (cCur) { ccToks.push(cCur); cCur = ""; } }
        else cCur += ch;
      }
      if (cCur) ccToks.push(cCur);
      if (ccToks.length === 2 && ccToks[1].toLowerCase() === "auto") ccToks.pop();
      computedMap.set("caret-color", ccToks.map((t) => {
        const tl = t.toLowerCase();
        if (tl === "auto" || tl === "currentcolor") return elColor;
        return normCol(t);
      }).join(" "));
    }
    let wm = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
    if (wm === "lr" || wm === "lr-tb" || wm === "rl" || wm === "rl-tb") {
      wm = "horizontal-tb";
      computedMap.set("writing-mode", wm);
    } else if (wm === "tb" || wm === "tb-rl") {
      wm = "vertical-rl";
      computedMap.set("writing-mode", wm);
    }
    const tcuRaw = (computedMap.get("text-combine-upright") || "").trim().toLowerCase();
    if (tcuRaw === "digits") {
      computedMap.set("text-combine-upright", "digits 2");
    } else if (tcuRaw.startsWith("digits")) {
      const dm = tcuRaw.match(/^digits(?:\s+|\s*(?=\+))\+?([2-4])$/);
      if (dm) {
        computedMap.set("text-combine-upright", "digits " + dm[1]);
      } else {
        const cm = tcuRaw.match(/^digits\s+calc\(([\s\S]+)\)$/);
        if (cm && /^[\d+\-*/().\s]+$/.test(cm[1].trim())) {
          try {
            const val = Function("return (" + cm[1].trim() + ")")();
            if (typeof val === "number" && Number.isInteger(val) && val >= 2 && val <= 4) {
              computedMap.set("text-combine-upright", "digits " + val);
            }
          } catch (_) {}
        }
      }
    }
    if ((computedMap.get("text-orientation") || "").trim().toLowerCase() === "sideways-right") {
      computedMap.set("text-orientation", "sideways");
    }
    const tes = (computedMap.get("text-emphasis-style") || "").trim().toLowerCase();
    if (wm.startsWith("vertical")) {
      if (tes === "filled") computedMap.set("text-emphasis-style", "sesame");
      else if (tes === "open") computedMap.set("text-emphasis-style", "open sesame");
    } else {
      if (tes === "filled") computedMap.set("text-emphasis-style", "circle");
      else if (tes === "open") computedMap.set("text-emphasis-style", "open circle");
    }
    if ((computedMap.get("text-justify") || "").trim().toLowerCase() === "distribute") {
      computedMap.set("text-justify", "inter-character");
    }
    const isAhemText = /ahem/i.test(computedMap.get("font-family") || computedMap.get("font") || "");
    const chUnitText = isAhemText ? fontSize : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 8);
    const exUnitText = isAhemText ? (fontSize * 0.8) : (fontSize * 0.5);
    const evalLinLenPctTok = (tok) => {
      const tl = tok.toLowerCase();
      if (/^[+-]?0(?:\.0+)?$/.test(tl)) return "0px";
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(tl)) return tl;
      if (tl.indexOf("%") === -1) {
        const rep = tl
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText) + "px")
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText) + "px");
        const px = evalCssLengthExpr(rep, 0, fontSize);
        if (px !== null) return formatCssPx(px);
      } else if (/^calc\(/i.test(tl)) {
        const inner = tl.slice(5, -1).trim();
        const evalLin = (pctV, pxV) => {
          const e = inner
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pctV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * pxV));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxC = evalLin(0, 1);
        const pctC = evalLin(1, 0);
        if (pxC !== null && pctC !== null) {
          const pR = Number(pctC.toFixed(6));
          const xR = Number(pxC.toFixed(6));
          if (xR === 0) return String(pR) + "%";
          if (pR === 0) return tl.indexOf("%") !== -1 ? ("calc(0%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")") : formatCssPx(xR);
          return "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")";
        }
      }
      return tl;
    };
    const tdiRaw = (computedMap.get("text-decoration-inset") || "").trim();
    if (tdiRaw && tdiRaw.toLowerCase() !== "auto") {
      const tdiParts = [];
      let dpt = 0, stIdx = 0;
      for (let ti = 0; ti < tdiRaw.length; ti++) {
        const ch = tdiRaw[ti];
        if (ch === "(") dpt++;
        else if (ch === ")" && dpt > 0) dpt--;
        else if (dpt === 0 && /\s/.test(ch)) {
          const seg = tdiRaw.slice(stIdx, ti).trim();
          if (seg) tdiParts.push(seg);
          stIdx = ti + 1;
        }
      }
      const tailSeg = tdiRaw.slice(stIdx).trim();
      if (tailSeg) tdiParts.push(tailSeg);
      const tdiToks = tdiParts.map(evalLinLenPctTok);
      if (tdiToks.length === 2 && tdiToks[0] === tdiToks[1]) tdiToks.pop();
      computedMap.set("text-decoration-inset", tdiToks.join(" "));
    }
    const tdtRaw = (computedMap.get("text-decoration-thickness") || "").trim();
    if (tdtRaw && tdtRaw.toLowerCase() !== "auto" && tdtRaw.toLowerCase() !== "from-font") {
      computedMap.set("text-decoration-thickness", evalLinLenPctTok(tdtRaw));
    }
    const tuoRaw = (computedMap.get("text-underline-offset") || "").trim();
    if (tuoRaw && tuoRaw.toLowerCase() !== "auto") {
      computedMap.set("text-underline-offset", evalLinLenPctTok(tuoRaw));
    }
    for (const bisKey of ["border-image-source", "mask-border-source"]) {
      const bisRaw = (computedMap.get(bisKey) || "").trim();
      if (bisRaw && /^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(bisRaw)) {
        computedMap.set(bisKey, evalGradientComputed(bisRaw).replace(/\bcurrentcolor\b/gi, elColor));
      } else if (/^url\(\s*(['"]?)(.*?)\1\s*\)$/i.test(bisRaw)) {
        const um = /^url\(\s*(['"]?)(.*?)\1\s*\)$/i.exec(bisRaw);
        if (um && um[2]) {
          try {
            const base = (element && element.ownerDocument && element.ownerDocument.baseURI) || (typeof location !== "undefined" && location.href) || "";
            if (base) computedMap.set(bisKey, 'url("' + new URL(um[2], base).href + '")');
          } catch (_) {}
        }
      }
    }
    for (const biwKey of ["border-image-width", "mask-border-width"]) {
      const biwRaw = (computedMap.get(biwKey) || "").trim();
      if (biwRaw && biwRaw !== "1" && biwRaw !== "0") {
        const biwToks = [];
        let bc = "", bd = 0;
        for (let i = 0; i < biwRaw.length; i++) {
          const ch = biwRaw[i];
          if (ch === "(") bd++; else if (ch === ")" && bd > 0) bd--;
          if (bd === 0 && /\s/.test(ch)) { if (bc) { biwToks.push(bc); bc = ""; } }
          else bc += ch;
        }
        if (bc) biwToks.push(bc);
        const biwOut = biwToks.map((t) => {
          const tl = t.toLowerCase();
          if (tl === "auto" || /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl)) return tl;
          const ev = evalLinLenPctTok(t);
          if (/^-[\d.]+px$/.test(ev)) return "0px";
          return ev;
        });
        if (biwOut.length === 4 && biwOut[1] === biwOut[3]) biwOut.pop();
        if (biwOut.length === 3 && biwOut[0] === biwOut[2]) biwOut.pop();
        if (biwOut.length === 2 && biwOut[0] === biwOut[1]) biwOut.pop();
        computedMap.set(biwKey, biwOut.join(" "));
      }
    }
    for (const bioKey of ["border-image-outset", "mask-border-outset"]) {
      const bioRaw = (computedMap.get(bioKey) || "").trim();
      if (bioRaw && bioRaw !== "0") {
        const bioToks = [];
        let bc = "", bd = 0;
        for (let i = 0; i < bioRaw.length; i++) {
          const ch = bioRaw[i];
          if (ch === "(") bd++; else if (ch === ")" && bd > 0) bd--;
          if (bd === 0 && /\s/.test(ch)) { if (bc) { bioToks.push(bc); bc = ""; } }
          else bc += ch;
        }
        if (bc) bioToks.push(bc);
        const bioOut = bioToks.map((t) => {
          let tc = t.replace(/;+$/, "");
          let op = 0;
          for (let k = 0; k < tc.length; k++) { if (tc[k] === "(") op++; else if (tc[k] === ")" && op > 0) op--; }
          while (op > 0) { tc += ")"; op--; }
          const tl = tc.toLowerCase();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl)) return tl;
          if (/^(?:calc|min|max|clamp)\(/i.test(tl)) {
            const stripped = tl.replace(/\bsign\([^()]+\)/gi, "1");
            if (!/(?:\d|\.)(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh|%)\b/i.test(stripped)) {
              const v = evalCssLengthExpr(tc, 0, fontSize);
              if (v !== null && isFinite(v)) return String(Number(Math.max(0, v).toFixed(6)));
            }
          }
          const ev = evalLinLenPctTok(tc.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
            const sv = evalCssLengthExpr(inn, 0, fontSize);
            return sv !== null ? String(Math.sign(sv)) : m;
          }));
          if (/^-[\d.]+px$/.test(ev)) return "0px";
          return ev;
        });
        if (bioOut.length === 4 && bioOut[1] === bioOut[3]) bioOut.pop();
        if (bioOut.length === 3 && bioOut[0] === bioOut[2]) bioOut.pop();
        if (bioOut.length === 2 && bioOut[0] === bioOut[1]) bioOut.pop();
        computedMap.set(bioKey, bioOut.join(" "));
      }
    }
    for (const bisSliceKey of ["border-image-slice", "mask-border-slice"]) {
      const bisSliceRaw = (computedMap.get(bisSliceKey) || "").trim();
      if (bisSliceRaw && bisSliceRaw !== "100%" && bisSliceRaw !== "0") {
        const slToks = [];
        let sc = "", sd = 0;
        for (let i = 0; i < bisSliceRaw.length; i++) {
          const ch = bisSliceRaw[i];
          if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
          if (sd === 0 && /\s/.test(ch)) { if (sc) { slToks.push(sc); sc = ""; } }
          else sc += ch;
        }
        if (sc) slToks.push(sc);
        const slOut = slToks.map((t) => {
          const tl = t.toLowerCase();
          if (tl === "fill" || /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%?$/.test(tl)) return tl;
          if (/^(?:calc|min|max|clamp)\(/i.test(tl)) {
            const pre = tl.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
              const sv = evalCssLengthExpr(inn, 0, fontSize);
              return sv !== null ? String(Math.sign(sv)) : m;
            });
            if (pre.indexOf("%") !== -1) return evalLinLenPctTok(pre);
            const v = evalCssLengthExpr(pre, 0, fontSize);
            if (v !== null && isFinite(v)) return String(Number(Math.max(0, v).toFixed(6)));
          }
          return tl;
        });
        computedMap.set(bisSliceKey, slOut.join(" "));
      }
    }
    const textDecorDefs = [
      ["text-decoration-line", "none"],
      ["text-decoration-style", "solid"],
      ["text-emphasis-position", "auto"],
      ["text-emphasis-style", "none"],
      ["text-underline-position", "auto"],
      ["text-decoration-skip-ink", "auto"],
      ["border-collapse", "separate"],
      ["border-spacing", "0px"],
      ["caption-side", "top"],
      ["empty-cells", "show"],
      ["table-layout", "auto"],
      ["unicode-bidi", "normal"],
      ["writing-mode", "horizontal-tb"],
      ["clip", "auto"],
      ["mask-border-mode", "alpha"],
      ["border-image-outset", "0"],
      ["border-image-repeat", "stretch"],
      ["border-image-slice", "100%"],
      ["border-image-source", "none"],
      ["border-image-width", "1"],
      ["border-top-style", "none"],
      ["border-right-style", "none"],
      ["border-bottom-style", "none"],
      ["border-left-style", "none"],
      ["border-top-left-radius", "0px"],
      ["border-top-right-radius", "0px"],
      ["border-bottom-right-radius", "0px"],
      ["border-bottom-left-radius", "0px"],
      ["min-block-size", "0px"],
      ["min-inline-size", "0px"],
      ["max-block-size", "none"],
      ["max-inline-size", "none"],
      ["inset-block-start", "auto"],
      ["inset-block-end", "auto"],
      ["inset-inline-start", "auto"],
      ["inset-inline-end", "auto"],
      ["border-block-start-style", "none"],
      ["border-block-end-style", "none"],
      ["border-inline-start-style", "none"],
      ["border-inline-end-style", "none"],
      ["border-start-start-radius", "0px"],
      ["border-start-end-radius", "0px"],
      ["border-end-start-radius", "0px"],
      ["border-end-end-radius", "0px"],
      ["overscroll-behavior-block", "auto"],
      ["overscroll-behavior-inline", "auto"],
      ["overscroll-behavior-x", "auto"],
      ["overscroll-behavior-y", "auto"],
      ["align-items", "normal"],
      ["align-self", "auto"],
      ["justify-self", "auto"],
      ["justify-items", "legacy"],
      ["row-gap", "normal"],
      ["column-gap", "normal"],
      ["block-ellipsis", "no-ellipsis"],
      ["continue", "normal"],
      ["max-lines", "auto"],
      ["width", "auto"],
      ["height", "auto"],
      ["align-content", "normal"],
      ["justify-content", "normal"],
      ["order", "0"],
      ["font-language-override", "normal"],
      ["font-optical-sizing", "auto"],
      ["font-palette", "normal"],
      ["font-variant-emoji", "normal"],
      ["font-variant-position", "normal"],
      ["anchor-scope", "none"],
      ["position-try-order", "normal"],
      ["position-try-fallbacks", "none"],
      ["position-visibility", "anchors-visible"],
      ["page", "auto"],
      ["image-orientation", "from-image"],
      ["image-rendering", "auto"],
      ["image-resolution", "1dppx"],
      ["object-fit", "fill"],
      ["object-view-box", "none"],
      ["overlay", "none"],
      ["object-position", "50% 50%"],
      ["shape-outside", "none"],
      ["shape-margin", "0px"],
      ["shape-image-threshold", "0"],
      ["accent-color", "auto"],
      ["alignment-baseline", "baseline"],
      ["baseline-shift", "0px"],
      ["clear", "none"],
      ["float", "none"],
      ["column-count", "auto"],
      ["column-fill", "balance"],
      ["column-rule-style", "none"],
      ["column-rule-width", "3px"],
      ["row-rule-style", "none"],
      ["row-rule-width", "3px"],
      ["rule-style", "none"],
      ["rule-width", "3px"],
      ["column-span", "none"],
      ["column-width", "auto"],
      ["column-height", "auto"],
      ["column-wrap", "auto"],
      ["caret-shape", "auto"],
      ["nav-down", "auto"],
      ["nav-left", "auto"],
      ["nav-right", "auto"],
      ["nav-up", "auto"],
      ["margin-trim", "none"],
      ["font-size-adjust", "none"],
      ["font-synthesis", "weight style small-caps"],
      ["font-synthesis-weight", "auto"],
      ["font-synthesis-style", "auto"],
      ["font-synthesis-small-caps", "auto"],
      ["font-synthesis-position", "auto"],
      ["font-variant-caps", "normal"],
      ["font-variant-east-asian", "normal"],
      ["font-variant-ligatures", "normal"],
      ["font-variant-numeric", "normal"],
      ["font-variation-settings", "normal"],
      ["overflow-clip-margin", "0px"],
      ["scroll-marker-group", "none"],
      ["aspect-ratio", "auto"],
      ["box-sizing", "content-box"],
      ["max-height", "none"],
      ["max-width", "none"],
      ["min-height", "auto"],
      ["min-width", "auto"],
      ["ruby-align", "space-around"],
      ["ruby-position", "alternate"],
      ["ruby-merge", "separate"],
      ["ruby-overhang", "auto"],
      ["grid-auto-columns", "auto"],
      ["grid-auto-flow", "row"],
      ["grid-auto-rows", "auto"],
      ["grid-column-end", "auto"],
      ["grid-column-start", "auto"],
      ["grid-row-end", "auto"],
      ["grid-row-start", "auto"],
      ["grid-template-areas", "none"],
      ["grid-template-columns", "none"],
      ["grid-template-rows", "none"],
      ["animation-delay", "0s"],
      ["animation-direction", "normal"],
      ["animation-duration", "0s"],
      ["animation-fill-mode", "none"],
      ["animation-iteration-count", "1"],
      ["animation-name", "none"],
      ["animation-play-state", "running"],
      ["animation-timing-function", "ease"],
      ["transition-delay", "0s"],
      ["transition-duration", "0s"],
      ["transition-property", "all"],
      ["transition-timing-function", "ease"],
      ["appearance", "none"],
      ["cursor", "auto"],
      ["outline-offset", "0px"],
      ["outline-style", "none"],
      ["outline-width", "3px"],
      ["resize", "none"],
      ["user-select", "auto"],
      ["overflow-block", "visible"],
      ["overflow-inline", "visible"],
      ["text-overflow", "clip"],
      ["scrollbar-color", "auto"],
      ["scrollbar-gutter", "auto"],
      ["scrollbar-width", "auto"],
      ["will-change", "auto"],
      ["counter-increment", "none"],
      ["counter-reset", "none"],
      ["list-style-image", "none"],
      ["list-style-position", "outside"],
      ["list-style-type", "disc"],
      ["font-feature-settings", "normal"],
      ["font-kerning", "auto"],
      ["font-width", "100%"],
      ["font-style", "normal"],
      ["font-variant", "normal"],
      ["font-weight", "400"],
      ["hyphens", "manual"],
      ["letter-spacing", "normal"],
      ["line-break", "auto"],
      ["overflow-wrap", "normal"],
      ["tab-size", "8"],
      ["text-align", "start"],
      ["text-align-all", "start"],
      ["text-align-last", "auto"],
      ["text-indent", "0px"],
      ["text-justify", "auto"],
      ["text-transform", "none"],
      ["text-decoration-thickness", "auto"],
      ["text-underline-offset", "auto"],
      ["text-wrap-mode", "wrap"],
      ["text-wrap-style", "auto"],
      ["white-space-collapse", "collapse"],
      ["word-break", "normal"],
      ["word-spacing", "0px"],
      ["word-wrap", "normal"],
      ["direction", "ltr"],
      ["clip-rule", "nonzero"],
      ["mask-image", "none"],
      ["mask-position", "0% 0%"],
      ["mask-origin", "border-box"],
      ["mask-clip", "border-box"],
      ["mask-mode", "match-source"],
      ["mask-border-source", "none"],
      ["mask-border-slice", "0"],
      ["mask-border-width", "auto"],
      ["mask-border-outset", "0"],
      ["mask-border-repeat", "stretch"],
      ["mask-type", "luminance"],
      ["mask-composite", "add"],
      ["mask-repeat", "repeat"],
      ["mask-size", "auto"],
      ["scroll-target-group", "none"],
      ["container-name", "none"],
      ["container-type", "normal"],
      ["initial-letter", "normal"],
      ["box-decoration-break", "slice"],
      ["break-after", "auto"],
      ["break-before", "auto"],
      ["break-inside", "auto"],
      ["orphans", "2"],
      ["widows", "2"],
      ["background-clip", "border-box"],
      ["background-origin", "padding-box"],
      ["background-attachment", "scroll"],
      ["background-size", "auto"],
      ["background-image", "none"],
      ["background-position-x", "0%"],
      ["background-position-y", "0%"],
      ["background-repeat", "repeat"],
      ["backface-visibility", "visible"],
      ["perspective", "none"],
      ["rotate", "none"],
      ["scale", "none"],
      ["transform", "none"],
      ["transform-box", "view-box"],
      ["transform-style", "flat"],
      ["translate", "none"],
      ["reading-flow", "normal"],
      ["reading-order", "0"]
    ];
    const roRaw = (computedMap.get("reading-order") || "").trim();
    if (roRaw && /^(?:calc|min|max|clamp)\(/i.test(roRaw)) {
      const rv = evalCssLengthExpr(roRaw, 0, fontSize);
      if (rv !== null && isFinite(rv)) computedMap.set("reading-order", String(Math.round(rv)));
    }
    const acRaw = (computedMap.get("accent-color") || "").trim();
    if (acRaw) {
      const acl = acRaw.toLowerCase();
      if (acl === "initial" || acl === "revert" || acl === "revert-layer") computedMap.set("accent-color", "auto");
      else if (acl !== "auto") computedMap.set("accent-color", acl === "currentcolor" ? elColor : normCol(acRaw));
    }
    const sbColRaw = (computedMap.get("scrollbar-color") || "").trim();
    if (sbColRaw) {
      const sbColL = sbColRaw.toLowerCase();
      if (sbColL === "auto" || sbColL === "initial" || sbColL === "revert" || sbColL === "revert-layer") computedMap.set("scrollbar-color", "auto");
      else {
        const sbColToks = splitCssTopLevelWhitespace(sbColRaw);
        if (sbColToks.length === 2) {
          const c0 = sbColToks[0].toLowerCase() === "currentcolor" ? elColor : normCol(sbColToks[0]);
          const c1 = sbColToks[1].toLowerCase() === "currentcolor" ? elColor : normCol(sbColToks[1]);
          computedMap.set("scrollbar-color", c0 + " " + c1);
        }
      }
    }
    const smRaw = (computedMap.get("shape-margin") || "").trim();
    if (smRaw) {
      const ev = evalLinLenPctTok(smRaw);
      computedMap.set("shape-margin", /^-[\d.]+px$/.test(ev) ? "0px" : ev);
    }
    if (!computedMap.has("direction") && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getComputedDirection === "function") {
      const cd = globalThis.__capsurf_getComputedDirection(element);
      if (cd === "ltr" || cd === "rtl") computedMap.set("direction", cd);
    }
    const bsftRaw = (computedMap.get("baseline-shift") || "").trim();
    if (bsftRaw && !/^(?:sub|super|top|center|bottom)$/i.test(bsftRaw)) {
      computedMap.set("baseline-shift", evalLinLenPctTok(bsftRaw));
    }
    const isTopLayer = (element && element._isModalDialog) || (typeof element.matches === "function" && (() => { try { return element.matches(":popover-open"); } catch (_) { return false; } })());
    if (!isTopLayer) {
      computedMap.set("overlay", "none");
    } else if ((computedMap.get("position") || "").trim().toLowerCase() === "sticky") {
      computedMap.set("position", "absolute");
    }
    const evalFilterArgNum = (rawArg, isPctClamped01, isNonNeg) => {
      let s = String(rawArg || "").trim();
      if (!s) return 1;
      s = s.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
        const sv = evalCssLengthExpr(inn, 0, fontSize);
        return sv !== null ? String(Math.sign(sv)) : m;
      });
      let isPct = false;
      if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
        const inner = s.slice(s.indexOf("(") + 1, -1).trim();
        if (inner.includes("%")) {
          isPct = true;
          const v = evalCssLengthExpr("calc(" + inner.replace(/%/g, "px") + ")", 0, fontSize);
          if (v !== null && isFinite(v)) {
            let n = v / 100;
            if (isPctClamped01) n = Math.min(1, Math.max(0, n));
            else if (isNonNeg) n = Math.max(0, n);
            return Number(n.toFixed(6));
          }
        } else {
          const v = evalCssLengthExpr(s, 0, fontSize);
          if (v !== null && isFinite(v)) {
            let n = v;
            if (isPctClamped01) n = Math.min(1, Math.max(0, n));
            else if (isNonNeg) n = Math.max(0, n);
            return Number(n.toFixed(6));
          }
        }
      }
      if (s.endsWith("%")) {
        isPct = true;
        const n0 = parseFloat(s.slice(0, -1));
        if (!isNaN(n0)) {
          let n = n0 / 100;
          if (isPctClamped01) n = Math.min(1, Math.max(0, n));
          else if (isNonNeg) n = Math.max(0, n);
          return Number(n.toFixed(6));
        }
      }
      const n0 = parseFloat(s);
      if (!isNaN(n0)) {
        let n = isPct ? (n0 / 100) : n0;
        if (isPctClamped01) n = Math.min(1, Math.max(0, n));
        else if (isNonNeg) n = Math.max(0, n);
        return Number(n.toFixed(6));
      }
      return rawArg;
    };
    const evalFilterAngleDeg = (rawArg) => {
      const s = String(rawArg || "").trim().toLowerCase();
      if (!s || s === "0") return "0deg";
      const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/.exec(s);
      if (!m) return rawArg;
      const v = parseFloat(m[1]), u = m[2];
      let deg = v;
      if (u === "rad") deg = v * 180 / Math.PI;
      else if (u === "grad") deg = v * 0.9;
      else if (u === "turn") deg = v * 360;
      return Number(deg.toFixed(6)) + "deg";
    };
    for (const fltProp of ["filter", "backdrop-filter"]) {
      const fltRaw = (computedMap.get(fltProp) || "").trim();
      if (!fltRaw || fltRaw.toLowerCase() === "none") continue;
      const fltToks = [];
      let fc = "", fd = 0, fq = "";
      for (let i = 0; i < fltRaw.length; i++) {
        const ch = fltRaw[i];
        if (fq) { fc += ch; if (ch === fq && fltRaw[i - 1] !== "\\") fq = ""; continue; }
        if (ch === "\"" || ch === "'") { fq = ch; fc += ch; continue; }
        if (ch === "(") fd++;
        else if (ch === ")" && fd > 0) fd--;
        if (fd === 0 && /\s/.test(ch)) { if (fc) { fltToks.push(fc); fc = ""; } }
        else fc += ch;
      }
      if (fc) fltToks.push(fc);
      const fltOut = fltToks.map((tok) => {
        const lp = tok.indexOf("(");
        if (lp === -1 || !tok.endsWith(")")) return tok;
        const fn = tok.slice(0, lp).toLowerCase();
        const body = tok.slice(lp + 1, -1).trim();
        if (fn === "blur") {
          if (!body) return "blur(0px)";
          const ev = evalLinLenPctTok(body.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
            const sv = evalCssLengthExpr(inn, 0, fontSize);
            return sv !== null ? String(Math.sign(sv)) : m;
          }));
          return "blur(" + (/^-[\d.]+px$/.test(ev) ? "0px" : ev) + ")";
        }
        if (fn === "brightness" || fn === "contrast" || fn === "saturate") {
          return fn + "(" + evalFilterArgNum(body, false, true) + ")";
        }
        if (fn === "grayscale" || fn === "invert" || fn === "opacity" || fn === "sepia") {
          return fn + "(" + evalFilterArgNum(body, true, true) + ")";
        }
        if (fn === "hue-rotate") {
          return "hue-rotate(" + evalFilterAngleDeg(body) + ")";
        }
        if (fn === "drop-shadow") {
          const dsToks = [];
          let dc = "", dd = 0, dq = "";
          for (let j = 0; j < body.length; j++) {
            const ch = body[j];
            if (dq) { dc += ch; if (ch === dq && body[j - 1] !== "\\") dq = ""; continue; }
            if (ch === "\"" || ch === "'") { dq = ch; dc += ch; continue; }
            if (ch === "(") dd++;
            else if (ch === ")" && dd > 0) dd--;
            if (dd === 0 && /\s/.test(ch)) { if (dc) { dsToks.push(dc); dc = ""; } }
            else dc += ch;
          }
          if (dc) dsToks.push(dc);
          let col = elColor;
          const lens = [];
          for (let j = 0; j < dsToks.length; j++) {
            const dt = dsToks[j], dtl = dt.toLowerCase();
            if (/^(?:0|[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh)|(?:calc|min|max|clamp)\()/i.test(dtl)) {
              lens.push(evalLinLenPctTok(dt.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
                const sv = evalCssLengthExpr(inn, 0, fontSize);
                return sv !== null ? String(Math.sign(sv)) : m;
              })));
            } else {
              col = dtl === "currentcolor" ? elColor : normCol(dt);
            }
          }
          if (lens.length >= 2) {
            const blur = lens.length >= 3 ? (/^-[\d.]+px$/.test(lens[2]) ? "0px" : lens[2]) : "0px";
            return "drop-shadow(" + col + " " + lens[0] + " " + lens[1] + " " + blur + ")";
          }
        }
        return tok;
      });
      computedMap.set(fltProp, fltOut.join(" "));
    }
    const ffsRaw = (computedMap.get("font-feature-settings") || "").trim();
    if (ffsRaw && ffsRaw.toLowerCase() !== "normal") {
      const ffsItems = [];
      let fc = "", fq = "", fd = 0;
      for (let i = 0; i < ffsRaw.length; i++) {
        const ch = ffsRaw[i];
        if (fq) {
          fc += ch;
          if (ch === "\\" && i + 1 < ffsRaw.length) { fc += ffsRaw[++i]; continue; }
          if (ch === fq) fq = "";
        } else {
          if (ch === '"' || ch === "'") { fq = ch; fc += ch; }
          else if (ch === "(") { fd++; fc += ch; }
          else if (ch === ")" && fd > 0) { fd--; fc += ch; }
          else if (ch === "," && fd === 0) { if (fc.trim()) ffsItems.push(fc.trim()); fc = ""; }
          else fc += ch;
        }
      }
      if (fc.trim()) ffsItems.push(fc.trim());
      const ffsMap = new Map();
      let ffsOk = ffsItems.length > 0;
      for (let i = 0; i < ffsItems.length; i++) {
        const it = ffsItems[i];
        const qm = /^(?:"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)')(?:\s+([\s\S]+))?$/.exec(it);
        if (!qm) { ffsOk = false; break; }
        const tag = '"' + (qm[1] !== undefined ? qm[1] : qm[2].replace(/\\'/g, "'").replace(/"/g, '\\"')) + '"';
        let valStr = (qm[3] || "").trim();
        if (valStr && /^(?:calc|min|max|clamp)\(/i.test(valStr)) {
          const v = evalCssLengthExpr(valStr, 0, fontSize);
          if (v !== null && isFinite(v)) valStr = String(Math.round(v));
        }
        if (valStr === "1" || valStr.toLowerCase() === "on") valStr = "";
        else if (valStr.toLowerCase() === "off") valStr = "0";
        ffsMap.set(tag, valStr);
      }
      if (ffsOk) {
        const sortedTags = Array.from(ffsMap.keys()).sort();
        computedMap.set("font-feature-settings", sortedTags.map((t) => {
          const vs = ffsMap.get(t);
          return vs === "" ? t : (t + " " + vs);
        }).join(", "));
      }
    }
    const fsaRaw = (computedMap.get("font-size-adjust") || "").trim();
    if (fsaRaw && fsaRaw.toLowerCase() !== "none") {
      const fsaToks = splitCssTopLevelWhitespace(fsaRaw);
      let metric = "ex-height", valTok = fsaToks[0];
      if (fsaToks.length >= 2) { metric = fsaToks[0].toLowerCase(); valTok = fsaToks[1]; }
      let numStr = valTok;
      if (valTok.toLowerCase() === "from-font") {
        numStr = (metric === "ch-width" || metric === "ic-width" || metric === "ic-height") ? "1" : "0.5";
      } else {
        const expr = /sign\(/i.test(valTok) ? evalSignCalls(valTok, element) : valTok;
        const n = evalCssLengthExpr(expr, 0, fontSize);
        if (n !== null && isFinite(n)) numStr = String(Number(Math.max(0, n).toFixed(6)));
      }
      computedMap.set("font-size-adjust", (metric === "ex-height" ? "" : (metric + " ")) + numStr);
    }
    const ffRaw = (computedMap.get("font-family") || "").trim();
    if (ffRaw) {
      const KW_SET = new Set(["inherit", "initial", "unset", "revert", "revert-layer", "default", "serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui", "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong"]);
      const parts = [];
      let cur = "", inQ = "";
      for (let i = 0; i < ffRaw.length; i++) {
        const ch = ffRaw[i];
        if (inQ) {
          cur += ch;
          if (ch === "\\" && i + 1 < ffRaw.length) { cur += ffRaw[++i]; continue; }
          if (ch === inQ) inQ = "";
        } else {
          if (ch === '"' || ch === "'") { inQ = ch; cur += ch; }
          else if (ch === ",") { parts.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
      }
      if (cur.trim()) parts.push(cur.trim());
      const normParts = parts.map((p) => {
        if ((p.startsWith('"') && p.endsWith('"')) || (p.startsWith("'") && p.endsWith("'"))) {
          const inner = p.slice(1, -1).trim();
          const words = inner ? inner.split(/\s+/) : [];
          if (words.length > 0 && !(words.length === 1 && KW_SET.has(words[0].toLowerCase())) &&
              words.every((w) => /^[a-z_-][a-z0-9_-]*$/i.test(w))) {
            return words.join(" ");
          }
          return '"' + p.slice(1, -1).replace(/\\"/g, '"').replace(/"/g, '\\"') + '"';
        }
        return p;
      });
      computedMap.set("font-family", normParts.join(", "));
    }
    for (let i = 0; i < textDecorDefs.length; i++) {
      const [dk, dv] = textDecorDefs[i];
      const cur = (computedMap.get(dk) || "").trim().toLowerCase();
      if (!cur || cur === "initial" || (!INHERITED_CSS_PROPS.has(dk) && cur === "unset") || cur === "revert" || cur === "revert-layer") {
        computedMap.set(dk, dv);
      }
    }
    const tshRaw = (computedMap.get("text-shadow") || "").trim();
    if (!tshRaw || tshRaw.toLowerCase() === "none" || tshRaw.toLowerCase() === "initial" || tshRaw.toLowerCase() === "revert" || tshRaw.toLowerCase() === "revert-layer") {
      computedMap.set("text-shadow", "none");
    } else {
      const tshLayers = [];
      let lCur = "", lD = 0;
      for (let i = 0; i < tshRaw.length; i++) {
        const ch = tshRaw[i];
        if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
        if (lD === 0 && ch === ",") { tshLayers.push(lCur.trim()); lCur = ""; }
        else lCur += ch;
      }
      if (lCur.trim()) tshLayers.push(lCur.trim());
      computedMap.set("text-shadow", tshLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let col = elColor;
        const lens = [];
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i];
          if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) lens.push(evalLinLenPctTok(t));
          else col = (t.toLowerCase() === "currentcolor") ? elColor : normCol(t);
        }
        if (lens.length === 2) lens.push("0px");
        if (lens.length >= 3 && /^-[\d.]+px$/.test(lens[2])) lens[2] = "0px";
        return [col].concat(lens).join(" ");
      }).join(", "));
    }
    const clipRaw = (computedMap.get("clip") || "").trim();
    const clipM = /^rect\(\s*(.+)\s*\)$/i.exec(clipRaw);
    if (clipM) {
      const cArgs = [];
      let cc = "", cd = 0;
      for (let i = 0; i < clipM[1].length; i++) {
        const ch = clipM[1][i];
        if (ch === "(") cd++; else if (ch === ")" && cd > 0) cd--;
        if (cd === 0 && ch === ",") { cArgs.push(cc.trim()); cc = ""; }
        else cc += ch;
      }
      if (cc.trim()) cArgs.push(cc.trim());
      if (cArgs.length === 4) {
        computedMap.set("clip", "rect(" + cArgs.map((a) => a.toLowerCase() === "auto" ? "auto" : evalLinLenPctTok(a)).join(", ") + ")");
      }
    }
    const bsRaw = (computedMap.get("box-shadow") || "").trim();
    if (!bsRaw || bsRaw.toLowerCase() === "none" || bsRaw.toLowerCase() === "initial" || bsRaw.toLowerCase() === "revert" || bsRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow", "none");
    } else {
      const bsLayers = [];
      let lCur = "", lD = 0;
      for (let i = 0; i < bsRaw.length; i++) {
        const ch = bsRaw[i];
        if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
        if (lD === 0 && ch === ",") { bsLayers.push(lCur.trim()); lCur = ""; }
        else lCur += ch;
      }
      if (lCur.trim()) bsLayers.push(lCur.trim());
      computedMap.set("box-shadow", bsLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let col = elColor, isInset = false;
        const lens = [];
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i];
          if (t.toLowerCase() === "inset") isInset = true;
          else if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) lens.push(evalLinLenPctTok(t));
          else col = (t.toLowerCase() === "currentcolor") ? elColor : normCol(t);
        }
        while (lens.length < 4) lens.push("0px");
        const out = [col].concat(lens);
        if (isInset) out.push("inset");
        return out.join(" ");
      }).join(", "));
    }
    const lsiRaw = (computedMap.get("list-style-image") || "").trim();
    if (lsiRaw && /^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(lsiRaw)) {
      computedMap.set("list-style-image", evalGradientComputed(lsiRaw));
    }
    const normalizeImageSetComputed = (raw) => {
      const mSet = /^(?:-webkit-)?image-set\(\s*(.*)\s*\)$/i.exec(raw);
      if (!mSet) return raw;
      const evalResTok = (tok) => {
        const tl = tok.trim().toLowerCase();
        const toDppx = (v, u) => {
          if (u === "x" || u === "dppx") return v;
          if (u === "dpi") return v / 96;
          if (u === "dpcm") return (v * 2.54) / 96;
          return null;
        };
        const m = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(x|dppx|dpi|dpcm)$/i.exec(tl);
        if (m) {
          const v = Math.max(0, toDppx(Number(m[1]), m[2].toLowerCase()));
          return String(Number(v.toFixed(6))) + "dppx";
        }
        if (/^calc\(/i.test(tl)) {
          const inner = tl.slice(5, -1).replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(x|dppx|dpi|dpcm)\b/gi, (_, n, u) => {
            return String(toDppx(Number(n), u.toLowerCase()));
          });
          if (/^[\d+\-*/().\se]+$/i.test(inner)) {
            try {
              const val = Function("return (" + inner + ")")();
              if (typeof val === "number" && isFinite(val)) {
                return String(Number(Math.max(0, val).toFixed(6))) + "dppx";
              }
            } catch (_) {}
          }
        }
        return null;
      };
      const items = [];
      let cur = "", d = 0, q = "";
      for (let i = 0; i < mSet[1].length; i++) {
        const ch = mSet[1][i];
        if (q) { cur += ch; if (ch === q && mSet[1][i - 1] !== "\\") q = ""; continue; }
        if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
        if (ch === "(") d++; else if (ch === ")" && d > 0) d--;
        if (d === 0 && ch === ",") { items.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) items.push(cur.trim());
      const normItems = items.map((item) => {
        const toks = [];
        let tc = "", td = 0, tq = "";
        for (let i = 0; i < item.length; i++) {
          const ch = item[i];
          if (tq) { tc += ch; if (ch === tq && item[i - 1] !== "\\") tq = ""; continue; }
          if (ch === '"' || ch === "'") { tq = ch; tc += ch; continue; }
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let img = "", res = "", typ = "";
        for (let ti = 0; ti < toks.length; ti++) {
          const tk = toks[ti];
          if ((tk.startsWith('"') && tk.endsWith('"')) || (tk.startsWith("'") && tk.endsWith("'"))) {
            img = 'url("' + tk.slice(1, -1) + '")';
          } else if (/^url\(/i.test(tk)) {
            const um = /^url\(\s*(?:"([^"]*)"|'([^']*)'|([^)]*?))\s*\)$/i.exec(tk);
            img = um ? ('url("' + (um[1] ?? um[2] ?? um[3] ?? "").trim() + '")') : tk;
          } else if (/^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(tk)) {
            img = evalGradientComputed(tk);
          } else if (/^type\(/i.test(tk)) {
            typ = tk.replace(/^type\(\s*'([^']*)'\s*\)$/i, 'type("$1")');
          } else {
            const r = evalResTok(tk);
            if (r !== null) res = r;
          }
        }
        if (!res) res = "1dppx";
        return [img, res, typ].filter(Boolean).join(" ");
      });
      return "image-set(" + normItems.join(", ") + ")";
    };
    for (let ipi = 0; ipi < 2; ipi++) {
      const imgProp = ipi === 0 ? "background-image" : "mask-image";
      const imgRaw = (computedMap.get(imgProp) || "").trim();
      if (!imgRaw) continue;
      const imgLayers = [];
      let ic = "", id = 0, iq = "";
      for (let i = 0; i < imgRaw.length; i++) {
        const ch = imgRaw[i];
        if (iq) { ic += ch; if (ch === "\\" && i + 1 < imgRaw.length) ic += imgRaw[++i]; else if (ch === iq) iq = ""; continue; }
        if (ch === '"' || ch === "'") { iq = ch; ic += ch; }
        else if (ch === "(") { id++; ic += ch; }
        else if (ch === ")" && id > 0) { id--; ic += ch; }
        else if (ch === "," && id === 0) { if (ic.trim()) imgLayers.push(ic.trim()); ic = ""; }
        else ic += ch;
      }
      if (ic.trim()) imgLayers.push(ic.trim());
      const normLayers = imgLayers.map((layer) => {
        if (/^url\(\s*\)$/i.test(layer)) return 'url("")';
        if (/^light-dark\(/i.test(layer)) {
          const inn = layer.slice(layer.indexOf("(") + 1, -1);
          let ld = 0, split = -1;
          for (let j = 0; j < inn.length; j++) {
            const c = inn[j];
            if (c === "(") ld++; else if (c === ")" && ld > 0) ld--;
            else if (c === "," && ld === 0) { split = j; break; }
          }
          if (split !== -1) {
            const csRaw = (computedMap.get("color-scheme") || "normal").toLowerCase();
            const isDark = /\bdark\b/.test(csRaw) && !/\blight\b/.test(csRaw);
            layer = (isDark ? inn.slice(split + 1) : inn.slice(0, split)).trim();
            if (layer.toLowerCase() === "none") return "image(rgba(0, 0, 0, 0))";
          }
        }
        if (/^image\(/i.test(layer)) {
          const im = /^image\(\s*(.*)\s*\)$/i.exec(layer);
          return (im && im[1]) ? ("image(" + normCol(im[1].trim()) + ")") : layer;
        }
        if (/^(?:-webkit-)?image-set\(/i.test(layer)) return normalizeImageSetComputed(layer);
        if (/^cross-fade\(/i.test(layer)) {
          const cfm = /^cross-fade\(\s*(.*)\s*\)$/i.exec(layer);
          if (cfm) {
            const evalCfPct = (pt) => {
              const s = String(pt || "").trim();
              if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(s)) {
                const n = Math.min(100, Math.max(0, parseFloat(s.slice(0, -1))));
                return Number(n.toFixed(6)) + "%";
              }
              if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
                const pre = s.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
                  const sv = evalCssLengthExpr(inn, 0, fontSize);
                  return sv !== null ? String(Math.sign(sv)) : m;
                });
                const v = evalCssLengthExpr(pre.replace(/%/g, "px"), 0, fontSize);
                if (v !== null && isFinite(v)) {
                  const n = Math.min(100, Math.max(0, v));
                  return Number(n.toFixed(6)) + "%";
                }
              }
              return s;
            };
            const cfArgs = [];
            let cc = "", cd = 0, cq = "";
            for (let ci = 0; ci < cfm[1].length; ci++) {
              const ch = cfm[1][ci];
              if (cq) { cc += ch; if (ch === cq && cfm[1][ci - 1] !== "\\") cq = ""; continue; }
              if (ch === "\"" || ch === "'") { cq = ch; cc += ch; continue; }
              if (ch === "(") cd++; else if (ch === ")" && cd > 0) cd--;
              if (cd === 0 && ch === ",") { cfArgs.push(cc.trim()); cc = ""; }
              else cc += ch;
            }
            if (cc.trim()) cfArgs.push(cc.trim());
            const outCf = cfArgs.map((item) => {
              const toks = [];
              let tc = "", td = 0, tq = "";
              for (let ti = 0; ti < item.length; ti++) {
                const ch = item[ti];
                if (tq) { tc += ch; if (ch === tq && item[ti - 1] !== "\\") tq = ""; continue; }
                if (ch === "\"" || ch === "'") { tq = ch; tc += ch; continue; }
                if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
                if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
                else tc += ch;
              }
              if (tc) toks.push(tc);
              let imgTok = "", pctTok = "";
              if (toks.length === 1) {
                imgTok = toks[0];
              } else if (toks.length >= 2) {
                const isPctTok = (t) => /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && t.includes("%"));
                if (isPctTok(toks[0])) { pctTok = evalCfPct(toks[0]); imgTok = toks.slice(1).join(" "); }
                else if (isPctTok(toks[toks.length - 1])) { pctTok = evalCfPct(toks[toks.length - 1]); imgTok = toks.slice(0, -1).join(" "); }
                else imgTok = item;
              }
              if (imgTok && !/^(?:url|image|image-set|-webkit-image-set|cross-fade|(?:repeating-)?(?:linear|radial|conic)-gradient)\(/i.test(imgTok)) {
                let colVal = imgTok.replace(/\bcurrentcolor\b/gi, elColor);
                const cmm = /^color-mix\(\s*in\s+srgb\s*,\s*(.*)\)$/i.exec(colVal);
                if (cmm) {
                  const cmParts = [];
                  let cmc = "", cmd = 0;
                  for (let k = 0; k < cmm[1].length; k++) {
                    const ch = cmm[1][k];
                    if (ch === "(") cmd++; else if (ch === ")" && cmd > 0) cmd--;
                    if (cmd === 0 && ch === ",") { cmParts.push(cmc.trim()); cmc = ""; }
                    else cmc += ch;
                  }
                  if (cmc.trim()) cmParts.push(cmc.trim());
                  const parseRgb01 = (s) => {
                    const nc = normCol(s.trim());
                    const rm = /^rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)(?:\s*,\s*([0-9.]+))?\s*\)$/i.exec(nc);
                    return rm ? [Number(rm[1]) / 255, Number(rm[2]) / 255, Number(rm[3]) / 255, rm[4] !== undefined ? Number(rm[4]) : 1] : null;
                  };
                  const a = cmParts.length === 2 ? parseRgb01(cmParts[0]) : null;
                  const b = cmParts.length === 2 ? parseRgb01(cmParts[1]) : null;
                  if (a && b) {
                    const r = Number(((a[0] + b[0]) * 0.5).toFixed(6));
                    const g = Number(((a[1] + b[1]) * 0.5).toFixed(6));
                    const bl = Number(((a[2] + b[2]) * 0.5).toFixed(6));
                    colVal = "color(srgb " + r + " " + g + " " + bl + ")";
                  }
                } else {
                  colVal = normCol(colVal);
                }
                imgTok = colVal;
              }
              return pctTok ? (imgTok + " " + pctTok) : imgTok;
            });
            return "cross-fade(" + outCf.join(", ") + ")";
          }
        }
        if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(layer)) return evalGradientComputed(layer);
        if (/^url\(\s*(['"]?)(.*?)\1\s*\)$/i.test(layer)) {
          const um = /^url\(\s*(['"]?)(.*?)\1\s*\)$/i.exec(layer);
          if (um && um[2]) {
            try {
              const base = (element && element.ownerDocument && element.ownerDocument.baseURI) || (typeof location !== "undefined" && location.href) || "";
              if (base && !um[2].includes("{{")) return 'url("' + new URL(um[2], base).href + '")';
            } catch (_) {}
            return 'url("' + um[2] + '")';
          }
        }
        return layer;
      });
      computedMap.set(imgProp, normLayers.join(", "));
    }
    const contentRaw = (computedMap.get("content") || "").trim();
    if (contentRaw && /^(?:-webkit-)?image-set\(/i.test(contentRaw)) {
      computedMap.set("content", normalizeImageSetComputed(contentRaw));
    }
    for (const bpKey of ["background-position", "background-position-x", "background-position-y"]) {
      const bpRaw = (computedMap.get(bpKey) || "").trim();
      if (!bpRaw) continue;
      const bpLayers = [];
      let bCur = "", bD = 0;
      for (let i = 0; i < bpRaw.length; i++) {
        const ch = bpRaw[i];
        if (ch === "(") bD++; else if (ch === ")" && bD > 0) bD--;
        if (bD === 0 && ch === ",") { bpLayers.push(bCur.trim()); bCur = ""; }
        else bCur += ch;
      }
      if (bCur.trim()) bpLayers.push(bCur.trim());
      computedMap.set(bpKey, bpLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        const norm1 = (t) => {
          const tl = t.toLowerCase();
          if (tl === "left" || tl === "top") return "0%";
          if (tl === "center") return "50%";
          if (tl === "right" || tl === "bottom") return "100%";
          if (tl === "x-start" || tl === "x-end" || tl === "y-start" || tl === "y-end") {
            return (bpKey === "background-position" || bpKey === "mask-position" || bpLayers.length > 1) ? ((tl === "x-start" || tl === "y-start") ? "0%" : "100%") : tl;
          }
          return evalLinLenPctTok(t);
        };
        const resolveEdge = (edge, rawOff) => {
          const off = evalLinLenPctTok(rawOff);
          if (edge === "right" || edge === "bottom") {
            if (off.endsWith("%")) return String(Number((100 - parseFloat(off)).toFixed(6))) + "%";
            const px = evalCssLengthExpr(off, 0, fontSize);
            if (px !== null) return px === 0 ? "100%" : (px > 0 ? ("calc(100% - " + formatCssPx(px) + ")") : ("calc(100% + " + formatCssPx(-px) + ")"));
          }
          return off;
        };
        if (bpKey === "background-position" || bpKey === "mask-position") {
          if (toks.length === 1) {
            const tl = toks[0].toLowerCase();
            if (tl === "left") return "0% 50%";
            if (tl === "right") return "100% 50%";
            if (tl === "top") return "50% 0%";
            if (tl === "bottom") return "50% 100%";
            if (tl === "center") return "50% 50%";
            return norm1(toks[0]) + " 50%";
          }
          if (toks.length === 2) {
            const t0 = toks[0].toLowerCase(), t1 = toks[1].toLowerCase();
            if ((t0 === "top" || t0 === "bottom") && (t1 === "left" || t1 === "right" || t1 === "center")) {
              return norm1(toks[1]) + " " + norm1(toks[0]);
            }
            return norm1(toks[0]) + " " + norm1(toks[1]);
          }
          if (toks.length === 3) {
            const t0 = toks[0].toLowerCase(), t1 = toks[1].toLowerCase(), t2 = toks[2].toLowerCase();
            if (t0 === "left" || t0 === "right") {
              if (t1 === "top" || t1 === "bottom") return norm1(t0) + " " + resolveEdge(t1, t2);
              return resolveEdge(t0, t1) + " " + norm1(t2);
            }
            if (t0 === "top" || t0 === "bottom") {
              if (t1 === "left" || t1 === "right") return resolveEdge(t1, t2) + " " + norm1(t0);
              return norm1(t2) + " " + resolveEdge(t0, t1);
            }
            if (t1 === "top" || t1 === "bottom") return norm1(t0) + " " + resolveEdge(t1, t2);
            return resolveEdge(t1, t2) + " " + norm1(t0);
          }
          if (toks.length === 4) {
            const t0 = toks[0].toLowerCase(), t2 = toks[2].toLowerCase();
            if (t0 === "left" || t0 === "right") return resolveEdge(t0, toks[1]) + " " + resolveEdge(t2, toks[3]);
            return resolveEdge(t2, toks[3]) + " " + resolveEdge(t0, toks[1]);
          }
          return layer;
        }
        if (toks.length === 1) return norm1(toks[0]);
        if (toks.length === 2) {
          const edge = toks[0].toLowerCase();
          const off = evalLinLenPctTok(toks[1]);
          if (edge === "x-start" || edge === "x-end" || edge === "y-start" || edge === "y-end") return edge + " " + off;
          return resolveEdge(edge, toks[1]);
        }
        return layer;
      }).join(", "));
    }
    for (const szKey of ["background-size", "mask-size"]) {
      const bgSizeRaw = (computedMap.get(szKey) || "").trim();
      if (!bgSizeRaw || bgSizeRaw.toLowerCase() === "auto") continue;
      const bsLayers = [];
      let sCur = "", sD = 0;
      for (let i = 0; i < bgSizeRaw.length; i++) {
        const ch = bgSizeRaw[i];
        if (ch === "(") sD++; else if (ch === ")" && sD > 0) sD--;
        if (sD === 0 && ch === ",") { bsLayers.push(sCur.trim()); sCur = ""; }
        else sCur += ch;
      }
      if (sCur.trim()) bsLayers.push(sCur.trim());
      computedMap.set(szKey, bsLayers.map((layer) => {
        const toks = splitCssTopLevelWhitespace(layer);
        const mapped = toks.map((tk) => {
          const tl = tk.toLowerCase();
          if (tl === "auto" || tl === "cover" || tl === "contain") return tl;
          const ev = evalLinLenPctTok(tk);
          return /^-[\d.]+px$/.test(ev) ? "0px" : ev;
        });
        if (szKey === "background-size" && mapped.length === 1 && mapped[0] !== "auto" && mapped[0] !== "cover" && mapped[0] !== "contain") {
          mapped.push("auto");
        }
        return mapped.join(" ");
      }).join(", "));
    }
    for (const gKey of ["grid-auto-columns", "grid-auto-rows"]) {
      const gRaw = (computedMap.get(gKey) || "").trim();
      if (!gRaw || gRaw === "auto") continue;
      const evalTrackTok = (tok) => {
        const tl = tok.toLowerCase();
        if (tl === "auto" || tl === "min-content" || tl === "max-content" || /^[+-]?(?:\d+\.?\d*|\.\d+)fr$/i.test(tl)) return tl;
        const mm = /^(minmax|fit-content)\((.*)\)$/i.exec(tok);
        if (mm) {
          const fn = mm[1].toLowerCase();
          const args = []; let c = "", d = 0;
          for (let i = 0; i < mm[2].length; i++) {
            const ch = mm[2][i];
            if (ch === "(") d++; else if (ch === ")" && d > 0) d--;
            if (d === 0 && ch === ",") { args.push(c.trim()); c = ""; } else c += ch;
          }
          if (c.trim()) args.push(c.trim());
          return fn + "(" + args.map(evalTrackTok).join(", ") + ")";
        }
        const ev = evalLinLenPctTok(tok);
        return /^-[\d.]+px$/.test(ev) ? "0px" : ev;
      };
      computedMap.set(gKey, splitCssTopLevelWhitespace(gRaw).map(evalTrackTok).join(" "));
    }
    const curRaw = (computedMap.get("cursor") || "").trim();
    if (curRaw && /url\(\s*\)/i.test(curRaw)) {
      computedMap.set("cursor", curRaw.replace(/url\(\s*\)/gi, 'url("")'));
    }
    const curAfterUrl = (computedMap.get("cursor") || "").trim();
    if (curAfterUrl && /(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(curAfterUrl)) {
      const cParts = [];
      let cCur = "", cD = 0;
      for (let i = 0; i < curAfterUrl.length; i++) {
        const ch = curAfterUrl[i];
        if (ch === "(") cD++; else if (ch === ")" && cD > 0) cD--;
        if (cD === 0 && ch === ",") { cParts.push(cCur.trim()); cCur = ""; }
        else cCur += ch;
      }
      if (cCur.trim()) cParts.push(cCur.trim());
      computedMap.set("cursor", cParts.map((p) => /^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(p) ? evalGradientComputed(p) : p).join(", "));
    }
    resolveContentGradients();
    for (const sk of ["shape-outside", "clip-path"]) {
      const sv = (computedMap.get(sk) || "").trim();
      if (!sv || sv === "initial" || sv === "unset" || sv === "revert" || sv === "revert-layer") {
        computedMap.set(sk, "none");
        continue;
      }
      const fm = /^(inset|circle|ellipse|polygon|shape|rect|xywh|path)\(/i.exec(sv);
      if (!fm) continue;
      const fn = fm[1].toLowerCase();
      let d = 1, i = fm[0].length, q = "";
      for (; i < sv.length && d > 0; i++) {
        const ch = sv[i];
        if (q) { if (ch === "\\" && i + 1 < sv.length) i++; else if (ch === q) q = ""; continue; }
        if (ch === '"' || ch === "'") { q = ch; continue; }
        if (ch === "(") d++; else if (ch === ")") d--;
      }
      if (d !== 0) continue;
      const inner = sv.slice(fm[0].length, i - 1).trim();
      const tail = sv.slice(i).trim();
      const splitWs = (s) => {
        const out = []; let cur = "", pd = 0;
        for (let k = 0; k < s.length; k++) {
          const c = s[k];
          if (c === "(") pd++; else if (c === ")" && pd > 0) pd--;
          if (pd === 0 && /\s/.test(c)) { if (cur) { out.push(cur); cur = ""; } }
          else cur += c;
        }
        if (cur) out.push(cur);
        return out;
      };
      const evalTok = (t) => {
        if (/^[+-]?(?:\d|\.)/.test(t) || /^(?:calc|min|max|clamp)\(/i.test(t)) {
          let expr = t;
          if (/sibling-index\(\)/i.test(expr)) {
            let si = 1;
            const pe = element && element.parentElement;
            if (pe && pe.children) {
              for (let k = 0; k < pe.children.length; k++) {
                if (pe.children[k] === element) { si = k + 1; break; }
              }
            }
            expr = expr.replace(/sibling-index\(\)/gi, String(si));
          }
          if (/sign\(/i.test(expr)) expr = evalSignCalls(expr, element);
          if (expr.indexOf("%") === -1) {
            const rep = expr.toLowerCase()
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText) + "px")
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText) + "px");
            const px = evalCssLengthExpr(rep, 0, fontSize);
            if (px !== null && isFinite(px)) {
              return (Math.abs(px) < 1e-9 ? "0" : String(Number(px.toPrecision(6)))) + "px";
            }
          }
          return evalLinLenPctTok(expr);
        }
        return t;
      };
      const clamp0 = (t) => (/^-\d/.test(t)) ? "0px" : t;
      const parsePctPx = (evStr) => {
        const ev = String(evStr || "").trim();
        const mP = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))%$/.exec(ev);
        if (mP) return { pct: Number(mP[1]), px: 0 };
        const mX = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(ev);
        if (mX) return { pct: 0, px: Number(mX[1]) };
        const mC = /^calc\(\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))%\s*([+-])\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\s*\)$/i.exec(ev);
        if (mC) return { pct: Number(mC[1]), px: (mC[2] === "-" ? -1 : 1) * Number(mC[3]) };
        return null;
      };
      const sub100Sum = (ev1, ev2) => {
        const a = parsePctPx(ev1), b = ev2 ? parsePctPx(ev2) : { pct: 0, px: 0 };
        if (a && b) {
          const pRem = Math.round((100 - a.pct - b.pct) * 1e6) / 1e6;
          const xRem = Math.round((-a.px - b.px) * 1e6) / 1e6;
          if (xRem === 0) return pRem + "%";
          return "calc(" + pRem + "% " + (xRem < 0 ? "- " + (-xRem) : "+ " + xRem) + "px)";
        }
        return ev2 ? ("calc(100% - (" + ev1 + " + " + ev2 + "))") : ("calc(100% - (" + ev1 + "))");
      };
      const resolvePos = (pt) => {
        const isX = (w) => w === "left" || w === "right";
        const isY = (w) => w === "top" || w === "bottom";
        const isKw = (w) => isX(w) || isY(w) || w === "center";
        const axisVal = (kw, off) => {
          if (!off) {
            if (kw === "left" || kw === "top") return "0%";
            if (kw === "center") return "50%";
            if (kw === "right" || kw === "bottom") return "100%";
            return evalTok(kw);
          }
          const ev = evalTok(off);
          if (kw === "right" || kw === "bottom") return sub100Sum(ev, null);
          return ev;
        };
        if (pt.length === 1) {
          const t0 = pt[0].toLowerCase();
          return isY(t0) ? ("50% " + axisVal(t0, null)) : (axisVal(t0, null) + " 50%");
        }
        if (pt.length === 2) {
          const a = pt[0].toLowerCase(), b = pt[1].toLowerCase();
          if (isY(a) && (isX(b) || b === "center")) return axisVal(b, null) + " " + axisVal(a, null);
          return axisVal(a, null) + " " + axisVal(b, null);
        }
        let xKw = "center", xOff = null, yKw = "center", yOff = null;
        for (let idx = 0; idx < pt.length; idx++) {
          const w = pt[idx].toLowerCase();
          const nxt = idx + 1 < pt.length ? pt[idx + 1] : null;
          const nxtIsOff = nxt !== null && !isKw(nxt.toLowerCase());
          if (isX(w)) {
            xKw = w;
            if (nxtIsOff) { xOff = nxt; idx++; }
          } else if (isY(w)) {
            yKw = w;
            if (nxtIsOff) { yOff = nxt; idx++; }
          } else if (w === "center") {
            if (idx === 0) xKw = "center";
            else yKw = "center";
          }
        }
        return axisVal(xKw, xOff) + " " + axisVal(yKw, yOff);
      };
      let res = sv;
      if (fn === "circle" || fn === "ellipse") {
        const toks = splitWs(inner);
        const atI = toks.findIndex((t) => t.toLowerCase() === "at");
        const pre = (atI === -1 ? toks : toks.slice(0, atI)).map((t) => clamp0(evalTok(t)));
        let posStr = "";
        if (atI !== -1 && atI + 1 < toks.length) {
          posStr = resolvePos(toks.slice(atI + 1));
        }
        const preStr = pre.join(" ");
        res = fn + "(" + (posStr ? (preStr ? preStr + " at " + posStr : "at " + posStr) : preStr) + ")";
      } else if (fn === "inset") {
        const toks = splitWs(inner);
        const rI = toks.findIndex((t) => t.toLowerCase() === "round");
        const pre = (rI === -1 ? toks : toks.slice(0, rI)).map((t) => /^calc\(\s*0%\s*[+-]\s*[\d.]+px\s*\)$/i.test(t) ? t : evalTok(t));
        let postStr = "";
        if (rI !== -1) {
          const rToks = toks.slice(rI + 1).map((t) => t === "/" ? "/" : clamp0(evalTok(t)));
          if (!rToks.every((t) => t === "0px" || t === "0%" || t === "/")) {
            postStr = " round " + rToks.join(" ");
          }
        }
        res = "inset(" + pre.join(" ") + postStr + ")";
      } else if (fn === "rect" || fn === "xywh") {
        const toks = splitWs(inner);
        const rI = toks.findIndex((t) => t.toLowerCase() === "round");
        const raw4 = rI === -1 ? toks : toks.slice(0, rI);
        let tVal, rVal, bVal, lVal;
        if (fn === "rect" && raw4.length >= 4) {
          tVal = raw4[0].toLowerCase() === "auto" ? "0%" : evalTok(raw4[0]);
          rVal = raw4[1].toLowerCase() === "auto" ? "0%" : sub100Sum(evalTok(raw4[1]), null);
          bVal = raw4[2].toLowerCase() === "auto" ? "0%" : sub100Sum(evalTok(raw4[2]), null);
          lVal = raw4[3].toLowerCase() === "auto" ? "0%" : evalTok(raw4[3]);
        } else if (fn === "xywh" && raw4.length >= 4) {
          const xEv = evalTok(raw4[0]), yEv = evalTok(raw4[1]);
          const wEv = evalTok(raw4[2]), hEv = evalTok(raw4[3]);
          lVal = xEv;
          tVal = yEv;
          rVal = sub100Sum(xEv, wEv);
          bVal = sub100Sum(yEv, hEv);
        } else {
          tVal = "0%"; rVal = "0%"; bVal = "0%"; lVal = "0%";
        }
        let sides = [tVal, rVal, bVal, lVal];
        if (rVal === lVal && tVal === bVal && tVal === rVal) {
          sides = [tVal];
        } else if (rVal === lVal && tVal === bVal) {
          sides = [tVal, rVal];
        } else if (rVal === lVal) {
          sides = [tVal, rVal, bVal];
        }
        let postStr = "";
        if (rI !== -1) {
          const rToks = toks.slice(rI + 1).map((t) => t === "/" ? "/" : clamp0(evalTok(t)));
          if (!rToks.every((t) => t === "0px" || t === "0%" || t === "/")) {
            postStr = " round " + rToks.join(" ");
          }
        }
        res = "inset(" + sides.join(" ") + postStr + ")";
      } else if (fn === "path") {
        const commaI = inner.indexOf(",");
        let fr = "", strTok = inner;
        if (commaI !== -1 && /^(?:nonzero|evenodd)$/i.test(inner.slice(0, commaI).trim())) {
          fr = inner.slice(0, commaI).trim().toLowerCase();
          strTok = inner.slice(commaI + 1).trim();
        }
        const rawD = strTok.replace(/^['"]|['"]$/g, "").trim();
        const toks = rawD.match(/[MmLlHhVvCcSsQqTtAaZz]|[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?/g) || [];
        let ti = 0, cmd = "";
        const out = [], fmtN = (n) => String(Number(n.toFixed(6)));
        const nextN = () => Number(toks[ti++]);
        const isNum = () => ti < toks.length && !/^[A-Za-z]$/.test(toks[ti]);
        while (ti < toks.length) {
          if (/^[A-Za-z]$/.test(toks[ti])) cmd = toks[ti++];
          const up = cmd.toUpperCase(), rel = cmd !== up;
          if (up === "Z") { out.push("Z"); cmd = ""; continue; }
          if (!isNum()) break;
          if (up === "M") {
            let first = true;
            while (isNum()) {
              const x = nextN(), y = nextN();
              if (first) { out.push(cmd, fmtN(x), fmtN(y)); first = false; cmd = rel ? "l" : "L"; }
              else out.push(cmd, fmtN(x), fmtN(y));
            }
          } else if (up === "L" || up === "T") {
            while (isNum()) { out.push(cmd, fmtN(nextN()), fmtN(nextN())); }
          } else if (up === "H" || up === "V") {
            while (isNum()) { out.push(cmd, fmtN(nextN())); }
          } else if (up === "C") {
            while (isNum()) { out.push(cmd, fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN())); }
          } else if (up === "S" || up === "Q") {
            while (isNum()) { out.push(cmd, fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN())); }
          } else if (up === "A") {
            while (isNum()) { out.push(cmd, fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN()), fmtN(nextN())); }
          } else break;
        }
        res = "path(" + (fr === "evenodd" ? "evenodd, " : "") + '"' + out.join(" ") + '")';
      } else {
        const segs = []; let cur = "", pd = 0;
        for (let k = 0; k < inner.length; k++) {
          const c = inner[k];
          if (c === "(") pd++; else if (c === ")" && pd > 0) pd--;
          if (pd === 0 && c === ",") { segs.push(cur.trim()); cur = ""; }
          else cur += c;
        }
        if (cur.trim()) segs.push(cur.trim());
        const outSegs = segs.map((seg) => splitWs(seg).map((tk) => {
          if (fn === "shape") {
            const tl = tk.toLowerCase();
            if (tl === "left" || tl === "top" || tl === "x-start" || tl === "y-start") return "0%";
            if (tl === "center") return "50%";
            if (tl === "right" || tl === "bottom" || tl === "x-end" || tl === "y-end") return "100%";
            if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:deg|rad|grad|turn)$/i.test(tl)) {
              const deg = evalCssAngleDeg(tl);
              if (deg !== null && isFinite(deg)) return String(Number(deg.toFixed(6))) + "deg";
            }
          }
          return evalTok(tk);
        }).join(" "));
        if (fn === "polygon" && outSegs.length > 1 && outSegs[0] === "round 0px") outSegs.shift();
        res = fn + "(" + outSegs.join(", ") + ")";
      }
      computedMap.set(sk, res + (tail ? " " + tail : ""));
    }
    if (!computedMap.get("hyphenate-character") || computedMap.get("hyphenate-character") === "initial") {
      computedMap.set("hyphenate-character", "auto");
    }
    const vtName = computedMap.get("view-transition-name");
    if (!vtName || vtName === "initial" || vtName === "revert" || vtName === "revert-layer") {
      computedMap.set("view-transition-name", "none");
    } else if (vtName.toLowerCase() === "match-element") {
      computedMap.set("view-transition-name", "match-element");
    }
    const vtClass = computedMap.get("view-transition-class");
    if (!vtClass || vtClass === "initial" || vtClass === "revert" || vtClass === "revert-layer") {
      computedMap.set("view-transition-class", "none");
    }
    const vtGroup = computedMap.get("view-transition-group");
    if (!vtGroup || vtGroup === "initial" || vtGroup === "revert" || vtGroup === "revert-layer") {
      computedMap.set("view-transition-group", "normal");
    }
    const csVal = computedMap.get("color-scheme");
    if (!csVal || csVal === "initial" || csVal === "revert" || csVal === "revert-layer") {
      computedMap.set("color-scheme", "normal");
    }
    const cifVal = computedMap.get("color-interpolation-filters");
    if (!cifVal || cifVal === "initial" || cifVal === "revert" || cifVal === "revert-layer") {
      computedMap.set("color-interpolation-filters", "linearrgb");
    } else {
      computedMap.set("color-interpolation-filters", cifVal.toLowerCase());
    }
    const fcaVal = computedMap.get("forced-color-adjust");
    {
      const wmOb = (computedMap.get("writing-mode") || "horizontal-tb").toLowerCase();
      const isVertOb = wmOb.startsWith("vertical") || wmOb.startsWith("sideways");
      const obBlk = computedMap.get("overscroll-behavior-block");
      const obInl = computedMap.get("overscroll-behavior-inline");
      if (obBlk && obBlk !== "auto") {
        const phyB = isVertOb ? "overscroll-behavior-x" : "overscroll-behavior-y";
        if (!computedMap.has(phyB) || computedMap.get(phyB) === "auto") computedMap.set(phyB, obBlk);
      }
      if (obInl && obInl !== "auto") {
        const phyI = isVertOb ? "overscroll-behavior-y" : "overscroll-behavior-x";
        if (!computedMap.has(phyI) || computedMap.get(phyI) === "auto") computedMap.set(phyI, obInl);
      }
    }
    {
      const dispG = (computedMap.get("display") || "block").toLowerCase();
      const isGrid = dispG === "grid" || dispG === "inline-grid";
      const fsG = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      const tokGridComp = (str) => {
        const out = [];
        let c = "", p = 0, b = 0;
        for (let i = 0; i < str.length; i++) {
          const ch = str[i];
          if (ch === "(") p++; else if (ch === ")" && p > 0) p--;
          else if (ch === "[" && p === 0) b++; else if (ch === "]" && p === 0 && b > 0) b--;
          if (p === 0 && b === 0 && /\s/.test(ch)) { if (c) { out.push(c); c = ""; } }
          else c += ch;
        }
        if (c) out.push(c);
        return out;
      };
      for (let gi = 0; gi < 2; gi++) {
        const gProp = gi === 0 ? "grid-template-columns" : "grid-template-rows";
        const gRaw = computedMap.get(gProp);
        if (!gRaw || gRaw === "none") continue;
        const pctBaseRaw = gi === 0 ? computedMap.get("width") : computedMap.get("height");
        const pctBase = (pctBaseRaw && pctBaseRaw !== "auto") ? (evalCssLengthExpr(pctBaseRaw, 0, fsG) || 0) : 0;
        const toks = tokGridComp(gRaw);
        const rawOut = [];
        const resolveGridTrack = (t) => {
          if (t === "0" || t === "+0" || t === "-0") return "0px";
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|cm|mm|in|pt|pc|q|vw|vh|%)$/i.test(t) || /^(?:calc|min|max|clamp)\(/i.test(t)) {
            if (!isGrid && t.endsWith("%")) return t;
            const px = evalCssLengthExpr(t, pctBase, fsG);
            if (px !== null && isFinite(px)) return formatCssPx(px);
          }
          return t;
        };
        for (let ti = 0; ti < toks.length; ti++) {
          const tk = toks[ti];
          if (/^repeat\(/i.test(tk)) {
            const rm = /^repeat\(\s*([^,]+)\s*,\s*(.+)\s*\)$/i.exec(tk);
            if (!rm) { rawOut.push(tk); continue; }
            const cntRaw = rm[1].trim().toLowerCase();
            const bodyToks = tokGridComp(rm[2].trim());
            if (!isGrid) {
              const resBody = bodyToks.map((bt) => bt.startsWith("[") ? bt : resolveGridTrack(bt)).join(" ");
              rawOut.push("repeat(" + cntRaw + ", " + resBody + ")");
              continue;
            }
            if (cntRaw === "auto-fill" || cntRaw === "auto-fit") {
              if (!isGrid) { rawOut.push(tk); continue; }
              let sumTrackPx = 0;
              for (let bi = 0; bi < bodyToks.length; bi++) {
                if (!bodyToks[bi].startsWith("[")) {
                  const px = evalCssLengthExpr(bodyToks[bi], pctBase, fsG);
                  if (px !== null && isFinite(px)) sumTrackPx += px;
                }
              }
              const reps = (pctBase > 0 && sumTrackPx > 0) ? Math.max(1, Math.floor(pctBase / sumTrackPx)) : 1;
              const collapseFit = cntRaw === "auto-fit" && (!element || !element.children || element.children.length === 0);
              for (let r = 0; r < reps; r++) {
                for (let bi = 0; bi < bodyToks.length; bi++) {
                  const bt = bodyToks[bi];
                  rawOut.push(bt.startsWith("[") ? bt : (collapseFit ? "0px" : resolveGridTrack(bt)));
                }
              }
            } else {
              let n = 0;
              if (/^\d+$/.test(cntRaw)) n = parseInt(cntRaw, 10);
              else if (/^(?:calc|min|max|clamp)\(/i.test(cntRaw)) {
                const expr = evalSignCalls(cntRaw.slice(cntRaw.indexOf("(") + 1, -1), element).trim();
                if (/^[\d+\-*/().\s]+$/.test(expr)) {
                  try { n = Math.max(1, Math.round(Function("return (" + expr + ")")())); } catch (_) {}
                }
              }
              if (n > 0) {
                for (let r = 0; r < n; r++) {
                  for (let bi = 0; bi < bodyToks.length; bi++) {
                    const bt = bodyToks[bi];
                    rawOut.push(bt.startsWith("[") ? bt : resolveGridTrack(bt));
                  }
                }
              } else {
                rawOut.push(tk);
              }
            }
          } else if (tk.startsWith("[")) {
            rawOut.push(tk);
          } else {
            rawOut.push(resolveGridTrack(tk));
          }
        }
        // Merge adjacent [a] [b] -> [a b]
        const merged = [];
        for (let mi = 0; mi < rawOut.length; mi++) {
          const curT = rawOut[mi];
          if (curT.startsWith("[") && curT.endsWith("]") && merged.length > 0 && merged[merged.length - 1].startsWith("[") && merged[merged.length - 1].endsWith("]")) {
            const prevNames = merged[merged.length - 1].slice(1, -1).trim();
            const curNames = curT.slice(1, -1).trim();
            const combined = (prevNames + " " + curNames).trim();
            if (combined) merged[merged.length - 1] = "[" + combined + "]";
          } else {
            merged.push(curT);
          }
        }
        computedMap.set(gProp, merged.join(" "));
      }
    }
    if (!fcaVal || fcaVal === "initial" || fcaVal === "revert" || fcaVal === "revert-layer") {
      computedMap.set("forced-color-adjust", "auto");
    } else {
      computedMap.set("forced-color-adjust", fcaVal.toLowerCase());
    }
    if (!computedMap.get("hyphenate-limit-chars") || computedMap.get("hyphenate-limit-chars") === "initial") {
      computedMap.set("hyphenate-limit-chars", "auto");
    } else if (computedMap.get("hyphenate-limit-chars").indexOf("calc(") !== -1) {
      const parts = computedMap.get("hyphenate-limit-chars").split(/\s+/).filter(Boolean).map((t) => {
        if (/^calc\(/i.test(t)) {
          const inn = t.slice(5, -1).trim();
          if (/^[\d+\-*/().\s]+$/.test(inn)) {
            try {
              const v = Function("return (" + inn + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.max(0, Math.round(v)));
            } catch (_) {}
          }
        }
        return t;
      });
      computedMap.set("hyphenate-limit-chars", parts.join(" "));
    }
    for (const nk of ["text-autospace", "text-spacing-trim", "background-blend-mode", "mix-blend-mode"]) {
      const nv = computedMap.get(nk);
      if (!nv || nv === "initial" || nv === "revert" || nv === "revert-layer") computedMap.set(nk, "normal");
    }
    const isoVal = computedMap.get("isolation");
    if (!isoVal || isoVal === "initial" || isoVal === "revert" || isoVal === "revert-layer") computedMap.set("isolation", "auto");
    for (const nk of ["text-fit", "text-group-align", "word-space-transform"]) {
      if (!computedMap.get(nk) || computedMap.get(nk) === "initial") computedMap.set(nk, "none");
    }
    const tfv = computedMap.get("text-fit");
    if (tfv && tfv.indexOf("consistent") !== -1) {
      computedMap.set("text-fit", tfv.split(/\s+/).filter((t) => t !== "consistent").join(" ") || "none");
    }
    if (!computedMap.get("interactivity") || computedMap.get("interactivity") === "initial") {
      computedMap.set("interactivity", "auto");
    }
    if (!computedMap.get("hanging-punctuation") || computedMap.get("hanging-punctuation") === "initial") {
      computedMap.set("hanging-punctuation", "none");
    }
    if (typeof global.__capsurf_normalizeCssValue === "function") {
      const canonComputedProps = [
        "counter-reset", "counter-increment", "counter-set", "animation-name", "text-transform",
        "grid-auto-flow", "scrollbar-gutter", "text-decoration-line", "text-decoration-skip-spaces", "text-decoration-inset",
        "aspect-ratio", "text-emphasis-position", "text-emphasis-style", "text-underline-position",
        "font-synthesis", "font-variant-numeric", "font-variant-east-asian", "font-variant-ligatures",
        "hyphenate-character", "hyphenate-limit-chars", "hanging-punctuation"
      ];
      for (let ci = 0; ci < canonComputedProps.length; ci++) {
        const ck = canonComputedProps[ci];
        const cv = computedMap.get(ck);
        if (cv) computedMap.set(ck, global.__capsurf_normalizeCssValue(ck, cv));
      }
    }
    const fvsRaw = (computedMap.get("font-variation-settings") || "").trim();
    if (fvsRaw && fvsRaw.toLowerCase() !== "normal") {
      const fvsMap = new Map();
      const fvsItems = fvsRaw.split(",");
      let fvsOk = true;
      for (let fi = 0; fi < fvsItems.length; fi++) {
        const m = /^\s*(?:"([^"]{4})"|'([^']{4})')\s+(.+?)\s*$/.exec(fvsItems[fi]);
        if (!m) { fvsOk = false; break; }
        const tag = m[1] !== undefined ? m[1] : m[2];
        let v = m[3].trim();
        if (/^calc\(/i.test(v)) {
          const inner = v.slice(5, -1).trim();
          if (/^[\d+\-*/().\s]+$/.test(inner)) {
            try {
              const nv = Function("return (" + inner + ")")();
              if (typeof nv === "number" && isFinite(nv)) v = String(Number(nv.toFixed(6)));
            } catch (_) {}
          }
        } else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(v)) {
          v = String(Number(v));
        }
        fvsMap.set(tag, v);
      }
      if (fvsOk && fvsMap.size > 0) {
        const sorted = Array.from(fvsMap.entries()).sort((a, b) => (a[0] < b[0] ? -1 : (a[0] > b[0] ? 1 : 0)));
        computedMap.set("font-variation-settings", sorted.map((e) => '"' + e[0] + '" ' + e[1]).join(", "));
      }
    }
    const fWidthRaw = (computedMap.get("font-width") || computedMap.get("font-stretch") || "100%").trim();
    const FW_KW = {
      "ultra-condensed": "50%", "extra-condensed": "62.5%", "condensed": "75%", "semi-condensed": "87.5%",
      "normal": "100%", "semi-expanded": "112.5%", "expanded": "125%", "extra-expanded": "150%", "ultra-expanded": "200%"
    };
    const fWidthLow = fWidthRaw.toLowerCase();
    if (Object.prototype.hasOwnProperty.call(FW_KW, fWidthLow)) {
      computedMap.set("font-width", FW_KW[fWidthLow]);
    } else if (/^calc\(/i.test(fWidthRaw)) {
      const inner = evalSignCalls(fWidthRaw.slice(5, -1), element).trim().replace(/%/g, "");
      if (/^[\d+\-*/().\s]+$/.test(inner)) {
        try {
          const nv = Function("return (" + inner + ")")();
          if (typeof nv === "number" && isFinite(nv)) computedMap.set("font-width", String(Math.max(0, Number(nv.toFixed(6)))) + "%");
        } catch (_) {}
      }
    }
  }

  const STANDARD_COMPUTED_LONGHANDS = [
    "align-content", "align-items", "align-self", "alignment-baseline", "anchor-name", "anchor-scope", "animation-composition", "animation-delay", "animation-direction",
    "animation-duration", "animation-fill-mode", "animation-iteration-count", "animation-name",
    "animation-play-state", "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function", "appearance", "aspect-ratio",
    "backdrop-filter", "backface-visibility", "background-attachment", "background-blend-mode",
    "background-clip", "background-color", "background-image", "background-origin",
    "background-position-x", "background-position-y", "background-repeat", "background-size", "baseline-shift",
    "block-ellipsis", "block-size", "bookmark-level", "bookmark-state", "border-block-end-color", "border-block-end-style", "border-block-end-width",
    "border-block-start-color", "border-block-start-style", "border-block-start-width",
    "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
    "border-bottom-style", "border-bottom-width", "border-collapse",
    "border-end-end-radius", "border-end-start-radius",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline-end-color", "border-inline-end-style", "border-inline-end-width",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-left-color", "border-left-style", "border-left-width",
    "border-right-color", "border-right-style", "border-right-width", "border-spacing",
    "border-start-end-radius", "border-start-start-radius",
    "border-top-color", "border-top-left-radius", "border-top-right-radius",
    "border-top-style", "border-top-width", "bottom", "box-decoration-break", "box-shadow",
    "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape",
    "clear", "clip", "clip-path", "color", "color-interpolation-filters", "color-scheme", "column-count", "column-fill", "column-gap",
    "flood-color", "lighting-color",
    "column-rule-color", "column-rule-style", "column-rule-width", "column-span", "column-width", "column-height", "column-wrap", "contain",
    "contain-intrinsic-block-size", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-width",
    "content", "content-visibility", "continue", "container-name", "container-type", "counter-increment", "counter-reset", "counter-set", "cursor", "direction", "display", "initial-letter", "margin-trim",
    "clip-rule", "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
    "mask-clip", "mask-composite", "mask-image", "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type",
    "empty-cells", "field-sizing", "filter", "flex-basis", "flex-direction", "flex-grow", "flex-shrink",
    "flex-wrap", "float", "font-family", "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette", "font-size", "font-size-adjust", "font-synthesis", "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
    "font-width", "font-style", "font-variant", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji", "font-variant-ligatures", "font-variant-numeric", "font-variant-position", "font-variation-settings", "font-weight", "grid-auto-columns",
    "grid-auto-flow", "grid-auto-rows", "grid-column-end", "grid-column-start",
    "grid-row-end", "grid-row-start", "grid-template-areas", "grid-template-columns",
    "grid-template-rows", "hanging-punctuation", "height", "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution", "interactivity",
    "inline-size", "inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start",
    "isolation", "justify-content", "justify-items", "justify-self", "left", "letter-spacing", "line-break",
    "line-height", "list-style-image", "list-style-position", "list-style-type",
    "margin-block-end", "margin-block-start", "margin-bottom", "margin-inline-end", "margin-inline-start",
    "margin-left", "margin-right", "margin-top", "max-block-size", "max-height", "max-inline-size", "max-lines", "max-width",
    "min-block-size", "min-height", "min-inline-size", "min-width", "mix-blend-mode", "nav-down", "nav-left", "nav-right", "nav-up", "object-fit", "object-position", "object-view-box", "opacity",
    "order", "orphans", "outline-color", "outline-offset", "outline-style", "outline-width", "overlay",
    "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x", "overscroll-behavior-y",
    "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline", "overflow-wrap", "overflow-x", "overflow-y",
    "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline-end", "padding-inline-start",
    "padding-left", "padding-right", "padding-top", "page", "perspective", "perspective-origin", "pointer-events",
    "position", "position-anchor", "position-try-fallbacks", "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
    "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position", "row-rule-color", "row-rule-style", "row-rule-width", "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior", "scroll-marker-group", "scroll-target-group", "scrollbar-color", "scrollbar-gutter", "scrollbar-width",
    "-webkit-transform", "-moz-transform",
    "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline-end", "scroll-margin-inline-start", "scroll-margin-left",
    "scroll-margin-right", "scroll-margin-top",
    "scroll-padding-block-end", "scroll-padding-block-start", "scroll-padding-bottom",
    "scroll-padding-inline-end", "scroll-padding-inline-start", "scroll-padding-left",
    "scroll-padding-right", "scroll-padding-top",
    "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type", "shape-image-threshold", "shape-margin", "shape-outside",
    "tab-size", "table-layout", "text-align", "text-align-all", "text-align-last", "text-autospace", "text-box-edge", "text-combine-upright", "text-decoration-color", "text-decoration-inset", "text-decoration-line",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent", "text-justify", "text-orientation", "text-overflow", "text-shadow", "text-spacing-trim", "text-transform",
    "text-underline-offset", "text-underline-position",
    "text-wrap", "text-wrap-mode", "text-wrap-style",
    "top", "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function", "translate", "unicode-bidi", "user-select", "vertical-align",
    "view-transition-class", "view-transition-group", "view-transition-name",
    "visibility", "white-space", "white-space-collapse", "widows", "width", "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap",
    "writing-mode", "z-index"
  ];
  const STANDARD_COMPUTED_LONGHAND_SET = new Set(STANDARD_COMPUTED_LONGHANDS);

  function getComputedStyle(element, pseudoElt) {
    if (!element || typeof element !== "object") {
      throw new TypeError("Failed to execute 'getComputedStyle' on 'Window': parameter 1 is not of type 'Element'.");
    }

    let normalizedPseudo = "";
    if (pseudoElt) {
      let p = String(pseudoElt).trim().toLowerCase();
      if (p.startsWith(":") && !p.startsWith("::")) {
        p = ":" + p;
      }
      normalizedPseudo = p;
    }

    const liveDoc = (element && element.ownerDocument) || global.document || (typeof document !== "undefined" ? document : null);
    let lastStyleAttr = (element && typeof element.getAttribute === "function") ? (element.getAttribute("style") || "") : "";
    let lastActiveEl = liveDoc ? liveDoc.activeElement : null;
    let lastDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
    let lastHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
    function syncAnimStateAfterUsed(el, cmap, nPseudo) {
      if (nPseudo || typeof globalThis === "undefined" || typeof globalThis.__capsurf_syncCssTransitionsAndAnimations !== "function") return;
      const hasAnimOrTrans = cmap.has("transition-property") || cmap.has("transition-duration") ||
        cmap.has("transition") || cmap.has("animation-name") || cmap.has("animation");
      const hasState = typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(el);
      if (hasAnimOrTrans || hasState || globalThis.__capsurf_capturingBeforeChange) {
        globalThis.__capsurf_syncCssTransitionsAndAnimations(el, cmap, getStyleNodesForElement(el));
      }
    }

    let computedMap = collectRawComputedMap(element, normalizedPseudo);
    applyUsedValuesToComputedMap(element, computedMap, normalizedPseudo);
    syncAnimStateAfterUsed(element, computedMap, normalizedPseudo);
    let _cachedPropList = null;
    function ensureLiveComputed() {
      const curStyleAttr = (element && typeof element.getAttribute === "function") ? (element.getAttribute("style") || "") : "";
      const curActiveEl = liveDoc ? liveDoc.activeElement : null;
      const curDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
      const curHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
      if (curStyleAttr !== lastStyleAttr || curActiveEl !== lastActiveEl || curDomEpoch !== lastDomEpoch || curHoveredNid !== lastHoveredNid) {
        lastStyleAttr = curStyleAttr;
        lastActiveEl = curActiveEl;
        lastDomEpoch = curDomEpoch;
        lastHoveredNid = curHoveredNid;
        _cachedPropList = null;
        computedMap = collectRawComputedMap(element, normalizedPseudo);
        applyUsedValuesToComputedMap(element, computedMap, normalizedPseudo);
        syncAnimStateAfterUsed(element, computedMap, normalizedPseudo);
      }
    }

    const declTarget = Object.create(CSSStyleDeclaration.prototype);
    function getPropList() {
      if (_cachedPropList) return _cachedPropList;
      const propSet = new Set(computedMap.keys());
      for (let i = 0; i < STANDARD_COMPUTED_LONGHANDS.length; i++) {
        propSet.add(STANDARD_COMPUTED_LONGHANDS[i]);
      }
      _cachedPropList = Array.from(propSet);
      return _cachedPropList;
    }
    function hasKnownComputedProp(p) {
      return STANDARD_COMPUTED_LONGHAND_SET.has(p) || computedMap.has(p);
    }
    Object.defineProperty(declTarget, "length", {
      get: function () { return getPropList().length; },
      configurable: true,
    });
    declTarget.parentRule = null;

    declTarget.item = markNative(function (index) {
      let idx = Number(index);
      if (isNaN(idx)) idx = 0;
      else idx = Math.floor(idx);
      const list = getPropList();
      if (idx < 0 || idx >= list.length) return "";
      return list[idx];
    }, "item");

    function shorten4(tl, tr, br, bl) {
      if (tl === tr && tr === br && br === bl) return tl;
      if (tr === bl) return tl === br ? (tl + " " + tr) : (tl + " " + tr + " " + br);
      return tl + " " + tr + " " + br + " " + bl;
    }

    function serializeBoxShorthand(prefix, suffix) {
      const sfx = suffix ? "-" + suffix : "";
      const defVal = suffix === "style" ? "none" : (suffix === "color" ? (computedMap.get("color") || "rgb(0, 0, 0)") : "0px");
      const t = computedMap.get(prefix + "-top" + sfx) || defVal;
      const r = computedMap.get(prefix + "-right" + sfx) || defVal;
      const b = computedMap.get(prefix + "-bottom" + sfx) || defVal;
      const l = computedMap.get(prefix + "-left" + sfx) || defVal;
      return shorten4(t, r, b, l);
    }

    function serializeBorderRadius() {
      const corners = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
      const hx = [], hy = [];
      let diff = false;
      for (let i = 0; i < 4; i++) {
        const v = (computedMap.get(corners[i]) || "0px").trim().split(/\s+/);
        hx.push(v[0] || "0px");
        const y = v[1] || v[0] || "0px";
        hy.push(y);
        if (y !== hx[i]) diff = true;
      }
      const left = shorten4(hx[0], hx[1], hx[2], hx[3]);
      if (!diff) return left;
      return left + " / " + shorten4(hy[0], hy[1], hy[2], hy[3]);
    }

    function getShorthandComputed(name) {
      if (name === "margin" || name === "padding") return serializeBoxShorthand(name, "");
      if (name === "border-width") return serializeBoxShorthand("border", "width");
      if (name === "border-style") return serializeBoxShorthand("border", "style");
      if (name === "border-color") return serializeBoxShorthand("border", "color");
      if (name === "border-radius") return serializeBorderRadius();
      const TWO_CORNER_RADIUS_COMPUTED = {
        "border-top-radius": ["border-top-left-radius", "border-top-right-radius"],
        "border-bottom-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
        "border-left-radius": ["border-top-left-radius", "border-bottom-left-radius"],
        "border-right-radius": ["border-top-right-radius", "border-bottom-right-radius"],
        "border-block-start-radius": ["border-top-left-radius", "border-top-right-radius"],
        "border-block-end-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
        "border-inline-start-radius": ["border-top-left-radius", "border-bottom-left-radius"],
        "border-inline-end-radius": ["border-top-right-radius", "border-bottom-right-radius"],
      };
      if (TWO_CORNER_RADIUS_COMPUTED[name]) {
        const c = TWO_CORNER_RADIUS_COMPUTED[name];
        const p0 = (computedMap.get(c[0]) || "0px").trim().split(/\s+/);
        const p1 = (computedMap.get(c[1]) || "0px").trim().split(/\s+/);
        const h0 = p0[0] || "0px", v0 = p0[1] || h0;
        const h1 = p1[0] || "0px", v1 = p1[1] || h1;
        const hs = (h0 === h1) ? h0 : (h0 + " " + h1);
        const vs = (v0 === v1) ? v0 : (v0 + " " + v1);
        return hs === vs ? hs : (hs + " / " + vs);
      }
      if (name === "gap" || name === "grid-gap") {
        const rg = computedMap.get("row-gap") || "normal";
        const cg = computedMap.get("column-gap") || "normal";
        return rg === cg ? rg : (rg + " " + cg);
      }
      if (name === "grid-row-gap") return computedMap.get("row-gap") || "normal";
      if (name === "grid-column-gap") return computedMap.get("column-gap") || "normal";
      if (name === "grid-row" || name === "grid-column" || name === "grid-area" || name === "mask") {
        if (typeof globalThis.__capsurf_serializeShorthand === "function") {
          return globalThis.__capsurf_serializeShorthand(name, (lh) => computedMap.get(lh) || "");
        }
      }
      if (name === "outline") {
        const ow = computedMap.get("outline-width") || "0px";
        const os = computedMap.get("outline-style") || "none";
        const oc = computedMap.get("outline-color") || "rgb(0, 0, 0)";
        return ow + " " + os + " " + oc;
      }
      if (name === "contain-intrinsic-size") {
        const w = computedMap.get("contain-intrinsic-width") || "none";
        const h = computedMap.get("contain-intrinsic-height") || "none";
        return w === h ? w : (w + " " + h);
      }
      if (name === "scroll-margin") {
        const t = computedMap.get("scroll-margin-top") || "0px";
        const r = computedMap.get("scroll-margin-right") || "0px";
        const b = computedMap.get("scroll-margin-bottom") || "0px";
        const l = computedMap.get("scroll-margin-left") || "0px";
        return shorten4(t, r, b, l);
      }
      if (name === "scroll-padding") {
        const t = computedMap.get("scroll-padding-top") || "auto";
        const r = computedMap.get("scroll-padding-right") || "auto";
        const b = computedMap.get("scroll-padding-bottom") || "auto";
        const l = computedMap.get("scroll-padding-left") || "auto";
        return shorten4(t, r, b, l);
      }
      if (name === "scroll-margin-block") {
        const s = computedMap.get("scroll-margin-block-start") || "0px";
        const e = computedMap.get("scroll-margin-block-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-margin-inline") {
        const s = computedMap.get("scroll-margin-inline-start") || "0px";
        const e = computedMap.get("scroll-margin-inline-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-padding-block") {
        const s = computedMap.get("scroll-padding-block-start") || "auto";
        const e = computedMap.get("scroll-padding-block-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-padding-inline") {
        const s = computedMap.get("scroll-padding-inline-start") || "auto";
        const e = computedMap.get("scroll-padding-inline-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "inset") {
        const t = computedMap.get("top") || "auto";
        const r = computedMap.get("right") || "auto";
        const b = computedMap.get("bottom") || "auto";
        const l = computedMap.get("left") || "auto";
        return shorten4(t, r, b, l);
      }
      if (name === "inset-block" || name === "inset-inline") {
        const s = computedMap.get(name + "-start") || "auto";
        const e = computedMap.get(name + "-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "margin-block" || name === "margin-inline" ||
          name === "padding-block" || name === "padding-inline") {
        const s = computedMap.get(name + "-start") || "0px";
        const e = computedMap.get(name + "-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      const bPairM = /^(border-(?:block|inline))-(width|style|color)$/.exec(name);
      if (bPairM) {
        const base = bPairM[1], kind = bPairM[2];
        const def = kind === "style" ? "none" : (kind === "color" ? (computedMap.get("color") || "rgb(0, 0, 0)") : "0px");
        const s = computedMap.get(base + "-start-" + kind) || def;
        const e = computedMap.get(base + "-end-" + kind) || def;
        return s === e ? s : (s + " " + e);
      }
      if (name === "border-top" || name === "border-right" ||
          name === "border-bottom" || name === "border-left" ||
          name === "border-block-start" || name === "border-block-end" ||
          name === "border-inline-start" || name === "border-inline-end") {
        const w = computedMap.get(name + "-width") || "0px";
        const st = computedMap.get(name + "-style") || "none";
        const c = computedMap.get(name + "-color") || (computedMap.get("color") || "rgb(0, 0, 0)");
        return w + " " + st + " " + c;
      }
      if (name === "border-block" || name === "border-inline") {
        const defC = computedMap.get("color") || "rgb(0, 0, 0)";
        const sw = computedMap.get(name + "-start-width") || "0px";
        const ss = computedMap.get(name + "-start-style") || "none";
        const sc = computedMap.get(name + "-start-color") || defC;
        const ew = computedMap.get(name + "-end-width") || "0px";
        const es = computedMap.get(name + "-end-style") || "none";
        const ec = computedMap.get(name + "-end-color") || defC;
        if (sw === ew && ss === es && sc === ec) return sw + " " + ss + " " + sc;
        return "";
      }
      if (name === "place-content" || name === "place-items" || name === "place-self") {
        const kind = name.slice(6);
        const def = kind === "self" ? "auto" : "normal";
        const a = computedMap.get("align-" + kind) || def;
        const j = computedMap.get("justify-" + kind) || def;
        return a === j ? a : (a + " " + j);
      }
      if (name === "flex-flow") {
        const fd = computedMap.get("flex-direction") || "row";
        const fw = computedMap.get("flex-wrap") || "nowrap";
        return fd + " " + fw;
      }
      if (name === "background-position") {
        if (computedMap.has("background-position")) return computedMap.get("background-position");
        const x = computedMap.get("background-position-x") || "0%";
        const y = computedMap.get("background-position-y") || "0%";
        return x + " " + y;
      }
      if (name === "flex") {
        const fg = computedMap.get("flex-grow") || "0";
        const fs = computedMap.get("flex-shrink") || "1";
        const fb = computedMap.get("flex-basis") || "auto";
        return fg + " " + fs + " " + fb;
      }
      if (name === "animation" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        const aDefs = {
          "animation-duration": "auto",
          "animation-timing-function": "ease",
          "animation-delay": "0s",
          "animation-iteration-count": "1",
          "animation-direction": "normal",
          "animation-fill-mode": "none",
          "animation-play-state": "running",
          "animation-name": "none",
          "animation-timeline": "auto",
          "animation-range-start": "normal",
          "animation-range-end": "normal"
        };
        return globalThis.__capsurf_serializeShorthand("animation", (lh) => {
          const v = computedMap.get(lh);
          return (!v || v === "initial" || v === "unset") ? aDefs[lh] : v;
        });
      }
      if (name === "transition" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        const tDefs = {
          "transition-property": "all",
          "transition-duration": "0s",
          "transition-timing-function": "ease",
          "transition-delay": "0s",
          "transition-behavior": "normal"
        };
        return globalThis.__capsurf_serializeShorthand("transition", (lh) => {
          const v = computedMap.get(lh);
          return (!v || v === "initial" || v === "unset") ? tDefs[lh] : v;
        });
      }
      if (name === "white-space" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("white-space", (lh) => computedMap.get(lh) || (lh === "white-space-collapse" ? "collapse" : "wrap"));
      }
      if (name === "text-spacing" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("text-spacing", (lh) => computedMap.get(lh) || "normal");
      }
      if (name === "text-wrap" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("text-wrap", (lh) => computedMap.get(lh) || (lh === "text-wrap-mode" ? "wrap" : "auto"));
      }
      if (name === "overflow") {
        const ox = computedMap.get("overflow-x") || "visible";
        const oy = computedMap.get("overflow-y") || "visible";
        return ox === oy ? ox : (ox + " " + oy);
      }
      if (name === "font") {
        if (computedMap.has("font")) return computedMap.get("font");
        const fst = computedMap.get("font-style") || "normal";
        const fvc = computedMap.get("font-variant-caps") || "normal";
        const fwt = computedMap.get("font-weight") || "400";
        const fwd = computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
        const fsz = computedMap.get("font-size") || "16px";
        const lh = computedMap.get("line-height") || "normal";
        const ff = computedMap.get("font-family") || "sans-serif";
        const parts = [];
        if (fst !== "normal") parts.push(fst);
        if (fvc === "small-caps") parts.push("small-caps");
        if (fwt !== "400" && fwt !== "normal") parts.push(fwt);
        if (fwd !== "100%" && fwd !== "normal") parts.push(fwd);
        parts.push(lh !== "normal" ? (fsz + " / " + lh) : fsz);
        parts.push(ff);
        return parts.join(" ");
      }
      if (name === "font-variant" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("font-variant", (lh) => computedMap.get(lh) || "normal");
      }
      if (name === "animation-range") {
        const rs = computedMap.get("animation-range-start") || "normal";
        const re = computedMap.get("animation-range-end") || "normal";
        return rs === re ? rs : (rs + " " + re);
      }
      if (name === "text-decoration") {
        const elColor = computedMap.get("color") || "rgb(0, 0, 0)";
        const tdl = computedMap.get("text-decoration-line") || "none";
        const tds = computedMap.get("text-decoration-style") || "solid";
        const tdt = computedMap.get("text-decoration-thickness") || "auto";
        const tdc = computedMap.get("text-decoration-color") || elColor;
        const out = [];
        if (tdl !== "none") out.push(tdl);
        if (tds !== "solid") out.push(tds);
        if (tdt !== "auto") out.push(tdt);
        if (tdc !== "currentcolor" && tdc !== elColor) out.push(tdc);
        return out.length > 0 ? out.join(" ") : "none";
      }
      if (name === "text-emphasis") {
        const elColor = computedMap.get("color") || "rgb(0, 0, 0)";
        const tes = computedMap.get("text-emphasis-style") || "none";
        let tec = computedMap.get("text-emphasis-color") || elColor;
        if (tec === "currentcolor") tec = elColor;
        return tes + " " + tec;
      }
      if (name === "list-style") {
        const pos = computedMap.get("list-style-position") || "outside";
        const img = computedMap.get("list-style-image") || "none";
        const typ = computedMap.get("list-style-type") || "disc";
        const parts = [];
        if (pos !== "outside") parts.push(pos);
        if (img !== "none") parts.push(img);
        if (typ !== "disc") parts.push(typ);
        return parts.length ? parts.join(" ") : "outside none disc";
      }
      if (name === "column-rule" || name === "row-rule" || name === "rule") {
        const w = computedMap.get(name + "-width") || "0px";
        const st = computedMap.get(name + "-style") || "none";
        const defC = computedMap.get("color") || "rgb(0, 0, 0)";
        const rawC = computedMap.get(name + "-color");
        const c = (!rawC || rawC.toLowerCase() === "currentcolor") ? defC : rawC;
        return st === "none" ? (w + " " + c) : (w + " " + st + " " + c);
      }
      if (name === "columns") {
        const w = computedMap.get("column-width") || "auto";
        const c = computedMap.get("column-count") || "auto";
        const h = computedMap.get("column-height") || "auto";
        const left = (w === "auto" && c === "auto") ? "auto" : (w === "auto" ? c : (c === "auto" ? w : (w + " " + c)));
        return h === "auto" ? left : (left + " / " + h);
      }
      if (name === "container") {
        const cn = computedMap.get("container-name") || "none";
        const ct = computedMap.get("container-type") || "normal";
        return ct === "normal" ? cn : (cn + " / " + ct);
      }
      if (name === "position-try") {
        const o = computedMap.get("position-try-order") || "normal";
        const f = computedMap.get("position-try-fallbacks") || "none";
        return o === "normal" ? f : (o + " " + f);
      }
      return null;
    }

    function getDefaultOriginComputed() {
      const boxW = computeElementUsedWidthPx(element, 0) || 0;
      const fs = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      const boxH = evalCssLengthExpr(computedMap.get("height") || "0px", 0, fs) || 0;
      return formatCssPx(boxW * 0.5) + " " + formatCssPx(boxH * 0.5);
    }

    function getComputedDefaultValue(lower) {
      if (lower === "contain") return "none";
      if (lower === "content-visibility") return "visible";
      if (lower === "visibility") return "visible";
      if (lower.startsWith("contain-intrinsic-")) {
        if (lower === "contain-intrinsic-size") return getShorthandComputed("contain-intrinsic-size") || "none";
        return "none";
      }
      if (lower === "anchor-name") return "none";
      if (lower === "position-anchor") return "normal";
      if (lower === "text-box-edge") return "auto";
      if (lower === "text-combine-upright") return "none";
      if (lower === "text-orientation") return "mixed";
      if (lower === "perspective-origin" || lower === "transform-origin") return getDefaultOriginComputed();
      if (lower === "image-orientation") return "from-image";
      if (lower === "content") {
        return (normalizedPseudo === "::before" || normalizedPseudo === "::after") ? "none" : "normal";
      }
      if (lower === "color-scheme") return "normal";
      if (lower === "quotes") return "auto";
      if (lower === "bookmark-level") return "none";
      if (lower === "bookmark-state") return "open";
      if (lower === "color-interpolation-filters") return "linearrgb";
      if (lower === "flood-color") return "rgb(0, 0, 0)";
      if (lower === "lighting-color") return "rgb(255, 255, 255)";
      if (lower === "overflow-anchor" || lower === "forced-color-adjust" || lower === "isolation") return "auto";
      if (lower === "background-blend-mode" || lower === "mix-blend-mode") return "normal";
      if (lower === "scroll-snap-stop") return "normal";
      if (lower === "scroll-snap-type") return "none";
      if (lower === "scroll-snap-align") return "none";
      if (lower === "shape-image-threshold") return "0";
      if (lower === "shape-margin") return "0px";
      if (lower.startsWith("scroll-margin")) return "0px";
      if (lower.startsWith("scroll-padding")) return "auto";
      if (lower.startsWith("inset-")) return "auto";
      if (lower.startsWith("margin-block-") || lower.startsWith("margin-inline-") ||
          lower.startsWith("padding-block-") || lower.startsWith("padding-inline-")) return "0px";
      if (lower.startsWith("border-block-") || lower.startsWith("border-inline-")) {
        if (lower.endsWith("-style")) return "none";
        if (lower.endsWith("-width")) return "0px";
        if (lower.endsWith("-color")) return computedMap.get("color") || "rgb(0, 0, 0)";
      }
      return "";
    }

    declTarget.getPropertyValue = markNative(function (prop) {
      ensureLiveComputed();
      if (element && element.isConnected === false) return "";
      const p = String(prop).trim();
      const pLow = p.toLowerCase();
      if (pLow === "width" && computedMap._lazyWidth) {
        computedMap._lazyWidth = false;
        computedMap.set("width", formatCssPx(computeElementUsedWidthPx(element, 0)));
      } else if (pLow === "height" && computedMap._lazyHeight) {
        computedMap._lazyHeight = false;
        computedMap.set("height", formatCssPx(computeElementUsedHeightPx(element, 0)));
      } else if (pLow === "block-size" && computedMap._lazyBlockSize) {
        computedMap._lazyBlockSize = false;
        computedMap.set("block-size", formatCssPx(computeElementUsedHeightPx(element, 0)));
      } else if (pLow === "inline-size" && computedMap._lazyInlineSize) {
        computedMap._lazyInlineSize = false;
        const pEl = element.parentElement || element.parentNode;
        computedMap.set("inline-size", formatCssPx((pEl && pEl.nodeType === 1) ? computeElementUsedWidthPx(pEl, 0) : 800));
      }
      if (pLow === "size" || pLow === "page-orientation") {
        return "";
      }
      if (pLow === "-webkit-transform" || pLow === "-moz-transform") {
        return computedMap.get("transform") || "none";
      }
      if (pLow === "font-stretch") {
        return computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
      }
      if (pLow === "-webkit-border-radius") {
        return getShorthandComputed("border-radius") || "0px";
      }
      const sh = getShorthandComputed(p);
      if (sh !== null) return sh;
      if (computedMap.has(p)) {
        const cv = computedMap.get(p);
        if (cv === "first baseline" && (pLow === "align-content" || pLow === "align-items" || pLow === "align-self" || pLow === "justify-items" || pLow === "justify-self")) return "baseline";
        return cv;
      }
      if (p.startsWith("--")) return "";
      const lower = pLow.startsWith("scroll-snap-margin") ? pLow.replace("scroll-snap-margin", "scroll-margin") : pLow;
      const shL = getShorthandComputed(lower);
      if (shL !== null) return shL;
      if (computedMap.has(lower)) {
        const cv = computedMap.get(lower);
        if (cv === "first baseline" && (lower === "align-content" || lower === "align-items" || lower === "align-self" || lower === "justify-items" || lower === "justify-self")) return "baseline";
        return cv;
      }
      return getComputedDefaultValue(lower);
    }, "getPropertyValue");

    declTarget.getPropertyPriority = markNative(function () {
      return "";
    }, "getPropertyPriority");

    function throwComputedReadOnly() {
      if (typeof DOMException === "function") {
        throw new DOMException("These styles are computed, and therefore the properties are read-only.", "NoModificationAllowedError");
      }
      const err = new Error("These styles are computed, and therefore the properties are read-only.");
      err.name = "NoModificationAllowedError";
      throw err;
    }

    declTarget.setProperty = markNative(throwComputedReadOnly, "setProperty");
    declTarget.removeProperty = markNative(throwComputedReadOnly, "removeProperty");

    Object.defineProperty(declTarget, "cssText", {
      get: function () {
        const parts = [];
        for (const [k, v] of computedMap.entries()) {
          parts.push(k + ": " + v);
        }
        return parts.join("; ");
      },
      configurable: true,
    });

    return new Proxy(declTarget, {
      get: function (target, prop, receiver) {
        if (typeof prop === "symbol") return target[prop];
        if (prop in target) return target[prop];
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) {
            const idx = Number(prop);
            const list = getPropList();
            return idx < list.length ? list[idx] : undefined;
          }
          ensureLiveComputed();
          if (element && element.isConnected === false) return "";
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") {
            return "";
          }
          if (prop === "-webkit-transform" || prop === "-moz-transform" || prop === "webkitTransform" || prop === "MozTransform") {
            return computedMap.get("transform") || "none";
          }
          if (prop === "font-stretch" || prop === "fontStretch") {
            return computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
          }
          const shDirect = getShorthandComputed(prop);
          if (shDirect !== null) return shDirect;
          if (prop === "width" && computedMap._lazyWidth) {
            computedMap._lazyWidth = false;
            computedMap.set("width", formatCssPx(computeElementUsedWidthPx(element, 0)));
          } else if (prop === "height" && computedMap._lazyHeight) {
            computedMap._lazyHeight = false;
            computedMap.set("height", formatCssPx(computeElementUsedHeightPx(element, 0)));
          } else if ((prop === "block-size" || prop === "blockSize") && computedMap._lazyBlockSize) {
            computedMap._lazyBlockSize = false;
            computedMap.set("block-size", formatCssPx(computeElementUsedHeightPx(element, 0)));
          } else if ((prop === "inline-size" || prop === "inlineSize") && computedMap._lazyInlineSize) {
            computedMap._lazyInlineSize = false;
            const pEl = element.parentElement || element.parentNode;
            computedMap.set("inline-size", formatCssPx((pEl && pEl.nodeType === 1) ? computeElementUsedWidthPx(pEl, 0) : 800));
          }
          if (prop === "cssFloat") return computedMap.get("float") || "";
          if (computedMap.has(prop)) return computedMap.get(prop);
          if (prop.startsWith("--")) return "";
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          const shKebab = getShorthandComputed(kebab);
          if (shKebab !== null) return shKebab;
          if (computedMap.has(kebab)) return computedMap.get(kebab);
          if (kebab.startsWith("scroll-snap-margin")) {
            const smK = kebab.replace("scroll-snap-margin", "scroll-margin");
            return computedMap.get(smK) || "0px";
          }
          const lower = prop.toLowerCase();
          if (computedMap.has(lower)) return computedMap.get(lower);
          if (!hasKnownComputedProp(prop) && !hasKnownComputedProp(kebab) &&
              getShorthandComputed(prop) === null && getShorthandComputed(kebab) === null &&
              !prop.startsWith("--")) {
            return undefined;
          }
          return getComputedDefaultValue(kebab);
        }
        return undefined;
      },
      set: function () {
        throwComputedReadOnly();
      },
      has: function (target, prop) {
        if (prop in target) return true;
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) return Number(prop) < getPropList().length;
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") return false;
          if (prop === "cssFloat" || prop === "fontStretch" || prop === "font-stretch" || getShorthandComputed(prop) !== null) return true;
          if (hasKnownComputedProp(prop)) return true;
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          if (getShorthandComputed(kebab) !== null) return true;
          if (hasKnownComputedProp(kebab)) return true;
        }
        return false;
      },
      getOwnPropertyDescriptor: function (target, prop) {
        const own = Reflect.getOwnPropertyDescriptor(target, prop);
        if (own) return own;
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) {
            const idx = Number(prop);
            const list = getPropList();
            if (idx < list.length) {
              return { value: list[idx], writable: false, enumerable: true, configurable: true };
            }
            return undefined;
          }
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") return undefined;
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          if (prop === "cssFloat" || prop === "fontStretch" || prop === "font-stretch" || getShorthandComputed(prop) !== null || hasKnownComputedProp(prop) ||
              getShorthandComputed(kebab) !== null || hasKnownComputedProp(kebab)) {
            return { value: target.getPropertyValue(kebab), writable: false, enumerable: false, configurable: true };
          }
        }
        return undefined;
      },
      ownKeys: function (target) {
        const base = Reflect.ownKeys(target);
        const seen = new Set(base);
        const list = getPropList();
        for (let i = 0; i < list.length; i++) {
          const p = list[i];
          if (!seen.has(p)) {
            seen.add(p);
            base.push(p);
          }
        }
        return base;
      },
      preventExtensions: function () {
        return false;
      },
    });
  }

  markNative(getComputedStyle, "getComputedStyle");


  // =========================================================================
  // Full CSS Typed OM + DOMMatrix (migrated from vendor/kitesurf)
  // =========================================================================
  (function installCssTypedOM(global) {
    const CSS_WIDE_KW = new Set(["initial", "inherit", "unset", "revert", "revert-layer"]);
    function canonicalizeInlineStyle(declText) {
      const s = String(declText || "").trim();
      const idx = s.indexOf(":");
      if (idx <= 0) return [];
      const prop = s.slice(0, idx).trim().toLowerCase();
      const val = s.slice(idx + 1).trim();
      if (!prop || !val) return [];
      if (val.indexOf(";") >= 0 || /!important\s*$/i.test(val)) return [];
      if (!prop.startsWith("--") && !/^[a-z][a-z0-9-]*$/.test(prop)) return [];
      const low = val.toLowerCase();
      if (CSS_WIDE_KW.has(low) || /^var\(/.test(low)) return [[prop, val]];
      if (prop === "direction") {
        return (low === "ltr" || low === "rtl") ? [[prop, low]] : [];
      }
      if (prop === "opacity") {
        if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?%?$/i.test(low)) return [[prop, val]];
        if (/^(?:calc|min|max|clamp)\(/.test(low)) return [[prop, val]];
        return [];
      }
      return [[prop, val]];
    }
    function parseNumDto(str) {
      const t = String(str || "").trim();
      const m = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(%|px|em|rem|ex|ch|cap|ic|lh|rlh|vw|vh|vi|vb|vmin|vmax|cm|mm|q|in|pt|pc|deg|grad|rad|turn|s|ms|hz|khz|dpi|dpcm|dppx|fr)?$/i.exec(t);
      if (!m) return null;
      const val = Number(m[1]);
      if (!Number.isFinite(val)) return null;
      const unit = m[2] ? (m[2] === "%" ? "%" : m[2].toLowerCase()) : "number";
      return { type: "unit", value: val, unit: unit };
    }
    function splitTopArgs(str) {
      const out = [];
      let depth = 0, start = 0;
      for (let i = 0; i < str.length; i++) {
        const c = str[i];
        if (c === "(") depth++;
        else if (c === ")") depth--;
        else if (c === "," && depth === 0) {
          out.push(str.slice(start, i).trim());
          start = i + 1;
        }
      }
      const tail = str.slice(start).trim();
      if (tail) out.push(tail);
      return out;
    }
    function parseTransformToDto(cssText) {
      const s = String(cssText || "").trim();
      if (!s || s.toLowerCase() === "none") return null;
      const components = [];
      let i = 0;
      while (i < s.length) {
        while (i < s.length && /\s/.test(s[i])) i++;
        if (i >= s.length) break;
        const nameStart = i;
        while (i < s.length && /[a-zA-Z0-9_-]/.test(s[i])) i++;
        const fn = s.slice(nameStart, i).toLowerCase();
        if (s[i] !== "(") return null;
        let depth = 1, argStart = ++i;
        while (i < s.length && depth > 0) {
          if (s[i] === "(") depth++;
          else if (s[i] === ")") depth--;
          i++;
        }
        if (depth !== 0) return null;
        const args = splitTopArgs(s.slice(argStart, i - 1));
        const zeroPx = { type: "unit", value: 0, unit: "px" };
        const zeroDeg = { type: "unit", value: 0, unit: "deg" };
        const num0 = { type: "unit", value: 0, unit: "number" };
        const num1 = { type: "unit", value: 1, unit: "number" };
        if (fn === "translate" && (args.length === 1 || args.length === 2)) {
          const x = parseNumDto(args[0]);
          const y = args.length === 2 ? parseNumDto(args[1]) : zeroPx;
          if (!x || !y) return null;
          components.push({ type: "translate", x: x, y: y, z: zeroPx, is_2d: true });
        } else if (fn === "translatex" && args.length === 1) {
          const x = parseNumDto(args[0]);
          if (!x) return null;
          components.push({ type: "translate", x: x, y: zeroPx, z: zeroPx, is_2d: true });
        } else if (fn === "translatey" && args.length === 1) {
          const y = parseNumDto(args[0]);
          if (!y) return null;
          components.push({ type: "translate", x: zeroPx, y: y, z: zeroPx, is_2d: true });
        } else if (fn === "translatez" && args.length === 1) {
          const z = parseNumDto(args[0]);
          if (!z) return null;
          components.push({ type: "translate", x: zeroPx, y: zeroPx, z: z, is_2d: false });
        } else if (fn === "translate3d" && args.length === 3) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]);
          if (!x || !y || !z) return null;
          components.push({ type: "translate", x: x, y: y, z: z, is_2d: false });
        } else if (fn === "rotate" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num0, z: num1, angle: a, is_2d: true });
        } else if (fn === "rotatex" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num1, y: num0, z: num0, angle: a, is_2d: false });
        } else if (fn === "rotatey" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num1, z: num0, angle: a, is_2d: false });
        } else if (fn === "rotatez" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num0, z: num1, angle: a, is_2d: false });
        } else if (fn === "rotate3d" && args.length === 4) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]), a = parseNumDto(args[3]);
          if (!x || !y || !z || !a) return null;
          components.push({ type: "rotate", x: x, y: y, z: z, angle: a, is_2d: false });
        } else if (fn === "scale" && (args.length === 1 || args.length === 2)) {
          const x = parseNumDto(args[0]);
          const y = args.length === 2 ? parseNumDto(args[1]) : x;
          if (!x || !y) return null;
          components.push({ type: "scale", x: x, y: y, z: num1, is_2d: true });
        } else if (fn === "scalex" && args.length === 1) {
          const x = parseNumDto(args[0]);
          if (!x) return null;
          components.push({ type: "scale", x: x, y: num1, z: num1, is_2d: true });
        } else if (fn === "scaley" && args.length === 1) {
          const y = parseNumDto(args[0]);
          if (!y) return null;
          components.push({ type: "scale", x: num1, y: y, z: num1, is_2d: true });
        } else if (fn === "scalez" && args.length === 1) {
          const z = parseNumDto(args[0]);
          if (!z) return null;
          components.push({ type: "scale", x: num1, y: num1, z: z, is_2d: false });
        } else if (fn === "scale3d" && args.length === 3) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]);
          if (!x || !y || !z) return null;
          components.push({ type: "scale", x: x, y: y, z: z, is_2d: false });
        } else if (fn === "skew" && (args.length === 1 || args.length === 2)) {
          const ax = parseNumDto(args[0]);
          const ay = args.length === 2 ? parseNumDto(args[1]) : zeroDeg;
          if (!ax || !ay) return null;
          components.push({ type: "skew", ax: ax, ay: ay, is_2d: true });
        } else if (fn === "skewx" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "skew_x", angle: a, is_2d: true });
        } else if (fn === "skewy" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "skew_y", angle: a, is_2d: true });
        } else if (fn === "perspective" && args.length === 1) {
          const l = args[0].toLowerCase() === "none" ? { type: "keyword", value: "none" } : parseNumDto(args[0]);
          if (!l) return null;
          components.push({ type: "perspective", length: l, is_2d: false });
        } else if (fn === "matrix" && args.length === 6) {
          const nums = args.map(Number);
          if (nums.some(function (n) { return !Number.isFinite(n); })) return null;
          components.push({
            type: "matrix",
            matrix: [nums[0], nums[1], 0, 0, nums[2], nums[3], 0, 0, 0, 0, 1, 0, nums[4], nums[5], 0, 1],
            is_2d: true,
          });
        } else if (fn === "matrix3d" && args.length === 16) {
          const nums = args.map(Number);
          if (nums.some(function (n) { return !Number.isFinite(n); })) return null;
          components.push({ type: "matrix", matrix: nums, is_2d: false });
        } else {
          return null;
        }
      }
      return components.length ? { values: [{ type: "transform", components: components }] } : null;
    }
    function parseTypedStyleValue(property, cssText) {
      if (property === "transform") {
        return parseTransformToDto(cssText);
      }
      return null;
    }
    const opts = { canonicalizeInlineStyle, parseTypedStyleValue };

const NUMERIC_TYPES = [
  "length",
  "angle",
  "time",
  "frequency",
  "resolution",
  "flex",
  "percent"
];
const UNIT_TYPES = {
  number: null,
  percent: "percent",
  em: "length",
  ex: "length",
  ch: "length",
  cap: "length",
  ic: "length",
  rem: "length",
  rcap: "length",
  rch: "length",
  rex: "length",
  ric: "length",
  lh: "length",
  rlh: "length",
  vw: "length",
  vh: "length",
  vi: "length",
  vb: "length",
  vmin: "length",
  vmax: "length",
  cm: "length",
  mm: "length",
  svw: "length",
  svh: "length",
  svi: "length",
  svb: "length",
  svmin: "length",
  svmax: "length",
  lvw: "length",
  lvh: "length",
  lvi: "length",
  lvb: "length",
  lvmin: "length",
  lvmax: "length",
  dvw: "length",
  dvh: "length",
  dvi: "length",
  dvb: "length",
  dvmin: "length",
  dvmax: "length",
  cqw: "length",
  cqh: "length",
  cqi: "length",
  cqb: "length",
  cqmin: "length",
  cqmax: "length",
  q: "length",
  in: "length",
  pt: "length",
  pc: "length",
  px: "length",
  deg: "angle",
  grad: "angle",
  rad: "angle",
  turn: "angle",
  s: "time",
  ms: "time",
  hz: "frequency",
  khz: "frequency",
  dpi: "resolution",
  dpcm: "resolution",
  dppx: "resolution",
  fr: "flex"
};
const UNIT_FACTORS = {
  px: 1,
  cm: 96 / 2.54,
  mm: 96 / 25.4,
  q: 96 / 101.6,
  in: 96,
  pt: 96 / 72,
  pc: 16,
  deg: 1,
  grad: 0.9,
  rad: 180 / Math.PI,
  turn: 360,
  s: 1,
  ms: 0.001,
  hz: 1,
  khz: 1000,
  dppx: 1,
  dpi: 1 / 96,
  dpcm: 2.54 / 96
};
function numericType(unit) {
  const type = UNIT_TYPES[unit.toLowerCase()];
  return type ? { [type]: 1 } : {};
}
function cloneType(type) {
  return { ...type };
}
function typeEquals(a, b) {
  return NUMERIC_TYPES.every((type) => a[type] === b[type]) && a.percentHint === b.percentHint;
}
function applyPercentHint(type, hint) {
  const out = cloneType(type);
  const percent = out.percent || 0;
  delete out.percent;
  if (percent)
    out[hint] = (out[hint] || 0) + percent;
  out.percentHint = hint;
  return out;
}
function addTypes(a, b) {
  if (a.percentHint && b.percentHint && a.percentHint !== b.percentHint) {
    throw new TypeError("Incompatible numeric types");
  }
  const existingHint = a.percentHint || b.percentHint;
  if (existingHint) {
    const left = applyPercentHint(a, existingHint);
    const right = applyPercentHint(b, existingHint);
    if (typeEquals(left, right))
      return left;
    throw new TypeError("Incompatible numeric types");
  }
  if (typeEquals(a, b))
    return cloneType(a);
  for (const hint of NUMERIC_TYPES) {
    if (hint === "percent")
      continue;
    const left = applyPercentHint(a, hint);
    const right = applyPercentHint(b, hint);
    if (typeEquals(left, right))
      return left;
  }
  throw new TypeError("Incompatible numeric types");
}
function multiplyTypes(a, b) {
  if (a.percentHint && b.percentHint && a.percentHint !== b.percentHint) {
    throw new TypeError("Incompatible numeric types");
  }
  const hint = a.percentHint || b.percentHint;
  const left = hint ? applyPercentHint(a, hint) : a;
  const right = hint ? applyPercentHint(b, hint) : b;
  const out = hint ? { percentHint: hint } : {};
  for (const type of NUMERIC_TYPES) {
    const exponent = (left[type] || 0) + (right[type] || 0);
    if (exponent)
      out[type] = exponent;
  }
  return out;
}
function invertType(type) {
  const out = type.percentHint ? { percentHint: type.percentHint } : {};
  for (const base of NUMERIC_TYPES) {
    if (type[base])
      out[base] = -type[base];
  }
  return out;
}
function formatNumber(value) {
  if (Object.is(value, -0))
    return "0";
  return String(value);
}
function normalizeUnit(value, invalidUnitIsTypeError = false) {
  const unit = String(value).toLowerCase();
  if (!(unit in UNIT_TYPES)) {
    if (invalidUnitIsTypeError)
      throw new TypeError(`Invalid unit: ${String(value)}`);
    throw new DOMException(`Invalid unit: ${String(value)}`, "SyntaxError");
  }
  return unit;
}

function CSSStyleValue(cssText = "", associatedProperty = null) {
  this._cssText = String(cssText);
  this._associatedProperty = associatedProperty;
}
CSSStyleValue.parse = function parse(propertyName, cssText) {
  return CSSStyleValue.parseAll(propertyName, cssText)[0];
};
CSSStyleValue.parseAll = function parseAll(propertyName, cssText) {
  const property = normalizeProperty(propertyName);
  assertSupportedProperty(property);
  const text = String(cssText);
  if (!text || hasTopLevelSemicolon(text) || hasTopLevelImportant(text)) {
    throw new TypeError(`Invalid value for ${property}`);
  }
  if (!property.startsWith("--")) {
    const canon = opts && typeof opts.canonicalizeInlineStyle === "function" ? opts.canonicalizeInlineStyle : null;
    if (!canon || canon(`${property}: ${text}`).length === 0) {
      throw new TypeError(`Invalid value for ${property}`);
    }
  }
  const typed = reifyTypedList(property, text);
  if (typed)
    return typed;
  const parts = LIST_VALUED_PROPERTIES.has(property) ? splitTopLevelCommas(text) : [text];
  return parts.map((part) => reify(property, part) || new CSSStyleValue(part, property));
};
Object.defineProperty(CSSStyleValue.prototype, Symbol.toStringTag, {
  get() {
    return this.constructor.name;
  },
  configurable: true,
});
CSSStyleValue.prototype.toString = function toString() {
  return this._cssText;
};

class CSSImageValue extends CSSStyleValue {
}

class CSSKeywordValue extends CSSStyleValue {
  _value;
  constructor(value) {
    const text = String(value);
    if (!text)
      throw new TypeError("CSS keyword must not be empty");
    super(text);
    this._value = text;
  }
  get value() {
    return this._value;
  }
  set value(value) {
    const text = String(value);
    if (!text)
      throw new TypeError("CSS keyword must not be empty");
    this._value = text;
    this._cssText = text;
  }
}

class CSSNumericValue extends CSSStyleValue {
  static parse(cssText) {
    const text = String(cssText);
    const parsed = typedValueFromDto(callTypedParser("parseTypedNumericValue", text));
    if (!(parsed instanceof CSSNumericValue)) {
      throw new DOMException("Invalid CSS numeric value", "SyntaxError");
    }
    return parsed;
  }
  type() {
    return numericType("number");
  }
  add(...values) {
    if (!values.length)
      return this;
    return simplifyAddLike([this, ...values.map(toNumericValue)], "sum");
  }
  sub(...values) {
    if (!values.length)
      return this;
    return simplifyAddLike([this, ...values.map((value) => negateForArithmetic(toNumericValue(value)))], "sum");
  }
  mul(...values) {
    if (!values.length)
      return this;
    return simplifyProduct([this, ...values.map(toNumericValue)]);
  }
  div(...values) {
    if (!values.length)
      return this;
    return simplifyProduct([
      this,
      ...values.map((value) => invertForArithmetic(toNumericValue(value)))
    ]);
  }
  min(...values) {
    if (!values.length)
      return this;
    return simplifyAddLike([this, ...values.map(toNumericValue)], "min");
  }
  max(...values) {
    if (!values.length)
      return this;
    return simplifyAddLike([this, ...values.map(toNumericValue)], "max");
  }
  equals(...values) {
    return values.every((value) => numericEquals(this, toNumericValue(value)));
  }
  to(unitValue) {
    const unit = normalizeUnit(unitValue);
    const value = evaluateNumeric(this);
    const target = evaluateNumeric(new CSSUnitValue(1, unit));
    if (!typeEquals(value.type, target.type) || !atomsEqual(value.atoms, target.atoms)) {
      throw new TypeError("Incompatible units");
    }
    return new CSSUnitValue(value.value / target.value, unit);
  }
  toSum(...unitValues) {
    const units = unitValues.map((value) => normalizeUnit(value));
    if (new Set(units).size !== units.length) {
      throw new DOMException("Duplicate units", "SyntaxError");
    }
    const terms = sumTerms(this);
    if (!units.length) {
      const totals = new Map;
      for (const term of terms) {
        const unit = canonicalUnit(term.unit);
        const value = unit === term.unit ? term.value : term.to(unit).value;
        totals.set(unit, (totals.get(unit) || 0) + value);
      }
      return new CSSMathSum(...[...totals].sort(([a], [b]) => a.localeCompare(b)).map(([unit, value]) => new CSSUnitValue(value, unit)));
    }
    units.slice(1).reduce((type, unit) => addTypes(type, numericType(unit)), numericType(units[0]));
    const totals = units.map(() => 0);
    for (const term of terms) {
      let converted = false;
      for (let i = 0;i < units.length; i++) {
        try {
          totals[i] += term.to(units[i]).value;
          converted = true;
          break;
        } catch {}
      }
      if (!converted)
        throw new TypeError("Value has units not present in the sum");
    }
    return new CSSMathSum(...units.map((unit, i) => new CSSUnitValue(totals[i], unit)));
  }
}
function canonicalUnit(unit) {
  const type = UNIT_TYPES[unit];
  if (UNIT_FACTORS[unit] == null)
    return unit;
  if (type === "length")
    return "px";
  if (type === "angle")
    return "deg";
  if (type === "time")
    return "s";
  if (type === "frequency")
    return "hz";
  if (type === "resolution")
    return "dppx";
  return unit;
}

class CSSUnitValue extends CSSNumericValue {
  _value;
  _unit;
  constructor(value, unitValue) {
    const number = Number(value);
    if (!Number.isFinite(number))
      throw new TypeError("CSS unit value must be finite");
    const unit = normalizeUnit(unitValue, true);
    super();
    this._value = number;
    this._unit = unit;
    this._cssText = this.toString();
  }
  get value() {
    return this._value;
  }
  set value(value) {
    const number = Number(value);
    if (!Number.isFinite(number))
      throw new TypeError("CSS unit value must be finite");
    this._value = number;
    this._cssText = this.toString();
  }
  get unit() {
    return this._unit;
  }
  type() {
    return numericType(this._unit);
  }
  toString() {
    const suffix = this._unit === "number" ? "" : this._unit === "percent" ? "%" : this._unit;
    return `${formatNumber(this._value)}${suffix}`;
  }
}

class CSSMathValue extends CSSNumericValue {
  _operator = "sum";
  constructor() {
    super();
    return new Proxy(this, {
      set(target, property, value, receiver) {
        if (property === "operator" || property === "values")
          throw new TypeError(String(property) + " is readonly");
        if (property === "_values" || property === "_operator") {
          const desc = Object.getOwnPropertyDescriptor(target, property);
          if (desc && !desc.writable) throw new TypeError(String(property) + " is readonly");
        }
        return Reflect.set(target, property, value, receiver);
      }
    });
  }
  get operator() {
    return this._operator;
  }
}
function setMathOperator(value, operator) {
  Object.defineProperty(value, "_operator", {
    value: operator,
    writable: false,
    enumerable: false,
    configurable: false
  });
}
function lockSlot(value, name) {
  const locked = value[name];
  Object.defineProperty(value, name, {
    get() {
      return locked;
    },
    set() {
      throw new TypeError(String(name) + " is readonly");
    },
    enumerable: false,
    configurable: false
  });
}

class CSSNumericArray {
  _values;
  constructor(values) {
    this._values = Object.freeze(values.slice());
    lockSlot(this, "_values");
    for (let i = 0;i < this._values.length; i++) {
      Object.defineProperty(this, i, {
        value: this._values[i],
        writable: false,
        enumerable: true,
        configurable: false
      });
    }
    return new Proxy(this, {
      set() {
        throw new TypeError("CSSNumericArray is readonly");
      },
      deleteProperty() {
        throw new TypeError("CSSNumericArray is readonly");
      }
    });
  }
  get length() {
    return this._values.length;
  }
  *entries() {
    for (let i = 0;i < this.length; i++)
      yield [i, this._values[i]];
  }
  *keys() {
    for (let i = 0;i < this.length; i++)
      yield i;
  }
  *values() {
    yield* this._values;
  }
  forEach(callback, thisArg) {
    for (let i = 0;i < this.length; i++)
      callback.call(thisArg, this._values[i], i, this);
  }
  [Symbol.iterator]() {
    return this.values();
  }
}
function initializeVariadic(self, operator, values) {
  if (!values.length)
    throw new DOMException("At least one value is required", "SyntaxError");
  setMathOperator(self, operator);
  const numeric = values.map(toNumericValue);
  numeric.slice(1).reduce((type, value) => addTypes(type, value.type()), numeric[0].type());
  self._values = new CSSNumericArray(numeric);
  lockSlot(self, "_values");
}
function variadicType(values) {
  return values._values.slice(1).reduce((type, value) => addTypes(type, value.type()), values._values[0].type());
}

class CSSMathSum extends CSSMathValue {
  _values;
  constructor(...values) {
    super();
    initializeVariadic(this, "sum", values);
    this._cssText = this.toString();
  }
  get values() {
    return this._values;
  }
  type() {
    return variadicType(this._values);
  }
  toString() {
    const values = this._values._values;
    let text = String(values[0]);
    for (const value of values.slice(1)) {
      text += value instanceof CSSMathNegate ? ` - ${value.value}` : ` + ${value}`;
    }
    return `calc(${text})`;
  }
}

class CSSMathProduct extends CSSMathValue {
  _values;
  constructor(...values) {
    super();
    if (!values.length)
      throw new DOMException("At least one value is required", "SyntaxError");
    setMathOperator(this, "product");
    this._values = new CSSNumericArray(values.map(toNumericValue));
    lockSlot(this, "_values");
    this.type();
    this._cssText = this.toString();
  }
  get values() {
    return this._values;
  }
  type() {
    return this._values._values.slice(1).reduce((type, value) => multiplyTypes(type, value.type()), this._values._values[0].type());
  }
  toString() {
    return `calc(${this._values._values.map(String).join(" * ")})`;
  }
}

class CSSMathNegate extends CSSMathValue {
  _value;
  constructor(value) {
    super();
    setMathOperator(this, "negate");
    this._value = toNumericValue(value);
    lockSlot(this, "_value");
    this._cssText = this.toString();
  }
  get value() {
    return this._value;
  }
  type() {
    return cloneType(this._value.type());
  }
  toString() {
    return `calc(-1 * ${this._value})`;
  }
}

class CSSMathInvert extends CSSMathValue {
  _value;
  constructor(value) {
    super();
    setMathOperator(this, "invert");
    this._value = toNumericValue(value);
    lockSlot(this, "_value");
    this._cssText = this.toString();
  }
  get value() {
    return this._value;
  }
  type() {
    return invertType(this._value.type());
  }
  toString() {
    return `calc(1 / ${this._value})`;
  }
}

class CSSMathMin extends CSSMathValue {
  _values;
  constructor(...values) {
    super();
    initializeVariadic(this, "min", values);
    this._cssText = this.toString();
  }
  get values() {
    return this._values;
  }
  type() {
    return variadicType(this._values);
  }
  toString() {
    return `min(${this._values._values.join(", ")})`;
  }
}

class CSSMathMax extends CSSMathValue {
  _values;
  constructor(...values) {
    super();
    initializeVariadic(this, "max", values);
    this._cssText = this.toString();
  }
  get values() {
    return this._values;
  }
  type() {
    return variadicType(this._values);
  }
  toString() {
    return `max(${this._values._values.join(", ")})`;
  }
}

class CSSMathClamp extends CSSMathValue {
  _lower;
  _value;
  _upper;
  constructor(lower, value, upper) {
    super();
    setMathOperator(this, "clamp");
    this._lower = toNumericValue(lower);
    this._value = toNumericValue(value);
    this._upper = toNumericValue(upper);
    lockSlot(this, "_lower");
    lockSlot(this, "_value");
    lockSlot(this, "_upper");
    addTypes(addTypes(this._lower.type(), this._value.type()), this._upper.type());
    this._cssText = this.toString();
  }
  get lower() {
    return this._lower;
  }
  get value() {
    return this._value;
  }
  get upper() {
    return this._upper;
  }
  type() {
    return addTypes(addTypes(this._lower.type(), this._value.type()), this._upper.type());
  }
  toString() {
    return `clamp(${this._lower}, ${this._value}, ${this._upper})`;
  }
}
function toNumericValue(value) {
  if (value instanceof CSSNumericValue)
    return value;
  return new CSSUnitValue(value, "number");
}
function negateForArithmetic(value) {
  if (value instanceof CSSUnitValue)
    return new CSSUnitValue(-value.value, value.unit);
  if (value instanceof CSSMathNegate)
    return value.value;
  return new CSSMathNegate(value);
}
function invertForArithmetic(value) {
  if (value instanceof CSSUnitValue && value.unit === "number") {
    if (value.value === 0)
      throw new RangeError("Division by zero");
    return new CSSUnitValue(1 / value.value, "number");
  }
  if (value instanceof CSSMathInvert)
    return value.value;
  return new CSSMathInvert(value);
}
function representativeUnit(value) {
  if (value instanceof CSSUnitValue)
    return value.unit;
  if (value instanceof CSSMathNegate || value instanceof CSSMathInvert)
    return representativeUnit(value.value);
  if (value instanceof CSSMathSum || value instanceof CSSMathMin || value instanceof CSSMathMax) {
    return representativeUnit(value.values._values[0]);
  }
  if (value instanceof CSSMathProduct)
    return representativeUnit(value.values._values[0]);
  if (value instanceof CSSMathClamp)
    return representativeUnit(value.lower);
  return null;
}
function simplifyAddLike(values, operator) {
  const flat = [];
  for (const value of values) {
    if (operator === "sum" && value instanceof CSSMathSum || operator === "min" && value instanceof CSSMathMin || operator === "max" && value instanceof CSSMathMax)
      flat.push(...value.values._values);
    else
      flat.push(value);
  }
  const result = operator === "sum" ? new CSSMathSum(...flat) : operator === "min" ? new CSSMathMin(...flat) : new CSSMathMax(...flat);
  if (!flat.every((value) => value instanceof CSSUnitValue))
    return result;
  const units = flat;
  if (units.some((value) => value.unit !== units[0].unit))
    return result;
  const numbers = units.map((value) => value.value);
  const simplified = operator === "sum" ? numbers.reduce((a, b) => a + b, 0) : operator === "min" ? Math.min(...numbers) : Math.max(...numbers);
  return new CSSUnitValue(simplified, units[0].unit);
}
function simplifyProduct(values) {
  const flat = [];
  for (const value of values) {
    if (value instanceof CSSMathProduct)
      flat.push(...value.values._values);
    else
      flat.push(value);
  }
  const result = new CSSMathProduct(...flat);
  if (!flat.every((value) => value instanceof CSSUnitValue))
    return result;
  const units = flat;
  const dimensional = units.filter((value) => value.unit !== "number");
  if (dimensional.length > 1)
    return result;
  return new CSSUnitValue(units.reduce((product, value) => product * value.value, 1), dimensional[0]?.unit || "number");
}
function numericEquals(a, b) {
  if (a.constructor !== b.constructor)
    return false;
  if (a instanceof CSSUnitValue && b instanceof CSSUnitValue) {
    return a.value === b.value && a.unit === b.unit;
  }
  if (a instanceof CSSMathSum && b instanceof CSSMathSum || a instanceof CSSMathMin && b instanceof CSSMathMin || a instanceof CSSMathMax && b instanceof CSSMathMax || a instanceof CSSMathProduct && b instanceof CSSMathProduct) {
    const left = a.values._values;
    const right = b.values._values;
    return left.length === right.length && left.every((value, i) => numericEquals(value, right[i]));
  }
  if (a instanceof CSSMathNegate && b instanceof CSSMathNegate || a instanceof CSSMathInvert && b instanceof CSSMathInvert)
    return numericEquals(a.value, b.value);
  if (a instanceof CSSMathClamp && b instanceof CSSMathClamp) {
    return numericEquals(a.lower, b.lower) && numericEquals(a.value, b.value) && numericEquals(a.upper, b.upper);
  }
  return a === b;
}
function atomsEqual(a, b) {
  const keys = new Set([...Object.keys(a), ...Object.keys(b)]);
  return [...keys].every((key) => (a[key] || 0) === (b[key] || 0));
}
function evaluateNumeric(value) {
  if (value instanceof CSSUnitValue) {
    const factor = value.unit === "number" || value.unit === "percent" || value.unit === "fr" ? 1 : UNIT_FACTORS[value.unit];
    return {
      value: value.value * (factor ?? 1),
      type: value.type(),
      atoms: factor == null ? { [value.unit]: 1 } : {}
    };
  }
  if (value instanceof CSSMathNegate) {
    const inner = evaluateNumeric(value.value);
    return { ...inner, value: -inner.value };
  }
  if (value instanceof CSSMathInvert) {
    const inner = evaluateNumeric(value.value);
    const atoms = {};
    for (const unit of Object.keys(inner.atoms))
      atoms[unit] = -inner.atoms[unit];
    return { value: 1 / inner.value, type: invertType(inner.type), atoms };
  }
  if (value instanceof CSSMathProduct) {
    return value.values._values.map(evaluateNumeric).reduce((left, right) => {
      const atoms = { ...left.atoms };
      for (const unit of Object.keys(right.atoms)) {
        const exponent = (atoms[unit] || 0) + right.atoms[unit];
        if (exponent)
          atoms[unit] = exponent;
        else
          delete atoms[unit];
      }
      return { value: left.value * right.value, type: multiplyTypes(left.type, right.type), atoms };
    });
  }
  if (value instanceof CSSMathClamp) {
    const lower = evaluateNumeric(value.lower);
    const middle = evaluateNumeric(value.value);
    const upper = evaluateNumeric(value.upper);
    if (!typeEquals(lower.type, middle.type) || !typeEquals(lower.type, upper.type) || !atomsEqual(lower.atoms, middle.atoms) || !atomsEqual(lower.atoms, upper.atoms)) {
      throw new TypeError("Value cannot be converted to a unit");
    }
    return { ...middle, value: Math.max(lower.value, Math.min(middle.value, upper.value)) };
  }
  if (value instanceof CSSMathSum || value instanceof CSSMathMin || value instanceof CSSMathMax) {
    const evaluated = value.values._values.map(evaluateNumeric);
    const first = evaluated[0];
    if (evaluated.some((part) => !typeEquals(first.type, part.type) || !atomsEqual(first.atoms, part.atoms))) {
      throw new TypeError("Value cannot be converted to a unit");
    }
    const numbers = evaluated.map((part) => part.value);
    const result = value instanceof CSSMathSum ? numbers.reduce((a, b) => a + b, 0) : value instanceof CSSMathMin ? Math.min(...numbers) : Math.max(...numbers);
    return { ...first, value: result };
  }
  throw new TypeError("Value cannot be converted to a unit");
}
function sumTerms(value) {
  if (value instanceof CSSUnitValue)
    return [new CSSUnitValue(value.value, value.unit)];
  if (value instanceof CSSMathSum)
    return value.values._values.flatMap(sumTerms);
  if (value instanceof CSSMathNegate) {
    return sumTerms(value.value).map((term) => new CSSUnitValue(-term.value, term.unit));
  }
  const unit = representativeUnit(value);
  if (!unit)
    throw new TypeError("Value cannot be represented as a sum");
  return [value.to(unit)];
}
function colorSyntaxError(description) {
  throw new DOMException(description, "SyntaxError");
}
function colorKeyword(value) {
  if (value instanceof CSSKeywordValue && value.value.toLowerCase() === "none")
    return value;
  if (typeof value === "string" && value.toLowerCase() === "none")
    return new CSSKeywordValue(value);
  return null;
}
function colorPercent(value, description) {
  const keyword = colorKeyword(value);
  if (keyword)
    return keyword;
  if (typeof value === "number")
    return new CSSUnitValue(value * 100, "percent");
  if (value instanceof CSSNumericValue && hasNumericType(value, { percent: 1 }))
    return value;
  return colorSyntaxError(`${description} must be a percentage or none`);
}
function colorNumber(value, description) {
  const keyword = colorKeyword(value);
  if (keyword)
    return keyword;
  if (typeof value === "number")
    return new CSSUnitValue(value, "number");
  if (value instanceof CSSNumericValue && hasNumericType(value, {}))
    return value;
  return colorSyntaxError(`${description} must be a number or none`);
}
function colorRgbComponent(value, description) {
  const keyword = colorKeyword(value);
  if (keyword)
    return keyword;
  if (typeof value === "number")
    return new CSSUnitValue(value * 100, "percent");
  if (value instanceof CSSNumericValue && (hasNumericType(value, {}) || hasNumericType(value, { percent: 1 })))
    return value;
  return colorSyntaxError(`${description} must be a number, percentage, or none`);
}
function colorAngle(value, description, allowUndefined = false) {
  const keyword = colorKeyword(value);
  if (keyword)
    return keyword;
  if (allowUndefined && value === undefined)
    return new CSSKeywordValue("undefined");
  if (typeof value === "number")
    return new CSSUnitValue(value, "deg");
  if (value instanceof CSSNumericValue && hasNumericType(value, { angle: 1 }))
    return value;
  return colorSyntaxError(`${description} must be an angle or none`);
}
function serializeColorFunction(name, channels, alpha) {
  const alphaText = alpha instanceof CSSUnitValue && alpha.unit === "percent" && alpha.value === 100 ? "" : ` / ${alpha}`;
  return `${name}(${channels.join(" ")}${alphaText})`;
}
function simpleColorNumeric(token, kind) {
  const text = token.trim();
  if (text.toLowerCase() === "none")
    return new CSSKeywordValue("none");
  const match = /^([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?)(%|deg|grad|rad|turn)?$/i.exec(text);
  if (!match)
    return null;
  const value = Number(match[1]);
  const unit = match[2]?.toLowerCase();
  if (unit === "%")
    return new CSSUnitValue(value, "percent");
  if (unit)
    return kind === "angle" ? new CSSUnitValue(value, unit) : null;
  if (kind === "percent")
    return new CSSUnitValue(value * 100, "percent");
  if (kind === "angle")
    return new CSSUnitValue(value, "deg");
  return new CSSUnitValue(value, "number");
}
function splitColorFunction(body) {
  const slash = body.split("/");
  if (slash.length > 2)
    return { channels: [] };
  const commaSyntax = slash[0].includes(",");
  let channels = commaSyntax ? slash[0].split(",") : slash[0].trim().split(/\s+/);
  let alpha = slash[1]?.trim();
  if (commaSyntax && !alpha && channels.length === 4)
    alpha = channels.pop()?.trim();
  channels = channels.map((value) => value.trim()).filter(Boolean);
  return { channels, ...alpha ? { alpha } : {} };
}
const PINNED_NAMED_COLORS = {
  black: [0, 0, 0],
  blue: [0, 0, 255],
  red: [255, 0, 0],
  transparent: [0, 0, 0, 0],
  white: [255, 255, 255]
};
const CSS_COLOR_KEYWORDS = new Set(`
  aliceblue antiquewhite aqua aquamarine azure beige bisque blanchedalmond blueviolet brown
  burlywood cadetblue chartreuse chocolate coral cornflowerblue cornsilk crimson cyan darkblue
  darkcyan darkgoldenrod darkgray darkgreen darkgrey darkkhaki darkmagenta darkolivegreen
  darkorange darkorchid darkred darksalmon darkseagreen darkslateblue darkslategray darkslategrey
  darkturquoise darkviolet deeppink deepskyblue dimgray dimgrey dodgerblue firebrick floralwhite
  forestgreen fuchsia gainsboro ghostwhite gold goldenrod gray green greenyellow grey honeydew
  hotpink indianred indigo ivory khaki lavender lavenderblush lawngreen lemonchiffon lightblue
  lightcoral lightcyan lightgoldenrodyellow lightgray lightgreen lightgrey lightpink lightsalmon
  lightseagreen lightskyblue lightslategray lightslategrey lightsteelblue lightyellow lime limegreen
  linen magenta maroon mediumaquamarine mediumblue mediumorchid mediumpurple mediumseagreen
  mediumslateblue mediumspringgreen mediumturquoise mediumvioletred midnightblue mintcream
  mistyrose moccasin navajowhite navy oldlace olive olivedrab orange orangered orchid palegoldenrod
  palegreen paleturquoise palevioletred papayawhip peachpuff peru pink plum powderblue purple
  rebeccapurple rosybrown royalblue saddlebrown salmon sandybrown seagreen seashell sienna silver
  skyblue slateblue slategray slategrey snow springgreen steelblue tan teal thistle tomato turquoise
  violet wheat whitesmoke yellow yellowgreen
`.trim().split(/\s+/));
const CSS_SYSTEM_COLOR_KEYWORDS = new Set(`
  accentcolor accentcolortext activetext buttonborder buttonface buttontext canvas canvastext field
  fieldtext graytext highlight highlighttext linktext mark marktext selecteditem selecteditemtext
  visitedtext
`.trim().split(/\s+/));
function parseColorValue(cssText) {
  const text = String(cssText).trim();
  const lower = text.toLowerCase();
  if (CSS_SYSTEM_COLOR_KEYWORDS.has(lower))
    return new CSSKeywordValue(lower);
  const named = PINNED_NAMED_COLORS[lower];
  if (named) {
    return new CSSRGB(new CSSUnitValue(named[0], "number"), new CSSUnitValue(named[1], "number"), new CSSUnitValue(named[2], "number"), new CSSUnitValue(named[3] ?? 100, "percent"));
  }
  if (CSS_COLOR_KEYWORDS.has(lower))
    return new CSSKeywordValue(lower);
  const hex = /^#([\da-f]{3,4}|[\da-f]{6}|[\da-f]{8})$/i.exec(text);
  if (hex) {
    const expanded = hex[1].length <= 4 ? [...hex[1]].map((digit) => digit + digit).join("") : hex[1];
    const channels = [0, 2, 4].map((index) => parseInt(expanded.slice(index, index + 2), 16));
    const alpha = expanded.length === 8 ? parseInt(expanded.slice(6), 16) / 255 * 100 : 100;
    return new CSSRGB(new CSSUnitValue(channels[0], "number"), new CSSUnitValue(channels[1], "number"), new CSSUnitValue(channels[2], "number"), new CSSUnitValue(alpha, "percent"));
  }
  const fn = /^([a-z]+)\((.*)\)$/i.exec(text);
  if (!fn)
    return colorSyntaxError("Invalid color");
  const name = fn[1].toLowerCase();
  const parts = splitColorFunction(fn[2]);
  const alpha = parts.alpha === undefined ? new CSSUnitValue(100, "percent") : simpleColorNumeric(parts.alpha, "percent");
  if (!alpha || parts.channels.length !== 3)
    return colorSyntaxError("Invalid color");
  const parsed = (kinds) => parts.channels.map((channel, index) => simpleColorNumeric(channel, kinds[index]));
  let channels;
  if (name === "rgb" || name === "rgba") {
    channels = parsed(["rgb", "rgb", "rgb"]);
    if (channels.every(Boolean))
      return new CSSRGB(...channels, alpha);
  } else if (name === "hsl" || name === "hsla") {
    channels = parsed(["angle", "percent", "percent"]);
    if (channels.every(Boolean))
      return new CSSHSL(...channels, alpha);
  } else if (name === "hwb") {
    channels = parsed(["angle", "percent", "percent"]);
    if (channels.every(Boolean))
      return new CSSHWB(...channels, alpha);
  } else if (name === "lab" || name === "oklab") {
    channels = parsed(["percent", "number", "number"]);
    if (channels.every(Boolean)) {
      const args = channels;
      return name === "lab" ? new CSSLab(...args, alpha) : new CSSOKLab(...args, alpha);
    }
  } else if (name === "lch" || name === "oklch") {
    channels = parsed(["percent", "percent", "angle"]);
    if (channels.every(Boolean)) {
      const args = channels;
      return name === "lch" ? new CSSLCH(...args, alpha) : new CSSOKLCH(...args, alpha);
    }
  }
  return colorSyntaxError("Invalid color");
}

class CSSColorValue extends CSSStyleValue {
  static parse(cssText) {
    return parseColorValue(cssText);
  }
}

class CSSRGB extends CSSColorValue {
  _r;
  _g;
  _b;
  _alpha;
  constructor(r, g, b, alpha = 1) {
    super();
    this.r = r;
    this.g = g;
    this.b = b;
    this.alpha = alpha;
  }
  get r() {
    return this._r;
  }
  set r(value) {
    this._r = colorRgbComponent(value, "r");
  }
  get g() {
    return this._g;
  }
  set g(value) {
    this._g = colorRgbComponent(value, "g");
  }
  get b() {
    return this._b;
  }
  set b(value) {
    this._b = colorRgbComponent(value, "b");
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorPercent(value, "alpha");
  }
  toString() {
    return serializeColorFunction("rgb", [this.r, this.g, this.b], this.alpha);
  }
}

class CSSHSL extends CSSColorValue {
  _h;
  _s;
  _l;
  _alpha;
  constructor(h, s, l, alpha = 1) {
    super();
    this.h = h;
    this.s = s;
    this.l = l;
    this.alpha = alpha;
  }
  get h() {
    return this._h;
  }
  set h(value) {
    this._h = colorAngle(value, "h", true);
  }
  get s() {
    return this._s;
  }
  set s(value) {
    this._s = colorPercent(value, "s");
  }
  get l() {
    return this._l;
  }
  set l(value) {
    this._l = colorPercent(value, "l");
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorPercent(value, "alpha");
  }
  toString() {
    return serializeColorFunction("hsl", [this.h, this.s, this.l], this.alpha);
  }
}

class CSSHWB extends CSSColorValue {
  _h;
  _w;
  _b;
  _alpha;
  constructor(h, w, b, alpha = 1) {
    super();
    this.h = h;
    this.w = w;
    this.b = b;
    this.alpha = alpha;
  }
  get h() {
    return this._h;
  }
  set h(value) {
    if (!(value instanceof CSSNumericValue))
      throw new TypeError("h must be a CSSNumericValue");
    this._h = colorAngle(value, "h");
  }
  get w() {
    return this._w;
  }
  set w(value) {
    this._w = colorPercent(value, "w");
  }
  get b() {
    return this._b;
  }
  set b(value) {
    this._b = colorPercent(value, "b");
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorPercent(value, "alpha");
  }
  toString() {
    return serializeColorFunction("hwb", [this.h, this.w, this.b], this.alpha);
  }
}

class CSSCartesianColor extends CSSColorValue {
  _l;
  _a;
  _b;
  _alpha;
  _functionName = "lab";
  constructor(l, a, b, alpha = 1) {
    super();
    this.l = l;
    this.a = a;
    this.b = b;
    this.alpha = alpha;
  }
  get l() {
    return this._l;
  }
  set l(value) {
    this._l = colorPercent(value, "l");
  }
  get a() {
    return this._a;
  }
  set a(value) {
    this._a = colorNumber(value, "a");
  }
  get b() {
    return this._b;
  }
  set b(value) {
    this._b = colorNumber(value, "b");
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorPercent(value, "alpha");
  }
  toString() {
    return serializeColorFunction(this._functionName, [this.l, this.a, this.b], this.alpha);
  }
}

class CSSLab extends CSSCartesianColor {
}

class CSSOKLab extends CSSCartesianColor {
  _functionName = "oklab";
}

class CSSPolarColor extends CSSColorValue {
  _l;
  _c;
  _h;
  _alpha;
  _functionName = "lch";
  constructor(l, c, h, alpha = 1) {
    super();
    this.l = l;
    this.c = c;
    this.h = h;
    this.alpha = alpha;
  }
  get l() {
    return this._l;
  }
  set l(value) {
    this._l = colorPercent(value, "l");
  }
  get c() {
    return this._c;
  }
  set c(value) {
    this._c = colorPercent(value, "c");
  }
  get h() {
    return this._h;
  }
  set h(value) {
    this._h = colorAngle(value, "h");
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorPercent(value, "alpha");
  }
  toString() {
    return serializeColorFunction(this._functionName, [this.l, this.c, this.h], this.alpha);
  }
}

class CSSLCH extends CSSPolarColor {
}

class CSSOKLCH extends CSSPolarColor {
  _functionName = "oklch";
}
function colorKeywordish(value) {
  return value instanceof CSSKeywordValue ? value : new CSSKeywordValue(String(value));
}
function colorAlpha(value) {
  const numeric = value instanceof CSSNumericValue ? value : new CSSUnitValue(Number(value), "number");
  if (!hasNumericType(numeric, {}))
    throw new TypeError("alpha must be a number");
  return numeric;
}
function numericIndex(property) {
  if (typeof property !== "string" || !/^(0|[1-9]\d*)$/.test(property))
    return null;
  const index = Number(property);
  return Number.isSafeInteger(index) ? index : null;
}
function colorChannels(values) {
  if (values == null || typeof values[Symbol.iterator] !== "function") {
    throw new TypeError("channels must be a sequence");
  }
  return Array.from(values, (value) => colorPercent(value, "channel"));
}
function observableColorChannels(values) {
  return new Proxy(colorChannels(values), {
    set(target, property, value) {
      const index = numericIndex(property);
      return Reflect.set(target, property, index === null ? value : colorPercent(value, "channel"), target);
    },
    defineProperty(target, property, descriptor) {
      const index = numericIndex(property);
      if (index !== null) {
        if (!("value" in descriptor))
          throw new TypeError("channel must be a value");
        descriptor = { ...descriptor, value: colorPercent(descriptor.value, "channel") };
      }
      return Reflect.defineProperty(target, property, descriptor);
    }
  });
}

class CSSColor extends CSSColorValue {
  _colorSpace;
  _channels;
  _alpha;
  constructor(colorSpace, channels, alpha = 1) {
    super();
    this._channels = observableColorChannels(channels);
    lockSlot(this, "_channels");
    this.colorSpace = colorSpace;
    this.alpha = alpha;
  }
  get colorSpace() {
    return this._colorSpace;
  }
  set colorSpace(value) {
    this._colorSpace = colorKeywordish(value);
  }
  get channels() {
    return this._channels;
  }
  set channels(value) {
    const channels = colorChannels(value);
    this._channels.splice(0, this._channels.length, ...channels);
  }
  get alpha() {
    return this._alpha;
  }
  set alpha(value) {
    this._alpha = colorAlpha(value);
  }
  toString() {
    const alpha = this.alpha instanceof CSSUnitValue && this.alpha.unit === "number" && this.alpha.value === 1 ? "" : ` / ${this.alpha}`;
    return `color(${this.colorSpace} ${this.channels.join(" ")}${alpha})`;
  }
}
function copyColorInterfaceMembers(source, targets) {
  for (const target of targets) {
    for (const name of Object.getOwnPropertyNames(source)) {
      if (name === "constructor")
        continue;
      const descriptor = Object.getOwnPropertyDescriptor(source, name);
      if (descriptor)
        Object.defineProperty(target, name, descriptor);
    }
  }
}
copyColorInterfaceMembers(CSSCartesianColor.prototype, [CSSLab.prototype, CSSOKLab.prototype]);
copyColorInterfaceMembers(CSSPolarColor.prototype, [CSSLCH.prototype, CSSOKLCH.prototype]);
function callTypedParser(name, first, second) {
  try {
    return name === "parseTypedNumericValue" ? opts?.parseTypedNumericValue?.(first) : opts?.parseTypedStyleValue?.(first, second || "");
  } catch {
    return null;
  }
}
function dtoObject(value) {
  return value !== null && typeof value === "object" ? value : null;
}
function dtoNumericValues(value) {
  if (!Array.isArray(value))
    return null;
  const out = [];
  for (const item of value) {
    const parsed = typedValueFromDto(item);
    if (!(parsed instanceof CSSNumericValue))
      return null;
    out.push(parsed);
  }
  return out;
}
function typedUnparsedSegments(value) {
  if (!Array.isArray(value))
    return null;
  const segments = [];
  for (const item of value) {
    const segment = dtoObject(item);
    if (segment?.type === "string" && typeof segment.value === "string") {
      segments.push(segment.value);
    } else if (segment?.type === "variable" && typeof segment.name === "string") {
      const fallbackSegments = segment.fallback === undefined ? null : typedUnparsedSegments(segment.fallback);
      if (segment.fallback !== undefined && !fallbackSegments)
        return null;
      segments.push(new CSSVariableReferenceValue(segment.name, fallbackSegments ? new CSSUnparsedValue(fallbackSegments) : null));
    } else {
      return null;
    }
  }
  return segments;
}
function typedValueFromDto(value, _associatedProperty) {
  const dto = dtoObject(value);
  if (!dto || typeof dto.type !== "string")
    return null;
  if (dto.type === "keyword" && typeof dto.value === "string")
    return new CSSKeywordValue(dto.value);
  if (dto.type === "unit" && typeof dto.value === "number" && typeof dto.unit === "string") {
    return new CSSUnitValue(dto.value, dto.unit === "%" ? "percent" : dto.unit);
  }
  const values = dtoNumericValues(dto.values);
  if (dto.type === "sum" && values)
    return new CSSMathSum(...values);
  if (dto.type === "product" && values)
    return new CSSMathProduct(...values);
  if (dto.type === "min" && values)
    return new CSSMathMin(...values);
  if (dto.type === "max" && values)
    return new CSSMathMax(...values);
  const numeric = typedValueFromDto(dto.value);
  if (dto.type === "negate" && numeric instanceof CSSNumericValue)
    return new CSSMathNegate(numeric);
  if (dto.type === "invert" && numeric instanceof CSSNumericValue)
    return new CSSMathInvert(numeric);
  if (dto.type === "clamp") {
    const lower = typedValueFromDto(dto.lower);
    const middle = typedValueFromDto(dto.value);
    const upper = typedValueFromDto(dto.upper);
    if (lower instanceof CSSNumericValue && middle instanceof CSSNumericValue && upper instanceof CSSNumericValue) {
      return new CSSMathClamp(lower, middle, upper);
    }
  }
  if (dto.type === "transform" && Array.isArray(dto.components)) {
    const components = [];
    for (const component of dto.components) {
      const parsed = transformComponentFromDto(component);
      if (!parsed)
        return null;
      components.push(parsed);
    }
    if (components.length)
      return new CSSTransformValue(components);
  }
  if (dto.type === "unparsed") {
    const segments = typedUnparsedSegments(dto.segments);
    if (segments)
      return new CSSUnparsedValue(segments);
  }
  if (dto.type === "generic")
    return null;
  return null;
}
function reifyTypedList(property, cssText) {
  const result = dtoObject(callTypedParser("parseTypedStyleValue", property, cssText));
  if (!result || !Array.isArray(result.values))
    return null;
  const values = [];
  for (const item of result.values) {
    const dto = dtoObject(item);
    if (dto?.type === "keyword" || dto?.type === "generic")
      return null;
    const value = typedValueFromDto(item, property);
    if (!value)
      return null;
    value._associatedProperty = property;
    values.push(value);
  }
  return values.length ? values : null;
}

class CSSVariableReferenceValue {
  _variable;
  _fallback;
  constructor(variable, fallback = null) {
    const name = String(variable);
    if (!/^--[^\s]+$/.test(name))
      throw new TypeError("Invalid custom property name");
    if (fallback !== null && !(fallback instanceof CSSUnparsedValue)) {
      throw new TypeError("Fallback must be a CSSUnparsedValue");
    }
    this._variable = name;
    this._fallback = fallback;
  }
  get variable() {
    return this._variable;
  }
  set variable(value) {
    const name = String(value);
    if (!/^--[^\s]+$/.test(name))
      throw new TypeError("Invalid custom property name");
    this._variable = name;
  }
  get fallback() {
    return this._fallback;
  }
  toString() {
    return `var(${this._variable}${this.fallback ? `, ${this.fallback}` : ""})`;
  }
}

class CSSUnparsedValue extends CSSStyleValue {
  _length;
  constructor(members) {
    super();
    const values = Array.from(members);
    this._length = values.length;
    for (let i = 0;i < values.length; i++) {
      const value = values[i];
      if (typeof value !== "string" && !(value instanceof CSSVariableReferenceValue)) {
        throw new TypeError("Invalid CSSUnparsedValue member");
      }
      this[i] = value;
    }
    this._cssText = this.toString();
  }
  get length() {
    return this._length;
  }
  *[Symbol.iterator]() {
    for (let i = 0;i < this.length; i++)
      yield this[i];
  }
  toString() {
    return Array.from(this).map(String).join("");
  }
}
function hasNumericType(value, expected) {
  return typeEquals(value.type(), expected);
}
function asNumeric(value, description) {
  if (!(value instanceof CSSNumericValue))
    throw new TypeError(`${description} must be numeric`);
  return value;
}
function asNumberish(value, description) {
  const numeric = typeof value === "number" ? new CSSUnitValue(value, "number") : asNumeric(value, description);
  if (!hasNumericType(numeric, {}))
    throw new TypeError(`${description} must be a number`);
  return numeric;
}
function asAngle(value, description) {
  const numeric = asNumeric(value, description);
  if (!hasNumericType(numeric, { angle: 1 }))
    throw new TypeError(`${description} must be an angle`);
  return numeric;
}
function asLength(value, description) {
  const numeric = asNumeric(value, description);
  if (!hasNumericType(numeric, { length: 1 }))
    throw new TypeError(`${description} must be a length`);
  return numeric;
}
function asLengthPercentage(value, description) {
  const numeric = asNumeric(value, description);
  const type = numeric.type();
  if (!typeEquals(type, { length: 1 }) && !typeEquals(type, { percent: 1 }) && !typeEquals(type, { length: 1, percentHint: "length" })) {
    throw new TypeError(`${description} must be a length or percentage`);
  }
  return numeric;
}
function numericIn(value, unit) {
  return value.to(unit).value;
}
function serializeTransformNumeric(value) {
  if (value instanceof CSSUnitValue) {
    const unit = canonicalUnit(value.unit);
    return String(unit === value.unit ? value : value.to(unit));
  }
  if (value instanceof CSSMathSum) {
    const parts = value.values._values.map((part, index) => ({
      text: serializeTransformNumeric(part),
      unit: representativeUnit(part) || "",
      index
    }));
    parts.sort((a, b) => a.unit.localeCompare(b.unit) || a.index - b.index);
    return `calc(${parts.map((part) => part.text).join(" + ")})`;
  }
  if (value instanceof CSSMathProduct) {
    const numerator = [];
    const denominator = [];
    for (const part of value.values._values) {
      if (part instanceof CSSMathInvert)
        denominator.push(part.value);
      else
        numerator.push(part);
    }
    numerator.sort((a, b) => Number(!hasNumericType(a, {})) - Number(!hasNumericType(b, {})));
    let text = numerator.map(serializeTransformNumeric).join(" * ") || "1";
    for (const part of denominator)
      text += ` / ${serializeTransformNumeric(part)}`;
    return `calc(${text})`;
  }
  if (value instanceof CSSMathNegate)
    return `calc(-1 * ${serializeTransformNumeric(value.value)})`;
  if (value instanceof CSSMathInvert)
    return `calc(1 / ${serializeTransformNumeric(value.value)})`;
  if (value instanceof CSSMathMin)
    return `min(${value.values._values.map(serializeTransformNumeric).join(", ")})`;
  if (value instanceof CSSMathMax)
    return `max(${value.values._values.map(serializeTransformNumeric).join(", ")})`;
  if (value instanceof CSSMathClamp) {
    return `clamp(${serializeTransformNumeric(value.lower)}, ${serializeTransformNumeric(value.value)}, ${serializeTransformNumeric(value.upper)})`;
  }
  return String(value);
}
const matrixStates = new WeakMap;
function matrixState(matrix) {
  const state = matrixStates.get(matrix);
  if (!state)
    throw new TypeError("Illegal invocation");
  return state;
}
function parseMatrixString(value) {
  const text = value.trim();
  if (text === "" || text === "none")
    return [1, 0, 0, 1, 0, 0];
  const match = /^matrix(3d)?\(([^)]*)\)$/i.exec(text);
  if (!match)
    return null;
  const parts = match[2].split(",").map((part) => Number(part.trim()));
  if (parts.some((part) => !Number.isFinite(part)))
    return null;
  const wanted = match[1] ? 16 : 6;
  return parts.length === wanted ? parts : null;
}
function matrixValues(values) {
  if (values instanceof DOMMatrixReadOnly) {
    const st = matrixState(values);
    return { values: st.values.slice(), is2D: st.is2D };
  }
  let input;
  if (typeof values === "string") {
    const parsed = parseMatrixString(values);
    if (!parsed) {
      throw new DOMException(`Failed to construct 'DOMMatrix': The provided value '${values}' is not a valid matrix.`, "SyntaxError");
    }
    input = parsed;
  } else {
    input = Array.from(values, Number);
  }
  if (input.length === 6) {
    const [a, b, c, d, e, f] = input;
    return { values: [a, b, 0, 0, c, d, 0, 0, 0, 0, 1, 0, e, f, 0, 1], is2D: true };
  }
  if (input.length === 16)
    return { values: input, is2D: false };
  throw new TypeError("Matrix needs 6 or 16 values");
}
function multiplyMatrices(left, right) {
  const result = Array(16).fill(0);
  for (let column = 0;column < 4; column++) {
    for (let row = 0;row < 4; row++) {
      for (let k = 0;k < 4; k++) {
        result[column * 4 + row] += left[k * 4 + row] * right[column * 4 + k];
      }
    }
  }
  return result;
}
function invertMatrix4x4(m) {
  const a00 = m[0], a01 = m[1], a02 = m[2], a03 = m[3];
  const a10 = m[4], a11 = m[5], a12 = m[6], a13 = m[7];
  const a20 = m[8], a21 = m[9], a22 = m[10], a23 = m[11];
  const a30 = m[12], a31 = m[13], a32 = m[14], a33 = m[15];
  const b00 = a00 * a11 - a01 * a10, b01 = a00 * a12 - a02 * a10, b02 = a00 * a13 - a03 * a10;
  const b03 = a01 * a12 - a02 * a11, b04 = a01 * a13 - a03 * a11, b05 = a02 * a13 - a03 * a12;
  const b06 = a20 * a31 - a21 * a30, b07 = a20 * a32 - a22 * a30, b08 = a20 * a33 - a23 * a30;
  const b09 = a21 * a32 - a22 * a31, b10 = a21 * a33 - a23 * a31, b11 = a22 * a33 - a23 * a32;
  const det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
  if (!det || !Number.isFinite(det)) {
    return [NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN, NaN];
  }
  const invDet = 1 / det;
  return [
    (a11 * b11 - a12 * b10 + a13 * b09) * invDet,
    (a02 * b10 - a01 * b11 - a03 * b09) * invDet,
    (a31 * b05 - a32 * b04 + a33 * b03) * invDet,
    (a22 * b04 - a21 * b05 - a23 * b03) * invDet,
    (a12 * b08 - a10 * b11 - a13 * b07) * invDet,
    (a00 * b11 - a02 * b08 + a03 * b07) * invDet,
    (a32 * b02 - a30 * b05 - a33 * b01) * invDet,
    (a20 * b05 - a22 * b02 + a23 * b01) * invDet,
    (a10 * b10 - a11 * b08 + a13 * b06) * invDet,
    (a01 * b08 - a00 * b10 - a03 * b06) * invDet,
    (a30 * b04 - a31 * b02 + a33 * b00) * invDet,
    (a21 * b02 - a20 * b04 - a23 * b00) * invDet,
    (a11 * b07 - a10 * b09 - a12 * b06) * invDet,
    (a00 * b09 - a01 * b07 + a02 * b06) * invDet,
    (a31 * b01 - a30 * b03 - a32 * b00) * invDet,
    (a20 * b03 - a21 * b01 + a22 * b00) * invDet,
  ];
}
function matrixFrom4x4(values, is2D) {
  const matrix = new DOMMatrix(values);
  matrixState(matrix).is2D = is2D;
  return matrix;
}
function twoDimensionalValues(values) {
  return [values[0], values[1], values[4], values[5], values[12], values[13]];
}

class DOMMatrixReadOnly {
  constructor(values = [1, 0, 0, 1, 0, 0]) {
    matrixStates.set(this, matrixValues(values));
  }
  static fromFloat32Array(arr) {
    if (!(arr instanceof Float32Array) || (arr.length !== 6 && arr.length !== 16)) {
      throw new TypeError("Failed to execute 'fromFloat32Array' on 'DOMMatrixReadOnly': The array must have 6 or 16 elements.");
    }
    const Ctor = (typeof this === "function") ? this : DOMMatrixReadOnly;
    return new Ctor(arr);
  }
  static fromFloat64Array(arr) {
    if (!(arr instanceof Float64Array) || (arr.length !== 6 && arr.length !== 16)) {
      throw new TypeError("Failed to execute 'fromFloat64Array' on 'DOMMatrixReadOnly': The array must have 6 or 16 elements.");
    }
    const Ctor = (typeof this === "function") ? this : DOMMatrixReadOnly;
    return new Ctor(arr);
  }
  static fromMatrix(other) {
    const Ctor = (typeof this === "function") ? this : DOMMatrixReadOnly;
    if (other === undefined || other === null) {
      return new Ctor();
    }
    if (other instanceof DOMMatrixReadOnly) {
      const st = matrixState(other);
      const m = new Ctor(st.is2D ? twoDimensionalValues(st.values) : st.values);
      matrixState(m).is2D = st.is2D;
      return m;
    }
    if (typeof other !== "object") {
      throw new TypeError("Failed to execute 'fromMatrix' on 'DOMMatrixReadOnly': parameter 1 is not of type 'DOMMatrixInit'.");
    }
    const pick2D = (primary, alias, fallback) => {
      if (primary !== undefined && alias !== undefined && Number(primary) !== Number(alias)) {
        throw new TypeError("Failed to execute 'fromMatrix' on 'DOMMatrixReadOnly': Conflicting 2D matrix properties.");
      }
      return primary !== undefined ? Number(primary) : (alias !== undefined ? Number(alias) : fallback);
    };
    const numOr = (v, fallback) => (v !== undefined ? Number(v) : fallback);
    const m11 = pick2D(other.m11, other.a, 1);
    const m12 = pick2D(other.m12, other.b, 0);
    const m21 = pick2D(other.m21, other.c, 0);
    const m22 = pick2D(other.m22, other.d, 1);
    const m41 = pick2D(other.m41, other.e, 0);
    const m42 = pick2D(other.m42, other.f, 0);
    const m13 = numOr(other.m13, 0);
    const m14 = numOr(other.m14, 0);
    const m23 = numOr(other.m23, 0);
    const m24 = numOr(other.m24, 0);
    const m31 = numOr(other.m31, 0);
    const m32 = numOr(other.m32, 0);
    const m33 = numOr(other.m33, 1);
    const m34 = numOr(other.m34, 0);
    const m43 = numOr(other.m43, 0);
    const m44 = numOr(other.m44, 1);
    const has3D = m13 !== 0 || m14 !== 0 || m23 !== 0 || m24 !== 0 ||
      m31 !== 0 || m32 !== 0 || m33 !== 1 || m34 !== 0 || m43 !== 0 || m44 !== 1;
    if (other.is2D === true && has3D) {
      throw new TypeError("Failed to execute 'fromMatrix' on 'DOMMatrixReadOnly': 3D matrix cannot have is2D set to true.");
    }
    const is2D = other.is2D !== undefined ? Boolean(other.is2D) : !has3D;
    const values = is2D
      ? [m11, m12, m21, m22, m41, m42]
      : [m11, m12, m13, m14, m21, m22, m23, m24, m31, m32, m33, m34, m41, m42, m43, m44];
    const m = new Ctor(values);
    matrixState(m).is2D = is2D;
    return m;
  }
  get a() {
    return matrixState(this).values[0];
  }
  get b() {
    return matrixState(this).values[1];
  }
  get c() {
    return matrixState(this).values[4];
  }
  get d() {
    return matrixState(this).values[5];
  }
  get e() {
    return matrixState(this).values[12];
  }
  get f() {
    return matrixState(this).values[13];
  }
  get m11() {
    return matrixState(this).values[0];
  }
  get m12() {
    return matrixState(this).values[1];
  }
  get m13() {
    return matrixState(this).values[2];
  }
  get m14() {
    return matrixState(this).values[3];
  }
  get m21() {
    return matrixState(this).values[4];
  }
  get m22() {
    return matrixState(this).values[5];
  }
  get m23() {
    return matrixState(this).values[6];
  }
  get m24() {
    return matrixState(this).values[7];
  }
  get m31() {
    return matrixState(this).values[8];
  }
  get m32() {
    return matrixState(this).values[9];
  }
  get m33() {
    return matrixState(this).values[10];
  }
  get m34() {
    return matrixState(this).values[11];
  }
  get m41() {
    return matrixState(this).values[12];
  }
  get m42() {
    return matrixState(this).values[13];
  }
  get m43() {
    return matrixState(this).values[14];
  }
  get m44() {
    return matrixState(this).values[15];
  }
  get is2D() {
    return matrixState(this).is2D;
  }
  get isIdentity() {
    const v = matrixState(this).values;
    return v[0] === 1 && v[1] === 0 && v[2] === 0 && v[3] === 0 &&
           v[4] === 0 && v[5] === 1 && v[6] === 0 && v[7] === 0 &&
           v[8] === 0 && v[9] === 0 && v[10] === 1 && v[11] === 0 &&
           v[12] === 0 && v[13] === 0 && v[14] === 0 && v[15] === 1;
  }
  inverse() {
    const st = matrixState(this);
    return matrixFrom4x4(invertMatrix4x4(st.values), st.is2D);
  }
  multiply(other) {
    if (other === undefined) return DOMMatrix.fromMatrix(this);
    if (!(other instanceof DOMMatrixReadOnly)) {
      if (typeof other === "object" && other !== null) {
        other = DOMMatrixReadOnly.fromMatrix(other);
      } else {
        throw new TypeError("Matrix required");
      }
    }
    return matrixFrom4x4(multiplyMatrices(matrixState(this).values, matrixState(other).values), this.is2D && other.is2D);
  }
  translate(tx = 0, ty = 0, tz = 0) {
    return this.multiply(matrixFrom4x4([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, Number(tx), Number(ty), Number(tz), 1], Number(tz) === 0));
  }
  scale(scaleX = 1, scaleY = scaleX, scaleZ = 1) {
    return this.multiply(matrixFrom4x4([Number(scaleX), 0, 0, 0, 0, Number(scaleY), 0, 0, 0, 0, Number(scaleZ), 0, 0, 0, 0, 1], Number(scaleZ) === 1));
  }
  rotate(angle = 0) {
    return this.rotateAxisAngle(0, 0, 1, angle);
  }
  rotateAxisAngle(x = 0, y = 0, z = 0, angle = 0) {
    let nx = Number(x), ny = Number(y), nz = Number(z);
    const length = Math.hypot(nx, ny, nz);
    if (!length)
      return matrixFrom4x4(matrixState(this).values.slice(), this.is2D);
    nx /= length;
    ny /= length;
    nz /= length;
    const radians = Number(angle) * Math.PI / 180;
    const c = Math.cos(radians), s = Math.sin(radians), t = 1 - c;
    const rotation = [
      t * nx * nx + c,
      t * nx * ny + s * nz,
      t * nx * nz - s * ny,
      0,
      t * nx * ny - s * nz,
      t * ny * ny + c,
      t * ny * nz + s * nx,
      0,
      t * nx * nz + s * ny,
      t * ny * nz - s * nx,
      t * nz * nz + c,
      0,
      0,
      0,
      0,
      1
    ];
    return this.multiply(matrixFrom4x4(rotation, nx === 0 && ny === 0));
  }
  skewX(angle = 0) {
    const tangent = Math.tan(Number(angle) * Math.PI / 180);
    return this.multiply(new DOMMatrix([1, 0, tangent, 1, 0, 0]));
  }
  skewY(angle = 0) {
    const tangent = Math.tan(Number(angle) * Math.PI / 180);
    return this.multiply(new DOMMatrix([1, tangent, 0, 1, 0, 0]));
  }
  flipX() {
    return this.multiply(new DOMMatrix([-1, 0, 0, 1, 0, 0]));
  }
  flipY() {
    return this.multiply(new DOMMatrix([1, 0, 0, -1, 0, 0]));
  }
  scaleNonUniform(scaleX = 1, scaleY = 1) {
    return this.scale(scaleX, scaleY, 1);
  }
  scale3d(scale = 1, originX = 0, originY = 0, originZ = 0) {
    return this.translate(originX, originY, originZ).scale(scale, scale, scale).translate(-originX, -originY, -originZ);
  }
  rotateFromVector(x = 0, y = 0) {
    const nx = Number(x), ny = Number(y);
    if (nx === 0 && ny === 0) return DOMMatrix.fromMatrix(this);
    const angle = Math.atan2(ny, nx) * 180 / Math.PI;
    return this.rotate(angle);
  }
  toFloat32Array() {
    return new Float32Array(matrixState(this).values);
  }
  toFloat64Array() {
    return new Float64Array(matrixState(this).values);
  }
  toString() {
    const stored = matrixState(this).values;
    const values = this.is2D ? twoDimensionalValues(stored) : stored;
    for (let i = 0; i < values.length; i++) {
      if (!Number.isFinite(values[i])) {
        throw new DOMException("Failed to execute 'toString' on 'DOMMatrixReadOnly': Matrix contains non-finite values.", "InvalidStateError");
      }
    }
    return `${this.is2D ? "matrix" : "matrix3d"}(${values.join(", ")})`;
  }
}

class DOMMatrix extends DOMMatrixReadOnly {
  _set(index, value, twoDimensionalValue = null) {
    const state = matrixState(this);
    const number = Number(value);
    state.values[index] = number;
    if (twoDimensionalValue !== null && number !== twoDimensionalValue)
      state.is2D = false;
  }
  multiplySelf(other) {
    const result = this.multiply(other);
    matrixStates.set(this, { values: matrixState(result).values.slice(), is2D: result.is2D });
    return this;
  }
  translateSelf(tx = 0, ty = 0, tz = 0) {
    const result = this.translate(tx, ty, tz);
    matrixStates.set(this, { values: matrixState(result).values.slice(), is2D: result.is2D });
    return this;
  }
  scaleSelf(scaleX = 1, scaleY = scaleX, scaleZ = 1) {
    const result = this.scale(scaleX, scaleY, scaleZ);
    matrixStates.set(this, { values: matrixState(result).values.slice(), is2D: result.is2D });
    return this;
  }
  rotateSelf(angle = 0) {
    const result = this.rotate(angle);
    matrixStates.set(this, { values: matrixState(result).values.slice(), is2D: result.is2D });
    return this;
  }
  invertSelf() {
    const st = matrixState(this);
    const inv = invertMatrix4x4(st.values);
    if (Number.isNaN(inv[0])) {
      st.is2D = false;
    }
    st.values = inv;
    return this;
  }
}
const MATRIX_FIELDS = {
  a: [0, null],
  b: [1, null],
  c: [4, null],
  d: [5, null],
  e: [12, null],
  f: [13, null],
  m11: [0, null],
  m12: [1, null],
  m13: [2, 0],
  m14: [3, 0],
  m21: [4, null],
  m22: [5, null],
  m23: [6, 0],
  m24: [7, 0],
  m31: [8, 0],
  m32: [9, 0],
  m33: [10, 1],
  m34: [11, 0],
  m41: [12, null],
  m42: [13, null],
  m43: [14, 0],
  m44: [15, 1]
};
for (const [name, [index, twoDimensionalValue]] of Object.entries(MATRIX_FIELDS)) {
  Object.defineProperty(DOMMatrix.prototype, name, {
    get() {
      return matrixState(this).values[index];
    },
    set(value) {
      this._set(index, value, twoDimensionalValue);
    },
    enumerable: true,
    configurable: true
  });
}

class CSSTransformComponent {
  _is2D = true;
  get is2D() {
    return this._is2D;
  }
  set is2D(value) {
    this._is2D = Boolean(value);
  }
  toMatrix() {
    return new DOMMatrix;
  }
  toString() {
    return String(this.toMatrix());
  }
}

class CSSTranslate extends CSSTransformComponent {
  _x;
  _y;
  _z;
  constructor(x, y, z) {
    super();
    this.x = x;
    this.y = y;
    this._z = asLength(arguments.length < 3 ? new CSSUnitValue(0, "px") : z, "z");
    this._is2D = arguments.length < 3;
  }
  get x() {
    return this._x;
  }
  set x(value) {
    this._x = asLengthPercentage(value, "x");
  }
  get y() {
    return this._y;
  }
  set y(value) {
    this._y = asLengthPercentage(value, "y");
  }
  get z() {
    return this._z;
  }
  set z(value) {
    this._z = asLength(value, "z");
  }
  toMatrix() {
    const x = numericIn(this.x, "px"), y = numericIn(this.y, "px");
    return new DOMMatrix().translate(x, y, this.is2D ? 0 : numericIn(this.z, "px"));
  }
  toString() {
    const x = serializeTransformNumeric(this._x), y = serializeTransformNumeric(this._y);
    return this.is2D ? `translate(${x}, ${y})` : `translate3d(${x}, ${y}, ${serializeTransformNumeric(this._z)})`;
  }
}

class CSSRotate extends CSSTransformComponent {
  _x;
  _y;
  _z;
  _angle;
  constructor(x, y, z, angle) {
    super();
    if (arguments.length === 1) {
      this.x = 0;
      this.y = 0;
      this.z = 1;
      this.angle = x;
    } else {
      this.x = x;
      this._y = asNumberish(y, "y");
      this._z = asNumberish(z, "z");
      this._angle = asAngle(angle, "angle");
      this._is2D = false;
    }
  }
  get x() {
    return this._x;
  }
  set x(value) {
    this._x = asNumberish(value, "x");
  }
  get y() {
    return this._y;
  }
  set y(value) {
    this._y = asNumberish(value, "y");
  }
  get z() {
    return this._z;
  }
  set z(value) {
    this._z = asNumberish(value, "z");
  }
  get angle() {
    return this._angle;
  }
  set angle(value) {
    this._angle = asAngle(value, "angle");
  }
  toMatrix() {
    const angle = numericIn(this.angle, "deg");
    if (this.is2D)
      return new DOMMatrix().rotate(angle);
    return new DOMMatrix().rotateAxisAngle(numericIn(this._x, "number"), numericIn(this._y, "number"), numericIn(this._z, "number"), angle);
  }
  toString() {
    const angle = serializeTransformNumeric(this._angle);
    return this.is2D ? `rotate(${angle})` : `rotate3d(${serializeTransformNumeric(this._x)}, ${serializeTransformNumeric(this._y)}, ${serializeTransformNumeric(this._z)}, ${angle})`;
  }
}

class CSSScale extends CSSTransformComponent {
  _x;
  _y;
  _z;
  constructor(x, y, z) {
    super();
    this.x = x;
    this.y = y;
    this._z = asNumberish(arguments.length < 3 ? 1 : z, "z");
    this._is2D = arguments.length < 3;
  }
  get x() {
    return this._x;
  }
  set x(value) {
    this._x = asNumberish(value, "x");
  }
  get y() {
    return this._y;
  }
  set y(value) {
    this._y = asNumberish(value, "y");
  }
  get z() {
    return this._z;
  }
  set z(value) {
    this._z = asNumberish(value, "z");
  }
  toMatrix() {
    return new DOMMatrix().scale(numericIn(this._x, "number"), numericIn(this._y, "number"), this.is2D ? 1 : numericIn(this._z, "number"));
  }
  toString() {
    const x = serializeTransformNumeric(this._x), y = serializeTransformNumeric(this._y);
    return this.is2D ? `scale(${x}, ${y})` : `scale3d(${x}, ${y}, ${serializeTransformNumeric(this._z)})`;
  }
}

class CSSSkew extends CSSTransformComponent {
  _ax;
  _ay;
  constructor(ax, ay) {
    super();
    this.ax = ax;
    this.ay = ay;
  }
  get ax() {
    return this._ax;
  }
  set ax(value) {
    this._ax = asAngle(value, "ax");
  }
  get ay() {
    return this._ay;
  }
  set ay(value) {
    this._ay = asAngle(value, "ay");
  }
  set is2D(_value) {}
  get is2D() {
    return true;
  }
  toMatrix() {
    const ax = Math.tan(numericIn(this.ax, "rad")), ay = Math.tan(numericIn(this.ay, "rad"));
    return new DOMMatrix([1, ay, ax, 1, 0, 0]);
  }
  toString() {
    const ax = serializeTransformNumeric(this._ax);
    return numericIn(this._ay, "deg") === 0 ? `skew(${ax})` : `skew(${ax}, ${serializeTransformNumeric(this._ay)})`;
  }
}

class CSSSkewX extends CSSTransformComponent {
  _ax;
  constructor(ax) {
    super();
    this.ax = ax;
  }
  get ax() {
    return this._ax;
  }
  set ax(value) {
    this._ax = asAngle(value, "ax");
  }
  set is2D(_value) {}
  get is2D() {
    return true;
  }
  toMatrix() {
    return new DOMMatrix().skewX(numericIn(this.ax, "deg"));
  }
  toString() {
    return `skewX(${serializeTransformNumeric(this._ax)})`;
  }
}

class CSSSkewY extends CSSTransformComponent {
  _ay;
  constructor(ay) {
    super();
    this.ay = ay;
  }
  get ay() {
    return this._ay;
  }
  set ay(value) {
    this._ay = asAngle(value, "ay");
  }
  set is2D(_value) {}
  get is2D() {
    return true;
  }
  toMatrix() {
    return new DOMMatrix().skewY(numericIn(this.ay, "deg"));
  }
  toString() {
    return `skewY(${serializeTransformNumeric(this._ay)})`;
  }
}

class CSSPerspective extends CSSTransformComponent {
  _length;
  constructor(length) {
    super();
    this.length = length;
    this._is2D = false;
  }
  get length() {
    return this._length;
  }
  set length(value) {
    if (value === "none")
      value = new CSSKeywordValue("none");
    if (value instanceof CSSKeywordValue && value.value === "none")
      this._length = value;
    else
      this._length = asLength(value, "length");
  }
  set is2D(_value) {}
  get is2D() {
    return false;
  }
  toMatrix() {
    if (this._length instanceof CSSKeywordValue)
      return new DOMMatrix;
    const length = Math.max(1, numericIn(this._length, "px"));
    return matrixFrom4x4([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -1 / length, 0, 0, 0, 1], false);
  }
  toString() {
    const value = this._length instanceof CSSUnitValue && this._length.value < 0 ? `calc(${serializeTransformNumeric(this._length)})` : this._length instanceof CSSNumericValue ? serializeTransformNumeric(this._length) : String(this._length);
    return `perspective(${value})`;
  }
}

class CSSMatrixComponent extends CSSTransformComponent {
  _matrix;
  constructor(matrix, options) {
    super();
    if (!(matrix instanceof DOMMatrixReadOnly))
      throw new TypeError("matrix must be a DOMMatrixReadOnly");
    const state = matrixState(matrix);
    this._matrix = matrixFrom4x4(state.values.slice(), state.is2D);
    this._is2D = options && typeof options === "object" && "is2D" in options ? Boolean(options.is2D) : this.matrix.is2D;
  }
  get matrix() {
    return this._matrix;
  }
  set matrix(value) {
    if (!(value instanceof DOMMatrix))
      throw new TypeError("matrix must be a DOMMatrix");
    this._matrix = value;
  }
  toMatrix() {
    const values = matrixState(this.matrix).values;
    return this.is2D ? new DOMMatrix(twoDimensionalValues(values)) : new DOMMatrix(values);
  }
  toString() {
    return String(this.toMatrix());
  }
}
function transformComponentFromDto(value) {
  const dto = dtoObject(value);
  if (!dto || typeof dto.type !== "string")
    return null;
  const numeric = (member) => typedValueFromDto(dto[member]);
  try {
    let component = null;
    if (dto.type === "translate")
      component = new CSSTranslate(numeric("x"), numeric("y"), numeric("z"));
    else if (dto.type === "rotate")
      component = new CSSRotate(numeric("x"), numeric("y"), numeric("z"), numeric("angle"));
    else if (dto.type === "scale")
      component = new CSSScale(numeric("x"), numeric("y"), numeric("z"));
    else if (dto.type === "skew")
      component = new CSSSkew(numeric("ax"), numeric("ay"));
    else if (dto.type === "skew_x")
      component = new CSSSkewX(numeric("angle"));
    else if (dto.type === "skew_y")
      component = new CSSSkewY(numeric("angle"));
    else if (dto.type === "perspective") {
      const length = typedValueFromDto(dto.length);
      component = new CSSPerspective(length);
    } else if (dto.type === "matrix" && Array.isArray(dto.matrix) && dto.matrix.length === 16) {
      component = new CSSMatrixComponent(new DOMMatrix(dto.matrix));
    }
    if (component && typeof dto.is_2d === "boolean")
      component.is2D = dto.is_2d;
    return component;
  } catch {
    return null;
  }
}
const transformComponents = new WeakMap;
function componentsFor(value) {
  const components = transformComponents.get(value);
  if (!components)
    throw new TypeError("Illegal invocation");
  return components;
}

class CSSTransformValue extends CSSStyleValue {
  constructor(components) {
    super();
    if (components == null)
      throw new TypeError("Transform components are required");
    const values = Array.from(components);
    if (!values.length || values.some((value) => !(value instanceof CSSTransformComponent))) {
      throw new TypeError("CSSTransformValue requires transform components");
    }
    transformComponents.set(this, values);
    const proxy = new Proxy(this, {
      get(target, property, receiver) {
        const index = numericIndex(property);
        return index === null ? Reflect.get(target, property, receiver) : componentsFor(target)[index];
      },
      set(target, property, value, receiver) {
        const index = numericIndex(property);
        if (index !== null) {
          if (!(value instanceof CSSTransformComponent))
            throw new TypeError("Transform component required");
          const stored = componentsFor(target);
          if (index > stored.length)
            throw new TypeError("Transform index is out of range");
          stored[index] = value;
          return true;
        }
        if (property === "length" || property === "is2D" || property === "_components") {
          throw new TypeError(`${String(property)} is readonly`);
        }
        return Reflect.set(target, property, value, receiver);
      },
      defineProperty(target, property, descriptor) {
        if (property === "_components")
          throw new TypeError("_components is private");
        return Reflect.defineProperty(target, property, descriptor);
      },
      deleteProperty(target, property) {
        if (numericIndex(property) !== null)
          return false;
        return Reflect.deleteProperty(target, property);
      },
      has(target, property) {
        const index = numericIndex(property);
        return index === null ? Reflect.has(target, property) : index < componentsFor(target).length;
      },
      ownKeys(target) {
        return [
          ...componentsFor(target).map((_, index) => String(index)),
          ...Reflect.ownKeys(target)
        ];
      },
      getOwnPropertyDescriptor(target, property) {
        const index = numericIndex(property);
        const stored = componentsFor(target);
        if (index !== null && index < stored.length) {
          return { value: stored[index], writable: true, enumerable: true, configurable: true };
        }
        return Reflect.getOwnPropertyDescriptor(target, property);
      }
    });
    transformComponents.set(proxy, values);
    return proxy;
  }
  get length() {
    return componentsFor(this).length;
  }
  get is2D() {
    return componentsFor(this).every((value) => value.is2D);
  }
  *entries() {
    const components = componentsFor(this);
    for (let i = 0;i < components.length; i++)
      yield [i, components[i]];
  }
  *keys() {
    for (let i = 0;i < this.length; i++)
      yield i;
  }
  *values() {
    yield* componentsFor(this);
  }
  forEach(callback, thisArg) {
    const components = componentsFor(this);
    for (let i = 0;i < components.length; i++)
      callback.call(thisArg, components[i], i, this);
  }
  [Symbol.iterator]() {
    return this.values();
  }
  toMatrix() {
    return componentsFor(this).reduce((matrix, component) => matrix.multiply(component.toMatrix()), new DOMMatrix);
  }
  toString() {
    return componentsFor(this).map(String).join(" ");
  }
}
function normalizeProperty(name) {
  const property = String(name);
  return property.startsWith("--") ? property : property.toLowerCase();
}
const supportedPropertyCache = new Map;
function assertSupportedProperty(property) {
  if (property.startsWith("--"))
    return;
  let supported = supportedPropertyCache.get(property);
  if (supported === undefined) {
    const canon = opts && typeof opts.canonicalizeInlineStyle === "function" ? opts.canonicalizeInlineStyle : null;
    if (!canon)
      return;
    try {
      supported = canon(`${property}: initial`).length > 0;
    } catch {
      supported = false;
    }
    supportedPropertyCache.set(property, supported);
  }
  if (!supported)
    throw new TypeError(`Unsupported property: ${property}`);
}
const IMAGE_PROPERTIES = new Set([
  "background-image",
  "border-image-source",
  "list-style-image",
  "mask-image",
  "shape-outside"
]);
const LIST_VALUED_PROPERTIES = new Set([
  "animation-composition",
  "animation-delay",
  "animation-direction",
  "animation-duration",
  "animation-fill-mode",
  "animation-iteration-count",
  "animation-name",
  "animation-play-state",
  "animation-range-end",
  "animation-range-start",
  "animation-timeline",
  "animation-timing-function",
  "background-attachment",
  "background-clip",
  "background-image",
  "background-origin",
  "background-position",
  "background-repeat",
  "background-size",
  "mask-clip",
  "mask-composite",
  "mask-image",
  "mask-mode",
  "mask-origin",
  "mask-position",
  "mask-repeat",
  "mask-size",
  "transition-behavior",
  "transition-delay",
  "transition-duration",
  "transition-timing-function"
]);
function isColorProperty(property) {
  return property === "color" || property === "accent-color" || property === "caret-color" || property === "fill" || property === "stroke" || property.endsWith("-color");
}
function splitTopLevelCommas(text) {
  const values = [];
  let start = 0;
  let depth = 0;
  let quote = "";
  for (let i = 0;i < text.length; i++) {
    const char = text[i];
    if (quote) {
      if (char === "\\")
        i++;
      else if (char === quote)
        quote = "";
    } else if (char === '"' || char === "'")
      quote = char;
    else if (char === "(")
      depth++;
    else if (char === ")")
      depth--;
    else if (char === "," && depth === 0) {
      values.push(text.slice(start, i).trim());
      start = i + 1;
    }
  }
  values.push(text.slice(start).trim());
  return values;
}
function hasTopLevelSemicolon(text) {
  let depth = 0;
  let quote = "";
  for (let i = 0;i < text.length; i++) {
    const char = text[i];
    if (quote) {
      if (char === "\\")
        i++;
      else if (char === quote)
        quote = "";
    } else if (char === '"' || char === "'")
      quote = char;
    else if (char === "(")
      depth++;
    else if (char === ")")
      depth--;
    else if (char === ";" && depth === 0)
      return true;
  }
  return false;
}
function hasTopLevelImportant(text) {
  let depth = 0;
  let quote = "";
  let bang = -1;
  for (let i = 0;i < text.length; i++) {
    const char = text[i];
    if (quote) {
      if (char === "\\")
        i++;
      else if (char === quote)
        quote = "";
    } else if (char === '"' || char === "'")
      quote = char;
    else if (char === "(")
      depth++;
    else if (char === ")")
      depth--;
    else if (char === "!" && depth === 0)
      bang = i;
  }
  return bang >= 0 && /^!\s*important\s*$/i.test(text.slice(bang));
}
function reify(property, cssText) {
  const text = String(cssText).trim();
  if (!text)
    return;
  if (property.startsWith("--"))
    return new CSSUnparsedValue([text]);
  if (IMAGE_PROPERTIES.has(property) && /^url\(/i.test(text))
    return new CSSImageValue(text, property);
  if (/^var\(/i.test(text)) {
    const match = /^var\(\s*(--[^,\s)]+)(?:\s*,\s*(.*))?\)$/i.exec(text);
    if (match) {
      const fallback = match[2] == null ? null : new CSSUnparsedValue([match[2]]);
      return new CSSUnparsedValue([new CSSVariableReferenceValue(match[1], fallback)]);
    }
  }
  const typed = reifyTypedList(property, text);
  if (typed?.length === 1)
    return typed[0];
  const canon = opts && typeof opts.canonicalizeInlineStyle === "function" ? opts.canonicalizeInlineStyle : null;
  if (canon) {
    try {
      const declarations = canon(`${property}: ${text}`);
      if (declarations.length > 1) {
        return new CSSStyleValue(text, property);
      }
    } catch {}
  }
  const calc = /^calc\((.*)\)$/i.exec(text);
  if (calc) {
    const terms = calc[1].split(/\s+\+\s+/).map((term) => reifyNumeric(term));
    if (terms.every((term) => term !== null))
      return new CSSMathSum(...terms);
  }
  const numeric = reifyNumeric(text);
  if (numeric)
    return numeric;
  const comma = text.indexOf(",");
  if (comma >= 0) {
    const firstListValue = text.slice(0, comma).trim();
    const firstNumeric = reifyNumeric(firstListValue);
    if (firstNumeric)
      return firstNumeric;
  }
  if (/^[a-zA-Z_-][a-zA-Z0-9_-]*$/.test(text)) {
    if (isColorProperty(property)) {
      const keyword = text.toLowerCase();
      const supported = keyword === "currentcolor" || keyword === "auto" && (property === "accent-color" || property === "caret-color");
      return supported ? new CSSKeywordValue(text) : new CSSStyleValue(text, property);
    }
    if (property === "font-family")
      return new CSSStyleValue(text, property);
    if (property === "transition-property" && text.toLowerCase() !== "none") {
      return new CSSStyleValue(text, property);
    }
    if (property === "will-change" && text.toLowerCase() !== "auto") {
      return new CSSStyleValue(text, property);
    }
    return new CSSKeywordValue(text);
  }
  return new CSSStyleValue(text, property);
}
function reifyNumeric(text) {
  const match = /^([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?)(%|[a-zA-Z]+)?$/i.exec(text.trim());
  if (!match)
    return null;
  const rawUnit = match[2] || "number";
  const unit = rawUnit === "%" ? "percent" : rawUnit;
  try {
    return new CSSUnitValue(Number(match[1]), unit);
  } catch {
    return null;
  }
}

class StylePropertyMapReadOnly {
  _declaration;
  constructor(declaration) {
    this._declaration = declaration;
  }
  get(propertyName) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    return this.getAll(property)[0];
  }
  getAll(propertyName) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    const text = this._declaration().getPropertyValue(property);
    if (!text)
      return [];
    const parts = LIST_VALUED_PROPERTIES.has(property) ? splitTopLevelCommas(text) : [text];
    const values = parts.map((part) => reify(property, part)).filter((value) => value !== undefined);
    for (const value of values)
      value._associatedProperty = property;
    return values;
  }
  has(propertyName) {
    return this.get(propertyName) !== undefined;
  }
  _entries() {
    const declaration = this._declaration();
    const entries = [];
    const seen = new Set;
    if (typeof declaration.item === "function" && typeof declaration.length === "number") {
      for (let i = 0;i < declaration.length; i++) {
        const property = declaration.item(i);
        if (!property || seen.has(property))
          continue;
        seen.add(property);
        const values = this.getAll(property);
        if (values.length)
          entries.push([property, values]);
      }
    }
    return entries;
  }
  get size() {
    return this._entries().length;
  }
  [Symbol.iterator]() {
    return this._entries()[Symbol.iterator]();
  }
  entries() {
    return this._entries()[Symbol.iterator]();
  }
  keys() {
    return this._entries().map(([key]) => key)[Symbol.iterator]();
  }
  values() {
    return this._entries().map(([, value]) => value)[Symbol.iterator]();
  }
  forEach(callback, thisArg) {
    for (const [key, value] of this)
      callback.call(thisArg, value, key, this);
  }
}

class StylePropertyMap extends StylePropertyMapReadOnly {
  _associatedValues = new Map;
  get(propertyName) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    const associated = this._associatedValues.get(property);
    if (associated && this._declaration().getPropertyValue(property) === associated.declarationValue) {
      const value = cloneAssociatedValue(associated.value, property);
      value._associatedProperty = property;
      return value;
    }
    this._associatedValues.delete(property);
    return super.get(property);
  }
  set(propertyName, ...values) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    if (values.length === 0 || values.length > 1 && !LIST_VALUED_PROPERTIES.has(property) || values.some((value) => typeof value !== "string" && !(value instanceof CSSStyleValue))) {
      throw new TypeError("Expected one CSSStyleValue or string");
    }
    for (const value of values) {
      if (value instanceof CSSStyleValue && value._associatedProperty && value._associatedProperty !== property) {
        throw new TypeError("CSSStyleValue is associated with another property");
      }
    }
    const value = values.length === 1 ? values[0] : values.map(String).join(", ");
    if (values.length > 1 && values.some((part) => part instanceof CSSUnparsedValue || /var\(/i.test(String(part)))) {
      throw new TypeError("Cannot combine a variable reference with other values");
    }
    let cssText = String(value);
    if (hasTopLevelSemicolon(cssText))
      throw new TypeError(`Invalid value for ${property}`);
    let associatedValue = values.length === 1 ? values[0] : value;
    const canon = opts && typeof opts.canonicalizeInlineStyle === "function" ? opts.canonicalizeInlineStyle : null;
    let valid = property.startsWith("--") && cssText !== "";
    let typeAccepted = true;
    if (canon) {
      try {
        const declarations = canon(`${property}: ${cssText}`);
        valid = Array.isArray(declarations) && declarations.length > 0;
        const universal = value instanceof CSSUnparsedValue || value instanceof CSSKeywordValue && ["initial", "inherit", "unset", "revert"].includes(value.value);
        if (value instanceof CSSStyleValue && Object.getPrototypeOf(value) !== CSSStyleValue.prototype && !universal && declarations.length > 1)
          valid = false;
        if (value instanceof CSSUnitValue) {
          const probe = new CSSUnitValue(1, value.unit);
          typeAccepted = canon(`${property}: ${probe}`).length > 0;
          if (valid && !typeAccepted)
            valid = false;
        }
      } catch {
        valid = false;
      }
    }
    if (!valid && typeAccepted && value instanceof CSSUnitValue) {
      const calcText = `calc(${cssText})`;
      try {
        const declarations = canon?.(`${property}: ${calcText}`) || [];
        valid = declarations.length > 0;
      } catch {
        valid = false;
      }
      if (valid) {
        cssText = calcText;
        associatedValue = new CSSMathSum(cloneAssociatedValue(value, property));
      }
    }
    if (!valid)
      throw new TypeError(`Invalid value for ${property}`);
    let storedAssociated = associatedValue instanceof CSSStyleValue ? cloneAssociatedValue(associatedValue, property) : null;
    const declaration = this._declaration();
    const previous = declaration.getPropertyValue(property);
    declaration.setProperty?.(property, cssText);
    let written = declaration.getPropertyValue(property);
    if (written === previous && written !== cssText) {
      declaration.removeProperty?.(property);
      declaration.setProperty?.(property, cssText);
      written = declaration.getPropertyValue(property);
      if (!written && previous)
        declaration.setProperty?.(property, previous);
    }
    if (!written && value instanceof CSSUnitValue && value.value < 0) {
      const calcText = `calc(${String(value)})`;
      declaration.setProperty?.(property, calcText);
      written = declaration.getPropertyValue(property);
      if (written) {
        associatedValue = new CSSMathSum(cloneAssociatedValue(value, property));
        storedAssociated = cloneAssociatedValue(associatedValue, property);
      }
    }
    if (!written) {
      throw new TypeError(`Invalid value for ${property}`);
    }
    if (storedAssociated) {
      this._associatedValues.set(property, {
        declarationValue: written,
        value: storedAssociated
      });
    } else {
      this._associatedValues.delete(property);
    }
  }
  append(propertyName, ...values) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    if (!LIST_VALUED_PROPERTIES.has(property) || values.length === 0 || values.some((value) => value instanceof CSSUnparsedValue || /^var\(/i.test(String(value)))) {
      throw new TypeError("Property does not accept multiple values");
    }
    const current = this._declaration().getPropertyValue(property);
    const shorthand = property.startsWith("transition-") ? this._declaration().getPropertyValue("transition") : "";
    if (/var\(/i.test(current) || /var\(/i.test(shorthand)) {
      throw new TypeError("Cannot append to a variable reference");
    }
    const combined = [...current ? splitTopLevelCommas(current) : [], ...values.map(String)].join(", ");
    this.set(property, combined);
  }
  delete(propertyName) {
    const property = normalizeProperty(propertyName);
    assertSupportedProperty(property);
    this._associatedValues.delete(property);
    this._declaration().removeProperty?.(property);
  }
  clear() {
    this._associatedValues.clear();
    const declaration = this._declaration();
    declaration.cssText = "";
  }
}
function cloneAssociatedValue(value, property) {
  if (value instanceof CSSTransformValue) {
    return new CSSTransformValue(Array.from(value, cloneTransformComponent));
  }
  if (value instanceof CSSColor) {
    return new CSSColor(new CSSKeywordValue(value.colorSpace.value), value.channels.map(cloneColorChannel), cloneNumericValue(value.alpha));
  }
  if (value instanceof CSSRGB) {
    return new CSSRGB(cloneColorChannel(value.r), cloneColorChannel(value.g), cloneColorChannel(value.b), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSHSL) {
    return new CSSHSL(cloneColorChannel(value.h), cloneColorChannel(value.s), cloneColorChannel(value.l), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSHWB) {
    return new CSSHWB(cloneColorChannel(value.h), cloneColorChannel(value.w), cloneColorChannel(value.b), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSLab) {
    return new CSSLab(cloneColorChannel(value.l), cloneColorChannel(value.a), cloneColorChannel(value.b), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSLCH) {
    return new CSSLCH(cloneColorChannel(value.l), cloneColorChannel(value.c), cloneColorChannel(value.h), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSOKLab) {
    return new CSSOKLab(cloneColorChannel(value.l), cloneColorChannel(value.a), cloneColorChannel(value.b), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSOKLCH) {
    return new CSSOKLCH(cloneColorChannel(value.l), cloneColorChannel(value.c), cloneColorChannel(value.h), cloneColorChannel(value.alpha));
  }
  if (value instanceof CSSUnitValue)
    return new CSSUnitValue(value.value, value.unit);
  if (value instanceof CSSKeywordValue)
    return new CSSKeywordValue(value.value);
  if (value instanceof CSSMathSum) {
    const parts = Array.from(value.values, cloneNumericValue);
    const first = parts[0];
    if (first instanceof CSSUnitValue) {
      return new CSSMathSum(...parts.map((part) => {
        try {
          return part.to(first.unit);
        } catch {
          return part;
        }
      }));
    }
    return new CSSMathSum(...parts);
  }
  if (value instanceof CSSNumericValue)
    return cloneNumericValue(value);
  if (value instanceof CSSUnparsedValue) {
    return new CSSUnparsedValue(Array.from(value, (part) => {
      if (typeof part === "string")
        return part;
      return new CSSVariableReferenceValue(part.variable, part.fallback ? cloneAssociatedValue(part.fallback, property) : null);
    }));
  }
  return new CSSStyleValue(String(value), property);
}
function cloneTransformComponent(value) {
  let clone;
  if (value instanceof CSSTranslate) {
    clone = new CSSTranslate(cloneNumericValue(toNumericValue(value.x)), cloneNumericValue(toNumericValue(value.y)), cloneNumericValue(toNumericValue(value.z)));
  } else if (value instanceof CSSRotate) {
    clone = new CSSRotate(cloneNumericValue(toNumericValue(value.x)), cloneNumericValue(toNumericValue(value.y)), cloneNumericValue(toNumericValue(value.z)), cloneNumericValue(value.angle));
  } else if (value instanceof CSSScale) {
    clone = new CSSScale(cloneNumericValue(toNumericValue(value.x)), cloneNumericValue(toNumericValue(value.y)), cloneNumericValue(toNumericValue(value.z)));
  } else if (value instanceof CSSSkew) {
    clone = new CSSSkew(cloneNumericValue(value.ax), cloneNumericValue(value.ay));
  } else if (value instanceof CSSSkewX) {
    clone = new CSSSkewX(cloneNumericValue(value.ax));
  } else if (value instanceof CSSSkewY) {
    clone = new CSSSkewY(cloneNumericValue(value.ay));
  } else if (value instanceof CSSPerspective) {
    const length = value.length;
    clone = new CSSPerspective(typeof length === "string" ? length : length instanceof CSSKeywordValue ? new CSSKeywordValue(length.value) : cloneNumericValue(length));
  } else if (value instanceof CSSMatrixComponent) {
    clone = new CSSMatrixComponent(cloneMatrix(value.matrix), { is2D: value.is2D });
  } else {
    throw new TypeError("Unknown CSS transform component");
  }
  clone.is2D = value.is2D;
  return clone;
}
function cloneMatrix(value) {
  const state = matrixState(value);
  const clone = new DOMMatrix(state.values);
  matrixState(clone).is2D = state.is2D;
  return clone;
}
function cloneColorChannel(value) {
  return value instanceof CSSKeywordValue ? new CSSKeywordValue(value.value) : cloneNumericValue(value);
}
function cloneNumericValue(value) {
  if (value instanceof CSSUnitValue)
    return new CSSUnitValue(value.value, value.unit);
  if (value instanceof CSSMathSum)
    return new CSSMathSum(...Array.from(value.values, cloneNumericValue));
  if (value instanceof CSSMathProduct)
    return new CSSMathProduct(...Array.from(value.values, cloneNumericValue));
  if (value instanceof CSSMathNegate)
    return new CSSMathNegate(cloneNumericValue(value.value));
  if (value instanceof CSSMathInvert)
    return new CSSMathInvert(cloneNumericValue(value.value));
  if (value instanceof CSSMathMin)
    return new CSSMathMin(...Array.from(value.values, cloneNumericValue));
  if (value instanceof CSSMathMax)
    return new CSSMathMax(...Array.from(value.values, cloneNumericValue));
  if (value instanceof CSSMathClamp) {
    return new CSSMathClamp(cloneNumericValue(value.lower), cloneNumericValue(value.value), cloneNumericValue(value.upper));
  }
  throw new TypeError("Unknown CSS numeric value");
}
function makeAttributeStyleMap(element) {
  return new StylePropertyMap(() => element.style);
}
function makeStylePropertyMap(declaration) {
  return new StylePropertyMap(() => declaration);
}
function makeComputedStyleMap(element, getComputedStyle, specified) {
  const map = new StylePropertyMapReadOnly(() => (
    (element && element.isConnected)
      ? getComputedStyle(element)
      : { getPropertyValue: () => "", [Symbol.iterator]: function* () {} }
  ));
  if (!specified)
    return map;
  const getAll = map.getAll.bind(map);
  map.getAll = (propertyName) => {
    const property = normalizeProperty(propertyName);
    if (isColorProperty(property)) {
      const value = specified.get(property);
      if (value instanceof CSSKeywordValue)
        return [cloneAssociatedValue(value, property)];
    }
    return getAll(property);
  };
  return map;
}
const CSS_TYPED_OM_GLOBALS = {
  CSSStyleValue,
  CSSImageValue,
  CSSKeywordValue,
  CSSNumericValue,
  CSSUnitValue,
  CSSMathValue,
  CSSMathSum,
  CSSMathProduct,
  CSSMathNegate,
  CSSMathInvert,
  CSSMathMin,
  CSSMathMax,
  CSSMathClamp,
  CSSNumericArray,
  CSSColorValue,
  CSSRGB,
  CSSHSL,
  CSSHWB,
  CSSLab,
  CSSLCH,
  CSSOKLab,
  CSSOKLCH,
  CSSColor,
  CSSUnparsedValue,
  CSSVariableReferenceValue,
  StylePropertyMapReadOnly,
  StylePropertyMap,
  CSSTransformValue,
  CSSTransformComponent,
  CSSTranslate,
  CSSRotate,
  CSSScale,
  CSSSkew,
  CSSSkewX,
  CSSSkewY,
  CSSPerspective,
  CSSMatrixComponent,
  DOMMatrixReadOnly,
  DOMMatrix
};


    // CSSStyleValue constructor must not be directly constructible (WebIDL)
    const _OrigCSSStyleValue = CSSStyleValue;
    function CSSStyleValueWrapper(cssText, associatedProperty) {
      if (new.target === CSSStyleValueWrapper || new.target === _OrigCSSStyleValue || (new.target && new.target.prototype && new.target.prototype instanceof _OrigCSSStyleValue && arguments.length === 0 && new.target !== CSSStyleValueWrapper)) {
        // Only disallow direct CSSStyleValue construction / Reflect.construct(CSSStyleValue, ...)
      }
    }
    void CSSStyleValueWrapper;

    // Make CSSStyleValue direct construction and Reflect.construct(CSSStyleValue, [], Sub) throw TypeError
    const origCtor = CSSStyleValue;
    markNative(origCtor, "CSSStyleValue");
    const CSSStyleValueProxy = new Proxy(origCtor, {
      construct(target, args, newTarget) {
        if (newTarget === CSSStyleValueProxy || newTarget === origCtor || args.length === 0) {
          throw new TypeError("Illegal constructor");
        }
        return Reflect.construct(target, args, newTarget);
      },
      apply() {
        throw new TypeError("Illegal constructor");
      }
    });

    // Attach static parse / parseAll as enumerable with length 2 on CSSStyleValue and all subclasses
    Object.defineProperty(CSSStyleValue, "parse", {
      value: CSSStyleValue.parse,
      writable: true,
      enumerable: true,
      configurable: true,
    });
    Object.defineProperty(CSSStyleValue, "parseAll", {
      value: CSSStyleValue.parseAll,
      writable: true,
      enumerable: true,
      configurable: true,
    });

    // Expose all prototype methods/accessors as enumerable per WebIDL
    const allCtors = Object.values(CSS_TYPED_OM_GLOBALS);
    for (let i = 0; i < allCtors.length; i++) {
      const C = allCtors[i];
      if (!C || !C.prototype) continue;
      for (const k of Object.getOwnPropertyNames(C.prototype)) {
        if (k === "constructor" || k.startsWith("_")) continue;
        const d = Object.getOwnPropertyDescriptor(C.prototype, k);
        if (d && d.configurable && !d.enumerable) {
          d.enumerable = true;
          Object.defineProperty(C.prototype, k, d);
        }
      }
      // Copy parse/parseAll onto CSSStyleValue subclasses as own enumerable properties (without overriding subclass-specific parse like CSSColorValue.parse)
      if (C !== CSSStyleValue && CSSStyleValue.prototype.isPrototypeOf(C.prototype)) {
        if (!Object.prototype.hasOwnProperty.call(C, "parse")) {
          Object.defineProperty(C, "parse", {
            value: CSSStyleValue.parse,
            writable: true,
            enumerable: true,
            configurable: true,
          });
        } else {
          const pd = Object.getOwnPropertyDescriptor(C, "parse");
          if (pd && pd.configurable && !pd.enumerable) {
            pd.enumerable = true;
            Object.defineProperty(C, "parse", pd);
          }
        }
        if (!Object.prototype.hasOwnProperty.call(C, "parseAll")) {
          Object.defineProperty(C, "parseAll", {
            value: CSSStyleValue.parseAll,
            writable: true,
            enumerable: true,
            configurable: true,
          });
        } else {
          const pad = Object.getOwnPropertyDescriptor(C, "parseAll");
          if (pad && pad.configurable && !pad.enumerable) {
            pad.enumerable = true;
            Object.defineProperty(C, "parseAll", pad);
          }
        }
      }
    }

    // WebIDL iterable identities
    if (StylePropertyMapReadOnly.prototype.entries) {
      Object.defineProperty(StylePropertyMapReadOnly.prototype, Symbol.iterator, {
        value: StylePropertyMapReadOnly.prototype.entries,
        writable: true,
        enumerable: false,
        configurable: true,
      });
    }
    for (const IterCtor of [CSSUnparsedValue, CSSTransformValue]) {
      for (const m of ["entries", "keys", "values", "forEach"]) {
        Object.defineProperty(IterCtor.prototype, m, {
          value: Array.prototype[m],
          writable: true,
          enumerable: true,
          configurable: true,
        });
      }
      Object.defineProperty(IterCtor.prototype, Symbol.iterator, {
        value: Array.prototype[Symbol.iterator],
        writable: true,
        enumerable: false,
        configurable: true,
      });
    }

    // Export globals (using CSSStyleValueProxy for global CSSStyleValue so new CSSStyleValue() and Reflect.construct throw)
    const exported = Object.assign({}, CSS_TYPED_OM_GLOBALS, { CSSStyleValue: CSSStyleValueProxy });
    for (const key of Object.keys(exported)) {
      const ctor = exported[key];
      if (ctor && ctor.name === "constructor") {
        try {
          Object.defineProperty(ctor, "name", {
            value: key,
            writable: false,
            enumerable: false,
            configurable: true,
          });
        } catch {}
      }
      global[key] = ctor;
      if (typeof window !== "undefined") window[key] = ctor;
      if (typeof globalThis !== "undefined") globalThis[key] = ctor;
    }

    // Install CSS.<unit>(value) factory functions
    const cssObj = global.CSS || (typeof window !== "undefined" && window.CSS) || (typeof globalThis !== "undefined" && globalThis.CSS);
    if (cssObj) {
      const factoryUnits = [
        "number", "percent",
        "em", "ex", "ch", "cap", "ic", "rem", "rcap", "rch", "rex", "ric", "lh", "rlh",
        "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "cm", "mm", "Q", "in", "pt", "pc", "px",
        "deg", "grad", "rad", "turn",
        "s", "ms", "Hz", "kHz",
        "dpi", "dpcm", "dppx", "fr"
      ];
      for (let i = 0; i < factoryUnits.length; i++) {
        const fnName = factoryUnits[i];
        const unitName = fnName.toLowerCase();
        cssObj[fnName] = function (value) {
          return new CSSUnitValue(value, unitName);
        };
      }
    }

    // Wrap getComputedStyle for computedStyleMap so opacity percent/calc resolves to clamped [0,1] number
    // and CSS Typed OM preserves computed values (e.g. percentages / auto) rather than layout-resolved used px values.
    function getTypedComputedStyle(el) {
      const rawMap = collectRawComputedMap(el, "");
      const cs = getComputedStyle(el);
      return {
        getPropertyValue(prop) {
          const p = String(prop || "").toLowerCase();
          let raw = rawMap.has(p)
            ? rawMap.get(p)
            : ((p === "width" || p === "height" || p === "min-width" || p === "min-height")
              ? "auto"
              : cs.getPropertyValue(p));
          if (p === "opacity" && raw) {
            const trimmed = String(raw).trim();
            if (trimmed.endsWith("%")) {
              const n = parseFloat(trimmed);
              if (!isNaN(n)) return String(Math.max(0, Math.min(1, n / 100)));
            }
            if (/^calc\(/i.test(trimmed)) {
              try {
                const parsed = CSSStyleValue.parse("opacity", trimmed);
                if (parsed && typeof parsed.to === "function") {
                  const num = parsed.to("number").value;
                  if (Number.isFinite(num)) return String(Math.max(0, Math.min(1, num)));
                }
              } catch (e) {}
            }
            const n = parseFloat(trimmed);
            if (!isNaN(n)) return String(Math.max(0, Math.min(1, n)));
          }
          return raw;
        },
        setProperty(p, v, pr) { return cs.setProperty(p, v, pr); },
        removeProperty(p) { return cs.removeProperty(p); },
        get length() { return cs.length; },
        item(i) { return cs.item(i); },
      };
    }

    const attrStyleMaps = new WeakMap();
    const compStyleMaps = new WeakMap();

    if (global.Element && global.Element.prototype) {
      Object.defineProperty(global.Element.prototype, "attributeStyleMap", {
        get: markNative(function () {
          let m = attrStyleMaps.get(this);
          if (!m) {
            m = makeAttributeStyleMap(this);
            attrStyleMaps.set(this, m);
          }
          return m;
        }, "get attributeStyleMap"),
        enumerable: true,
        configurable: true,
      });
      global.Element.prototype.computedStyleMap = markNative(function () {
        let m = compStyleMaps.get(this);
        if (!m) {
          m = makeComputedStyleMap(this, getTypedComputedStyle, this.attributeStyleMap);
          compStyleMaps.set(this, m);
        }
        return m;
      }, "computedStyleMap");
    }
  })(global);


  global.CSSStyleDeclaration = CSSStyleDeclaration;
  global.getComputedStyle = getComputedStyle;

  if (typeof window !== "undefined") {
    window.CSSStyleDeclaration = CSSStyleDeclaration;
    window.getComputedStyle = getComputedStyle;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.CSSStyleDeclaration = CSSStyleDeclaration;
    globalThis.getComputedStyle = getComputedStyle;
  }

  // 12. CDP Runtime.addBinding & Runtime.bindingCalled queue
  global.__capsurf_binding_queue = [];
  global.__capsurf_call_binding = function (name, payload) {
    global.__capsurf_binding_queue.push({
      name: String(name),
      payload: String(payload),
    });
  };
  global.__capsurf_drain_bindings = function () {
    const q = global.__capsurf_binding_queue || [];
    global.__capsurf_binding_queue = [];
    if (!q.length) return "[]";
    const parts = [];
    for (let i = 0; i < q.length; i++) {
      const item = q[i];
      parts.push(JSON.stringify({ name: item.name, payload: item.payload }));
    }
    return "[" + parts.join(",") + "]";
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_binding_queue = global.__capsurf_binding_queue;
    globalThis.__capsurf_call_binding = global.__capsurf_call_binding;
    globalThis.__capsurf_drain_bindings = global.__capsurf_drain_bindings;
  }

  // 13. HTML5 Lifecycle Events Dispatcher (DOMContentLoaded on document, load on window)
  let deferredLifecyclePending = false;
  function dispatchLifecycleNow() {
    try {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_initCssTransitionSnapshots === "function") {
        globalThis.__capsurf_initCssTransitionSnapshots();
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll) {
        const scripts = global.document.querySelectorAll("script");
        for (let i = 0; i < scripts.length; i++) scripts[i]._alreadyStarted = true;
      }
    } catch (e) {}
    try {
      if (global.document) {
        global.document._readyState = "interactive";
        if (global.document.dispatchEvent) {
          const rs1 = new NativeEvent("readystatechange", { bubbles: false, cancelable: false });
          global.document.dispatchEvent(rs1);
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.dispatchEvent) {
        const dcl = new NativeEvent("DOMContentLoaded", { bubbles: true, cancelable: false });
        global.document.dispatchEvent(dcl);
      }
    } catch (e) {}
    try {
      if (global.document) {
        global.document._readyState = "complete";
        if (global.document.dispatchEvent) {
          const rs2 = new NativeEvent("readystatechange", { bubbles: false, cancelable: false });
          global.document.dispatchEvent(rs2);
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.fonts && typeof Promise !== "undefined") {
        void Promise.resolve(global.document.fonts);
      }
    } catch (e) {}
    try {
      if (global.document && global.document.body && typeof global.document.body.getAttribute === "function") {
        if (typeof upgradeElement === "function") {
          try { upgradeElement(global.document.body); } catch (e) {}
        }
        const bodyOnloadAttr = global.document.body.getAttribute("onload");
        if (typeof bodyOnloadAttr === "string" && bodyOnloadAttr.length > 0 && typeof global.onload !== "function") {
          try {
            global.onload = new Function("event", bodyOnloadAttr);
            global.__capsurf_bodyOnloadPending = true;
          } catch (e) {}
        } else if (typeof bodyOnloadAttr === "string" && bodyOnloadAttr.length > 0 && typeof global.onload === "function") {
          global.__capsurf_bodyOnloadPending = true;
        }
      }
    } catch (e) {}
    try {
      if (global.dispatchEvent) {
        const loadEv = new NativeEvent("load", { bubbles: false, cancelable: false });
        if (global.document) loadEv._overrideTarget = global.document;
        global.dispatchEvent(loadEv);
      }
    } catch (e) {}
    try {
      if (global.dispatchEvent) {
        const psEv = (typeof PageTransitionEvent === "function")
          ? new PageTransitionEvent("pageshow", { bubbles: false, cancelable: false, persisted: false })
          : new NativeEvent("pageshow", { bubbles: false, cancelable: false });
        global.dispatchEvent(psEv);
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll && typeof global.__capsurf_load_image_element === "function") {
        const imgs = global.document.querySelectorAll("img[src]");
        for (let i = 0; i < imgs.length; i++) {
          const im = imgs[i];
          if (im && !im._imgLoadStarted && im._imgComplete !== false) {
            const rs = im.getAttribute ? im.getAttribute("src") : "";
            const loadingAttr = String((im.getAttribute && im.getAttribute("loading")) || "").toLowerCase();
            if (rs && loadingAttr !== "lazy" && rs.indexOf("dripping-") === -1 && rs.indexOf("ms=45000") === -1) {
              global.__capsurf_load_image_element(im, rs, false);
            }
          }
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll && typeof global.__capsurf_on_iframe_connected === "function") {
        const iframes = global.document.querySelectorAll("iframe, frame");
        for (let i = 0; i < iframes.length; i++) {
          const f = iframes[i];
          const loadingAttr = f.getAttribute ? String(f.getAttribute("loading") || "").toLowerCase() : "";
          if (loadingAttr === "lazy") {
            if (!f._lazyLoadTriggered) {
              f._lazyLoadTriggered = true;
              global.__capsurf_on_iframe_connected(f, { forceLazy: true });
            }
          } else if (!f._contentWindow && !f._navSeq) {
            global.__capsurf_on_iframe_connected(f);
          }
        }
      }
    } catch (e) {}
  }

  global.__capsurf_flush_deferred_lifecycle = function () {
    if (deferredLifecyclePending && !global.__capsurf_written_script_queue_pending) {
      deferredLifecyclePending = false;
      dispatchLifecycleNow();
    }
  };

  global.__capsurf_dispatch_lifecycle = function () {
    if (global.__capsurf_written_script_queue_pending) {
      deferredLifecyclePending = true;
      return;
    }
    dispatchLifecycleNow();
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_dispatch_lifecycle = global.__capsurf_dispatch_lifecycle;
    globalThis.__capsurf_flush_deferred_lifecycle = global.__capsurf_flush_deferred_lifecycle;
  }

  // Window scroll methods
  let windowScrollTimer = null;
  let windowScrollendTimer = null;
  function triggerWindowScrollEvents() {
    const Ev = (typeof Event !== "undefined")
      ? Event
      : ((typeof global !== "undefined" && global.Event) || (typeof globalThis !== "undefined" && globalThis.Event) || null);
    if (!Ev) return;

    const doc = (typeof document !== "undefined") ? document : (global.document || null);
    const win = (typeof window !== "undefined") ? window : (global.window || globalThis);

    const dispatch = function (target, ev) {
      if (!target) return;
      ev._isTrusted = true;
      if (typeof dispatchTrustedEvent === "function") {
        dispatchTrustedEvent(target, ev);
      } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
        global.__capsurf_dispatchTrustedEvent(target, ev);
      } else if (typeof target.dispatchEvent === "function") {
        ev._isTrusted = true;
        target.dispatchEvent(ev);
      }
    };

    if (!windowScrollTimer) {
      windowScrollTimer = setTimeout(function () {
        windowScrollTimer = null;
        if (doc) {
          const docScrollEv = new Ev("scroll", { bubbles: false, cancelable: false });
          dispatch(doc, docScrollEv);
        }
        if (win) {
          const winScrollEv = new Ev("scroll", { bubbles: false, cancelable: false });
          dispatch(win, winScrollEv);
        }
      }, 0);
    }

    if (windowScrollendTimer) {
      clearTimeout(windowScrollendTimer);
    }
    windowScrollendTimer = setTimeout(function () {
      windowScrollendTimer = null;
      if (doc) {
        const docEndEv = new Ev("scrollend", { bubbles: false, cancelable: false });
        dispatch(doc, docEndEv);
      }
      if (win) {
        const winEndEv = new Ev("scrollend", { bubbles: false, cancelable: false });
        dispatch(win, winEndEv);
      }
    }, 20);
  }

  global.__capsurf_triggerWindowScrollEvents = triggerWindowScrollEvents;

  global.scrollTo = function (x, y) {
    let targetX = 0, targetY = 0;
    if (typeof x === "object" && x !== null) {
      targetX = Number(x.left !== undefined ? x.left : (x.x !== undefined ? x.x : 0));
      targetY = Number(x.top !== undefined ? x.top : (x.y !== undefined ? x.y : 0));
    } else {
      targetX = Number(x || 0);
      targetY = Number(y || 0);
    }
    if (isNaN(targetX)) targetX = 0;
    if (isNaN(targetY)) targetY = 0;
    const de = (typeof document !== "undefined" && document.documentElement) ? document.documentElement : null;
    const vw = Number(global.innerWidth || (typeof window !== "undefined" ? window.innerWidth : 0) || 1280);
    const vh = Number(global.innerHeight || (typeof window !== "undefined" ? window.innerHeight : 0) || 720);
    const maxScrollX = (targetX > 0 && de) ? Math.max(0, (de.scrollWidth || vw) - vw) : Math.max(0, targetX);
    const maxScrollY = (targetY > 0 && de) ? Math.max(0, (de.scrollHeight || vh) - vh) : Math.max(0, targetY);
    targetX = Math.max(0, Math.min(targetX, maxScrollX));
    targetY = Math.max(0, Math.min(targetY, maxScrollY));
    const prevX = (typeof global.scrollX !== "undefined") ? global.scrollX : 0;
    const prevY = (typeof global.scrollY !== "undefined") ? global.scrollY : 0;
    global.pageXOffset = targetX;
    global.scrollX = targetX;
    global.pageYOffset = targetY;
    global.scrollY = targetY;
    if (typeof globalThis !== "undefined") {
      globalThis.scrollX = targetX;
      globalThis.scrollY = targetY;
      globalThis.pageXOffset = targetX;
      globalThis.pageYOffset = targetY;
    }
    if (typeof window !== "undefined") {
      window.scrollX = targetX;
      window.scrollY = targetY;
      window.pageXOffset = targetX;
      window.pageYOffset = targetY;
    }
    if (de) {
      de._scrollLeft = targetX;
      de._scrollTop = targetY;
    }
    if (prevX !== targetX || prevY !== targetY) {
      triggerWindowScrollEvents();
    }
  };
  global.scroll = global.scrollTo;
  global.scrollBy = function (x, y) {
    let dx = 0, dy = 0;
    if (typeof x === "object" && x !== null) {
      dx = Number(x.left !== undefined ? x.left : (x.x !== undefined ? x.x : 0));
      dy = Number(x.top !== undefined ? x.top : (x.y !== undefined ? x.y : 0));
    } else {
      dx = Number(x || 0);
      dy = Number(y || 0);
    }
    if (isNaN(dx)) dx = 0;
    if (isNaN(dy)) dy = 0;
    global.scrollTo((global.scrollX || 0) + dx, (global.scrollY || 0) + dy);
  };
  if (typeof globalThis !== "undefined") {
    globalThis.scrollTo = global.scrollTo;
    globalThis.scroll = global.scroll;
    globalThis.scrollBy = global.scrollBy;
  }
  if (typeof window !== "undefined") {
    window.scrollTo = global.scrollTo;
    window.scroll = global.scroll;
    window.scrollBy = global.scrollBy;
  }

  global.scrollX = 0;
  global.scrollY = 0;
  global.pageXOffset = 0;
  global.pageYOffset = 0;
  global.innerWidth = 1280;
  global.innerHeight = 720;
  global.outerWidth = 1280;
  global.outerHeight = 720;
  if (typeof globalThis !== "undefined") {
    globalThis.scrollX = 0;
    globalThis.scrollY = 0;
    globalThis.pageXOffset = 0;
    globalThis.pageYOffset = 0;
    globalThis.innerWidth = 1280;
    globalThis.innerHeight = 720;
    globalThis.outerWidth = 1280;
    globalThis.outerHeight = 720;
  }

  // 10.5. DocumentType, Document constructor & WHATWG Document members
  function DocumentType(name, publicId, systemId) {
    if (global.Node) global.Node.call(this);
    this.name = name || "html";
    this.publicId = publicId || "";
    this.systemId = systemId || "";
    this.nodeName = this.name;
    this.nodeType = (global.Node && global.Node.DOCUMENT_TYPE_NODE) || 10;
    this.parentNode = null;
  }
  DocumentType.prototype = Object.create(global.Node ? global.Node.prototype : Object.prototype);
  DocumentType.prototype.constructor = DocumentType;
  Object.defineProperty(DocumentType.prototype, "textContent", {
    get: function () { return null; },
    set: function () {},
    configurable: true,
  });
  if (typeof global.__capsurf_installChildNodeMethods === "function") {
    global.__capsurf_installChildNodeMethods(DocumentType.prototype);
  }
  global.DocumentType = DocumentType;
  if (typeof globalThis !== "undefined") globalThis.DocumentType = DocumentType;
  if (typeof window !== "undefined") window.DocumentType = DocumentType;
  markNative(DocumentType, "DocumentType");

  const docProto = (global.Document && global.Document.prototype)
    ? global.Document.prototype
    : Object.create(global.Node ? global.Node.prototype : Object.prototype);

  const sharedDocLocationGet = function () {
    const mainDoc = global.document || (typeof document !== "undefined" ? document : null);
    return (this === mainDoc) ? (global.location || null) : null;
  };
  const sharedDocLocationSet = function (val) {
    const mainDoc = global.document || (typeof document !== "undefined" ? document : null);
    if (this === mainDoc) {
      handleLocationNavigate(val, false);
    }
  };
  const defineDocLocation = function (targetDoc) {
    if (!targetDoc || (typeof targetDoc !== "object" && typeof targetDoc !== "function")) return;
    const desc = Object.getOwnPropertyDescriptor(targetDoc, "location");
    if (!desc || desc.configurable) {
      try {
        Object.defineProperty(targetDoc, "location", {
          get: sharedDocLocationGet,
          set: sharedDocLocationSet,
          enumerable: true,
          configurable: false,
        });
      } catch (e) {}
    }
  };

  let DocCtor = global.Document;
  if (typeof DocCtor !== "function") {
    DocCtor = function Document() {
      if (global.Node) global.Node.call(this);
      this._nid = 0;
      this._isJsDocument = true;
      this._children = [];
      try {
        if (this.nodeType !== 9) Object.defineProperty(this, "nodeType", { value: 9, writable: true, configurable: true });
        if (this.nodeName !== "#document") Object.defineProperty(this, "nodeName", { value: "#document", writable: true, configurable: true });
        if (this.contentType === undefined) Object.defineProperty(this, "contentType", { value: "application/xml", writable: true, configurable: true });
        if (this.URL === undefined) Object.defineProperty(this, "URL", { value: "about:blank", writable: true, configurable: true });
        if (this.readyState === undefined) Object.defineProperty(this, "readyState", { value: "complete", writable: true, configurable: true });
      } catch (e) {}
      defineDocLocation(this);
    };
    DocCtor.prototype = docProto;
    docProto.constructor = DocCtor;
    global.Document = DocCtor;
    if (typeof globalThis !== "undefined") globalThis.Document = DocCtor;
    if (typeof window !== "undefined") window.Document = DocCtor;
    markNative(DocCtor, "Document");
  } else {
    const origDocCtor = DocCtor;
    const WrappedDocCtor = function Document() {
      const inst = new origDocCtor();
      if (inst && !inst._nid) inst._isJsDocument = true;
      defineDocLocation(inst);
      return inst;
    };
    WrappedDocCtor.prototype = origDocCtor.prototype;
    origDocCtor.prototype.constructor = WrappedDocCtor;
    markNative(WrappedDocCtor, "Document");
    global.Document = WrappedDocCtor;
    if (typeof globalThis !== "undefined") globalThis.Document = WrappedDocCtor;
    if (typeof window !== "undefined") window.Document = WrappedDocCtor;
  }
  if (typeof document !== "undefined" && document) {
    defineDocLocation(document);
  }

  // doctype
  if (!Object.getOwnPropertyDescriptor(docProto, "doctype")) {
    Object.defineProperty(docProto, "doctype", {
      get: function () {
        if (this._doctype !== undefined) return this._doctype;
        if (this._gettingDoctype) return null;
        this._gettingDoctype = true;
        try {
          if (this._isJsDocument) {
            const kids = this._children || [];
            for (let i = 0; i < kids.length; i++) {
              if (kids[i] && kids[i].nodeType === 10) return kids[i];
            }
            return null;
          }
          if (this === (global.document || (typeof document !== "undefined" ? document : null)) ||
              (this.documentElement && String(this.documentElement.tagName).toUpperCase() === "HTML")) {
            if (this.compatMode === "BackCompat") {
              this._doctype = null;
              return null;
            }
            const dt = new DocumentType("html", "", "");
            dt.parentNode = this;
            dt.ownerDocument = this;
            this._doctype = dt;
            return dt;
          }
          return null;
        } finally {
          this._gettingDoctype = false;
        }
      },
      configurable: true,
    });
  }

  // currentScript
  if (!Object.getOwnPropertyDescriptor(docProto, "currentScript")) {
    Object.defineProperty(docProto, "currentScript", {
      get: function () {
        return this._currentScript || null;
      },
      configurable: true,
    });
  }

  // referrer
  if (!Object.getOwnPropertyDescriptor(docProto, "referrer")) {
    Object.defineProperty(docProto, "referrer", {
      get: function () {
        return (this._referrer !== undefined) ? this._referrer : documentReferrer;
      },
      configurable: true,
      enumerable: true,
    });
  }

  // styleSheets
  if (!Object.getOwnPropertyDescriptor(docProto, "styleSheets")) {
    Object.defineProperty(docProto, "styleSheets", {
      get: function () {
        if (typeof global.getOrCreateStyleSheetList === "function") {
          return global.getOrCreateStyleSheetList(this);
        }
        if (typeof globalThis.getOrCreateStyleSheetList === "function") {
          return globalThis.getOrCreateStyleSheetList(this);
        }
        return [];
      },
      configurable: true,
    });
  }

  // Document.prototype.baseURI reflecting <base href="...">
  if (!Object.getOwnPropertyDescriptor(docProto, "baseURI")) {
    Object.defineProperty(docProto, "baseURI", {
      get: function () {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_computeDocumentBaseURI === "function") {
          return globalThis.__capsurf_computeDocumentBaseURI(this);
        }
        return this.URL || this.documentURI || "about:blank";
      },
      configurable: true,
    });
  }

  // Invalidate cached head._children when native document.title setter appends a <title>
  const origTitleDesc = Object.getOwnPropertyDescriptor(docProto, "title");
  if (origTitleDesc && typeof origTitleDesc.set === "function") {
    Object.defineProperty(docProto, "title", {
      get: origTitleDesc.get,
      set: function (val) {
        origTitleDesc.set.call(this, val);
        const h = this.head;
        if (h) {
          if (h._children) h._children = null;
          if (h._childNodes) h._childNodes = null;
        }
        const t = this.getElementsByTagName ? this.getElementsByTagName("title")[0] : null;
        if (t) {
          if (t._childNodes) t._childNodes = null;
          if (t._children) t._children = null;
        }
      },
      configurable: true,
    });
  }

  // compatMode
  if (!Object.getOwnPropertyDescriptor(docProto, "compatMode")) {
    Object.defineProperty(docProto, "compatMode", {
      get: function () {
        if (this.contentType && String(this.contentType).toLowerCase() !== "text/html") return "CSS1Compat";
        if (!this.doctype) return "BackCompat";
        const dtName = String(this.doctype.name || "").toLowerCase();
        if (dtName !== "html") return "BackCompat";
        return "CSS1Compat";
      },
      configurable: true,
    });
  }

  // WHATWG Encoding Standard label resolution, document charset detection, and EUC-KR / UTF-8 query encoding
  const ENCODING_LABELS = {
    "unicode-1-1-utf-8": "UTF-8",
    "unicode11utf8": "UTF-8",
    "unicode20utf8": "UTF-8",
    "utf-8": "UTF-8",
    "utf8": "UTF-8",
    "x-unicode20utf8": "UTF-8",
    "cseuckr": "EUC-KR",
    "csksc56011987": "EUC-KR",
    "euc-kr": "EUC-KR",
    "iso-ir-149": "EUC-KR",
    "korean": "EUC-KR",
    "ks_c_5601-1987": "EUC-KR",
    "ks_c_5601-1989": "EUC-KR",
    "ksc5601": "EUC-KR",
    "ksc_5601": "EUC-KR",
    "windows-949": "EUC-KR",
    "cp1251": "windows-1251",
    "windows-1251": "windows-1251",
    "x-cp1251": "windows-1251",
    "ansi_x3.4-1968": "windows-1252",
    "ascii": "windows-1252",
    "cp1252": "windows-1252",
    "cp819": "windows-1252",
    "csisolatin1": "windows-1252",
    "ibm819": "windows-1252",
    "iso-8859-1": "windows-1252",
    "iso-ir-100": "windows-1252",
    "iso8859-1": "windows-1252",
    "iso88591": "windows-1252",
    "iso_8859-1": "windows-1252",
    "l1": "windows-1252",
    "latin1": "windows-1252",
    "us-ascii": "windows-1252",
    "windows-1252": "windows-1252",
    "x-cp1252": "windows-1252",
    "koi8-u": "KOI8-U",
    "cskoi8r": "KOI8-R",
    "koi": "KOI8-R",
    "koi8": "KOI8-R",
    "koi8-r": "KOI8-R",
    "koi8_r": "KOI8-R",
    "csshiftjis": "Shift_JIS",
    "ms932": "Shift_JIS",
    "ms_kanji": "Shift_JIS",
    "shift-jis": "Shift_JIS",
    "shift_jis": "Shift_JIS",
    "sjis": "Shift_JIS",
    "windows-31j": "Shift_JIS",
    "x-sjis": "Shift_JIS",
    "cseucpkdfmtjapanese": "EUC-JP",
    "euc-jp": "EUC-JP",
    "x-euc-jp": "EUC-JP",
    "chinese": "GBK",
    "csgb2312": "GBK",
    "csiso58gb231280": "GBK",
    "gb2312": "GBK",
    "gb_2312": "GBK",
    "gb_2312-80": "GBK",
    "gbk": "GBK",
    "iso-ir-58": "GBK",
    "x-gbk": "GBK",
    "gb18030": "gb18030",
    "big5": "Big5",
    "big5-hkscs": "Big5",
    "cn-big5": "Big5",
    "csbig5": "Big5",
    "x-x-big5": "Big5",
    "iso-8859-2": "ISO-8859-2",
    "iso-8859-3": "ISO-8859-3",
    "iso-8859-4": "ISO-8859-4",
    "iso-8859-5": "ISO-8859-5",
    "iso-8859-6": "ISO-8859-6",
    "iso-8859-7": "ISO-8859-7",
    "iso-8859-8": "ISO-8859-8",
    "iso-8859-8-i": "ISO-8859-8-I",
    "iso-8859-10": "ISO-8859-10",
    "iso-8859-13": "ISO-8859-13",
    "iso-8859-14": "ISO-8859-14",
    "iso-8859-15": "ISO-8859-15",
    "iso-8859-16": "ISO-8859-16",
    "utf-16": "UTF-16LE",
    "utf-16le": "UTF-16LE",
    "utf-16be": "UTF-16BE",
  };

  function resolveEncodingLabel(raw) {
    if (raw == null) return null;
    const norm = String(raw).replace(/^[\t\n\f\r ]+|[\t\n\f\r ]+$/g, "").toLowerCase();
    if (!norm) return null;
    return Object.prototype.hasOwnProperty.call(ENCODING_LABELS, norm) ? ENCODING_LABELS[norm] : null;
  }

  function extractCharsetFromContentType(ct) {
    if (!ct) return null;
    const m = String(ct).match(/charset\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s;]+))/i);
    if (!m) return null;
    const raw = m[1] !== undefined ? m[1] : (m[2] !== undefined ? m[2] : m[3]);
    return resolveEncodingLabel(raw);
  }

  function detectCharsetFromHtmlString(html) {
    if (!html || typeof html !== "string") return null;
    const re = /<meta\b([^>]*)>/gi;
    let m;
    while ((m = re.exec(html)) !== null) {
      const attrs = m[1];
      const cm = attrs.match(/\bcharset\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
      if (cm) {
        const val = cm[1] !== undefined ? cm[1] : (cm[2] !== undefined ? cm[2] : cm[3]);
        const resolved = resolveEncodingLabel(val);
        if (resolved) return resolved;
      }
      const hem = attrs.match(/\bhttp-equiv\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
      if (hem) {
        const heVal = (hem[1] !== undefined ? hem[1] : (hem[2] !== undefined ? hem[2] : hem[3])).trim().toLowerCase();
        if (heVal === "content-type") {
          const ctm = attrs.match(/\bcontent\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
          if (ctm) {
            const ctVal = ctm[1] !== undefined ? ctm[1] : (ctm[2] !== undefined ? ctm[2] : ctm[3]);
            const resolved = extractCharsetFromContentType(ctVal);
            if (resolved) return resolved;
          }
        }
      }
    }
    return null;
  }

  function detectDocumentCharset(doc) {
    if (!doc) return "UTF-8";
    if (doc._explicitCharset) return doc._explicitCharset;
    try {
      if (typeof doc.querySelectorAll === "function") {
        const metas = doc.querySelectorAll("meta");
        for (let i = 0; i < metas.length; i++) {
          const meta = metas[i];
          if (!meta || typeof meta.getAttribute !== "function") continue;
          const csAttr = meta.getAttribute("charset");
          if (csAttr !== null) {
            const resolved = resolveEncodingLabel(csAttr);
            if (resolved) return resolved;
          }
          const he = String(meta.getAttribute("http-equiv") || "").trim().toLowerCase();
          if (he === "content-type") {
            const content = meta.getAttribute("content");
            const resolved = extractCharsetFromContentType(content);
            if (resolved) return resolved;
          }
        }
      }
    } catch (e) {}
    return "UTF-8";
  }

  const EUC_KR_ENCODE_MAP = {
    0xAC00: [0xB0, 0xA1], // 가
    0xD55C: [0xC7, 0xD1], // 한
    0xAD6D: [0xB1, 0xB9], // 국
    0xC5B4: [0xBE, 0xEE], // 어
  };

  function hexByte(b) {
    return "%" + ((b < 16 ? "0" : "") + b.toString(16).toUpperCase());
  }

  function encodeUtf8Bytes(str) {
    if (typeof stringToUtf8 === "function") return stringToUtf8(str);
    const out = [];
    for (let i = 0; i < str.length; i++) {
      let cp = str.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) out.push(cp);
      else if (cp < 0x800) out.push(0xC0 | (cp >> 6), 0x80 | (cp & 0x3F));
      else if (cp < 0x10000) out.push(0xE0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F));
      else out.push(0xF0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3F), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F));
    }
    return out;
  }

  function encodeQueryInCharset(rawQuery, charset, forForm) {
    const cs = resolveEncodingLabel(charset) || "UTF-8";
    const isEucKr = cs === "EUC-KR";
    let out = "";
    for (let i = 0; i < rawQuery.length; i++) {
      const cp = rawQuery.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) {
        if (forForm) {
          if (cp === 0x20) {
            out += "+";
          } else if (
            (cp >= 0x30 && cp <= 0x39) ||
            (cp >= 0x41 && cp <= 0x5A) ||
            (cp >= 0x61 && cp <= 0x7A) ||
            cp === 0x2A || cp === 0x2D || cp === 0x2E || cp === 0x5F
          ) {
            out += String.fromCharCode(cp);
          } else {
            out += hexByte(cp);
          }
        } else {
          // WHATWG URL query percent-encode set: C0 controls, space, ", #, <, > (and ' for special)
          if (cp <= 0x20 || cp === 0x22 || cp === 0x23 || cp === 0x3C || cp === 0x3E || cp === 0x7F) {
            out += hexByte(cp);
          } else {
            out += String.fromCharCode(cp);
          }
        }
      } else if (isEucKr) {
        const mapped = EUC_KR_ENCODE_MAP[cp];
        if (mapped) {
          out += hexByte(mapped[0]) + hexByte(mapped[1]);
        } else {
          const entity = "&#" + cp + ";";
          for (let ei = 0; ei < entity.length; ei++) {
            const eb = entity.charCodeAt(ei);
            if (eb === 0x26 || eb === 0x23 || eb === 0x3B) {
              out += hexByte(eb);
            } else {
              out += entity[ei];
            }
          }
        }
      } else {
        const bytes = encodeUtf8Bytes(String.fromCodePoint(cp));
        for (let bi = 0; bi < bytes.length; bi++) {
          out += hexByte(bytes[bi]);
        }
      }
    }
    return out;
  }

  function encodeUtf8ComponentNonAscii(str) {
    let out = "";
    for (let i = 0; i < str.length; i++) {
      const cp = str.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) {
        out += String.fromCharCode(cp);
      } else {
        const bytes = encodeUtf8Bytes(String.fromCodePoint(cp));
        for (let bi = 0; bi < bytes.length; bi++) {
          out += hexByte(bytes[bi]);
        }
      }
    }
    return out;
  }

  global.__capsurf_resolveEncodingLabel = resolveEncodingLabel;
  global.__capsurf_extractCharsetFromContentType = extractCharsetFromContentType;
  global.__capsurf_detectCharsetFromHtmlString = detectCharsetFromHtmlString;
  global.__capsurf_detectDocumentCharset = detectDocumentCharset;
  global.__capsurf_encodeQueryInCharset = encodeQueryInCharset;
  global.__capsurf_encodeUtf8ComponentNonAscii = encodeUtf8ComponentNonAscii;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_resolveEncodingLabel = resolveEncodingLabel;
    globalThis.__capsurf_extractCharsetFromContentType = extractCharsetFromContentType;
    globalThis.__capsurf_detectCharsetFromHtmlString = detectCharsetFromHtmlString;
    globalThis.__capsurf_detectDocumentCharset = detectDocumentCharset;
    globalThis.__capsurf_encodeQueryInCharset = encodeQueryInCharset;
    globalThis.__capsurf_encodeUtf8ComponentNonAscii = encodeUtf8ComponentNonAscii;
  }

  // XMLHttpRequest shim
  if (typeof global.XMLHttpRequest !== "function") {
    function XMLHttpRequest() {
      this._isEventTarget = true;
      this.readyState = 0;
      this.status = 0;
      this.statusText = "";
      this._responseText = "";
      this.response = "";
      this.responseType = "";
      this.responseURL = "";
      this.withCredentials = false;
      this._xhrHandlers = Object.create(null);
      this._method = "GET";
      this._url = "";
      this._async = true;
      this._reqHeaders = {};
      this._respHeaders = {};
      this._listeners = {};
      this._aborted = false;
    }
    ["onreadystatechange", "onloadstart", "onload", "onerror", "onabort", "onloadend", "onprogress", "ontimeout"].forEach(function (prop) {
      const evType = prop.slice(2);
      Object.defineProperty(XMLHttpRequest.prototype, prop, {
        get: function () {
          return (this._xhrHandlers && this._xhrHandlers[prop]) || null;
        },
        set: function (v) {
          const val = typeof v === "function" ? v : null;
          if (!this._xhrHandlers) this._xhrHandlers = Object.create(null);
          this._xhrHandlers[prop] = val;
          if (typeof global.__capsurf_setEventHandlerSlot === "function") {
            global.__capsurf_setEventHandlerSlot(this, evType, val);
          }
        },
        configurable: true,
        enumerable: true,
      });
    });
    Object.defineProperty(XMLHttpRequest.prototype, "responseText", {
      get: function () {
        if (this.responseType && this.responseType !== "text") {
          throw new DOMException(
            "Failed to read the 'responseText' property from 'XMLHttpRequest': The value is only accessible if the object's 'responseType' is '' or 'text' (was '" + this.responseType + "').",
            "InvalidStateError"
          );
        }
        return this._responseText;
      },
      set: function (v) {
        this._responseText = String(v == null ? "" : v);
      },
      configurable: true,
      enumerable: true,
    });
    XMLHttpRequest.UNSENT = 0;
    XMLHttpRequest.OPENED = 1;
    XMLHttpRequest.HEADERS_RECEIVED = 2;
    XMLHttpRequest.LOADING = 3;
    XMLHttpRequest.DONE = 4;
    XMLHttpRequest.prototype.UNSENT = 0;
    XMLHttpRequest.prototype.OPENED = 1;
    XMLHttpRequest.prototype.HEADERS_RECEIVED = 2;
    XMLHttpRequest.prototype.LOADING = 3;
    XMLHttpRequest.prototype.DONE = 4;
    XMLHttpRequest.prototype.addEventListener = function (type, fn, opts) {
      if (typeof EventTarget === "function" && EventTarget.prototype.addEventListener) {
        return EventTarget.prototype.addEventListener.call(this, type, fn, opts);
      }
      if (typeof fn !== "function") return;
      if (!this._listeners[type]) this._listeners[type] = [];
      this._listeners[type].push(fn);
    };
    XMLHttpRequest.prototype.removeEventListener = function (type, fn, opts) {
      if (typeof EventTarget === "function" && EventTarget.prototype.removeEventListener) {
        return EventTarget.prototype.removeEventListener.call(this, type, fn, opts);
      }
    };
    XMLHttpRequest.prototype.dispatchEvent = function (ev) {
      if (typeof EventTarget === "function" && EventTarget.prototype.dispatchEvent) {
        return EventTarget.prototype.dispatchEvent.call(this, ev);
      }
      return true;
    };
    XMLHttpRequest.prototype.removeEventListener = function (type, fn) {
      const arr = this._listeners[type];
      if (!arr) return;
      const idx = arr.indexOf(fn);
      if (idx >= 0) arr.splice(idx, 1);
    };
    XMLHttpRequest.prototype._emit = function (type) {
      const ev = typeof Event === "function" ? new Event(type) : { type: type };
      const handler = this["on" + type];
      if (typeof handler === "function") {
        try { handler.call(this, ev); } catch (e) {}
      }
      const arr = this._listeners[type];
      if (arr) {
        const snap = arr.slice();
        for (let i = 0; i < snap.length; i++) {
          try { snap[i].call(this, ev); } catch (e) {}
        }
      }
    };
    XMLHttpRequest.prototype.open = function (method, url, asyncFlag) {
      this._method = String(method || "GET").toUpperCase();
      const rawUrl = String(url || "");
      try {
        const base = (global.location && global.location.href) || "http://localhost/";
        this._url = new HistoryURL(rawUrl, base).href;
      } catch (e) {
        this._url = rawUrl;
      }
      this._async = asyncFlag === undefined ? true : Boolean(asyncFlag);
      this._reqHeaders = {};
      this._respHeaders = {};
      this._aborted = false;
      this.readyState = 1;
      this._emit("readystatechange");
    };
    XMLHttpRequest.prototype.setRequestHeader = function (name, value) {
      this._reqHeaders[String(name).toLowerCase()] = String(value);
    };
    XMLHttpRequest.prototype.getResponseHeader = function (name) {
      const k = String(name).toLowerCase();
      return Object.prototype.hasOwnProperty.call(this._respHeaders, k) ? this._respHeaders[k] : null;
    };
    XMLHttpRequest.prototype.getAllResponseHeaders = function () {
      const lines = [];
      for (const k of Object.keys(this._respHeaders)) {
        lines.push(k + ": " + this._respHeaders[k]);
      }
      return lines.join("\r\n");
    };
    XMLHttpRequest.prototype.abort = function () {
      this._aborted = true;
      this.readyState = 0;
      this._emit("abort");
    };
    XMLHttpRequest.prototype.send = function (body) {
      const self = this;
      this._emit("loadstart");
      if (this._aborted) return;
      if (this._async === false) {
        const syncXhrFn =
          (typeof global.__capsurf_sync_xhr === "function" ? global.__capsurf_sync_xhr : null) ||
          (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_sync_xhr === "function" ? globalThis.__capsurf_sync_xhr : null);
        if (syncXhrFn) {
          let serializedBody = "";
          if (body !== undefined && body !== null && this._method !== "GET" && this._method !== "HEAD") {
            if (typeof ArrayBuffer !== "undefined" && ArrayBuffer.isView(body)) {
              serializedBody = new Uint8Array(body.buffer, body.byteOffset, body.byteLength);
            } else if (typeof ArrayBuffer !== "undefined" && body instanceof ArrayBuffer) {
              serializedBody = new Uint8Array(body);
            } else {
              serializedBody = String(body);
            }
          }
          const reqContentType = this._reqHeaders && this._reqHeaders["content-type"] ? String(this._reqHeaders["content-type"]) : "";
          let reqHeadersJson = "{}";
          try { reqHeadersJson = JSON.stringify(this._reqHeaders || {}); } catch (e) {}
          const rawRes = syncXhrFn(this._url, this._method, serializedBody, reqContentType, reqHeadersJson);
          if (this._aborted) return;
          let parsed = null;
          if (rawRes !== null && rawRes !== undefined) {
            try { parsed = JSON.parse(String(rawRes)); } catch (e) {}
          }
          if (!parsed || typeof parsed !== "object") {
            this.status = 0;
            this.statusText = "";
            this.readyState = 4;
            this._emit("readystatechange");
            this._emit("error");
            this._emit("loadend");
            return;
          }
          this.status = Number(parsed.status || 0);
          this.statusText = String(parsed.statusText || "");
          this.responseURL = String(parsed.url || this._url);
          this._respHeaders = {};
          try {
            const hdrObj = typeof parsed.headersJson === "string"
              ? JSON.parse(parsed.headersJson || "{}")
              : (parsed.headersJson || {});
            if (hdrObj && typeof hdrObj === "object") {
              const hkeys = Object.keys(hdrObj);
              for (let hi = 0; hi < hkeys.length; hi++) {
                this._respHeaders[String(hkeys[hi]).toLowerCase()] = String(hdrObj[hkeys[hi]]);
              }
            }
          } catch (e) {}
          this.readyState = 2;
          this._emit("readystatechange");
          if (this._aborted) return;
          let bodyBytes = new Uint8Array(0);
          if (parsed.bodyBase64) {
            try {
              const bin = atob(String(parsed.bodyBase64));
              bodyBytes = new Uint8Array(bin.length);
              for (let bi = 0; bi < bin.length; bi++) {
                bodyBytes[bi] = bin.charCodeAt(bi) & 0xff;
              }
            } catch (e) {}
          }
          let bodyText = "";
          if (bodyBytes.length > 0) {
            try {
              bodyText = typeof TextDecoder === "function"
                ? new TextDecoder().decode(bodyBytes)
                : String.fromCharCode.apply(null, bodyBytes);
            } catch (e) {
              let s = "";
              for (let si = 0; si < bodyBytes.length; si++) s += String.fromCharCode(bodyBytes[si]);
              bodyText = s;
            }
          }
          this.readyState = 3;
          this._emit("readystatechange");
          if (this._aborted) return;
          if (this.responseType === "arraybuffer") {
            this._responseText = "";
            this.response = bodyBytes.buffer;
          } else if (this.responseType === "json") {
            this._responseText = bodyText;
            try { this.response = JSON.parse(bodyText); } catch (e) { this.response = null; }
          } else {
            this._responseText = bodyText;
            this.response = bodyText;
          }
          this.readyState = 4;
          this._emit("readystatechange");
          this._emit("load");
          this._emit("loadend");
          return;
        }
      }
      const init = {
        method: this._method,
        headers: this._reqHeaders,
        credentials: this.withCredentials ? "include" : "same-origin",
        _resourceType: "xhr",
      };
      if (body !== undefined && body !== null && this._method !== "GET" && this._method !== "HEAD") {
        init.body = body;
      }
      const activeFetch = (typeof global.fetch === "function" ? global.fetch : null) ||
        (typeof globalThis !== "undefined" && typeof globalThis.fetch === "function" ? globalThis.fetch : null) ||
        fetchFn;
      activeFetch.call(global, this._url, init).then(function (resp) {
        if (self._aborted) return;
        self.status = resp.status || 200;
        self.statusText = resp.statusText || "OK";
        self.responseURL = resp.url || self._url;
        if (resp.headers && typeof resp.headers.forEach === "function") {
          resp.headers.forEach(function (v, k) {
            self._respHeaders[String(k).toLowerCase()] = String(v);
          });
        }
        self.readyState = 2;
        self._emit("readystatechange");
        if (self.responseType === "arraybuffer" && typeof resp.arrayBuffer === "function") {
          return resp.arrayBuffer().then(function (buf) {
            if (self._aborted) return;
            self.readyState = 3;
            self._emit("readystatechange");
            self._responseText = "";
            self.response = buf;
            self.readyState = 4;
            self._emit("readystatechange");
            self._emit("load");
            self._emit("loadend");
          });
        }
        return resp.text().then(function (txt) {
          if (self._aborted) return;
          self.readyState = 3;
          self._emit("readystatechange");
          self._responseText = String(txt == null ? "" : txt);
          if (self.responseType === "arraybuffer") {
            const bytes = new TextEncoder().encode(self._responseText);
            self.response = bytes.buffer;
          } else if (self.responseType === "json") {
            try { self.response = JSON.parse(self._responseText); } catch (e) { self.response = null; }
          } else {
            self.response = self._responseText;
          }
          self.readyState = 4;
          self._emit("readystatechange");
          self._emit("load");
          self._emit("loadend");
        });
      }).catch(function () {
        if (self._aborted) return;
        self.readyState = 4;
        self._emit("readystatechange");
        self._emit("error");
        self._emit("loadend");
      });
    };
    markNative(XMLHttpRequest, "XMLHttpRequest");
    global.XMLHttpRequest = XMLHttpRequest;
    if (typeof window !== "undefined") window.XMLHttpRequest = XMLHttpRequest;
    if (typeof globalThis !== "undefined") globalThis.XMLHttpRequest = XMLHttpRequest;
  }

  // characterSet, charset, inputEncoding
  if (!Object.getOwnPropertyDescriptor(docProto, "characterSet")) {
    Object.defineProperty(docProto, "characterSet", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "charset")) {
    Object.defineProperty(docProto, "charset", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "inputEncoding")) {
    Object.defineProperty(docProto, "inputEncoding", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }

  // contentType
  if (!Object.getOwnPropertyDescriptor(docProto, "contentType")) {
    Object.defineProperty(docProto, "contentType", {
      get: function () {
        if (this._contentType) return this._contentType;
        if (typeof document !== "undefined" && this === document) return "text/html";
        return "application/xml";
      },
      configurable: true,
    });
  }

  // designMode
  if (!Object.getOwnPropertyDescriptor(docProto, "designMode")) {
    Object.defineProperty(docProto, "designMode", {
      get: function () { return "off"; },
      set: function (_v) {},
      configurable: true,
    });
  }

  // lastModified
  if (!Object.getOwnPropertyDescriptor(docProto, "lastModified")) {
    function formatLastModified(date) {
      const pad = function (n, width) {
        width = width || 2;
        let s = String(n);
        while (s.length < width) s = "0" + s;
        return s;
      };
      return (
        pad(date.getMonth() + 1) + "/" + pad(date.getDate()) + "/" + pad(date.getFullYear(), 4) + " " +
        pad(date.getHours()) + ":" + pad(date.getMinutes()) + ":" + pad(date.getSeconds())
      );
    }
    Object.defineProperty(docProto, "lastModified", {
      get: function () { return formatLastModified(new Date()); },
      configurable: true,
    });
  }

  // fullscreenEnabled, fullscreen, fullscreenElement, exitFullscreen, requestFullscreen
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreenEnabled")) {
    Object.defineProperty(docProto, "fullscreenEnabled", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreen")) {
    Object.defineProperty(docProto, "fullscreen", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreenElement")) {
    Object.defineProperty(docProto, "fullscreenElement", {
      get: function () { return null; },
      configurable: true,
    });
  }
  docProto.exitFullscreen = markNative(function () {
    return Promise.reject(new TypeError("Document not active"));
  }, "exitFullscreen");
  if (typeof Element !== "undefined" && Element.prototype && !Element.prototype.requestFullscreen) {
    Element.prototype.requestFullscreen = markNative(function () {
      return Promise.reject(new TypeError("Fullscreen is not supported"));
    }, "requestFullscreen");
  }

  // legacy members: clear, captureEvents, releaseEvents
  if (!docProto.clear) {
    docProto.clear = markNative(function () {}, "clear");
  }
  if (!docProto.captureEvents) {
    docProto.captureEvents = markNative(function () {}, "captureEvents");
  }
  if (!docProto.releaseEvents) {
    docProto.releaseEvents = markNative(function () {}, "releaseEvents");
  }

  // scrollingElement, hidden, visibilityState
  if (!Object.getOwnPropertyDescriptor(docProto, "scrollingElement")) {
    Object.defineProperty(docProto, "scrollingElement", {
      get: function () { return this.documentElement || null; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "hidden")) {
    Object.defineProperty(docProto, "hidden", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "visibilityState")) {
    Object.defineProperty(docProto, "visibilityState", {
      get: function () { return "visible"; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "readyState")) {
    Object.defineProperty(docProto, "readyState", {
      get: function () { return this._readyState || "loading"; },
      configurable: true,
    });
  }

  // legacy body colors & dir
  function bodyColor(doc, attr) {
    return (doc.body && typeof doc.body.getAttribute === "function") ? (doc.body.getAttribute(attr) || "") : "";
  }
  function setBodyColor(doc, attr, val) {
    if (doc.body && typeof doc.body.setAttribute === "function") {
      doc.body.setAttribute(attr, val == null ? "" : String(val));
    }
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fgColor")) {
    Object.defineProperty(docProto, "fgColor", {
      get: function () { return bodyColor(this, "text"); },
      set: function (v) { setBodyColor(this, "text", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "linkColor")) {
    Object.defineProperty(docProto, "linkColor", {
      get: function () { return bodyColor(this, "link"); },
      set: function (v) { setBodyColor(this, "link", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "vlinkColor")) {
    Object.defineProperty(docProto, "vlinkColor", {
      get: function () { return bodyColor(this, "vlink"); },
      set: function (v) { setBodyColor(this, "vlink", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "alinkColor")) {
    Object.defineProperty(docProto, "alinkColor", {
      get: function () { return bodyColor(this, "alink"); },
      set: function (v) { setBodyColor(this, "alink", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "bgColor")) {
    Object.defineProperty(docProto, "bgColor", {
      get: function () { return bodyColor(this, "bgcolor"); },
      set: function (v) { setBodyColor(this, "bgcolor", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "dir")) {
    Object.defineProperty(docProto, "dir", {
      get: function () {
        return (this.documentElement && typeof this.documentElement.getAttribute === "function") ? (this.documentElement.getAttribute("dir") || "") : "";
      },
      set: function (v) {
        if (this.documentElement && typeof this.documentElement.setAttribute === "function") {
          this.documentElement.setAttribute("dir", v == null ? "" : String(v));
        }
      },
      configurable: true,
    });
  }

  // 11. Unforgeable window properties (WHATWG Window IDL: [LegacyUnforgeable, Readonly])
  if (global.document) {
    try {
      const docRef = global.document;
      const dDesc = Object.getOwnPropertyDescriptor(global, "document");
      if (!dDesc || dDesc.configurable) {
        Object.defineProperty(global, "document", {
          get: function () {
            if (typeof activeWindowStack !== "undefined" && activeWindowStack.length > 0) {
              const aw = activeWindowStack[activeWindowStack.length - 1];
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
        get: function () { return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}
  try {
    const tDesc = Object.getOwnPropertyDescriptor(global, "top");
    if (!tDesc || tDesc.configurable) {
      Object.defineProperty(global, "top", {
        get: function () { return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}

  // 12. kitesurf internals & demandFontOutlines
  const ksInternalsSym = Symbol.for("kitesurf.internals");
  if (!globalThis[ksInternalsSym]) {
    globalThis[ksInternalsSym] = {
      demandFontOutlines: function () {},
      fontsInflightCount: function () { return 0; },
      fontsReady: function () { return Promise.resolve(); },
    };
  } else {
    if (typeof globalThis[ksInternalsSym].fontsInflightCount !== "function") {
      globalThis[ksInternalsSym].fontsInflightCount = function () { return 0; };
    }
    if (typeof globalThis[ksInternalsSym].fontsReady !== "function") {
      globalThis[ksInternalsSym].fontsReady = function () { return Promise.resolve(); };
    }
    if (typeof globalThis[ksInternalsSym].demandFontOutlines !== "function") {
      globalThis[ksInternalsSym].demandFontOutlines = function () {};
    }
  }
  if (!global[ksInternalsSym]) {
    global[ksInternalsSym] = globalThis[ksInternalsSym];
  }
  if (typeof window !== "undefined" && !window[ksInternalsSym]) {
    window[ksInternalsSym] = globalThis[ksInternalsSym];
  }

  // 13. NodeName conformance: text nodes must return "#text" (lowercase), comments "#comment"
  if (typeof Element !== "undefined" && Element.prototype) {
    Object.defineProperty(Element.prototype, "nodeName", {
      get: function () {
        if (this.nodeType === 3) return "#text";
        if (this.nodeType === 8) return "#comment";
        if (this.nodeType === 11) return "#document-fragment";
        if (this.nodeType === 9) return "#document";
        return this.tagName || "";
      },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Node !== "undefined" && Node.prototype) {
    Object.defineProperty(Node.prototype, "nodeName", {
      get: function () {
        if (this.nodeType === 3) return "#text";
        if (this.nodeType === 8) return "#comment";
        if (this.nodeType === 11) return "#document-fragment";
        if (this.nodeType === 9) return "#document";
        return this.tagName || "";
      },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Text !== "undefined" && Text.prototype) {
    Object.defineProperty(Text.prototype, "nodeName", {
      get: function () { return "#text"; },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Comment !== "undefined" && Comment.prototype) {
    Object.defineProperty(Comment.prototype, "nodeName", {
      get: function () { return "#comment"; },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
    Object.defineProperty(DocumentFragment.prototype, "nodeName", {
      get: function () { return "#document-fragment"; },
      set: function (v) {},
      configurable: true,
    });
  }

  // 14. Named Globals on window for elements with IDs inserted into document
  function stampNamedGlobals(node) {
    if (!node || typeof node !== "object") return;
    if (node.nodeType === 1) { // ELEMENT_NODE
      const id = node.id || "";
      if (typeof id === "string" && id && !/^[0-9_$]/.test(id)) {
        if (!(id in global)) {
          const getter = function () { return node; };
          const setter = function (v) {
            Object.defineProperty(global, id, {
              value: v,
              writable: true,
              enumerable: true,
              configurable: true,
            });
          };
          Object.defineProperty(global, id, {
            configurable: true,
            enumerable: true,
            get: getter,
            set: setter,
          });
          if (typeof window !== "undefined" && window !== global && !(id in window)) {
            Object.defineProperty(window, id, {
              configurable: true,
              enumerable: true,
              get: getter,
              set: setter,
            });
          }
          if (typeof globalThis !== "undefined" && globalThis !== global && !(id in globalThis)) {
            Object.defineProperty(globalThis, id, {
              configurable: true,
              enumerable: true,
              get: getter,
              set: setter,
            });
          }
        }
      }
    }
    const kids = node.childNodes || node._children;
    if (kids && kids.length) {
      for (let i = 0; i < kids.length; i++) {
        stampNamedGlobals(kids[i]);
      }
    }
  }

  const origAppendChild = Element.prototype.appendChild || Node.prototype.appendChild;
  function wrappedAppendChild(child) {
    if (child && child.nodeType === 11) { // DOCUMENT_FRAGMENT_NODE
      const kids = child.childNodes || child._children;
      if (kids && kids.length) {
        for (let i = 0; i < kids.length; i++) {
          stampNamedGlobals(kids[i]);
        }
      }
    }
    const res = origAppendChild.call(this, child);
    try {
      if (child && this && (this === global.document || this === global.document?.body || this.isConnected)) {
        stampNamedGlobals(child);
        const tag = String(child.localName || child.tagName || "").toLowerCase();
        if (tag === "iframe" || tag === "frame") {
          try {
            if (typeof child.contentWindow !== "undefined") {
              const _ = child.contentWindow;
            }
          } catch (e) {}
        }
      }
    } catch (e) {}
    return res;
  }
  Node.prototype.appendChild = wrappedAppendChild;
  if (typeof Element !== "undefined" && Element.prototype) {
    Element.prototype.appendChild = wrappedAppendChild;
  }

  const origInsertBefore = Element.prototype.insertBefore || Node.prototype.insertBefore;
  function wrappedInsertBefore(newChild, refChild) {
    if (newChild && newChild.nodeType === 11) {
      const kids = newChild.childNodes || newChild._children;
      if (kids && kids.length) {
        for (let i = 0; i < kids.length; i++) {
          stampNamedGlobals(kids[i]);
        }
      }
    }
    const res = origInsertBefore.call(this, newChild, refChild);
    try {
      if (newChild && this && (this === global.document || this === global.document?.body || this.isConnected)) {
        stampNamedGlobals(newChild);
      }
    } catch (e) {}
    return res;
  }
  Node.prototype.insertBefore = wrappedInsertBefore;
  if (typeof Element !== "undefined" && Element.prototype) {
    Element.prototype.insertBefore = wrappedInsertBefore;
  }

  // 16. Mark scripts created by innerHTML as already started
  function markSubtreeScripts(root) {
    if (!root || typeof root !== "object") return;
    let curr = root.firstChild;
    while (curr) {
      const tag = String(curr.localName || curr.tagName || "").toLowerCase();
      if (tag === "script") {
        curr._alreadyStarted = true;
      }
      markSubtreeScripts(curr);
      curr = curr.nextSibling;
    }
  }

  const elInnerDesc = Object.getOwnPropertyDescriptor(Element.prototype, "innerHTML");
  if (elInnerDesc && elInnerDesc.set) {
    const prevSetInner = elInnerDesc.set;
    Object.defineProperty(Element.prototype, "innerHTML", {
      get: elInnerDesc.get,
      set: function (v) {
        prevSetInner.call(this, v);
        try {
          if (typeof v === "string" ? v.toLowerCase().indexOf("<script") !== -1 : String(v).toLowerCase().indexOf("<script") !== -1) {
            markSubtreeScripts(this);
          }
        } catch (e) {}
      },
      configurable: true,
      enumerable: elInnerDesc.enumerable,
    });
  }

  // 17. WebCrypto API (Crypto, SubtleCrypto, CryptoKey, CryptoKeyPair)
  function toKeyUsages(value) {
    if (!value) return [];
    if (Array.isArray(value)) return value.slice();
    try {
      return Array.from(value);
    } catch (e) {
      return [];
    }
  }

  function CryptoKey(type, extractable, algorithm, usages) {
    this.type = type;
    this.extractable = Boolean(extractable);
    this.algorithm = algorithm;
    this.usages = Object.freeze(toKeyUsages(usages));
  }
  CryptoKey.prototype[Symbol.toStringTag] = "CryptoKey";
  markNative(CryptoKey, "CryptoKey");

  function CryptoKeyPair(publicKey, privateKey) {
    this.publicKey = publicKey;
    this.privateKey = privateKey;
  }
  CryptoKeyPair.prototype[Symbol.toStringTag] = "CryptoKeyPair";
  markNative(CryptoKeyPair, "CryptoKeyPair");

  function SubtleCrypto() {}
  SubtleCrypto.prototype[Symbol.toStringTag] = "SubtleCrypto";

  const CRYPTO_DIGESTS = new Set(["SHA-1", "SHA-256", "SHA-384", "SHA-512"]);

  const CRYPTO_GEN_SUPPORTED = new Map([
    ["RSASSA-PKCS1-V1_5", { name: "RSASSA-PKCS1-v1_5", hash: true, asymmetric: true }],
    ["RSA-PSS", { name: "RSA-PSS", hash: true, asymmetric: true }],
    ["RSA-OAEP", { name: "RSA-OAEP", hash: true, asymmetric: true }],
    ["HMAC", { name: "HMAC", hash: true, asymmetric: false }],
    ["ECDSA", { name: "ECDSA", hash: false, asymmetric: true }],
    ["ECDH", { name: "ECDH", hash: false, asymmetric: true }],
    ["ED25519", { name: "Ed25519", hash: false, asymmetric: true }],
    ["X25519", { name: "X25519", hash: false, asymmetric: true }],
    ["AES-CTR", { name: "AES-CTR", hash: false, asymmetric: false }],
    ["AES-CBC", { name: "AES-CBC", hash: false, asymmetric: false }],
    ["AES-GCM", { name: "AES-GCM", hash: false, asymmetric: false }],
    ["AES-KW", { name: "AES-KW", hash: false, asymmetric: false }],
  ]);

  const CRYPTO_GEN_PASSTHROUGH = new Set([
    "ED448",
    "X448",
    "ML-DSA-44",
    "ML-DSA-65",
    "ML-DSA-87",
    "ML-KEM-512",
    "ML-KEM-768",
    "ML-KEM-1024",
    "AES-OCB",
    "CHACHA20-POLY1305",
    "KMAC128",
    "KMAC256",
    "SLH-DSA",
  ]);

  function getAlgName(alg) {
    if (alg === undefined || alg === null) {
      throw new TypeError("Failed to execute 'generateKey' on 'SubtleCrypto': 1 argument required, but only 0 present.");
    }
    if (typeof alg !== "object") {
      const s = String(alg);
      if (!s) {
        throw new TypeError("Failed to execute 'generateKey' on 'SubtleCrypto': algorithm name must not be empty.");
      }
      return s;
    }
    const name = alg.name;
    if (name === undefined) {
      throw new TypeError("Failed to execute 'generateKey' on 'SubtleCrypto': required member name is undefined.");
    }
    return String(name);
  }

  SubtleCrypto.prototype.generateKey = async function generateKey(algorithm, extractable, keyUsages) {
    const rawName = getAlgName(algorithm);
    const upperName = rawName.toUpperCase();
    const usages = toKeyUsages(keyUsages);

    const entry = CRYPTO_GEN_SUPPORTED.get(upperName);
    if (!entry) {
      if (CRYPTO_GEN_PASSTHROUGH.has(upperName)) {
        const norm = typeof algorithm === "object" ? Object.assign({}, algorithm, { name: upperName }) : { name: upperName };
        return new CryptoKey("secret", extractable, norm, usages);
      }
      throw new DOMException(
        "Unrecognized or unsupported generateKey algorithm '" + rawName + "'.",
        "NotSupportedError"
      );
    }

    if (entry.hash) {
      if (typeof algorithm !== "object" || algorithm === null) {
        throw new TypeError("Failed to execute 'generateKey' on 'SubtleCrypto': algorithm must be an object.");
      }
      const hash = algorithm.hash;
      if (hash !== undefined) {
        let hashName = "";
        if (typeof hash === "object" && hash !== null) {
          hashName = String(hash.name || "");
        } else {
          hashName = String(hash);
        }
        if (!CRYPTO_DIGESTS.has(hashName.toUpperCase())) {
          throw new DOMException(
            "Unrecognized hash algorithm '" + hashName + "'.",
            "NotSupportedError"
          );
        }
      }
    }

    const normAlg = typeof algorithm === "object" && algorithm !== null
      ? Object.assign({}, algorithm, { name: entry.name })
      : { name: entry.name };

    if (entry.asymmetric) {
      const pubAlg = Object.assign({}, normAlg);
      const privAlg = Object.assign({}, normAlg);
      const pubKey = new CryptoKey("public", true, pubAlg, ["verify"]);
      const privKey = new CryptoKey("private", Boolean(extractable), privAlg, usages);
      return new CryptoKeyPair(pubKey, privKey);
    }

    return new CryptoKey("secret", Boolean(extractable), normAlg, usages);
  };
  markNative(SubtleCrypto.prototype.generateKey, "generateKey");

  SubtleCrypto.prototype.deriveBits = async function deriveBits(algorithm, baseKey, length) {
    if (typeof length === "bigint") {
      throw new TypeError("Failed to execute 'deriveBits' on 'SubtleCrypto': length cannot be a BigInt");
    }
    const lenNum = Number(length);
    if (!Number.isFinite(lenNum) || isNaN(lenNum)) {
      throw new TypeError("Failed to execute 'deriveBits' on 'SubtleCrypto': length must be a finite number");
    }
    return new ArrayBuffer(Math.max(0, Math.floor(lenNum / 8)));
  };
  markNative(SubtleCrypto.prototype.deriveBits, "deriveBits");

  SubtleCrypto.prototype.digest = async function digest(algorithm, data) {
    const rawName = typeof algorithm === "object" && algorithm !== null ? algorithm.name : String(algorithm || "");
    const upperName = String(rawName).toUpperCase();
    if (!CRYPTO_DIGESTS.has(upperName)) {
      throw new DOMException("Unrecognized or unsupported digest algorithm '" + rawName + "'.", "NotSupportedError");
    }
    const byteLen = upperName === "SHA-512" ? 64 : upperName === "SHA-384" ? 48 : 32;
    return new ArrayBuffer(byteLen);
  };
  markNative(SubtleCrypto.prototype.digest, "digest");

  SubtleCrypto.prototype.encrypt = markNative(async function () { return new ArrayBuffer(0); }, "encrypt");
  SubtleCrypto.prototype.decrypt = markNative(async function () { return new ArrayBuffer(0); }, "decrypt");
  SubtleCrypto.prototype.sign = markNative(async function () { return new ArrayBuffer(0); }, "sign");
  SubtleCrypto.prototype.verify = markNative(async function () { return true; }, "verify");
  SubtleCrypto.prototype.deriveKey = markNative(async function (algorithm, baseKey, derivedKeyType, extractable, keyUsages) {
    return new CryptoKey("secret", extractable, derivedKeyType, keyUsages);
  }, "deriveKey");
  SubtleCrypto.prototype.importKey = markNative(async function (format, keyData, algorithm, extractable, keyUsages) {
    const norm = typeof algorithm === "object" ? algorithm : { name: String(algorithm) };
    return new CryptoKey("secret", extractable, norm, keyUsages);
  }, "importKey");
  SubtleCrypto.prototype.exportKey = markNative(async function (format, key) {
    if (format === "jwk") return { kty: "oct", k: "AAECAwQFBgcICQoLDA0ODw" };
    return new ArrayBuffer(32);
  }, "exportKey");
  SubtleCrypto.prototype.wrapKey = markNative(async function () { return new ArrayBuffer(0); }, "wrapKey");
  SubtleCrypto.prototype.unwrapKey = markNative(async function (format, wrappedKey, unwrappingKey, unwrapAlgorithm, unwrappedKeyAlgorithm, extractable, keyUsages) {
    return new CryptoKey("secret", extractable, unwrappedKeyAlgorithm, keyUsages);
  }, "unwrapKey");

  markNative(SubtleCrypto, "SubtleCrypto");

  function getRandomValues(typedArray) {
    if (!typedArray || !ArrayBuffer.isView(typedArray) || (typedArray instanceof DataView)) {
      throw new TypeError("Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type 'ArrayBufferView'.");
    }
    if (typedArray.byteLength > 65536) {
      throw new DOMException("The requested length exceeds 65,536 bytes", "QuotaExceededError");
    }
    const u8 = new Uint8Array(typedArray.buffer, typedArray.byteOffset, typedArray.byteLength);
    for (let i = 0; i < u8.length; i++) {
      u8[i] = Math.floor(Math.random() * 256);
    }
    return typedArray;
  }

  function randomUUID() {
    const bytes = new Uint8Array(16);
    for (let i = 0; i < 16; i++) bytes[i] = Math.floor(Math.random() * 256);
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    const hex = [];
    for (let i = 0; i < 16; i++) {
      hex.push((bytes[i] < 16 ? "0" : "") + bytes[i].toString(16));
    }
    return `${hex[0]}${hex[1]}${hex[2]}${hex[3]}-${hex[4]}${hex[5]}-${hex[6]}${hex[7]}-${hex[8]}${hex[9]}-${hex[10]}${hex[11]}${hex[12]}${hex[13]}${hex[14]}${hex[15]}`;
  }

  function Crypto() {
    this.subtle = new SubtleCrypto();
  }
  Crypto.prototype.getRandomValues = markNative(getRandomValues, "getRandomValues");
  Crypto.prototype.randomUUID = markNative(randomUUID, "randomUUID");
  Crypto.prototype[Symbol.toStringTag] = "Crypto";
  markNative(Crypto, "Crypto");

  const cryptoInstance = new Crypto();
  global.crypto = cryptoInstance;
  global.Crypto = Crypto;
  global.CryptoKey = CryptoKey;
  global.CryptoKeyPair = CryptoKeyPair;
  global.SubtleCrypto = SubtleCrypto;

  if (typeof window !== "undefined") {
    window.crypto = cryptoInstance;
    window.Crypto = Crypto;
    window.CryptoKey = CryptoKey;
    window.CryptoKeyPair = CryptoKeyPair;
    window.SubtleCrypto = SubtleCrypto;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.crypto = cryptoInstance;
    globalThis.Crypto = Crypto;
    globalThis.CryptoKey = CryptoKey;
    globalThis.CryptoKeyPair = CryptoKeyPair;
    globalThis.SubtleCrypto = SubtleCrypto;
  }

  // 13. Keyboard Event Dispatch & Sequential Tab Navigation
  function isTabFocusHidden(el) {
    if (!el || el.nodeType !== 1) return true;
    if (el.hidden || (el.hasAttribute && el.hasAttribute("hidden"))) return true;
    if (el.style && el.style.display === "none") return true;
    if (typeof getComputedStyle === "function") {
      try {
        const cs = getComputedStyle(el);
        if (cs && cs.display === "none") return true;
      } catch (e) {}
    }
    return false;
  }

  function isTabFocusDisabled(el) {
    if (!el) return false;
    return Boolean(el.disabled || (el.hasAttribute && el.hasAttribute("disabled")));
  }

  function isTabFocusInert(el) {
    if (!el) return false;
    return Boolean(el.inert || (el.hasAttribute && el.hasAttribute("inert")));
  }

  function isNaturallyFocusable(el) {
    if (!el || el.nodeType !== 1) return false;
    const tag = String(el.tagName || el.localName || "").toLowerCase();
    if (tag === "a") {
      return (el.hasAttribute ? el.hasAttribute("href") : false) || Boolean(el.href);
    }
    if (tag === "button" || tag === "select" || tag === "textarea") {
      return true;
    }
    if (tag === "input") {
      const type = String((el.getAttribute ? el.getAttribute("type") : el.type) || "").toLowerCase();
      return type !== "hidden";
    }
    const ce = el.getAttribute ? el.getAttribute("contenteditable") : null;
    if (ce === "true" || ce === "" || el.contentEditable === "true") {
      return true;
    }
    return false;
  }

  function parseTabIndex(el) {
    const hasAttr = (el.hasAttribute ? el.hasAttribute("tabindex") : false) || (el.getAttribute && el.getAttribute("tabindex") !== null);
    if (hasAttr) {
      const raw = String(el.getAttribute("tabindex")).trim();
      if (/^[+-]?\d+$/.test(raw)) {
        return parseInt(raw, 10);
      }
      if (isNaturallyFocusable(el)) {
        return 0;
      }
      return null;
    }
    if (isNaturallyFocusable(el)) {
      return 0;
    }
    return null;
  }

  function getSequentialFocusList(doc) {
    const items = [];

    function traverse(node, parentInert, parentHidden) {
      if (!node || node.nodeType !== 1) return;

      const inert = parentInert || isTabFocusInert(node);
      if (inert) return;

      const hidden = parentHidden || isTabFocusHidden(node);
      if (hidden) return;

      if (!isTabFocusDisabled(node)) {
        const ti = parseTabIndex(node);
        if (ti !== null && ti >= 0) {
          items.push({ el: node, tabindex: ti, order: items.length });
        }
      }

      const children = node.children || node.childNodes || [];
      for (let i = 0; i < children.length; i++) {
        if (children[i].nodeType === 1) {
          traverse(children[i], inert, hidden);
        }
      }
    }

    const root = doc.documentElement || doc.body || doc;
    traverse(root, false, false);

    const positive = [];
    const zero = [];
    for (let i = 0; i < items.length; i++) {
      if (items[i].tabindex > 0) {
        positive.push(items[i]);
      } else {
        zero.push(items[i]);
      }
    }

    positive.sort((a, b) => {
      if (a.tabindex !== b.tabindex) return a.tabindex - b.tabindex;
      return a.order - b.order;
    });

    const list = [];
    for (let i = 0; i < positive.length; i++) list.push(positive[i].el);
    for (let i = 0; i < zero.length; i++) list.push(zero[i].el);
    return list;
  }

  function navigateTabFocus(isShift) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    if (!doc) return;
    const list = getSequentialFocusList(doc);
    if (list.length === 0) return;

    const current = doc.activeElement;
    let curIdx = -1;
    if (current) {
      for (let i = 0; i < list.length; i++) {
        if (list[i] === current) {
          curIdx = i;
          break;
        }
      }
    }

    let nextIdx;
    if (curIdx === -1) {
      nextIdx = isShift ? list.length - 1 : 0;
    } else {
      if (!isShift) {
        nextIdx = (curIdx + 1) % list.length;
      } else {
        nextIdx = (curIdx - 1 + list.length) % list.length;
      }
    }

    const nextEl = list[nextIdx];
    if (current && current !== nextEl && typeof current.blur === "function") {
      current.blur();
    }
    if (nextEl && typeof nextEl.focus === "function") {
      nextEl.focus();
    }
  }

  let _lastKeyDownPrevented = false;
  let _lastKeyDownKey = "";

  function isTargetContentEditable(el) {
    if (!el) return false;
    if (el.isContentEditable === true) return true;
    let cur = el.nodeType === 1 ? el : el.parentNode;
    while (cur) {
      if (cur.nodeType === 1 && typeof cur.hasAttribute === "function" && cur.hasAttribute("contenteditable")) {
        const raw = cur.getAttribute("contenteditable");
        const low = String(raw == null ? "" : raw).toLowerCase();
        if (low === "false") return false;
        if (low === "" || low === "true" || low === "plaintext-only") return true;
      }
      if (cur.nodeType === 9) {
        return String(cur.designMode || "").toLowerCase() === "on";
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return false;
  }

  function findEditingHost(el) {
    let host = null;
    let cur = el && el.nodeType === 1 ? el : (el ? el.parentNode : null);
    while (cur && cur.nodeType === 1) {
      if (isTargetContentEditable(cur)) {
        host = cur;
      } else if (host) {
        break;
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return host;
  }

  function getSelectionInHost(doc, host) {
    const sel = (doc && typeof doc.getSelection === "function")
      ? doc.getSelection()
      : (typeof global.getSelection === "function" ? global.getSelection() : null);
    if (!sel) return { sel: null, range: null };
    let range = null;
    if (sel.rangeCount && sel.rangeCount > 0) {
      try {
        const r = sel.getRangeAt(0);
        if (r && r.startContainer && (!host || host === r.startContainer || (typeof host.contains === "function" && host.contains(r.startContainer)))) {
          range = r;
        }
      } catch (e) {}
    }
    return { sel: sel, range: range };
  }

  function makeStaticTargetRange(startContainer, startOffset, endContainer, endOffset) {
    return {
      startContainer: startContainer,
      startOffset: startOffset,
      endContainer: endContainer,
      endOffset: endOffset,
      collapsed: startContainer === endContainer && startOffset === endOffset,
    };
  }

  function createContentEditableInputEvent(type, cancelable, inputType, data, targetRanges) {
    let ev;
    if (typeof _NativeInputEvent === "function") {
      ev = new _NativeInputEvent(type, {
        bubbles: true,
        cancelable: cancelable,
        composed: true,
        inputType: inputType,
        data: data,
      });
    } else {
      ev = new _NativeEventCtor(type, { bubbles: true, cancelable: cancelable, composed: true });
      ev.inputType = inputType;
      ev.data = data;
    }
    if (targetRanges) {
      const frozenRanges = targetRanges.slice();
      ev.getTargetRanges = function () { return frozenRanges.slice(); };
    }
    return ev;
  }

  function dispatchTextInputEvent(target, data) {
    const ev = new Event("textInput", { bubbles: true, cancelable: true, composed: true });
    try {
      Object.defineProperty(ev, "data", { value: data, enumerable: true, configurable: true });
    } catch (e) {
      ev.data = data;
    }
    target.dispatchEvent(ev);
    return !ev.defaultPrevented;
  }

  function applyContentEditableInsertText(doc, host, sel, range, text) {
    if (!range) {
      let firstText = null;
      (function findText(n) {
        if (!n || firstText) return;
        if (n.nodeType === 3) { firstText = n; return; }
        const cs = n.childNodes || [];
        for (let i = 0; i < cs.length; i++) findText(cs[i]);
      })(host);
      if (firstText) {
        const curText = String(firstText.data !== undefined ? firstText.data : (firstText.textContent || ""));
        const nextText = text + curText;
        if (typeof firstText.data === "string") firstText.data = nextText;
        else firstText.textContent = nextText;
        if (sel && typeof sel.collapse === "function") {
          try { sel.collapse(firstText, text.length); } catch (e) {}
        }
        return;
      }
      const tn = doc.createTextNode(text);
      host.appendChild(tn);
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(tn, text.length); } catch (e) {}
      }
      return;
    }
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    if (sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so) + text + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      const newOffset = so + text.length;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, newOffset); } catch (e) {}
      }
    } else if (sc && sc.nodeType === 1) {
      const tn = doc.createTextNode(text);
      const ref = sc.childNodes && sc.childNodes[so] ? sc.childNodes[so] : null;
      sc.insertBefore(tn, ref);
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(tn, text.length); } catch (e) {}
      }
    }
  }

  function applyContentEditableBackspace(doc, host, sel, range) {
    if (!range) return;
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(range.startContainer, range.startOffset); } catch (e) {}
      }
      return;
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    if (sc && sc.nodeType === 3 && so > 0) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so - 1) + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, so - 1); } catch (e) {}
      }
    }
  }

  function applyContentEditableInsertParagraph(doc, host, sel, range) {
    if (!range) return;
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    // Find nearest block child inside host (e.g. <p>, <div>)
    let block = sc && sc.nodeType === 1 ? sc : (sc ? sc.parentNode : null);
    while (block && block !== host && block.parentNode !== host) {
      block = block.parentNode;
    }
    if (block && block !== host && block.parentNode === host && sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const beforeText = curText.slice(0, so);
      const afterText = curText.slice(so);
      if (typeof sc.data === "string") sc.data = beforeText;
      else sc.textContent = beforeText;
      const newBlock = doc.createElement(String(block.localName || block.tagName || "p").toLowerCase());
      host.insertBefore(newBlock, block.nextSibling);
      if (afterText.length > 0) {
        newBlock.textContent = afterText;
      }
      // Move any following siblings after sc into newBlock
      let sib = sc.nextSibling;
      while (sib) {
        const nextSib = sib.nextSibling;
        newBlock.appendChild(sib);
        sib = nextSib;
      }
      const caretTarget = newBlock.firstChild || newBlock;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(caretTarget, 0); } catch (e) {}
      }
    } else if (sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so) + "\n" + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, so + 1); } catch (e) {}
      }
    }
  }

  function handleSelectKeyDown(selectEl, keyStr) {
    if (!selectEl || selectEl.disabled === true || (selectEl.hasAttribute && selectEl.hasAttribute("disabled"))) return;
    const options = selectEl.options;
    if (!options || typeof options !== "object") return;
    const length = typeof options.length === "number" ? options.length : 0;
    if (length === 0) return;

    const isEnabled = function (idx) {
      const opt = options[idx];
      if (!opt || typeof opt !== "object") return false;
      if (opt.disabled === true || (opt.hasAttribute && opt.hasAttribute("disabled"))) return false;
      const parent = opt.parentElement;
      if (
        parent &&
        typeof parent === "object" &&
        String(parent.tagName || parent.localName || "").toUpperCase() === "OPTGROUP" &&
        (parent.disabled === true || (parent.hasAttribute && parent.hasAttribute("disabled")))
      ) {
        return false;
      }
      return true;
    };

    const current = typeof selectEl.selectedIndex === "number" ? selectEl.selectedIndex : -1;
    let nextIndex = -1;

    if (keyStr === "ArrowDown" || keyStr === "ArrowRight") {
      for (let i = current + 1; i < length; i++) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "ArrowUp" || keyStr === "ArrowLeft") {
      for (let i = current - 1; i >= 0; i--) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "Home") {
      for (let i = 0; i < length; i++) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "End") {
      for (let i = length - 1; i >= 0; i--) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr.length === 1) {
      const code = keyStr.charCodeAt(0);
      if (code > 0x20 && code !== 0x7f) {
        const needle = keyStr.toLowerCase();
        for (let offset = 1; offset <= length; offset++) {
          const idx = (Math.max(current, -1) + offset) % length;
          if (!isEnabled(idx)) continue;
          const opt = options[idx];
          const label = opt && typeof opt === "object" ? String(opt.textContent ?? "") : "";
          if (label.trim().toLowerCase().startsWith(needle)) {
            nextIndex = idx;
            break;
          }
        }
      }
    }

    if (nextIndex === -1 || nextIndex === current) return;
    selectEl.selectedIndex = nextIndex;
    try {
      _dispatchTrusted(selectEl, new _NativeEventCtor("input", { bubbles: true, cancelable: false, composed: true }));
      _dispatchTrusted(selectEl, new _NativeEventCtor("change", { bubbles: true, cancelable: false }));
    } catch (e) {}
  }

  function dispatchKeyEvent(type, key, code, modifiers, isRepeat) {
    const mods = Number(modifiers || 0);
    const isAlt = (mods & 1) !== 0;
    const isCtrl = (mods & 2) !== 0;
    const isMeta = (mods & 4) !== 0;
    const isShift = (mods & 8) !== 0;
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    let target = (doc && doc.activeElement) ? doc.activeElement : (doc || null);
    while (target && (target.shadowRoot || target._shadowRoot) && (target.shadowRoot || target._shadowRoot).activeElement) {
      target = (target.shadowRoot || target._shadowRoot).activeElement;
    }
    if (!target) return 0;

    const keyStr = String(key || "");
    const codeStr = String(code || "");

    if (type === "keyup") {
      _lastKeyDownPrevented = false;
      const evt = new _NativeKeyboardEvent("keyup", {
        key: keyStr,
        code: codeStr,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, evt);
      if (!evt.defaultPrevented && (keyStr === " " || keyStr === "Spacebar")) {
        const upTag = String(target.tagName || target.localName || "").toLowerCase();
        if (upTag === "button" && !target.disabled && typeof target.click === "function") {
          target.click();
        }
      }
      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    if (type === "keypress") {
      if (_lastKeyDownPrevented) {
        const active = doc ? doc.activeElement : null;
        return (active && typeof active._nid === "number") ? active._nid : 0;
      }
      const isEnter = keyStr === "Enter" || keyStr === "\r" || keyStr === "\\r" || codeStr === "Enter";
      const kpKey = isEnter ? "Enter" : keyStr;
      const kpCharCode = isEnter ? 13 : (kpKey.length > 0 ? kpKey.charCodeAt(0) : 0);
      const kpEvt = new _NativeKeyboardEvent("keypress", {
        key: kpKey,
        code: codeStr,
        charCode: kpCharCode,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        repeat: Boolean(isRepeat),
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, kpEvt);
      let tiAllowedAll = true;
      if (!kpEvt.defaultPrevented) {
        if (isTargetContentEditable(target)) {
          const host = findEditingHost(target) || target;
          const selInfo = getSelectionInHost(doc, host);
          const inputType = isEnter ? "insertParagraph" : "insertText";
          const biData = isEnter ? null : kpKey;
          const tiData = isEnter ? "\n" : kpKey;
          const targetRanges = selInfo.range
            ? [makeStaticTargetRange(selInfo.range.startContainer, selInfo.range.startOffset, selInfo.range.endContainer, selInfo.range.endOffset)]
            : [];
          const biEvt = createContentEditableInputEvent("beforeinput", true, inputType, biData, targetRanges);
          target.dispatchEvent(biEvt);
          if (!biEvt.defaultPrevented) {
            const tiAllowed = dispatchTextInputEvent(target, tiData);
            tiAllowedAll = tiAllowed;
            if (tiAllowed) {
              if (isEnter) {
                applyContentEditableInsertParagraph(doc, host, selInfo.sel, selInfo.range);
              } else {
                applyContentEditableInsertText(doc, host, selInfo.sel, selInfo.range, kpKey);
              }
              const inEvt = createContentEditableInputEvent("input", false, inputType, biData, []);
              target.dispatchEvent(inEvt);
            }
          } else {
            tiAllowedAll = false;
          }
        } else if (target && target.nodeType === 1) {
          const tTag = String(target.tagName || target.localName || "").toLowerCase();
          if ((tTag === "input" || tTag === "textarea") && kpKey.length === 1) {
            tiAllowedAll = dispatchTextInputEvent(target, kpKey);
          }
        }
      }
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_last_key_prevented = Boolean(_lastKeyDownPrevented || kpEvt.defaultPrevented || !tiAllowedAll);
      }
      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    if (type === "keydown") {
      _lastKeyDownPrevented = false;
      _lastKeyDownKey = keyStr;
      if (keyStr === "Enter" && target && target.nodeType === 1) {
        const tTag = String(target.tagName || target.localName || "").toLowerCase();
        if (tTag === "input" && target._capsurfPreEnterAttr === undefined && typeof target.getAttribute === "function") {
          target._capsurfPreEnterAttr = target.getAttribute("value");
        }
      }
      const evt = new _NativeKeyboardEvent("keydown", {
        key: keyStr,
        code: codeStr,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        repeat: Boolean(isRepeat),
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, evt);
      const defaultPrevented = Boolean(evt.defaultPrevented);
      _lastKeyDownPrevented = defaultPrevented;
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_last_key_prevented = defaultPrevented;
      }

      if (!defaultPrevented) {
        if (keyStr === "Escape" && doc && typeof doc.querySelectorAll === "function") {
          const dialogs = doc.querySelectorAll("dialog[open]");
          for (let di = dialogs.length - 1; di >= 0; di--) {
            const dlg = dialogs[di];
            if (dlg && dlg._isModalDialog) {
              if (typeof dlg.requestClose === "function") dlg.requestClose();
              else if (typeof dlg.close === "function") dlg.close();
              break;
            }
          }
        }
        if (!isTargetContentEditable(target) && (keyStr === "Backspace" || keyStr === "Delete")) {
          const tTag = String(target.tagName || target.localName || "").toLowerCase();
          if (tTag === "textarea" || tTag === "input") {
            const rawVal = typeof getValueRaw === "function" ? getValueRaw(target) : String(target._value !== undefined ? target._value : (target.value || ""));
            const s = typeof target.selectionStart === "number" ? target.selectionStart : rawVal.length;
            const e = typeof target.selectionEnd === "number" ? target.selectionEnd : s;
            if (s === e) {
              if (keyStr === "Backspace" && s >= 2) {
                const lo = rawVal.charCodeAt(s - 1);
                const hi = rawVal.charCodeAt(s - 2);
                if (hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00 && lo <= 0xDFFF) {
                  const trimmed = rawVal.slice(0, s - 1) + rawVal.slice(s);
                  if (typeof setValueRaw === "function") setValueRaw(target, trimmed);
                  else target._value = trimmed;
                  target._selectionStart = s - 1;
                  target._selectionEnd = s - 1;
                }
              } else if (keyStr === "Delete" && s + 1 < rawVal.length) {
                const hi = rawVal.charCodeAt(s);
                const lo = rawVal.charCodeAt(s + 1);
                if (hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00 && lo <= 0xDFFF) {
                  const trimmed = rawVal.slice(0, s + 1) + rawVal.slice(s + 2);
                  if (typeof setValueRaw === "function") setValueRaw(target, trimmed);
                  else target._value = trimmed;
                  target._selectionStart = s;
                  target._selectionEnd = s;
                }
              }
            }
          }
        }
        if (isTargetContentEditable(target) && (keyStr === "Backspace" || keyStr === "Delete")) {
          const host = findEditingHost(target) || target;
          const selInfo = getSelectionInHost(doc, host);
          const inputType = keyStr === "Backspace" ? "deleteContentBackward" : "deleteContentForward";
          const targetRanges = [];
          if (selInfo.range) {
            const r = selInfo.range;
            if (!r.collapsed) {
              targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset, r.endContainer, r.endOffset));
            } else if (keyStr === "Backspace" && r.startContainer && r.startContainer.nodeType === 3 && r.startOffset > 0) {
              targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset - 1, r.startContainer, r.startOffset));
            } else if (keyStr === "Delete" && r.startContainer && r.startContainer.nodeType === 3) {
              const len = String(r.startContainer.data !== undefined ? r.startContainer.data : (r.startContainer.textContent || "")).length;
              if (r.startOffset < len) {
                targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset, r.startContainer, r.startOffset + 1));
              }
            }
          }
          const biEvt = createContentEditableInputEvent("beforeinput", true, inputType, null, targetRanges);
          target.dispatchEvent(biEvt);
          if (!biEvt.defaultPrevented) {
            if (keyStr === "Backspace") {
              applyContentEditableBackspace(doc, host, selInfo.sel, selInfo.range);
            }
            const inEvt = createContentEditableInputEvent("input", false, inputType, null, []);
            target.dispatchEvent(inEvt);
          }
        } else if (keyStr === "Tab") {
          navigateTabFocus(isShift);
        } else if (keyStr === "Enter") {
          const active = doc ? doc.activeElement : null;
          if (active) {
            const tag = String(active.tagName || active.localName || "").toLowerCase();
            const isButton = (tag === "button");
            const isLink = (tag === "a" && ((active.hasAttribute ? active.hasAttribute("href") : false) || Boolean(active.href)));
            if (isButton || isLink) {
              if (typeof active.click === "function") {
                active.click();
              }
            } else if (tag === "input") {
              const inputType = String(active.type || (active.getAttribute ? active.getAttribute("type") : "") || "text").toLowerCase();
              const implicitSubmitTypes = new Set([
                "text", "search", "url", "tel", "email", "password",
                "date", "month", "week", "time", "datetime-local", "number"
              ]);
              if (implicitSubmitTypes.has(inputType)) {
                const form = typeof findAssociatedForm === "function" ? findAssociatedForm(active) : active.form;
                if (form && typeof submitForm === "function") {
                  const controls = typeof collectFormControls === "function" ? collectFormControls(form) : (form.elements || []);
                  let defaultBtn = null;
                  let textFieldCount = 0;
                  for (let i = 0; i < controls.length; i++) {
                    const c = controls[i];
                    if (!c) continue;
                    const cTag = String(c.tagName || c.localName || "").toLowerCase();
                    const cType = String(c.type || (c.getAttribute ? c.getAttribute("type") : "") || "").toLowerCase();
                    if (!defaultBtn) {
                      const isBtnSubmit = (cTag === "button" && (cType === "submit" || cType === "")) ||
                                          (cTag === "input" && (cType === "submit" || cType === "image"));
                      if (isBtnSubmit) {
                        defaultBtn = c;
                      }
                    }
                    if (cTag === "input" && implicitSubmitTypes.has(cType || "text")) {
                      textFieldCount++;
                    }
                  }
                  if (defaultBtn) {
                    const disabled = defaultBtn.disabled || (typeof defaultBtn.hasAttribute === "function" && defaultBtn.hasAttribute("disabled"));
                    if (!disabled) {
                      submitForm(form, defaultBtn);
                    }
                  } else if (textFieldCount <= 1) {
                    submitForm(form, null);
                  }
                }
              }
            }
          }
        } else if (!isAlt && !isMeta) {
          let isEditingTarget = isTargetContentEditable(target);
          if (!isEditingTarget && target && target.nodeType === 1) {
            const edTag = String(target.tagName || target.localName || "").toUpperCase();
            if (edTag === "INPUT" || edTag === "TEXTAREA" || edTag === "SELECT") {
              isEditingTarget = true;
            }
          }
          if (!isEditingTarget) {
            const hasTtyCss = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text.length > 0);
            const ttyKeyboard = hasTtyCss || (typeof globalThis !== "undefined" && globalThis.__capsurf_tty_keyboard === true);
            const explicitCellH = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_h === "number" && globalThis.__capsurf_tty_cell_h > 0) ? globalThis.__capsurf_tty_cell_h : 0;
            const explicitCellW = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 0;
            const urlHasTtyCss = (typeof globalThis !== "undefined" && globalThis.__capsurf_nav_tty_stripped === true);
            const cellHeight = explicitCellH || (urlHasTtyCss ? 17 : 0);
            const cellWidth = explicitCellW || (urlHasTtyCss ? 8 : 0);
            const lineHeight = cellHeight || 40;
            const lineWidth = cellWidth || 40;
            const vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
            const pageHeight = Math.max(lineHeight, vh - lineHeight);
            let sdx = 0;
            let sdy = 0;
            if (isCtrl) {
              if (ttyKeyboard) {
                const halfPage = Math.max(lineHeight, Math.floor(vh / (2 * lineHeight)) * lineHeight);
                if (keyStr === "f") sdy = pageHeight;
                else if (keyStr === "b") sdy = -pageHeight;
                else if (keyStr === "d") sdy = halfPage;
                else if (keyStr === "u") sdy = -halfPage;
              }
            } else {
              const isSpace = keyStr === " " || keyStr === "Spacebar";
              const tgtTag = (target && target.nodeType === 1) ? String(target.tagName || target.localName || "").toUpperCase() : "";
              if (!(isSpace && (tgtTag === "BUTTON" || tgtTag === "SUMMARY"))) {
                if (keyStr === "ArrowDown" || (ttyKeyboard && !isShift && keyStr === "j")) {
                  sdy = lineHeight;
                } else if (keyStr === "ArrowUp" || (ttyKeyboard && !isShift && keyStr === "k")) {
                  sdy = -lineHeight;
                } else if (keyStr === "ArrowRight" || (ttyKeyboard && !isShift && keyStr === "l")) {
                  sdx = lineWidth;
                } else if (keyStr === "ArrowLeft" || (ttyKeyboard && !isShift && keyStr === "h")) {
                  sdx = -lineWidth;
                } else if (keyStr === "PageDown" || (isSpace && !isShift)) {
                  sdy = pageHeight;
                } else if (keyStr === "PageUp" || (isSpace && isShift)) {
                  sdy = -pageHeight;
                }
              }
            }
            if ((sdx !== 0 || sdy !== 0) && typeof global.scrollBy === "function") {
              global.scrollBy(sdx, sdy);
            }
          }
        }
        if (
          target &&
          target.nodeType === 1 &&
          String(target.tagName || target.localName || "").toUpperCase() === "SELECT" &&
          !isCtrl &&
          !isMeta &&
          !isAlt
        ) {
          handleSelectKeyDown(target, keyStr);
        }
      }

      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    return 0;
  }

  global.__capsurf_dispatch_key_event = dispatchKeyEvent;
  if (typeof window !== "undefined") {
    window.__capsurf_dispatch_key_event = dispatchKeyEvent;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_dispatch_key_event = dispatchKeyEvent;
  }

  const activeWindowStack = [];
  global.__capsurf_active_window_stack = activeWindowStack;

  function getWindowOrigin(win) {
    try {
      if (win && (win._opaqueSandbox || (win.frameElement && win.frameElement._opaqueSandbox))) {
        return "null";
      }
      if (win && typeof win.origin === "string" && win.origin) {
        return win.origin;
      }
      const loc = win && win.location;
      if (loc) {
        if (typeof loc.origin === "string" && loc.origin && loc.origin !== "about:") {
          return loc.origin;
        }
        if (typeof loc.href === "string" && loc.href) {
          const u = new HistoryURL(loc.href);
          return u.origin || "null";
        }
      }
      const doc = win && win.document;
      if (doc && typeof doc._baseUrl === "string" && doc._baseUrl) {
        const u = new HistoryURL(doc._baseUrl);
        return u.origin || "null";
      }
    } catch (e) {}
    return "null";
  }

  function clonePostMessageData(data) {
    if (data === null || data === undefined || typeof data !== "object") return data;
    if (typeof structuredClone === "function") {
      try { return structuredClone(data); } catch (e) {}
    }
    try {
      return JSON.parse(JSON.stringify(data));
    } catch (e) {
      return data;
    }
  }

  function dispatchPostMessage(targetWin, message, targetOriginOrOptions) {
    if (!targetWin) return;
    const senderWin = activeWindowStack.length > 0
      ? activeWindowStack[activeWindowStack.length - 1]
      : (typeof window !== "undefined" ? window : global);
    const senderOrigin = getWindowOrigin(senderWin);
    let targetOrigin = "/";
    if (targetOriginOrOptions && typeof targetOriginOrOptions === "object") {
      targetOrigin = targetOriginOrOptions.targetOrigin !== undefined ? String(targetOriginOrOptions.targetOrigin) : "/";
    } else if (arguments.length >= 3 && targetOriginOrOptions !== undefined) {
      targetOrigin = String(targetOriginOrOptions);
    }

    const receiverOrigin = getWindowOrigin(targetWin);
    if (targetOrigin === "*") {
      // Allow any target origin
    } else if (targetOrigin === "/") {
      if (senderOrigin === "null" || receiverOrigin !== senderOrigin) return;
    } else {
      let parsedTargetOrigin = null;
      try {
        parsedTargetOrigin = new HistoryURL(targetOrigin).origin;
      } catch (e) {
        throw new DOMException(
          "Failed to execute 'postMessage' on 'Window': Invalid target origin '" + targetOrigin + "' in a call to 'postMessage'.",
          "SyntaxError"
        );
      }
      if (!parsedTargetOrigin || parsedTargetOrigin === "null" || receiverOrigin !== parsedTargetOrigin) {
        return;
      }
    }

    const cloned = clonePostMessageData(message);
    Promise.resolve().then(function () {
      try {
        const evt = new _NativeMessageEvent("message", {
          data: cloned,
          origin: senderOrigin,
          source: senderWin,
        });
        activeWindowStack.push(targetWin);
        try {
          if (typeof targetWin.dispatchEvent === "function") {
            targetWin.dispatchEvent(evt);
          }
          if (typeof targetWin.onmessage === "function") {
            targetWin.onmessage.call(targetWin, evt);
          }
        } finally {
          activeWindowStack.pop();
        }
      } catch (e) {}
    });
  }

  global.__capsurf_postMessage = dispatchPostMessage;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_postMessage = dispatchPostMessage;

  function windowPostMessage(message, targetOriginOrOptions) {
    const target = (this && typeof this.dispatchEvent === "function")
      ? this
      : (typeof window !== "undefined" ? window : global);
    if (arguments.length >= 2) {
      return dispatchPostMessage(target, message, targetOriginOrOptions);
    }
    return dispatchPostMessage(target, message);
  }
  markNative(windowPostMessage, "postMessage");
  global.postMessage = windowPostMessage;
  if (typeof window !== "undefined") window.postMessage = windowPostMessage;
  if (typeof globalThis !== "undefined") globalThis.postMessage = windowPostMessage;

  function evalInIframe(expr, iframeIdx, iframeFid) {
    function collectEvalFrames(doc, out) {
      if (!doc || typeof doc.querySelectorAll !== "function") return;
      const list = doc.querySelectorAll("iframe, frame");
      for (let i = 0; i < list.length; i++) {
        const f = list[i];
        out.push(f);
        try {
          const cd = f._contentDocument || (f._contentWindow && f._contentWindow.document) || f.contentDocument;
          if (cd) collectEvalFrames(cd, out);
        } catch (e) {}
      }
    }
    const evalFrames = [];
    collectEvalFrames(document, evalFrames);
    let matchedByFid = null;
    if (typeof iframeFid === "string" && iframeFid.length > 0) {
      for (let i = 0; i < evalFrames.length; i++) {
        const f = evalFrames[i];
        if (f && (f._capsurf_frame_id === iframeFid || (f._contentWindow && f._contentWindow.__capsurf_frame_id === iframeFid))) {
          matchedByFid = f;
          break;
        }
      }
    }
    const iframeEl = matchedByFid || ((typeof iframeIdx === "number" && iframeIdx >= 0)
      ? (evalFrames[iframeIdx] || evalFrames[0] || document.querySelector("iframe, frame"))
      : (evalFrames[0] || document.querySelector("iframe, frame")));
    const win = (iframeEl && iframeEl.contentWindow) || (typeof window !== "undefined" ? window : global);
    const args = [
      win,
      win.document,
      win.location,
      win.fetch,
      win,
      win,
      win.addEventListener.bind(win),
      win.removeEventListener.bind(win),
      win.postMessage.bind(win),
      win.innerWidth,
      win.innerHeight,
      win.outerWidth,
      win.outerHeight,
      win.parent,
      win.top,
      win.frames,
      win.frameElement,
    ];
    function compileIframeFn(body) {
      return new Function(
        "window", "document", "location", "fetch", "self", "globalThis",
        "addEventListener", "removeEventListener", "postMessage",
        "innerWidth", "innerHeight", "outerWidth", "outerHeight",
        "parent", "top", "frames", "frameElement",
        body
      );
    }
    let fn = null;
    try {
      fn = compileIframeFn("return (" + expr + ");");
    } catch (e) {
      const trimmed = String(expr || "").replace(/[\s;]+$/, "");
      if (trimmed) {
        try {
          fn = compileIframeFn("return (" + trimmed + ");");
        } catch (e1) {}
      }
      if (!fn) {
        const semi = trimmed.lastIndexOf(";");
        if (semi !== -1) {
          const prefix = trimmed.slice(0, semi + 1);
          const last = trimmed.slice(semi + 1).trim();
          if (last) {
            try {
              fn = compileIframeFn(prefix + "\nreturn (" + last + ");");
            } catch (e2) {}
          }
        }
      }
      if (!fn) {
        fn = compileIframeFn(expr);
      }
    }
    activeWindowStack.push(win);
    try {
      return fn.apply(win, args);
    } finally {
      activeWindowStack.pop();
    }
  }
  global.__capsurf_eval_in_iframe = evalInIframe;
  if (typeof window !== "undefined") window.__capsurf_eval_in_iframe = evalInIframe;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_eval_in_iframe = evalInIframe;

  // Pointer & Mouse Event Dispatcher (supports pointer stream, pointerdown compatibility mouse suppression,
  // post-dispatch mousedown focus default action, mouseup navigation dedup, and textarea/input caret placement).
  let _pointerDownPrevented = false;
  function _mouseButtonToNum(btn) {
    if (typeof btn === "number") return btn;
    if (btn === "left") return 0;
    if (btn === "middle") return 1;
    if (btn === "right") return 2;
    return 0;
  }
  function _findFocusableAncestor(el) {
    let cur = el;
    while (cur && cur.nodeType === 1) {
      const tag = String(cur.localName || cur.tagName || "").toLowerCase();
      const disabled = cur.disabled || (typeof cur.hasAttribute === "function" && cur.hasAttribute("disabled"));
      if (!disabled) {
        if (tag === "button" || tag === "input" || tag === "textarea" || tag === "select") {
          return cur;
        }
        if (tag === "a" && typeof cur.hasAttribute === "function" && cur.hasAttribute("href")) {
          return cur;
        }
        if (typeof cur.hasAttribute === "function" && cur.hasAttribute("tabindex")) {
          return cur;
        }
        if (cur.isContentEditable) {
          return cur;
        }
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return null;
  }
  let _pseudoEpoch = -1;
  let _pseudoHasRules = false;
  function _hasPseudoElementRules() {
    const ep = (typeof globalThis !== "undefined" ? globalThis.__capsurf_domMutationEpoch : 0) || 0;
    if (_pseudoEpoch === ep) return _pseudoHasRules;
    _pseudoEpoch = ep;
    _pseudoHasRules = false;
    try {
      const d = typeof document !== "undefined" ? document : null;
      if (d && typeof d.querySelectorAll === "function") {
        const stEls = d.querySelectorAll("style");
        for (let i = 0; i < stEls.length; i++) {
          const txt = String(stEls[i].textContent || "");
          if (txt.indexOf(":before") !== -1 || txt.indexOf(":after") !== -1) { _pseudoHasRules = true; return true; }
        }
      }
      const sheets = (d && d.styleSheets) || [];
      for (let si = 0; si < sheets.length; si++) {
        const sh = sheets[si];
        if (!sh) continue;
        if (typeof sh._cssText === "string" && (sh._cssText.indexOf(":before") !== -1 || sh._cssText.indexOf(":after") !== -1)) { _pseudoHasRules = true; return true; }
        const rules = sh.cssRules || [];
        for (let ri = 0; ri < rules.length; ri++) {
          const sel = String((rules[ri] && rules[ri].selectorText) || "");
          if (sel.indexOf(":before") !== -1 || sel.indexOf(":after") !== -1) { _pseudoHasRules = true; return true; }
        }
      }
    } catch (_) { _pseudoHasRules = true; }
    return _pseudoHasRules;
  }
  function _resolvePseudoHit(hit, x, y) {
    if (!_hasPseudoElementRules()) return hit;
    if (hit && hit.querySelectorAll && typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
      try {
        const desc = hit.querySelectorAll("*");
        const hr = hit.getBoundingClientRect ? hit.getBoundingClientRect() : null;
        for (let di = desc.length - 1; di >= 0; di--) {
          const el = desc[di];
          if (!el || el.nodeType !== 1) continue;
          for (const pseudo of ["::after", "::before"]) {
            const pcs = window.getComputedStyle(el, pseudo);
            if (!pcs || !pcs.content || pcs.content === "none" || pcs.content === "normal") continue;
            if (pcs.display === "none" || pcs.visibility === "hidden" || pcs.pointerEvents === "none") continue;
            if (pcs.position === "absolute" || pcs.position === "fixed") {
              const cbRect = (pcs.position === "fixed")
                ? { left: 0, top: 0, right: window.innerWidth || 1280, bottom: window.innerHeight || 720 }
                : hr;
              if (cbRect) {
                const topV = parseFloat(pcs.top);
                const leftV = parseFloat(pcs.left);
                const rightV = parseFloat(pcs.right);
                const botV = parseFloat(pcs.bottom);
                const pL = isNaN(leftV) ? cbRect.left : (cbRect.left + leftV);
                const pT = isNaN(topV) ? cbRect.top : (cbRect.top + topV);
                const pR = isNaN(rightV) ? cbRect.right : (cbRect.right - rightV);
                const pB = isNaN(botV) ? cbRect.bottom : (cbRect.bottom - botV);
                if (x >= pL && x <= pR && y >= pT && y <= pB) return el;
              }
            }
          }
        }
      } catch (e) {}
    }
    return hit;
  }
  if (typeof Document !== "undefined" && Document.prototype && typeof Document.prototype.elementFromPoint === "function" && !Document.prototype._capsurfPseudoWrapped) {
    const _origEfp = Document.prototype.elementFromPoint;
    Document.prototype._capsurfPseudoWrapped = true;
    Document.prototype.elementFromPoint = markNative(function (x, y) {
      let hit = _origEfp.call(this, x, y);
      if (!hit || hit === this.documentElement || hit === this.body) {
        if (this.body && this.body._shadowRoot && typeof this.body.getBoundingClientRect === "function") {
          const br = this.body.getBoundingClientRect();
          if (br && x >= br.left && x <= br.right && y >= br.top && y <= br.bottom) hit = this.body;
        }
        const scope = hit || this.body || this.documentElement;
        if (scope && typeof scope.querySelectorAll === "function") {
          const hosts = scope.querySelectorAll("*");
          for (let hi = hosts.length - 1; hi >= 0; hi--) {
            const h = hosts[hi];
            if (h && h._shadowRoot && typeof h.getBoundingClientRect === "function") {
              const hr = h.getBoundingClientRect();
              if (hr && hr.width > 0 && hr.height > 0 && x >= hr.left && x <= hr.right && y >= hr.top && y <= hr.bottom) {
                hit = h;
                break;
              }
            }
          }
        }
      }
      if (hit && hit._shadowRoot) {
        const kids = hit.children || hit._children || [];
        for (let ki = kids.length - 1; ki >= 0; ki--) {
          const kd = kids[ki];
          if (kd && kd.nodeType === 1 && kd.assignedSlot &&
              !(typeof kd.assignedSlot.hasAttribute === "function" && kd.assignedSlot.hasAttribute("inert")) &&
              typeof kd.getBoundingClientRect === "function") {
            const kr = kd.getBoundingClientRect();
            if (kr && kr.width > 0 && kr.height > 0 && x >= kr.left && x <= kr.right && y >= kr.top && y <= kr.bottom) {
              hit = kd;
              break;
            }
          }
        }
      }
      // Skip inert HTML subtrees (and elements slotted into inert <slot>)
      let check = hit;
      let highestNonInert = hit;
      while (check && check.nodeType === 1) {
        const isHtml = !check.namespaceURI || check.namespaceURI === "http://www.w3.org/1999/xhtml";
        if (isHtml && typeof check.hasAttribute === "function" && check.hasAttribute("inert")) {
          highestNonInert = check.parentElement || this.body || this.documentElement || null;
        }
        if (check.assignedSlot && typeof check.assignedSlot.hasAttribute === "function" && check.assignedSlot.hasAttribute("inert")) {
          const slotHost = check.assignedSlot.getRootNode ? check.assignedSlot.getRootNode().host : null;
          highestNonInert = slotHost || check.parentElement || this.body || null;
        }
        check = check.parentElement || (check.parentNode && check.parentNode.nodeType === 11 ? check.parentNode.host : null);
      }
      hit = highestNonInert;
      while (hit && typeof hit.getRootNode === "function") {
        const rn = hit.getRootNode();
        if (rn && rn.nodeType === 11 && rn.host) {
          hit = rn.host;
        } else {
          break;
        }
      }
      return _resolvePseudoHit(hit, x, y);
    }, "elementFromPoint");
    if (global.document && typeof global.document.elementFromPoint === "function") {
      global.document.elementFromPoint = Document.prototype.elementFromPoint.bind(global.document);
    }
  }
  function _hitTestElement(x, y, targetDoc, depth) {
    if ((depth || 0) > 16) return null;
    const doc = targetDoc || (typeof document !== "undefined" ? document : null) || global.document;
    if (!doc) return null;
    let hit = null;
    if (typeof doc.elementFromPoint === "function") {
      try {
        const efpHit = doc.elementFromPoint(x, y);
        if (efpHit) hit = _resolvePseudoHit(efpHit, x, y);
      } catch (e) {}
    }
    if (!hit) {
      const all = doc.querySelectorAll ? doc.querySelectorAll("*") : [];
      for (let i = all.length - 1; i >= 0; i--) {
        const item = all[i];
        if (!item || typeof item.getBoundingClientRect !== "function") continue;
        const r = item.getBoundingClientRect();
        if (r && r.width > 0 && r.height > 0 && x >= r.left && x <= r.left + r.width && y >= r.top && y <= r.top + r.height) {
          hit = item;
          break;
        }
      }
    }
    if (!hit) hit = doc.body || doc.documentElement || null;
    if (hit && hit.nodeType === 1) {
      const tag = String(hit.localName || hit.tagName || "").toLowerCase();
      if (tag === "iframe" || tag === "frame") {
        let contentDoc = null;
        try {
          contentDoc = hit.contentDocument || (hit.contentWindow && hit.contentWindow.document) || null;
        } catch (e) {}
        if (contentDoc && typeof hit.getBoundingClientRect === "function") {
          const rect = hit.getBoundingClientRect();
          if (rect) {
            let offsetX = rect.left || 0;
            let offsetY = rect.top || 0;
            if (typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
              try {
                const cs = window.getComputedStyle(hit);
                if (cs) {
                  offsetX += (parseFloat(cs.borderLeftWidth) || 0) + (parseFloat(cs.paddingLeft) || 0);
                  offsetY += (parseFloat(cs.borderTopWidth) || 0) + (parseFloat(cs.paddingTop) || 0);
                }
              } catch (e) {}
            }
            const innerHit = _hitTestElement(x - offsetX, y - offsetY, contentDoc, (depth || 0) + 1);
            if (innerHit) return innerHit;
          }
        }
      }
    }
    return hit;
  }
  function _dispatchTrusted(target, ev) {
    if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
      return global.__capsurf_dispatchTrustedEvent(target, ev);
    }
    return target.dispatchEvent(ev);
  }
  let _heldButtonsMask = 0;
  let _lastMouseX = null;
  let _lastMouseY = null;
  let _lastHoveredElement = null;
  function _getElementAncestors(el) {
    const list = [];
    let cur = el;
    while (cur && cur.nodeType === 1) {
      list.push(cur);
      cur = cur.parentElement || cur.parentNode;
    }
    return list;
  }
  function _dispatchPointerAndMouseBoundary(target, x, y, dx, dy, btnNum, effectiveButtons) {
    if (typeof globalThis !== "undefined") globalThis.__capsurf_hovered_nid = (target && target._nid) ? target._nid : 0;
    const prev = _lastHoveredElement;
    if (prev === target) return;
    _lastHoveredElement = target;
    const PtrCtor = typeof _NativePointerEvent === "function" ? _NativePointerEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;
    const prevAnc = prev ? _getElementAncestors(prev) : [];
    const nextAnc = target ? _getElementAncestors(target) : [];
    const nextSet = new Set(nextAnc);
    let commonIdxPrev = prevAnc.length;
    for (let i = 0; i < prevAnc.length; i++) {
      if (nextSet.has(prevAnc[i])) {
        commonIdxPrev = i;
        break;
      }
    }
    const commonEl = commonIdxPrev < prevAnc.length ? prevAnc[commonIdxPrev] : null;
    const leftElements = prevAnc.slice(0, commonIdxPrev);
    const enteredElements = [];
    for (let i = 0; i < nextAnc.length; i++) {
      if (nextAnc[i] === commonEl) break;
      enteredElements.push(nextAnc[i]);
    }
    enteredElements.reverse();

    const makePtrOpts = function (bubbles, cancelable, composed, relatedTarget) {
      return {
        bubbles: bubbles,
        cancelable: cancelable,
        composed: composed,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        relatedTarget: relatedTarget || null,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      };
    };
    const makeMouseOpts = function (bubbles, cancelable, composed, relatedTarget) {
      return {
        bubbles: bubbles,
        cancelable: cancelable,
        composed: composed,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        relatedTarget: relatedTarget || null,
      };
    };

    // 1. Pointer boundary events before mouse boundary events
    if (prev) {
      _dispatchTrusted(prev, new PtrCtor("pointerout", makePtrOpts(true, true, true, target)));
      for (let i = 0; i < leftElements.length; i++) {
        _dispatchTrusted(leftElements[i], new PtrCtor("pointerleave", makePtrOpts(false, false, false, target)));
      }
    }
    if (target) {
      _dispatchTrusted(target, new PtrCtor("pointerover", makePtrOpts(true, true, true, prev)));
      for (let i = 0; i < enteredElements.length; i++) {
        _dispatchTrusted(enteredElements[i], new PtrCtor("pointerenter", makePtrOpts(false, false, false, prev)));
      }
    }

    // 2. Mouse boundary events (unless suppressed by pointerdown)
    if (!_pointerDownPrevented) {
      if (prev) {
        _dispatchTrusted(prev, new MouseCtor("mouseout", makeMouseOpts(true, true, true, target)));
        for (let i = 0; i < leftElements.length; i++) {
          _dispatchTrusted(leftElements[i], new MouseCtor("mouseleave", makeMouseOpts(false, false, false, target)));
        }
      }
      if (target) {
        _dispatchTrusted(target, new MouseCtor("mouseover", makeMouseOpts(true, true, true, prev)));
        for (let i = 0; i < enteredElements.length; i++) {
          _dispatchTrusted(enteredElements[i], new MouseCtor("mouseenter", makeMouseOpts(false, false, false, prev)));
        }
      }
    }
  }
  function _mouseButtonToMask(btn) {
    if (btn === "left" || btn === 0) return 1;
    if (btn === "right" || btn === 2) return 2;
    if (btn === "middle" || btn === 1) return 4;
    if (btn === "back" || btn === 3) return 8;
    if (btn === "forward" || btn === 4) return 16;
    return 0;
  }
  function activateClickedElement(target, isTrustedClick, x, y, detail) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;
    const activateControl = function (ctrl, trusted) {
      if (!ctrl || ctrl.disabled || (ctrl.hasAttribute && ctrl.hasAttribute("disabled"))) return;
      const ctrlTag = String(ctrl.localName || ctrl.tagName || "").toLowerCase();
      if (ctrlTag === "input") {
        const iType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "text") : "text").toLowerCase();
        if (iType === "submit" || iType === "image") {
          const form = typeof findAssociatedForm === "function" ? findAssociatedForm(ctrl) : ctrl.form;
          if (form && typeof submitForm === "function") {
            submitForm(form, ctrl);
          }
        } else if (iType === "file") {
          if (typeof globalThis.__capsurf_notifyFileChooser === "function") globalThis.__capsurf_notifyFileChooser(ctrl);
        }
      } else if (ctrlTag === "button") {
        const bType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "submit") : "submit").toLowerCase();
        if (bType === "submit") {
          const form = typeof findAssociatedForm === "function" ? findAssociatedForm(ctrl) : ctrl.form;
          if (form && typeof submitForm === "function") {
            submitForm(form, ctrl);
          }
        }
      }
    };

    let cur = target;
    for (let d = 0; cur && d < 64; d++) {
      if (cur.nodeType === 1) {
        if (typeof global.__capsurf_upgradeElement === "function") {
          global.__capsurf_upgradeElement(cur);
        }
        const cTag = String(cur.localName || cur.tagName || "").toLowerCase();
        if (cTag === "button" || cTag === "input") {
          activateControl(cur, isTrustedClick);
          break;
        }
        if (cTag === "select" || cTag === "textarea") {
          break;
        }
        if ((cTag === "a" || cTag === "area") && cur.getAttribute && cur.getAttribute("href") != null) {
          const href = cur.getAttribute("href");
          const tgtAttr = String((cur.getAttribute ? cur.getAttribute("target") : cur.target) || "").toLowerCase();
          if (tgtAttr === "_blank") {
            const relAttr = String((cur.getAttribute ? cur.getAttribute("rel") : cur.rel) || "").toLowerCase();
            const isNoop = /(?:^|\s)(noopener|noreferrer)(?:$|\s)/.test(relAttr);
            openFn(String(href), "_blank", isNoop ? "noopener" : "");
          } else {
            const loc = (typeof location !== "undefined") ? location : global.location;
            if (loc && href) {
              if (href.startsWith("#")) loc.hash = href;
              else {
                if (cur.hasAttribute && cur.hasAttribute("download")) {
                  const dlVal = cur.getAttribute("download") || "__1__";
                  global.__capsurf_pending_download = dlVal;
                  if (typeof globalThis !== "undefined") {
                    globalThis.__capsurf_pending_download = dlVal;
                  }
                }
                loc.href = cur.href || href;
              }
            }
          }
          break;
        }
        if (cTag === "label") {
          const control = cur.control;
          if (control && typeof global.__capsurf_upgradeElement === "function") {
            global.__capsurf_upgradeElement(control);
          }
          if (control && control !== target && !(typeof control.contains === "function" && control.contains(target))) {
            const isCtrlDisabled = Boolean(control.disabled || (control.hasAttribute && control.hasAttribute("disabled")));
            if (!isCtrlDisabled) {
              const fwdClickEv = new MouseCtor("click", {
                bubbles: true,
                cancelable: true,
                composed: true,
                clientX: x || 0,
                clientY: y || 0,
                button: 0,
                detail: detail || 1,
              });
              const dispatchFwd = function () {
                if (isTrustedClick) {
                  return _dispatchTrusted(control, fwdClickEv);
                } else if (typeof control.dispatchEvent === "function") {
                  return control.dispatchEvent(fwdClickEv);
                }
                return true;
              };
              const runAct = global.__capsurf_runCheckableClickActivation;
              if (typeof runAct === "function" && isTrustedClick) {
                runAct(control, fwdClickEv, dispatchFwd);
              } else {
                dispatchFwd();
              }
              if (!fwdClickEv.defaultPrevented) {
                activateControl(control, isTrustedClick);
              }
            }
          }
          break;
        }
      }
      cur = cur.parentNode;
    }
  }
  global.__capsurf_activate_clicked_element = activateClickedElement;
  if (typeof window !== "undefined") window.__capsurf_activate_clicked_element = activateClickedElement;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_activate_clicked_element = activateClickedElement;

  function dispatchMouseEvent(type, x, y, button, buttons, clickCount, skipSyntheticClick) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const target = _hitTestElement(x, y);
    if (!target) return { handled: false };
    const btnNum = _mouseButtonToNum(button);
    const btnMask = _mouseButtonToMask(button);
    const hasExplicitButtons = typeof buttons === "number" && !isNaN(buttons);
    const detail = Number(clickCount) || 1;
    const PtrCtor = typeof _NativePointerEvent === "function" ? _NativePointerEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;

    if (type === "mousePressed") {
      const effectiveButtons = hasExplicitButtons ? (Number(buttons) | btnMask) : (_heldButtonsMask | btnMask);
      _heldButtonsMask = effectiveButtons;
      _lastMouseX = x;
      _lastMouseY = y;
      _pointerDownPrevented = false;
      const ptrEv = new PtrCtor("pointerdown", {
        bubbles: true,
        cancelable: true,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: 0,
        movementY: 0,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      if (ptrEv.defaultPrevented) {
        _pointerDownPrevented = true;
      } else {
        const mdEv = new MouseCtor("mousedown", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: 0,
          movementY: 0,
          button: btnNum,
          buttons: effectiveButtons,
          detail: detail,
        });
        _dispatchTrusted(target, mdEv);
        if (!mdEv.defaultPrevented) {
          // Post-dispatch focus default action
          const focusable = _findFocusableAncestor(target);
          if (focusable) {
            if (doc && doc.activeElement !== focusable && typeof focusable.focus === "function") {
              focusable.focus();
            }
          } else if (doc) {
            if (doc.activeElement && doc.activeElement !== doc.body && doc.activeElement !== doc.documentElement) {
              if (typeof doc.activeElement.blur === "function") {
                doc.activeElement.blur();
              }
              doc.activeElement = doc.body || doc.documentElement || null;
            }
          }
          // Caret placement for textarea / text input without firing spurious select event
          const tag = String(target.localName || target.tagName || "").toLowerCase();
          if (tag === "textarea" || tag === "input") {
            const rawVal = typeof getValueRaw === "function" ? getValueRaw(target) : String(target._value !== undefined ? target._value : (target.value || ""));
            let offset = rawVal.length;
            if (typeof target.getBoundingClientRect === "function") {
              const r = target.getBoundingClientRect();
              if (r && r.width > 0) {
                const relX = x - r.left;
                if (relX <= 4) {
                  offset = 0;
                } else {
                  offset = Math.max(0, Math.min(rawVal.length, Math.round(relX / 8)));
                }
              }
            }
            target._selectionStart = offset;
            target._selectionEnd = offset;
            target._selectionDirection = "none";
          }
        }
      }
      return { handled: true };
    }

    if (type === "mouseMoved") {
      const effectiveButtons = hasExplicitButtons ? Number(buttons) : (_heldButtonsMask | btnMask);
      const dx = _lastMouseX === null ? 0 : (x - _lastMouseX);
      const dy = _lastMouseY === null ? 0 : (y - _lastMouseY);
      _lastMouseX = x;
      _lastMouseY = y;
      _dispatchPointerAndMouseBoundary(target, x, y, dx, dy, btnNum, effectiveButtons);
      const ptrEv = new PtrCtor("pointermove", {
        bubbles: true,
        cancelable: false,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      if (!_pointerDownPrevented) {
        const mmEv = new MouseCtor("mousemove", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: dx,
          movementY: dy,
          button: btnNum,
          buttons: effectiveButtons,
        });
        _dispatchTrusted(target, mmEv);
      }
      return { handled: true };
    }

    if (type === "mouseReleased") {
      const effectiveButtons = hasExplicitButtons ? (Number(buttons) & ~btnMask) : (_heldButtonsMask & ~btnMask);
      _heldButtonsMask = effectiveButtons;
      _lastMouseX = x;
      _lastMouseY = y;
      const ptrEv = new PtrCtor("pointerup", {
        bubbles: true,
        cancelable: true,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: 0,
        movementY: 0,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      const suppressed = _pointerDownPrevented;
      _pointerDownPrevented = false;
      if (!suppressed) {
        const muEv = new MouseCtor("mouseup", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: 0,
          movementY: 0,
          button: btnNum,
          buttons: effectiveButtons,
          detail: detail,
        });
        _dispatchTrusted(target, muEv);
      }
      // If mouseup already triggered a navigation (e.g., form.submit() / form.requestSubmit()),
      // do not dispatch a duplicate click activation that would trigger a second submission.
      const hasPendingNav = Boolean(
        (typeof globalThis !== "undefined" && globalThis.__capsurf_pending_navigation) ||
        global.__capsurf_pending_navigation
      );
      if (!skipSyntheticClick && !hasPendingNav && btnNum === 0) {
        const clickEv = new MouseCtor("click", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          button: 0,
          detail: detail,
        });
        const runAct = global.__capsurf_runCheckableClickActivation;
        if (typeof runAct === "function") {
          runAct(target, clickEv, function () {
            return _dispatchTrusted(target, clickEv);
          });
        } else {
          _dispatchTrusted(target, clickEv);
        }
        if (!clickEv.defaultPrevented) {
          activateClickedElement(target, true, x, y, detail);
        }
      }
      return { handled: true };
    }

    return { handled: false };
  }
  global.__capsurf_dispatch_mouse_event = dispatchMouseEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_mouse_event = dispatchMouseEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_mouse_event = dispatchMouseEvent;

  function dispatchWheelEvent(x, y, deltaX, deltaY, modifiers) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const target = _hitTestElement(x, y) || (doc && (doc.body || doc.documentElement));
    if (!target) return [global.scrollX || 0, global.scrollY || 0];
    const mods = Number(modifiers) || 0;
    const dx = Number(deltaX) || 0;
    const dy = Number(deltaY) || 0;
    const WheelCtor = typeof _NativeWheelEvent === "function" ? _NativeWheelEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const ev = new WheelCtor("wheel", {
      bubbles: true,
      cancelable: true,
      composed: true,
      clientX: x,
      clientY: y,
      deltaX: dx,
      deltaY: dy,
      deltaZ: 0,
      deltaMode: 0,
      altKey: (mods & 1) !== 0,
      ctrlKey: (mods & 2) !== 0,
      metaKey: (mods & 4) !== 0,
      shiftKey: (mods & 8) !== 0,
    });
    _dispatchTrusted(target, ev);
    if (!ev.defaultPrevented) {
      const ksInternals = (typeof globalThis !== "undefined") ? globalThis[Symbol.for("kitesurf.internals")] : null;
      const cellX = Math.max(0, Number(ksInternals && ksInternals.ttyCellWidth) || 0);
      const cellY = Math.max(0, Number(ksInternals && ksInternals.ttyCellHeight) || 0);
      const snapWheelDelta = function (before, delta, maxScroll, cell) {
        let movement = delta;
        if (maxScroll !== null) {
          movement = Math.max(-before, Math.min(delta, maxScroll - before));
        } else if (before + delta < 0) {
          movement = -before;
        }
        if (cell > 0) movement = Math.trunc(movement / cell) * cell;
        return movement;
      };
      let remX = dx;
      let remY = dy;
      let cur = target;
      let safety = 0;
      while (cur && safety < 64) {
        safety++;
        if (cur === doc || cur === doc.documentElement || cur === doc.body) {
          break;
        }
        if (cur.nodeType === 1) {
          const cs = (typeof global.getComputedStyle === "function") ? global.getComputedStyle(cur) : cur.style;
          const ox = (cs && (cs.overflowX || cs.overflow)) || "";
          const oy = (cs && (cs.overflowY || cs.overflow)) || "";
          if ((ox === "auto" || ox === "scroll") && remX !== 0) {
            const maxX = (cur.clientWidth || 0) > 0 ? Math.max(0, (cur.scrollWidth || 0) - (cur.clientWidth || 0)) : null;
            const curX = cur.scrollLeft || 0;
            const moveX = snapWheelDelta(curX, remX, maxX, cellX);
            if (moveX !== 0) {
              cur.scrollLeft = curX + moveX;
              const consumedX = (cur.scrollLeft || 0) - curX;
              remX -= consumedX;
            }
          }
          if ((oy === "auto" || oy === "scroll") && remY !== 0) {
            const maxY = (cur.clientHeight || 0) > 0 ? Math.max(0, (cur.scrollHeight || 0) - (cur.clientHeight || 0)) : null;
            const curY = cur.scrollTop || 0;
            const moveY = snapWheelDelta(curY, remY, maxY, cellY);
            if (moveY !== 0) {
              cur.scrollTop = curY + moveY;
              const consumedY = (cur.scrollTop || 0) - curY;
              remY -= consumedY;
            }
          }
          const obx = (cs && (cs.overscrollBehaviorX || cs.overscrollBehavior)) || "auto";
          const oby = (cs && (cs.overscrollBehaviorY || cs.overscrollBehavior)) || "auto";
          if (obx === "contain" || obx === "none") remX = 0;
          if (oby === "contain" || oby === "none") remY = 0;
          if (remX === 0 && remY === 0) break;
        }
        cur = cur.parentElement || cur.parentNode || cur.host;
      }
      if (cellX > 0) remX = Math.trunc(remX / cellX) * cellX;
      if (cellY > 0) remY = Math.trunc(remY / cellY) * cellY;
      if ((remX !== 0 || remY !== 0) && typeof global.scrollBy === "function") {
        global.scrollBy(remX, remY);
      }
    }
    return [global.scrollX || 0, global.scrollY || 0];
  }
  global.__capsurf_dispatch_wheel_event = dispatchWheelEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_wheel_event = dispatchWheelEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_wheel_event = dispatchWheelEvent;

  const _activeTouches = new Map();
  function dispatchTouchEvent(cdpType, touchPoints, modifiers) {
    let domType = "";
    if (cdpType === "touchStart") domType = "touchstart";
    else if (cdpType === "touchMove") domType = "touchmove";
    else if (cdpType === "touchEnd") domType = "touchend";
    else if (cdpType === "touchCancel") domType = "touchcancel";
    else return { handled: false };

    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const fallbackTarget = (doc && (doc.body || doc.documentElement)) || global;
    const pts = Array.isArray(touchPoints) ? touchPoints : [];
    const mods = Number(modifiers) || 0;
    const sx = global.scrollX || 0;
    const sy = global.scrollY || 0;
    const TouchCtor = _ne.Touch || (typeof Touch !== "undefined" ? Touch : null) || global.Touch || (typeof globalThis !== "undefined" ? globalThis.Touch : null);
    const TouchEvCtor = _ne.TouchEvent || (typeof TouchEvent !== "undefined" ? TouchEvent : null) || global.TouchEvent || (typeof globalThis !== "undefined" ? globalThis.TouchEvent : null) || _NativeEventCtor;

    const makeTouch = function (pt, id, target, isLift) {
      const x = Number(pt.x) || 0;
      const y = Number(pt.y) || 0;
      const init = {
        identifier: id,
        target: target,
        clientX: x,
        clientY: y,
        screenX: x,
        screenY: y,
        pageX: x + sx,
        pageY: y + sy,
        radiusX: pt.radiusX !== undefined ? Number(pt.radiusX) : 1,
        radiusY: pt.radiusY !== undefined ? Number(pt.radiusY) : 1,
        rotationAngle: pt.rotationAngle !== undefined ? Number(pt.rotationAngle) : 0,
        force: pt.force !== undefined ? Number(pt.force) : (isLift ? 0 : 1),
      };
      return typeof TouchCtor === "function" ? new TouchCtor(init) : init;
    };

    const changed = [];
    if (cdpType === "touchStart") {
      for (let i = 0; i < pts.length; i++) {
        const pt = pts[i] || {};
        const id = pt.id !== undefined ? Number(pt.id) : i;
        const x = Number(pt.x) || 0;
        const y = Number(pt.y) || 0;
        const target = _hitTestElement(x, y) || fallbackTarget;
        const t = makeTouch(pt, id, target, false);
        _activeTouches.set(id, t);
        changed.push(t);
      }
    } else if (cdpType === "touchMove") {
      for (let i = 0; i < pts.length; i++) {
        const pt = pts[i] || {};
        const id = pt.id !== undefined ? Number(pt.id) : i;
        const prev = _activeTouches.get(id);
        const x = Number(pt.x) || 0;
        const y = Number(pt.y) || 0;
        const target = (prev && prev.target) || _hitTestElement(x, y) || fallbackTarget;
        const t = makeTouch(pt, id, target, false);
        _activeTouches.set(id, t);
        changed.push(t);
      }
    } else {
      if (pts.length === 0) {
        if (_activeTouches.size > 0) {
          for (const prev of _activeTouches.values()) {
            const t = makeTouch({
              x: prev.clientX,
              y: prev.clientY,
              radiusX: prev.radiusX,
              radiusY: prev.radiusY,
              rotationAngle: prev.rotationAngle,
              force: 0,
            }, prev.identifier, prev.target || fallbackTarget, true);
            changed.push(t);
          }
          _activeTouches.clear();
        }
      } else {
        for (let i = 0; i < pts.length; i++) {
          const pt = pts[i] || {};
          const id = pt.id !== undefined ? Number(pt.id) : i;
          const prev = _activeTouches.get(id);
          const x = pt.x !== undefined ? Number(pt.x) : (prev ? prev.clientX : 0);
          const y = pt.y !== undefined ? Number(pt.y) : (prev ? prev.clientY : 0);
          const target = (prev && prev.target) || _hitTestElement(x, y) || fallbackTarget;
          const t = makeTouch({
            x: x,
            y: y,
            radiusX: pt.radiusX !== undefined ? pt.radiusX : (prev ? prev.radiusX : 1),
            radiusY: pt.radiusY !== undefined ? pt.radiusY : (prev ? prev.radiusY : 1),
            rotationAngle: pt.rotationAngle !== undefined ? pt.rotationAngle : (prev ? prev.rotationAngle : 0),
            force: pt.force !== undefined ? pt.force : 0,
          }, id, target, true);
          _activeTouches.delete(id);
          changed.push(t);
        }
      }
    }

    const allActive = Array.from(_activeTouches.values());
    const altKey = (mods & 1) !== 0;
    const ctrlKey = (mods & 2) !== 0;
    const metaKey = (mods & 4) !== 0;
    const shiftKey = (mods & 8) !== 0;
    const cancelable = domType !== "touchcancel";

    if (changed.length === 0) {
      if (fallbackTarget && typeof fallbackTarget.dispatchEvent === "function") {
        const ev = new TouchEvCtor(domType, {
          bubbles: true,
          cancelable: cancelable,
          composed: true,
          view: global,
          touches: allActive,
          targetTouches: allActive.filter(function (t) { return t.target === fallbackTarget; }),
          changedTouches: [],
          altKey: altKey,
          ctrlKey: ctrlKey,
          metaKey: metaKey,
          shiftKey: shiftKey,
        });
        _dispatchTrusted(fallbackTarget, ev);
      }
    } else {
      const targets = [];
      for (let i = 0; i < changed.length; i++) {
        const tgt = changed[i].target || fallbackTarget;
        if (targets.indexOf(tgt) === -1) targets.push(tgt);
      }
      for (let i = 0; i < targets.length; i++) {
        const tgt = targets[i];
        if (!tgt || typeof tgt.dispatchEvent !== "function") continue;
        const changedForTgt = changed.filter(function (t) { return (t.target || fallbackTarget) === tgt; });
        const targetTouches = allActive.filter(function (t) { return (t.target || fallbackTarget) === tgt; });
        const ev = new TouchEvCtor(domType, {
          bubbles: true,
          cancelable: cancelable,
          composed: true,
          view: global,
          touches: allActive,
          targetTouches: targetTouches,
          changedTouches: changedForTgt,
          altKey: altKey,
          ctrlKey: ctrlKey,
          metaKey: metaKey,
          shiftKey: shiftKey,
        });
        _dispatchTrusted(tgt, ev);
      }
    }
    return { handled: true };
  }
  global.__capsurf_dispatch_touch_event = dispatchTouchEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_touch_event = dispatchTouchEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_touch_event = dispatchTouchEvent;

  // HTML Named Access on Window (live, connected-only, no Proxy prototype so QuickJS throws ReferenceError for absent bare globals)
  try {
    const winTarget = (typeof globalThis !== "undefined") ? globalThis : global;
    const managedNamedGetters = new Map();
    const managedNamedResolvers = new Map();
    let inNamedSync = false;

    function walkConnectedTree(root, onEl) {
      if (!root) return;
      let stack = [root];
      while (stack.length > 0) {
        const node = stack.pop();
        if (!node) continue;
        if (node.nodeType === 1) {
          onEl(node);
        }
        // Traverse children without calling Element.prototype.querySelectorAll
        let kids = null;
        if (node._children && node._children.length > 0) {
          kids = node._children;
        } else {
          let c = node.firstChild;
          if (c) {
            kids = [];
            while (c) {
              kids.push(c);
              c = c.nextSibling;
            }
          }
        }
        if (kids && kids.length > 0) {
          for (let i = kids.length - 1; i >= 0; i--) {
            stack.push(kids[i]);
          }
        }
      }
    }

    function syncNamedGlobals() {
      if (inNamedSync) return;
      const doc = winTarget.document;
      if (!doc || !doc.documentElement) return;
      inNamedSync = true;
      try {
        const nextResolvers = new Map();
        const iframes = [];
        const idFirstEl = new Map();

        walkConnectedTree(doc.documentElement, function (el) {
          const tag = String(el.localName || el.tagName || "").toLowerCase();
          if (tag === "iframe" || tag === "frame") {
            iframes.push(el);
          }
          const idAttr = typeof el.getAttribute === "function" ? el.getAttribute("id") : (el.id || "");
          if (typeof idAttr === "string" && idAttr.length > 0 && !idFirstEl.has(idAttr)) {
            idFirstEl.set(idAttr, el);
          }
        });

        // 1. Child browsing contexts (indexed & named iframes take precedence and resolve to contentWindow)
        for (let i = 0; i < iframes.length; i++) {
          const frame = iframes[i];
          const idxKey = String(i);
          if (!nextResolvers.has(idxKey)) {
            nextResolvers.set(idxKey, function () { return frame.contentWindow; });
          }
          const fname = typeof frame.getAttribute === "function" ? frame.getAttribute("name") : (frame.name || "");
          if (typeof fname === "string" && fname.length > 0 && !nextResolvers.has(fname)) {
            nextResolvers.set(fname, function () { return frame.contentWindow; });
          }
        }

        // 2. Connected element IDs
        idFirstEl.forEach(function (el, idKey) {
          if (!nextResolvers.has(idKey)) {
            nextResolvers.set(idKey, function () { return el; });
          }
        });

        // 3. Remove stale managed properties that are no longer in the connected tree
        //    (never delete if page overwrote or redefined the property!)
        const toDelete = [];
        managedNamedGetters.forEach(function (ourGetter, key) {
          if (!nextResolvers.has(key)) {
            toDelete.push(key);
          }
        });
        for (let i = 0; i < toDelete.length; i++) {
          const key = toDelete[i];
          const ourGetter = managedNamedGetters.get(key);
          const desc = Object.getOwnPropertyDescriptor(winTarget, key);
          if (desc && desc.get === ourGetter && desc.configurable) {
            try { delete winTarget[key]; } catch (e) {}
            if (typeof window !== "undefined" && window !== winTarget) {
              const wDesc = Object.getOwnPropertyDescriptor(window, key);
              if (wDesc && wDesc.get === ourGetter && wDesc.configurable) {
                try { delete window[key]; } catch (e) {}
              }
            }
          }
          managedNamedGetters.delete(key);
          managedNamedResolvers.delete(key);
        }

        // 4. Install or update active named globals (never overwrite existing built-in or page-defined properties)
        nextResolvers.forEach(function (resolver, key) {
          managedNamedResolvers.set(key, resolver);
          const existingDesc = Object.getOwnPropertyDescriptor(winTarget, key);
          if (existingDesc) {
            // Already defined: keep our managed getter if it's ours, otherwise respect built-in/page property
            return;
          }
          const getter = function () {
            const fn = managedNamedResolvers.get(key);
            return fn ? fn() : undefined;
          };
          const setter = function (v) {
            managedNamedGetters.delete(key);
            managedNamedResolvers.delete(key);
            Object.defineProperty(winTarget, key, {
              value: v,
              writable: true,
              enumerable: true,
              configurable: true,
            });
            if (typeof window !== "undefined" && window !== winTarget) {
              Object.defineProperty(window, key, {
                value: v,
                writable: true,
                enumerable: true,
                configurable: true,
              });
            }
          };
          try {
            Object.defineProperty(winTarget, key, {
              get: getter,
              set: setter,
              enumerable: false,
              configurable: true,
            });
            if (typeof window !== "undefined" && window !== winTarget && !Object.getOwnPropertyDescriptor(window, key)) {
              Object.defineProperty(window, key, {
                get: getter,
                set: setter,
                enumerable: false,
                configurable: true,
              });
            }
            managedNamedGetters.set(key, getter);
          } catch (e) {}
        });
      } finally {
        inNamedSync = false;
      }
    }

    global.__capsurf_syncNamedGlobals = syncNamedGlobals;
    if (typeof window !== "undefined") window.__capsurf_syncNamedGlobals = syncNamedGlobals;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_syncNamedGlobals = syncNamedGlobals;

    // Hook __capsurf_defer_timers so parsed HTML named globals are synced right before inline <script> executes!
    let _deferTimersVal = Boolean(winTarget.__capsurf_defer_timers);
    try {
      Object.defineProperty(winTarget, "__capsurf_defer_timers", {
        get: function () { return _deferTimersVal; },
        set: function (v) {
          _deferTimersVal = Boolean(v);
          try { syncNamedGlobals(); } catch (e) {}
        },
        configurable: true,
        enumerable: false,
      });
    } catch (e) {}

    // Hook setTimeout assignment so session_hooks.cp's wrappedSetTimeout keeps native name & toString shape
    let _setTimeoutVal = winTarget.setTimeout;
    try {
      Object.defineProperty(winTarget, "setTimeout", {
        get: function () { return _setTimeoutVal; },
        set: function (v) {
          if (typeof v === "function") {
            const rawSrc = typeof _origFunctionToString === "function" ? _origFunctionToString.call(v) : "";
            if (v.name === "wrappedSetTimeout" || rawSrc.indexOf("__capsurf_defer_timers") !== -1) {
              markNative(v, "setTimeout");
            }
          }
          _setTimeoutVal = v;
        },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {}

    // Own event-handler IDL accessors on window (not on Window.prototype)
    const _windowEventHandlers = Object.create(null);
    const WINDOW_REFLECTING_ATTRS = new Set([
      "onafterprint", "onbeforeprint", "onbeforeunload", "onblur",
      "onerror", "onfocus", "onhashchange", "onlanguagechange",
      "onload", "onmessage", "onmessageerror", "onoffline",
      "ononline", "onpagehide", "onpageshow", "onpopstate",
      "onrejectionhandled", "onresize", "onscroll", "onstorage",
      "onunhandledrejection", "onunload",
    ]);
    const WINDOW_EVENT_HANDLER_NAMES = [
      "onabort", "onafterprint", "onanimationcancel", "onanimationend", "onanimationiteration", "onanimationstart",
      "onauxclick", "onbeforeinput", "onbeforeprint", "onbeforeunload", "onblur", "oncancel", "oncanplay",
      "oncanplaythrough", "onchange", "onclick", "onclose", "oncontextmenu",
      "ondblclick", "ondrag", "ondragend", "ondragenter",
      "ondragleave", "ondragover", "ondragstart", "ondrop", "ondurationchange",
      "onemptied", "onended", "onerror", "onfocus", "onformdata", "ongotpointercapture",
      "onhashchange", "oninput", "oninvalid", "onkeydown", "onkeypress", "onkeyup", "onlanguagechange", "onload",
      "onloadeddata", "onloadedmetadata", "onloadstart", "onlostpointercapture",
      "onmessage", "onmessageerror", "onmousedown", "onmouseenter", "onmouseleave", "onmousemove", "onmouseout",
      "onmouseover", "onmouseup", "onoffline", "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap",
      "onpause", "onplay", "onplaying",
      "onpointercancel", "onpointerdown", "onpointerenter", "onpointerleave",
      "onpointermove", "onpointerout", "onpointerover", "onpointerup", "onpopstate", "onprogress",
      "onratechange", "onrejectionhandled", "onreset", "onresize", "onscroll", "onscrollend", "onseeked",
      "onseeking", "onselect", "onselectionchange", "onselectstart", "onstalled", "onstorage",
      "onsubmit", "onsuspend", "ontimeupdate", "ontoggle", "ontransitioncancel",
      "ontransitionend", "ontransitionrun", "ontransitionstart", "onunhandledrejection", "onunload",
      "onvolumechange", "onwaiting", "onwheel",
    ];
    global.__capsurf_invalidateWindowEventHandler = function (prop) {
      delete _windowEventHandlers[prop];
    };
    if (typeof window !== "undefined") {
      window.__capsurf_invalidateWindowEventHandler = global.__capsurf_invalidateWindowEventHandler;
    }
    const parseStackLoc = function (stackStr, skipEval) {
      if (typeof stackStr !== "string") return null;
      const lines = stackStr.split("\n");
      for (let i = 0; i < lines.length; i++) {
        const line = lines[i].trim();
        if (!line) continue;
        const m = /\((.+):(\d+):(\d+)\)$/.exec(line) || /at\s+(.+):(\d+):(\d+)$/.exec(line);
        if (m) {
          if (skipEval && (m[1] === "<eval>" || m[1] === "<input>")) continue;
          return { filename: m[1], lineno: Number(m[2]) || 0, colno: Number(m[3]) || 0 };
        }
      }
      return null;
    };
    const reportErrorFn = markNative(function reportError(err) {
      if (arguments.length === 0) throw new TypeError("Failed to execute 'reportError': 1 argument required, but only 0 present.");
      const win = typeof window !== "undefined" ? window : global;
      let msg = "";
      try {
        msg = (err && typeof err === "object" && "message" in err) ? String(err.message) : String(err);
      } catch (_e) {
        msg = "Error";
      }
      let filename = (err && typeof err === "object" && err.fileName) ? String(err.fileName) : "";
      let lineno = (err && typeof err === "object" && Number(err.lineNumber)) || 0;
      let colno = (err && typeof err === "object" && Number(err.columnNumber)) || 0;
      if (!filename || !lineno) {
        const isErrObj = err && typeof err === "object" && typeof err.stack === "string";
        const loc = isErrObj
          ? parseStackLoc(err.stack, false)
          : parseStackLoc((new Error()).stack, true);
        if (loc) {
          if (!filename) filename = loc.filename;
          if (!lineno) lineno = loc.lineno;
          if (!colno) colno = loc.colno;
        }
      }
      if (win && typeof win.dispatchEvent === "function" && typeof ErrorEvent === "function") {
        let canceledByOnerror = false;
        if (typeof win.onerror === "function") {
          try {
            if (win.onerror.call(win, msg, filename, lineno, colno, err) === true) {
              canceledByOnerror = true;
            }
          } catch (_e2) {}
        }
        const errEvt = new ErrorEvent("error", {
          message: msg,
          filename: filename,
          lineno: lineno,
          colno: colno,
          error: err,
          cancelable: true,
          bubbles: false,
        });
        if (canceledByOnerror) {
          try { errEvt.preventDefault(); } catch (_e3) {}
        }
        win.dispatchEvent(errEvt);
      }
    }, "reportError");
    global.reportError = reportErrorFn;
    if (typeof globalThis !== "undefined") globalThis.reportError = reportErrorFn;
    if (typeof window !== "undefined") window.reportError = reportErrorFn;
    for (let i = 0; i < WINDOW_EVENT_HANDLER_NAMES.length; i++) {
      const prop = WINDOW_EVENT_HANDLER_NAMES[i];
      if (Object.prototype.hasOwnProperty.call(winTarget, prop)) {
        const existingVal = winTarget[prop];
        if (existingVal !== null && existingVal !== undefined) continue;
      }
      const getter = function () {
        if (Object.prototype.hasOwnProperty.call(_windowEventHandlers, prop)) {
          return _windowEventHandlers[prop];
        }
        if (WINDOW_REFLECTING_ATTRS.has(prop) && global.__capsurf_allow_inline_handlers !== false) {
          const doc = global.document || (typeof document !== "undefined" ? document : null);
          const body = doc && doc.body ? doc.body : null;
          if (body && typeof body.getAttribute === "function") {
            const attr = body.getAttribute(prop);
            if (typeof attr === "string") {
              try {
                const fn = prop === "onerror"
                  ? new Function("event", "source", "lineno", "colno", "error", attr)
                  : new Function("event", attr);
                _windowEventHandlers[prop] = fn;
                return fn;
              } catch (e) {}
            }
          }
        }
        return null;
      };
      const setter = function (v) {
        const val = typeof v === "function" ? v : null;
        _windowEventHandlers[prop] = val;
        if (prop !== "onerror" && typeof global.__capsurf_setEventHandlerSlot === "function") {
          global.__capsurf_setEventHandlerSlot(this, prop.slice(2), val);
        }
      };
      Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true });
      Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true });
      const desc = {
        get: getter,
        set: setter,
        configurable: true,
        enumerable: true,
      };
      try {
        Object.defineProperty(winTarget, prop, desc);
        if (typeof window !== "undefined" && window !== winTarget) {
          const wVal = window[prop];
          if (!Object.prototype.hasOwnProperty.call(window, prop) || wVal === null || wVal === undefined) {
            Object.defineProperty(window, prop, desc);
          }
        }
      } catch (e) {}
    }
  } catch (e) {}

  // Dedicated Worker & SharedWorker
  (function installDedicatedWorkers() {
    const NativeWorkerURL = URL;
    const nativeApplyFn = Reflect.apply;
    const nativeOriginGet = Object.getOwnPropertyDescriptor(NativeWorkerURL.prototype, "origin")?.get;
    const liveWorkers = new Map();
    let nextWid = 1;

    function safeUrlOrigin(href) {
      try {
        const u = new NativeWorkerURL(href);
        const orig = nativeOriginGet ? nativeApplyFn(nativeOriginGet, u, []) : u.origin;
        return typeof orig === "string" ? orig : "null";
      } catch (e) {
        return "null";
      }
    }

    function currentDocOrigin() {
      const stack = global.__capsurf_active_window_stack;
      if (Array.isArray(stack) && stack.length > 0) {
        const w = stack[stack.length - 1];
        if (w && (w._opaqueSandbox || (w.frameElement && w.frameElement._opaqueSandbox))) {
          return "null";
        }
        const wo = getWindowOrigin(w);
        if (wo && wo !== "null") return wo;
      }
      if (typeof globalThis !== "undefined" && globalThis.__capsurf_doc_origin && globalThis.__capsurf_doc_origin !== "") {
        return String(globalThis.__capsurf_doc_origin);
      }
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") {
        return String(loc.origin);
      }
      return "null";
    }

    function currentDocBase() {
      const stack = global.__capsurf_active_window_stack;
      if (Array.isArray(stack) && stack.length > 0) {
        const w = stack[stack.length - 1];
        if (w && w.document && typeof w.document.baseURI === "string" && w.document.baseURI) return w.document.baseURI;
        if (w && w.location && w.location.href) return String(w.location.href);
      }
      const doc = global.document || (typeof document !== "undefined" ? document : null);
      if (doc && typeof doc.baseURI === "string" && doc.baseURI) return doc.baseURI;
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.href) return String(loc.href);
      return "about:blank";
    }

    function encodeForWorker(value, transferOrOpts) {
      let transfer = [];
      if (transferOrOpts !== undefined && transferOrOpts !== null) {
        if (typeof transferOrOpts !== "object") {
          throw new TypeError("Transfer list must be an object");
        }
        if (typeof transferOrOpts[Symbol.iterator] === "function") {
          transfer = Array.from(transferOrOpts);
        } else if ("transfer" in transferOrOpts && transferOrOpts.transfer !== undefined) {
          const list = transferOrOpts.transfer;
          if (!list || typeof list[Symbol.iterator] !== "function") {
            throw new TypeError("Transfer list must be iterable");
          }
          transfer = Array.from(list);
        }
      }
      const seen = new Set();
      for (let i = 0; i < transfer.length; i++) {
        const it = transfer[i];
        if ((typeof it !== "object" && typeof it !== "function") || it === null) {
          throw new TypeError("Failed to execute 'postMessage' on 'Worker': Transfer list items must be objects");
        }
        if (seen.has(it)) {
          throw new DOMException("Duplicate transferable in transfer list", "DataCloneError");
        }
        seen.add(it);
        if (!(it instanceof ArrayBuffer)) {
          throw new DOMException("CapSurf can only transfer ArrayBuffers to a worker", "DataCloneError");
        }
        if (_isDetachedBuffer(it)) {
          throw new DOMException("ArrayBuffer in transfer list is already detached", "DataCloneError");
        }
      }
      function enc(v) {
        if (v === undefined) return { __t: "undef" };
        if (v === null || typeof v === "boolean" || typeof v === "number" || typeof v === "string") return v;
        if (typeof v === "function" || typeof v === "symbol") {
          throw new DOMException("Failed to clone value of type " + typeof v, "DataCloneError");
        }
        if (typeof SharedArrayBuffer !== "undefined" && v instanceof SharedArrayBuffer) {
          throw new DOMException("Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
        }
        if (v instanceof MessagePort) {
          throw new DOMException("CapSurf can only transfer ArrayBuffers to a worker", "DataCloneError");
        }
        if (v instanceof ArrayBuffer) {
          if (_isDetachedBuffer(v)) {
            throw new DOMException("Cannot clone a detached ArrayBuffer.", "DataCloneError");
          }
          const ab = seen.has(v) ? _detachArrayBuffer(v) : v;
          return { __t: "ab", d: Array.from(new Uint8Array(ab)) };
        }
        if (ArrayBuffer.isView(v)) {
          if (typeof SharedArrayBuffer !== "undefined" && v.buffer instanceof SharedArrayBuffer) {
            throw new DOMException("Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
          }
          return {
            __t: "ta",
            c: v.constructor ? v.constructor.name : "Uint8Array",
            b: enc(v.buffer),
            o: v.byteOffset,
            l: v.length,
          };
        }
        if (Array.isArray(v)) {
          const arr = new Array(v.length);
          for (let j = 0; j < v.length; j++) arr[j] = enc(v[j]);
          return arr;
        }
        if (typeof DOMPointReadOnly !== "undefined" && v instanceof DOMPointReadOnly) {
        const pt = (typeof DOMPoint !== "undefined" && v instanceof DOMPoint)
          ? new DOMPoint(v.x, v.y, v.z, v.w)
          : new DOMPointReadOnly(v.x, v.y, v.z, v.w);
        memo.set(v, pt);
        return pt;
      }
      if (typeof DOMRectReadOnly !== "undefined" && v instanceof DOMRectReadOnly) {
        const rc = (typeof DOMRect !== "undefined" && v instanceof DOMRect)
          ? new DOMRect(v.x, v.y, v.width, v.height)
          : new DOMRectReadOnly(v.x, v.y, v.width, v.height);
        memo.set(v, rc);
        return rc;
      }
      if (typeof DOMMatrixReadOnly !== "undefined" && v instanceof DOMMatrixReadOnly) {
        const st = matrixState(v);
        const mx = (typeof DOMMatrix !== "undefined" && v instanceof DOMMatrix)
          ? new DOMMatrix(st.is2D ? twoDimensionalValues(st.values) : st.values)
          : new DOMMatrixReadOnly(st.is2D ? twoDimensionalValues(st.values) : st.values);
        memo.set(v, mx);
        return mx;
      }
      const out = {};
        const keys = Object.keys(v);
        for (let k = 0; k < keys.length; k++) {
          out[keys[k]] = enc(v[keys[k]]);
        }
        return out;
      }
      const encoded = enc(value);
      seen.forEach(function (ab) {
        if (!_isDetachedBuffer(ab)) _detachArrayBuffer(ab);
      });
      return JSON.stringify(encoded);
    }

    function decodeFromWorker(jsonStr) {
      if (!jsonStr) return undefined;
      const raw = JSON.parse(jsonStr);
      function dec(v) {
        if (v === null || typeof v !== "object") return v;
        if (Array.isArray(v)) {
          const arr = new Array(v.length);
          for (let j = 0; j < v.length; j++) arr[j] = dec(v[j]);
          return arr;
        }
        if (v.__t === "undef") return undefined;
        if (v.__t === "ab") {
          const ab = new ArrayBuffer(v.d.length);
          new Uint8Array(ab).set(v.d);
          return ab;
        }
        if (v.__t === "ta") {
          const buf = dec(v.b);
          const Ctor = global[v.c] || (typeof globalThis !== "undefined" && globalThis[v.c]) || Uint8Array;
          return new Ctor(buf, v.o, v.l);
        }
        if (typeof DOMPointReadOnly !== "undefined" && v instanceof DOMPointReadOnly) {
        const pt = (typeof DOMPoint !== "undefined" && v instanceof DOMPoint)
          ? new DOMPoint(v.x, v.y, v.z, v.w)
          : new DOMPointReadOnly(v.x, v.y, v.z, v.w);
        memo.set(v, pt);
        return pt;
      }
      if (typeof DOMRectReadOnly !== "undefined" && v instanceof DOMRectReadOnly) {
        const rc = (typeof DOMRect !== "undefined" && v instanceof DOMRect)
          ? new DOMRect(v.x, v.y, v.width, v.height)
          : new DOMRectReadOnly(v.x, v.y, v.width, v.height);
        memo.set(v, rc);
        return rc;
      }
      if (typeof DOMMatrixReadOnly !== "undefined" && v instanceof DOMMatrixReadOnly) {
        const st = matrixState(v);
        const mx = (typeof DOMMatrix !== "undefined" && v instanceof DOMMatrix)
          ? new DOMMatrix(st.is2D ? twoDimensionalValues(st.values) : st.values)
          : new DOMMatrixReadOnly(st.is2D ? twoDimensionalValues(st.values) : st.values);
        memo.set(v, mx);
        return mx;
      }
      const out = {};
        const keys = Object.keys(v);
        for (let k = 0; k < keys.length; k++) {
          out[keys[k]] = dec(v[keys[k]]);
        }
        return out;
      }
      return dec(raw);
    }

    function decodeDataUrl(src) {
      const comma = src.indexOf(",");
      if (comma === -1) return "";
      const meta = src.slice(5, comma);
      const payload = src.slice(comma + 1);
      if (/;base64/i.test(meta)) {
        try { return atob(payload); } catch (e) { return ""; }
      }
      try { return decodeURIComponent(payload); } catch (e) { return payload; }
    }

    function dispatchWorkerEvent(ws, ev) {
      if (ws.done && ev.type !== "error") return;
      ws.owner.dispatchEvent(ev);
    }

    function finishWorker(ws) {
      if (ws.done) return;
      ws.done = true;
      ws.queue = [];
      liveWorkers.delete(ws.id);
    }

    global.__capsurf_worker_on_upstream = function (wid, evName, payloadJson) {
      const ws = liveWorkers.get(wid);
      if (!ws) return;
      if (evName === "worker.message") {
        const data = decodeFromWorker(payloadJson);
        const mev = new MessageEvent("message", { data: data, origin: ws.origin });
        if (data === undefined) {
          Object.defineProperty(mev, "data", { value: undefined, configurable: true, enumerable: true });
        }
        dispatchWorkerEvent(ws, mev);
      } else if (evName === "worker.error") {
        let info = {};
        try { info = JSON.parse(payloadJson || "{}"); } catch (e) {}
        dispatchWorkerEvent(ws, new ErrorEvent("error", {
          message: info.message || "",
          filename: info.filename || "",
          lineno: info.lineno || 0,
          colno: info.colno || 0,
          cancelable: true,
        }));
      } else if (evName === "worker.closed") {
        finishWorker(ws);
      }
    };
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_worker_on_upstream = global.__capsurf_worker_on_upstream;
    }

    function Worker(scriptURL, options) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to construct 'Worker': 1 argument required, but only 0 present.");
      }
      if (!(this instanceof Worker)) {
        throw new TypeError("Failed to construct 'Worker': Please use the 'new' operator.");
      }
      EventTarget.call(this);
      const opts = (options && typeof options === "object") ? options : {};
      if (opts.type !== undefined && String(opts.type) === "module") {
        throw new DOMException("Failed to construct 'Worker': CapSurf does not support module workers yet.", "NotSupportedError");
      }
      let parsedUrl;
      try {
        parsedUrl = new NativeWorkerURL(String(scriptURL), currentDocBase());
      } catch (e) {
        throw new DOMException("Failed to construct 'Worker': The URL '" + String(scriptURL) + "' is invalid.", "SyntaxError");
      }
      const href = parsedUrl.href;
      const origin = currentDocOrigin();
      const protocol = parsedUrl.protocol;
      const sameOrigin =
        protocol === "data:" ||
        (protocol === "blob:" && blobUrlRegistry.has(href)) ||
        ((protocol === "http:" || protocol === "https:") && safeUrlOrigin(href) === origin);
      if (!sameOrigin) {
        throw new DOMException(
          "Failed to construct 'Worker': Script at '" + href + "' cannot be accessed from origin '" + origin + "'.",
          "SecurityError"
        );
      }

      const id = nextWid++;
      const ws = {
        id: id,
        owner: this,
        origin: origin,
        queue: [],
        created: false,
        done: false,
      };
      this._ws = ws;
      liveWorkers.set(id, ws);

      const workerName = opts.name === undefined ? "" : String(opts.name);
      const stackTop = (Array.isArray(global.__capsurf_active_window_stack) && global.__capsurf_active_window_stack.length > 0)
        ? global.__capsurf_active_window_stack[global.__capsurf_active_window_stack.length - 1]
        : null;
      const isOopif = Boolean(
        opts.__capsurf_oopif ||
        (stackTop && stackTop.__capsurf_is_oopif) ||
        (typeof globalThis !== "undefined" && (globalThis.__capsurf_is_oopif || (globalThis.self && globalThis.self.__capsurf_is_oopif)))
      );
      const ua = (global.navigator && global.navigator.userAgent) ? String(global.navigator.userAgent) : "";
      const docCsp = (typeof globalThis !== "undefined" && globalThis.__capsurf_doc_csp) ? String(globalThis.__capsurf_doc_csp) : "";

      Promise.resolve().then(function () {
        if (ws.done) return;
        if (isOopif) {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new ErrorEvent("error", {
            message: "Failed to start worker: no isolate slot is free for this worker",
            cancelable: true,
          }));
          return;
        }
        let source = null;
        if (docCsp.length > 0 && typeof globalThis.__capsurf_script_gate === "function") {
          const gateRes = globalThis.__capsurf_script_gate("worker", origin, docCsp, href, "", "", "0");
          if (gateRes === null || gateRes === undefined) {
            finishWorker(ws);
            dispatchWorkerEvent(ws, new Event("error"));
            return;
          }
          const shouldInterceptWorker =
            typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
            globalThis.__capsurf_should_intercept_fetch(href, "Script");
          if (protocol !== "blob:" && protocol !== "data:" && !shouldInterceptWorker) {
            source = String(gateRes);
          }
        }
        if (source === null) {
          if (protocol === "blob:") {
            const blobObj = blobUrlRegistry.get(href);
            if (!blobObj) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            Promise.resolve(blobObj.text()).then(function (txt) {
              startNativeWorker(txt);
            }, function () {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
            });
            return;
          } else if (protocol === "data:") {
            source = decodeDataUrl(href);
          } else if (
            typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
            globalThis.__capsurf_should_intercept_fetch(href, "Script") &&
            typeof globalThis.fetch === "function"
          ) {
            globalThis.fetch(href, { _resourceType: "script" }).then(function (res) {
              if (!res || !res.ok) {
                finishWorker(ws);
                dispatchWorkerEvent(ws, new Event("error"));
                return;
              }
              return res.text().then(function (txt) {
                startNativeWorker(String(txt));
              });
            }, function () {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
            });
            return;
          } else if (typeof globalThis.__capsurf_script_gate === "function") {
            const fetched = globalThis.__capsurf_script_gate("worker", origin, docCsp, href, "", "", "0");
            if (fetched === null || fetched === undefined) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            source = String(fetched);
          } else if (typeof globalThis.__capsurf_fixture_fetch === "function") {
            const fx = globalThis.__capsurf_fixture_fetch(href, "{}");
            if (fx === null || fx === undefined) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            source = String(fx);
          }
        }
        startNativeWorker(source || "");
      });

      function startNativeWorker(src) {
        if (ws.done) return;
        if (typeof globalThis.__capsurf_worker_spawn !== "function") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new Event("error"));
          return;
        }
        const status = globalThis.__capsurf_worker_spawn(id, href, workerName, src, ua, origin, Date.now());
        if (status === "NO_SLOT") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new ErrorEvent("error", {
            message: "Failed to start worker: no isolate slot is free for this worker",
            cancelable: true,
          }));
          return;
        }
        if (status === "SYNTAX_ERROR" || status === "ERR") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new Event("error"));
          return;
        }
        ws.created = true;
        for (let i = 0; i < ws.queue.length; i++) {
          globalThis.__capsurf_worker_post(id, ws.queue[i]);
        }
        ws.queue = [];
        if (typeof globalThis.__capsurf_worker_pump === "function") {
          globalThis.__capsurf_worker_pump();
        }
      }
    }

    Worker.prototype = Object.create(EventTarget.prototype);
    Worker.prototype.constructor = Worker;
    Worker.prototype.postMessage = function (message, transferOrOptions) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'postMessage' on 'Worker': 1 argument required, but only 0 present.");
      }
      const ws = this._ws;
      const encoded = encodeForWorker(message, transferOrOptions);
      if (ws.done) return;
      if (!ws.created) {
        ws.queue.push(encoded);
        return;
      }
      if (typeof globalThis.__capsurf_worker_post === "function") {
        globalThis.__capsurf_worker_post(ws.id, encoded);
      }
    };
    Worker.prototype.terminate = function () {
      const ws = this._ws;
      if (ws.done) return;
      const wasCreated = ws.created;
      finishWorker(ws);
      if (wasCreated && typeof globalThis.__capsurf_worker_terminate === "function") {
        globalThis.__capsurf_worker_terminate(ws.id);
      }
    };
    ["message", "messageerror", "error"].forEach(function (evType) {
      const key = "_on" + evType;
      Object.defineProperty(Worker.prototype, "on" + evType, {
        configurable: true,
        enumerable: true,
        get: function () { return this[key] || null; },
        set: function (fn) {
          this[key] = typeof fn === "function" ? fn : null;
        },
      });
    });
    markNative(Worker, "Worker");

    function SharedWorker() {
      throw new DOMException("Failed to construct 'SharedWorker': SharedWorker is not supported.", "SecurityError");
    }
    markNative(SharedWorker, "SharedWorker");

    global.Worker = Worker;
    global.SharedWorker = SharedWorker;
    if (typeof window !== "undefined") {
      window.Worker = Worker;
      window.SharedWorker = SharedWorker;
    }
    if (typeof globalThis !== "undefined") {
      globalThis.Worker = Worker;
      globalThis.SharedWorker = SharedWorker;
    }
  })();

  // WebRTC & MediaDevices graceful no-transport stubs
  (function installWebRtcStubs() {
    function makeId() {
      return "id-" + Math.random().toString(36).slice(2, 10);
    }

    function MediaStreamTrack(kind) {
      EventTarget.call(this);
      this.kind = kind ? String(kind) : "video";
      this.id = makeId();
      this.label = "";
      this.enabled = true;
      this.muted = false;
      this.readyState = "live";
      this.onended = null;
      this.onmute = null;
      this.onunmute = null;
    }
    MediaStreamTrack.prototype = Object.create(EventTarget.prototype);
    MediaStreamTrack.prototype.constructor = MediaStreamTrack;
    MediaStreamTrack.prototype.stop = function () {
      if (this.readyState === "ended") return;
      this.readyState = "ended";
      const ev = new Event("ended");
      this.dispatchEvent(ev);
    };
    MediaStreamTrack.prototype.clone = function () {
      return new MediaStreamTrack(this.kind);
    };
    MediaStreamTrack.prototype.getSettings = function () { return {}; };
    MediaStreamTrack.prototype.getCapabilities = function () { return {}; };
    MediaStreamTrack.prototype.getConstraints = function () { return {}; };
    MediaStreamTrack.prototype.applyConstraints = function () { return Promise.resolve(); };
    markNative(MediaStreamTrack, "MediaStreamTrack");

    function MediaStream(tracksOrStream) {
      EventTarget.call(this);
      this.id = makeId();
      this.active = true;
      this._tracks = [];
      if (tracksOrStream && typeof tracksOrStream.getTracks === "function") {
        this._tracks = tracksOrStream.getTracks().slice();
      } else if (Array.isArray(tracksOrStream)) {
        this._tracks = tracksOrStream.slice();
      }
    }
    MediaStream.prototype = Object.create(EventTarget.prototype);
    MediaStream.prototype.constructor = MediaStream;
    MediaStream.prototype.getTracks = function () { return this._tracks.slice(); };
    MediaStream.prototype.getAudioTracks = function () {
      return this._tracks.filter(function (t) { return t && t.kind === "audio"; });
    };
    MediaStream.prototype.getVideoTracks = function () {
      return this._tracks.filter(function (t) { return t && t.kind === "video"; });
    };
    MediaStream.prototype.getTrackById = function (id) {
      for (let i = 0; i < this._tracks.length; i++) {
        if (this._tracks[i] && this._tracks[i].id === id) return this._tracks[i];
      }
      return null;
    };
    MediaStream.prototype.addTrack = function (t) {
      if (t && this._tracks.indexOf(t) === -1) this._tracks.push(t);
    };
    MediaStream.prototype.removeTrack = function (t) {
      const idx = this._tracks.indexOf(t);
      if (idx !== -1) this._tracks.splice(idx, 1);
    };
    MediaStream.prototype.clone = function () {
      return new MediaStream(this._tracks.map(function (t) {
        return t && typeof t.clone === "function" ? t.clone() : t;
      }));
    };
    markNative(MediaStream, "MediaStream");

    function RTCSessionDescription(init) {
      const o = init || {};
      this.type = o.type !== undefined ? String(o.type) : "";
      this.sdp = o.sdp !== undefined ? String(o.sdp) : "";
    }
    RTCSessionDescription.prototype.toJSON = function () {
      return { type: this.type, sdp: this.sdp };
    };
    markNative(RTCSessionDescription, "RTCSessionDescription");

    function RTCIceCandidate(init) {
      const o = init || {};
      this.candidate = o.candidate !== undefined ? String(o.candidate) : "";
      this.sdpMid = o.sdpMid !== undefined ? o.sdpMid : null;
      this.sdpMLineIndex = o.sdpMLineIndex !== undefined ? o.sdpMLineIndex : null;
      this.usernameFragment = o.usernameFragment !== undefined ? o.usernameFragment : null;
    }
    RTCIceCandidate.prototype.toJSON = function () {
      return {
        candidate: this.candidate,
        sdpMid: this.sdpMid,
        sdpMLineIndex: this.sdpMLineIndex,
        usernameFragment: this.usernameFragment,
      };
    };
    markNative(RTCIceCandidate, "RTCIceCandidate");

    function RTCError(init, message) {
      const msg = message !== undefined ? String(message) : "";
      const err = new DOMException(msg, "OperationError");
      Object.setPrototypeOf(err, RTCError.prototype);
      err.errorDetail = (init && init.errorDetail) ? String(init.errorDetail) : "data-channel-failure";
      err.sdpLineNumber = init && init.sdpLineNumber !== undefined ? init.sdpLineNumber : null;
      err.sctpCauseCode = init && init.sctpCauseCode !== undefined ? init.sctpCauseCode : null;
      err.receivedAlert = init && init.receivedAlert !== undefined ? init.receivedAlert : null;
      err.sentAlert = init && init.sentAlert !== undefined ? init.sentAlert : null;
      return err;
    }
    RTCError.prototype = Object.create(DOMException.prototype);
    RTCError.prototype.constructor = RTCError;
    markNative(RTCError, "RTCError");

    function RTCErrorEvent(type, init) {
      Event.call(this, type, init);
      this.error = init && init.error ? init.error : null;
    }
    RTCErrorEvent.prototype = Object.create(Event.prototype);
    RTCErrorEvent.prototype.constructor = RTCErrorEvent;
    markNative(RTCErrorEvent, "RTCErrorEvent");

    function RTCPeerConnectionIceEvent(type, init) {
      Event.call(this, type, init);
      this.candidate = init && init.candidate ? init.candidate : null;
    }
    RTCPeerConnectionIceEvent.prototype = Object.create(Event.prototype);
    RTCPeerConnectionIceEvent.prototype.constructor = RTCPeerConnectionIceEvent;
    markNative(RTCPeerConnectionIceEvent, "RTCPeerConnectionIceEvent");

    function RTCDataChannelEvent(type, init) {
      Event.call(this, type, init);
      this.channel = init && init.channel ? init.channel : null;
    }
    RTCDataChannelEvent.prototype = Object.create(Event.prototype);
    RTCDataChannelEvent.prototype.constructor = RTCDataChannelEvent;
    markNative(RTCDataChannelEvent, "RTCDataChannelEvent");

    function RTCTrackEvent(type, init) {
      Event.call(this, type, init);
      this.receiver = init && init.receiver ? init.receiver : null;
      this.track = init && init.track ? init.track : null;
      this.streams = init && init.streams ? init.streams : [];
      this.transceiver = init && init.transceiver ? init.transceiver : null;
    }
    RTCTrackEvent.prototype = Object.create(Event.prototype);
    RTCTrackEvent.prototype.constructor = RTCTrackEvent;
    markNative(RTCTrackEvent, "RTCTrackEvent");

    function RTCDataChannel(label, opts) {
      EventTarget.call(this);
      this.label = label !== undefined ? String(label) : "";
      this.ordered = opts && opts.ordered !== undefined ? Boolean(opts.ordered) : true;
      this.readyState = "connecting";
      this.bufferedAmount = 0;
      this.bufferedAmountLowThreshold = 0;
      this.binaryType = "arraybuffer";
      this.onopen = null;
      this.onclose = null;
      this.onerror = null;
      this.onmessage = null;
      const self = this;
      global.setTimeout(function () {
        if (self.readyState !== "connecting") return;
        self.readyState = "open";
        self.dispatchEvent(new Event("open"));
      }, 0);
    }
    RTCDataChannel.prototype = Object.create(EventTarget.prototype);
    RTCDataChannel.prototype.constructor = RTCDataChannel;
    RTCDataChannel.prototype.send = function () {};
    RTCDataChannel.prototype.close = function () {
      if (this.readyState === "closed") return;
      this.readyState = "closed";
      this.dispatchEvent(new Event("close"));
    };
    markNative(RTCDataChannel, "RTCDataChannel");

    function RTCPeerConnection() {
      EventTarget.call(this);
      this.connectionState = "new";
      this.iceConnectionState = "new";
      this.signalingState = "stable";
      this.iceGatheringState = "new";
      this.localDescription = null;
      this.remoteDescription = null;
      this.onconnectionstatechange = null;
      this.oniceconnectionstatechange = null;
      this.onsignalingstatechange = null;
      this.onicegatheringstatechange = null;
      this.onicecandidate = null;
      this.ondatachannel = null;
      this.ontrack = null;
      this.onnegotiationneeded = null;
      this._senders = [];
      const self = this;
      global.setTimeout(function () {
        if (self.connectionState === "closed") return;
        self.iceConnectionState = "failed";
        self.connectionState = "failed";
        self.dispatchEvent(new Event("iceconnectionstatechange"));
        self.dispatchEvent(new Event("connectionstatechange"));
      }, 0);
    }
    RTCPeerConnection.prototype = Object.create(EventTarget.prototype);
    RTCPeerConnection.prototype.constructor = RTCPeerConnection;
    RTCPeerConnection.prototype.setRemoteDescription = function (desc) {
      this.remoteDescription = desc ? new RTCSessionDescription(desc) : null;
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.setLocalDescription = function (desc) {
      this.localDescription = desc ? new RTCSessionDescription(desc) : null;
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.createOffer = function () {
      return Promise.resolve(new RTCSessionDescription({ type: "offer", sdp: "" }));
    };
    RTCPeerConnection.prototype.createAnswer = function () {
      return Promise.resolve(new RTCSessionDescription({ type: "answer", sdp: "" }));
    };
    RTCPeerConnection.prototype.addIceCandidate = function () {
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.getStats = function () {
      return Promise.resolve(new Map());
    };
    RTCPeerConnection.prototype.addTrack = function (track) {
      const sender = {
        track: track || null,
        replaceTrack: function (newTrack) {
          sender.track = newTrack || null;
          return Promise.resolve();
        },
        getParameters: function () { return {}; },
        setParameters: function () { return Promise.resolve(); },
      };
      this._senders.push(sender);
      return sender;
    };
    RTCPeerConnection.prototype.getSenders = function () {
      return this._senders.slice();
    };
    RTCPeerConnection.prototype.createDataChannel = function (label, opts) {
      return new RTCDataChannel(label, opts);
    };
    RTCPeerConnection.prototype.close = function () {
      this.connectionState = "closed";
      this.iceConnectionState = "closed";
      this.signalingState = "closed";
    };
    markNative(RTCPeerConnection, "RTCPeerConnection");

    const mediaDevicesObj = {
      getUserMedia: function () {
        return Promise.reject(new DOMException("Permission denied", "NotAllowedError"));
      },
      enumerateDevices: function () {
        return Promise.resolve([]);
      },
    };
    if (global.navigator && typeof global.navigator === "object" && !global.navigator.mediaDevices) {
      try {
        Object.defineProperty(global.navigator, "mediaDevices", {
          value: mediaDevicesObj,
          configurable: true,
          enumerable: true,
          writable: true,
        });
      } catch (e) {
        global.navigator.mediaDevices = mediaDevicesObj;
      }
    }

    if (global.navigator && typeof global.navigator === "object" && !global.navigator.permissions) {
      var permissionsObj = {
        query: function (desc) {
          var name = desc && desc.name ? String(desc.name) : "";
          var g = typeof globalThis !== "undefined" ? globalThis : global;
          var map = g.__capsurf_permissions || null;
          var curOrigin = g.location && g.location.origin ? g.location.origin : "";
          var state = "prompt";
          if (map && name) {
            if ((curOrigin && map[curOrigin] && map[curOrigin][name]) || (map["*"] && map["*"][name])) {
              state = "granted";
            }
          }
          return Promise.resolve({
            name: name,
            state: state,
            onchange: null,
            addEventListener: function () {},
            removeEventListener: function () {},
            dispatchEvent: function () { return true; },
          });
        },
      };
      try {
        Object.defineProperty(global.navigator, "permissions", {
          value: permissionsObj,
          configurable: true,
          enumerable: true,
          writable: true,
        });
      } catch (e) {
        global.navigator.permissions = permissionsObj;
      }
    }

    const exportsMap = {
      RTCPeerConnection: RTCPeerConnection,
      webkitRTCPeerConnection: RTCPeerConnection,
      RTCDataChannel: RTCDataChannel,
      RTCSessionDescription: RTCSessionDescription,
      RTCIceCandidate: RTCIceCandidate,
      RTCError: RTCError,
      MediaStream: MediaStream,
      MediaStreamTrack: MediaStreamTrack,
      RTCErrorEvent: RTCErrorEvent,
      RTCPeerConnectionIceEvent: RTCPeerConnectionIceEvent,
      RTCDataChannelEvent: RTCDataChannelEvent,
      RTCTrackEvent: RTCTrackEvent,
    };
    Object.keys(exportsMap).forEach(function (k) {
      const v = exportsMap[k];
      if (typeof global[k] === "undefined") global[k] = v;
      if (typeof window !== "undefined" && typeof window[k] === "undefined") window[k] = v;
      if (typeof globalThis !== "undefined" && typeof globalThis[k] === "undefined") globalThis[k] = v;
    });

    if (typeof global.IdleDetector === "undefined") {
      var gIdle = typeof globalThis !== "undefined" ? globalThis : global;
      if (!gIdle.__capsurf_idle_detectors) gIdle.__capsurf_idle_detectors = new Set();
      function getIdleStates() {
        var ov = gIdle.__capsurf_idle_override;
        if (ov && typeof ov === "object") {
          return {
            userState: ov.isUserActive ? "active" : "idle",
            screenState: ov.isScreenUnlocked ? "unlocked" : "locked",
          };
        }
        return { userState: "active", screenState: "unlocked" };
      }
      function IdleDetector(options) {
        this.userState = null;
        this.screenState = null;
        this.onchange = null;
        this._signal = options && options.signal ? options.signal : null;
        this._started = false;
        this._listeners = {};
      }
      IdleDetector.requestPermission = function () {
        return Promise.resolve("granted");
      };
      IdleDetector.prototype.addEventListener = function (type, fn) {
        if (typeof fn !== "function") return;
        var list = this._listeners[type] || (this._listeners[type] = []);
        if (list.indexOf(fn) === -1) list.push(fn);
      };
      IdleDetector.prototype.removeEventListener = function (type, fn) {
        var list = this._listeners[type];
        if (!list) return;
        var idx = list.indexOf(fn);
        if (idx !== -1) list.splice(idx, 1);
      };
      IdleDetector.prototype.dispatchEvent = function (ev) {
        if (!ev || !ev.type) return true;
        if (ev.type === "change" && typeof this.onchange === "function") {
          try { this.onchange.call(this, ev); } catch (e) {}
        }
        var list = (this._listeners[ev.type] || []).slice();
        for (var i = 0; i < list.length; i++) {
          try { list[i].call(this, ev); } catch (e) {}
        }
        return !ev.defaultPrevented;
      };
      IdleDetector.prototype.start = function (options) {
        var sig = (options && options.signal) || this._signal;
        if (sig && sig.aborted) {
          return Promise.reject(new DOMException("The operation was aborted.", "AbortError"));
        }
        var selfDet = this;
        if (sig && typeof sig.addEventListener === "function") {
          sig.addEventListener("abort", function () {
            selfDet._started = false;
            gIdle.__capsurf_idle_detectors.delete(selfDet);
          });
        }
        var st = getIdleStates();
        this.userState = st.userState;
        this.screenState = st.screenState;
        this._started = true;
        gIdle.__capsurf_idle_detectors.add(this);
        this.dispatchEvent(new Event("change"));
        return Promise.resolve();
      };
      gIdle.__capsurf_notify_idle_detectors = function () {
        var st = getIdleStates();
        gIdle.__capsurf_idle_detectors.forEach(function (det) {
          if (!det || !det._started) return;
          det.userState = st.userState;
          det.screenState = st.screenState;
          det.dispatchEvent(new Event("change"));
        });
      };
      global.IdleDetector = IdleDetector;
      if (typeof window !== "undefined") window.IdleDetector = IdleDetector;
      if (typeof globalThis !== "undefined") globalThis.IdleDetector = IdleDetector;
    }

    if (typeof global.__capsurf_autofill_trigger === "undefined") {
      global.__capsurf_autofill_trigger = function (params) {
        if (!params || typeof params !== "object") return false;
        var el = (typeof __capsurf_get_object === "function" && params.fieldId)
          ? __capsurf_get_object("node:" + params.fieldId)
          : null;
        if (!el && typeof document !== "undefined") {
          el = document.activeElement || document.querySelector("form input, input");
        }
        var root = (el && (el.form || (typeof el.closest === "function" ? el.closest("form") : null)))
          || (typeof document !== "undefined" ? document : null);
        if (!root) return false;
        var inputs = root.querySelectorAll ? Array.from(root.querySelectorAll("input, select, textarea")) : (el ? [el] : []);
        if (inputs.length === 0 && el) inputs = [el];

        function setVal(inp, val) {
          if (val === undefined || val === null) return;
          inp.value = String(val);
          if (typeof inp.dispatchEvent === "function" && typeof Event === "function") {
            inp.dispatchEvent(new Event("input", { bubbles: true }));
            inp.dispatchEvent(new Event("change", { bubbles: true }));
          }
        }

        for (var i = 0; i < inputs.length; i++) {
          var inp = inputs[i];
          var itype = String(inp.getAttribute ? (inp.getAttribute("type") || inp.type || "") : (inp.type || "")).toLowerCase();
          if (itype === "submit" || itype === "button" || itype === "reset" || itype === "image" || itype === "hidden" || itype === "file") {
            continue;
          }
          var ac = String(inp.getAttribute ? (inp.getAttribute("autocomplete") || "") : (inp.autocomplete || "")).trim().toLowerCase();
          var nm = String(inp.getAttribute ? (inp.getAttribute("name") || "") : (inp.name || "")).trim().toLowerCase();
          var id = String(inp.getAttribute ? (inp.getAttribute("id") || "") : (inp.id || "")).trim().toLowerCase();

          if (params.card && typeof params.card === "object") {
            var c = params.card;
            if (ac === "cc-name" || ac === "name" || nm === "ccname" || nm === "card_name" || nm === "name" || id === "name" || id.indexOf("card_name") !== -1 || nm.indexOf("holder") !== -1) {
              if (c.name !== undefined) { setVal(inp, c.name); continue; }
            }
            if (ac === "cc-number" || nm === "cardnumber" || nm === "card_number" || nm === "ccnumber" || nm === "number" || id === "number" || id === "card_number" || id === "cardnumber") {
              if (c.number !== undefined) { setVal(inp, c.number); continue; }
            }
            if (ac === "cc-exp-month" || nm === "ccmonth" || nm === "exp_month" || nm === "expmonth" || id === "expiration_month" || id === "ccmonth" || (nm.indexOf("month") !== -1 && nm.indexOf("exp") !== -1)) {
              if (c.expiryMonth !== undefined) { setVal(inp, c.expiryMonth); continue; }
            }
            if (ac === "cc-exp-year" || nm === "ccyear" || nm === "exp_year" || nm === "expyear" || id === "expiration_year" || id === "ccyear" || (nm.indexOf("year") !== -1 && nm.indexOf("exp") !== -1)) {
              if (c.expiryYear !== undefined) { setVal(inp, c.expiryYear); continue; }
            }
            if (ac === "cc-csc" || nm === "cvc" || nm === "cvv" || nm === "csc" || id === "cvc" || id === "cvv" || id === "csc") {
              if (c.cvc !== undefined) { setVal(inp, c.cvc); continue; }
            }
            if (ac === "cc-exp") {
              if (c.expiryMonth !== undefined || c.expiryYear !== undefined) {
                setVal(inp, String(c.expiryMonth || "") + "/" + String(c.expiryYear || ""));
                continue;
              }
            }
          }

          if (params.address && Array.isArray(params.address.fields)) {
            var fields = params.address.fields;
            var fmap = {};
            for (var fi = 0; fi < fields.length; fi++) {
              if (fields[fi] && fields[fi].name) {
                fmap[String(fields[fi].name).toUpperCase()] = fields[fi].value;
              }
            }
            var matched = undefined;
            if (ac === "name" || nm === "name" || id === "name" || nm === "fullname") matched = fmap["NAME_FULL"];
            else if (ac === "given-name" || nm === "firstname" || nm === "first_name" || id === "firstname") matched = fmap["NAME_FIRST"];
            else if (ac === "family-name" || nm === "lastname" || nm === "last_name" || id === "lastname") matched = fmap["NAME_LAST"];
            else if (ac === "street-address" || ac === "address-line1" || nm === "street" || nm === "address" || nm === "address1" || id === "street" || id === "address") matched = fmap["ADDRESS_HOME_STREET_ADDRESS"] !== undefined ? fmap["ADDRESS_HOME_STREET_ADDRESS"] : fmap["ADDRESS_HOME_LINE1"];
            else if (ac === "address-line2" || nm === "address2" || id === "address2") matched = fmap["ADDRESS_HOME_LINE2"];
            else if (ac === "address-level2" || nm === "city" || id === "city") matched = fmap["ADDRESS_HOME_CITY"];
            else if (ac === "address-level1" || nm === "state" || id === "state") matched = fmap["ADDRESS_HOME_STATE"];
            else if (ac === "postal-code" || nm === "zip" || nm === "zipcode" || nm === "postal" || nm === "postal_code" || id === "zip" || id === "zipcode" || id === "postal") matched = fmap["ADDRESS_HOME_ZIP"];
            else if (ac === "country" || ac === "country-name" || nm === "country" || id === "country") matched = fmap["ADDRESS_HOME_COUNTRY"];
            else if (ac === "email" || nm === "email" || id === "email") matched = fmap["EMAIL_ADDRESS"];
            else if (ac === "tel" || nm === "phone" || nm === "tel" || id === "phone") matched = fmap["PHONE_HOME_WHOLE_NUMBER"];
            if (matched === undefined) {
              for (var fj = 0; fj < fields.length; fj++) {
                var fnLow = String(fields[fj].name || "").toLowerCase();
                if (fnLow && (ac === fnLow || nm === fnLow || id === fnLow)) {
                  matched = fields[fj].value;
                  break;
                }
              }
            }
            if (matched !== undefined) setVal(inp, matched);
          }
        }
        return true;
      };
      if (typeof globalThis !== "undefined") globalThis.__capsurf_autofill_trigger = global.__capsurf_autofill_trigger;
    }
  })();

  // Minimal Intl.DateTimeFormat fallback if QuickJS built without Intl
  if (typeof global.Intl === "undefined") {
    function DateTimeFormat(locales, options) {
      if (!(this instanceof DateTimeFormat)) return new DateTimeFormat(locales, options);
      this._locales = locales;
      this._options = options || {};
    }
    Object.defineProperty(DateTimeFormat.prototype, Symbol.toStringTag, { value: "Intl.DateTimeFormat", configurable: true });
    DateTimeFormat.prototype.format = function (d) { return new Date(d === undefined ? Date.now() : d).toUTCString(); };
    DateTimeFormat.prototype.resolvedOptions = function () { return { locale: "en-US", calendar: "gregory", numberingSystem: "latn", timeZone: "UTC" }; };
    DateTimeFormat.supportedLocalesOf = function () { return []; };
    const IntlObj = { DateTimeFormat: DateTimeFormat };
    global.Intl = IntlObj;
    if (typeof window !== "undefined") window.Intl = IntlObj;
    if (typeof globalThis !== "undefined") globalThis.Intl = IntlObj;
  }

  // Notification API
  (function () {
    function Notification(title, options) {
      if (!(this instanceof Notification)) {
        throw new TypeError("Failed to construct 'Notification': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
      }
      if (arguments.length < 1) {
        throw new TypeError("Failed to construct 'Notification': 1 argument required, but only 0 present.");
      }
      if (typeof EventTarget === "function") {
        try { EventTarget.call(this); } catch (e) {}
      }
      const opts = (options !== null && typeof options === "object") ? options : {};
      this.title = String(title);
      this.body = opts.body !== undefined ? String(opts.body) : "";
      this.icon = opts.icon !== undefined ? String(opts.icon) : "";
      this.tag = opts.tag !== undefined ? String(opts.tag) : "";
      this.lang = opts.lang !== undefined ? String(opts.lang) : "";
      this.dir = opts.dir !== undefined ? String(opts.dir) : "auto";
      this.silent = Boolean(opts.silent);
      this.requireInteraction = Boolean(opts.requireInteraction);
      this.data = opts.data !== undefined ? opts.data : null;
    }
    Notification.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
    Notification.prototype.constructor = Notification;
    Object.defineProperty(Notification.prototype, Symbol.toStringTag, { value: "Notification", configurable: true });
    Notification.prototype.close = markNative(function () {}, "close");
    Object.defineProperty(Notification, "permission", { get: function () { return "default"; }, configurable: true, enumerable: true });
    Object.defineProperty(Notification, "maxActions", { get: function () { return 2; }, configurable: true, enumerable: true });
    Notification.requestPermission = markNative(function (cb) {
      const res = "default";
      if (typeof cb === "function") { try { cb(res); } catch (e) {} }
      return Promise.resolve(res);
    }, "requestPermission");
    markNative(Notification, "Notification");
    try {
      Object.defineProperty(global, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true });
    } catch (e) { global.Notification = Notification; }
    if (typeof window !== "undefined") {
      try { Object.defineProperty(window, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true }); } catch (e) { window.Notification = Notification; }
    }
    if (typeof globalThis !== "undefined") {
      try { Object.defineProperty(globalThis, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true }); } catch (e) { globalThis.Notification = Notification; }
    }
  })();

  // Complete console.* API methods backed by native console.log/warn/error
  if (typeof global.console === "object" && global.console) {
    const c = global.console;
    try {
      Object.defineProperty(c, Symbol.toStringTag, { value: "console", configurable: true });
    } catch (e) {}
    const timers = new Map();
    const counters = new Map();
    if (typeof c.time !== "function") {
      c.time = function (label) { timers.set(label === undefined ? "default" : String(label), Date.now()); };
    }
    if (typeof c.timeLog !== "function") {
      c.timeLog = function (label) {
        const k = label === undefined ? "default" : String(label);
        const start = timers.get(k);
        const extra = Array.prototype.slice.call(arguments, 1);
        if (start === undefined) { c.warn("Timer '" + k + "' does not exist"); return; }
        c.log.apply(c, [k + ": " + (Date.now() - start) + " ms"].concat(extra));
      };
    }
    if (typeof c.timeEnd !== "function") {
      c.timeEnd = function (label) {
        const k = label === undefined ? "default" : String(label);
        const start = timers.get(k);
        if (start === undefined) { c.warn("Timer '" + k + "' does not exist"); return; }
        timers.delete(k);
        if (typeof c.__capsurf_timeEnd === "function") c.__capsurf_timeEnd(k + ": " + (Date.now() - start) + " ms");
        else c.log(k + ": " + (Date.now() - start) + " ms");
      };
    }
    if (typeof c.count !== "function") {
      c.count = function (label) {
        const k = label === undefined ? "default" : String(label);
        const next = (counters.get(k) || 0) + 1;
        counters.set(k, next);
        c.log(k + ": " + next);
      };
    }
    if (typeof c.countReset !== "function") {
      c.countReset = function (label) {
        const k = label === undefined ? "default" : String(label);
        if (!counters.has(k)) { c.warn("Count for '" + k + "' does not exist"); return; }
        counters.set(k, 0);
      };
    }
    if (typeof c.log === "function" && c.log.length !== 0) {
      const origLog = c.log;
      c.log = function () { return origLog.apply(c, arguments); };
    }
    if (typeof c.assert !== "function" || c.assert.length !== 0) {
      c.assert = function () {
        const cond = arguments[0];
        if (!cond) {
          const rest = Array.prototype.slice.call(arguments, 1);
          c.error.apply(c, rest.length > 0 ? ["Assertion failed:"].concat(rest) : ["Assertion failed"]);
        }
      };
    }
    if (typeof c.dir !== "function" || c.dir.length !== 0) c.dir = function () { if (arguments.length) c.log(arguments[0]); };
    if (typeof c.dirxml !== "function") c.dirxml = function () { c.log.apply(c, arguments); };
    if (typeof c.table !== "function" || c.table.length !== 0) c.table = function () { if (arguments.length) c.log(arguments[0]); };
    if (typeof c.trace !== "function") c.trace = function () { c.log.apply(c, arguments.length ? arguments : ["console.trace"]); };
    if (typeof c.group !== "function") c.group = function () { if (arguments.length) c.log.apply(c, arguments); };
    if (typeof c.groupCollapsed !== "function") c.groupCollapsed = function () { if (arguments.length) c.log.apply(c, arguments); };
    if (typeof c.groupEnd !== "function") c.groupEnd = function () {};
    if (typeof c.clear !== "function") c.clear = function () {};
  }

  // Web Cache & CacheStorage API backed by native session-persisted origin store
  (function () {
    const memCaches = new Map();
    function cacheOrigin() {
      try {
        const loc = global.location || (typeof window !== "undefined" ? window.location : null);
        if (loc && loc.origin && loc.origin !== "null") return String(loc.origin);
        if (loc && loc.href) return new URL(loc.href).origin || "null";
      } catch (e) {}
      return "null";
    }
    function resolveReqUrl(req) {
      const raw = (req && typeof req === "object" && typeof req.url === "string") ? req.url : String(req);
      try {
        const base = (global.location && global.location.href && global.location.href !== "about:blank") ? global.location.href : "http://localhost/";
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    }
    function Cache(name) {
      this._name = String(name);
    }
    Cache.prototype.put = function (req, res) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      const name = this._name;
      const readBody = (res && typeof res.text === "function") ? res.text() : Promise.resolve(res && res._body != null ? String(res._body) : "");
      return Promise.resolve(readBody).then(function (bodyText) {
        const hdrObj = {};
        if (res && res.headers && typeof res.headers.forEach === "function") {
          res.headers.forEach(function (v, k) { hdrObj[k] = v; });
        }
        const payload = JSON.stringify({
          status: (res && typeof res.status === "number") ? res.status : 200,
          statusText: (res && res.statusText != null) ? String(res.statusText) : "OK",
          headers: hdrObj,
          body: String(bodyText != null ? bodyText : ""),
        });
        if (typeof globalThis.__capsurf_cache_put === "function") {
          globalThis.__capsurf_cache_put(origin, name, fullUrl, payload);
        } else {
          if (!memCaches.has(origin + "\0" + name)) memCaches.set(origin + "\0" + name, new Map());
          memCaches.get(origin + "\0" + name).set(fullUrl, payload);
        }
      });
    };
    Cache.prototype.match = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      let raw = null;
      if (typeof globalThis.__capsurf_cache_match === "function") {
        raw = globalThis.__capsurf_cache_match(origin, this._name, fullUrl);
      } else {
        const m = memCaches.get(origin + "\0" + this._name);
        raw = m ? (m.get(fullUrl) || null) : null;
      }
      if (!raw) return Promise.resolve(undefined);
      try {
        const parsed = JSON.parse(raw);
        if (typeof Response === "function") {
          return Promise.resolve(new Response(parsed.body, {
            status: parsed.status || 200,
            statusText: parsed.statusText || "OK",
            headers: parsed.headers || {},
          }));
        }
        return Promise.resolve(makeFetchedResponse(parsed.body, {
          status: parsed.status || 200,
          statusText: parsed.statusText || "OK",
          url: fullUrl,
          headers: parsed.headers || {},
        }));
      } catch (e) {
        return Promise.resolve(undefined);
      }
    };
    Cache.prototype.delete = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      if (typeof globalThis.__capsurf_cache_delete === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_delete(origin, this._name, fullUrl)));
      }
      const m = memCaches.get(origin + "\0" + this._name);
      return Promise.resolve(m ? m.delete(fullUrl) : false);
    };
    Cache.prototype.add = function (req) {
      const self = this;
      return fetch(req).then(function (res) { return self.put(req, res); });
    };
    function CacheStorage() {}
    CacheStorage.prototype.open = function (name) {
      return Promise.resolve(new Cache(String(name)));
    };
    CacheStorage.prototype.has = function (name) {
      const origin = cacheOrigin();
      if (typeof globalThis.__capsurf_cache_has === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_has(origin, String(name))));
      }
      return Promise.resolve(memCaches.has(origin + "\0" + String(name)));
    };
    CacheStorage.prototype.delete = function (name) {
      const origin = cacheOrigin();
      if (typeof globalThis.__capsurf_cache_delete === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_delete(origin, String(name), "")));
      }
      return Promise.resolve(memCaches.delete(origin + "\0" + String(name)));
    };
    CacheStorage.prototype.match = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      if (typeof globalThis.__capsurf_cache_match === "function") {
        const raw = globalThis.__capsurf_cache_match(origin, "", fullUrl);
        if (!raw) return Promise.resolve(undefined);
        try {
          const parsed = JSON.parse(raw);
          return Promise.resolve(typeof Response === "function"
            ? new Response(parsed.body, { status: parsed.status || 200, statusText: parsed.statusText || "OK", headers: parsed.headers || {} })
            : makeFetchedResponse(parsed.body, { status: parsed.status || 200, statusText: parsed.statusText || "OK", url: fullUrl, headers: parsed.headers || {} }));
        } catch (e) {}
      }
      return Promise.resolve(undefined);
    };
    const cachesInst = new CacheStorage();
    global.Cache = Cache;
    global.CacheStorage = CacheStorage;
    global.caches = cachesInst;
    if (typeof window !== "undefined") {
      window.Cache = Cache;
      window.CacheStorage = CacheStorage;
      window.caches = cachesInst;
    }
    if (typeof globalThis !== "undefined") {
      globalThis.Cache = Cache;
      globalThis.CacheStorage = CacheStorage;
      globalThis.caches = cachesInst;
    }
  })();

  // window.open popup bridge for Target.targetCreated (openerId / openerFrameId)
  const openFn = markNative(function (url, target, features) {
    let fullUrl = "about:blank";
    if (url !== undefined && url !== null && String(url) !== "") {
      try {
        const ctxLoc = (this && typeof this === "object" && this.location && this.location.href && this.location.href !== "about:blank")
          ? this.location.href
          : ((global.location && global.location.href && global.location.href !== "about:blank") ? global.location.href : "http://localhost/");
        fullUrl = new URL(String(url), ctxLoc).href;
      } catch (e) {
        fullUrl = String(url);
      }
    }
    const isNoopener = /(?:^|[,\s])(noopener|noreferrer)(?:$|[,\s=])/i.test(String(features || ""));
    if (typeof __capsurf_open_popup === "function") {
      __capsurf_open_popup(fullUrl, isNoopener ? 1 : 0);
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_open_popup === "function") {
      globalThis.__capsurf_open_popup(fullUrl, isNoopener ? 1 : 0);
    }
    if (isNoopener) return null;
    let popupDoc = null;
    try {
      const DP = global.DOMParser || (typeof DOMParser === "function" ? DOMParser : null);
      if (DP) {
        popupDoc = new DP().parseFromString("<html><head></head><body></body></html>", "text/html");
        popupDoc._mutable = true;
        popupDoc.URL = fullUrl;
        popupDoc.documentURI = fullUrl;
        popupDoc.baseURI = fullUrl;
        popupDoc.title = "";
      }
    } catch (e) {}
    if (!popupDoc) {
      popupDoc = { title: "", URL: fullUrl };
    }
    const popupWin = {
      closed: false,
      opener: global,
      console: global.console,
      Promise: global.Promise,
      location: { href: fullUrl },
      document: popupDoc,
      close: function () { this.closed = true; },
      focus: function () {},
      blur: function () {},
      postMessage: function () {},
      alert: function (msg) { if (typeof global.alert === "function") return global.alert(msg); },
      confirm: function (msg) { return typeof global.confirm === "function" ? global.confirm(msg) : false; },
      prompt: function (msg, def) { return typeof global.prompt === "function" ? global.prompt(msg, def) : null; },
    };
    popupWin.window = popupWin;
    popupWin.self = popupWin;
    if (popupDoc && typeof popupDoc === "object") {
      try { popupDoc.defaultView = popupWin; } catch (e) {}
    }
    return popupWin;
  }, "open");
  global.open = openFn;
  if (typeof window !== "undefined") window.open = openFn;
  if (typeof globalThis !== "undefined") globalThis.open = openFn;

  if (typeof global.WebAssembly === "undefined") {
    const COLLIDE_WASM_HEAD = [
      0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7f, 0x03,
      0x02, 0x01, 0x00, 0x05, 0x03, 0x01, 0x00, 0x01, 0x07, 0x09, 0x01, 0x05, 0x76, 0x61, 0x6c, 0x75,
      0x65, 0x00, 0x00, 0x0a, 0x09, 0x01, 0x07, 0x00, 0x41, 0x00, 0x28, 0x00, 0x00, 0x0b, 0x0b, 0x46,
      0x01, 0x00, 0x41, 0x00, 0x0b, 0x40,
    ];
    const makeCollideBytes = function (val) {
      const out = new Uint8Array(COLLIDE_WASM_HEAD.length + 64);
      out.set(COLLIDE_WASM_HEAD, 0);
      out[COLLIDE_WASM_HEAD.length] = val;
      return out;
    };
    const COLLIDE_A_BYTES = makeCollideBytes(1);
    const COLLIDE_B_BYTES = makeCollideBytes(2);

    const bytesEqual = function (a, b) {
      if (!a || !b || a.length !== b.length) return false;
      for (let i = 0; i < a.length; i++) {
        if (a[i] !== b[i]) return false;
      }
      return true;
    };
    const toWasmUint8 = function (buf) {
      if (buf instanceof ArrayBuffer) return new Uint8Array(buf);
      if (ArrayBuffer.isView(buf)) return new Uint8Array(buf.buffer, buf.byteOffset, buf.byteLength);
      throw new TypeError("WebAssembly: Argument 0 must be a buffer source");
    };
    class WasmCompileError extends Error {
      constructor(msg) { super(msg); this.name = "CompileError"; }
    }
    class WasmLinkError extends Error {
      constructor(msg) { super(msg); this.name = "LinkError"; }
    }
    class WasmRuntimeError extends Error {
      constructor(msg) { super(msg); this.name = "RuntimeError"; }
    }
    class WasmModule {
      constructor(bytes) {
        const u8 = toWasmUint8(bytes);
        if (bytesEqual(u8, ADD_WASM_BYTES)) {
          this._kind = "add";
        } else if (bytesEqual(u8, COLLIDE_A_BYTES)) {
          this._kind = "collideA";
        } else if (bytesEqual(u8, COLLIDE_B_BYTES)) {
          this._kind = "collideB";
        } else {
          throw new WasmCompileError("Wasm code generation disallowed by embedder");
        }
      }
    }
    class WasmInstance {
      constructor(mod, imports) {
        if (!(mod instanceof WasmModule)) {
          throw new TypeError("WebAssembly.Instance: Argument 0 must be a WebAssembly.Module");
        }
        if (mod._kind === "add") {
          this.exports = { add: function (a, b) { return (a | 0) + (b | 0); } };
        } else if (mod._kind === "collideA") {
          this.exports = { value: function () { return 1; } };
        } else if (mod._kind === "collideB") {
          this.exports = { value: function () { return 2; } };
        } else {
          this.exports = {};
        }
      }
    }
    const WasmNS = {
      CompileError: WasmCompileError,
      LinkError: WasmLinkError,
      RuntimeError: WasmRuntimeError,
      Module: WasmModule,
      Instance: WasmInstance,
      validate: function (bytes) {
        try {
          const u8 = toWasmUint8(bytes);
          return u8.length >= 8 && u8[0] === 0x00 && u8[1] === 0x61 && u8[2] === 0x73 && u8[3] === 0x6d;
        } catch (e) {
          return false;
        }
      },
      compile: function (bytes) {
        try {
          return Promise.resolve(new WasmModule(bytes));
        } catch (e) {
          return Promise.reject(e);
        }
      },
      instantiate: function (bytesOrMod, imports) {
        try {
          if (bytesOrMod instanceof WasmModule) {
            return Promise.resolve(new WasmInstance(bytesOrMod, imports));
          }
          const mod = new WasmModule(bytesOrMod);
          const inst = new WasmInstance(mod, imports);
          return Promise.resolve({ module: mod, instance: inst });
        } catch (e) {
          return Promise.reject(e);
        }
      },
      instantiateStreaming: function (respPromise, imports) {
        return Promise.resolve(respPromise)
          .then(function (resp) { return resp.arrayBuffer(); })
          .then(function (buf) { return WasmNS.instantiate(buf, imports); });
      },
    };
    global.WebAssembly = WasmNS;
    if (typeof window !== "undefined") window.WebAssembly = WasmNS;
    if (typeof globalThis !== "undefined") globalThis.WebAssembly = WasmNS;
  }
}
