// src/js/shim/element/html-element.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/html-element.ts

if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyFileChooser !== "function") {
  globalThis.__capsurf_notifyFileChooser = function (ctrl) {
    if (!ctrl || ctrl.nodeType !== 1) return;
    const tag = String(ctrl.localName || ctrl.tagName || "").toLowerCase();
    if (tag !== "input") return;
    const iType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "text") : (ctrl.type || "text")).toLowerCase();
    if (iType !== "file") return;
    if (ctrl.disabled || (ctrl.hasAttribute && ctrl.hasAttribute("disabled"))) return;
    if (!Array.isArray(globalThis.__capsurf_pending_file_choosers)) {
      globalThis.__capsurf_pending_file_choosers = [];
    }
    let nid = Number(ctrl._nid) || 0;
    if (!nid) {
      if (!globalThis.__capsurf_child_dom_next_id || globalThis.__capsurf_child_dom_next_id < 1500000) {
        globalThis.__capsurf_child_dom_next_id = 1500000;
      }
      nid = globalThis.__capsurf_child_dom_next_id++;
      try { ctrl._nid = nid; } catch (e) {}
      if (!globalThis.__capsurf_child_dom_nodes) globalThis.__capsurf_child_dom_nodes = {};
      globalThis.__capsurf_child_dom_nodes[nid] = ctrl;
    }
    globalThis.__capsurf_pending_file_choosers.push({
      backendNodeId: nid,
      mode: (ctrl.hasAttribute && (ctrl.hasAttribute("multiple") || ctrl.hasAttribute("webkitdirectory"))) ? "selectMultiple" : "selectSingle",
      frameId: (ctrl.ownerDocument && ctrl.ownerDocument.defaultView && ctrl.ownerDocument.defaultView.__capsurf_frame_id) || (typeof window !== "undefined" && window.__capsurf_frame_id) || undefined
    });
  };
}

function DOMStringMap() {}
if (typeof global !== "undefined") global.DOMStringMap = DOMStringMap;
if (typeof globalThis !== "undefined") globalThis.DOMStringMap = DOMStringMap;
if (typeof window !== "undefined") window.DOMStringMap = DOMStringMap;

function toDatasetAttrName(prop) {
  if (/-[a-z]/.test(prop)) {
    const DOMEx = typeof DOMException === "function" ? DOMException : Error;
    throw new DOMEx("Failed to set the '" + prop + "' property on 'DOMStringMap': '" + prop + "' is not a valid property name.", "SyntaxError");
  }
  const attr = "data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
  if (/[\s\u0000/>=]/.test(attr)) {
    const DOMEx = typeof DOMException === "function" ? DOMException : Error;
    throw new DOMEx("Failed to set the '" + prop + "' property on 'DOMStringMap': '" + attr + "' is not a valid attribute name.", "InvalidCharacterError");
  }
  return attr;
}

function attrNameToDatasetProp(attrName) {
  if (!attrName || attrName.indexOf("data-") !== 0) return null;
  if (/[A-Z]/.test(attrName)) return null;
  const raw = attrName.slice(5);
  return raw.replace(/-([a-z])/g, function (_, ch) { return ch.toUpperCase(); });
}

function getDatasetKeys(element) {
  const keys = [];
  const attrs = element && element.attributes ? element.attributes : [];
  for (let i = 0; i < attrs.length; i++) {
    const a = attrs[i];
    const p = attrNameToDatasetProp(a && a.name);
    if (p !== null) keys.push(p);
  }
  return keys;
}

function createDatasetProxy(element) {
  const target = Object.create(DOMStringMap.prototype);
  return new Proxy(target, {
    get: function (_t, prop, receiver) {
      if (typeof prop !== "string") return Reflect.get(_t, prop, receiver);
      if (prop in DOMStringMap.prototype && !element.hasAttribute("data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); }))) {
        return Reflect.get(_t, prop, receiver);
      }
      if (/-[a-z]/.test(prop)) return undefined;
      const kebab = "data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
      const v = element.getAttribute(kebab);
      return v === null ? undefined : v;
    },
    set: function (_t, prop, value) {
      if (typeof prop !== "string") return true;
      const kebab = toDatasetAttrName(prop);
      element.setAttribute(kebab, String(value));
      return true;
    },
    deleteProperty: function (_t, prop) {
      if (typeof prop !== "string") return true;
      if (/-[a-z]/.test(prop)) return true;
      const kebab = "data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
      element.removeAttribute(kebab);
      return true;
    },
    has: function (_t, prop) {
      if (typeof prop !== "string") return false;
      if (/-[a-z]/.test(prop)) return false;
      const kebab = "data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
      return element.hasAttribute(kebab) || (prop in DOMStringMap.prototype);
    },
    ownKeys: function () {
      return getDatasetKeys(element);
    },
    getOwnPropertyDescriptor: function (_t, prop) {
      if (typeof prop !== "string" || /-[a-z]/.test(prop)) return undefined;
      const kebab = "data-" + prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
      if (!element.hasAttribute(kebab)) return undefined;
      return {
        value: element.getAttribute(kebab),
        writable: true,
        enumerable: true,
        configurable: true,
      };
    }
  });
}

function installHtmlElementExtensions(proto) {
  if (!proto) return;

  const datasetDesc = {
    get: function () {
      const ns = this.namespaceURI;
      if (ns !== undefined && ns !== "http://www.w3.org/1999/xhtml" && ns !== "http://www.w3.org/2000/svg" && ns !== "http://www.w3.org/1998/Math/MathML") {
        return undefined;
      }
      if (!this._datasetProxy) {
        this._datasetProxy = createDatasetProxy(this);
      }
      return this._datasetProxy;
    },
    configurable: true,
  };
  Object.defineProperty(proto, "dataset", datasetDesc);
  if (typeof globalThis !== "undefined" && globalThis.SVGElement && globalThis.SVGElement.prototype && !Object.getOwnPropertyDescriptor(globalThis.SVGElement.prototype, "dataset")) {
    Object.defineProperty(globalThis.SVGElement.prototype, "dataset", datasetDesc);
  }

  const nativeHasAttribute = proto.hasAttribute || (typeof Element !== "undefined" && Element.prototype && Element.prototype.hasAttribute);
  const nativeSetAttribute = proto.setAttribute || (typeof Element !== "undefined" && Element.prototype && Element.prototype.setAttribute);
  const nativeRemoveAttribute = proto.removeAttribute || (typeof Element !== "undefined" && Element.prototype && Element.prototype.removeAttribute);

  Object.defineProperty(proto, "inert", {
    get: function () {
      return Boolean(nativeHasAttribute && nativeHasAttribute.call(this, "inert"));
    },
    set: function (v) {
      if (v) {
        if (nativeSetAttribute) nativeSetAttribute.call(this, "inert", "");
      } else {
        if (nativeRemoveAttribute) nativeRemoveAttribute.call(this, "inert");
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "hidden", {
    get: function () {
      if (nativeHasAttribute) return nativeHasAttribute.call(this, "hidden");
      return this.hasAttribute ? this.hasAttribute("hidden") : false;
    },
    set: function (v) {
      if (v) {
        if (nativeSetAttribute) nativeSetAttribute.call(this, "hidden", "");
        else if (this.setAttribute) this.setAttribute("hidden", "");
      } else {
        if (nativeRemoveAttribute) nativeRemoveAttribute.call(this, "hidden");
        else if (this.removeAttribute) this.removeAttribute("hidden");
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "tabIndex", {
    get: function () {
      const v = this.getAttribute("tabindex");
      if (v !== null) {
        const m = /^[ \t\n\f\r]*([+-]?\d+)/.exec(String(v));
        if (m) {
          const n = parseInt(m[1], 10);
          return Object.is(n, -0) ? 0 : n;
        }
      }
      const tag = String(this.localName || this.tagName || "").toLowerCase();
      if (tag === "input" || tag === "button" || tag === "a" || tag === "area" || tag === "select" || tag === "textarea" || tag === "iframe") {
        return 0;
      }
      return -1;
    },
    set: function (v) {
      this.setAttribute("tabindex", String(v | 0));
    },
    configurable: true,
  });

  Object.defineProperty(proto, "spellcheck", {
    get: function () {
      let cur = this;
      while (cur && cur.nodeType === 1) {
        const v = typeof cur.getAttribute === "function" ? cur.getAttribute("spellcheck") : null;
        if (v !== null) {
          const lower = String(v).toLowerCase();
          if (lower === "false") return false;
          if (lower === "true" || lower === "") return true;
          break;
        }
        cur = cur.parentElement;
      }
      return true;
    },
    set: function (v) {
      this.setAttribute("spellcheck", v ? "true" : "false");
    },
    configurable: true,
  });

  Object.defineProperty(proto, "title", {
    get: function () { return this.getAttribute("title") || ""; },
    set: function (v) { this.setAttribute("title", String(v)); },
    configurable: true,
  });

  Object.defineProperty(proto, "lang", {
    get: function () { return this.getAttribute("lang") || ""; },
    set: function (v) { this.setAttribute("lang", String(v)); },
    configurable: true,
  });

  Object.defineProperty(proto, "dir", {
    get: function () { return this.getAttribute("dir") || ""; },
    set: function (v) { this.setAttribute("dir", String(v)); },
    configurable: true,
  });

  Object.defineProperty(proto, "contentEditable", {
    get: function () {
      if (typeof this.hasAttribute === "function" && this.hasAttribute("contenteditable")) {
        const raw = this.getAttribute("contenteditable");
        const low = String(raw == null ? "" : raw).toLowerCase();
        if (low === "" || low === "true") return "true";
        if (low === "false") return "false";
        if (low === "plaintext-only") return "plaintext-only";
      }
      return "inherit";
    },
    set: function (v) {
      const low = String(v).toLowerCase();
      if (low === "inherit") {
        if (typeof this.removeAttribute === "function") this.removeAttribute("contenteditable");
      } else if (low === "true" || low === "false" || low === "plaintext-only") {
        if (typeof this.setAttribute === "function") this.setAttribute("contenteditable", low);
      } else {
        throw new DOMException(
          "Failed to set the 'contentEditable' property on 'HTMLElement': The value provided ('" + v + "') is not one of 'true', 'false', 'plaintext-only', or 'inherit'.",
          "SyntaxError"
        );
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "isContentEditable", {
    get: function () {
      if (this.namespaceURI && this.namespaceURI !== "http://www.w3.org/1999/xhtml") {
        return false;
      }
      let cur = this;
      while (cur) {
        if (cur.nodeType === 1 && (!cur.namespaceURI || cur.namespaceURI === "http://www.w3.org/1999/xhtml") && typeof cur.hasAttribute === "function" && cur.hasAttribute("contenteditable")) {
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
      const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
      if (doc && String(doc.designMode || "").toLowerCase() === "on") return true;
      return false;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "writingSuggestions", {
    get: function () {
      let cur = this;
      while (cur && cur.nodeType === 1) {
        if (typeof cur.hasAttribute === "function" && cur.hasAttribute("writingsuggestions")) {
          const raw = cur.getAttribute("writingsuggestions");
          return String(raw == null ? "" : raw).toLowerCase() === "false" ? "false" : "true";
        }
        cur = cur.parentElement || cur.parentNode;
      }
      return "true";
    },
    set: function (v) {
      if (typeof this.setAttribute === "function") {
        this.setAttribute("writingsuggestions", String(v));
      }
    },
    configurable: true,
  });

  if (!proto.click) {
    proto.click = function () {
      const selfTag = String(this.tagName || this.localName || "").toLowerCase();
      if ((selfTag === "button" || selfTag === "input" || selfTag === "select" || selfTag === "textarea") &&
          typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDisabled === "function" &&
          globalThis.__capsurf_isElementDisabled(this)) {
        return;
      }
      const MouseCtor = (global.__capsurf_nativeEvents && global.__capsurf_nativeEvents.MouseEvent) || MouseEvent;
      const dispatchTrusted = typeof dispatchTrustedEvent === "function"
        ? dispatchTrustedEvent
        : function (t, e) { return t.dispatchEvent(e); };
      const selfType = selfTag === "input" ? String(this.getAttribute ? (this.getAttribute("type") || "text") : "text").toLowerCase() : "";
      const isMutableInput = selfTag === "input" && !this.disabled && !(this.hasAttribute && this.hasAttribute("disabled"));
      let preSaved = null;
      if (isMutableInput && selfType === "checkbox") {
        preSaved = { type: "checkbox", checked: Boolean(this.checked), indeterminate: Boolean(this.indeterminate) };
        this.indeterminate = false;
        this.checked = !preSaved.checked;
      } else if (isMutableInput && selfType === "radio") {
        preSaved = { type: "radio", checked: Boolean(this.checked) };
        this.checked = true;
      }
      const evt = new MouseCtor("click", { bubbles: true, cancelable: true, composed: true });
      this.dispatchEvent(evt);
      if (evt.defaultPrevented) {
        if (preSaved) {
          this.checked = preSaved.checked;
          if (preSaved.type === "checkbox") this.indeterminate = preSaved.indeterminate;
        }
        return;
      }
      if (preSaved) {
        if (preSaved.type === "checkbox" || (preSaved.type === "radio" && !preSaved.checked)) {
          dispatchTrusted(this, new Event("input", { bubbles: true, cancelable: false, composed: true }));
          dispatchTrusted(this, new Event("change", { bubbles: true, cancelable: false }));
        }
        return;
      }
      {
        // Walk up ancestors to find an <a>, <label>, or interactive control
        let anchor = null;
        let labelEl = null;
        let cur = this;
        for (let depth = 0; cur && depth < 64; depth++) {
          if (cur.nodeType === 1) {
            const curTag = String(cur.tagName || cur.localName || "").toLowerCase();
            if (curTag === "input") {
              const iType = String(cur.getAttribute ? (cur.getAttribute("type") || "text") : "text").toLowerCase();
              if (!cur.disabled && !(cur.hasAttribute && cur.hasAttribute("disabled"))) {
                if (iType === "checkbox") {
                  cur.indeterminate = false;
                  cur.checked = !cur.checked;
                  dispatchTrusted(cur, new Event("input", { bubbles: true, cancelable: false, composed: true }));
                  dispatchTrusted(cur, new Event("change", { bubbles: true, cancelable: false }));
                } else if (iType === "radio") {
                  const wasChecked = Boolean(cur.checked);
                  cur.checked = true;
                  if (!wasChecked) {
                    dispatchTrusted(cur, new Event("input", { bubbles: true, cancelable: false, composed: true }));
                    dispatchTrusted(cur, new Event("change", { bubbles: true, cancelable: false }));
                  }
                } else if (iType === "file") {
                  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyFileChooser === "function") {
                    globalThis.__capsurf_notifyFileChooser(cur);
                  }
                }
              }
              break;
            }
            if (
              curTag === "button" || curTag === "select" || curTag === "textarea" ||
              curTag === "details" || curTag === "embed" || curTag === "iframe" ||
              ((curTag === "audio" || curTag === "video") && cur.hasAttribute && cur.hasAttribute("controls")) ||
              ((curTag === "img" || curTag === "object") && cur.hasAttribute && cur.hasAttribute("usemap"))
            ) {
              break;
            }
            if (curTag === "a") {
              const curHref = cur.getAttribute
                ? (cur.getAttribute("href") ?? (cur.namespaceURI === SVG_NS ? cur.getAttribute("xlink:href") : null))
                : null;
              if (curHref !== null && curHref !== "") {
                anchor = cur;
                break;
              }
            }
            if (curTag === "label") {
              labelEl = cur;
              break;
            }
          }
          cur = cur.parentNode;
        }
        if (labelEl) {
          const ctrl = labelEl.control;
          if (ctrl && ctrl !== this && !(typeof ctrl.contains === "function" && ctrl.contains(this))) {
            const isCtrlDisabled = Boolean(ctrl.disabled || (ctrl.hasAttribute && ctrl.hasAttribute("disabled")));
            if (!isCtrlDisabled && typeof ctrl.dispatchEvent === "function") {
              const fwdEvt = new MouseCtor("click", { bubbles: true, cancelable: true, composed: true });
              ctrl.dispatchEvent(fwdEvt);
              if (!fwdEvt.defaultPrevented) {
                const ctrlTag = String(ctrl.localName || ctrl.tagName || "").toLowerCase();
                if (ctrlTag === "input") {
                  const iType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "text") : "text").toLowerCase();
                  if (iType === "checkbox") {
                    ctrl.indeterminate = false;
                    ctrl.checked = !ctrl.checked;
                    ctrl.dispatchEvent(new Event("input", { bubbles: true, cancelable: false, composed: true }));
                    ctrl.dispatchEvent(new Event("change", { bubbles: true, cancelable: false }));
                  } else if (iType === "radio") {
                    const wasChecked = Boolean(ctrl.checked);
                    ctrl.checked = true;
                    if (!wasChecked) {
                      ctrl.dispatchEvent(new Event("input", { bubbles: true, cancelable: false, composed: true }));
                      ctrl.dispatchEvent(new Event("change", { bubbles: true, cancelable: false }));
                    }
                  } else if (iType === "file") {
                    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyFileChooser === "function") {
                      globalThis.__capsurf_notifyFileChooser(ctrl);
                    }
                  }
                }
              }
            }
          }
        } else if (anchor) {
          const rawHref = anchor.getAttribute
            ? (anchor.getAttribute("href") ?? (anchor.namespaceURI === SVG_NS ? anchor.getAttribute("xlink:href") : null))
            : anchor.href;
          const href = typeof rawHref === "string" ? rawHref : (rawHref && typeof rawHref.baseVal === "string" ? rawHref.baseVal : "");
          if (href) {
            const tgtAttr = String((anchor.getAttribute ? anchor.getAttribute("target") : anchor.target) || "").toLowerCase();
            if (tgtAttr === "_blank" && typeof globalThis.open === "function") {
              const relAttr = String((anchor.getAttribute ? anchor.getAttribute("rel") : anchor.rel) || "").toLowerCase();
              const isNoop = /(?:^|\s)(noopener|noreferrer)(?:$|\s)/.test(relAttr);
              globalThis.open(href, "_blank", isNoop ? "noopener" : "");
            } else {
              const loc = (typeof location !== "undefined") ? location : ((typeof window !== "undefined") ? window.location : null);
              if (loc) {
                if (href.startsWith("#")) {
                  loc.hash = href;
                } else {
                  loc.href = href;
                }
              }
            }
          }
        } else if (selfTag === "summary") {
          const parent = this.parentElement || this.parentNode;
          if (parent && String(parent.localName || parent.tagName || "").toLowerCase() === "details") {
            const kids = parent._children || (parent.childNodes ? Array.from(parent.childNodes) : []);
            let firstSummary = null;
            for (let i = 0; i < kids.length; i++) {
              const k = kids[i];
              if (k && k.nodeType === 1 && String(k.localName || k.tagName || "").toLowerCase() === "summary") {
                firstSummary = k;
                break;
              }
            }
            if (firstSummary === this) {
              parent.open = !parent.open;
              if (typeof parent.dispatchEvent === "function") {
                try {
                  parent.dispatchEvent(new Event("toggle", { bubbles: false, cancelable: false }));
                } catch (e) {}
              }
            }
          }
        }
      }
    };
    markNative(proto.click, "click");
  }

  function isFocusableElement(el) {
    if (!el || el.nodeType !== 1) return false;
    if (el.disabled) return false;
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDisabled === "function" && globalThis.__capsurf_isElementDisabled(el)) return false;
    let cur = el;
    while (cur && cur.nodeType === 1) {
      let disp = "";
      let cv = "";
      try {
        const csFn = typeof global !== "undefined" && global.getComputedStyle ? global.getComputedStyle : (typeof getComputedStyle === "function" ? getComputedStyle : null);
        if (csFn) {
          const cs = csFn(cur);
          disp = String(cs.display || "").trim().toLowerCase();
          cv = String(cs.contentVisibility || cs["content-visibility"] || "").trim().toLowerCase();
        }
      } catch (e) {}
      if (!disp && cur.style && cur.style.display) disp = String(cur.style.display).trim().toLowerCase();
      if (!cv && cur.style && cur.style.contentVisibility) cv = String(cur.style.contentVisibility).trim().toLowerCase();
      if (disp === "none") return false;
      if (cur !== el && cv === "hidden") return false;
      const curNs = cur.namespaceURI;
      const isHtmlCur = !curNs || curNs === "http://www.w3.org/1999/xhtml";
      if (isHtmlCur && typeof cur.hasAttribute === "function" && cur.hasAttribute("inert")) {
        return false;
      }
      cur = cur.assignedSlot || cur.parentElement || (cur.parentNode && cur.parentNode.nodeType === 11 ? cur.parentNode.host : null);
    }
    const tag = String(el.tagName || el.localName || "").toLowerCase();
    if (tag === "button" || tag === "input" || tag === "select" || tag === "textarea" || tag === "summary" || tag === "iframe" || tag === "body") {
      return true;
    }
    if ((tag === "a" || tag === "area") && typeof el.hasAttribute === "function" && el.hasAttribute("href")) {
      return true;
    }
    if (typeof el.hasAttribute === "function" && el.hasAttribute("tabindex")) {
      const ti = String(el.getAttribute("tabindex") || "").trim();
      if (/^[+-]?\d+$/.test(ti)) return true;
    }
    if (el.isContentEditable) return true;
    if (typeof el.getAttribute === "function") {
      const ce = el.getAttribute("contenteditable");
      if (ce !== null && String(ce).toLowerCase() !== "false") return true;
    }
    return false;
  }

  if (!proto.focus) {
    proto.focus = function (options) {
      if (!isFocusableElement(this)) return;
      let prevActive = null;
      if (typeof document !== "undefined") {
        if (document.activeElement === this) return;
        prevActive = document.activeElement || null;
        if (prevActive && prevActive !== this && typeof prevActive.blur === "function") {
          prevActive._focusNextTarget = this;
          try {
            prevActive.blur();
          } finally {
            delete prevActive._focusNextTarget;
          }
        }
        document.activeElement = this;
        const focusTag = this.tagName ? String(this.tagName).toUpperCase() : "";
        if ((focusTag === "INPUT" || focusTag === "TEXTAREA") && typeof this.selectionStart === "number") {
          this._selectionStart = 0;
          this._selectionEnd = 0;
          this._selectionDirection = "none";
        }
      }
      if (!(options && options.preventScroll)) {
        if (typeof this.scrollIntoViewIfNeeded === "function") {
          this.scrollIntoViewIfNeeded(false);
        } else if (typeof this.scrollIntoView === "function") {
          this.scrollIntoView({ block: "nearest", inline: "nearest" });
        }
      }
      this.dispatchEvent(new FocusEvent("focus", { bubbles: false, cancelable: false, composed: true, relatedTarget: prevActive }));
      this.dispatchEvent(new FocusEvent("focusin", { bubbles: true, cancelable: false, composed: true, relatedTarget: prevActive }));
    };
    markNative(proto.focus, "focus");
  }

  if (!proto.blur) {
    proto.blur = function () {
      const nextTarget = this._focusNextTarget || null;
      if (typeof document !== "undefined" && document.activeElement === this) {
        document.activeElement = nextTarget || document.body || null;
      }
      this.dispatchEvent(new FocusEvent("blur", { bubbles: false, cancelable: false, composed: true, relatedTarget: nextTarget }));
      this.dispatchEvent(new FocusEvent("focusout", { bubbles: true, cancelable: false, composed: true, relatedTarget: nextTarget }));
    };
    markNative(proto.blur, "blur");
  }

  if (!Object.getOwnPropertyDescriptor(proto, "popover")) {
    Object.defineProperty(proto, "popover", {
      get: function () {
        const attr = typeof this.getAttribute === "function" ? this.getAttribute("popover") : null;
        if (attr === null) return null;
        const low = String(attr).toLowerCase();
        if (low === "" || low === "auto") return "auto";
        if (low === "manual") return "manual";
        return "manual";
      },
      set: function (v) {
        if (v === null || v === undefined) {
          if (typeof this.removeAttribute === "function") this.removeAttribute("popover");
        } else {
          if (typeof this.setAttribute === "function") this.setAttribute("popover", String(v));
        }
      },
      configurable: true,
      enumerable: true,
    });
  }

  if (!proto.showPopover) {
    proto.showPopover = function () {
      const attr = typeof this.getAttribute === "function" ? this.getAttribute("popover") : null;
      if (attr === null) {
        if (typeof DOMException !== "undefined") throw new DOMException("Not supported on elements without a popover attribute", "NotSupportedError");
        throw new Error("NotSupportedError");
      }
      if (this._popoverOpen) return;
      const mode = String(attr).toLowerCase();
      if (mode !== "manual") {
        const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
        if (doc && typeof doc.querySelectorAll === "function") {
          const others = doc.querySelectorAll("[popover]");
          for (let i = 0; i < others.length; i++) {
            const o = others[i];
            if (o && o !== this && o._popoverOpen && String(o.getAttribute("popover") || "").toLowerCase() !== "manual") {
              o._popoverOpen = false;
              if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_set_popover_open === "function") {
                globalThis.__capsurf_set_popover_open(o, false);
              }
            }
          }
        }
      }
      this._popoverOpen = true;
      if (typeof globalThis !== "undefined") {
        if (typeof globalThis.__capsurf_set_popover_open === "function") {
          globalThis.__capsurf_set_popover_open(this, true);
        }
        globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
      }
    };
    markNative(proto.showPopover, "showPopover");
  }
  if (!proto.hidePopover) {
    proto.hidePopover = function () {
      this._popoverOpen = false;
      if (typeof globalThis !== "undefined") {
        if (typeof globalThis.__capsurf_set_popover_open === "function") {
          globalThis.__capsurf_set_popover_open(this, false);
        }
        globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
      }
    };
    markNative(proto.hidePopover, "hidePopover");
  }
  if (!proto.togglePopover) {
    proto.togglePopover = function (force) {
      const want = force !== undefined ? Boolean(force) : !this._popoverOpen;
      if (want) this.showPopover();
      else this.hidePopover();
      return Boolean(this._popoverOpen);
    };
    markNative(proto.togglePopover, "togglePopover");
  }
}
