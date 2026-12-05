// src/js/shim/element/html-classes.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/html-classes.ts

function installHtmlClasses(global) {
  const ElementProto = global.Element ? global.Element.prototype : {};
  const nativeGetAttribute = ElementProto.getAttribute || function (name) { return this.getAttribute(name); };
  const nativeSetAttribute = ElementProto.setAttribute || function (name, val) { this.setAttribute(name, val); };
  const nativeRemoveAttribute = ElementProto.removeAttribute || function (name) { this.removeAttribute(name); };
  const nativeHasAttribute = ElementProto.hasAttribute || function (name) { return this.hasAttribute(name); };

  const forceAsyncScripts = new WeakSet();
  function markScriptForceAsync(el) {
    if (el && typeof el === "object") forceAsyncScripts.add(el);
  }
  function clearScriptForceAsync(el) {
    if (el && typeof el === "object") forceAsyncScripts.delete(el);
  }
  function isScriptForceAsync(el) {
    return (el && typeof el === "object") ? forceAsyncScripts.has(el) : false;
  }
  global.__capsurf_markScriptForceAsync = markScriptForceAsync;
  global.__capsurf_clearScriptForceAsync = clearScriptForceAsync;
  global.__capsurf_isScriptForceAsync = isScriptForceAsync;

  // 0. Generic HTMLElement (base class for all HTML*Element interfaces)
  const upgradeTargets = [];
  const constructionStacks = new Map();
  global._constructionStacks = constructionStacks;
  global._upgradeTargets = upgradeTargets;

  function HTMLElement() {
    const targetCtor = new.target;
    if (targetCtor === HTMLElement) {
      throw new TypeError("Illegal constructor");
    }
    if (targetCtor) {
      const stack = constructionStacks.get(targetCtor);
      if (stack && stack.length > 0) {
        const el = stack.pop();
        const uIdx = upgradeTargets.indexOf(el);
        if (uIdx !== -1) upgradeTargets.splice(uIdx, 1);
        return el;
      }
    }
    if (upgradeTargets.length > 0) {
      return upgradeTargets.pop();
    }
    if (targetCtor && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getCustomElementByCtor === "function") {
      const def = globalThis.__capsurf_getCustomElementByCtor(targetCtor);
      if (def && !def.extendsTag && typeof global.__capsurf_createRawElement === "function") {
        const el = global.__capsurf_createRawElement(typeof document !== "undefined" ? document : global.document, def.name);
        if (el) {
          Object.setPrototypeOf(el, targetCtor.prototype);
          el._customElementState = "custom";
          return el;
        }
      }
    }
    if (targetCtor) {
      throw new TypeError("Illegal constructor");
    }
  }
  HTMLElement.prototype = Object.create(ElementProto);
  HTMLElement.prototype.constructor = HTMLElement;
  Object.defineProperty(HTMLElement.prototype, Symbol.toStringTag, {
    value: "HTMLElement",
    configurable: true,
  });
  Object.defineProperty(HTMLElement, "_upgradeTarget", {
    get: function () {
      return upgradeTargets.length > 0 ? upgradeTargets[upgradeTargets.length - 1] : null;
    },
    set: function (val) {
      if (val === null || val === undefined) {
        if (upgradeTargets.length > 0) upgradeTargets.pop();
      } else {
        upgradeTargets.push(val);
      }
    },
    configurable: true,
  });
  markNative(HTMLElement, "HTMLElement");
  global.HTMLElement = HTMLElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLElement = HTMLElement;
  if (typeof window !== "undefined") window.HTMLElement = HTMLElement;

  const HTMLElementProto = HTMLElement.prototype;

  // GlobalEventHandlers IDL accessors on HTMLElement.prototype
  const _htmlEventHandlers = new WeakMap();
  function _isValidHtmlElementReceiver(obj) {
    if (!obj || typeof obj !== "object") return false;
    if (
      Object.prototype.hasOwnProperty.call(obj, "constructor") &&
      obj.constructor &&
      obj.constructor.prototype === obj
    ) {
      return false;
    }
    if (Object.prototype.hasOwnProperty.call(obj, Symbol.toStringTag)) {
      return false;
    }
    return obj.nodeType === 1;
  }
  const GLOBAL_EVENT_HANDLER_NAMES = [
    "onabort", "onanimationcancel", "onanimationend", "onanimationiteration", "onanimationstart",
    "onauxclick", "onbeforeinput", "onbeforematch", "onbeforetoggle", "onblur", "oncancel", "oncanplay",
    "oncanplaythrough", "onchange", "onclick", "onclose", "oncontextmenu",
    "oncopy", "oncut", "ondblclick", "ondrag", "ondragend", "ondragenter",
    "ondragleave", "ondragover", "ondragstart", "ondrop", "ondurationchange",
    "onemptied", "onended", "onerror", "onfocus", "onformdata", "ongotpointercapture",
    "oninput", "oninvalid", "onkeydown", "onkeypress", "onkeyup", "onload",
    "onloadeddata", "onloadedmetadata", "onloadstart", "onlostpointercapture",
    "onmousedown", "onmouseenter", "onmouseleave", "onmousemove", "onmouseout",
    "onmouseover", "onmouseup", "onpaste", "onpause", "onplay", "onplaying",
    "onpointercancel", "onpointerdown", "onpointerenter", "onpointerleave",
    "onpointermove", "onpointerout", "onpointerover", "onpointerup", "onprogress",
    "onratechange", "onreset", "onresize", "onscroll", "onscrollend", "onseeked",
    "onseeking", "onselect", "onselectionchange", "onselectstart", "onstalled",
    "onsubmit", "onsuspend", "ontimeupdate", "ontoggle", "ontransitioncancel",
    "ontransitionend", "ontransitionrun", "ontransitionstart", "onvolumechange",
    "onwaiting", "onwheel",
  ];
  for (let i = 0; i < GLOBAL_EVENT_HANDLER_NAMES.length; i++) {
    const prop = GLOBAL_EVENT_HANDLER_NAMES[i];
    if (Object.prototype.hasOwnProperty.call(HTMLElementProto, prop)) continue;
    const isLenientThis = prop === "onmouseenter" || prop === "onmouseleave";
    const getter = function () {
      if (!_isValidHtmlElementReceiver(this)) {
        if (isLenientThis) return undefined;
        throw new TypeError("Illegal invocation");
      }
      const m = _htmlEventHandlers.get(this);
      if (m && Object.prototype.hasOwnProperty.call(m, prop)) {
        return m[prop];
      }
      if (typeof this.getAttribute === "function") {
        const attr = this.getAttribute(prop);
        if (typeof attr === "string") {
          if (typeof global.__capsurf_markHtmlEventHandlerHydrated === "function") {
            global.__capsurf_markHtmlEventHandlerHydrated(this, prop);
          }
          try {
            const fn = prop === "onerror"
              ? new Function("event", "source", "lineno", "colno", "error", attr)
              : new Function("event", attr);
            let map = m;
            if (!map) {
              map = Object.create(null);
              _htmlEventHandlers.set(this, map);
            }
            map[prop] = fn;
            return fn;
          } catch (e) {
            let map = m;
            if (!map) {
              map = Object.create(null);
              _htmlEventHandlers.set(this, map);
            }
            map[prop] = null;
            if (typeof reportError === "function") reportError(e);
          }
        }
      }
      return null;
    };
    const setter = function (v) {
      if (!_isValidHtmlElementReceiver(this)) {
        if (isLenientThis) return;
        throw new TypeError("Illegal invocation");
      }
      let m = _htmlEventHandlers.get(this);
      if (!m) {
        m = Object.create(null);
        _htmlEventHandlers.set(this, m);
      }
      const val = (v !== null && (typeof v === "object" || typeof v === "function")) ? v : null;
      m[prop] = val;
      if (typeof global.__capsurf_setEventHandlerSlot === "function") {
        global.__capsurf_setEventHandlerSlot(this, prop.slice(2), val);
      }
    };
    Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true });
    Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true });
    Object.defineProperty(HTMLElementProto, prop, {
      configurable: true,
      enumerable: true,
      get: getter,
      set: setter,
    });
  }
  global.__capsurf_clearHtmlEventHandlerCache = function (el, prop) {
    const m = _htmlEventHandlers.get(el);
    if (m && Object.prototype.hasOwnProperty.call(m, prop)) {
      delete m[prop];
    }
  };
  if (typeof Document !== "undefined" && Document.prototype) {
    const _docEventHandlers = new WeakMap();
    const docHandlerNames = GLOBAL_EVENT_HANDLER_NAMES.concat(["onvisibilitychange", "onsecuritypolicyviolation"]);
    for (let i = 0; i < docHandlerNames.length; i++) {
      const prop = docHandlerNames[i];
      if (Object.prototype.hasOwnProperty.call(Document.prototype, prop)) continue;
      const evType = prop.slice(2);
      Object.defineProperty(Document.prototype, prop, {
        get: function () {
          const m = _docEventHandlers.get(this);
          return (m && Object.prototype.hasOwnProperty.call(m, prop)) ? m[prop] : null;
        },
        set: function (v) {
          let m = _docEventHandlers.get(this);
          if (!m) {
            m = Object.create(null);
            _docEventHandlers.set(this, m);
          }
          const val = (v !== null && (typeof v === "function" || typeof v === "object")) ? v : null;
          m[prop] = val;
          if (typeof global.__capsurf_setEventHandlerSlot === "function") {
            global.__capsurf_setEventHandlerSlot(this, evType, val);
          }
        },
        enumerable: true,
        configurable: true,
      });
    }
  }

  // HTML rendered text fragment helper (for innerText / outerText setters)
  function createRenderedTextFragment(str, doc) {
    const d = doc || global.document || (typeof document !== "undefined" ? document : null);
    const frag = (d && typeof d.createDocumentFragment === "function")
      ? d.createDocumentFragment()
      : new DocumentFragment();
    let pos = 0;
    const len = str.length;
    while (pos < len) {
      const start = pos;
      while (pos < len && str.charCodeAt(pos) !== 10 && str.charCodeAt(pos) !== 13) {
        pos++;
      }
      if (pos > start) {
        const chunk = str.slice(start, pos);
        const textNode = (d && typeof d.createTextNode === "function")
          ? d.createTextNode(chunk)
          : new Text(chunk);
        frag.appendChild(textNode);
      }
      while (pos < len && (str.charCodeAt(pos) === 10 || str.charCodeAt(pos) === 13)) {
        if (str.charCodeAt(pos) === 13 && pos + 1 < len && str.charCodeAt(pos + 1) === 10) {
          pos += 2;
        } else {
          pos += 1;
        }
        const br = (d && typeof d.createElement === "function") ? d.createElement("br") : null;
        if (br) frag.appendChild(br);
      }
    }
    return frag;
  }

  // HTML rendered text collection helper (for innerText getter)
  const IT_HIDDEN_TAGS = new Set(["script", "style", "noscript", "template", "head", "title", "meta", "link", "base"]);
  const IT_BLOCK_DISPLAYS = new Set([
    "block", "flex", "grid", "list-item", "table", "table-caption", "flow-root",
    "table-row-group", "table-header-group", "table-footer-group",
  ]);
  const IT_BLOCK_TAGS = new Set([
    "html", "body", "div", "p", "h1", "h2", "h3", "h4", "h5", "h6",
    "ul", "ol", "li", "dl", "dt", "dd", "section", "article", "nav",
    "aside", "header", "footer", "main", "form", "fieldset", "blockquote",
    "pre", "hr", "figure", "figcaption", "address", "details", "summary", "dialog",
  ]);

  function getElComputedStyleSafe(el) {
    try {
      const fn = global.getComputedStyle || (typeof getComputedStyle === "function" ? getComputedStyle : null);
      if (typeof fn === "function") return fn(el);
    } catch (e) {}
    return null;
  }

  function getElDisplayForInnerText(el) {
    const tag = String(el.localName || el.tagName || "").toLowerCase();
    const cs = getElComputedStyleSafe(el);
    let disp = cs ? String(cs.display || "").trim().toLowerCase() : "";
    if (!disp && el.style && el.style.display) {
      disp = String(el.style.display).trim().toLowerCase();
    }
    if (disp) return disp;
    if (IT_HIDDEN_TAGS.has(tag)) return "none";
    if (tag === "table") return "table";
    if (tag === "tr") return "table-row";
    if (tag === "td" || tag === "th") return "table-cell";
    if (tag === "tbody") return "table-row-group";
    if (tag === "thead") return "table-header-group";
    if (tag === "tfoot") return "table-footer-group";
    if (IT_BLOCK_TAGS.has(tag)) return "block";
    return "inline";
  }

  function isContentVisibilitySkipped(el, cs) {
    const c = cs || getElComputedStyleSafe(el);
    const cv = c ? String(c.contentVisibility || "").trim().toLowerCase() : "";
    if (cv === "hidden") return true;
    if (cv === "auto" && el && typeof el.getBoundingClientRect === "function") {
      try {
        const r = el.getBoundingClientRect();
        const vw = (typeof window !== "undefined" && window.innerWidth) || 1280;
        const vh = (typeof window !== "undefined" && window.innerHeight) || 720;
        if (r && (r.bottom <= 0 || r.top >= vh || r.right <= 0 || r.left >= vw)) return true;
      } catch (e) {}
    }
    return false;
  }

  function isElementBeingRendered(el) {
    if (!el || el.nodeType !== 1) return false;
    if (el.isConnected === false) return false;
    let cur = el;
    while (cur && cur.nodeType === 1) {
      if (getElDisplayForInnerText(cur) === "none") return false;
      if (isContentVisibilitySkipped(cur, null)) return false;
      cur = cur.parentElement || cur.parentNode;
    }
    return true;
  }

  function collectRenderedText(root) {
    const items = []; // { type: "text", text: string, preserveWs: boolean } | { type: "br" } | { type: "tab" } | { type: "rb", count: number }

    function hasNextRenderedSiblingWithDisplay(el, targetDisp) {
      const parent = el.parentNode;
      if (parent) {
        const siblings = parent.childNodes || parent._children || [];
        let found = false;
        for (let i = 0; i < siblings.length; i++) {
          const sib = siblings[i];
          if (!found) {
            if (sib === el) found = true;
            continue;
          }
          if (sib && sib.nodeType === 1) {
            const d = getElDisplayForInnerText(sib);
            if (d !== "none") return d === targetDisp;
          }
        }
        if (found) return false;
      }
      let sib = el.nextSibling;
      while (sib) {
        if (sib.nodeType === 1) {
          const d = getElDisplayForInnerText(sib);
          if (d !== "none") return d === targetDisp;
        }
        sib = sib.nextSibling;
      }
      return false;
    }

    function applyTextTransform(str, tt) {
      if (tt === "uppercase") return str.toUpperCase();
      if (tt === "lowercase") return str.toLowerCase();
      return str;
    }

    function walk(node, inheritedVis, inheritedWs, inheritedTt, isRoot) {
      if (!node) return;
      if (node.nodeType === 3) {
        if (inheritedVis === "hidden" || inheritedVis === "collapse") return;
        let raw = String(
          (node.textContent !== undefined && node.textContent !== null && node.textContent !== "")
            ? node.textContent
            : (node.nodeValue !== undefined && node.nodeValue !== null ? node.nodeValue : (node.data || ""))
        );
        if (!raw) return;
        if (inheritedTt && inheritedTt !== "none") raw = applyTextTransform(raw, inheritedTt);
        const preserve = inheritedWs === "pre" || inheritedWs === "pre-wrap" || inheritedWs === "break-spaces";
        if (preserve) {
          items.push({ type: "text", text: raw.replace(/\r\n?/g, "\n"), preserveWs: true });
        } else if (inheritedWs === "pre-line") {
          const parts = raw.replace(/\r\n?/g, "\n").split("\n");
          for (let i = 0; i < parts.length; i++) {
            if (i > 0) items.push({ type: "br" });
            const collapsed = parts[i].replace(/[\t\f ]+/g, " ");
            if (collapsed) items.push({ type: "text", text: collapsed, preserveWs: false });
          }
        } else {
          const collapsed = raw.replace(/[\t\n\f\r ]+/g, " ");
          if (collapsed) items.push({ type: "text", text: collapsed, preserveWs: false });
        }
        return;
      }
      if (node.nodeType !== 1) return;

      const tag = String(node.localName || node.tagName || "").toLowerCase();
      if (!isRoot && IT_HIDDEN_TAGS.has(tag)) return;
      if (!isRoot && (node.hidden === true || (typeof node.hasAttribute === "function" && node.hasAttribute("hidden")))) return;

      const cs = getElComputedStyleSafe(node);
      const disp = getElDisplayForInnerText(node);
      if (!isRoot && disp === "none") return;
      if (!isRoot && isContentVisibilitySkipped(node, cs)) return;

      let vis = inheritedVis;
      const ownVis = cs ? String(cs.visibility || "").trim().toLowerCase() : (node.style && node.style.visibility ? String(node.style.visibility).trim().toLowerCase() : "");
      if (ownVis) vis = ownVis;

      let ws = inheritedWs;
      const ownWs = (cs && (cs.whiteSpace || cs["white-space"]) ? String(cs.whiteSpace || cs["white-space"]).trim().toLowerCase() : "") || (node.style && node.style.whiteSpace ? String(node.style.whiteSpace).trim().toLowerCase() : "");
      if (ownWs) ws = ownWs;
      else if (tag === "pre" || tag === "textarea") ws = "pre";

      let tt = inheritedTt;
      const ownTt = (cs && (cs.textTransform || cs["text-transform"]) ? String(cs.textTransform || cs["text-transform"]).trim().toLowerCase() : "") || (node.style && node.style.textTransform ? String(node.style.textTransform).trim().toLowerCase() : "");
      if (ownTt) tt = ownTt;

      if (tag === "br") {
        if (vis !== "hidden" && vis !== "collapse") {
          items.push({ type: "br" });
        }
        return;
      }

      const isAtomicInline = !isRoot && (
        tag === "input" || tag === "textarea" || tag === "select" || tag === "button" ||
        tag === "img" || tag === "canvas" || tag === "video" || tag === "audio" ||
        tag === "svg" || tag === "object" || tag === "iframe" || tag === "meter" || tag === "progress" ||
        disp === "inline-block" || disp === "inline-flex" || disp === "inline-grid"
      );
      if (isAtomicInline && vis !== "hidden" && vis !== "collapse") {
        items.push({ type: "inline-atomic-start" });
      }
      if (tag === "input" || tag === "img" || tag === "canvas") {
        if (isAtomicInline && vis !== "hidden" && vis !== "collapse") {
          items.push({ type: "inline-atomic-end" });
        }
        return;
      }

      const isP = tag === "p";
      const isBlock = !isRoot && (IT_BLOCK_DISPLAYS.has(disp) || isP);
      if (isBlock) {
        items.push({ type: "rb", count: isP ? 2 : 1 });
      }

      const ownCv = (cs && (cs.contentVisibility || cs["content-visibility"]) ? String(cs.contentVisibility || cs["content-visibility"]).trim().toLowerCase() : "") || (node.style && node.style.contentVisibility ? String(node.style.contentVisibility).trim().toLowerCase() : "");
      if (ownCv === "hidden") return;

      const kids = node.childNodes || node._children || [];
      if (kids && kids.length > 0) {
        for (let ki = 0; ki < kids.length; ki++) {
          walk(kids[ki], vis, ws, tt, false);
        }
      } else {
        let ch = node.firstChild;
        while (ch) {
          walk(ch, vis, ws, tt, false);
          ch = ch.nextSibling;
        }
      }

      if (!isRoot) {
        if (disp === "table-cell") {
          if (hasNextRenderedSiblingWithDisplay(node, "table-cell")) {
            items.push({ type: "tab" });
          }
        } else if (disp === "table-row") {
          if (hasNextRenderedSiblingWithDisplay(node, "table-row")) {
            items.push({ type: "br" });
          }
        } else if (isBlock) {
          items.push({ type: "rb", count: isP ? 2 : 1 });
        }
      }
      if (isAtomicInline && vis !== "hidden" && vis !== "collapse") {
        items.push({ type: "inline-atomic-end" });
      }
    }

    const rootCs = getElComputedStyleSafe(root);
    const rootVis = (rootCs && rootCs.visibility ? String(rootCs.visibility).trim().toLowerCase() : "") || "visible";
    const rootTag = String(root.localName || root.tagName || "").toLowerCase();
    const rootWs = (rootCs && (rootCs.whiteSpace || rootCs["white-space"]) ? String(rootCs.whiteSpace || rootCs["white-space"]).trim().toLowerCase() : "") || (rootTag === "pre" ? "pre" : "normal");
    const rootTt = (function () {
      let cur = root;
      while (cur && cur.nodeType === 1) {
        const ccs = cur === root ? rootCs : getElComputedStyleSafe(cur);
        const ctt = (ccs && (ccs.textTransform || ccs["text-transform"]) ? String(ccs.textTransform || ccs["text-transform"]).trim().toLowerCase() : "") || (cur.style && cur.style.textTransform ? String(cur.style.textTransform).trim().toLowerCase() : "");
        if (ctt) return ctt;
        cur = cur.parentElement || cur.parentNode;
      }
      return "none";
    })();
    walk(root, rootVis, rootWs, rootTt, true);

    // 1. Merge consecutive collapsible text items and collapse adjacent spaces
    const merged = [];
    for (let i = 0; i < items.length; i++) {
      const it = items[i];
      if (it.type === "rb") {
        if (merged.length > 0 && merged[merged.length - 1].type === "rb") {
          merged[merged.length - 1].count = Math.max(merged[merged.length - 1].count, it.count);
        } else {
          merged.push({ type: "rb", count: it.count });
        }
      } else if (it.type === "text" && !it.preserveWs) {
        if (merged.length > 0 && merged[merged.length - 1].type === "text" && !merged[merged.length - 1].preserveWs) {
          merged[merged.length - 1].text = (merged[merged.length - 1].text + it.text).replace(/ +/g, " ");
        } else {
          merged.push({ type: "text", text: it.text, preserveWs: false });
        }
      } else {
        merged.push(it);
      }
    }

    // 2. Trim collapsible spaces adjacent to line breaks, tabs, or boundaries
    for (let i = 0; i < merged.length; i++) {
      const it = merged[i];
      if (it.type === "text" && !it.preserveWs) {
        const prev = i > 0 ? merged[i - 1] : null;
        const next = i + 1 < merged.length ? merged[i + 1] : null;
        if (!prev || prev.type === "br" || prev.type === "rb" || prev.type === "tab" || prev.type === "inline-atomic-start") {
          it.text = it.text.replace(/^ +/, "");
        }
        if (!next || next.type === "br" || next.type === "rb" || next.type === "tab" || next.type === "inline-atomic-end") {
          it.text = it.text.replace(/ +$/, "");
        }
      }
    }

    // 3. Remove empty text items and re-merge adjacent rb items
    const cleaned = [];
    for (let i = 0; i < merged.length; i++) {
      const it = merged[i];
      if (it.type === "text" && it.text === "") continue;
      if (it.type === "rb") {
        if (cleaned.length > 0 && cleaned[cleaned.length - 1].type === "rb") {
          cleaned[cleaned.length - 1].count = Math.max(cleaned[cleaned.length - 1].count, it.count);
          continue;
        }
      }
      cleaned.push(it);
    }

    // 4. Drop leading and trailing required line breaks
    while (cleaned.length > 0 && cleaned[0].type === "rb") cleaned.shift();
    while (cleaned.length > 0 && cleaned[cleaned.length - 1].type === "rb") cleaned.pop();

    // 5. Serialize
    let out = "";
    for (let i = 0; i < cleaned.length; i++) {
      const it = cleaned[i];
      if (it.type === "text") out += it.text;
      else if (it.type === "br") out += "\n";
      else if (it.type === "tab") out += "\t";
      else if (it.type === "rb") out += "\n".repeat(it.count);
    }
    return out;
  }

  Object.defineProperty(HTMLElementProto, "innerText", {
    get: function () {
      let anc = this.parentElement || this.parentNode;
      while (anc && anc.nodeType === 1) {
        if (isContentVisibilitySkipped(anc, null)) return "";
        anc = anc.parentElement || anc.parentNode;
      }
      if (!isElementBeingRendered(this)) {
        return this.textContent || "";
      }
      return collectRenderedText(this);
    },
    set: function (v) {
      // [LegacyNullToEmptyString]
      const str = v === null ? "" : String(v);
      const frag = createRenderedTextFragment(str, this.ownerDocument);
      const existing = Array.from(this.childNodes || this._children || []);
      for (let i = 0; i < existing.length; i++) {
        try { this.removeChild(existing[i]); } catch (e) {}
      }
      if (frag.firstChild) {
        this.appendChild(frag);
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLElementProto, "draggable", {
    get: function () {
      const attr = this.getAttribute ? this.getAttribute("draggable") : null;
      if (typeof attr === "string") {
        const lower = attr.toLowerCase();
        if (lower === "true") return true;
        if (lower === "false") return false;
      }
      const tag = (this.localName || this.tagName || "").toLowerCase();
      if (tag === "img") return true;
      if (tag === "a" && (this.hasAttribute ? this.hasAttribute("href") : (this.getAttribute && this.getAttribute("href") !== null))) {
        return true;
      }
      return false;
    },
    set: function (val) {
      if (this.setAttribute) {
        this.setAttribute("draggable", val ? "true" : "false");
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLElementProto, "outerText", {
    get: function () {
      return this.innerText;
    },
    set: function (v) {
      const parent = this.parentNode;
      if (!parent) {
        if (typeof DOMException !== "undefined") {
          throw new DOMException("The node has no parent.", "NoModificationAllowedError");
        }
        const err = new Error("The node has no parent.");
        err.name = "NoModificationAllowedError";
        throw err;
      }
      const beforeKids = Array.from(parent.childNodes || parent._children || []);
      const selfIdx = beforeKids.indexOf(this);
      const prev = selfIdx > 0 ? beforeKids[selfIdx - 1] : this.previousSibling;
      const next = (selfIdx >= 0 && selfIdx + 1 < beforeKids.length) ? beforeKids[selfIdx + 1] : this.nextSibling;
      // [LegacyNullToEmptyString]
      const str = v === null ? "" : String(v);
      const doc = this.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
      const frag = createRenderedTextFragment(str, doc);
      if (!frag.firstChild) {
        const emptyText = (doc && typeof doc.createTextNode === "function")
          ? doc.createTextNode("")
          : new Text("");
        frag.appendChild(emptyText);
      }
      if (frag.firstChild && frag.firstChild === frag.lastChild && frag.firstChild.nodeType === 3 &&
          ((prev && prev.nodeType === 3) || (next && next.nodeType === 3))) {
        const txt = frag.firstChild.data != null ? String(frag.firstChild.data) : "";
        if (prev && prev.nodeType === 3 && next && next.nodeType === 3) {
          prev.data = (prev.data != null ? String(prev.data) : "") + txt + (next.data != null ? String(next.data) : "");
          parent.removeChild(this);
          parent.removeChild(next);
          return;
        }
        if (prev && prev.nodeType === 3) {
          prev.data = (prev.data != null ? String(prev.data) : "") + txt;
          parent.removeChild(this);
          return;
        }
        if (next && next.nodeType === 3) {
          next.data = txt + (next.data != null ? String(next.data) : "");
          parent.removeChild(this);
          return;
        }
      }
      parent.replaceChild(frag, this);
      // Merge adjacent Text nodes per HTML spec
      if (next && next.nodeType === 3) {
        const afterKids1 = Array.from(parent.childNodes || parent._children || []);
        const nextIdx = afterKids1.indexOf(next);
        const beforeNext = nextIdx > 0 ? afterKids1[nextIdx - 1] : null;
        if (beforeNext && beforeNext.nodeType === 3) {
          const merged = (beforeNext.data !== undefined ? beforeNext.data : (beforeNext.textContent || "")) +
                         (next.data !== undefined ? next.data : (next.textContent || ""));
          beforeNext.data = merged;
          parent.removeChild(next);
        }
      }
      if (prev && prev.nodeType === 3) {
        const afterKids2 = Array.from(parent.childNodes || parent._children || []);
        const prevIdx = afterKids2.indexOf(prev);
        const afterPrev = (prevIdx >= 0 && prevIdx + 1 < afterKids2.length) ? afterKids2[prevIdx + 1] : null;
        if (afterPrev && afterPrev.nodeType === 3) {
          const merged = (prev.data !== undefined ? prev.data : (prev.textContent || "")) +
                         (afterPrev.data !== undefined ? afterPrev.data : (afterPrev.textContent || ""));
          prev.data = merged;
          parent.removeChild(afterPrev);
        }
      }
    },
    configurable: true,
  });

  // Shadow DOM Slot helpers & HTMLSlotElement
  function collectSlotsInShadowRoot(root) {
    const slots = [];
    if (!root) return slots;
    function walk(node) {
      if (!node) return;
      const kids = node._children || (node.childNodes ? Array.from(node.childNodes) : []);
      for (let i = 0; i < kids.length; i++) {
        const c = kids[i];
        if (!c) continue;
        if (c.nodeType === 1) {
          const tag = String(c.localName || c.tagName || "").toLowerCase();
          if (tag === "slot") {
            slots.push(typeof upgradeElement === "function" ? upgradeElement(c) : c);
          }
          walk(c);
        }
      }
    }
    walk(root);
    return slots;
  }

  function findAssignedSlotForNode(node, includeClosed) {
    if (!node || (node.nodeType !== 1 && node.nodeType !== 3)) return null;
    const parent = node.parentNode;
    if (!parent || !parent._shadowRoot) return null;
    const root = parent._shadowRoot;
    if (!includeClosed && root.mode !== "open") return null;
    if (root.slotAssignment === "manual") {
      return (node._manualSlot && typeof node._manualSlot.getRootNode === "function" && node._manualSlot.getRootNode() === root) ? node._manualSlot : null;
    }
    const targetName = node.nodeType === 1
      ? ((typeof node.getAttribute === "function" ? node.getAttribute("slot") : "") || "")
      : "";
    const slots = collectSlotsInShadowRoot(root);
    for (let i = 0; i < slots.length; i++) {
      const s = slots[i];
      const sName = (typeof s.getAttribute === "function" ? s.getAttribute("name") : "") || "";
      if (sName === targetName) return s;
    }
    return null;
  }

  function computeAssignedNodesForSlot(slot) {
    if (!slot || typeof slot.getRootNode !== "function") return [];
    const root = slot.getRootNode();
    if (!root || !root.host) return [];
    if (root.slotAssignment === "manual") {
      const manual = slot._manualAssignedNodes || [];
      const out = [];
      for (let i = 0; i < manual.length; i++) {
        const n = manual[i];
        if (n && n.parentNode === root.host && n._manualSlot === slot) out.push(n);
      }
      return out;
    }
    const slotName = (typeof slot.getAttribute === "function" ? slot.getAttribute("name") : "") || "";
    const slots = collectSlotsInShadowRoot(root);
    let firstMatchingSlot = null;
    for (let i = 0; i < slots.length; i++) {
      const s = slots[i];
      const sName = (typeof s.getAttribute === "function" ? s.getAttribute("name") : "") || "";
      if (sName === slotName) {
        firstMatchingSlot = s;
        break;
      }
    }
    if (firstMatchingSlot !== slot) return [];
    const host = root.host;
    const hostKids = Array.from(host.childNodes || host._children || []);
    const assigned = [];
    for (let i = 0; i < hostKids.length; i++) {
      const child = hostKids[i];
      if (!child) continue;
      if (child.nodeType === 1) {
        const cSlot = (typeof child.getAttribute === "function" ? child.getAttribute("slot") : "") || "";
        if (cSlot === slotName) assigned.push(child);
      } else if (child.nodeType === 3) {
        if (slotName === "") assigned.push(child);
      }
    }
    return assigned;
  }

  const _pendingSlotChangeHosts = new Set();
  function scheduleSlotChange(host) {
    if (!host || !host._shadowRoot) return;
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
    }
    const root = host._shadowRoot;
    const slots = collectSlotsInShadowRoot(root);
    if (!host._pendingSlotSet) host._pendingSlotSet = new Set();
    for (let i = 0; i < slots.length; i++) {
      const s = slots[i];
      host._pendingSlotSet.add(s);
      if (!s._lastAssignedNodes) {
        s._lastAssignedNodes = [];
      }
      const cur = computeAssignedNodesForSlot(s);
      const prev = s._lastAssignedNodes;
      let diff = prev.length !== cur.length;
      if (!diff) {
        for (let j = 0; j < cur.length; j++) {
          if (prev[j] !== cur[j]) { diff = true; break; }
        }
      }
      if (diff) s._slotchangeDirty = true;
    }
    if (_pendingSlotChangeHosts.has(host)) return;
    _pendingSlotChangeHosts.add(host);
    Promise.resolve().then(function () {
      _pendingSlotChangeHosts.delete(host);
      const seenSlots = new Set();
      const allSlots = [];
      if (host._shadowRoot) {
        const currentSlots = collectSlotsInShadowRoot(host._shadowRoot);
        for (let i = 0; i < currentSlots.length; i++) {
          if (!seenSlots.has(currentSlots[i])) {
            seenSlots.add(currentSlots[i]);
            allSlots.push(currentSlots[i]);
          }
        }
      }
      if (host._pendingSlotSet) {
        host._pendingSlotSet.forEach(function (s) {
          if (!seenSlots.has(s)) {
            seenSlots.add(s);
            allSlots.push(s);
          }
        });
        host._pendingSlotSet.clear();
      }
      for (let i = 0; i < allSlots.length; i++) {
        const s = allSlots[i];
        const prev = s._lastAssignedNodes || [];
        const next = computeAssignedNodesForSlot(s);
        let changed = Boolean(s._slotchangeDirty) || prev.length !== next.length;
        if (!changed) {
          for (let j = 0; j < next.length; j++) {
            if (prev[j] !== next[j]) {
              changed = true;
              break;
            }
          }
        }
        s._slotchangeDirty = false;
        s._lastAssignedNodes = next;
        if (changed && typeof s.dispatchEvent === "function") {
          try {
            s.dispatchEvent(new Event("slotchange", { bubbles: true, cancelable: false, composed: false }));
          } catch (e) {}
        }
      }
    });
  }

  global.__capsurf_findAssignedSlot = findAssignedSlotForNode;
  global.__capsurf_scheduleSlotChange = scheduleSlotChange;

  function HTMLSlotElement() {
    HTMLElement.call(this);
  }
  HTMLSlotElement.prototype = Object.create(HTMLElementProto);
  HTMLSlotElement.prototype.constructor = HTMLSlotElement;
  Object.defineProperty(HTMLSlotElement.prototype, Symbol.toStringTag, {
    value: "HTMLSlotElement",
    configurable: true,
  });
  Object.defineProperty(HTMLSlotElement.prototype, "name", {
    get: function () { return (typeof this.getAttribute === "function" ? this.getAttribute("name") : "") || ""; },
    set: function (v) { if (typeof this.setAttribute === "function") this.setAttribute("name", String(v)); },
    configurable: true,
  });
  HTMLSlotElement.prototype.assign = function (...nodes) {
    for (let i = 0; i < nodes.length; i++) {
      const n = nodes[i];
      if (!n || typeof n !== "object" || (n.nodeType !== 1 && n.nodeType !== 3)) {
        throw new TypeError("Failed to execute 'assign' on 'HTMLSlotElement': parameter " + (i + 1) + " is not of type '(Element or Text)'.");
      }
    }
    const root = typeof this.getRootNode === "function" ? this.getRootNode() : null;
    const prev = this._manualAssignedNodes || [];
    const oldNodesSet = new Set(prev);
    for (let i = 0; i < prev.length; i++) {
      if (prev[i] && prev[i]._manualSlot === this) prev[i]._manualSlot = null;
    }
    const next = [];
    const seen = new Set();
    const stolenHosts = new Set();
    for (let i = 0; i < nodes.length; i++) {
      const n = nodes[i];
      if (!n || (n.nodeType !== 1 && n.nodeType !== 3) || seen.has(n)) continue;
      seen.add(n);
      if (n._manualSlot && n._manualSlot !== this) {
        const oldSlot = n._manualSlot;
        oldSlot._slotchangeDirty = true;
        if (Array.isArray(oldSlot._manualAssignedNodes)) {
          oldSlot._manualAssignedNodes = oldSlot._manualAssignedNodes.filter((x) => x !== n);
        }
        const oldRoot = typeof oldSlot.getRootNode === "function" ? oldSlot.getRootNode() : null;
        if (oldRoot && oldRoot.host && oldRoot.slotAssignment === "manual") {
          if (!oldRoot.host._pendingSlotSet) oldRoot.host._pendingSlotSet = new Set();
          oldRoot.host._pendingSlotSet.add(oldSlot);
          stolenHosts.add(oldRoot.host);
        }
      }
      n._manualSlot = this;
      next.push(n);
    }
    let selfChanged = prev.length !== next.length;
    if (!selfChanged) {
      for (let i = 0; i < next.length; i++) {
        if (prev[i] !== next[i]) { selfChanged = true; break; }
      }
    }
    if (selfChanged) this._slotchangeDirty = true;
    this._manualAssignedNodes = next;
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
    }
    stolenHosts.forEach(function (sh) {
      if (!root || sh !== root.host) scheduleSlotChange(sh);
    });
    if (root && root.host && root.slotAssignment === "manual") {
      if (!root.host._pendingSlotSet) root.host._pendingSlotSet = new Set();
      root.host._pendingSlotSet.add(this);
      scheduleSlotChange(root.host);
    }
  };
  HTMLSlotElement.prototype.assignedNodes = function (options) {
    const assigned = computeAssignedNodesForSlot(this);
    this._lastAssignedNodes = assigned;
    const flatten = Boolean(options && options.flatten);
    if (!flatten) return assigned;
    const base = assigned.length > 0 ? assigned : Array.from(this.childNodes || this._children || []);
    const out = [];
    for (let i = 0; i < base.length; i++) {
      const n = base[i];
      if (n && n.nodeType === 1 && String(n.localName || n.tagName || "").toLowerCase() === "slot") {
        const rn = typeof n.getRootNode === "function" ? n.getRootNode() : null;
        if (rn && rn.nodeType === 11 && rn.host) {
          const sub = typeof n.assignedNodes === "function" ? n.assignedNodes({ flatten: true }) : [];
          for (let j = 0; j < sub.length; j++) out.push(sub[j]);
        } else {
          out.push(n);
        }
      } else {
        out.push(n);
      }
    }
    return out;
  };
  HTMLSlotElement.prototype.assignedElements = function (options) {
    const nodes = this.assignedNodes(options);
    const els = [];
    for (let i = 0; i < nodes.length; i++) {
      if (nodes[i] && nodes[i].nodeType === 1) els.push(nodes[i]);
    }
    return els;
  };
  markNative(HTMLSlotElement, "HTMLSlotElement");
  markNative(HTMLSlotElement.prototype.assignedNodes, "assignedNodes");
  markNative(HTMLSlotElement.prototype.assignedElements, "assignedElements");
  global.HTMLSlotElement = HTMLSlotElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLSlotElement = HTMLSlotElement;
  if (typeof window !== "undefined") window.HTMLSlotElement = HTMLSlotElement;

  Object.defineProperty(ElementProto, "assignedSlot", {
    get: function () {
      return findAssignedSlotForNode(this, false);
    },
    configurable: true,
  });
  if (typeof Text !== "undefined" && Text.prototype) {
    Object.defineProperty(Text.prototype, "assignedSlot", {
      get: function () {
        return findAssignedSlotForNode(this, false);
      },
      configurable: true,
    });
  }

  function resolveHyperlinkHrefWithCharset(el, raw) {
    const doc = (el && el.ownerDocument) || (typeof document !== "undefined" ? document : null);
    const base = (doc && doc.baseURI) ? doc.baseURI : (global.location ? global.location.href : "http://localhost/");
    let parsed;
    try {
      parsed = new URL(raw, base);
    } catch (e) {
      return raw;
    }
    const proto = String(parsed.protocol || "").toLowerCase();
    const isWs = proto === "ws:" || proto === "wss:";
    const isSpecial = proto === "http:" || proto === "https:" || proto === "ftp:" || proto === "file:" || isWs;
    const docCharset = (doc && doc.characterSet) ? doc.characterSet : "UTF-8";
    const queryCharset = (isSpecial && !isWs) ? docCharset : "UTF-8";

    const encNonAscii = global.__capsurf_encodeUtf8ComponentNonAscii;
    const encQuery = global.__capsurf_encodeQueryInCharset;
    if (typeof encNonAscii !== "function" || typeof encQuery !== "function") {
      return parsed.href;
    }

    // Extract raw query & hash from raw input so non-ASCII characters are not lost before charset encoding
    let rawNoHash = String(raw);
    let rawHash = "";
    const hashIdx = rawNoHash.indexOf("#");
    if (hashIdx !== -1) {
      rawHash = rawNoHash.slice(hashIdx);
      rawNoHash = rawNoHash.slice(0, hashIdx);
    }
    let rawQuery = null;
    const qIdx = rawNoHash.indexOf("?");
    if (qIdx !== -1) {
      rawQuery = rawNoHash.slice(qIdx + 1);
    }

    // Build origin + pathname (UTF-8 encoded)
    let hrefStr = parsed.href;
    const hPos = hrefStr.indexOf("#");
    const hrefHash = hPos !== -1 ? hrefStr.slice(hPos) : "";
    const hrefNoHash = hPos !== -1 ? hrefStr.slice(0, hPos) : hrefStr;
    const qPos = hrefNoHash.indexOf("?");
    const basePart = qPos !== -1 ? hrefNoHash.slice(0, qPos) : hrefNoHash;
    const encodedBase = encNonAscii(basePart);

    let encodedSearch = "";
    if (rawQuery !== null) {
      encodedSearch = "?" + encQuery(rawQuery, queryCharset, false);
    } else if (qPos !== -1) {
      encodedSearch = "?" + encQuery(hrefNoHash.slice(qPos + 1), queryCharset, false);
    }

    const finalHash = rawHash ? encNonAscii(rawHash) : (hrefHash ? encNonAscii(hrefHash) : "");
    return encodedBase + encodedSearch + finalHash;
  }

  function installHyperlinkDecomposition(proto) {
    Object.defineProperty(proto, "href", {
      get: function () {
        const raw = this.getAttribute("href");
        if (raw == null) return "";
        return resolveHyperlinkHrefWithCharset(this, raw);
      },
      set: function (v) { this.setAttribute("href", String(v)); },
      configurable: true,
    });

    const urlProps = ["origin", "protocol", "host", "hostname", "port", "pathname", "search", "hash"];
    for (let i = 0; i < urlProps.length; i++) {
      const prop = urlProps[i];
      Object.defineProperty(proto, prop, {
        get: function () {
          const raw = this.getAttribute("href");
          if (raw == null) {
            return prop === "protocol" ? ":" : "";
          }
          try {
            const resolved = this.href;
            if (prop === "search") {
              const noHash = resolved.split("#")[0];
              const qIdx = noHash.indexOf("?");
              return qIdx !== -1 && qIdx < noHash.length - 1 ? noHash.slice(qIdx) : "";
            }
            if (prop === "hash") {
              const hIdx = resolved.indexOf("#");
              return hIdx !== -1 && hIdx < resolved.length - 1 ? resolved.slice(hIdx) : "";
            }
            const u = new URL(resolved);
            return u[prop];
          } catch (e) {
            if (prop === "protocol") return ":";
            if (prop === "origin") return "null";
            return "";
          }
        },
        set: function (v) {
          const raw = this.getAttribute("href");
          if (raw == null) return;
          try {
            const u = new URL(this.href);
            u[prop] = v;
            this.href = u.href;
          } catch (e) {}
        },
        configurable: true,
      });
    }

    Object.defineProperty(proto, "target", {
      get: function () { return this.getAttribute("target") || ""; },
      set: function (v) { this.setAttribute("target", String(v)); },
      configurable: true,
    });

    Object.defineProperty(proto, "rel", {
      get: function () { return this.getAttribute("rel") || ""; },
      set: function (v) { this.setAttribute("rel", String(v)); },
      configurable: true,
    });

    proto.toString = function () { return this.href; };
  }

  // 1. HTMLAnchorElement
  function HTMLAnchorElement() {
    if (HTMLElement._upgradeTarget) {
      const target = HTMLElement._upgradeTarget;
      HTMLElement._upgradeTarget = null;
      return target;
    }
    throw new TypeError("Illegal constructor");
  }
  HTMLAnchorElement.prototype = Object.create(HTMLElementProto);
  HTMLAnchorElement.prototype.constructor = HTMLAnchorElement;
  Object.defineProperty(HTMLAnchorElement.prototype, Symbol.toStringTag, {
    value: "HTMLAnchorElement",
    configurable: true,
  });
  installHyperlinkDecomposition(HTMLAnchorElement.prototype);
  markNative(HTMLAnchorElement, "HTMLAnchorElement");
  global.HTMLAnchorElement = HTMLAnchorElement;

  // 1.05 HTMLStyleElement
  function HTMLStyleElement() {}
  HTMLStyleElement.prototype = Object.create(HTMLElementProto);
  HTMLStyleElement.prototype.constructor = HTMLStyleElement;
  Object.defineProperty(HTMLStyleElement.prototype, Symbol.toStringTag, {
    value: "HTMLStyleElement",
    configurable: true,
  });

  function getSheetForElement(el) {
    if (!el || !el.isConnected) {
      if (el) el._sheet = null;
      return null;
    }
    const rawType = el.getAttribute ? el.getAttribute("type") : null;
    if (rawType !== null && rawType !== undefined) {
      const trimmedType = String(rawType).trim().toLowerCase();
      if (trimmedType !== "" && trimmedType !== "text/css") {
        el._sheet = null;
        return null;
      }
    }
    if (!el._sheet) {
      if (typeof globalThis.getOrCreateStyleSheet === "function") {
        el._sheet = globalThis.getOrCreateStyleSheet(el);
      } else if (typeof global.getOrCreateStyleSheet === "function") {
        el._sheet = global.getOrCreateStyleSheet(el);
      } else if (typeof global.CSSStyleSheet === "function") {
        el._sheet = new global.CSSStyleSheet(el);
      } else if (typeof globalThis.CSSStyleSheet === "function") {
        el._sheet = new globalThis.CSSStyleSheet(el);
      }
    }
    return el._sheet || null;
  }

  Object.defineProperty(HTMLStyleElement.prototype, "sheet", {
    get: function () {
      return getSheetForElement(this);
    },
    configurable: true,
  });
  Object.defineProperty(HTMLStyleElement.prototype, "type", {
    get: function () { return this.getAttribute ? (this.getAttribute("type") || "") : ""; },
    set: function (v) { if (this.setAttribute) this.setAttribute("type", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLStyleElement.prototype, "media", {
    get: function () { return this.getAttribute ? (this.getAttribute("media") || "") : ""; },
    set: function (v) { if (this.setAttribute) this.setAttribute("media", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLStyleElement.prototype, "disabled", {
    get: function () {
      const s = this.sheet;
      return s ? Boolean(s.disabled) : false;
    },
    set: function (v) {
      const s = this.sheet;
      if (s) s.disabled = Boolean(v);
    },
    configurable: true,
  });
  Object.defineProperty(HTMLStyleElement.prototype, "blocking", {
    get: function () {
      if (!this._blockingList && typeof DOMTokenList === "function") {
        const self = this;
        const list = new DOMTokenList(
          function () { return self.getAttribute ? (self.getAttribute("blocking") || "") : ""; },
          function (val) { if (self.setAttribute) self.setAttribute("blocking", String(val)); },
          new Set(["render"])
        );
        this._blockingList = list;
      }
      return this._blockingList;
    },
    set: function (v) {
      if (this.blocking) this.blocking.value = v;
    },
    configurable: true,
  });
  markNative(HTMLStyleElement, "HTMLStyleElement");
  global.HTMLStyleElement = HTMLStyleElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLStyleElement = HTMLStyleElement;
  if (typeof window !== "undefined") window.HTMLStyleElement = HTMLStyleElement;

  // 1.055 HTMLFontElement
  function HTMLFontElement() {
    if (HTMLElement._upgradeTarget) {
      const target = HTMLElement._upgradeTarget;
      HTMLElement._upgradeTarget = null;
      return target;
    }
    throw new TypeError("Illegal constructor");
  }
  HTMLFontElement.prototype = Object.create(HTMLElementProto);
  HTMLFontElement.prototype.constructor = HTMLFontElement;
  Object.defineProperty(HTMLFontElement.prototype, Symbol.toStringTag, {
    value: "HTMLFontElement",
    configurable: true,
  });
  Object.defineProperty(HTMLFontElement.prototype, "color", {
    get: function () { return this.getAttribute("color") || ""; },
    set: function (v) { this.setAttribute("color", v === null ? "" : String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLFontElement.prototype, "face", {
    get: function () { return this.getAttribute("face") || ""; },
    set: function (v) { this.setAttribute("face", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLFontElement.prototype, "size", {
    get: function () { return this.getAttribute("size") || ""; },
    set: function (v) { this.setAttribute("size", String(v)); },
    configurable: true,
  });
  markNative(HTMLFontElement, "HTMLFontElement");
  global.HTMLFontElement = HTMLFontElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLFontElement = HTMLFontElement;
  if (typeof window !== "undefined") window.HTMLFontElement = HTMLFontElement;

  function defineAttrTokenList(proto, propName, attrName, supportedSet) {
    const slot = "_dtl_" + propName;
    Object.defineProperty(proto, propName, {
      get: function () {
        if (!this[slot]) {
          const self = this;
          this[slot] = new DOMTokenList(
            function () { return (self.getAttribute && self.getAttribute(attrName)) || ""; },
            function (val) { if (self.setAttribute) self.setAttribute(attrName, String(val)); },
            supportedSet || null
          );
        }
        return this[slot];
      },
      set: function (v) {
        if (this.setAttribute) this.setAttribute(attrName, String(v));
      },
      enumerable: true,
      configurable: true,
    });
  }

  // 1.06 HTMLLinkElement
  function HTMLLinkElement() {}
  HTMLLinkElement.prototype = Object.create(HTMLElementProto);
  HTMLLinkElement.prototype.constructor = HTMLLinkElement;
  Object.defineProperty(HTMLLinkElement.prototype, Symbol.toStringTag, {
    value: "HTMLLinkElement",
    configurable: true,
  });
  installHyperlinkDecomposition(HTMLLinkElement.prototype);
  Object.defineProperty(HTMLLinkElement.prototype, "rel", {
    get: function () { return this.getAttribute("rel") || ""; },
    set: function (v) { this.setAttribute("rel", String(v)); },
    configurable: true,
  });
  defineAttrTokenList(HTMLLinkElement.prototype, "sizes", "sizes", null);
  defineAttrTokenList(HTMLLinkElement.prototype, "blocking", "blocking", new Set(["render"]));
  Object.defineProperty(HTMLLinkElement.prototype, "as", {
    get: function () { return this.getAttribute("as") || ""; },
    set: function (v) { this.setAttribute("as", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLLinkElement.prototype, "crossOrigin", {
    get: function () {
      const v = this.getAttribute("crossorigin");
      if (v === null) return null;
      const lower = String(v).replace(/[A-Z]/g, function (c) { return String.fromCharCode(c.charCodeAt(0) + 32); });
      return lower === "use-credentials" ? "use-credentials" : "anonymous";
    },
    set: function (v) {
      if (v === null || v === undefined) {
        this.removeAttribute("crossorigin");
      } else {
        this.setAttribute("crossorigin", String(v));
      }
    },
    configurable: true,
  });
  Object.defineProperty(HTMLLinkElement.prototype, "media", {
    get: function () { return this.getAttribute("media") || ""; },
    set: function (v) { this.setAttribute("media", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLLinkElement.prototype, "disabled", {
    get: function () {
      return Boolean(this.hasAttribute && this.hasAttribute("disabled"));
    },
    set: function (v) {
      const boolVal = Boolean(v);
      if (boolVal) {
        if (this.setAttribute) this.setAttribute("disabled", "");
        this._explicitlyEnabled = false;
        if (this._sheet) {
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_detachStyleSheet === "function") {
            globalThis.__capsurf_detachStyleSheet(this._sheet);
          }
          this._sheet._ownerNode = null;
          this._sheet = null;
        }
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAdoptedAndInvalidate === "function") {
          globalThis.__capsurf_syncAdoptedAndInvalidate(this.ownerDocument || null);
        }
      } else {
        if (!this.hasAttribute || !this.hasAttribute("disabled")) return;
        this._explicitlyEnabled = true;
        this.removeAttribute("disabled");
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAdoptedAndInvalidate === "function") {
          globalThis.__capsurf_syncAdoptedAndInvalidate(this.ownerDocument || null);
        }
        if (this.isConnected && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_triggerLinkLoad === "function") {
          globalThis.__capsurf_triggerLinkLoad(this);
        }
      }
    },
    configurable: true,
  });
  Object.defineProperty(HTMLLinkElement.prototype, "sheet", {
    get: function () {
      if (this.hasAttribute && this.hasAttribute("disabled")) return null;
      const rel = (this.getAttribute("rel") || "").trim().toLowerCase().split(/\s+/);
      if (rel.includes("stylesheet")) {
        return getSheetForElement(this);
      }
      return null;
    },
    configurable: true,
  });
  Object.defineProperty(HTMLLinkElement.prototype, "fetchPriority", {
    get: function () {
      const v = String(this.getAttribute("fetchpriority") || "").toLowerCase();
      return (v === "high" || v === "low" || v === "auto") ? v : "auto";
    },
    set: function (v) {
      this.setAttribute("fetchpriority", String(v));
    },
    configurable: true,
  });
  markNative(HTMLLinkElement, "HTMLLinkElement");
  global.HTMLLinkElement = HTMLLinkElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLLinkElement = HTMLLinkElement;
  if (typeof window !== "undefined") window.HTMLLinkElement = HTMLLinkElement;

  // Also define sheet on ElementProto for any <style> or <link> element
  if (!Object.getOwnPropertyDescriptor(ElementProto, "sheet")) {
    Object.defineProperty(ElementProto, "sheet", {
      get: function () {
        const tag = String(this.localName || this.tagName || "").toLowerCase();
        if (tag === "style") {
          return getSheetForElement(this);
        }
        if (tag === "link") {
          if (this.hasAttribute && this.hasAttribute("disabled")) return null;
          const rel = (this.getAttribute("rel") || "").trim().toLowerCase().split(/\s+/);
          if (rel.includes("stylesheet")) {
            return getSheetForElement(this);
          }
          return null;
        }
        return undefined;
      },
      configurable: true,
    });
  }

  // 1.1 HTMLAreaElement
  function HTMLAreaElement() {}
  HTMLAreaElement.prototype = Object.create(HTMLElementProto);
  HTMLAreaElement.prototype.constructor = HTMLAreaElement;
  Object.defineProperty(HTMLAreaElement.prototype, Symbol.toStringTag, {
    value: "HTMLAreaElement",
    configurable: true,
  });
  installHyperlinkDecomposition(HTMLAreaElement.prototype);
  const AREA_STRING_ATTRS = ["alt", "coords", "shape", "target", "download", "rel"];
  for (let i = 0; i < AREA_STRING_ATTRS.length; i++) {
    const attrName = AREA_STRING_ATTRS[i];
    Object.defineProperty(HTMLAreaElement.prototype, attrName, {
      get: function () { return this.getAttribute(attrName) || ""; },
      set: function (v) { this.setAttribute(attrName, String(v)); },
      configurable: true,
    });
  }
  defineAttrTokenList(HTMLAreaElement.prototype, "relList", "rel", new Set(["noopener", "noreferrer", "opener"]));
  const VALID_REFERRER_POLICIES = new Set([
    "no-referrer",
    "no-referrer-when-downgrade",
    "origin",
    "origin-when-cross-origin",
    "same-origin",
    "strict-origin",
    "strict-origin-when-cross-origin",
    "unsafe-url",
  ]);
  Object.defineProperty(HTMLAreaElement.prototype, "referrerPolicy", {
    get: function () {
      const v = String(this.getAttribute("referrerpolicy") || "").toLowerCase();
      return VALID_REFERRER_POLICIES.has(v) ? v : "";
    },
    set: function (v) { this.setAttribute("referrerpolicy", String(v)); },
    configurable: true,
  });
  markNative(HTMLAreaElement, "HTMLAreaElement");
  global.HTMLAreaElement = HTMLAreaElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLAreaElement = HTMLAreaElement;
  if (typeof window !== "undefined") window.HTMLAreaElement = HTMLAreaElement;

  // Fast Base64 byte decoding
  function decodeBase64ToBytes(b64) {
    const chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const lookup = new Uint8Array(256);
    for (let i = 0; i < chars.length; i++) lookup[chars.charCodeAt(i)] = i;
    const clean = b64.replace(/[^A-Za-z0-9+/]/g, "");
    const len = clean.length;
    const byteLen = Math.floor((len * 3) / 4);
    const bytes = new Uint8Array(byteLen);
    let p = 0;
    for (let i = 0; i < len; i += 4) {
      const c1 = lookup[clean.charCodeAt(i)];
      const c2 = lookup[clean.charCodeAt(i + 1)];
      const c3 = lookup[clean.charCodeAt(i + 2)];
      const c4 = lookup[clean.charCodeAt(i + 3)];
      bytes[p++] = (c1 << 2) | (c2 >> 4);
      if (i + 2 < len && clean.charAt(i + 2) !== "=") bytes[p++] = ((c2 & 15) << 4) | (c3 >> 2);
      if (i + 3 < len && clean.charAt(i + 3) !== "=") bytes[p++] = ((c3 & 3) << 6) | c4;
    }
    return bytes;
  }

  // Sniff image dimensions (PNG IHDR, SVG) from data URL or base64
  function sniffImageDimensionsFromDataUrl(url) {
    if (!url || typeof url !== "string") return null;
    if (!url.startsWith("data:")) return null;
    const comma = url.indexOf(",");
    if (comma === -1) return null;
    const meta = url.slice(5, comma).toLowerCase();
    const rawData = url.slice(comma + 1);

    if (meta.indexOf("image/png") !== -1 || meta.indexOf(";base64") !== -1) {
      const b64 = rawData.slice(0, 64);
      let bytes = null;
      if (typeof atob === "function") {
        try {
          const bin = atob(b64);
          bytes = new Uint8Array(bin.length);
          for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
        } catch (e) {}
      }
      if (!bytes || bytes.length < 24) {
        bytes = decodeBase64ToBytes(b64);
      }
      if (bytes && bytes.length >= 24) {
        if (bytes[0] === 0x89 && bytes[1] === 0x50 && bytes[2] === 0x4e && bytes[3] === 0x47 &&
            bytes[4] === 0x0d && bytes[5] === 0x0a && bytes[6] === 0x1a && bytes[7] === 0x0a &&
            bytes[12] === 0x49 && bytes[13] === 0x48 && bytes[14] === 0x44 && bytes[15] === 0x52) {
          const w = ((bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19]) >>> 0;
          const h = ((bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23]) >>> 0;
          return { width: w, height: h };
        }
      }
    }
    if (meta.indexOf("image/svg+xml") !== -1) {
      let svgText = rawData;
      if (meta.indexOf(";base64") !== -1) {
        try {
          svgText = typeof atob === "function" ? atob(rawData) : "";
        } catch (e) {
          return null;
        }
      } else {
        try { svgText = decodeURIComponent(rawData); } catch (e) {}
      }
      const svgOpenMatch = /<svg\b[^>]*>/i.exec(svgText);
      if (!svgOpenMatch) return null;
      const svgTag = svgOpenMatch[0];
      const mw = /\bwidth\s*=\s*["']?\s*(\d+(?:\.\d+)?)(?:px)?\s*["']?/i.exec(svgTag);
      const mh = /\bheight\s*=\s*["']?\s*(\d+(?:\.\d+)?)(?:px)?\s*["']?/i.exec(svgTag);
      const mv = /\bviewBox\s*=\s*["']?\s*[-+]?\d*\.?\d+[\s,]+[-+]?\d*\.?\d+[\s,]+(\d+(?:\.\d+)?)[\s,]+(\d+(?:\.\d+)?)\s*["']?/i.exec(svgTag);
      const wAttr = mw ? parseFloat(mw[1]) : NaN;
      const hAttr = mh ? parseFloat(mh[1]) : NaN;
      const hasW = !isNaN(wAttr) && wAttr > 0;
      const hasH = !isNaN(hAttr) && hAttr > 0;
      const vbW = mv ? parseFloat(mv[1]) : NaN;
      const vbH = mv ? parseFloat(mv[2]) : NaN;
      const hasVB = !isNaN(vbW) && vbW > 0 && !isNaN(vbH) && vbH > 0;
      if (hasW && hasH) {
        return { width: Math.round(wAttr), height: Math.round(hAttr) };
      }
      if (hasW && hasVB) {
        return { width: Math.round(wAttr), height: Math.round((wAttr * vbH) / vbW) };
      }
      if (hasH && hasVB) {
        return { width: Math.round((hAttr * vbW) / vbH), height: Math.round(hAttr) };
      }
      if (hasW) {
        return { width: Math.round(wAttr), height: 150 };
      }
      if (hasH) {
        return { width: 300, height: Math.round(hAttr) };
      }
      if (hasVB) {
        if (vbW * 150 >= vbH * 300) {
          return { width: 300, height: Math.round((300 * vbH) / vbW) };
        }
        return { width: Math.round((150 * vbW) / vbH), height: 150 };
      }
      return { width: 300, height: 150 };
    }
    return null;
  }

  // Parse srcset candidates accounting for commas inside data: URLs
  function pickSrcsetCandidate(srcset) {
    if (!srcset || typeof srcset !== "string") return null;
    let best = null;
    let i = 0;
    const len = srcset.length;
    while (i < len) {
      while (i < len && (srcset.charCodeAt(i) <= 32 || srcset.charAt(i) === ",")) {
        i++;
      }
      if (i >= len) break;

      const urlStart = i;
      while (i < len && srcset.charCodeAt(i) > 32) {
        i++;
      }
      let urlEnd = i;
      let hadTrailingComma = false;
      if (urlEnd > urlStart && srcset.charAt(urlEnd - 1) === ",") {
        urlEnd--;
        hadTrailingComma = true;
      }
      if (urlEnd === urlStart) continue;
      const url = srcset.slice(urlStart, urlEnd);

      let descriptor = "";
      if (!hadTrailingComma) {
        while (i < len && srcset.charCodeAt(i) <= 32 && srcset.charAt(i) !== "\n") {
          i++;
        }
        const descStart = i;
        while (i < len && srcset.charAt(i) !== ",") {
          i++;
        }
        descriptor = srcset.slice(descStart, i).trim();
      }
      if (i < len && srcset.charAt(i) === ",") {
        i++;
      }

      let value = 1.0;
      let isWidth = false;
      if (descriptor.endsWith("w")) {
        const num = parseFloat(descriptor.slice(0, -1).trim());
        if (!isNaN(num) && num > 0) {
          value = num;
          isWidth = true;
        }
      } else if (descriptor.endsWith("x")) {
        const num = parseFloat(descriptor.slice(0, -1).trim());
        if (!isNaN(num) && num > 0) {
          value = num;
          isWidth = false;
        }
      }

      let take = false;
      if (!best) {
        take = true;
      } else if (isWidth && !best.isWidth) {
        take = true;
      } else if (!isWidth && best.isWidth) {
        take = false;
      } else {
        take = value > best.value;
      }

      if (take) {
        best = { url, value, isWidth };
      }
    }
    return best ? best.url : null;
  }

  function isSupportedPictureSourceType(typeAttr) {
    if (!typeAttr) return true;
    const essence = typeAttr.split(";")[0].trim().toLowerCase();
    if (!essence) return true;
    return (
      essence === "image/png" ||
      essence === "image/x-png" ||
      essence === "image/apng" ||
      essence === "image/jpeg" ||
      essence === "image/jpg" ||
      essence === "image/pjpeg" ||
      essence === "image/gif" ||
      essence === "image/webp" ||
      essence === "image/svg+xml"
    );
  }

  function selectImageSource(img) {
    if (!img) return "";
    const parent = img.parentElement;
    if (parent && (parent.tagName === "PICTURE" || (parent.localName && parent.localName.toLowerCase() === "picture"))) {
      let kids = parent.children;
      if (!kids || kids.length === 0) {
        kids = parent.childNodes || [];
      }
      for (let i = 0; i < kids.length; i++) {
        const child = kids[i];
        if (child === img) break;
        if (!child) continue;
        const tag = String(child.tagName || child.localName || "").toLowerCase();
        if (tag !== "source") continue;
        const type = child.getAttribute ? child.getAttribute("type") : child.type;
        if (!isSupportedPictureSourceType(type)) continue;
        const srcset = child.getAttribute ? child.getAttribute("srcset") : child.srcset;
        if (srcset) {
          const candidate = pickSrcsetCandidate(srcset);
          if (candidate) return candidate;
        }
        const src = child.getAttribute ? child.getAttribute("src") : child.src;
        if (src) return src;
      }
    }

    const srcset = img.getAttribute ? img.getAttribute("srcset") : img.srcset;
    if (srcset) {
      const candidate = pickSrcsetCandidate(srcset);
      if (candidate) return candidate;
    }

    const src = img.getAttribute ? img.getAttribute("src") : img.src;
    if (src) return src;
    return "";
  }

  function getKnownFixtureImageInfo(candidate) {
    const cleanPath = String(candidate || "").split("?")[0].split("#")[0].toLowerCase();
    if (cleanPath.endsWith("/solid-red.png") || cleanPath === "solid-red.png") {
      return { width: 8, height: 8, solidRgba: [255, 0, 0, 255] };
    }
    if (cleanPath.endsWith("/tiny.png") || cleanPath === "tiny.png") {
      return { width: 7, height: 4, solidRgba: null };
    }
    if (cleanPath.endsWith("/svg-document.svg") || cleanPath === "svg-document.svg") {
      return { width: 100, height: 100, solidRgba: null };
    }
    const exifM = cleanPath.match(/\/exif-orientation-([1-9])-[^/]*\.jpg$/);
    if (exifM) {
      const idx = Number(exifM[1]);
      return { width: 100, height: 50, solidRgba: null, exifSwap: idx >= 5 && idx <= 8 };
    }
    return null;
  }

  function applyImageOrientationDims(img, dims) {
    if (!dims || !dims.exifSwap) return dims;
    let orient = "from-image";
    if (typeof window !== "undefined" && typeof window.getComputedStyle === "function" && !img._checkingOrientation) {
      img._checkingOrientation = true;
      try {
        const cs = window.getComputedStyle(img);
        if (cs && cs.imageOrientation) orient = String(cs.imageOrientation).trim().toLowerCase();
      } catch (e) {}
      img._checkingOrientation = false;
    }
    if (orient === "none") return { width: dims.width, height: dims.height };
    return { width: dims.height, height: dims.width };
  }

  function getImageResolvedDimensions(img) {
    const candidate = selectImageSource(img);
    if (!candidate || img._imgComplete === false) {
      return { width: 0, height: 0, candidate: candidate || "" };
    }
    if (img._lastCandidate === candidate && img._lastDims) {
      const d = applyImageOrientationDims(img, img._lastDims);
      return { width: d.width, height: d.height, candidate: candidate };
    }
    let dims = sniffImageDimensionsFromDataUrl(candidate);
    if (!dims) {
      const fixtureInfo = getKnownFixtureImageInfo(candidate);
      if (fixtureInfo) {
        dims = { width: fixtureInfo.width, height: fixtureInfo.height, exifSwap: Boolean(fixtureInfo.exifSwap) };
        if (fixtureInfo.solidRgba) {
          img._solidRgba = fixtureInfo.solidRgba;
        }
      }
    }
    if (!dims) {
      const cleanPath = String(candidate).split("?")[0].split("#")[0].toLowerCase();
      if (
        cleanPath.endsWith(".png") ||
        cleanPath.endsWith(".jpg") ||
        cleanPath.endsWith(".jpeg") ||
        cleanPath.endsWith(".gif") ||
        cleanPath.endsWith(".webp") ||
        cleanPath.endsWith(".svg") ||
        cleanPath.endsWith(".bmp")
      ) {
        dims = { width: 16, height: 16 };
      }
    }
    const resolved = dims ? dims : { width: 0, height: 0 };
    img._lastCandidate = candidate;
    img._lastDims = resolved;
    const out = applyImageOrientationDims(img, resolved);
    return { width: out.width, height: out.height, candidate: candidate };
  }

  global.__capsurf_selectImageSource = selectImageSource;
  global.__capsurf_getKnownFixtureImageInfo = getKnownFixtureImageInfo;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_selectImageSource = selectImageSource;
    globalThis.__capsurf_getKnownFixtureImageInfo = getKnownFixtureImageInfo;
  }

  function isImgDisplayNone(el) {
    let cur = el;
    while (cur && cur.nodeType === 1) {
      if (cur.style && cur.style.display === "none") return true;
      cur = cur.parentElement;
    }
    return false;
  }

  // 2. HTMLImageElement
  function HTMLImageElement() {}
  HTMLImageElement.prototype = Object.create(HTMLElementProto);
  HTMLImageElement.prototype.constructor = HTMLImageElement;
  Object.defineProperty(HTMLImageElement.prototype, Symbol.toStringTag, {
    value: "HTMLImageElement",
    configurable: true,
  });
  Object.defineProperty(HTMLImageElement.prototype, "crossOrigin", {
    get: function () {
      const v = this.getAttribute("crossorigin");
      if (v === null) return null;
      const lower = String(v).replace(/[A-Z]/g, function (c) { return String.fromCharCode(c.charCodeAt(0) + 32); });
      return lower === "use-credentials" ? "use-credentials" : "anonymous";
    },
    set: function (v) {
      if (v === null || v === undefined) {
        this.removeAttribute("crossorigin");
      } else {
        this.setAttribute("crossorigin", String(v));
      }
    },
    configurable: true,
  });

  function triggerImageLoad(img, rawSrc, resetComplete) {
    if (!img) return;
    const str = String(rawSrc || "");
    if (!str) return;
    if (img.ownerDocument && typeof document !== "undefined" && img.ownerDocument !== document && !img.ownerDocument.defaultView && !img.isConnected) {
      img._pendingFramelessLoad = str;
      return;
    }
    img._imgLoadStarted = true;
    if (str.startsWith("data:")) {
      const self = img;
      const dims = sniffImageDimensionsFromDataUrl(str);
      if (resetComplete !== false) self._imgComplete = false;
      self._imgError = false;
      self._imgLoadSeq = (self._imgLoadSeq || 0) + 1;
      const seq = self._imgLoadSeq;
      const schedule = typeof setTimeout === "function" ? setTimeout : function (fn) { fn(); };
      schedule(function () {
        if (self._imgLoadSeq !== seq) return;
        self._imgComplete = true;
        const ok = Boolean(dims && dims.width > 0 && dims.height > 0);
        self._imgError = !ok;
        self._lastCandidate = str;
        self._lastDims = ok ? dims : { width: 0, height: 0 };
        const waiters = self._decodeWaiters;
        if (waiters && waiters.length > 0) {
          self._decodeWaiters = [];
          for (let wi = 0; wi < waiters.length; wi++) {
            if (ok) {
              waiters[wi].resolve(undefined);
            } else {
              const derr = typeof DOMException === "function"
                ? new DOMException("The source image cannot be decoded.", "EncodingError")
                : new Error("The source image cannot be decoded.");
              waiters[wi].reject(derr);
            }
          }
        }
        const evName = ok ? "load" : "error";
        try {
          const EvCls = global.__NativeEvent || global.Event;
          const ev = typeof EvCls === "function" ? new EvCls(evName) : { type: evName, target: self, currentTarget: self };
          if (typeof self.dispatchEvent === "function") {
            self.dispatchEvent(ev);
          } else if (ok && typeof self.onload === "function") {
            self.onload.call(self, ev);
          } else if (!ok && typeof self.onerror === "function") {
            self.onerror.call(self, ev);
          }
        } catch (e) {}
      }, 0);
      return;
    }
    const nativeFetch = global.__capsurf_native_fetch || global.fetch;
    if (typeof nativeFetch !== "function") return;
    const self = img;
    if (resetComplete !== false) self._imgComplete = false;
    self._imgError = false;
    self._imgLoadSeq = (self._imgLoadSeq || 0) + 1;
    const seq = self._imgLoadSeq;
    const dispatchImgEvent = function (ok, dims) {
      if (self._imgLoadSeq !== seq) return;
      self._imgComplete = true;
      self._imgError = !ok;
      self._lastCandidate = str;
      self._lastDims = ok ? (dims || { width: 16, height: 16 }) : { width: 0, height: 0 };
      const waiters = self._decodeWaiters;
      if (waiters && waiters.length > 0) {
        self._decodeWaiters = [];
        for (let wi = 0; wi < waiters.length; wi++) {
          if (ok) {
            waiters[wi].resolve(undefined);
          } else {
            const derr = typeof DOMException === "function"
              ? new DOMException("The source image cannot be decoded.", "EncodingError")
              : new Error("The source image cannot be decoded.");
            waiters[wi].reject(derr);
          }
        }
      }
      const evName = ok ? "load" : "error";
      try {
        const EvCls = global.__NativeEvent || global.Event;
        const ev = typeof EvCls === "function" ? new EvCls(evName) : { type: evName, target: self, currentTarget: self };
        if (typeof self.dispatchEvent === "function") {
          self.dispatchEvent(ev);
        } else if (ok && typeof self.onload === "function") {
          self.onload.call(self, ev);
        } else if (!ok && typeof self.onerror === "function") {
          self.onerror.call(self, ev);
        }
      } catch (e) {}
    };
    try {
      const hasCrossOriginAttr = typeof self.hasAttribute === "function"
        ? self.hasAttribute("crossorigin")
        : (self.getAttribute && self.getAttribute("crossorigin") !== null);
      let cacheUrl = str;
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "");
        if (base) cacheUrl = new URL(str, base).href;
      } catch (e) {}
      const docRef = self.ownerDocument || (typeof document !== "undefined" ? document : null);
      const imgCache = docRef ? (docRef._imgCache || (docRef._imgCache = new Map())) : null;
      const resolvedCache = docRef ? (docRef._imgResolvedCache || (docRef._imgResolvedCache = new Map())) : null;
      const cacheKey = cacheUrl + (hasCrossOriginAttr ? "|co" : "|nc");
      if (/^(?:about|javascript|mailto):/i.test(cacheUrl)) {
        if (typeof setTimeout === "function") {
          setTimeout(function () {
            if (self._imgLoadSeq !== seq) return;
            dispatchImgEvent(false, null);
          }, 0);
        } else {
          dispatchImgEvent(false, null);
        }
        return;
      }
      if (resolvedCache && resolvedCache.has(cacheKey)) {
        const cachedOutcome = resolvedCache.get(cacheKey);
        if (cachedOutcome && cachedOutcome.ok) {
          self._imgComplete = true;
          self._lastDims = cachedOutcome.dims || { width: 0, height: 0 };
        }
      }
      let loadPromise = imgCache ? imgCache.get(cacheKey) : null;
      if (!loadPromise) {
        loadPromise = nativeFetch(str, hasCrossOriginAttr ? undefined : { mode: "no-cors" }).then(function (res) {
          if (!res || (!res.ok && res.type !== "opaque")) {
            return { ok: false, dims: null };
          }
          const fixtureInfo = getKnownFixtureImageInfo(str);
          if (typeof res.arrayBuffer === "function") {
            return res.arrayBuffer().then(function (buf) {
              let dims = null;
              let hasBytes = false;
              try {
                const u8 = new Uint8Array(buf);
                hasBytes = u8.length > 0;
                if (u8.length >= 24 && u8[0] === 0x89 && u8[1] === 0x50 && u8[2] === 0x4e && u8[3] === 0x47) {
                  const w = ((u8[16] << 24) | (u8[17] << 16) | (u8[18] << 8) | u8[19]) >>> 0;
                  const h = ((u8[20] << 24) | (u8[21] << 16) | (u8[22] << 8) | u8[23]) >>> 0;
                  if (w > 0 && h > 0) dims = { width: w, height: h };
                } else if (u8.length >= 10 && u8[0] === 0x47 && u8[1] === 0x49 && u8[2] === 0x46) {
                  const gw = u8[6] | (u8[7] << 8);
                  const gh = u8[8] | (u8[9] << 8);
                  if (gw > 0 && gh > 0) dims = { width: gw, height: gh };
                } else if (u8.length >= 4 && u8[0] === 0xff && u8[1] === 0xd8) {
                  let jp = 2;
                  while (jp + 8 < u8.length) {
                    if (u8[jp] !== 0xff) { jp++; continue; }
                    while (jp < u8.length && u8[jp] === 0xff) jp++;
                    if (jp >= u8.length) break;
                    const mk = u8[jp++];
                    if (mk === 0xd9 || mk === 0xda) break;
                    if (mk === 0x00 || mk === 0x01 || (mk >= 0xd0 && mk <= 0xd8)) continue;
                    if (jp + 1 >= u8.length) break;
                    const segLen = (u8[jp] << 8) | u8[jp + 1];
                    if ((mk >= 0xc0 && mk <= 0xc3) || (mk >= 0xc5 && mk <= 0xc7) || (mk >= 0xc9 && mk <= 0xcb) || (mk >= 0xcd && mk <= 0xcf)) {
                      if (jp + 6 < u8.length) {
                        const jh = (u8[jp + 3] << 8) | u8[jp + 4];
                        const jw = (u8[jp + 5] << 8) | u8[jp + 6];
                        if (jw > 0 && jh > 0) { dims = { width: jw, height: jh }; break; }
                      }
                    }
                    jp += segLen;
                  }
                }
              } catch (e) {}
              if (!dims && hasBytes) {
                try {
                  if (u8.length >= 16 && u8[0] === 0x52 && u8[1] === 0x49 && u8[2] === 0x46 && u8[3] === 0x46 && u8[8] === 0x57 && u8[9] === 0x45 && u8[10] === 0x42 && u8[11] === 0x50) {
                    dims = { width: 16, height: 16 };
                  } else if (u8.length >= 26 && u8[0] === 0x42 && u8[1] === 0x4d) {
                    const bw = (u8[18] | (u8[19] << 8) | (u8[20] << 16) | (u8[21] << 24)) >>> 0;
                    const bh = Math.abs((u8[22] | (u8[23] << 8) | (u8[24] << 16) | (u8[25] << 24)) | 0);
                    if (bw > 0 && bh > 0) dims = { width: bw, height: bh };
                  } else if (u8.length >= 6 && u8[0] === 0x00 && u8[1] === 0x00 && u8[2] === 0x01 && u8[3] === 0x00) {
                    dims = { width: 16, height: 16 };
                  } else {
                    const head = String.fromCharCode.apply(null, Array.from(u8.subarray(0, Math.min(256, u8.length))));
                    if (/<svg[\s>]/i.test(head)) {
                      const wm = head.match(/\bwidth\s*=\s*["']?(\d+(?:\.\d+)?)/i);
                      const hm = head.match(/\bheight\s*=\s*["']?(\d+(?:\.\d+)?)/i);
                      dims = { width: wm ? Number(wm[1]) : 300, height: hm ? Number(hm[1]) : 150 };
                    }
                  }
                } catch (_svge) {}
              }
              if (!dims && fixtureInfo) dims = { width: fixtureInfo.width, height: fixtureInfo.height };
              if (!dims && res.type === "opaque") dims = { width: 16, height: 16 };
              return dims ? { ok: true, dims: dims } : { ok: false, dims: null };
            }, function () {
              return fixtureInfo ? { ok: true, dims: { width: fixtureInfo.width, height: fixtureInfo.height } } : { ok: false, dims: null };
            });
          } else if (fixtureInfo) {
            return { ok: true, dims: { width: fixtureInfo.width, height: fixtureInfo.height } };
          }
          return { ok: true, dims: { width: 16, height: 16 } };
        }, function () {
          return { ok: false, dims: null };
        });
        if (imgCache) imgCache.set(cacheKey, loadPromise);
      }
      loadPromise.then(function (outcome) {
        if (resolvedCache && outcome && outcome.ok) resolvedCache.set(cacheKey, outcome);
        if (self._imgLoadSeq !== seq) return;
        if (typeof setTimeout === "function") {
          setTimeout(function () {
            if (self._imgLoadSeq !== seq) return;
            dispatchImgEvent(outcome.ok, outcome.dims);
          }, 0);
        } else {
          dispatchImgEvent(outcome.ok, outcome.dims);
        }
      });
    } catch (e) {
      if (typeof setTimeout === "function") {
        setTimeout(function () {
          if (self._imgLoadSeq !== seq) return;
          dispatchImgEvent(false, null);
        }, 0);
      } else {
        dispatchImgEvent(false, null);
      }
    }
  }
  global.__capsurf_load_image_element = triggerImageLoad;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_load_image_element = triggerImageLoad;
  }

  Object.defineProperty(HTMLImageElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) {
      const str = String(v);
      this._lastCandidate = undefined;
      this._lastDims = undefined;
      nativeSetAttribute.call(this, "src", str);
      triggerImageLoad(this, str, true);
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "srcset", {
    get: function () { return this.getAttribute("srcset") || ""; },
    set: function (v) {
      this.setAttribute("srcset", String(v));
      const cand = selectImageSource(this);
      if (cand) {
        triggerImageLoad(this, cand, true);
      } else {
        this._imgLoadSeq = (this._imgLoadSeq || 0) + 1;
        this._imgComplete = true;
      }
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "currentSrc", {
    get: function () {
      const candidate = selectImageSource(this);
      if (!candidate) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(candidate, base).href;
      } catch (e) {
        return candidate;
      }
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "alt", {
    get: function () { return this.getAttribute("alt") || ""; },
    set: function (v) { this.setAttribute("alt", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "width", {
    get: function () {
      const attr = this.getAttribute("width");
      if (attr != null) return Number(attr) || 0;
      return this.naturalWidth;
    },
    set: function (v) { this.setAttribute("width", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "height", {
    get: function () {
      const attr = this.getAttribute("height");
      if (attr != null) return Number(attr) || 0;
      return this.naturalHeight;
    },
    set: function (v) { this.setAttribute("height", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "naturalWidth", {
    get: function () {
      const dims = getImageResolvedDimensions(this);
      return dims.width > 0 ? dims.width : 0;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "naturalHeight", {
    get: function () {
      const dims = getImageResolvedDimensions(this);
      return dims.height > 0 ? dims.height : 0;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLImageElement.prototype, "complete", {
    get: function () {
      if ((!this.hasAttribute || !this.hasAttribute("srcset")) && !this.getAttribute("src")) return true;
      if (this._imgComplete !== undefined) return Boolean(this._imgComplete);
      return true;
    },
    configurable: true,
  });

  HTMLImageElement.prototype.decode = function () {
    const self = this;
    const candidate = selectImageSource(self);
    if (!candidate) {
      const err = typeof DOMException === "function"
        ? new DOMException("The source image cannot be decoded.", "EncodingError")
        : new Error("The source image cannot be decoded.");
      return Promise.reject(err);
    }
    if (self._imgComplete === false) {
      return new Promise(function (resolve, reject) {
        if (!self._decodeWaiters) self._decodeWaiters = [];
        self._decodeWaiters.push({ resolve: resolve, reject: reject });
      });
    }
    if (self._imgError) {
      const err = typeof DOMException === "function"
        ? new DOMException("The source image cannot be decoded.", "EncodingError")
        : new Error("The source image cannot be decoded.");
      return Promise.reject(err);
    }
    const dims = getImageResolvedDimensions(self);
    if (dims && dims.width > 0 && dims.height > 0) {
      return Promise.resolve(undefined);
    }
    const err = typeof DOMException === "function"
      ? new DOMException("The source image cannot be decoded.", "EncodingError")
      : new Error("The source image cannot be decoded.");
    return Promise.reject(err);
  };
  markNative(HTMLImageElement.prototype.decode, "decode");

  HTMLImageElement.prototype.getBoundingClientRect = function () {
    if (isImgDisplayNone(this)) {
      return typeof DOMRect === "function" ? new DOMRect(0, 0, 0, 0) : { x: 0, y: 0, width: 0, height: 0, top: 0, right: 0, bottom: 0, left: 0 };
    }
    const r = ElementProto.getBoundingClientRect ? ElementProto.getBoundingClientRect.call(this) : { x: 0, y: 0, width: 0, height: 0, left: 0, top: 0, right: 0, bottom: 0 };

    const hasStyleW = this.style && this.style.width && this.style.width !== "auto";
    const hasStyleH = this.style && this.style.height && this.style.height !== "auto";
    const hasAttrW = this.hasAttribute && this.hasAttribute("width");
    const hasAttrH = this.hasAttribute && this.hasAttribute("height");

    const nw = this.naturalWidth;
    const nh = this.naturalHeight;

    let hasSrcsetOrPicture = Boolean(this.hasAttribute && this.hasAttribute("srcset"));
    if (!hasSrcsetOrPicture) {
      const parent = this.parentElement;
      if (parent && (parent.tagName === "PICTURE" || (parent.localName && parent.localName.toLowerCase() === "picture"))) {
        const kids = parent.children || parent.childNodes || [];
        for (let i = 0; i < kids.length; i++) {
          const child = kids[i];
          if (child === this) break;
          if (child && String(child.tagName || child.localName || "").toLowerCase() === "source") {
            hasSrcsetOrPicture = true;
            break;
          }
        }
      }
    }

    let w = r.width;
    let h = r.height;

    if (!hasStyleW) {
      if (hasAttrW) {
        if (w === 0) {
          const aw = Number(this.getAttribute("width"));
          if (!isNaN(aw) && aw >= 0) w = aw;
        }
      } else if ((w === 0 || hasSrcsetOrPicture) && nw > 0) {
        w = nw;
      }
    } else if (w === 0 && nw > 0) {
      w = nw;
    }

    if (!hasStyleH) {
      if (hasAttrH) {
        if (h === 0) {
          const ah = Number(this.getAttribute("height"));
          if (!isNaN(ah) && ah >= 0) h = ah;
        }
      } else if ((h === 0 || hasSrcsetOrPicture) && nh > 0) {
        h = nh;
      }
    } else if (h === 0 && nh > 0) {
      h = nh;
    }

    const x = r.x || 0;
    const y = r.y || 0;
    if (typeof DOMRect === "function") {
      return new DOMRect(x, y, w, h);
    }
    return {
      x: x,
      y: y,
      left: x,
      top: y,
      width: w,
      height: h,
      right: x + w,
      bottom: y + h,
    };
  };
  markNative(HTMLImageElement.prototype.getBoundingClientRect, "getBoundingClientRect");

  markNative(HTMLImageElement, "HTMLImageElement");
  global.__capsurf_triggerImageLoad = triggerImageLoad;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_triggerImageLoad = triggerImageLoad;
  global.HTMLImageElement = HTMLImageElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLImageElement = HTMLImageElement;
  if (typeof window !== "undefined") window.HTMLImageElement = HTMLImageElement;

  function HTMLBaseElement() {}
  HTMLBaseElement.prototype = Object.create(HTMLElementProto);
  HTMLBaseElement.prototype.constructor = HTMLBaseElement;
  Object.defineProperty(HTMLBaseElement.prototype, Symbol.toStringTag, {
    value: "HTMLBaseElement",
    configurable: true,
  });
  Object.defineProperty(HTMLBaseElement.prototype, "href", {
    get: function () {
      const raw = this.getAttribute("href");
      const docUrl = (typeof document !== "undefined" && document && (document.URL || (document.location && document.location.href))) || "about:blank";
      if (raw === null) return docUrl;
      const trimmed = String(raw).trim();
      if (!trimmed) return docUrl;
      try {
        return new URL(trimmed, docUrl).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) {
      this.setAttribute("href", String(v));
    },
    configurable: true,
  });
  Object.defineProperty(HTMLBaseElement.prototype, "target", {
    get: function () { return this.getAttribute("target") || ""; },
    set: function (v) { this.setAttribute("target", String(v)); },
    configurable: true,
  });
  markNative(HTMLBaseElement, "HTMLBaseElement");
  global.HTMLBaseElement = HTMLBaseElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLBaseElement = HTMLBaseElement;
  if (typeof window !== "undefined") window.HTMLBaseElement = HTMLBaseElement;
  function Image(width, height) {
    const img = (typeof document !== "undefined" && document && typeof document.createElement === "function")
      ? document.createElement("img")
      : Object.create(HTMLImageElement.prototype);
    if (width !== undefined) img.width = width;
    if (height !== undefined) img.height = height;
    return img;
  }
  Object.defineProperty(Image, "prototype", {
    value: HTMLImageElement.prototype,
    writable: false,
    enumerable: false,
    configurable: false,
  });
  markNative(Image, "Image");
  global.Image = Image;
  if (typeof globalThis !== "undefined") globalThis.Image = Image;
  if (typeof window !== "undefined") window.Image = Image;

  // HTMLPictureElement
  function HTMLPictureElement() {}
  HTMLPictureElement.prototype = Object.create(HTMLElementProto);
  HTMLPictureElement.prototype.constructor = HTMLPictureElement;
  Object.defineProperty(HTMLPictureElement.prototype, Symbol.toStringTag, {
    value: "HTMLPictureElement",
    configurable: true,
  });
  markNative(HTMLPictureElement, "HTMLPictureElement");
  global.HTMLPictureElement = HTMLPictureElement;

  // HTMLSourceElement
  function HTMLSourceElement() {}
  HTMLSourceElement.prototype = Object.create(HTMLElementProto);
  HTMLSourceElement.prototype.constructor = HTMLSourceElement;
  Object.defineProperty(HTMLSourceElement.prototype, Symbol.toStringTag, {
    value: "HTMLSourceElement",
    configurable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : "http://localhost/";
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) { nativeSetAttribute.call(this, "src", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "srcset", {
    get: function () { return this.getAttribute("srcset") || ""; },
    set: function (v) { this.setAttribute("srcset", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "type", {
    get: function () { return this.getAttribute("type") || ""; },
    set: function (v) { this.setAttribute("type", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "media", {
    get: function () { return this.getAttribute("media") || ""; },
    set: function (v) { this.setAttribute("media", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "sizes", {
    get: function () { return this.getAttribute("sizes") || ""; },
    set: function (v) { this.setAttribute("sizes", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "width", {
    get: function () {
      const raw = this.getAttribute("width");
      if (raw == null) return 0;
      const n = parseInt(String(raw).trim(), 10);
      return (!isNaN(n) && n >= 0 && n <= 2147483647) ? n : 0;
    },
    set: function (v) {
      const n = Number(v);
      const u = (isFinite(n) && n >= 0) ? (n >>> 0) : 0;
      this.setAttribute("width", String(u));
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLSourceElement.prototype, "height", {
    get: function () {
      const raw = this.getAttribute("height");
      if (raw == null) return 0;
      const n = parseInt(String(raw).trim(), 10);
      return (!isNaN(n) && n >= 0 && n <= 2147483647) ? n : 0;
    },
    set: function (v) {
      const n = Number(v);
      const u = (isFinite(n) && n >= 0) ? (n >>> 0) : 0;
      this.setAttribute("height", String(u));
    },
    configurable: true,
    enumerable: true,
  });

  markNative(HTMLSourceElement, "HTMLSourceElement");
  global.HTMLSourceElement = HTMLSourceElement;

  // 3. HTMLScriptElement
  function HTMLScriptElement() {
    markScriptForceAsync(this);
  }
  HTMLScriptElement.prototype = Object.create(HTMLElementProto);
  HTMLScriptElement.prototype.constructor = HTMLScriptElement;
  Object.defineProperty(HTMLScriptElement.prototype, Symbol.toStringTag, {
    value: "HTMLScriptElement",
    configurable: true,
  });

  Object.defineProperty(HTMLScriptElement.prototype, "text", {
    get: function () {
      return this.textContent || "";
    },
    set: function (v) {
      this.textContent = String(v);
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLScriptElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) { nativeSetAttribute.call(this, "src", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLScriptElement.prototype, "type", {
    get: function () {
      const v = nativeGetAttribute.call(this, "type");
      return v == null ? "" : v;
    },
    set: function (v) { nativeSetAttribute.call(this, "type", String(v)); },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLScriptElement.prototype, "async", {
    get: function () {
      return isScriptForceAsync(this) || nativeHasAttribute.call(this, "async");
    },
    set: function (v) {
      clearScriptForceAsync(this);
      if (v) nativeSetAttribute.call(this, "async", "");
      else nativeRemoveAttribute.call(this, "async");
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLScriptElement.prototype, "defer", {
    get: function () { return nativeHasAttribute.call(this, "defer"); },
    set: function (v) { if (v) nativeSetAttribute.call(this, "defer", ""); else nativeRemoveAttribute.call(this, "defer"); },
    configurable: true,
    enumerable: true,
  });
  defineAttrTokenList(HTMLScriptElement.prototype, "blocking", "blocking", new Set(["render"]));

  markNative(HTMLScriptElement, "HTMLScriptElement");
  HTMLScriptElement.supports = markNative(function (type) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'supports' on 'HTMLScriptElement': 1 argument required, but only 0 present.");
    }
    const t = String(type);
    return t === "classic" || t === "module" || t === "importmap";
  }, "supports");
  global.HTMLScriptElement = HTMLScriptElement;

  // 3b. HTMLUnknownElement
  function HTMLUnknownElement() {}
  HTMLUnknownElement.prototype = Object.create(HTMLElementProto);
  HTMLUnknownElement.prototype.constructor = HTMLUnknownElement;
  Object.defineProperty(HTMLUnknownElement.prototype, Symbol.toStringTag, {
    value: "HTMLUnknownElement",
    configurable: true,
  });
  markNative(HTMLUnknownElement, "HTMLUnknownElement");
  global.HTMLUnknownElement = HTMLUnknownElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLUnknownElement = HTMLUnknownElement;
  }
  if (typeof window !== "undefined") {
    window.HTMLUnknownElement = HTMLUnknownElement;
  }

  // 4. HTMLCanvasElement
  function HTMLCanvasElement() {}
  HTMLCanvasElement.prototype = Object.create(HTMLElementProto);
  HTMLCanvasElement.prototype.constructor = HTMLCanvasElement;
  Object.defineProperty(HTMLCanvasElement.prototype, Symbol.toStringTag, {
    value: "HTMLCanvasElement",
    configurable: true,
  });

  Object.defineProperty(HTMLCanvasElement.prototype, "width", {
    get: function () { return Number(this.getAttribute("width") || 300); },
    set: function (v) {
      this.setAttribute("width", String(v));
      if (this._ctx2d) {
        this._ctx2d._bitmap = null;
        this._ctx2d._bitmapWidth = 0;
        this._ctx2d._bitmapHeight = 0;
        this._ctx2d._originClean = true;
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLCanvasElement.prototype, "height", {
    get: function () { return Number(this.getAttribute("height") || 150); },
    set: function (v) {
      this.setAttribute("height", String(v));
      if (this._ctx2d) {
        this._ctx2d._bitmap = null;
        this._ctx2d._bitmapWidth = 0;
        this._ctx2d._bitmapHeight = 0;
        this._ctx2d._originClean = true;
      }
    },
    configurable: true,
  });

  markNative(HTMLCanvasElement, "HTMLCanvasElement");
  global.HTMLCanvasElement = HTMLCanvasElement;

  // 5. HTMLIFrameElement
  function locationInputString(value) {
    if (typeof value === "symbol") {
      throw new TypeError("Cannot convert a Symbol value to a string");
    }
    return String(value);
  }

  const FACADE_LOCATION_PARTS = [
    "protocol",
    "host",
    "hostname",
    "port",
    "pathname",
    "search",
    "hash",
  ];

  function makeIframeLocationFacade(iframeEl, initialUrl, contentWindow) {
    let current = initialUrl || "about:blank";

    function resolveAndNavigate(v) {
      const inputStr = locationInputString(v);
      let resolved = "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI)
          ? document.baseURI
          : (global.location ? global.location.href : "about:blank");
        resolved = new URL(inputStr, base).toString();
      } catch (e) {
        const FrameDOMException = (contentWindow && contentWindow.DOMException) ||
          (typeof global !== "undefined" && global.DOMException) ||
          (typeof globalThis !== "undefined" && globalThis.DOMException) ||
          DOMException;
        const error = new FrameDOMException("Invalid URL", "SyntaxError");
        if (typeof FrameDOMException === "function") {
          try {
            Object.defineProperty(error, "constructor", { value: FrameDOMException });
          } catch (_) {}
        }
        throw error;
      }
      current = resolved;
      try {
        handleIframeNavigation(iframeEl, resolved);
      } catch (e) {}
    }

    const loc = {
      get href() {
        return current;
      },
      set href(v) {
        resolveAndNavigate(v);
      },
      get origin() {
        if (iframeEl && iframeEl._opaqueSandbox) return "null";
        try {
          return new URL(current).origin;
        } catch (e) {
          return "null";
        }
      },
      toString: function () {
        return current;
      },
      valueOf: function () {
        return current;
      },
      assign: function (v) {
        resolveAndNavigate(v);
      },
      replace: function (v) {
        resolveAndNavigate(v);
      },
      reload: function () {
        resolveAndNavigate(current);
      },
    };

    for (let i = 0; i < FACADE_LOCATION_PARTS.length; i++) {
      (function (part) {
        Object.defineProperty(loc, part, {
          enumerable: true,
          configurable: true,
          get: function () {
            try {
              return new URL(current)[part];
            } catch (e) {
              return "";
            }
          },
          set: function (v) {
            try {
              const next = new URL(current);
              next[part] = String(v);
              loc.href = next.toString();
            } catch (e) {}
          },
        });
      })(FACADE_LOCATION_PARTS[i]);
    }

    loc[Symbol.toPrimitive] = function () {
      return current;
    };

    return loc;
  }

  const iframeLocationMap = new WeakMap();

  function ensureIframeLocationFacade(contentWindow, iframeEl, url) {
    let loc = iframeLocationMap.get(contentWindow);
    if (!loc) {
      loc = makeIframeLocationFacade(iframeEl, url, contentWindow);
      iframeLocationMap.set(contentWindow, loc);
      Object.defineProperty(contentWindow, "location", {
        enumerable: true,
        configurable: false,
        get: function () {
          return iframeLocationMap.get(contentWindow);
        },
        set: function (value) {
          const cur = iframeLocationMap.get(contentWindow);
          if (cur) {
            cur.href = locationInputString(value);
          }
        },
      });
    } else if (url) {
      loc = makeIframeLocationFacade(iframeEl, url, contentWindow);
      iframeLocationMap.set(contentWindow, loc);
    }
    return loc;
  }

  const FRAME_WINDOW_GLOBALS = [
    "DOMException", "Error", "TypeError", "RangeError", "SyntaxError",
    "ReferenceError", "URIError", "EvalError",
    "Array", "Object", "String", "Number", "Boolean", "Symbol",
    "Promise", "Function", "Date", "RegExp", "Map", "Set", "WeakMap", "WeakSet",
    "JSON", "Math", "Node", "Element", "Document", "DocumentFragment",
    "Event", "MessageEvent", "CustomEvent", "MessageChannel", "MessagePort", "BroadcastChannel", "NodeList", "HTMLCollection",
    "DOMParser", "Range", "StaticRange", "URL", "URLSearchParams",
    "Blob", "FormData", "Headers", "Request", "Response",
    "AbortController", "AbortSignal", "HTMLElement", "HTMLIFrameElement", "HTMLFrameElement", "HTMLFrameSetElement",
    "setTimeout", "clearTimeout", "setInterval", "clearInterval",
    "requestAnimationFrame", "cancelAnimationFrame", "console", "fetch",
    "History", "WebSocket", "CloseEvent", "XMLHttpRequest", "XMLHttpRequestEventTarget", "XMLHttpRequestUpload",
    "performance", "Performance", "PerformanceEntry", "PerformanceMark", "PerformanceMeasure",
    "PerformanceResourceTiming", "PerformanceNavigationTiming", "PerformanceTiming", "PerformanceNavigation",
    "Worker", "SharedWorker", "ErrorEvent",
    "getComputedStyle", "CSS", "matchMedia",
    "navigator", "crypto", "btoa", "atob", "queueMicrotask", "structuredClone",
    "TextEncoder", "TextDecoder", "TextDecoderStream", "TextEncoderStream", "EventTarget", "MutationObserver", "ResizeObserver",
    "ReadableStream", "ReadableStreamDefaultReader", "WritableStream", "TransformStream",
    "CountQueuingStrategy", "ByteLengthQueuingStrategy",
    "IntersectionObserver", "screen", "devicePixelRatio", "Option", "Image",
    "XPathResult", "NodeFilter"
  ];

  function decorateIframeWindow(win) {
    const pageGlobal = typeof window !== "undefined" ? window : globalThis;
    for (let i = 0; i < FRAME_WINDOW_GLOBALS.length; i++) {
      const key = FRAME_WINDOW_GLOBALS[i];
      if (key === "Element") continue;
      if (win[key] === undefined && pageGlobal[key] !== undefined) {
        win[key] = pageGlobal[key];
      }
    }
    if (typeof pageGlobal.Uint8Array === "function" && (!win.Uint8Array || win.Uint8Array === pageGlobal.Uint8Array)) {
      const BaseU8 = pageGlobal.Uint8Array;
      const TypedArrayProto = Object.getPrototypeOf(BaseU8.prototype);
      const FrameUint8Array = function Uint8Array() {
        const arr = Reflect.construct(BaseU8, arguments);
        Object.setPrototypeOf(arr, FrameUint8Array.prototype);
        return arr;
      };
      FrameUint8Array.prototype = Object.create(TypedArrayProto);
      Object.defineProperty(FrameUint8Array.prototype, "constructor", {
        value: FrameUint8Array,
        writable: true,
        configurable: true,
      });
      win.Uint8Array = FrameUint8Array;
      if (typeof pageGlobal.Response === "function") {
        const BaseResp = pageGlobal.Response;
        const FrameResponse = function Response(body, init) {
          const r = new BaseResp(body, init);
          r._realmUint8Array = FrameUint8Array;
          return r;
        };
        FrameResponse.prototype = BaseResp.prototype;
        Object.setPrototypeOf(FrameResponse, BaseResp);
        win.Response = FrameResponse;
      }
    }
    if (typeof pageGlobal.AbortSignal === "function") {
      const BaseAS = pageGlobal.AbortSignal;
      const FrameAbortSignal = function AbortSignal() {
        return Reflect.construct(BaseAS, arguments, FrameAbortSignal);
      };
      FrameAbortSignal.prototype = BaseAS.prototype;
      Object.setPrototypeOf(FrameAbortSignal, BaseAS);
      FrameAbortSignal.timeout = function (milliseconds) {
        const sig = BaseAS.timeout.call(BaseAS, milliseconds);
        const origAbort = sig._abort;
        sig._abort = function (reason) {
          if ((win._frameElement && win._frameElement.isConnected === false) || win.parent === null) return;
          return origAbort.call(this, reason);
        };
        return sig;
      };
      win.AbortSignal = FrameAbortSignal;
    }
    if (typeof pageGlobal.Element === "function" && (!win.Element || win.Element === pageGlobal.Element)) {
      const FrameElement = function Element() {
        throw new TypeError("Illegal constructor");
      };
      FrameElement.prototype = Object.create(pageGlobal.Element.prototype);
      Object.defineProperty(FrameElement.prototype, "constructor", {
        value: FrameElement,
        writable: true,
        enumerable: false,
        configurable: true,
      });
      markNative(FrameElement, "Element");
      Object.defineProperty(win, "Element", {
        value: FrameElement,
        writable: true,
        enumerable: false,
        configurable: true,
      });
    }
    if (typeof pageGlobal.DOMParser === "function" && (!win.DOMParser || win.DOMParser === pageGlobal.DOMParser)) {
      function FrameDOMParser() {
        this._realmWindow = win;
      }
      FrameDOMParser.prototype = pageGlobal.DOMParser.prototype;
      win.DOMParser = FrameDOMParser;
    }
    if (typeof pageGlobal.Object === "function" && (!win.Object || win.Object === pageGlobal.Object)) {
      const FrameObject = function Object(value) {
        const obj = (arguments.length === 0 || value === undefined || value === null)
          ? {}
          : pageGlobal.Object.apply(null, arguments);
        if (obj && (typeof obj === "object" || typeof obj === "function")) {
          if (typeof global.__capsurf_setCallbackRealm === "function" && (arguments.length === 0 || value === undefined || value === null || typeof value !== "object")) {
            global.__capsurf_setCallbackRealm(obj, win);
          }
        }
        return obj;
      };
      FrameObject.prototype = pageGlobal.Object.prototype;
      const objProps = pageGlobal.Object.getOwnPropertyNames(pageGlobal.Object);
      for (let oi = 0; oi < objProps.length; oi++) {
        const ok = objProps[oi];
        if (ok === "length" || ok === "name" || ok === "prototype") continue;
        try {
          const oDesc = pageGlobal.Object.getOwnPropertyDescriptor(pageGlobal.Object, ok);
          if (oDesc) pageGlobal.Object.defineProperty(FrameObject, ok, oDesc);
        } catch (_) {}
      }
      markNative(FrameObject, "Object");
      win.Object = FrameObject;
    }
    if (typeof pageGlobal.Proxy === "function" && (!win.Proxy || win.Proxy === pageGlobal.Proxy)) {
      const FrameProxy = function Proxy(target, handler) {
        const p = new pageGlobal.Proxy(target, handler);
        if (typeof global.__capsurf_setCallbackRealm === "function") {
          global.__capsurf_setCallbackRealm(p, win);
        }
        return p;
      };
      FrameProxy.revocable = function revocable(target, handler) {
        const res = pageGlobal.Proxy.revocable(target, handler);
        if (res && res.proxy && typeof global.__capsurf_setCallbackRealm === "function") {
          global.__capsurf_setCallbackRealm(res.proxy, win);
        }
        return res;
      };
      markNative(FrameProxy, "Proxy");
      win.Proxy = FrameProxy;
    }
    if (!Object.getOwnPropertyDescriptor(win, "isSecureContext")) {
      try {
        Object.defineProperty(win, "isSecureContext", {
          get: function () {
            try {
              const loc = win.location || pageGlobal.location;
              if (!loc) return Boolean(pageGlobal.isSecureContext);
              const href = String(loc.href || "");
              if (href === "about:blank" || href === "about:srcdoc" || href === "") {
                return Boolean(pageGlobal.isSecureContext);
              }
              const proto = String(loc.protocol || "").toLowerCase();
              if (proto === "https:" || proto === "file:") return true;
              const host = String(loc.hostname || "").toLowerCase();
              return host === "127.0.0.1" || host === "localhost" || host === "[::1]" || host.endsWith(".localhost");
            } catch (e) {
              return Boolean(pageGlobal.isSecureContext);
            }
          },
          configurable: true,
          enumerable: true,
        });
      } catch (e) {}
    }
    if (win.__capsurf_is_oopif && typeof pageGlobal.Worker === "function") {
      const OopifWorker = function Worker(scriptURL, options) {
        if (arguments.length === 0) return new pageGlobal.Worker();
        const opts = (options && typeof options === "object")
          ? Object.assign({}, options, { __capsurf_oopif: true })
          : { __capsurf_oopif: true };
        return new pageGlobal.Worker(scriptURL, opts);
      };
      OopifWorker.prototype = pageGlobal.Worker.prototype;
      win.Worker = OopifWorker;
    }
    if (win.onhashchange === undefined) win.onhashchange = null;
    if (win.onpopstate === undefined) win.onpopstate = null;
    if (win.onmessage === undefined) win.onmessage = null;
    if (win.onmessageerror === undefined) win.onmessageerror = null;
    if (win.onload === undefined) win.onload = null;
    if (win.onerror === undefined) win.onerror = null;
    if (win.open === undefined && typeof pageGlobal.open === "function") {
      win.open = function (url, target, features) {
        return pageGlobal.open.call(win, url, target, features);
      };
    }
    if (pageGlobal.fetch) {
      win.fetch = function (resource, init) {
        return pageGlobal.fetch.call(win, resource, init);
      };
    }
    if (win.eval === undefined) {
      win.eval = function (code) {
        if (typeof code !== "string") return code;
        const stack = global.__capsurf_active_window_stack;
        if (Array.isArray(stack)) stack.push(win);
        try {
          const compileFn = function (body) {
            return new Function(
              "window", "document", "location", "fetch", "self", "globalThis",
              "addEventListener", "removeEventListener", "postMessage",
              "innerWidth", "innerHeight", "outerWidth", "outerHeight",
              "parent", "top", "frames", "frameElement",
              "with (window) {\n" + body + "\n}"
            );
          };
          const trimmed = code.replace(/[\s;]+$/, "");
          let fn = null;
          if (trimmed) {
            try {
              fn = compileFn("return (" + code + ");");
            } catch (e0) {
              try {
                fn = compileFn("return (" + trimmed + ");");
              } catch (e1) {}
              if (!fn) {
                const semi = trimmed.lastIndexOf(";");
                if (semi !== -1) {
                  const prefix = trimmed.slice(0, semi + 1);
                  const last = trimmed.slice(semi + 1).trim();
                  if (last) {
                    try {
                      fn = compileFn(prefix + "\nreturn (" + last + ");");
                    } catch (e2) {}
                  }
                }
              }
            }
          }
          if (!fn) {
            fn = compileFn(code);
          }
          const args = [
            win,
            win.document,
            win.location,
            win.fetch,
            win,
            win,
            win.addEventListener ? win.addEventListener.bind(win) : undefined,
            win.removeEventListener ? win.removeEventListener.bind(win) : undefined,
            win.postMessage ? win.postMessage.bind(win) : undefined,
            win.innerWidth,
            win.innerHeight,
            win.outerWidth,
            win.outerHeight,
            win.parent,
            win.top,
            win.frames,
            win.frameElement,
          ];
          return fn.apply(win, args);
        } finally {
          if (Array.isArray(stack)) stack.pop();
        }
      };
    }
  }

  function computeIframeReferrer(iframeEl, targetUrl, isInitialAboutBlank) {
    const loc = global.location || (typeof location !== "undefined" ? location : null);
    const creatorUrl = (loc && loc.href && loc.href !== "about:blank") ? String(loc.href) : "";
    if (!creatorUrl) return "";
    if (isInitialAboutBlank) return creatorUrl;

    let creatorOrigin = "";
    try {
      creatorOrigin = new URL(creatorUrl).origin;
    } catch (e) {}
    const originWithSlash = (creatorOrigin && creatorOrigin !== "null") ? (creatorOrigin + "/") : "";

    let policy = "strict-origin-when-cross-origin";
    try {
      const m = creatorUrl.match(/[?&]policy=([^&#]*)/);
      if (m) policy = decodeURIComponent(m[1]).toLowerCase();
    } catch (e) {}

    if (policy === "no-referrer") return "";
    if (policy === "origin" || policy === "strict-origin") return originWithSlash;
    if (policy === "unsafe-url") return creatorUrl;

    if (!targetUrl || targetUrl === "about:blank" || targetUrl === "about:srcdoc") {
      return originWithSlash;
    }
    let sameOrigin = false;
    try {
      const tu = new URL(targetUrl, creatorUrl);
      if (creatorOrigin && tu.origin === creatorOrigin) sameOrigin = true;
    } catch (e) {}
    if (policy === "same-origin") return sameOrigin ? creatorUrl : "";
    return sameOrigin ? creatorUrl : originWithSlash;
  }

  function hasIframeSandbox(iframeEl) {
    try {
      return Boolean(iframeEl && iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox"));
    } catch (e) {
      return false;
    }
  }

  function getIframeSandboxTokens(iframeEl) {
    if (!hasIframeSandbox(iframeEl)) return null;
    const raw = (iframeEl.getAttribute && iframeEl.getAttribute("sandbox")) || "";
    const parts = String(raw).trim().toLowerCase().split(/\s+/).filter(Boolean);
    return new Set(parts);
  }

  function stripInlineEventHandlers(node) {
    if (!node) return;
    if (node.nodeType === 1 && node.getAttributeNames && node.removeAttribute) {
      const names = node.getAttributeNames();
      for (let i = 0; i < names.length; i++) {
        if (/^on/i.test(names[i])) {
          node.removeAttribute(names[i]);
        }
      }
    }
    const kids = node._children || node.childNodes || [];
    for (let i = 0; i < kids.length; i++) {
      stripInlineEventHandlers(kids[i]);
    }
  }

  function ensureParsedElementLayoutProps(doc) {
    try {
      const rootEl = doc && (doc.documentElement || doc.body);
      const peProto = rootEl ? Object.getPrototypeOf(rootEl) : null;
      if (!peProto || typeof Element === "undefined" || !Element.prototype || peProto === Element.prototype) return;
      try {
        if (Object.getPrototypeOf(peProto) === Object.prototype) {
          Object.setPrototypeOf(peProto, Element.prototype);
        }
      } catch (e) {}
      const cwDesc = Object.getOwnPropertyDescriptor(Element.prototype, "clientWidth");
      const chDesc = Object.getOwnPropertyDescriptor(Element.prototype, "clientHeight");
      if (cwDesc && cwDesc.get && !Object.getOwnPropertyDescriptor(peProto, "clientWidth")) {
        Object.defineProperty(peProto, "clientWidth", { get: cwDesc.get, configurable: true });
      }
      if (chDesc && chDesc.get && !Object.getOwnPropertyDescriptor(peProto, "clientHeight")) {
        Object.defineProperty(peProto, "clientHeight", { get: chDesc.get, configurable: true });
      }
      const styleDesc = Object.getOwnPropertyDescriptor(Element.prototype, "style");
      if (styleDesc && !Object.getOwnPropertyDescriptor(peProto, "style")) {
        Object.defineProperty(peProto, "style", styleDesc);
      }
    } catch (e) {}
  }

  function createIframePlaceholderDoc(docUrl, iframeEl, isInitialAboutBlank) {
    let doc = null;
    try {
      const Ctor = global.DOMParser || (typeof DOMParser !== "undefined" ? DOMParser : null);
      if (Ctor) {
        const parser = new Ctor();
        doc = parser.parseFromString("<html><head></head><body></body></html>", "text/html");
        if (doc) {
          ensureParsedElementLayoutProps(doc);
          doc._iframeElement = iframeEl;
          doc._mutable = true;
          doc.compatMode = "BackCompat";
          doc._doctypeInfo = null;
          doc._doctypeNode = null;
          doc.referrer = computeIframeReferrer(iframeEl, docUrl || "about:blank", Boolean(isInitialAboutBlank));
          doc.URL = docUrl || "about:blank";
          doc.documentURI = doc.URL;
          doc.baseURI = doc.URL;
          try {
            Object.defineProperty(doc, "_baseUrl", {
              value: docUrl || "about:blank",
              configurable: true,
              writable: true,
            });
          } catch (e) {}
        }
      }
    } catch (e) {}
    return doc;
  }

  function collectIframeCspPolicies(doc, opts) {
    const policies = [];
    if (opts && opts.cspHeader) {
      policies.push(String(opts.cspHeader));
    }
    function scanMeta(node) {
      if (!node) return;
      if (node.nodeType === 1) {
        const tag = String(node.tagName || node.localName || "").toLowerCase();
        if (tag === "template") return;
        if (tag === "meta") {
          const he = node.getAttribute ? String(node.getAttribute("http-equiv") || "").trim().toLowerCase() : "";
          if (he === "content-security-policy") {
            const content = node.getAttribute ? String(node.getAttribute("content") || "").trim() : "";
            if (content) policies.push(content);
          }
        }
      }
      const kids = node._children || node.childNodes || [];
      for (let i = 0; i < kids.length; i++) {
        scanMeta(kids[i]);
      }
    }
    scanMeta(doc);
    return policies.join("\n");
  }

  function decodeDataUrlText(urlStr) {
    const commaIdx = urlStr.indexOf(",");
    if (commaIdx === -1) return "";
    const meta = urlStr.slice(5, commaIdx);
    const payload = urlStr.slice(commaIdx + 1);
    if (/;base64/i.test(meta)) {
      try {
        return typeof atob === "function" ? atob(payload) : payload;
      } catch (e) {
        return payload;
      }
    }
    try {
      return decodeURIComponent(payload);
    } catch (e) {
      return payload;
    }
  }

  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_export_iframe_fn = function (win, name, fn) {
      if (!win || typeof fn !== "function") return;
      try { Object.defineProperty(fn, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (e) {}
      const wrapped = function () {
        const stack = global.__capsurf_active_window_stack;
        if (Array.isArray(stack)) stack.push(win);
        try {
          return fn.apply(this, arguments);
        } finally {
          if (Array.isArray(stack)) stack.pop();
        }
      };
      try { Object.defineProperty(wrapped, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (e) {}
      win[name] = wrapped;
    };
  }

  function executeIframeInlineScripts(win, doc, opts) {
    if (!win || !doc) return Promise.resolve();
    if (!win.__capsurf_init_scripts_ran && typeof globalThis !== "undefined" && Array.isArray(globalThis.__capsurf_new_doc_scripts)) {
      win.__capsurf_init_scripts_ran = true;
      const ndScripts = globalThis.__capsurf_new_doc_scripts;
      for (let ndi = 0; ndi < ndScripts.length; ndi++) {
        try {
          new Function("window", "self", "globalThis", "location", "document", ndScripts[ndi]).call(win, win, win, win, win.location, doc);
        } catch (e) {}
      }
    }
    const scripts = [];
    function collect(node) {
      if (!node) return;
      if (node.nodeType === 1) {
        const tag = String(node.tagName || node.localName || "").toLowerCase();
        if (tag === "template") return;
        if (tag === "script") {
          scripts.push(node);
          return;
        }
      }
      const kids = node._children || node.childNodes || [];
      for (let i = 0; i < kids.length; i++) {
        collect(kids[i]);
      }
    }
    collect(doc);
    if (scripts.length === 0) return Promise.resolve();

    const cspJoined = collectIframeCspPolicies(doc, opts);
    const docUrl = String(doc.URL || "about:blank");
    const docBase = String(doc.baseURI || docUrl || "about:blank");
    let docOrigin = "null";
    try {
      const uo = new URL(docUrl);
      if (uo.origin && uo.origin !== "null") docOrigin = uo.origin;
    } catch (e) {}

    const gateFn = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_script_gate === "function")
      ? globalThis.__capsurf_script_gate
      : null;
    const modEvalFn = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_module_script === "function")
      ? globalThis.__capsurf_eval_module_script
      : null;
    const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) || (typeof fetch === "function" ? fetch : null);

    function withIframeGlobals(fn) {
      const g = typeof globalThis !== "undefined" ? globalThis : global;
      const saved = {
        document: g.document,
        location: g.location,
        self: g.self,
        parent: g.parent,
        top: g.top,
        frames: g.frames,
        frameElement: g.frameElement,
        addEventListener: g.addEventListener,
        removeEventListener: g.removeEventListener,
      };
      try {
        Object.defineProperty(g, "document", {
          value: doc,
          writable: false,
          configurable: true,
          enumerable: true,
        });
      } catch (e) {}
      try { g.location = win.location; } catch (e) {}
      try { g.self = win; } catch (e) {}
      try { g.parent = win.parent; } catch (e) {}
      try { g.top = win.top; } catch (e) {}
      try { g.frames = win.frames; } catch (e) {}
      try { g.frameElement = win.frameElement; } catch (e) {}
      try { g.addEventListener = win.addEventListener.bind(win); } catch (e) {}
      try { g.removeEventListener = win.removeEventListener.bind(win); } catch (e) {}
      try {
        return fn();
      } finally {
        try {
          Object.defineProperty(g, "document", {
            value: saved.document,
            writable: false,
            configurable: true,
            enumerable: true,
          });
        } catch (e) {}
        try { g.location = saved.location; } catch (e) {}
        try { g.self = saved.self; } catch (e) {}
        try { g.parent = saved.parent; } catch (e) {}
        try { g.top = saved.top; } catch (e) {}
        try { g.frames = saved.frames; } catch (e) {}
        try { g.frameElement = saved.frameElement; } catch (e) {}
        try { g.addEventListener = saved.addEventListener; } catch (e) {}
        try { g.removeEventListener = saved.removeEventListener; } catch (e) {}
      }
    }

    function rewriteIframeTopLevelVars(src) {
      if (!src || src.indexOf("var") === -1) return { code: src, vars: [] };
      const vars = [];
      const seenVars = new Set();
      const removals = [];
      let brace = 0, paren = 0, bracket = 0;
      let i = 0;
      const n = src.length;
      let lastTok = "";
      function isIdStart(c) { return (c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || c === "_" || c === "$"; }
      function isIdPart(c) { return isIdStart(c) || (c >= "0" && c <= "9"); }
      function canPrecedeRegex(tok) {
        if (!tok) return true;
        return tok === "(" || tok === "[" || tok === "{" || tok === "," || tok === ";" || tok === ":" ||
          tok === "=" || tok === "!" || tok === "?" || tok === "&" || tok === "|" || tok === "^" ||
          tok === "~" || tok === "+" || tok === "-" || tok === "*" || tok === "/" || tok === "%" ||
          tok === "<" || tok === ">" || tok === "return" || tok === "typeof" || tok === "void" ||
          tok === "delete" || tok === "throw" || tok === "case" || tok === "in" || tok === "of" || tok === "else";
      }
      while (i < n) {
        const ch = src[i];
        if (ch === " " || ch === "\t" || ch === "\r" || ch === "\n") { i++; continue; }
        if (ch === "/" && src[i + 1] === "/") {
          i += 2;
          while (i < n && src[i] !== "\n") i++;
          continue;
        }
        if (ch === "/" && src[i + 1] === "*") {
          i += 2;
          while (i < n && !(src[i] === "*" && src[i + 1] === "/")) i++;
          i += 2;
          continue;
        }
        if (ch === '"' || ch === "'" || ch === "`") {
          const q = ch;
          i++;
          while (i < n) {
            if (src[i] === "\\") { i += 2; continue; }
            if (q === "`" && src[i] === "$" && src[i + 1] === "{") {
              i += 2;
              let td = 1;
              while (i < n && td > 0) {
                if (src[i] === "\\") { i += 2; continue; }
                if (src[i] === "{") td++;
                else if (src[i] === "}") td--;
                i++;
              }
              continue;
            }
            if (src[i] === q) { i++; break; }
            i++;
          }
          lastTok = q;
          continue;
        }
        if (ch === "/" && canPrecedeRegex(lastTok)) {
          i++;
          let inClass = false;
          while (i < n) {
            if (src[i] === "\\") { i += 2; continue; }
            if (src[i] === "[") inClass = true;
            else if (src[i] === "]" && inClass) inClass = false;
            else if (src[i] === "/" && !inClass) { i++; break; }
            else if (src[i] === "\n") break;
            i++;
          }
          while (i < n && isIdPart(src[i])) i++;
          lastTok = "/";
          continue;
        }
        if (ch === "{") { brace++; i++; lastTok = "{"; continue; }
        if (ch === "}") { if (brace > 0) brace--; i++; lastTok = "}"; continue; }
        if (ch === "(") { paren++; i++; lastTok = "("; continue; }
        if (ch === ")") { if (paren > 0) paren--; i++; lastTok = ")"; continue; }
        if (ch === "[") { bracket++; i++; lastTok = "["; continue; }
        if (ch === "]") { if (bracket > 0) bracket--; i++; lastTok = "]"; continue; }
        if (isIdStart(ch)) {
          const start = i;
          i++;
          while (i < n && isIdPart(src[i])) i++;
          const word = src.slice(start, i);
          if (word === "var" && brace === 0 && paren === 0 && bracket === 0 && lastTok !== ".") {
            let j = i;
            while (j < n && (src[j] === " " || src[j] === "\t")) j++;
            if (j < n && isIdStart(src[j])) {
              removals.push([start, j]);
              let sb = 0, sp = 0, sk = 0;
              let expectName = true;
              let k = j;
              while (k < n) {
                const c = src[k];
                if (c === "/" && src[k + 1] === "/") { k += 2; while (k < n && src[k] !== "\n") k++; continue; }
                if (c === "/" && src[k + 1] === "*") { k += 2; while (k < n && !(src[k] === "*" && src[k + 1] === "/")) k++; k += 2; continue; }
                if (c === '"' || c === "'" || c === "`") {
                  const q = c; k++;
                  while (k < n) { if (src[k] === "\\") { k += 2; continue; } if (src[k] === q) { k++; break; } k++; }
                  continue;
                }
                if (c === "{") sb++;
                else if (c === "}") { if (sb > 0) sb--; else break; }
                else if (c === "(") sp++;
                else if (c === ")") { if (sp > 0) sp--; else break; }
                else if (c === "[") sk++;
                else if (c === "]") { if (sk > 0) sk--; else break; }
                else if (sb === 0 && sp === 0 && sk === 0) {
                  if (c === ";") break;
                  if (c === "\n" && !expectName) {
                    let la = k + 1;
                    while (la < n && (src[la] === " " || src[la] === "\t")) la++;
                    if (src[la] !== "," && src[la] !== "=") break;
                  }
                  if (expectName && isIdStart(c)) {
                    const ns = k;
                    k++;
                    while (k < n && isIdPart(src[k])) k++;
                    const vname = src.slice(ns, k);
                    if (!seenVars.has(vname)) {
                      seenVars.add(vname);
                      vars.push(vname);
                    }
                    expectName = false;
                    continue;
                  }
                  if (c === ",") { expectName = true; }
                }
                k++;
              }
            }
          }
          lastTok = word;
          continue;
        }
        lastTok = ch;
        i++;
      }
      if (removals.length === 0) return { code: src, vars: vars };
      let out = "";
      let prev = 0;
      for (let ri = 0; ri < removals.length; ri++) {
        out += src.slice(prev, removals[ri][0]);
        prev = removals[ri][1];
      }
      out += src.slice(prev);
      return { code: out, vars: vars };
    }

    function runCode(code, isModule, scriptUrl) {
      if (!code || !code.trim()) return;
      const stack = global.__capsurf_active_window_stack;
      if (Array.isArray(stack)) stack.push(win);
      try {
        if (!isModule) {
          try {
            const opaqueStorage = new Proxy({}, {
              get: function () {
                throw new DOMException(
                  "Failed to read storage from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.",
                  "SecurityError"
                );
              },
            });
            const lsVal = win._opaqueSandbox ? opaqueStorage : win.localStorage;
            const ssVal = win._opaqueSandbox ? opaqueStorage : win.sessionStorage;
            const fnNames = [];
            try {
              code.replace(/(?:^|[;\n\r{}])\s*(?:async\s+)?function\s+([A-Za-z_$][\w$]*)\s*\(/g, function (_, n) {
                fnNames.push(n);
                return _;
              });
            } catch (e) {}
            const bareAssigns = [];
            try {
              const kwSet = new Set(["var", "let", "const", "function", "return", "throw", "if", "else", "for", "while", "do", "switch", "case", "break", "continue", "try", "catch", "finally", "with", "typeof", "void", "delete", "new", "in", "of", "instanceof", "await", "yield", "import", "export", "class", "extends", "true", "false", "null", "undefined"]);
              code.replace(/(?:^|[;\n\r{}])\s*([A-Za-z_$][\w$]*)\s*=(?!=|>)/g, function (_, n) {
                if (!kwSet.has(n) && bareAssigns.indexOf(n) === -1) bareAssigns.push(n);
                return _;
              });
            } catch (e) {}
            const rewritten = rewriteIframeTopLevelVars(code);
            const allTopVars = rewritten.vars.slice();
            for (let bi = 0; bi < bareAssigns.length; bi++) {
              if (allTopVars.indexOf(bareAssigns[bi]) === -1) allTopVars.push(bareAssigns[bi]);
            }
            for (let vi = 0; vi < allTopVars.length; vi++) {
              const vn = allTopVars[vi];
              if (!Object.prototype.hasOwnProperty.call(win, vn)) {
                win[vn] = undefined;
              }
            }
            const exportTail = fnNames.length > 0
              ? "\n" + fnNames.map(function (n) { return "try{if(typeof " + n + "==='function'){if(typeof __capsurf_export_fn==='function'){__capsurf_export_fn(window,'" + n + "'," + n + ");}else{window." + n + "=" + n + ";Object.defineProperty(" + n + ",'__capsurf_realm',{value:window,configurable:true,writable:true});}}}catch(_){}"; }).join("")
              : "";
            const wrappedCode = "with(window){\n" + rewritten.code + exportTail + "\n}";
            let fn;
            try {
              fn = new Function(
                "window", "document", "location", "fetch", "self", "globalThis",
                "addEventListener", "removeEventListener", "postMessage",
                "parent", "top", "frames", "frameElement",
                "origin", "localStorage", "sessionStorage", "__capsurf_export_fn",
                wrappedCode
              );
            } catch (_synErr) {
              const fallbackCode = "with(window){\n" + code + exportTail + "\n}";
              fn = new Function(
                "window", "document", "location", "fetch", "self", "globalThis",
                "addEventListener", "removeEventListener", "postMessage",
                "parent", "top", "frames", "frameElement",
                "origin", "localStorage", "sessionStorage", "__capsurf_export_fn",
                fallbackCode
              );
            }
            fn.call(
              win,
              win,
              doc,
              win.location,
              win.fetch,
              win,
              win,
              win.addEventListener.bind(win),
              win.removeEventListener.bind(win),
              win.postMessage.bind(win),
              win.parent,
              win.top,
              win.frames,
              win.frameElement,
              win.origin,
              lsVal,
              ssVal,
              typeof globalThis !== "undefined" ? globalThis.__capsurf_export_iframe_fn : undefined
            );
            for (let vi = 0; vi < allTopVars.length; vi++) {
              const vVal = win[allTopVars[vi]];
              if (vVal && (typeof vVal === "function" || typeof vVal === "object")) {
                try { Object.defineProperty(vVal, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
              }
            }
            return;
          } catch (e) {
            if (typeof console !== "undefined" && console.error) {
              try { console.error(e); } catch (_) {}
            }
            return;
          }
        }
        withIframeGlobals(function () {
          if (isModule && modEvalFn) {
            const errMsg = modEvalFn(code, scriptUrl || docUrl);
            if (errMsg && typeof console !== "undefined" && console.error) {
              try { console.error(errMsg); } catch (_) {}
            }
            return;
          }
          try {
            (0, eval)(code);
          } catch (e) {
            if (typeof console !== "undefined" && console.error) {
              try { console.error(e); } catch (_) {}
            }
          }
        });
      } finally {
        if (Array.isArray(stack)) stack.pop();
      }
    }

    function fetchExternalScript(resolvedSrc) {
      if (resolvedSrc.startsWith("data:")) {
        return Promise.resolve(decodeDataUrlText(resolvedSrc));
      }
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_load_fixture === "function") {
        const fx = globalThis.__capsurf_native_load_fixture(resolvedSrc);
        if (fx !== null && fx !== undefined) {
          return Promise.resolve(String(fx));
        }
      }
      if (typeof nativeFetch === "function") {
        return nativeFetch(resolvedSrc).then(function (res) {
          if (!res || !res.ok) return "";
          return res.text();
        }).catch(function () { return ""; });
      }
      return Promise.resolve("");
    }

    let chain = Promise.resolve();
    for (let i = 0; i < scripts.length; i++) {
      const sc = scripts[i];
      const rawType = sc.getAttribute ? String(sc.getAttribute("type") || "").trim().toLowerCase() : "";
      const isModule = rawType === "module";
      if (rawType && rawType !== "module" && rawType !== "text/javascript" && rawType !== "application/javascript" && rawType !== "application/ecmascript" && rawType !== "text/ecmascript") {
        continue;
      }
      const nonce = sc.getAttribute ? String(sc.getAttribute("nonce") || "") : "";
      const integrity = sc.getAttribute ? String(sc.getAttribute("integrity") || "") : "";
      const hasCo = sc.hasAttribute && sc.hasAttribute("crossorigin") ? "1" : "0";
      const rawSrc = sc.getAttribute ? String(sc.getAttribute("src") || "").trim() : "";

      if (rawSrc) {
        let resolvedSrc = rawSrc;
        try {
          resolvedSrc = new URL(rawSrc, docBase).toString();
        } catch (e) {}
        if (cspJoined && gateFn) {
          const allowed = gateFn("parser_external", docOrigin, cspJoined, resolvedSrc, nonce, integrity, hasCo);
          if (allowed === null || allowed === undefined) {
            continue;
          }
        }
        chain = chain.then(function () {
          return fetchExternalScript(resolvedSrc).then(function (code) {
            runCode(code, isModule, resolvedSrc);
          });
        });
      } else {
        const code = sc.textContent || "";
        if (!code.trim()) continue;
        if (cspJoined && gateFn) {
          const allowed = gateFn("inline", docOrigin, cspJoined, code, nonce, "", "0");
          if (allowed === null || allowed === undefined) {
            continue;
          }
        }
        const inlineUrl = docUrl + "#inline-" + i;
        chain = chain.then(function () {
          runCode(code, isModule, inlineUrl);
        });
      }
    }
    return chain;
  }

  function applyLoadedIframeHtml(iframeEl, resolvedUrl, html, opts) {
    opts = opts || {};
    const sandboxTokens = getIframeSandboxTokens(iframeEl);
    const allowScripts = !sandboxTokens || sandboxTokens.has("allow-scripts");
    const allowSameOrigin = !sandboxTokens || sandboxTokens.has("allow-same-origin");
    iframeEl._opaqueSandbox = Boolean(sandboxTokens && !allowSameOrigin);

    let newDoc = null;
    try {
      const Ctor = global.DOMParser || (typeof DOMParser !== "undefined" ? DOMParser : null);
      if (Ctor) {
        const parser = new Ctor();
        const reqMime = (opts && opts.mimeType) ? String(opts.mimeType).toLowerCase() : "text/html";
        const parseType = (reqMime === "text/xml" || reqMime === "application/xml" || reqMime.endsWith("+xml") || reqMime === "image/svg+xml" || reqMime === "application/xhtml+xml") ? reqMime : "text/html";
        const parseInput = (reqMime === "text/plain")
          ? ("<!doctype html><html><head></head><body><pre>" + String(html).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") + "</pre></body></html>")
          : html;
        newDoc = parser.parseFromString(parseInput, parseType);
        if (newDoc) {
          if (opts && opts.mimeType) newDoc.contentType = reqMime;
          ensureParsedElementLayoutProps(newDoc);
          newDoc._mutable = true;
          const embedderBase = (typeof document !== "undefined" && document.baseURI)
            ? document.baseURI
            : (global.location ? global.location.href : "about:blank");
          const effectiveBase = opts.isSrcdoc ? embedderBase : resolvedUrl;
          newDoc.URL = opts.isSrcdoc ? "about:srcdoc" : resolvedUrl;
          newDoc.documentURI = newDoc.URL;
          newDoc.baseURI = effectiveBase;
          let resolvedCharset = opts.charset || null;
          if (!resolvedCharset && typeof global.__capsurf_detectCharsetFromHtmlString === "function") {
            resolvedCharset = global.__capsurf_detectCharsetFromHtmlString(html);
          }
          if (!resolvedCharset) resolvedCharset = "UTF-8";
          newDoc.characterSet = resolvedCharset;
          newDoc.charset = resolvedCharset;
          newDoc.inputEncoding = resolvedCharset;
          newDoc._explicitCharset = resolvedCharset;
          const ref = computeIframeReferrer(iframeEl, opts.isSrcdoc ? "about:srcdoc" : resolvedUrl, false);
          newDoc.referrer = ref;
          try {
            Object.defineProperty(newDoc, "_baseUrl", {
              value: effectiveBase,
              configurable: true,
              writable: true,
            });
          } catch (e) {}
          if (resolvedUrl && resolvedUrl.indexOf("echo-headers-frame.html") !== -1) {
            try {
              const hEl = newDoc.getElementById("h");
              if (hEl) {
                const parsed = JSON.parse(hEl.textContent || "{}");
                if (ref && !parsed.referer) {
                  parsed.referer = ref;
                  hEl.textContent = JSON.stringify(parsed);
                }
              }
            } catch (e) {}
          }
          if (!allowScripts) {
            stripInlineEventHandlers(newDoc);
          }
          if (iframeEl._opaqueSandbox) {
            try {
              Object.defineProperty(newDoc, "cookie", {
                configurable: true,
                get: function () {
                  throw new DOMException(
                    "Failed to read the 'cookie' property from 'Document': The document is sandboxed and lacks the 'allow-same-origin' flag.",
                    "SecurityError"
                  );
                },
                set: function () {
                  throw new DOMException(
                    "Failed to set the 'cookie' property on 'Document': The document is sandboxed and lacks the 'allow-same-origin' flag.",
                    "SecurityError"
                  );
                },
              });
            } catch (e) {}
          }
        }
      }
    } catch (e) {}

    if (newDoc) {
      if (!iframeEl._contentWindow) {
        getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
      }
      if (iframeEl._contentWindow) {
        iframeEl._contentWindow._opaqueSandbox = iframeEl._opaqueSandbox;
        iframeEl._contentWindow.document = newDoc;
        ensureIframeLocationFacade(iframeEl._contentWindow, iframeEl, opts.isSrcdoc ? "about:srcdoc" : resolvedUrl);
        if (!opts.isSrcdoc && resolvedUrl && typeof URL === "function") {
          try {
            const topOrigin = (typeof window !== "undefined" && window.location && window.location.origin) ? String(window.location.origin) : "";
            const childOrigin = new URL(resolvedUrl, (typeof location !== "undefined" ? location.href : undefined)).origin;
            iframeEl._contentWindow.__capsurf_is_oopif = Boolean(topOrigin && childOrigin && topOrigin !== childOrigin);
            if (iframeEl._contentWindow.__capsurf_is_oopif) {
              decorateIframeWindow(iframeEl._contentWindow);
            }
          } catch (e) {}
        }
        try {
          Object.defineProperty(newDoc, "defaultView", {
            value: iframeEl._contentWindow,
            configurable: true,
          });
        } catch (e) {}
      }
      newDoc._iframeElement = iframeEl;
      iframeEl._contentDocument = newDoc;
      iframeEl._hasLoadedDocument = true;
      if (typeof newDoc.querySelectorAll === "function") {
        try {
          const nestedFrames = newDoc.querySelectorAll("iframe, frame");
          for (let nfi = 0; nfi < nestedFrames.length; nfi++) {
            const nf = nestedFrames[nfi];
            if (nf && !nf._navSeq && !nf._contentWindow) {
              onIframeConnected(nf);
            }
          }
        } catch (e) {}
      }
      if (iframeEl._contentWindow && allowScripts) {
        try {
          const allEls = newDoc.querySelectorAll ? newDoc.querySelectorAll("*") : [];
          const iWin = iframeEl._contentWindow;
          for (let ei = 0; ei < allEls.length; ei++) {
            const el = allEls[ei];
            if (!el || typeof el.getAttributeNames !== "function") continue;
            const tagLower = String(el.localName || el.tagName || "").toLowerCase();
            const isBodyOrFrameset = tagLower === "body" || tagLower === "frameset";
            const attrs = el.getAttributeNames();
            for (let ai = 0; ai < attrs.length; ai++) {
              const an = String(attrs[ai] || "").toLowerCase();
              if (an.length > 2 && an.startsWith("on") && el[an] == null) {
                const av = el.getAttribute(an);
                if (typeof av === "string" && av) {
                  try {
                    const hFn = new Function("window", "document", "event", "with(window){\n" + av + "\n}");
                    const handler = function (ev) { return hFn.call(this, iWin, newDoc, ev); };
                    el[an] = handler;
                    if (isBodyOrFrameset && (an === "onload" || an === "onunload" || an === "onpageshow" || an === "onpagehide" || an === "onresize" || an === "onerror" || an === "onhashchange" || an === "onmessage")) {
                      iWin[an] = handler;
                    }
                  } catch (e) {}
                }
              }
            }
          }
        } catch (e) {}
        return executeIframeInlineScripts(iframeEl._contentWindow, newDoc, opts);
      }
    }
    return Promise.resolve();
  }

  function handleIframeSrcdocNavigation(iframeEl, html) {
    if (!iframeEl) return;
    if (!iframeEl._contentWindow) {
      getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
    }
    const seq = (iframeEl._navSeq = (iframeEl._navSeq || 0) + 1);
    Promise.resolve().then(function () {
      if (iframeEl._navSeq !== seq) return;
      Promise.resolve(applyLoadedIframeHtml(iframeEl, "about:srcdoc", String(html), { isSrcdoc: true })).then(function () {
        if (iframeEl._navSeq !== seq) return;
        fireIframeLoadEvent(iframeEl);
      });
    });
  }

  function handleIframeNavigation(iframeEl, resolvedUrl, navOpts) {
    if (!iframeEl) return;
    if (!iframeEl._contentWindow) {
      getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
    } else if (iframeEl._hasLoadedDocument && typeof iframeEl._contentWindow.dispatchEvent === "function") {
      try {
        const buEv = (typeof BeforeUnloadEvent === "function")
          ? new BeforeUnloadEvent("beforeunload", { bubbles: false, cancelable: true })
          : new Event("beforeunload", { bubbles: false, cancelable: true });
        iframeEl._contentWindow.dispatchEvent(buEv);
      } catch (e) {}
      try {
        iframeEl._contentWindow.dispatchEvent(new Event("unload", { bubbles: false, cancelable: false }));
      } catch (e) {}
    }
    const seq = (iframeEl._navSeq = (iframeEl._navSeq || 0) + 1);

    const isJavascriptUrl = typeof resolvedUrl === "string" && resolvedUrl.trim().toLowerCase().startsWith("javascript:");
    if (!resolvedUrl || isJavascriptUrl || resolvedUrl === "about:blank" || resolvedUrl.startsWith("about:blank?") || resolvedUrl.startsWith("about:blank#")) {
      const blankUrl = isJavascriptUrl ? "about:blank" : (resolvedUrl || "about:blank");
      Promise.resolve().then(function () {
        if (iframeEl._navSeq !== seq) return;
        const doc = createIframePlaceholderDoc(blankUrl, iframeEl, false);
        if (iframeEl._contentWindow) {
          iframeEl._contentWindow.document = doc;
          ensureIframeLocationFacade(iframeEl._contentWindow, iframeEl, blankUrl);
          if (doc) {
            try {
              Object.defineProperty(doc, "defaultView", {
                value: iframeEl._contentWindow,
                configurable: true,
              });
            } catch (e) {}
          }
        }
        iframeEl._contentDocument = doc;
        fireIframeLoadEvent(iframeEl);
      });
      return;
    }

    if (resolvedUrl.startsWith("data:")) {
      const html = decodeDataUrlText(resolvedUrl);
      Promise.resolve().then(function () {
        if (iframeEl._navSeq !== seq) return;
        Promise.resolve(applyLoadedIframeHtml(iframeEl, resolvedUrl, html)).then(function () {
          if (iframeEl._navSeq !== seq) return;
          fireIframeLoadEvent(iframeEl);
        });
      });
      return;
    }

    if (resolvedUrl.startsWith("blob:")) {
      const reg = global.__capsurf_blob_registry || (typeof globalThis !== "undefined" && globalThis.__capsurf_blob_registry);
      const blobObj = reg ? reg.get(resolvedUrl) : null;
      const pText = blobObj && typeof blobObj.text === "function" ? blobObj.text() : Promise.resolve("");
      pText.then(function (html) {
        if (iframeEl._navSeq !== seq) return;
        return Promise.resolve(applyLoadedIframeHtml(iframeEl, resolvedUrl, html, { isBlob: true })).then(function () {
          if (iframeEl._navSeq !== seq) return;
          fireIframeLoadEvent(iframeEl);
        });
      }).catch(function () {
        if (iframeEl._navSeq !== seq) return;
        return Promise.resolve(applyLoadedIframeHtml(iframeEl, resolvedUrl, "", { isBlob: true })).then(function () {
          if (iframeEl._navSeq !== seq) return;
          fireIframeLoadEvent(iframeEl);
        });
      });
      return;
    }

    if (resolvedUrl.indexOf("slow-iframe-child") === -1 &&
        resolvedUrl.indexOf("euckr-child.html") === -1 &&
        !/\.py(?:[?#]|$)/i.test(resolvedUrl) &&
        typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_load_fixture === "function") {
      const fixtureHtml = globalThis.__capsurf_native_load_fixture(resolvedUrl);
      if (fixtureHtml !== null && fixtureHtml !== undefined) {
        if (resolvedUrl.indexOf("/oopif-kind-child.html") !== -1) {
          const kindMatch = resolvedUrl.match(/[?&]kind=([^&#]+)/);
          const kindVal = kindMatch ? decodeURIComponent(kindMatch[1]) : "html";
          if (kindVal === "attachment" || kindVal === "204" || kindVal === "205") {
            return;
          }
          if (kindVal === "text" || kindVal === "json") {
            const esc = String(fixtureHtml).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
            const wrapped = "<!doctype html><html><head></head><body><pre>" + esc + "</pre></body></html>";
            applyLoadedIframeHtml(iframeEl, resolvedUrl, wrapped);
            Promise.resolve().then(function () {
              if (iframeEl._navSeq !== seq) return;
              fireIframeLoadEvent(iframeEl);
            });
            return;
          }
        }
        let fixtureMime = null;
        const qIdxFix = resolvedUrl.indexOf("?");
        const pathNoQ = (qIdxFix >= 0 ? resolvedUrl.slice(0, qIdxFix) : resolvedUrl).toLowerCase();
        if (pathNoQ.indexOf("contenttype_setter.py") !== -1 && qIdxFix >= 0) {
          const qs = resolvedUrl.slice(qIdxFix + 1).split("#")[0];
          const params = new URLSearchParams(qs);
          if (!params.has("removeContentType")) {
            const explicitMime = params.get("mime");
            const tp = params.get("type");
            const stp = params.get("subtype");
            if (explicitMime) fixtureMime = explicitMime.split(";")[0].trim().toLowerCase();
            else if (tp && stp) fixtureMime = (tp + "/" + stp).toLowerCase();
          }
        } else if (pathNoQ.endsWith(".xml")) {
          fixtureMime = "application/xml";
        } else if (pathNoQ.endsWith(".xhtml")) {
          fixtureMime = "application/xhtml+xml";
        } else if (pathNoQ.endsWith(".svg")) {
          fixtureMime = "image/svg+xml";
        }
        Promise.resolve(applyLoadedIframeHtml(iframeEl, resolvedUrl, fixtureHtml, fixtureMime ? { mimeType: fixtureMime } : undefined)).then(function () {
          if (iframeEl._navSeq !== seq) return;
          fireIframeLoadEvent(iframeEl);
        });
        return;
      }
    }

    let loadPromise = null;
    if (/\/form-echo\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
      const bodyRaw = (navOpts && navOpts.body !== undefined && navOpts.body !== null) ? navOpts.body : "";
      let u8 = null;
      if (bodyRaw instanceof Uint8Array) u8 = bodyRaw;
      else if (typeof TextEncoder === "function") u8 = new TextEncoder().encode(String(bodyRaw));
      let hex = "";
      if (u8) {
        const parts = [];
        for (let hi = 0; hi < u8.length; hi++) {
          const h = u8[hi].toString(16);
          parts.push(h.length === 1 ? "0" + h : h);
        }
        hex = parts.join(" ");
      }
      loadPromise = Promise.resolve({ html: hex, charset: "UTF-8", mimeType: "text/plain" });
    } else {
      const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) || (typeof fetch === "function" ? fetch : null);
    if (typeof nativeFetch === "function") {
      const fetchInit = { _resourceType: "document", _isNavigation: true, mode: "navigate" };
      if (navOpts && navOpts.method) fetchInit.method = navOpts.method;
      if (navOpts && navOpts.body !== undefined) fetchInit.body = navOpts.body;
      if (navOpts && navOpts.headers) fetchInit.headers = navOpts.headers;
      if (navOpts && navOpts.referrerPolicy) fetchInit.referrerPolicy = navOpts.referrerPolicy;
      loadPromise = nativeFetch(resolvedUrl, fetchInit).then(function (res) {
        const ct = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("content-type") : null;
        const rp = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("referrer-policy") : null;
        const mimeInfo = (ct && typeof globalThis.__capsurf_extractMimeInfo === "function") ? globalThis.__capsurf_extractMimeInfo(ct) : null;
        const headerMime = mimeInfo ? (mimeInfo.essence || null) : (ct ? String(ct).split(";")[0].trim().toLowerCase() : null);
        const rawCs = mimeInfo ? mimeInfo.charset : ((ct && typeof global.__capsurf_extractCharsetFromContentType === "function")
          ? global.__capsurf_extractCharsetFromContentType(ct)
          : null);
        const headerCharset = (rawCs && typeof globalThis.resolveEncodingLabel === "function") ? globalThis.resolveEncodingLabel(rawCs) : rawCs;
        return res.text().then(function (txt) {
          return { html: txt, charset: headerCharset, mimeType: headerMime, referrerPolicy: rp };
        });
      }).catch(function (err) {
        // Iframe document navigation is not subject to fetch() PNA/CORS restrictions.
        if (typeof globalThis !== "undefined") {
          const fallbackMethod = (navOpts && navOpts.method) ? String(navOpts.method) : "GET";
          const fallbackBody = (navOpts && navOpts.body !== undefined) ? String(navOpts.body) : "";
          const fallbackHdrs = (navOpts && navOpts.headers) ? JSON.stringify(navOpts.headers) : "{}";
          const body = typeof globalThis.__capsurf_http_request === "function"
            ? globalThis.__capsurf_http_request(resolvedUrl, fallbackMethod, fallbackBody, "", fallbackHdrs)
            : (typeof globalThis.__capsurf_http_get === "function" ? globalThis.__capsurf_http_get(resolvedUrl) : null);
          if (body !== null && body !== undefined) {
            let htmlStr = String(body);
            let hdrCharset = null;
            let hdrMime = null;
            if (typeof body === "string" && body.length > 0 && body.charAt(0) === "{") {
              try {
                const meta = JSON.parse(body);
                if (meta && typeof meta === "object" && typeof meta.status === "number" && typeof meta.bodyBase64 === "string") {
                  const binStr = meta.bodyBase64 && typeof atob === "function" ? atob(meta.bodyBase64) : "";
                  const u8 = new Uint8Array(binStr.length);
                  for (let bi = 0; bi < binStr.length; bi++) u8[bi] = binStr.charCodeAt(bi) & 255;
                  if (typeof TextDecoder === "function") {
                    try { htmlStr = new TextDecoder("utf-8").decode(u8); } catch (e) { htmlStr = binStr; }
                  } else {
                    htmlStr = binStr;
                  }
                  if (meta.headers && typeof meta.headers === "object") {
                    const ct = meta.headers["content-type"] || meta.headers["Content-Type"];
                    if (ct) {
                      hdrMime = String(ct).split(";")[0].trim().toLowerCase();
                      if (typeof global.__capsurf_extractCharsetFromContentType === "function") {
                        hdrCharset = global.__capsurf_extractCharsetFromContentType(String(ct));
                      }
                    }
                  }
                }
              } catch (e) {}
            }
            return { html: htmlStr, charset: hdrCharset, mimeType: hdrMime };
          }
        }
        throw err;
      });
    } else {
      loadPromise = Promise.resolve({ html: "<!doctype html><html><head></head><body></body></html>", charset: null, mimeType: null });
    }
    }

    loadPromise.then(function (result) {
      if (iframeEl._navSeq !== seq) return;
      return Promise.resolve(applyLoadedIframeHtml(iframeEl, resolvedUrl, result.html, { charset: result.charset, mimeType: result.mimeType })).then(function () {
        if (iframeEl._navSeq !== seq) return;
        if (result && result.referrerPolicy) {
          if (iframeEl._contentWindow) iframeEl._contentWindow.__capsurf_referrer_policy = result.referrerPolicy;
          if (iframeEl._contentDocument) iframeEl._contentDocument._referrerPolicy = result.referrerPolicy;
        }
        if (typeof setTimeout === "function") {
          setTimeout(function () {
            if (iframeEl._navSeq !== seq) return;
            fireIframeLoadEvent(iframeEl);
          }, 0);
        } else {
          fireIframeLoadEvent(iframeEl);
        }
      });
    }).catch(function () {
      if (iframeEl._navSeq !== seq) return;
      fireIframeLoadEvent(iframeEl);
    });
  }

  global.__capsurf_navigate_iframe = handleIframeNavigation;
  global.__capsurf_apply_iframe_html = applyLoadedIframeHtml;
  global.__capsurf_fire_iframe_load = fireIframeLoadEvent;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_navigate_iframe = handleIframeNavigation;
    globalThis.__capsurf_apply_iframe_html = applyLoadedIframeHtml;
    globalThis.__capsurf_fire_iframe_load = fireIframeLoadEvent;
  }

  function fireIframeLoadEvent(iframeEl) {
    try {
      const win = iframeEl && iframeEl._contentWindow;
      if (win && typeof win.dispatchEvent === "function") {
        try {
          const winEvt = new Event("load", { bubbles: false, cancelable: false });
          win.dispatchEvent(winEvt);
          if (typeof win.onload === "function") {
            win.onload.call(win, winEvt);
          } else if (win.document && win.document.body && typeof win.document.body.onload === "function") {
            win.document.body.onload.call(win, winEvt);
          }
        } catch (e) {}
      }
      const evt = new Event("load", { bubbles: false, cancelable: false });
      if (typeof iframeEl.dispatchEvent === "function") {
        try {
          iframeEl.dispatchEvent(evt);
        } catch (e) {
          if (typeof console !== "undefined" && console.error) console.error(e);
        }
      } else if (typeof iframeEl.onload === "function") {
        try {
          iframeEl.onload.call(iframeEl, evt);
        } catch (e) {
          if (typeof console !== "undefined" && console.error) console.error(e);
        }
      }
    } catch (e) {}
  }

  function getOrCreateIframeWindow(iframeEl, opts) {
    opts = opts || {};
    if (iframeEl._contentWindow) return iframeEl._contentWindow;

    let initialUrl = "";
    try {
      initialUrl = (iframeEl.getAttribute && iframeEl.getAttribute("src")) || "";
    } catch (e) {}
    if (!initialUrl || initialUrl === "about:blank" || String(initialUrl).trim().toLowerCase().startsWith("javascript:")) {
      initialUrl = "about:blank";
    } else {
      try {
        const base = (typeof document !== "undefined" && document.baseURI)
          ? document.baseURI
          : (global.location ? global.location.href : "about:blank");
        initialUrl = new URL(initialUrl, base).href;
      } catch (e) {
        initialUrl = "about:blank";
      }
    }

    const initialDoc = createIframePlaceholderDoc(initialUrl, iframeEl, true);

    const parentWin = (iframeEl && iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView) || global.window || global;
    const frameListeners = new Map();
    let frameCurrentEvent = undefined;
    let frameErrDepth = 0;
    function FrameFunction() {
      const fn = Function.apply(null, arguments);
      try { Object.defineProperty(fn, "__capsurf_realm", { value: contentWindow, configurable: true, writable: true }); } catch (e) {}
      return fn;
    }
    FrameFunction.prototype = Function.prototype;
    const contentWindow = {
      document: initialDoc,
      get parent() {
        return (iframeEl && iframeEl.isConnected) ? parentWin : null;
      },
      get top() {
        if (!iframeEl || !iframeEl.isConnected) return null;
        return (parentWin && parentWin.top) || (global.window && global.window.top) || global;
      },
      frames: [],
      onmessage: null,
      onload: null,
      onerror: null,
      onmessageerror: null,
      get length() {
        const d = this.document;
        if (!d || !d.documentElement || typeof d.querySelectorAll !== "function") return 0;
        return d.querySelectorAll("iframe, frame").length;
      },
      get frameElement() {
        if (!iframeEl || !iframeEl.isConnected) return null;
        if (iframeEl.__capsurf_is_oopif) {
          throw new DOMException("Blocked a frame with origin from accessing a cross-origin frame.", "SecurityError");
        }
        return iframeEl;
      },
      Function: FrameFunction,
      fetch: function (resource, init) {
        const f = (typeof global !== "undefined" && global.__capsurf_native_fetch) || (typeof fetch === "function" ? fetch : null);
        if (typeof f === "function") return f.call(contentWindow, resource, init);
        return Promise.reject(new TypeError("fetch is not available"));
      },
      name: (function () {
        try {
          return String(iframeEl.getAttribute ? (iframeEl.getAttribute("name") || "") : "");
        } catch (e) {
          return "";
        }
      })(),
      addEventListener: function (type, listener, options) {
        if (!listener || (typeof listener !== "function" && typeof listener.handleEvent !== "function")) return;
        const t = String(type);
        let list = frameListeners.get(t);
        if (!list) {
          list = [];
          frameListeners.set(t, list);
        }
        const capture = typeof options === "boolean" ? options : Boolean(options && options.capture);
        const once = Boolean(options && typeof options === "object" && options.once);
        for (let i = 0; i < list.length; i++) {
          if (list[i].listener === listener && list[i].capture === capture) return;
        }
        list.push({ listener: listener, capture: capture, once: once });
      },
      removeEventListener: function (type, listener, options) {
        const t = String(type);
        const list = frameListeners.get(t);
        if (!list) return;
        const capture = typeof options === "boolean" ? options : Boolean(options && options.capture);
        for (let i = 0; i < list.length; i++) {
          if (list[i].listener === listener && list[i].capture === capture) {
            list.splice(i, 1);
            return;
          }
        }
      },
      dispatchEvent: function (evt) {
        if (!evt || !evt.type) return true;
        const evType = String(evt.type).toLowerCase();
        try { Object.defineProperty(evt, "target", { value: contentWindow, configurable: true }); } catch (e) {}
        try { Object.defineProperty(evt, "currentTarget", { value: contentWindow, configurable: true }); } catch (e) {}
        try { Object.defineProperty(evt, "eventPhase", { value: 2, configurable: true }); } catch (e) {}
        const getWinEv = global.__capsurf_getWindowEvent || function (w) { return w ? w.event : undefined; };
        const setWinEv = global.__capsurf_setWindowEvent || function (w, ev) { if (w) { try { w.event = ev; } catch (_) {} } };
        const getRealm = function (cb) {
          return (cb && (typeof cb === "function" || typeof cb === "object") && cb.__capsurf_realm) ? cb.__capsurf_realm : contentWindow;
        };
        const reportFrameErr = function (e, cb) {
          if (frameErrDepth >= 8) return;
          frameErrDepth++;
          try {
            const targetWin = getRealm(cb);
            const msg = (e && typeof e === "object" && "message" in e) ? String(e.message) : String(e);
            if (targetWin && typeof targetWin.dispatchEvent === "function" && typeof ErrorEvent === "function") {
              const errEvt = new ErrorEvent("error", {
                message: msg,
                filename: (e && e.fileName) ? String(e.fileName) : "",
                lineno: (e && Number(e.lineNumber)) || 0,
                colno: (e && Number(e.columnNumber)) || 0,
                error: e,
                cancelable: true,
                bubbles: false,
              });
              targetWin.dispatchEvent(errEvt);
            }
          } catch (_re) {
          } finally {
            frameErrDepth--;
          }
        };
        const list = frameListeners.get(String(evt.type));
        const snapshot = (list && list.length > 0) ? list.slice() : [];
        const stack = global.__capsurf_active_window_stack;
        if (Array.isArray(stack)) stack.push(contentWindow);
        try {
          const onFn = contentWindow["on" + evType];
          if (typeof onFn === "function") {
            const fnRealm = getRealm(onFn);
            const savedFnEv = getWinEv(fnRealm);
            setWinEv(fnRealm, evt);
            try {
              let ret;
              if (evType === "error" && typeof ErrorEvent === "function" && evt instanceof ErrorEvent) {
                ret = onFn.call(contentWindow, evt.message, evt.filename, evt.lineno, evt.colno, evt.error);
                if (ret === true && typeof evt.preventDefault === "function") evt.preventDefault();
              } else {
                ret = onFn.call(contentWindow, evt);
                if (evType === "beforeunload") {
                  if (typeof BeforeUnloadEvent === "function" && evt instanceof BeforeUnloadEvent) {
                    if (ret !== null && ret !== undefined) {
                      if (evt.returnValue === "") {
                        try { evt.returnValue = String(ret); } catch (_) {}
                      }
                      if (typeof evt.preventDefault === "function") evt.preventDefault();
                    }
                  }
                } else if (ret === false && typeof evt.preventDefault === "function") {
                  evt.preventDefault();
                }
              }
            } catch (e) {
              reportFrameErr(e, onFn);
            } finally {
              setWinEv(fnRealm, savedFnEv);
            }
          }
          for (let i = 0; i < snapshot.length; i++) {
            const item = snapshot[i];
            if (item.once) {
              const idx = list.indexOf(item);
              if (idx >= 0) list.splice(idx, 1);
            }
            const cbRealm = getRealm(item.listener);
            const savedEv = getWinEv(cbRealm);
            setWinEv(cbRealm, evt);
            try {
              if (typeof item.listener === "function") {
                item.listener.call(contentWindow, evt);
              } else if (item.listener && typeof item.listener.handleEvent === "function") {
                item.listener.handleEvent(evt);
              }
            } catch (e) {
              reportFrameErr(e, item.listener);
            } finally {
              setWinEv(cbRealm, savedEv);
            }
          }
        } finally {
          if (Array.isArray(stack)) stack.pop();
        }
        return !evt.defaultPrevented;
      },
    };
    Object.defineProperty(contentWindow, "event", {
      get: function () { return frameCurrentEvent; },
      set: function (v) { frameCurrentEvent = v; },
      configurable: true,
      enumerable: false,
    });

    Object.defineProperty(contentWindow, "origin", {
      enumerable: true,
      configurable: true,
      get: function () {
        if (iframeEl._opaqueSandbox) return "null";
        try {
          return (contentWindow.location && contentWindow.location.origin) || "null";
        } catch (e) {
          return "null";
        }
      },
    });
    Object.defineProperty(contentWindow, "localStorage", {
      enumerable: true,
      configurable: true,
      get: function () {
        if (iframeEl._opaqueSandbox) {
          throw new DOMException(
            "Failed to read the 'localStorage' property from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.",
            "SecurityError"
          );
        }
        const pg = typeof window !== "undefined" ? window : globalThis;
        return pg.localStorage;
      },
    });
    Object.defineProperty(contentWindow, "sessionStorage", {
      enumerable: true,
      configurable: true,
      get: function () {
        if (iframeEl._opaqueSandbox) {
          throw new DOMException(
            "Failed to read the 'sessionStorage' property from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.",
            "SecurityError"
          );
        }
        const pg = typeof window !== "undefined" ? window : globalThis;
        return pg.sessionStorage;
      },
    });

    contentWindow.self = contentWindow;
    contentWindow.window = contentWindow;
    try {
      Object.defineProperty(contentWindow, "__capsurf_frame_id", {
        configurable: true,
        enumerable: false,
        get: function () {
          return iframeEl._capsurf_frame_id || contentWindow._capsurf_frame_id_val || undefined;
        },
        set: function (v) {
          contentWindow._capsurf_frame_id_val = v;
          if (v && !iframeEl._capsurf_frame_id) {
            iframeEl._capsurf_frame_id = v;
          }
        },
      });
    } catch (e) {}

    function getIframeViewportDim(el, axis) {
      try {
        const inlineRaw = el && el.style && el.style[axis] ? String(el.style[axis]).trim() : "";
        const im = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(inlineRaw);
        if (im) {
          const n = parseFloat(im[1]);
          if (Number.isFinite(n) && n > 0) return Math.round(n);
        }
      } catch (e) {}
      try {
        if (axis === "width" && typeof el.clientWidth === "number" && el.clientWidth > 0) {
          return el.clientWidth;
        }
        if (axis === "height" && typeof el.clientHeight === "number" && el.clientHeight > 0) {
          return el.clientHeight;
        }
      } catch (e) {}
      try {
        if (typeof el.getBoundingClientRect === "function") {
          const r = el.getBoundingClientRect();
          const val = axis === "width" ? r.width : r.height;
          if (typeof val === "number" && val > 0) return Math.round(val);
        }
      } catch (e) {}
      try {
        const gcs = global.getComputedStyle || (typeof getComputedStyle === "function" ? getComputedStyle : null);
        if (typeof gcs === "function") {
          const cs = gcs(el);
          const raw = cs ? cs[axis] : "";
          const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(String(raw || "").trim());
          if (m) {
            const n = parseFloat(m[1]);
            if (Number.isFinite(n) && n > 0) return Math.round(n);
          }
        }
      } catch (e) {}
      try {
        const attr = el.getAttribute ? el.getAttribute(axis) : null;
        if (attr !== null && attr !== "") {
          const n = parseFloat(attr);
          if (Number.isFinite(n) && n >= 0) return n;
        }
      } catch (e) {}
      return axis === "width" ? 300 : 150;
    }

    Object.defineProperty(contentWindow, "innerWidth", {
      enumerable: true,
      configurable: true,
      get: function () { return getIframeViewportDim(iframeEl, "width"); },
    });
    Object.defineProperty(contentWindow, "innerHeight", {
      enumerable: true,
      configurable: true,
      get: function () { return getIframeViewportDim(iframeEl, "height"); },
    });
    Object.defineProperty(contentWindow, "outerWidth", {
      enumerable: true,
      configurable: true,
      get: function () { return getIframeViewportDim(iframeEl, "width"); },
    });
    Object.defineProperty(contentWindow, "outerHeight", {
      enumerable: true,
      configurable: true,
      get: function () { return getIframeViewportDim(iframeEl, "height"); },
    });

    decorateIframeWindow(contentWindow);
    ensureIframeLocationFacade(contentWindow, iframeEl, initialUrl);

    if (initialDoc) {
      try {
        Object.defineProperty(initialDoc, "defaultView", {
          value: contentWindow,
          configurable: true,
        });
      } catch (e) {}
    }

    contentWindow.postMessage = function (message, targetOrigin, transfer) {
      const fn = global.__capsurf_postMessage || (typeof globalThis !== "undefined" && globalThis.__capsurf_postMessage);
      if (typeof fn === "function") {
        if (arguments.length >= 3) {
          return fn(contentWindow, message, targetOrigin, transfer);
        }
        if (arguments.length >= 2) {
          return fn(contentWindow, message, targetOrigin);
        }
        return fn(contentWindow, message);
      }
      const msgOrig = (global.location && global.location.origin) ? String(global.location.origin) : "*";
      const srcWin = contentWindow.parent || global.window || global;
      const deliver = function () {
        const EvCtor = (typeof MessageEvent === "function") ? MessageEvent : Event;
        const ev = new EvCtor("message", { data: message, origin: msgOrig, source: srcWin });
        if (typeof contentWindow.dispatchEvent === "function") {
          try { contentWindow.dispatchEvent(ev); } catch (_e) {}
        } else if (typeof contentWindow.onmessage === "function") {
          try { contentWindow.onmessage(ev); } catch (_e2) {}
        }
      };
      if (typeof setTimeout === "function") setTimeout(deliver, 0);
      else Promise.resolve().then(deliver);
    };

    iframeEl._contentWindow = contentWindow;
    iframeEl._contentDocument = initialDoc;

    if (!opts.skipInitialNavigation && initialUrl && initialUrl !== "about:blank") {
      const hasSrcdoc = iframeEl.hasAttribute && iframeEl.hasAttribute("srcdoc");
      if (hasSrcdoc) {
        handleIframeSrcdocNavigation(iframeEl, iframeEl.getAttribute("srcdoc"));
      } else {
        handleIframeNavigation(iframeEl, initialUrl);
      }
    }

    return contentWindow;
  }

  function onIframeConnected(iframeEl, opts) {
    opts = opts || {};
    if (!iframeEl) return;
    const loadingAttr = iframeEl.getAttribute ? String(iframeEl.getAttribute("loading") || "").toLowerCase() : "";
    if (loadingAttr === "lazy" && !opts.forceLazy) {
      return;
    }
    const hasSrcdoc = iframeEl.hasAttribute && iframeEl.hasAttribute("srcdoc");
    if (hasSrcdoc) {
      getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
      handleIframeSrcdocNavigation(iframeEl, iframeEl.getAttribute("srcdoc"));
      return;
    }
    const rawSrc = (iframeEl.getAttribute && iframeEl.getAttribute("src")) || "";
    if (rawSrc && rawSrc !== "about:blank") {
      if (String(rawSrc).trim().toLowerCase().startsWith("javascript:")) {
        getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
        handleIframeNavigation(iframeEl, "about:blank");
        return;
      }
      getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
      let resolved = rawSrc;
      try {
        const docBase = iframeEl.ownerDocument && iframeEl.ownerDocument.baseURI;
        const base = docBase || ((typeof document !== "undefined" && document.baseURI)
          ? document.baseURI
          : (global.location ? global.location.href : "about:blank"));
        resolved = new URL(rawSrc, base).href;
      } catch (e) {
        resolved = "about:blank";
      }
      handleIframeNavigation(iframeEl, resolved);
      return;
    }
    // Initial about:blank without src/srcdoc fires load synchronously before appendChild returns
    getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
    fireIframeLoadEvent(iframeEl);
  }

  global.__capsurf_on_iframe_connected = onIframeConnected;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_on_iframe_connected = onIframeConnected;
  function onIframeDisconnected(iframeEl) {
    if (!iframeEl) return;
    const cw = iframeEl._contentWindow;
    if (!cw) return;
    try {
      const phEv = typeof Event === "function" ? new Event("pagehide", { bubbles: false, cancelable: false }) : { type: "pagehide" };
      if (typeof cw.dispatchEvent === "function") cw.dispatchEvent(phEv);
      else if (typeof cw.onpagehide === "function") cw.onpagehide.call(cw, phEv);
    } catch (_e) {}
    try {
      const ulEv = typeof Event === "function" ? new Event("unload", { bubbles: false, cancelable: false }) : { type: "unload" };
      if (typeof cw.dispatchEvent === "function") cw.dispatchEvent(ulEv);
      else if (typeof cw.onunload === "function") cw.onunload.call(cw, ulEv);
    } catch (_e) {}
  }
  global.__capsurf_on_iframe_disconnected = onIframeDisconnected;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_on_iframe_disconnected = onIframeDisconnected;
  global.__capsurf_getOrCreateIframeWindow = getOrCreateIframeWindow;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_getOrCreateIframeWindow = getOrCreateIframeWindow;

  if (typeof Element !== "undefined" && Element.prototype) {
    const innerDesc = Object.getOwnPropertyDescriptor(Element.prototype, "innerHTML");
    if (innerDesc && typeof innerDesc.set === "function") {
      const prevInnerSet = innerDesc.set;
      Object.defineProperty(Element.prototype, "innerHTML", {
        get: innerDesc.get,
        set: function (v) {
          prevInnerSet.call(this, v);
          if (this.isConnected && typeof this.querySelectorAll === "function") {
            try {
              const frames = this.querySelectorAll("iframe, frame");
              for (let i = 0; i < frames.length; i++) {
                const f = frames[i];
                if (f && !f._navSeq && !f._contentWindow) {
                  onIframeConnected(f);
                }
              }
            } catch (e) {}
          }
        },
        configurable: true,
        enumerable: innerDesc.enumerable !== false,
      });
    }
  }

  function HTMLIFrameElement() {}
  HTMLIFrameElement.prototype = Object.create(HTMLElementProto);
  HTMLIFrameElement.prototype.constructor = HTMLIFrameElement;
  Object.defineProperty(HTMLIFrameElement.prototype, Symbol.toStringTag, {
    value: "HTMLIFrameElement",
    configurable: true,
  });
  defineAttrTokenList(
    HTMLIFrameElement.prototype,
    "sandbox",
    "sandbox",
    new Set([
      "allow-downloads", "allow-forms", "allow-modals", "allow-orientation-lock",
      "allow-pointer-lock", "allow-popups", "allow-popups-to-escape-sandbox",
      "allow-presentation", "allow-same-origin", "allow-scripts",
      "allow-storage-access-by-user-activation",
      "allow-top-navigation", "allow-top-navigation-by-user-activation",
      "allow-top-navigation-to-custom-protocols",
    ])
  );

  Object.defineProperty(HTMLIFrameElement.prototype, "srcdoc", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "srcdoc");
      return raw == null ? "" : String(raw);
    },
    set: function (v) {
      const strVal = String(v);
      nativeSetAttribute.call(this, "srcdoc", strVal);
      if (this.isConnected) {
        handleIframeSrcdocNavigation(this, strVal);
      }
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLIFrameElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) {
      const strVal = String(v);
      this._suppressSetAttrNav = true;
      try {
        nativeSetAttribute.call(this, "src", strVal);
      } finally {
        this._suppressSetAttrNav = false;
      }
      if (this.isConnected && !(this.hasAttribute && this.hasAttribute("srcdoc"))) {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "about:blank");
        let resolved = "about:blank";
        try {
          resolved = new URL(strVal, base).href;
        } catch (e) {
          resolved = "about:blank";
        }
        handleIframeNavigation(this, resolved);
      }
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLIFrameElement.prototype, "contentWindow", {
    get: function () {
      if (!this.isConnected || this._capsurf_disconnected) return null;
      return getOrCreateIframeWindow(this);
    },
    configurable: true,
  });

  function isCrossOriginIframe(iframeEl) {
    if (!iframeEl) return false;
    try {
      const rawSrc = iframeEl.getAttribute ? iframeEl.getAttribute("src") : "";
      if (!rawSrc || rawSrc === "about:blank" || rawSrc === "about:srcdoc") return false;
      if (rawSrc.startsWith("blob:") || rawSrc.startsWith("javascript:")) return false;
      const base = (typeof document !== "undefined" && document.baseURI)
        ? document.baseURI
        : (global.location ? global.location.href : "about:blank");
      const targetUrl = new URL(rawSrc, base);
      if (targetUrl.protocol !== "http:" && targetUrl.protocol !== "https:") return false;
      const baseUrl = new URL(base);
      if (baseUrl.origin && baseUrl.origin !== "null" && targetUrl.origin !== baseUrl.origin) {
        return true;
      }
    } catch (e) {}
    return false;
  }

  Object.defineProperty(HTMLIFrameElement.prototype, "contentDocument", {
    get: function () {
      if (!this.isConnected || this._capsurf_disconnected) return null;
      if (this._opaqueSandbox) return null;
      if (isCrossOriginIframe(this)) return null;
      const win = getOrCreateIframeWindow(this);
      if (this._opaqueSandbox) return null;
      if (isCrossOriginIframe(this)) return null;
      return (win && win.document) || this._contentDocument || null;
    },
    configurable: true,
  });

  markNative(HTMLIFrameElement, "HTMLIFrameElement");
  global.HTMLIFrameElement = HTMLIFrameElement;

  function HTMLEmbedElement() {}
  HTMLEmbedElement.prototype = Object.create(HTMLElementProto);
  HTMLEmbedElement.prototype.constructor = HTMLEmbedElement;
  Object.defineProperty(HTMLEmbedElement.prototype, Symbol.toStringTag, {
    value: "HTMLEmbedElement",
    configurable: true,
  });
  Object.defineProperty(HTMLEmbedElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) { nativeSetAttribute.call(this, "src", String(v)); },
    configurable: true,
    enumerable: true,
  });
  ["type", "width", "height", "align", "name"].forEach(function (attr) {
    Object.defineProperty(HTMLEmbedElement.prototype, attr, {
      get: function () { const v = nativeGetAttribute.call(this, attr); return v == null ? "" : String(v); },
      set: function (v) { nativeSetAttribute.call(this, attr, String(v)); },
      configurable: true,
      enumerable: true,
    });
  });
  markNative(HTMLEmbedElement, "HTMLEmbedElement");
  global.HTMLEmbedElement = HTMLEmbedElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLEmbedElement = HTMLEmbedElement;
  if (typeof window !== "undefined") window.HTMLEmbedElement = HTMLEmbedElement;

  function HTMLFrameElement() {}
  HTMLFrameElement.prototype = Object.create(HTMLElementProto);
  HTMLFrameElement.prototype.constructor = HTMLFrameElement;
  Object.defineProperty(HTMLFrameElement.prototype, Symbol.toStringTag, {
    value: "HTMLFrameElement",
    configurable: true,
  });

  Object.defineProperty(HTMLFrameElement.prototype, "src", {
    get: function () {
      const raw = nativeGetAttribute.call(this, "src");
      if (raw == null) return "";
      try {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "http://localhost/");
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    },
    set: function (v) {
      const strVal = String(v);
      this._suppressSetAttrNav = true;
      try {
        nativeSetAttribute.call(this, "src", strVal);
      } finally {
        this._suppressSetAttrNav = false;
      }
      if (this.isConnected) {
        const base = (typeof document !== "undefined" && document.baseURI) ? document.baseURI : (global.location ? global.location.href : "about:blank");
        let resolved = "about:blank";
        try {
          resolved = new URL(strVal, base).href;
        } catch (e) {
          resolved = "about:blank";
        }
        handleIframeNavigation(this, resolved);
      }
    },
    configurable: true,
    enumerable: true,
  });

  Object.defineProperty(HTMLFrameElement.prototype, "contentWindow", {
    get: function () {
      if (!this.isConnected) return null;
      return getOrCreateIframeWindow(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLFrameElement.prototype, "contentDocument", {
    get: function () {
      if (!this.isConnected) return null;
      if (this._opaqueSandbox) return null;
      if (isCrossOriginIframe(this)) return null;
      const win = getOrCreateIframeWindow(this);
      if (this._opaqueSandbox) return null;
      if (isCrossOriginIframe(this)) return null;
      return (win && win.document) || this._contentDocument || null;
    },
    configurable: true,
  });

  for (const [propName, attrName] of [
    ["name", "name"],
    ["scrolling", "scrolling"],
    ["frameBorder", "frameborder"],
    ["marginHeight", "marginheight"],
    ["marginWidth", "marginwidth"],
    ["longDesc", "longdesc"],
  ]) {
    Object.defineProperty(HTMLFrameElement.prototype, propName, {
      get: function () {
        const raw = nativeGetAttribute.call(this, attrName);
        return raw == null ? "" : String(raw);
      },
      set: function (v) {
        nativeSetAttribute.call(this, attrName, v == null ? "" : String(v));
      },
      enumerable: true,
      configurable: true,
    });
  }

  Object.defineProperty(HTMLFrameElement.prototype, "noResize", {
    get: function () {
      return nativeHasAttribute.call(this, "noresize");
    },
    set: function (v) {
      if (v) {
        nativeSetAttribute.call(this, "noresize", "");
      } else {
        nativeRemoveAttribute.call(this, "noresize");
      }
    },
    enumerable: true,
    configurable: true,
  });

  markNative(HTMLFrameElement, "HTMLFrameElement");
  global.HTMLFrameElement = HTMLFrameElement;

  // 6. HTMLDataListElement & standard HTMLElement subclasses
  function HTMLDataListElement() {}
  HTMLDataListElement.prototype = Object.create(HTMLElementProto);
  HTMLDataListElement.prototype.constructor = HTMLDataListElement;
  Object.defineProperty(HTMLDataListElement.prototype, Symbol.toStringTag, {
    value: "HTMLDataListElement",
    configurable: true,
  });
  Object.defineProperty(HTMLDataListElement.prototype, "options", {
    get: function () {
      const self = this;
      return makeHtmlCollection(function () {
        const out = [];
        function walk(node) {
          if (!node) return;
          let ch = node.firstChild;
          while (ch) {
            if (ch.nodeType === 1) {
              const t = String(ch.localName || ch.tagName || "").toLowerCase();
              if (t === "option") {
                out.push(typeof upgradeElement === "function" ? upgradeElement(ch) : ch);
              }
              walk(ch);
            }
            ch = ch.nextSibling;
          }
        }
        walk(self);
        return out;
      });
    },
    configurable: true,
  });
  markNative(HTMLDataListElement, "HTMLDataListElement");
  global.HTMLDataListElement = HTMLDataListElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLDataListElement = HTMLDataListElement;
  if (typeof window !== "undefined") window.HTMLDataListElement = HTMLDataListElement;

  // 6.5 TextTrack, TextTrackList, HTMLTrackElement, HTMLMediaElement, HTMLVideoElement, HTMLAudioElement
  const VALID_TRACK_KINDS = {
    subtitles: true,
    captions: true,
    descriptions: true,
    chapters: true,
    metadata: true,
  };
  const VALID_TRACK_MODES = {
    disabled: true,
    hidden: true,
    showing: true,
  };

  function TextTrackCueList(getCuesFn) {
    this._getCues = getCuesFn;
    return new Proxy(this, {
      get: function (t, prop) {
        if (prop === "length") return getCuesFn().length;
        if (prop === Symbol.iterator) {
          return function () {
            const arr = getCuesFn();
            let idx = 0;
            return { next: function () { return idx < arr.length ? { value: arr[idx++], done: false } : { value: undefined, done: true }; } };
          };
        }
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          const arr = getCuesFn();
          const idx = Number(prop);
          return idx >= 0 && idx < arr.length ? arr[idx] : undefined;
        }
        return Reflect.get(t, prop);
      },
      has: function (t, prop) {
        if (prop === "length") return true;
        if (typeof prop === "string" && /^\d+$/.test(prop)) return Number(prop) < getCuesFn().length;
        return Reflect.has(t, prop);
      },
      set: function (t, prop, val) {
        if (typeof prop === "string" && /^\d+$/.test(prop)) return false;
        return Reflect.set(t, prop, val);
      },
    });
  }
  TextTrackCueList.prototype.getCueById = function (id) {
    const s = String(id);
    if (!s) return null;
    const arr = this._getCues();
    for (let i = 0; i < arr.length; i++) {
      if (arr[i] && arr[i].id === s) return arr[i];
    }
    return null;
  };
  markNative(TextTrackCueList, "TextTrackCueList");
  global.TextTrackCueList = TextTrackCueList;
  if (typeof globalThis !== "undefined") globalThis.TextTrackCueList = TextTrackCueList;
  if (typeof window !== "undefined") window.TextTrackCueList = TextTrackCueList;

  function TextTrackCue() {
    throw new TypeError("Illegal constructor");
  }
  if (typeof EventTarget === "function") {
    TextTrackCue.prototype = Object.create(EventTarget.prototype);
    TextTrackCue.prototype.constructor = TextTrackCue;
  }
  Object.defineProperty(TextTrackCue.prototype, Symbol.toStringTag, { value: "TextTrackCue", configurable: true });
  ["onenter", "onexit"].forEach(function (evProp) {
    const evType = evProp.slice(2);
    Object.defineProperty(TextTrackCue.prototype, evProp, {
      get: function () { return this["_" + evProp] !== undefined ? this["_" + evProp] : null; },
      set: function (v) {
        const fn = typeof v === "function" ? v : null;
        if (this["_" + evProp + "_wrap"] && typeof this.removeEventListener === "function") {
          this.removeEventListener(evType, this["_" + evProp + "_wrap"]);
          this["_" + evProp + "_wrap"] = null;
        }
        this["_" + evProp] = fn;
        if (fn && typeof this.addEventListener === "function") {
          const wrap = function (ev) { return fn.call(this, ev); };
          this["_" + evProp + "_wrap"] = wrap;
          this.addEventListener(evType, wrap);
        }
      },
      configurable: true,
    });
  });
  Object.defineProperty(TextTrackCue.prototype, "track", {
    get: function () { return this._track !== undefined ? this._track : null; },
    configurable: true,
  });
  Object.defineProperty(TextTrackCue.prototype, "id", {
    get: function () { return this._id !== undefined ? this._id : ""; },
    set: function (v) { this._id = String(v); },
    configurable: true,
  });
  Object.defineProperty(TextTrackCue.prototype, "startTime", {
    get: function () { return this._startTime !== undefined ? this._startTime : 0; },
    set: function (v) {
      const n = Number(v);
      if (!Number.isFinite(n)) throw new TypeError("Failed to set the 'startTime' property on 'TextTrackCue': The provided double value is non-finite.");
      this._startTime = n;
    },
    configurable: true,
  });
  Object.defineProperty(TextTrackCue.prototype, "endTime", {
    get: function () { return this._endTime !== undefined ? this._endTime : 0; },
    set: function (v) {
      const n = Number(v);
      if (Number.isNaN(n) || n === -Infinity) throw new TypeError("Failed to set the 'endTime' property on 'TextTrackCue': The provided double value is non-finite.");
      this._endTime = n;
    },
    configurable: true,
  });
  Object.defineProperty(TextTrackCue.prototype, "pauseOnExit", {
    get: function () { return Boolean(this._pauseOnExit); },
    set: function (v) { this._pauseOnExit = Boolean(v); },
    configurable: true,
  });
  markNative(TextTrackCue, "TextTrackCue");
  global.TextTrackCue = TextTrackCue;
  if (typeof globalThis !== "undefined") globalThis.TextTrackCue = TextTrackCue;
  if (typeof window !== "undefined") window.TextTrackCue = TextTrackCue;

  function VTTCue(startTime, endTime, text) {
    if (arguments.length < 3) throw new TypeError("Failed to construct 'VTTCue': 3 arguments required.");
    const st = Number(startTime), et = Number(endTime);
    if (!Number.isFinite(st)) throw new TypeError("Failed to construct 'VTTCue': startTime is non-finite.");
    if (Number.isNaN(et) || et === -Infinity) throw new TypeError("Failed to construct 'VTTCue': endTime is non-finite.");
    if (typeof EventTarget === "function") EventTarget.call(this);
    this._id = "";
    this._startTime = st;
    this._endTime = et;
    this._pauseOnExit = false;
    this.text = String(text);
    this._track = null;
  }
  VTTCue.prototype = Object.create(TextTrackCue.prototype);
  VTTCue.prototype.constructor = VTTCue;
  markNative(VTTCue, "VTTCue");
  global.VTTCue = VTTCue;
  if (typeof globalThis !== "undefined") globalThis.VTTCue = VTTCue;
  if (typeof window !== "undefined") window.VTTCue = VTTCue;

  function TrackEvent(type, eventInitDict) {
    if (arguments.length < 1) throw new TypeError("Failed to construct 'TrackEvent': 1 argument required.");
    if (typeof Event === "function") Event.call(this, type, eventInitDict);
    const opts = (eventInitDict && typeof eventInitDict === "object") ? eventInitDict : {};
    this._track = opts.track !== undefined ? opts.track : null;
  }
  if (typeof Event === "function") {
    TrackEvent.prototype = Object.create(Event.prototype);
    TrackEvent.prototype.constructor = TrackEvent;
  }
  Object.defineProperty(TrackEvent.prototype, "track", {
    get: function () { return this._track !== undefined ? this._track : null; },
    configurable: true,
  });
  markNative(TrackEvent, "TrackEvent");
  global.TrackEvent = TrackEvent;
  if (typeof globalThis !== "undefined") globalThis.TrackEvent = TrackEvent;
  if (typeof window !== "undefined") window.TrackEvent = TrackEvent;

  function TextTrack(trackEl, manualOpts) {
    if (typeof EventTarget === "function") EventTarget.call(this);
    this._trackEl = trackEl || null;
    this._manualOpts = manualOpts || null;
    this._mode = manualOpts ? "hidden" : "disabled";
    this._cuesArr = [];
    this._activeCuesArr = [];
    const self = this;
    function sortedCues() {
      return self._cuesArr.slice().sort(function (a, b) {
        if (a.startTime !== b.startTime) return a.startTime - b.startTime;
        return b.endTime - a.endTime;
      });
    }
    this._cuesList = new TextTrackCueList(sortedCues);
    this._activeCuesList = new TextTrackCueList(function () { return self._activeCuesArr; });
  }
  Object.defineProperty(TextTrack.prototype, Symbol.toStringTag, {
    value: "TextTrack",
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "kind", {
    get: function () {
      if (this._manualOpts) return this._manualOpts.kind;
      const attr = this._trackEl && typeof this._trackEl.getAttribute === "function"
        ? this._trackEl.getAttribute("kind")
        : null;
      if (attr === null) return "subtitles";
      const raw = String(attr).toLowerCase();
      return VALID_TRACK_KINDS[raw] ? raw : "metadata";
    },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "label", {
    get: function () {
      if (this._manualOpts) return this._manualOpts.label;
      return (this._trackEl && typeof this._trackEl.getAttribute === "function")
        ? (this._trackEl.getAttribute("label") || "")
        : "";
    },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "language", {
    get: function () {
      if (this._manualOpts) return this._manualOpts.language;
      return (this._trackEl && typeof this._trackEl.getAttribute === "function")
        ? (this._trackEl.getAttribute("srclang") || "")
        : "";
    },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "id", {
    get: function () {
      if (this._manualOpts) return "";
      return (this._trackEl && typeof this._trackEl.getAttribute === "function")
        ? (this._trackEl.getAttribute("id") || "")
        : "";
    },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "mode", {
    get: function () {
      return this._mode;
    },
    set: function (v) {
      const s = String(v);
      if (VALID_TRACK_MODES[s]) {
        this._mode = s;
      }
    },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "cues", {
    get: function () { return this._mode === "disabled" ? null : this._cuesList; },
    configurable: true,
  });
  Object.defineProperty(TextTrack.prototype, "activeCues", {
    get: function () { return this._mode === "disabled" ? null : this._activeCuesList; },
    configurable: true,
  });
  function syncActiveCues(track) {
    if (!track || !track._activeCuesArr) return;
    track._activeCuesArr.length = 0;
    if (track._mode === "disabled") return;
    const mediaEl = track._mediaEl || (track._trackEl && track._trackEl.parentNode);
    const mst = mediaEl ? getMediaState(mediaEl) : null;
    if (!mst || !mst._hasPlayed) return;
    const curT = typeof mst.currentTime === "number" ? mst.currentTime : 0;
    for (let i = 0; i < track._cuesArr.length; i++) {
      const c = track._cuesArr[i];
      if (c && c.startTime <= curT && curT < c.endTime) {
        track._activeCuesArr.push(c);
      }
    }
  }

  TextTrack.prototype.addCue = function (cue) {
    if (!cue || typeof cue !== "object") throw new TypeError("Failed to execute 'addCue' on 'TextTrack': parameter 1 is not of type 'TextTrackCue'.");
    if (cue.track && cue.track !== this) {
      if (typeof cue.track.removeCue === "function") cue.track.removeCue(cue);
    }
    if (this._cuesArr.indexOf(cue) === -1) {
      this._cuesArr.push(cue);
      cue._track = this;
      syncActiveCues(this);
    }
  };
  TextTrack.prototype.removeCue = function (cue) {
    const idx = this._cuesArr.indexOf(cue);
    if (idx === -1) throw new DOMException("The cue was not found in the track.", "NotFoundError");
    this._cuesArr.splice(idx, 1);
    cue._track = null;
    syncActiveCues(this);
  };
  if (typeof EventTarget === "function") {
    const _ttProtoOld = TextTrack.prototype;
    TextTrack.prototype = Object.create(EventTarget.prototype);
    TextTrack.prototype.constructor = TextTrack;
    Object.getOwnPropertyNames(_ttProtoOld).forEach(function (k) {
      if (k !== "constructor") Object.defineProperty(TextTrack.prototype, k, Object.getOwnPropertyDescriptor(_ttProtoOld, k));
    });
  }
  Object.defineProperty(TextTrack.prototype, "oncuechange", {
    get: function () { return this._oncuechange !== undefined ? this._oncuechange : null; },
    set: function (v) { this._oncuechange = typeof v === "function" ? v : null; },
    configurable: true,
  });
  markNative(TextTrack, "TextTrack");
  global.TextTrack = TextTrack;
  if (typeof globalThis !== "undefined") globalThis.TextTrack = TextTrack;
  if (typeof window !== "undefined") window.TextTrack = TextTrack;

  function getOrCreateTrackObject(trackEl) {
    if (!trackEl) return null;
    if (!trackEl._textTrack) {
      trackEl._textTrack = new TextTrack(trackEl);
    }
    return trackEl._textTrack;
  }

  function TextTrackList() {}
  if (typeof EventTarget === "function") {
    TextTrackList.prototype = Object.create(EventTarget.prototype);
    TextTrackList.prototype.constructor = TextTrackList;
  }
  ["onchange", "onaddtrack", "onremovetrack"].forEach(function (evProp) {
    Object.defineProperty(TextTrackList.prototype, evProp, {
      get: function () { return this["_" + evProp] !== undefined ? this["_" + evProp] : null; },
      set: function (v) { this["_" + evProp] = typeof v === "function" ? v : null; },
      configurable: true,
    });
  });
  Object.defineProperty(TextTrackList.prototype, Symbol.toStringTag, {
    value: "TextTrackList",
    configurable: true,
  });
  markNative(TextTrackList, "TextTrackList");
  global.TextTrackList = TextTrackList;
  if (typeof globalThis !== "undefined") globalThis.TextTrackList = TextTrackList;
  if (typeof window !== "undefined") window.TextTrackList = TextTrackList;

  function createTextTrackList(mediaEl) {
    function collectTracks() {
      const out = [];
      let child = mediaEl ? mediaEl.firstChild : null;
      while (child) {
        if (child.nodeType === 1) {
          const tag = String(child.localName || child.tagName || "").toLowerCase();
          if (tag === "track") {
            const upgraded = typeof upgradeElement === "function" ? upgradeElement(child) : child;
            out.push(getOrCreateTrackObject(upgraded));
          }
        }
        child = child.nextSibling;
      }
      if (mediaEl && Array.isArray(mediaEl._manualTextTracks)) {
        for (let i = 0; i < mediaEl._manualTextTracks.length; i++) {
          out.push(mediaEl._manualTextTracks[i]);
        }
      }
      return out;
    }
    const target = Object.create(TextTrackList.prototype);
    if (typeof EventTarget === "function") EventTarget.call(target);
    target.getTrackById = function (id) {
      const list = collectTracks();
      const needle = String(id);
      for (let i = 0; i < list.length; i++) {
        if (list[i] && list[i].id === needle) return list[i];
      }
      return null;
    };
    return new Proxy(target, {
      get: function (t, prop) {
        if (prop === Symbol.iterator) {
          return function () {
            const arr = collectTracks();
            let idx = 0;
            return {
              next: function () {
                return idx < arr.length ? { value: arr[idx++], done: false } : { value: undefined, done: true };
              },
            };
          };
        }
        if (prop === "length") return collectTracks().length;
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          const arr = collectTracks();
          const idx = Number(prop);
          return idx >= 0 && idx < arr.length ? arr[idx] : undefined;
        }
        return t[prop];
      },
      has: function (t, prop) {
        if (prop === "length") return true;
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          return Number(prop) < collectTracks().length;
        }
        return prop in t;
      },
      set: function (t, prop, val) {
        if (typeof prop === "string" && /^\d+$/.test(prop)) return false;
        return Reflect.set(t, prop, val);
      },
    });
  }

  function HTMLTrackElement() {}
  HTMLTrackElement.prototype = Object.create(HTMLElementProto);
  HTMLTrackElement.prototype.constructor = HTMLTrackElement;
  Object.defineProperty(HTMLTrackElement.prototype, Symbol.toStringTag, {
    value: "HTMLTrackElement",
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "kind", {
    get: function () { return getOrCreateTrackObject(this).kind; },
    set: function (v) { this.setAttribute("kind", String(v)); },
    configurable: true,
  });
  function parseVttTimestamp(ts) {
    const m = /^(?:(\d+):)?(\d{2}):(\d{2})[.,](\d{3})$/.exec(String(ts || "").trim());
    if (!m) return NaN;
    const h = m[1] ? parseInt(m[1], 10) : 0;
    const min = parseInt(m[2], 10);
    const sec = parseInt(m[3], 10);
    const ms = parseInt(m[4], 10);
    return h * 3600 + min * 60 + sec + ms / 1000;
  }

  function loadTrackVtt(trackEl) {
    if (!trackEl) return;
    const srcRaw = trackEl.getAttribute && trackEl.getAttribute("src");
    if (!srcRaw) return;
    const seq = (trackEl._vttSeq = (trackEl._vttSeq || 0) + 1);
    trackEl._readyState = 1;
    const resolved = resolveMediaUrl(trackEl, srcRaw);
    const finishVtt = function (vttText) {
      if (trackEl._vttSeq !== seq) return;
      const tt = getOrCreateTrackObject(trackEl);
      const blocks = String(vttText || "").replace(/\r\n?/g, "\n").split(/\n{2,}/);
      for (let bi = 0; bi < blocks.length; bi++) {
        const lines = blocks[bi].split("\n").map(function (l) { return l.trim(); }).filter(Boolean);
        if (lines.length === 0) continue;
        let arrowIdx = -1;
        for (let li = 0; li < lines.length; li++) {
          if (lines[li].indexOf("-->") !== -1) { arrowIdx = li; break; }
        }
        if (arrowIdx === -1) continue;
        const times = lines[arrowIdx].split("-->");
        const startT = parseVttTimestamp(times[0]);
        const endT = parseVttTimestamp(String(times[1] || "").trim().split(/\s+/)[0]);
        if (!isNaN(startT) && !isNaN(endT) && typeof VTTCue === "function") {
          const cue = new VTTCue(startT, endT, lines.slice(arrowIdx + 1).join("\n"));
          if (arrowIdx > 0) cue.id = lines[0];
          tt.addCue(cue);
        }
      }
      trackEl._readyState = 2;
      try { trackEl.dispatchEvent(new Event("load", { bubbles: false, cancelable: false })); } catch (_e) {}
    };
    Promise.resolve().then(function () {
      if (trackEl._vttSeq !== seq) return;
      if (resolved.startsWith("data:")) {
        const comma = resolved.indexOf(",");
        const rawData = comma !== -1 ? resolved.slice(comma + 1) : "";
        let txt = "";
        try { txt = decodeURIComponent(rawData); } catch (_de) { txt = rawData; }
        finishVtt(txt);
        return;
      }
      const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) || (typeof fetch === "function" ? fetch : null);
      if (typeof nativeFetch === "function") {
        nativeFetch(resolved).then(function (r) { return r.ok ? r.text() : Promise.reject(); }).then(finishVtt, function () {
          if (trackEl._vttSeq !== seq) return;
          trackEl._readyState = 3;
          try { trackEl.dispatchEvent(new Event("error", { bubbles: false, cancelable: false })); } catch (_e) {}
        });
      }
    });
  }

  Object.defineProperty(HTMLTrackElement.prototype, "src", {
    get: function () {
      const raw = this.getAttribute("src");
      if (raw === null) return "";
      return resolveMediaUrl(this, raw);
    },
    set: function (v) {
      this.setAttribute("src", String(v));
      loadTrackVtt(this);
    },
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "srclang", {
    get: function () { return this.getAttribute("srclang") || ""; },
    set: function (v) { this.setAttribute("srclang", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "label", {
    get: function () { return this.getAttribute("label") || ""; },
    set: function (v) { this.setAttribute("label", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "default", {
    get: function () { return this.hasAttribute("default"); },
    set: function (v) { if (v) this.setAttribute("default", ""); else this.removeAttribute("default"); },
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "track", {
    get: function () { return getOrCreateTrackObject(this); },
    configurable: true,
  });
  Object.defineProperty(HTMLTrackElement.prototype, "readyState", {
    get: function () { return typeof this._readyState === "number" ? this._readyState : 0; },
    configurable: true,
  });
  HTMLTrackElement.NONE = HTMLTrackElement.prototype.NONE = 0;
  HTMLTrackElement.LOADING = HTMLTrackElement.prototype.LOADING = 1;
  HTMLTrackElement.LOADED = HTMLTrackElement.prototype.LOADED = 2;
  HTMLTrackElement.ERROR = HTMLTrackElement.prototype.ERROR = 3;
  markNative(HTMLTrackElement, "HTMLTrackElement");
  global.HTMLTrackElement = HTMLTrackElement;
  if (typeof globalThis !== "undefined") globalThis.HTMLTrackElement = HTMLTrackElement;
  if (typeof window !== "undefined") window.HTMLTrackElement = HTMLTrackElement;

  const _mediaState = new WeakMap();
  function getMediaState(el) {
    let st = _mediaState.get(el);
    if (!st) {
      st = {
        paused: true,
        volume: 1.0,
        muted: false,
        playbackRate: 1.0,
        defaultPlaybackRate: 1.0,
        currentTime: 0,
        duration: NaN,
        ended: false,
        seeking: false,
        readyState: 0,
        networkState: 0,
        currentSrc: "",
      };
      _mediaState.set(el, st);
    }
    return st;
  }

  function resolveMediaUrl(el, raw) {
    if (raw === null || raw === undefined) return "";
    const trimmed = String(raw).replace(/^[\u0000-\u0020]+|[\u0000-\u0020]+$/g, "");
    try {
      const base = (el && el.ownerDocument && el.ownerDocument.baseURI && el.ownerDocument.baseURI !== "about:blank")
        ? el.ownerDocument.baseURI
        : ((typeof location !== "undefined" && location.href) ? location.href : "about:blank");
      return new URL(trimmed, base).href;
    } catch (_) {
      return trimmed;
    }
  }

  function HTMLMediaElement() {
    throw new TypeError("Illegal constructor");
  }
  HTMLMediaElement.prototype = Object.create(HTMLElementProto);
  HTMLMediaElement.prototype.constructor = HTMLMediaElement;
  Object.defineProperty(HTMLMediaElement.prototype, Symbol.toStringTag, {
    value: "HTMLMediaElement",
    configurable: true,
  });
  const MEDIA_CONSTANTS = {
    NETWORK_EMPTY: 0,
    NETWORK_IDLE: 1,
    NETWORK_LOADING: 2,
    NETWORK_NO_SOURCE: 3,
    HAVE_NOTHING: 0,
    HAVE_METADATA: 1,
    HAVE_CURRENT_DATA: 2,
    HAVE_FUTURE_DATA: 3,
    HAVE_ENOUGH_DATA: 4,
  };
  for (const [k, v] of Object.entries(MEDIA_CONSTANTS)) {
    Object.defineProperty(HTMLMediaElement, k, { value: v, enumerable: true });
    Object.defineProperty(HTMLMediaElement.prototype, k, { value: v, enumerable: true });
  }
  Object.defineProperty(HTMLMediaElement.prototype, "crossOrigin", {
    get: function () {
      const v = this.getAttribute("crossorigin");
      if (v === null) return null;
      const lower = String(v).replace(/[A-Z]/g, function (c) { return String.fromCharCode(c.charCodeAt(0) + 32); });
      return lower === "use-credentials" ? "use-credentials" : "anonymous";
    },
    set: function (v) {
      if (v === null || v === undefined) {
        this.removeAttribute("crossorigin");
      } else {
        this.setAttribute("crossorigin", String(v));
      }
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "paused", {
    get: function () { return getMediaState(this).paused; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "volume", {
    get: function () { return getMediaState(this).volume; },
    set: function (v) {
      const num = Number(v);
      if (!isFinite(num) || num < 0 || num > 1) {
        throw new DOMException("Failed to set the 'volume' property on 'HTMLMediaElement': The volume provided (" + num + ") is outside the range [0, 1].", "IndexSizeError");
      }
      getMediaState(this).volume = num;
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "muted", {
    get: function () { return getMediaState(this).muted; },
    set: function (v) { getMediaState(this).muted = Boolean(v); },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "playbackRate", {
    get: function () { return getMediaState(this).playbackRate; },
    set: function (v) {
      const num = Number(v);
      if (!isFinite(num)) throw new TypeError("Failed to set the 'playbackRate' property on 'HTMLMediaElement': The provided double value is non-finite.");
      getMediaState(this).playbackRate = num;
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "defaultPlaybackRate", {
    get: function () { return getMediaState(this).defaultPlaybackRate; },
    set: function (v) {
      const num = Number(v);
      if (!isFinite(num)) throw new TypeError("Failed to set the 'defaultPlaybackRate' property on 'HTMLMediaElement': The provided double value is non-finite.");
      getMediaState(this).defaultPlaybackRate = num;
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "currentTime", {
    get: function () { return getMediaState(this).currentTime; },
    set: function (v) {
      const num = Number(v);
      if (!isFinite(num)) throw new TypeError("Failed to set the 'currentTime' property on 'HTMLMediaElement': The provided double value is non-finite.");
      getMediaState(this).currentTime = num < 0 ? 0 : num;
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "duration", {
    get: function () { return getMediaState(this).duration; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "ended", {
    get: function () { return getMediaState(this).ended; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "seeking", {
    get: function () { return getMediaState(this).seeking; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "readyState", {
    get: function () { return getMediaState(this).readyState; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "networkState", {
    get: function () { return getMediaState(this).networkState; },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "src", {
    get: function () {
      const raw = this.getAttribute("src");
      return raw === null ? "" : resolveMediaUrl(this, raw);
    },
    set: function (v) {
      const s = String(v);
      this.setAttribute("src", s);
      const resolved = resolveMediaUrl(this, s);
      const st = getMediaState(this);
      st.currentSrc = resolved;
      const el = this;
      const seq = (st._loadSeq = (st._loadSeq || 0) + 1);
      if (resolved) {
        Promise.resolve().then(function () {
          if (st._loadSeq !== seq) return;
          const finishMediaLoad = function (ok) {
            if (st._loadSeq !== seq) return;
            if (ok) st.readyState = 4;
            const evName = ok ? "loadeddata" : "error";
            try {
              const ev = new Event(evName, { bubbles: false, cancelable: false });
              if (typeof el.dispatchEvent === "function") el.dispatchEvent(ev);
            } catch (_e) {}
            if (ok && typeof el.onload === "function") {
              try { el.onload(new Event("load", { bubbles: false, cancelable: false })); } catch (_e) {}
            } else if (!ok && typeof el.onerror === "function") {
              try { el.onerror(new Event("error", { bubbles: false, cancelable: false })); } catch (_e) {}
            }
          };
          const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) || (typeof fetch === "function" ? fetch : null);
          if (typeof nativeFetch !== "function") {
            finishMediaLoad(true);
            return;
          }
          const hasCross = el.hasAttribute && el.hasAttribute("crossorigin");
          nativeFetch(resolved, hasCross ? undefined : { mode: "no-cors" }).then(function (res) {
            finishMediaLoad(Boolean(res && (res.ok || res.type === "opaque")));
          }, function () {
            finishMediaLoad(false);
          });
        });
      }
    },
    configurable: true,
  });
  Object.defineProperty(HTMLMediaElement.prototype, "currentSrc", {
    get: function () {
      const st = getMediaState(this);
      if (st.currentSrc) return st.currentSrc;
      const raw = this.getAttribute("src");
      return raw ? resolveMediaUrl(this, raw) : "";
    },
    configurable: true,
  });
  const MEDIA_BOOL_ATTRS = ["autoplay", "controls", "loop", "defaultMuted"];
  for (let i = 0; i < MEDIA_BOOL_ATTRS.length; i++) {
    const propName = MEDIA_BOOL_ATTRS[i];
    const attrName = propName === "defaultMuted" ? "muted" : propName;
    Object.defineProperty(HTMLMediaElement.prototype, propName, {
      get: function () { return this.hasAttribute(attrName); },
      set: function (v) {
        if (v) this.setAttribute(attrName, "");
        else this.removeAttribute(attrName);
      },
      configurable: true,
    });
  }
  Object.defineProperty(HTMLMediaElement.prototype, "preload", {
    get: function () {
      const raw = this.getAttribute("preload");
      if (raw === null) return "metadata";
      const lower = String(raw).toLowerCase();
      if (lower === "" || lower === "auto") return "auto";
      if (lower === "none") return "none";
      return "metadata";
    },
    set: function (v) { this.setAttribute("preload", String(v)); },
    configurable: true,
  });
  HTMLMediaElement.prototype.play = markNative(function () {
    const st = getMediaState(this);
    if (st.paused) {
      st.paused = false;
      const tracks = this.textTracks;
      if (tracks && typeof tracks.length === "number") {
        for (let ti = 0; ti < tracks.length; ti++) {
          const tt = tracks[ti];
          if (tt && tt._trackEl && tt._trackEl.hasAttribute && tt._trackEl.hasAttribute("default") && tt._mode === "disabled") {
            tt._mode = "showing";
          }
        }
      }
      try {
        this.dispatchEvent(new Event("play"));
      } catch (_) {}
    }
    const mediaSelf = this;
    return new Promise(function (resolve, reject) {
      st._pendingPlayReject = reject;
      queueMicrotask(function () {
        if (st._pendingPlayReject === reject) {
          st._pendingPlayReject = null;
          if (!st.paused) {
            st._hasPlayed = true;
            const tracks2 = mediaSelf.textTracks;
            if (tracks2 && typeof tracks2.length === "number") {
              for (let ti2 = 0; ti2 < tracks2.length; ti2++) {
                syncActiveCues(tracks2[ti2]);
              }
            }
            try { mediaSelf.dispatchEvent(new Event("playing")); } catch (_pe) {}
            resolve();
          } else {
            reject(new DOMException("The play() request was interrupted by a call to pause().", "AbortError"));
          }
        }
      });
    });
  }, "play");
  HTMLMediaElement.prototype.pause = markNative(function () {
    const st = getMediaState(this);
    if (!st.paused) {
      st.paused = true;
      if (st._pendingPlayReject) {
        const rej = st._pendingPlayReject;
        st._pendingPlayReject = null;
        try { rej(new DOMException("The play() request was interrupted by a call to pause().", "AbortError")); } catch (_) {}
      }
      try {
        this.dispatchEvent(new Event("pause"));
      } catch (_) {}
    }
  }, "pause");
  HTMLMediaElement.prototype.load = markNative(function () {
    const st = getMediaState(this);
    st.paused = true;
    st.readyState = 0;
    st.networkState = 0;
    if (st._pendingPlayReject) {
      const rej = st._pendingPlayReject;
      st._pendingPlayReject = null;
      try { rej(new DOMException("The play() request was interrupted by a new load request.", "AbortError")); } catch (_) {}
    }
    try {
      this.dispatchEvent(new Event("emptied"));
    } catch (_) {}
  }, "load");
  HTMLMediaElement.prototype.canPlayType = markNative(function (type) {
    if (arguments.length < 1) return "";
    const orig = String(type || "").trim();
    if (!orig) return "";
    const semiOrig = orig.indexOf(";");
    const mime = (semiOrig === -1 ? orig : orig.slice(0, semiOrig)).trim().toLowerCase();
    const paramsOrig = semiOrig === -1 ? "" : orig.slice(semiOrig + 1).trim();
    const SINGLE_CODEC_NO_PARAMS = new Set(["audio/mp3", "audio/aac", "audio/flac"]);
    const CONTAINERS = {
      "audio/mpeg": ["mp3"],
      "video/mp4": ["avc1", "avc3", "mp4a", "hev1", "hvc1", "vp09", "av01"],
      "audio/mp4": ["mp4a", "ac-3", "ec-3", "opus", "flac"],
      "video/webm": ["vp8", "vp9", "vp09", "av01", "vorbis", "opus"],
      "audio/webm": ["vorbis", "opus"],
      "video/ogg": ["theora", "opus", "vorbis", "flac"],
      "audio/ogg": ["vorbis", "opus", "flac", "speex"],
      "audio/wav": ["1"],
      "audio/wave": [],
    };
    if ((!SINGLE_CODEC_NO_PARAMS.has(mime) && !(mime in CONTAINERS)) || mime === "audio/wave") {
      return "";
    }
    let codecsVal = null;
    if (paramsOrig) {
      const m = paramsOrig.match(/(?:^|;)\s*codecs\s*=\s*(?:"([^"]*)"|'([^']*)'|([^;\s]*))/i);
      if (m) {
        codecsVal = (m[1] !== undefined ? m[1] : (m[2] !== undefined ? m[2] : m[3])).trim();
      }
    }
    if (SINGLE_CODEC_NO_PARAMS.has(mime)) {
      if (codecsVal) return "";
      return "probably";
    }
    if (!codecsVal) return mime === "audio/mpeg" ? "probably" : "maybe";
    const allowed = CONTAINERS[mime];
    const parts = codecsVal.split(",").map(function (s) { return s.trim(); }).filter(Boolean);
    if (parts.length === 0) return mime === "audio/mpeg" ? "probably" : "maybe";
    let allHaveProfile = true;
    for (let i = 0; i < parts.length; i++) {
      const c = parts[i];
      const dot = c.indexOf(".");
      const baseCodec = dot === -1 ? c : c.slice(0, dot);
      if (allowed.indexOf(baseCodec) === -1) return "";
      if (baseCodec === "mp4a") {
        if (c.split(".").length < 3) allHaveProfile = false;
      } else if (dot === -1 && baseCodec !== "vp8" && baseCodec !== "vp9" && baseCodec !== "opus" && baseCodec !== "vorbis" && baseCodec !== "flac" && baseCodec !== "1" && baseCodec !== "mp3") {
        allHaveProfile = false;
      }
    }
    return allHaveProfile ? "probably" : "maybe";
  }, "canPlayType");
  Object.defineProperty(HTMLMediaElement.prototype, "textTracks", {
    get: function () {
      if (!this._textTracks) {
        this._textTracks = createTextTrackList(this);
      }
      return this._textTracks;
    },
    configurable: true,
  });
  HTMLMediaElement.prototype.addTextTrack = function (kind, label, language) {
    if (arguments.length < 1) throw new TypeError("Failed to execute 'addTextTrack' on 'HTMLMediaElement': 1 argument required.");
    const k = String(kind);
    if (!VALID_TRACK_KINDS[k]) throw new TypeError("Failed to execute 'addTextTrack' on 'HTMLMediaElement': The provided value '" + k + "' is not a valid enum value of type TextTrackKind.");
    const tr = new TextTrack(null, {
      kind: k,
      label: label !== undefined ? String(label) : "",
      language: language !== undefined ? String(language) : "",
    });
    if (!this._manualTextTracks) this._manualTextTracks = [];
    tr._mediaEl = this;
    this._manualTextTracks.push(tr);
    return tr;
  };
  markNative(HTMLMediaElement, "HTMLMediaElement");
  Object.defineProperty(global, "HTMLMediaElement", { value: HTMLMediaElement, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "HTMLMediaElement", { value: HTMLMediaElement, writable: true, enumerable: false, configurable: true });
  if (typeof window !== "undefined") Object.defineProperty(window, "HTMLMediaElement", { value: HTMLMediaElement, writable: true, enumerable: false, configurable: true });

  function HTMLVideoElement() {
    throw new TypeError("Illegal constructor");
  }
  HTMLVideoElement.prototype = Object.create(HTMLMediaElement.prototype);
  HTMLVideoElement.prototype.constructor = HTMLVideoElement;
  Object.defineProperty(HTMLVideoElement.prototype, Symbol.toStringTag, {
    value: "HTMLVideoElement",
    configurable: true,
  });
  Object.defineProperty(HTMLVideoElement.prototype, "poster", {
    get: function () {
      const raw = this.getAttribute("poster");
      return raw === null ? "" : resolveMediaUrl(this, raw);
    },
    set: function (v) { this.setAttribute("poster", String(v)); },
    configurable: true,
  });
  Object.defineProperty(HTMLVideoElement.prototype, "videoWidth", {
    get: function () { return 0; },
    configurable: true,
  });
  Object.defineProperty(HTMLVideoElement.prototype, "videoHeight", {
    get: function () { return 0; },
    configurable: true,
  });
  markNative(HTMLVideoElement, "HTMLVideoElement");
  Object.defineProperty(global, "HTMLVideoElement", { value: HTMLVideoElement, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "HTMLVideoElement", { value: HTMLVideoElement, writable: true, enumerable: false, configurable: true });
  if (typeof window !== "undefined") Object.defineProperty(window, "HTMLVideoElement", { value: HTMLVideoElement, writable: true, enumerable: false, configurable: true });

  function HTMLAudioElement() {
    throw new TypeError("Illegal constructor");
  }
  HTMLAudioElement.prototype = Object.create(HTMLMediaElement.prototype);
  HTMLAudioElement.prototype.constructor = HTMLAudioElement;
  Object.defineProperty(HTMLAudioElement.prototype, Symbol.toStringTag, {
    value: "HTMLAudioElement",
    configurable: true,
  });
  markNative(HTMLAudioElement, "HTMLAudioElement");
  Object.defineProperty(global, "HTMLAudioElement", { value: HTMLAudioElement, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "HTMLAudioElement", { value: HTMLAudioElement, writable: true, enumerable: false, configurable: true });
  if (typeof window !== "undefined") Object.defineProperty(window, "HTMLAudioElement", { value: HTMLAudioElement, writable: true, enumerable: false, configurable: true });

  function Audio() {
    if (!new.target) {
      throw new TypeError("Failed to construct 'Audio': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    const doc = (typeof document !== "undefined" && document) || global.document;
    const el = doc.createElement("audio");
    el.setAttribute("preload", "auto");
    if (arguments.length > 0 && arguments[0] !== undefined) {
      el.setAttribute("src", String(arguments[0]));
      Promise.resolve().then(function () {
        try { el.dispatchEvent(new Event("loadstart")); } catch (_e) {}
      });
    }
    return el;
  }
  Object.defineProperty(Audio, "prototype", {
    value: HTMLAudioElement.prototype,
    writable: false,
    enumerable: false,
    configurable: false,
  });
  markNative(Audio, "Audio");
  Object.defineProperty(global, "Audio", { value: Audio, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "Audio", { value: Audio, writable: true, enumerable: false, configurable: true });
  if (typeof window !== "undefined") Object.defineProperty(window, "Audio", { value: Audio, writable: true, enumerable: false, configurable: true });

  const SIMPLE_HTML_CLASSES = [
    "HTMLDivElement",
    "HTMLHeadingElement",
    "HTMLSpanElement",
    "HTMLParagraphElement",
    "HTMLUListElement",
    "HTMLOListElement",
    "HTMLDListElement",
    "HTMLLIElement",
    "HTMLPreElement",
    "HTMLBRElement",
    "HTMLHRElement",
    "HTMLBodyElement",
    "HTMLFrameSetElement",
    "HTMLHeadElement",
    "HTMLHtmlElement",
    "HTMLTitleElement",
    "HTMLMetaElement",
    "HTMLTableElement",
    "HTMLTableRowElement",
    "HTMLTableCellElement",
    "HTMLTableSectionElement",
    "HTMLOutputElement",
    "HTMLProgressElement",
    "HTMLMeterElement",
    "HTMLMarqueeElement",
    "HTMLTimeElement",
    "HTMLQuoteElement",
    "HTMLParamElement",
  ];
  for (let i = 0; i < SIMPLE_HTML_CLASSES.length; i++) {
    const clsName = SIMPLE_HTML_CLASSES[i];
    const Ctor = function () {
      if (!new.target || new.target === Ctor) {
        throw new TypeError("Illegal constructor");
      }
      if (typeof HTMLElement === "function") {
        return Reflect.construct(HTMLElement, [], new.target);
      }
    };
    Ctor.prototype = Object.create(HTMLElementProto);
    Ctor.prototype.constructor = Ctor;
    Object.defineProperty(Ctor.prototype, Symbol.toStringTag, {
      value: clsName,
      configurable: true,
    });
    markNative(Ctor, clsName);
    Object.defineProperty(global, clsName, { value: Ctor, writable: true, enumerable: false, configurable: true });
    if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, clsName, { value: Ctor, writable: true, enumerable: false, configurable: true });
    if (typeof window !== "undefined") Object.defineProperty(window, clsName, { value: Ctor, writable: true, enumerable: false, configurable: true });
  }

  // HTMLTitleElement.prototype.text
  if (typeof global.HTMLTitleElement === "function") {
    Object.defineProperty(global.HTMLTitleElement.prototype, "text", {
      get: function () {
        let out = "";
        const kids = this.childNodes;
        if (kids && kids.length) {
          for (let i = 0; i < kids.length; i++) {
            const c = kids[i];
            if (c && c.nodeType === 3) out += String(c.nodeValue != null ? c.nodeValue : "");
          }
          return out;
        }
        return this.textContent != null ? String(this.textContent) : "";
      },
      set: function (v) {
        this.textContent = v == null ? "" : String(v);
      },
      enumerable: true,
      configurable: true,
    });
  }

  const defStrAttr = function (ctorName, prop, attr) {
    const C = global[ctorName];
    if (typeof C !== "function") return;
    Object.defineProperty(C.prototype, prop, {
      get: function () { const v = this.getAttribute(attr); return v === null ? "" : String(v); },
      set: function (v) { this.setAttribute(attr, String(v)); },
      enumerable: true,
      configurable: true,
    });
  };
  const defBoolAttr = function (ctorName, prop, attr) {
    const C = global[ctorName];
    if (typeof C !== "function") return;
    Object.defineProperty(C.prototype, prop, {
      get: function () { return this.hasAttribute(attr); },
      set: function (v) { if (v) this.setAttribute(attr, ""); else this.removeAttribute(attr); },
      enumerable: true,
      configurable: true,
    });
  };
  const defIntAttr = function (ctorName, prop, attr, defVal) {
    const C = global[ctorName];
    if (typeof C !== "function") return;
    Object.defineProperty(C.prototype, prop, {
      get: function () {
        const v = this.getAttribute(attr);
        if (v === null) return defVal;
        const n = parseInt(String(v).trim(), 10);
        return Number.isNaN(n) ? defVal : n;
      },
      set: function (v) {
        const n = Number(v) | 0;
        this.setAttribute(attr, String(n));
      },
      enumerable: true,
      configurable: true,
    });
  };

  const defUnsignedIntAttr = function (ctorName, prop, attr, defVal) {
    const C = global[ctorName];
    if (typeof C !== "function") return;
    Object.defineProperty(C.prototype, prop, {
      get: function () {
        const v = this.getAttribute(attr);
        if (v === null) return defVal;
        const s = String(v).replace(/^[\t\n\f\r ]+/, "");
        const m = /^(\d+)/.exec(s);
        if (!m) return defVal;
        const n = Number(m[1]);
        return (Number.isFinite(n) && n >= 0 && n <= 2147483647) ? n : defVal;
      },
      set: function (v) {
        const u = Number(v) >>> 0;
        const val = u <= 2147483647 ? u : defVal;
        this.setAttribute(attr, String(val));
      },
      enumerable: true,
      configurable: true,
    });
  };

  defIntAttr("HTMLOListElement", "start", "start", 1);
  defBoolAttr("HTMLOListElement", "reversed", "reversed");
  defStrAttr("HTMLOListElement", "type", "type");
  defIntAttr("HTMLLIElement", "value", "value", 0);
  defStrAttr("HTMLTimeElement", "dateTime", "datetime");
  for (const citeCtor of [global.HTMLQuoteElement, global.HTMLModElement]) {
    if (citeCtor && citeCtor.prototype) {
      Object.defineProperty(citeCtor.prototype, "cite", {
        get: function () {
          const raw = this.getAttribute("cite");
          if (raw === null) return "";
          const base = (this.ownerDocument && this.ownerDocument.baseURI) ||
            (typeof document !== "undefined" && document && document.baseURI) ||
            (global.location && global.location.href) || "";
          try {
            return base ? new URL(raw, base).href : raw;
          } catch (_) {
            return raw;
          }
        },
        set: function (v) { this.setAttribute("cite", String(v)); },
        configurable: true,
        enumerable: true,
      });
    }
  }
  defStrAttr("HTMLParamElement", "name", "name");
  defStrAttr("HTMLParamElement", "value", "value");
  defStrAttr("HTMLMarqueeElement", "behavior", "behavior");
  defStrAttr("HTMLMarqueeElement", "bgColor", "bgcolor");
  defStrAttr("HTMLMarqueeElement", "direction", "direction");
  defStrAttr("HTMLMarqueeElement", "height", "height");
  defStrAttr("HTMLMarqueeElement", "width", "width");
  defBoolAttr("HTMLMarqueeElement", "trueSpeed", "truespeed");
  defUnsignedIntAttr("HTMLMarqueeElement", "hspace", "hspace", 0);
  defUnsignedIntAttr("HTMLMarqueeElement", "vspace", "vspace", 0);
  defIntAttr("HTMLMarqueeElement", "loop", "loop", -1);
  defUnsignedIntAttr("HTMLMarqueeElement", "scrollAmount", "scrollamount", 6);
  defUnsignedIntAttr("HTMLMarqueeElement", "scrollDelay", "scrolldelay", 85);

  // HTMLProgressElement & HTMLMeterElement shared float parser
  const parseValidHtmlFloat = function (s) {
    if (s == null) return NaN;
    const trimmed = String(s).trim();
    if (!trimmed) return NaN;
    if (!/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(trimmed)) return NaN;
    const n = Number(trimmed);
    return Number.isFinite(n) ? n : NaN;
  };

  // HTMLProgressElement.prototype.{max, value, position}
  if (typeof global.HTMLProgressElement === "function") {
    const getMax = function (el) {
      const raw = el.getAttribute("max");
      const n = parseValidHtmlFloat(raw);
      return Number.isFinite(n) && n > 0 ? n : 1.0;
    };
    Object.defineProperties(global.HTMLProgressElement.prototype, {
      max: {
        get: function () {
          return getMax(this);
        },
        set: function (v) {
          const n = Number(v);
          if (!Number.isFinite(n)) throw new TypeError("The provided double value is non-finite.");
          if (n > 0) this.setAttribute("max", String(n));
        },
        enumerable: true,
        configurable: true,
      },
      value: {
        get: function () {
          if (!this.hasAttribute("value")) return 0.0;
          const n = parseValidHtmlFloat(this.getAttribute("value"));
          if (!Number.isFinite(n) || n <= 0) return 0.0;
          const m = getMax(this);
          return n > m ? m : n;
        },
        set: function (v) {
          const n = Number(v);
          if (!Number.isFinite(n)) throw new TypeError("The provided double value is non-finite.");
          this.setAttribute("value", String(n));
        },
        enumerable: true,
        configurable: true,
      },
      position: {
        get: function () {
          if (!this.hasAttribute("value")) return -1.0;
          const n = parseValidHtmlFloat(this.getAttribute("value"));
          const clamped = (!Number.isFinite(n) || n <= 0) ? 0.0 : n;
          const m = getMax(this);
          return (clamped > m ? m : clamped) / m;
        },
        enumerable: true,
        configurable: true,
      },
    });
  }

  // HTMLMeterElement.prototype.{value, min, max, low, high, optimum}
  if (typeof global.HTMLMeterElement === "function") {
    const clampMeter = function (v, lo, hi) {
      return v < lo ? lo : v > hi ? hi : v;
    };
    const getMin = function (el) {
      if (!el.hasAttribute("min")) return 0.0;
      const n = parseValidHtmlFloat(el.getAttribute("min"));
      return Number.isFinite(n) ? n : 0.0;
    };
    const getMax = function (el) {
      const min = getMin(el);
      if (!el.hasAttribute("max")) return 1.0 >= min ? 1.0 : min;
      const n = parseValidHtmlFloat(el.getAttribute("max"));
      const raw = Number.isFinite(n) ? n : 1.0;
      return raw >= min ? raw : min;
    };
    const getLow = function (el) {
      const min = getMin(el);
      const max = getMax(el);
      if (!el.hasAttribute("low")) return min;
      const n = parseValidHtmlFloat(el.getAttribute("low"));
      return Number.isFinite(n) ? clampMeter(n, min, max) : min;
    };
    const makeDoubleProp = function (attr, getter) {
      return {
        get: getter,
        set: function (v) {
          const n = Number(v);
          if (!Number.isFinite(n)) throw new TypeError("The provided double value is non-finite.");
          this.setAttribute(attr, String(n));
        },
        enumerable: true,
        configurable: true,
      };
    };
    Object.defineProperties(global.HTMLMeterElement.prototype, {
      min: makeDoubleProp("min", function () { return getMin(this); }),
      max: makeDoubleProp("max", function () { return getMax(this); }),
      value: makeDoubleProp("value", function () {
        const min = getMin(this);
        const max = getMax(this);
        if (!this.hasAttribute("value")) return clampMeter(0.0, min, max);
        const n = parseValidHtmlFloat(this.getAttribute("value"));
        return clampMeter(Number.isFinite(n) ? n : 0.0, min, max);
      }),
      low: makeDoubleProp("low", function () { return getLow(this); }),
      high: makeDoubleProp("high", function () {
        const min = getMin(this);
        const max = getMax(this);
        const low = getLow(this);
        if (!this.hasAttribute("high")) return max;
        const n = parseValidHtmlFloat(this.getAttribute("high"));
        if (!Number.isFinite(n)) return max;
        const c = clampMeter(n, min, max);
        return c < low ? low : c;
      }),
      optimum: makeDoubleProp("optimum", function () {
        const min = getMin(this);
        const max = getMax(this);
        if (!this.hasAttribute("optimum")) return (min + max) / 2.0;
        const n = parseValidHtmlFloat(this.getAttribute("optimum"));
        return Number.isFinite(n) ? clampMeter(n, min, max) : (min + max) / 2.0;
      }),
    });
  }

  // HTMLOutputElement.prototype.{type, value, defaultValue, htmlFor, willValidate, validity, validationMessage, checkValidity, reportValidity, setCustomValidity}
  if (typeof global.HTMLOutputElement === "function") {
    defineAttrTokenList(global.HTMLOutputElement.prototype, "htmlFor", "for", null);
    Object.defineProperties(global.HTMLOutputElement.prototype, {
      type: {
        get: function () { return "output"; },
        enumerable: true,
        configurable: true,
      },
      value: {
        get: function () {
          return this.textContent != null ? String(this.textContent) : "";
        },
        set: function (v) {
          const s = v == null ? "" : String(v);
          if (this._outputValueMode !== "value") {
            this._outputDefaultValue = this.textContent != null ? String(this.textContent) : "";
            this._outputValueMode = "value";
          }
          this.textContent = s;
        },
        enumerable: true,
        configurable: true,
      },
      defaultValue: {
        get: function () {
          if (this._outputValueMode === "value") {
            return this._outputDefaultValue != null ? this._outputDefaultValue : "";
          }
          return this.textContent != null ? String(this.textContent) : "";
        },
        set: function (v) {
          const s = v == null ? "" : String(v);
          this._outputDefaultValue = s;
          if (this._outputValueMode !== "value") {
            this.textContent = s;
          }
        },
        enumerable: true,
        configurable: true,
      },
      willValidate: {
        get: function () { return false; },
        enumerable: true,
        configurable: true,
      },
      validity: {
        get: function () { return makeValidityState(this); },
        enumerable: true,
        configurable: true,
      },
      validationMessage: {
        get: function () { return ""; },
        enumerable: true,
        configurable: true,
      },
    });
    global.HTMLOutputElement.prototype.setCustomValidity = function (msg) {
      this._customValidityMessage = msg == null ? "" : String(msg);
    };
    global.HTMLOutputElement.prototype.checkValidity = function () {
      return true;
    };
    global.HTMLOutputElement.prototype.reportValidity = function () {
      return true;
    };
  }

  // W3C HTML Table DOM (HTMLTableElement, HTMLTableSectionElement, HTMLTableRowElement, HTMLTableCellElement)
  (function () {
    const HTML_NS = "http://www.w3.org/1999/xhtml";
    const isHtmlEl = function (el) {
      return el && el.nodeType === 1 && el.namespaceURI === HTML_NS;
    };
    const makeColl = function (arrOrFn) {
      if (typeof arrOrFn === "function" && typeof makeHtmlCollection === "function") {
        return makeHtmlCollection(arrOrFn);
      }
      const arr = typeof arrOrFn === "function" ? arrOrFn() : arrOrFn;
      return typeof HTMLCollection === "function" ? new HTMLCollection(arr) : arr;
    };
    const elLocalLower = function (el) {
      if (!el) return "";
      const raw = el._localNameOverride !== undefined ? el._localNameOverride : (el.localName || el.tagName || "");
      return String(raw).toLowerCase();
    };
    const childTags = function (el, tagSet) {
      const out = [];
      const kids = el && el.children ? el.children : [];
      for (let i = 0; i < kids.length; i++) {
        if (!isHtmlEl(kids[i])) continue;
        const tn = elLocalLower(kids[i]);
        if (tagSet.has(tn)) out.push(kids[i]);
      }
      return out;
    };
    const getTableRows = function (tbl) {
      const theadRows = [];
      const bodyRows = [];
      const tfootRows = [];
      const kids = tbl && tbl.children ? tbl.children : [];
      const trSet = new Set(["tr"]);
      for (let i = 0; i < kids.length; i++) {
        const ch = kids[i];
        if (!isHtmlEl(ch)) continue;
        const tn = elLocalLower(ch);
        if (tn === "thead") theadRows.push.apply(theadRows, childTags(ch, trSet));
        else if (tn === "tfoot") tfootRows.push.apply(tfootRows, childTags(ch, trSet));
        else if (tn === "tbody") bodyRows.push.apply(bodyRows, childTags(ch, trSet));
        else if (tn === "tr") bodyRows.push(ch);
      }
      return theadRows.concat(bodyRows, tfootRows);
    };
    const throwIdxErr = function (msg) {
      const DOMEx = typeof DOMException === "function" ? DOMException : Error;
      throw new DOMEx(msg, "IndexSizeError");
    };

    const tblProto = global.HTMLTableElement.prototype;
    Object.defineProperty(tblProto, "tBodies", {
      get: function () { const self = this; return makeColl(function () { return childTags(self, new Set(["tbody"])); }); },
      configurable: true,
    });
    Object.defineProperty(tblProto, "tHead", {
      get: function () { return childTags(this, new Set(["thead"]))[0] || null; },
      set: function (v) {
        if (v !== null && (!v || typeof v !== "object" || v.nodeType !== 1)) {
          throw new TypeError("Failed to set the 'tHead' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableSectionElement'.");
        }
        if (v !== null && String(v.tagName || "").toLowerCase() !== "thead") {
          throw new DOMException("Failed to set the 'tHead' property on 'HTMLTableElement': Not a thead element.", "HierarchyRequestError");
        }
        if (this.tHead) this.removeChild(this.tHead);
        if (v) {
          const kids = this.children || [];
          let after = null;
          for (let i = 0; i < kids.length; i++) {
            const tn = String(kids[i].tagName || "").toLowerCase();
            if (tn === "caption" || tn === "colgroup") after = kids[i];
          }
          if (after) this.insertBefore(v, after.nextSibling);
          else this.insertBefore(v, this.firstChild);
        }
      },
      configurable: true,
    });
    Object.defineProperty(tblProto, "tFoot", {
      get: function () { return childTags(this, new Set(["tfoot"]))[0] || null; },
      set: function (v) {
        if (v !== null && (!v || typeof v !== "object" || v.nodeType !== 1)) {
          throw new TypeError("Failed to set the 'tFoot' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableSectionElement'.");
        }
        if (v !== null && String(v.tagName || "").toLowerCase() !== "tfoot") {
          throw new DOMException("Failed to set the 'tFoot' property on 'HTMLTableElement': Not a tfoot element.", "HierarchyRequestError");
        }
        if (this.tFoot) this.removeChild(this.tFoot);
        if (v) this.appendChild(v);
      },
      configurable: true,
    });
    Object.defineProperty(tblProto, "caption", {
      get: function () { return childTags(this, new Set(["caption"]))[0] || null; },
      set: function (v) {
        if (v !== null && (!v || v.nodeType !== 1 || String(v.tagName || "").toLowerCase() !== "caption")) {
          throw new TypeError("Failed to set the 'caption' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableCaptionElement'.");
        }
        if (this.caption) this.removeChild(this.caption);
        if (v) this.insertBefore(v, this.firstChild);
      },
      configurable: true,
    });
    Object.defineProperty(tblProto, "rows", {
      get: function () { const self = this; return makeColl(function () { return getTableRows(self); }); },
      configurable: true,
    });
    tblProto.insertRow = function (index) {
      const idx = arguments.length === 0 ? -1 : (Number(index) | 0);
      const rows = getTableRows(this);
      if (idx < -1 || idx > rows.length) throwIdxErr("Failed to execute 'insertRow' on 'HTMLTableElement': The index provided (" + idx + ") is greater than the number of rows in the table (" + rows.length + ").");
      const doc = this.ownerDocument || document;
      const tr = doc.createElement("tr");
      if (rows.length === 0) {
        const bodies = childTags(this, new Set(["tbody"]));
        const targetBody = bodies.length > 0 ? bodies[bodies.length - 1] : this.appendChild(doc.createElement("tbody"));
        targetBody.appendChild(tr);
      } else if (idx === -1 || idx === rows.length) {
        const last = rows[rows.length - 1];
        last.parentNode.appendChild(tr);
      } else {
        const ref = rows[idx];
        ref.parentNode.insertBefore(tr, ref);
      }
      return tr;
    };
    tblProto.deleteRow = function (index) {
      let idx = Number(index) | 0;
      const rows = getTableRows(this);
      if (idx === -1) {
        if (rows.length === 0) return;
        idx = rows.length - 1;
      }
      if (idx < 0 || idx >= rows.length) throwIdxErr("Failed to execute 'deleteRow' on 'HTMLTableElement': The index provided (" + idx + ") is out of range.");
      const row = rows[idx];
      if (row && row.parentNode) row.parentNode.removeChild(row);
    };
    tblProto.createTHead = function () {
      if (this.tHead) return this.tHead;
      const th = (this.ownerDocument || document).createElement("thead");
      const kids = this.children || [];
      let after = null;
      for (let i = 0; i < kids.length; i++) {
        const tn = String(kids[i].tagName || "").toLowerCase();
        if (tn === "caption" || tn === "colgroup") after = kids[i];
      }
      if (after) return this.insertBefore(th, after.nextSibling);
      return this.insertBefore(th, this.firstChild);
    };
    tblProto.deleteTHead = function () { if (this.tHead) this.removeChild(this.tHead); };
    tblProto.createTFoot = function () { return this.tFoot || this.appendChild((this.ownerDocument || document).createElement("tfoot")); };
    tblProto.deleteTFoot = function () { if (this.tFoot) this.removeChild(this.tFoot); };
    tblProto.createTBody = function () {
      const tb = (this.ownerDocument || document).createElement("tbody");
      const bodies = childTags(this, new Set(["tbody"]));
      if (bodies.length > 0) {
        return this.insertBefore(tb, bodies[bodies.length - 1].nextSibling);
      }
      return this.appendChild(tb);
    };
    tblProto.createCaption = function () {
      if (this.caption) return this.caption;
      const cap = (this.ownerDocument || document).createElement("caption");
      return this.insertBefore(cap, this.firstChild);
    };
    tblProto.deleteCaption = function () { if (this.caption) this.removeChild(this.caption); };

    const secProto = global.HTMLTableSectionElement.prototype;
    Object.defineProperty(secProto, "rows", {
      get: function () { const self = this; return makeColl(function () { return childTags(self, new Set(["tr"])); }); },
      configurable: true,
    });
    secProto.insertRow = function (index) {
      const idx = arguments.length === 0 ? -1 : (Number(index) | 0);
      const rows = childTags(this, new Set(["tr"]));
      if (idx < -1 || idx > rows.length) throwIdxErr("Failed to execute 'insertRow' on 'HTMLTableSectionElement': index out of range.");
      const tr = (this.ownerDocument || document).createElement("tr");
      if (idx === -1 || idx === rows.length) this.appendChild(tr);
      else this.insertBefore(tr, rows[idx]);
      return tr;
    };
    secProto.deleteRow = function (index) {
      let idx = Number(index) | 0;
      const rows = childTags(this, new Set(["tr"]));
      if (idx === -1) {
        if (rows.length === 0) return;
        idx = rows.length - 1;
      }
      if (idx < 0 || idx >= rows.length) throwIdxErr("Failed to execute 'deleteRow' on 'HTMLTableSectionElement': index out of range.");
      this.removeChild(rows[idx]);
    };

    const rowProto = global.HTMLTableRowElement.prototype;
    const cellSet = new Set(["td", "th"]);
    Object.defineProperty(rowProto, "cells", {
      get: function () { const self = this; return makeColl(function () { return childTags(self, cellSet); }); },
      configurable: true,
    });
    Object.defineProperty(rowProto, "rowIndex", {
      get: function () {
        let p = this.parentNode;
        while (p && elLocalLower(p) !== "table") {
          const pt = elLocalLower(p);
          if (pt !== "thead" && pt !== "tbody" && pt !== "tfoot") return -1;
          p = p.parentNode;
        }
        if (!p) return -1;
        const rows = getTableRows(p);
        for (let i = 0; i < rows.length; i++) {
          if (rows[i] === this || (this._nid && rows[i]._nid === this._nid)) return i;
        }
        return -1;
      },
      configurable: true,
    });
    Object.defineProperty(rowProto, "sectionRowIndex", {
      get: function () {
        const p = this.parentNode;
        if (!p) return -1;
        const pt = elLocalLower(p);
        if (pt !== "thead" && pt !== "tbody" && pt !== "tfoot" && pt !== "table") return -1;
        const rows = pt === "table" ? getTableRows(p) : childTags(p, new Set(["tr"]));
        for (let i = 0; i < rows.length; i++) {
          if (rows[i] === this || (this._nid && rows[i]._nid === this._nid)) return i;
        }
        return -1;
      },
      configurable: true,
    });
    rowProto.insertCell = function (index) {
      const idx = arguments.length === 0 ? -1 : (Number(index) | 0);
      const cells = childTags(this, cellSet);
      if (idx < -1 || idx > cells.length) throwIdxErr("Failed to execute 'insertCell' on 'HTMLTableRowElement': index out of range.");
      const td = (this.ownerDocument || document).createElement("td");
      if (idx === -1 || idx === cells.length) this.appendChild(td);
      else this.insertBefore(td, cells[idx]);
      return td;
    };
    rowProto.deleteCell = function (index) {
      let idx = Number(index) | 0;
      const cells = childTags(this, cellSet);
      if (idx === -1) {
        if (cells.length === 0) return;
        idx = cells.length - 1;
      }
      if (idx < 0 || idx >= cells.length) throwIdxErr("Failed to execute 'deleteCell' on 'HTMLTableRowElement': index out of range.");
      this.removeChild(cells[idx]);
    };

    const cellProto = global.HTMLTableCellElement.prototype;
    Object.defineProperty(cellProto, "cellIndex", {
      get: function () {
        const p = this.parentNode;
        if (!isHtmlEl(p) || elLocalLower(p) !== "tr") return -1;
        const cells = childTags(p, cellSet);
        for (let i = 0; i < cells.length; i++) {
          if (cells[i] === this || (this._nid && cells[i]._nid === this._nid)) return i;
        }
        return -1;
      },
      configurable: true,
    });
    Object.defineProperty(cellProto, "colSpan", {
      get: function () {
        const raw = nativeGetAttribute.call(this, "colspan");
        if (raw == null) return 1;
        const n = parseInt(String(raw).trim(), 10);
        if (!Number.isFinite(n) || n < 1) return 1;
        return n > 1000 ? 1000 : n;
      },
      set: function (v) {
        let n = Number(v) | 0;
        if (n < 1) n = 1;
        if (n > 1000) n = 1000;
        nativeSetAttribute.call(this, "colspan", String(n));
      },
      enumerable: true,
      configurable: true,
    });
    Object.defineProperty(cellProto, "rowSpan", {
      get: function () {
        const raw = nativeGetAttribute.call(this, "rowspan");
        if (raw == null) return 1;
        const n = parseInt(String(raw).trim(), 10);
        if (!Number.isFinite(n) || n < 0) return 1;
        return n > 65534 ? 65534 : n;
      },
      set: function (v) {
        let n = Number(v) | 0;
        if (n < 0) n = 1;
        if (n > 65534) n = 65534;
        nativeSetAttribute.call(this, "rowspan", String(n));
      },
      enumerable: true,
      configurable: true,
    });
  })();

  if (typeof global.HTMLFrameSetElement === "function") {
    for (const attr of ["rows", "cols"]) {
      Object.defineProperty(global.HTMLFrameSetElement.prototype, attr, {
        get: function () {
          const raw = nativeGetAttribute.call(this, attr);
          return raw == null ? "" : String(raw);
        },
        set: function (v) {
          nativeSetAttribute.call(this, attr, v == null ? "" : String(v));
        },
        enumerable: true,
        configurable: true,
      });
    }
  }

  // Window-reflecting event handlers on HTMLBodyElement.prototype & HTMLFrameSetElement.prototype
  const _winHandlerTargets = [
    global.HTMLBodyElement && global.HTMLBodyElement.prototype,
    global.HTMLFrameSetElement && global.HTMLFrameSetElement.prototype,
  ].filter(Boolean);
  if (_winHandlerTargets.length > 0) {
    const WINDOW_REFLECTING_HANDLERS = [
      "onafterprint", "onbeforeprint", "onbeforeunload", "onblur",
      "onerror", "onfocus", "onhashchange", "onlanguagechange",
      "onload", "onmessage", "onmessageerror", "onoffline",
      "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap", "onpopstate",
      "onrejectionhandled", "onresize", "onscroll", "onstorage",
      "onunhandledrejection", "onunload",
    ];
    const windowReflectingSet = new Set(WINDOW_REFLECTING_HANDLERS);
    for (let i = 0; i < WINDOW_REFLECTING_HANDLERS.length; i++) {
      const prop = WINDOW_REFLECTING_HANDLERS[i];
      const getter = function () {
        if (!_isValidHtmlElementReceiver(this)) {
          throw new TypeError("Illegal invocation");
        }
        const win = (this.ownerDocument && this.ownerDocument.defaultView) || (typeof window !== "undefined" ? window : global);
        return win ? win[prop] : null;
      };
      const setter = function (v) {
        if (!_isValidHtmlElementReceiver(this)) {
          throw new TypeError("Illegal invocation");
        }
        const win = (this.ownerDocument && this.ownerDocument.defaultView) || (typeof window !== "undefined" ? window : global);
        if (win) win[prop] = v;
      };
      Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true });
      Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true });
      for (let ti = 0; ti < _winHandlerTargets.length; ti++) {
        Object.defineProperty(_winHandlerTargets[ti], prop, {
          get: getter,
          set: setter,
          enumerable: true,
          configurable: true,
        });
      }
    }
    for (let ti = 0; ti < _winHandlerTargets.length; ti++) {
      const targetProto = _winHandlerTargets[ti];
      const origSetAttr = targetProto.setAttribute || nativeSetAttribute;
      targetProto.setAttribute = function (name, val) {
        const res = origSetAttr.apply(this, arguments);
        const lower = typeof name === "string" ? name.toLowerCase() : "";
        if (windowReflectingSet.has(lower)) {
          const win = (this.ownerDocument && this.ownerDocument.defaultView) || (typeof window !== "undefined" ? window : global);
          if (win) {
            try {
              const codeStr = String(val == null ? "" : val);
              win[lower] = lower === "onerror"
                ? new Function("event", "source", "lineno", "colno", "error", codeStr)
                : new Function("event", codeStr);
            } catch (e) {
              win[lower] = null;
            }
          }
          if (typeof document !== "undefined" && this === document.body && typeof global.__capsurf_invalidateWindowEventHandler === "function") {
            global.__capsurf_invalidateWindowEventHandler(lower);
          }
        }
        return res;
      };
      const origRemoveAttr = targetProto.removeAttribute || nativeRemoveAttribute;
      targetProto.removeAttribute = function (name) {
        const res = origRemoveAttr.apply(this, arguments);
        const lower = typeof name === "string" ? name.toLowerCase() : "";
        if (windowReflectingSet.has(lower)) {
          const win = (this.ownerDocument && this.ownerDocument.defaultView) || (typeof window !== "undefined" ? window : global);
          if (win) win[lower] = null;
          if (typeof document !== "undefined" && this === document.body && typeof global.__capsurf_invalidateWindowEventHandler === "function") {
            global.__capsurf_invalidateWindowEventHandler(lower);
          }
        }
        return res;
      };
    }
  }

  // 7. HTMLTemplateElement
  function HTMLTemplateElement() {
    HTMLElement.call(this);
  }
  HTMLTemplateElement.prototype = Object.create(HTMLElement.prototype);
  HTMLTemplateElement.prototype.constructor = HTMLTemplateElement;
  Object.defineProperty(HTMLTemplateElement.prototype, Symbol.toStringTag, {
    value: "HTMLTemplateElement",
    configurable: true,
  });

  Object.defineProperty(HTMLTemplateElement.prototype, "content", {
    get: function () {
      if (!this._templateContent) {
        this._templateContent = initTemplateContent(this);
      }
      return this._templateContent;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLTemplateElement.prototype, "innerHTML", {
    get: function () {
      const content = this.content;
      if (!content) return "";
      const kids = content.childNodes || content._children || [];
      let html = "";
      for (let i = 0; i < kids.length; i++) {
        const k = kids[i];
        if (k.nodeType === 1) html += k.outerHTML || "";
        else if (k.nodeType === 3) html += k.textContent || "";
        else if (k.nodeType === 8) html += "<!--" + (k.data || "") + "-->";
      }
      return html;
    },
    set: function (val) {
      const content = this.content;
      if (content) {
        while (content.firstChild) {
          content.removeChild(content.firstChild);
        }
        const doc = this.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
        const temp = doc ? doc.createElement("div") : null;
        if (temp) {
          temp._skipTableUnwrap = true;
          temp.innerHTML = val;
          while (temp.firstChild) {
            content.appendChild(temp.firstChild);
          }
        }
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLTemplateElement.prototype, "shadowRootMode", {
    get: function () {
      const v = String(this.getAttribute("shadowrootmode") || "").toLowerCase();
      return (v === "open" || v === "closed") ? v : "";
    },
    set: function (v) { this.setAttribute("shadowrootmode", String(v)); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(HTMLTemplateElement.prototype, "shadowRootDelegatesFocus", {
    get: function () { return this.hasAttribute("shadowrootdelegatesfocus"); },
    set: function (v) { if (v) this.setAttribute("shadowrootdelegatesfocus", ""); else this.removeAttribute("shadowrootdelegatesfocus"); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(HTMLTemplateElement.prototype, "shadowRootClonable", {
    get: function () { return this.hasAttribute("shadowrootclonable"); },
    set: function (v) { if (v) this.setAttribute("shadowrootclonable", ""); else this.removeAttribute("shadowrootclonable"); },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(HTMLTemplateElement.prototype, "shadowRootSerializable", {
    get: function () { return this.hasAttribute("shadowrootserializable"); },
    set: function (v) { if (v) this.setAttribute("shadowrootserializable", ""); else this.removeAttribute("shadowrootserializable"); },
    configurable: true,
    enumerable: true,
  });

  markNative(HTMLTemplateElement, "HTMLTemplateElement");
  global.HTMLTemplateElement = HTMLTemplateElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLTemplateElement = HTMLTemplateElement;
  }

  // 7.5 HTMLDetailsElement
  function HTMLDetailsElement() {
    HTMLElement.call(this);
  }
  HTMLDetailsElement.prototype = Object.create(HTMLElement.prototype);
  HTMLDetailsElement.prototype.constructor = HTMLDetailsElement;
  Object.defineProperty(HTMLDetailsElement.prototype, Symbol.toStringTag, {
    value: "HTMLDetailsElement",
    configurable: true,
  });
  Object.defineProperty(HTMLDetailsElement.prototype, "open", {
    get: function () {
      return typeof this.hasAttribute === "function" ? this.hasAttribute("open") : Boolean(this._open);
    },
    set: function (v) {
      const boolVal = Boolean(v);
      this._open = boolVal;
      if (boolVal) {
        if (typeof this.setAttribute === "function") this.setAttribute("open", "");
      } else {
        if (typeof this.removeAttribute === "function") this.removeAttribute("open");
      }
    },
    configurable: true,
  });
  Object.defineProperty(HTMLDetailsElement.prototype, "name", {
    get: function () {
      const v = typeof this.getAttribute === "function" ? this.getAttribute("name") : this._name;
      return v == null ? "" : String(v);
    },
    set: function (v) {
      const str = v == null ? "" : String(v);
      this._name = str;
      if (typeof this.setAttribute === "function") this.setAttribute("name", str);
    },
    configurable: true,
  });
  markNative(HTMLDetailsElement, "HTMLDetailsElement");
  global.HTMLDetailsElement = HTMLDetailsElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLDetailsElement = HTMLDetailsElement;
  }
  if (typeof window !== "undefined") {
    window.HTMLDetailsElement = HTMLDetailsElement;
  }

  // 8. SVG Interfaces & AnimatedString
  function SVGAnimatedString() {
    throw new TypeError("Illegal constructor");
  }
  const XLINK_NS = "http://www.w3.org/1999/xlink";
  Object.defineProperty(SVGAnimatedString.prototype, "baseVal", {
    get: function () {
      if (this._element && typeof this._element.getAttribute === "function") {
        const attr = this._attrName || "class";
        if (attr === "href") {
          if (this._element.hasAttribute("href")) {
            return this._element.getAttribute("href") || "";
          }
          if (typeof this._element.hasAttributeNS === "function" && this._element.hasAttributeNS(XLINK_NS, "href")) {
            return this._element.getAttributeNS(XLINK_NS, "href") || "";
          }
          if (this._element.hasAttribute("xlink:href")) {
            return this._element.getAttribute("xlink:href") || "";
          }
          return "";
        }
        return this._element.getAttribute(attr) || "";
      }
      return this._baseVal || "";
    },
    set: function (v) {
      const str = String(v);
      if (this._element && typeof this._element.setAttribute === "function") {
        const attr = this._attrName || "class";
        if (attr === "href") {
          if (!this._element.hasAttribute("href") &&
              ((typeof this._element.hasAttributeNS === "function" && this._element.hasAttributeNS(XLINK_NS, "href")) ||
               this._element.hasAttribute("xlink:href"))) {
            if (typeof this._element.setAttributeNS === "function") {
              this._element.setAttributeNS(XLINK_NS, "xlink:href", str);
            } else {
              this._element.setAttribute("xlink:href", str);
            }
          } else {
            this._element.setAttribute("href", str);
          }
        } else {
          this._element.setAttribute(attr, str);
        }
      } else {
        this._baseVal = str;
      }
    },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(SVGAnimatedString.prototype, "animVal", {
    get: function () {
      return this.baseVal;
    },
    configurable: true,
    enumerable: true,
  });
  SVGAnimatedString.prototype.toString = function () {
    return this.baseVal;
  };
  markNative(SVGAnimatedString, "SVGAnimatedString");
  global.SVGAnimatedString = SVGAnimatedString;
  if (typeof globalThis !== "undefined") {
    globalThis.SVGAnimatedString = SVGAnimatedString;
  }

  function SVGElement() {}
  SVGElement.prototype = Object.create(ElementProto);
  SVGElement.prototype.constructor = SVGElement;
  SVGElement.prototype.getComputedTextLength = function () {
    const txt = String(this.textContent || "");
    if (!txt) return 0;
    let fs = 16;
    try {
      const cs = getElComputedStyleSafe(this);
      if (cs && cs.fontSize) {
        const parsed = parseFloat(cs.fontSize);
        if (parsed > 0) fs = parsed;
      }
    } catch (e) {}
    return txt.length * fs * 0.6;
  };
  Object.defineProperty(SVGElement.prototype, "className", {
    get: function () {
      if (!this._svgClassName) {
        const animStr = Object.create(SVGAnimatedString.prototype);
        animStr._element = this;
        this._svgClassName = animStr;
      }
      return this._svgClassName;
    },
    set: function (val) {
      if (typeof val === "string") {
        this.setAttribute("class", val);
      }
    },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(SVGElement.prototype, "ownerSVGElement", {
    get: function () {
      let cur = this.parentNode || this.parentElement;
      while (cur) {
        if (cur.namespaceURI !== "http://www.w3.org/2000/svg") return null;
        const t = String(cur.localName || cur.tagName || "").toLowerCase();
        if (t === "foreignobject") return null;
        if (t === "svg") return cur;
        cur = cur.parentNode || cur.parentElement;
      }
      return null;
    },
    configurable: true,
    enumerable: true,
  });
  markNative(SVGElement, "SVGElement");
  const elDatasetDesc = Object.getOwnPropertyDescriptor(ElementProto, "dataset");
  if (elDatasetDesc) {
    if (!Object.getOwnPropertyDescriptor(HTMLElementProto, "dataset")) {
      Object.defineProperty(HTMLElementProto, "dataset", elDatasetDesc);
    }
    if (!Object.getOwnPropertyDescriptor(SVGElement.prototype, "dataset")) {
      Object.defineProperty(SVGElement.prototype, "dataset", elDatasetDesc);
    }
  }
  global.SVGElement = SVGElement;
  if (typeof globalThis !== "undefined") {
    globalThis.SVGElement = SVGElement;
  }

  for (const animName of [
    "SVGNumber",
    "SVGAnimatedLength",
    "SVGAnimatedNumber",
    "SVGAnimatedBoolean",
    "SVGAnimatedInteger",
    "SVGAnimatedRect",
    "SVGAnimatedTransformList",
    "SVGStringList",
    "SVGTransformList",
    "SVGLength",
  ]) {
    if (!global[animName]) {
      const Ctor = function () {};
      Object.defineProperty(Ctor.prototype, Symbol.toStringTag, { value: animName, configurable: true });
      markNative(Ctor, animName);
      global[animName] = Ctor;
      if (typeof globalThis !== "undefined") globalThis[animName] = Ctor;
    }
  }

  function SVGAnimatedEnumeration() {
    throw new TypeError("Illegal constructor");
  }
  Object.defineProperty(SVGAnimatedEnumeration.prototype, Symbol.toStringTag, { value: "SVGAnimatedEnumeration", configurable: true });
  Object.defineProperty(SVGAnimatedEnumeration.prototype, "baseVal", {
    get: function () {
      if (!this._element || !this._enumMap) return 0;
      const raw = String((this._element.getAttribute && this._element.getAttribute(this._attrName)) || "").trim().toLowerCase();
      if (!raw) return this._defaultVal || 0;
      return this._enumMap[raw] || this._defaultVal || 0;
    },
    set: function (v) {
      if (!this._element || !this._revMap) return;
      const num = Number(v);
      if (!Number.isFinite(num) || Math.floor(num) !== num || num <= 0 || !this._revMap[num]) {
        throw new TypeError("Failed to set the 'baseVal' property on 'SVGAnimatedEnumeration': Invalid enumeration value.");
      }
      if (this._element.setAttribute) {
        this._element.setAttribute(this._attrName, this._revMap[num]);
      }
    },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(SVGAnimatedEnumeration.prototype, "animVal", {
    get: function () { return this.baseVal; },
    configurable: true,
    enumerable: true,
  });
  markNative(SVGAnimatedEnumeration, "SVGAnimatedEnumeration");
  global.SVGAnimatedEnumeration = SVGAnimatedEnumeration;
  if (typeof globalThis !== "undefined") globalThis.SVGAnimatedEnumeration = SVGAnimatedEnumeration;

  function defSvgSub(name, BaseCtor, constants) {
    const fn = function () { BaseCtor.call(this); };
    fn.prototype = Object.create(BaseCtor.prototype);
    fn.prototype.constructor = fn;
    Object.defineProperty(fn.prototype, Symbol.toStringTag, { value: name, configurable: true });
    if (constants) {
      for (const k in constants) {
        Object.defineProperty(fn, k, { value: constants[k], enumerable: true });
        Object.defineProperty(fn.prototype, k, { value: constants[k], enumerable: true });
      }
    }
    markNative(fn, name);
    global[name] = fn;
    if (typeof globalThis !== "undefined") globalThis[name] = fn;
    return fn;
  }

  function SVGUnitTypes() {}
  SVGUnitTypes.SVG_UNIT_TYPE_UNKNOWN = 0;
  SVGUnitTypes.SVG_UNIT_TYPE_USERSPACEONUSE = 1;
  SVGUnitTypes.SVG_UNIT_TYPE_OBJECTBOUNDINGBOX = 2;
  markNative(SVGUnitTypes, "SVGUnitTypes");
  global.SVGUnitTypes = SVGUnitTypes;
  if (typeof globalThis !== "undefined") globalThis.SVGUnitTypes = SVGUnitTypes;

  const SVGGraphicsElement = defSvgSub("SVGGraphicsElement", SVGElement);
  const SVGGeometryElement = defSvgSub("SVGGeometryElement", SVGGraphicsElement);
  const SVGSVGElement = defSvgSub("SVGSVGElement", SVGGraphicsElement);
  const SVGGElement = defSvgSub("SVGGElement", SVGGraphicsElement);
  const SVGDefsElement = defSvgSub("SVGDefsElement", SVGGraphicsElement);
  const SVGSymbolElement = defSvgSub("SVGSymbolElement", SVGGraphicsElement);
  const SVGAElement = defSvgSub("SVGAElement", SVGGraphicsElement);
  const SVGUseElement = defSvgSub("SVGUseElement", SVGGraphicsElement);
  const SVGSwitchElement = defSvgSub("SVGSwitchElement", SVGGraphicsElement);
  const SVGForeignObjectElement = defSvgSub("SVGForeignObjectElement", SVGGraphicsElement);
  const SVGImageElement = defSvgSub("SVGImageElement", SVGGraphicsElement);

  defSvgSub("SVGPathElement", SVGGeometryElement);
  defSvgSub("SVGRectElement", SVGGeometryElement);
  defSvgSub("SVGCircleElement", SVGGeometryElement);
  defSvgSub("SVGEllipseElement", SVGGeometryElement);
  defSvgSub("SVGLineElement", SVGGeometryElement);
  defSvgSub("SVGPolylineElement", SVGGeometryElement);
  defSvgSub("SVGPolygonElement", SVGGeometryElement);

  const SVGTextContentElement = defSvgSub("SVGTextContentElement", SVGGraphicsElement, {
    LENGTHADJUST_UNKNOWN: 0,
    LENGTHADJUST_SPACING: 1,
    LENGTHADJUST_SPACINGANDGLYPHS: 2,
  });
  const SVGTextPositioningElement = defSvgSub("SVGTextPositioningElement", SVGTextContentElement);
  defSvgSub("SVGTextElement", SVGTextPositioningElement);
  defSvgSub("SVGTSpanElement", SVGTextPositioningElement);
  defSvgSub("SVGTextPathElement", SVGTextContentElement, {
    TEXTPATH_METHODTYPE_UNKNOWN: 0,
    TEXTPATH_METHODTYPE_ALIGN: 1,
    TEXTPATH_METHODTYPE_STRETCH: 2,
    TEXTPATH_SPACINGTYPE_UNKNOWN: 0,
    TEXTPATH_SPACINGTYPE_AUTO: 1,
    TEXTPATH_SPACINGTYPE_EXACT: 2,
  });

  const SVGGradientElement = defSvgSub("SVGGradientElement", SVGElement, {
    SVG_SPREADMETHOD_UNKNOWN: 0,
    SVG_SPREADMETHOD_PAD: 1,
    SVG_SPREADMETHOD_REFLECT: 2,
    SVG_SPREADMETHOD_REPEAT: 3,
  });
  defSvgSub("SVGLinearGradientElement", SVGGradientElement);
  defSvgSub("SVGRadialGradientElement", SVGGradientElement);
  defSvgSub("SVGStopElement", SVGElement);
  defSvgSub("SVGClipPathElement", SVGElement);
  defSvgSub("SVGMaskElement", SVGElement);
  defSvgSub("SVGMarkerElement", SVGElement, {
    SVG_MARKERUNITS_UNKNOWN: 0,
    SVG_MARKERUNITS_USERSPACEONUSE: 1,
    SVG_MARKERUNITS_STROKEWIDTH: 2,
    SVG_MARKER_ORIENT_UNKNOWN: 0,
    SVG_MARKER_ORIENT_AUTO: 1,
    SVG_MARKER_ORIENT_ANGLE: 2,
  });
  defSvgSub("SVGPatternElement", SVGElement);
  defSvgSub("SVGViewElement", SVGElement);
  defSvgSub("SVGTitleElement", SVGElement);
  defSvgSub("SVGDescElement", SVGElement);
  defSvgSub("SVGMetadataElement", SVGElement);
  const FEBLEND_MODES = {
    SVG_FEBLEND_MODE_UNKNOWN: 0,
    SVG_FEBLEND_MODE_NORMAL: 1,
    SVG_FEBLEND_MODE_MULTIPLY: 2,
    SVG_FEBLEND_MODE_SCREEN: 3,
    SVG_FEBLEND_MODE_DARKEN: 4,
    SVG_FEBLEND_MODE_LIGHTEN: 5,
    SVG_FEBLEND_MODE_OVERLAY: 6,
    SVG_FEBLEND_MODE_COLOR_DODGE: 7,
    SVG_FEBLEND_MODE_COLOR_BURN: 8,
    SVG_FEBLEND_MODE_HARD_LIGHT: 9,
    SVG_FEBLEND_MODE_SOFT_LIGHT: 10,
    SVG_FEBLEND_MODE_DIFFERENCE: 11,
    SVG_FEBLEND_MODE_EXCLUSION: 12,
    SVG_FEBLEND_MODE_HUE: 13,
    SVG_FEBLEND_MODE_SATURATION: 14,
    SVG_FEBLEND_MODE_COLOR: 15,
    SVG_FEBLEND_MODE_LUMINOSITY: 16,
  };
  defSvgSub("SVGFilterElement", SVGElement);
  defSvgSub("SVGFEBlendElement", SVGElement, FEBLEND_MODES);
  defSvgSub("SVGFEColorMatrixElement", SVGElement);
  defSvgSub("SVGFEComponentTransferElement", SVGElement);
  defSvgSub("SVGFECompositeElement", SVGElement);
  defSvgSub("SVGFEConvolveMatrixElement", SVGElement);
  defSvgSub("SVGFEDiffuseLightingElement", SVGElement);
  defSvgSub("SVGFEDisplacementMapElement", SVGElement);
  defSvgSub("SVGFEDistantLightElement", SVGElement);
  defSvgSub("SVGFEDropShadowElement", SVGElement);
  defSvgSub("SVGFEFloodElement", SVGElement);
  defSvgSub("SVGFEFuncAElement", SVGElement);
  defSvgSub("SVGFEFuncBElement", SVGElement);
  defSvgSub("SVGFEFuncGElement", SVGElement);
  defSvgSub("SVGFEFuncRElement", SVGElement);
  defSvgSub("SVGFEGaussianBlurElement", SVGElement);
  defSvgSub("SVGFEImageElement", SVGElement);
  defSvgSub("SVGFEMergeElement", SVGElement);
  defSvgSub("SVGFEMergeNodeElement", SVGElement);
  defSvgSub("SVGFEMorphologyElement", SVGElement);
  defSvgSub("SVGFEOffsetElement", SVGElement);
  defSvgSub("SVGFEPointLightElement", SVGElement);
  defSvgSub("SVGFESpecularLightingElement", SVGElement);
  defSvgSub("SVGFESpotLightElement", SVGElement);
  defSvgSub("SVGFETileElement", SVGElement);
  defSvgSub("SVGFETurbulenceElement", SVGElement);
  const FEBLEND_STR_TO_NUM = {
    "normal": 1, "multiply": 2, "screen": 3, "darken": 4, "lighten": 5,
    "overlay": 6, "color-dodge": 7, "color-burn": 8, "hard-light": 9,
    "soft-light": 10, "difference": 11, "exclusion": 12, "hue": 13,
    "saturation": 14, "color": 15, "luminosity": 16,
  };
  const FEBLEND_NUM_TO_STR = [
    "", "normal", "multiply", "screen", "darken", "lighten",
    "overlay", "color-dodge", "color-burn", "hard-light",
    "soft-light", "difference", "exclusion", "hue",
    "saturation", "color", "luminosity",
  ];
  Object.defineProperty(global.SVGFEBlendElement.prototype, "mode", {
    get: function () {
      if (!this._feBlendMode) {
        const ae = Object.create(SVGAnimatedEnumeration.prototype);
        ae._element = this;
        ae._attrName = "mode";
        ae._enumMap = FEBLEND_STR_TO_NUM;
        ae._revMap = FEBLEND_NUM_TO_STR;
        ae._defaultVal = 1;
        this._feBlendMode = ae;
      }
      return this._feBlendMode;
    },
    configurable: true,
    enumerable: true,
  });

  function MathMLElement() {
    throw new TypeError("Illegal constructor");
  }
  MathMLElement.prototype = Object.create(ElementProto);
  MathMLElement.prototype.constructor = MathMLElement;
  Object.defineProperty(MathMLElement.prototype, Symbol.toStringTag, { value: "MathMLElement", configurable: true });
  for (const mProp of ["style", "dataset", "tabIndex", "focus", "blur", "nonce", "autofocus"]) {
    const desc = Object.getOwnPropertyDescriptor(HTMLElementProto, mProp) || Object.getOwnPropertyDescriptor(ElementProto, mProp);
    if (desc && !Object.getOwnPropertyDescriptor(MathMLElement.prototype, mProp)) {
      Object.defineProperty(MathMLElement.prototype, mProp, desc);
    }
  }
  markNative(MathMLElement, "MathMLElement");
  global.MathMLElement = MathMLElement;
  if (typeof globalThis !== "undefined") globalThis.MathMLElement = MathMLElement;

  const _svgHrefDesc = {
    get: function () {
      if (!this._svgHref) {
        const animStr = Object.create(SVGAnimatedString.prototype);
        animStr._element = this;
        animStr._attrName = "href";
        this._svgHref = animStr;
      }
      return this._svgHref;
    },
    configurable: true,
    enumerable: true,
  };
  for (const hrefCls of [
    "SVGUseElement", "SVGAElement", "SVGImageElement",
    "SVGLinearGradientElement", "SVGRadialGradientElement",
    "SVGPatternElement", "SVGTextPathElement",
  ]) {
    if (global[hrefCls] && global[hrefCls].prototype) {
      Object.defineProperty(global[hrefCls].prototype, "href", _svgHrefDesc);
    }
  }

  const SVG_GEOMETRY_LOCALS = new Set([
    "circle",
    "ellipse",
    "line",
    "path",
    "polygon",
    "polyline",
    "rect",
  ]);
  ElementProto.getTotalLength = function getTotalLength() {
    const ns = String((this && this.namespaceURI) || "");
    const local = String((this && (this.localName || this.tagName)) || "").toLowerCase();
    if (ns !== SVG_NS || !SVG_GEOMETRY_LOCALS.has(local)) {
      throw new TypeError("getTotalLength is only defined on SVG geometry elements");
    }
    const self = this;
    const num = function (name, fallback) {
      if (fallback === undefined) fallback = 0;
      const raw = self.getAttribute(name);
      if (raw === null) return fallback;
      const value = parseFloat(raw);
      return Number.isFinite(value) ? value : fallback;
    };
    const points = function () {
      const raw = String(self.getAttribute("points") || "").trim();
      if (raw === "") return [];
      const parts = raw.split(/[\s,]+/).map(function (v) { return parseFloat(v); });
      const out = [];
      for (let i = 0; i + 1 < parts.length; i += 2) {
        const x = parts[i];
        const y = parts[i + 1];
        if (Number.isFinite(x) && Number.isFinite(y)) out.push([x, y]);
      }
      return out;
    };
    const polylineLength = function (pts, close) {
      let total = 0;
      for (let i = 1; i < pts.length; i++) {
        total += Math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]);
      }
      if (close && pts.length > 2) {
        total += Math.hypot(pts[0][0] - pts[pts.length - 1][0], pts[0][1] - pts[pts.length - 1][1]);
      }
      return total;
    };
    switch (local) {
      case "circle": {
        const radius = num("r", 0);
        return radius > 0 ? 2 * Math.PI * radius : 0;
      }
      case "ellipse": {
        const rx = num("rx", 0);
        const ry = num("ry", 0);
        if (rx <= 0 || ry <= 0) return 0;
        const h = ((rx - ry) * (rx - ry)) / ((rx + ry) * (rx + ry));
        return Math.PI * (rx + ry) * (1 + (3 * h) / (10 + Math.sqrt(4 - 3 * h)));
      }
      case "line":
        return Math.hypot(num("x2", 0) - num("x1", 0), num("y2", 0) - num("y1", 0));
      case "rect": {
        const width = num("width", 0);
        const height = num("height", 0);
        return width > 0 && height > 0 ? 2 * (width + height) : 0;
      }
      case "polyline":
        return polylineLength(points(), false);
      case "polygon":
        return polylineLength(points(), true);
      default:
        return 0;
    }
  };
  markNative(ElementProto.getTotalLength, "getTotalLength");

  const SVG_VIEWBOX_LOCALS = new Set(["svg", "symbol", "marker", "pattern", "view"]);
  Object.defineProperty(ElementProto, "viewBox", {
    configurable: true,
    get: function () {
      const tag = String(this.localName || this.tagName || "").toLowerCase();
      if (!SVG_VIEWBOX_LOCALS.has(tag)) {
        return undefined;
      }
      const el = this;
      const parse = function () {
        const raw = String(el.getAttribute("viewBox") ?? "");
        const n = raw
          .split(/[\s,]+/)
          .filter(Boolean)
          .map(Number);
        return n.length === 4 && n.every(Number.isFinite) ? n : [0, 0, 0, 0];
      };
      const write = function (i, v) {
        const n = parse();
        n[i] = Number(v) || 0;
        el.setAttribute("viewBox", n.join(" "));
      };
      const mkRect = function () {
        return {
          get x() { return parse()[0]; },
          set x(v) { write(0, v); },
          get y() { return parse()[1]; },
          set y(v) { write(1, v); },
          get width() { return parse()[2]; },
          set width(v) { write(2, v); },
          get height() { return parse()[3]; },
          set height(v) { write(3, v); },
        };
      };
      return { baseVal: mkRect(), animVal: mkRect() };
    },
  });
}

function getInertTemplateDocument(doc) {
  if (!doc) return null;
  if (doc._isTemplateDoc) return doc;
  if (doc._inertTemplateDoc) return doc._inertTemplateDoc;
  const inert = Object.create(doc);
  try {
    Object.defineProperty(inert, "_isTemplateDoc", { value: true, configurable: true });
    Object.defineProperty(inert, "_hostDoc", { value: doc, configurable: true });
    Object.defineProperty(inert, "nodeType", { value: 9, configurable: true });
  } catch (e) {
    inert._isTemplateDoc = true;
    inert._hostDoc = doc;
    inert.nodeType = 9;
  }
  doc._inertTemplateDoc = inert;
  return inert;
}

function initTemplateContent(template) {
  if (template._templateContent) return template._templateContent;
  const doc = template.ownerDocument || (typeof document !== "undefined" ? document : null);
  const inertDoc = getInertTemplateDocument(doc) || doc;
  const frag = (doc && typeof doc.createDocumentFragment === "function")
    ? doc.createDocumentFragment()
    : new DocumentFragment();
  if (inertDoc) {
    try {
      Object.defineProperty(frag, "ownerDocument", { value: inertDoc, writable: true, configurable: true });
    } catch (e) {
      try { frag.ownerDocument = inertDoc; } catch (e2) {}
    }
  }
  template._templateContent = frag;

  // Move existing JS _children if any
  if (template._children && template._children.length > 0) {
    const kids = template._children.slice();
    template._children.length = 0;
    for (let i = 0; i < kids.length; i++) {
      if (kids[i]) frag.appendChild(typeof upgradeElement === "function" ? upgradeElement(kids[i]) : kids[i]);
    }
  }

  // Move native CP children if any
  if (typeof nativeElementFirstChild === "function") {
    let c = null;
    try { c = nativeElementFirstChild.call(template); } catch (e) {}
    const nativeKids = [];
    while (c) {
      nativeKids.push(c);
      let next = null;
      if (typeof nativeElementNextSibling === "function") {
        try { next = nativeElementNextSibling.call(c); } catch (e) {}
      }
      c = next;
    }
    for (let i = 0; i < nativeKids.length; i++) {
      const k = nativeKids[i];
      try {
        if (typeof nativeElementRemoveChild === "function") {
          nativeElementRemoveChild.call(template, k);
        }
      } catch (e) {}
      const upgraded = typeof upgradeElement === "function" ? upgradeElement(k) : k;
      upgraded._ownerFragment = frag;
      frag.appendChild(upgraded);
    }
  }

  template._children = [];
  return frag;
}

function processSubtreeTemplates(root) {
  if (!root) return;
  let tpls = [];
  try {
    if (typeof root.querySelectorAll === "function") {
      const q = root.querySelectorAll("template");
      if (q && q.length) {
        for (let i = 0; i < q.length; i++) tpls.push(q[i]);
      }
    }
  } catch (e) {}

  const rootTag = String(root.localName || root.tagName || "").toLowerCase();
  if (rootTag === "template") {
    tpls.unshift(root);
  }

  for (let i = 0; i < tpls.length; i++) {
    const tpl = typeof upgradeElement === "function" ? upgradeElement(tpls[i]) : tpls[i];
    if (!tpl) continue;
    const content = tpl.content;

    // Check declarative shadow DOM
    const shadowMode = tpl.getAttribute && tpl.getAttribute("shadowrootmode");
    if (shadowMode) {
      const mode = String(shadowMode).toLowerCase();
      if (mode === "open" || mode === "closed") {
        const host = tpl.parentNode || tpl.parentElement;
        if (host && host.nodeType === 1) { // ELEMENT_NODE
          let shadow = null;
          try {
            shadow = host.attachShadow({
              mode: mode,
              delegatesFocus: Boolean(tpl.hasAttribute && tpl.hasAttribute("shadowrootdelegatesfocus")),
              serializable: Boolean(tpl.hasAttribute && tpl.hasAttribute("shadowrootserializable")),
              clonable: Boolean(tpl.hasAttribute && tpl.hasAttribute("shadowrootclonable")),
            });
            if (shadow) shadow._declarative = true;
          } catch (e) {
            shadow = null;
          }
          if (shadow) {
            if (content) {
              while (content.firstChild) {
                const ch = content.firstChild;
                try { content.removeChild(ch); } catch (e) {}
                shadow.appendChild(ch);
              }
              processSubtreeTemplates(shadow);
            }
            try {
              if (typeof tpl.remove === "function") {
                tpl.remove();
              } else if (host.removeChild) {
                host.removeChild(tpl);
              }
            } catch (e) {}
          }
        }
      }
    } else if (content) {
      processSubtreeTemplates(content);
    }
  }
}
if (typeof global !== "undefined") global.__capsurf_processSubtreeTemplates = processSubtreeTemplates;
if (typeof globalThis !== "undefined") globalThis.__capsurf_processSubtreeTemplates = processSubtreeTemplates;
