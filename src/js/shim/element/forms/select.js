// src/js/shim/element/forms/select.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/forms/select.ts

if (!globalThis.__capsurf_selectState) globalThis.__capsurf_selectState = new Map();
if (!globalThis.__capsurf_optionState) globalThis.__capsurf_optionState = new Map();

function getSelectState(el) {
  if (!el || typeof el !== "object") return { selectedIndex: undefined };
  if (el._selState) return el._selState;
  const nid = typeof el._nid === "number" ? el._nid : 0;
  let st = null;
  if (nid > 0) {
    st = globalThis.__capsurf_selectState.get(nid);
  }
  if (!st) {
    st = { selectedIndex: undefined };
    if (nid > 0) globalThis.__capsurf_selectState.set(nid, st);
  }
  el._selState = st;
  return st;
}

function getOptionState(el) {
  if (!el || typeof el !== "object") return { selected: undefined, value: undefined, dirty: false };
  if (el._optState) return el._optState;
  const nid = typeof el._nid === "number" ? el._nid : 0;
  let st = null;
  if (nid > 0) {
    st = globalThis.__capsurf_optionState.get(nid);
  }
  if (!st) {
    st = { selected: undefined, value: undefined, dirty: false };
    if (nid > 0) globalThis.__capsurf_optionState.set(nid, st);
  }
  el._optState = st;
  return st;
}

function isSameElement(a, b) {
  if (a === b) return true;
  if (!a || !b) return false;
  if (typeof a._nid === "number" && typeof b._nid === "number" && a._nid > 0) {
    return a._nid === b._nid;
  }
  return false;
}

function findOwnerSelect(opt) {
  let curr = opt.parentNode;
  while (curr) {
    if ((curr.tagName || "").toLowerCase() === "select") {
      if (typeof upgradeElement === "function") upgradeElement(curr);
      else if (typeof globalThis !== "undefined" && typeof globalThis.upgradeElement === "function") globalThis.upgradeElement(curr);
      return curr;
    }
    curr = curr.parentNode;
  }
  return null;
}

function computeSelectedIndex(selectEl) {
  const selState = getSelectState(selectEl);
  const opts = Array.prototype.slice.call(selectEl.options || []);
  if (selState.selectedIndex !== undefined) {
    if (selState._cachedLen !== undefined && selState._cachedLen !== opts.length) {
      selState.selectedIndex = undefined;
    } else {
      return selState.selectedIndex;
    }
  }
  if (opts.length === 0) return -1;

  if (selectEl.multiple) {
    for (let i = 0; i < opts.length; i++) {
      const ost = getOptionState(opts[i]);
      if (ost.selected === true || (ost.selected === undefined && opts[i].hasAttribute && opts[i].hasAttribute("selected"))) {
        return i;
      }
    }
    return -1;
  }

  // Single select:
  // 1. Check if any option has _selected explicitly set to true
  for (let i = opts.length - 1; i >= 0; i--) {
    const ost = getOptionState(opts[i]);
    if (ost.selected === true) {
      return i;
    }
  }

  // 2. Check if any option has selected attribute (last one wins per WHATWG spec if multiple)
  for (let i = opts.length - 1; i >= 0; i--) {
    const ost = getOptionState(opts[i]);
    if (ost.selected === undefined && opts[i].hasAttribute && opts[i].hasAttribute("selected")) {
      return i;
    }
  }

  // 3. Default selection: first enabled option (only when display size <= 1)
  if (selectEl.size > 1) return -1;
  for (let i = 0; i < opts.length; i++) {
    if (!opts[i].disabled) return i;
  }
  // Every option disabled: nothing selected
  return -1;
}

function installSelectElement(global) {
  const ElementProto = global.Element ? global.Element.prototype : {};
  const HTMLElementProto = (global.HTMLElement && global.HTMLElement.prototype) || ElementProto;

  // 1. HTMLOptionElement
  function HTMLOptionElement() {
    if (global.HTMLElement && global.HTMLElement._upgradeTarget) {
      const target = global.HTMLElement._upgradeTarget;
      global.HTMLElement._upgradeTarget = null;
      target._selected = undefined;
      return target;
    }
    throw new TypeError("Illegal constructor");
  }
  HTMLOptionElement.prototype = Object.create(HTMLElementProto);
  HTMLOptionElement.prototype.constructor = HTMLOptionElement;
  Object.defineProperty(HTMLOptionElement.prototype, Symbol.toStringTag, {
    value: "HTMLOptionElement",
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "value", {
    get: function () {
      const ost = getOptionState(this);
      if (ost.value !== undefined) return ost.value;
      if (this.hasAttribute && this.hasAttribute("value")) return this.getAttribute("value") || "";
      return this.text;
    },
    set: function (v) {
      getOptionState(this).value = String(v);
      if (this.setAttribute) this.setAttribute("value", String(v));
    },
    configurable: true,
  });

  function collectOptionText(node) {
    let out = "";
    const kids = node.childNodes;
    if (!kids) return "";
    for (let i = 0; i < kids.length; i++) {
      const k = kids[i];
      if (!k) continue;
      if (k.nodeType === 3 || k.nodeType === 4) {
        out += k.data !== undefined ? String(k.data) : String(k.textContent || "");
      } else if (k.nodeType === 1) {
        const tag = String(k.localName || k.tagName || "").toLowerCase();
        if (tag !== "script") {
          out += collectOptionText(k);
        }
      }
    }
    return out;
  }

  Object.defineProperty(HTMLOptionElement.prototype, "text", {
    get: function () {
      const tc = collectOptionText(this).replace(/[\t\n\f\r ]+/g, " ").trim();
      return tc;
    },
    set: function (v) {
      this.textContent = String(v);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "label", {
    get: function () {
      if (this.hasAttribute && this.hasAttribute("label")) return this.getAttribute("label") || "";
      return this.text;
    },
    set: function (v) {
      if (this.setAttribute) this.setAttribute("label", String(v));
    },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "selected", {
    get: function () {
      const ost = getOptionState(this);
      const owner = findOwnerSelect(this);
      if (!owner) {
        if (ost.selected !== undefined) return ost.selected;
        return Boolean(this.hasAttribute && this.hasAttribute("selected"));
      }
      if (owner.multiple) {
        if (ost.selected !== undefined) return ost.selected;
        return Boolean(this.hasAttribute && this.hasAttribute("selected"));
      }
      // Single select:
      const selIdx = computeSelectedIndex(owner);
      if (selIdx === -1) return false;
      return isSameElement(owner.options[selIdx], this);
    },
    set: function (v) {
      const owner = findOwnerSelect(this);
      const curIdx = owner ? owner.selectedIndex : -1;
      const ost = getOptionState(this);
      ost.selected = Boolean(v);
      ost.dirty = true;
      if (owner) {
        const selState = getSelectState(owner);
        if (!owner.multiple) {
          const opts = owner.options;
          if (v) {
            for (let i = 0; i < opts.length; i++) {
              if (isSameElement(opts[i], this)) {
                selState.selectedIndex = i;
                selState._cachedLen = opts.length;
              } else {
                getOptionState(opts[i]).selected = false;
              }
            }
          } else {
            const isListBox = owner.size > 1;
            if (curIdx !== -1 && isSameElement(opts[curIdx], this)) {
              if (isListBox) {
                selState.selectedIndex = -1;
              } else {
                let fallback = -1;
                for (let i = 0; i < opts.length; i++) {
                  if (!opts[i].disabled) {
                    fallback = i;
                    break;
                  }
                }
                selState.selectedIndex = fallback;
                for (let i = 0; i < opts.length; i++) {
                  getOptionState(opts[i]).selected = (i === fallback);
                }
              }
            }
          }
        } else {
          selState.selectedIndex = undefined;
        }
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "defaultSelected", {
    get: function () { return Boolean(this.hasAttribute && this.hasAttribute("selected")); },
    set: function (v) {
      if (v) {
        this.setAttribute("selected", "");
      } else {
        this.removeAttribute("selected");
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "disabled", {
    get: function () {
      if (this.hasAttribute && this.hasAttribute("disabled")) return true;
      let p = this.parentNode;
      while (p) {
        const tag = String(p.tagName || "").toLowerCase();
        if (tag === "optgroup") {
          return p.disabled || Boolean(p.hasAttribute && p.hasAttribute("disabled"));
        }
        if (tag === "select") break;
        p = p.parentNode;
      }
      return false;
    },
    set: function (v) { if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled"); },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "index", {
    get: function () {
      const owner = findOwnerSelect(this);
      if (!owner) return 0;
      const opts = owner.options;
      for (let i = 0; i < opts.length; i++) {
        if (isSameElement(opts[i], this)) return i;
      }
      return 0;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLOptionElement.prototype, "form", {
    get: function () {
      const owner = findOwnerSelect(this);
      return owner ? owner.form : (typeof findAssociatedForm === "function" ? findAssociatedForm(this) : null);
    },
    configurable: true,
  });

  const origOptSetAttr = HTMLOptionElement.prototype.setAttribute;
  HTMLOptionElement.prototype.setAttribute = function (name, value) {
    if (origOptSetAttr) origOptSetAttr.call(this, name, value);
    if (String(name).toLowerCase() === "selected") {
      const ost = getOptionState(this);
      if (!ost.dirty) {
        ost.selected = true;
        const owner = findOwnerSelect(this);
        if (owner && !owner.multiple) {
          getSelectState(owner).selectedIndex = undefined;
          const opts = owner.options;
          for (let i = 0; i < opts.length; i++) {
            if (!isSameElement(opts[i], this)) {
              getOptionState(opts[i]).selected = false;
            }
          }
        }
      }
    }
  };

  const origOptRemoveAttr = HTMLOptionElement.prototype.removeAttribute;
  HTMLOptionElement.prototype.removeAttribute = function (name) {
    if (origOptRemoveAttr) origOptRemoveAttr.call(this, name);
    if (String(name).toLowerCase() === "selected") {
      const ost = getOptionState(this);
      if (!ost.dirty) {
        ost.selected = false;
        const owner = findOwnerSelect(this);
        if (owner && !owner.multiple) {
          getSelectState(owner).selectedIndex = undefined;
        }
      }
    }
  };

  markNative(HTMLOptionElement, "HTMLOptionElement");
  Object.defineProperty(global, "HTMLOptionElement", { value: HTMLOptionElement, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") {
    Object.defineProperty(globalThis, "HTMLOptionElement", { value: HTMLOptionElement, writable: true, enumerable: false, configurable: true });
  }
  if (typeof window !== "undefined") {
    Object.defineProperty(window, "HTMLOptionElement", { value: HTMLOptionElement, writable: true, enumerable: false, configurable: true });
  }

  const OptionCtor = function () {
    if (!new.target) {
      throw new TypeError("Failed to construct 'Option': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    const text = arguments.length > 0 ? arguments[0] : undefined;
    const value = arguments.length > 1 ? arguments[1] : undefined;
    const defaultSelected = arguments.length > 2 ? arguments[2] : undefined;
    const selected = arguments.length > 3 ? arguments[3] : undefined;
    const opt = typeof document !== "undefined" && document.createElement ? document.createElement("option") : new HTMLOptionElement();
    if (text !== undefined && String(text) !== "") opt.text = text;
    if (value !== undefined) opt.value = value;
    if (defaultSelected !== undefined) opt.defaultSelected = Boolean(defaultSelected);
    if (selected !== undefined) opt.selected = Boolean(selected);
    return opt;
  };
  Object.defineProperty(OptionCtor, "name", { value: "Option", configurable: true });
  Object.defineProperty(OptionCtor, "prototype", {
    value: HTMLOptionElement.prototype,
    writable: false,
    enumerable: false,
    configurable: false,
  });
  Object.defineProperty(global, "Option", { value: OptionCtor, writable: true, enumerable: false, configurable: true });
  if (typeof globalThis !== "undefined") {
    Object.defineProperty(globalThis, "Option", { value: OptionCtor, writable: true, enumerable: false, configurable: true });
  }
  if (typeof window !== "undefined") {
    Object.defineProperty(window, "Option", { value: OptionCtor, writable: true, enumerable: false, configurable: true });
  }

  // 2. HTMLOptGroupElement
  function HTMLOptGroupElement() {}
  HTMLOptGroupElement.prototype = Object.create(HTMLElementProto);
  HTMLOptGroupElement.prototype.constructor = HTMLOptGroupElement;
  Object.defineProperty(HTMLOptGroupElement.prototype, Symbol.toStringTag, {
    value: "HTMLOptGroupElement",
    configurable: true,
  });

  Object.defineProperty(HTMLOptGroupElement.prototype, "disabled", {
    get: function () { return Boolean(this.hasAttribute && this.hasAttribute("disabled")); },
    set: function (v) { if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled"); },
    configurable: true,
  });

  Object.defineProperty(HTMLOptGroupElement.prototype, "label", {
    get: function () { return (this.getAttribute && this.getAttribute("label")) || ""; },
    set: function (v) { if (this.setAttribute) this.setAttribute("label", String(v)); },
    configurable: true,
  });

  markNative(HTMLOptGroupElement, "HTMLOptGroupElement");
  global.HTMLOptGroupElement = HTMLOptGroupElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLOptGroupElement = HTMLOptGroupElement;
  }
  if (typeof window !== "undefined") {
    window.HTMLOptGroupElement = HTMLOptGroupElement;
  }

  // 3. HTMLSelectElement
  function HTMLSelectElement() {
    this._customValidityMessage = "";
  }
  HTMLSelectElement.prototype = Object.create(HTMLElementProto);
  HTMLSelectElement.prototype.constructor = HTMLSelectElement;
  Object.defineProperty(HTMLSelectElement.prototype, Symbol.toStringTag, {
    value: "HTMLSelectElement",
    configurable: true,
  });

  HTMLSelectElement.prototype.remove = function (index) {
    if (arguments.length === 0) {
      if (ElementProto && typeof ElementProto.remove === "function") {
        return ElementProto.remove.call(this);
      }
      if (this.parentNode) this.parentNode.removeChild(this);
      return;
    }
    const idx = Number(index) | 0;
    const opts = this.options;
    if (idx >= 0 && idx < opts.length) {
      const o = opts[idx];
      if (o && o.parentNode && typeof o.parentNode.removeChild === "function") {
        o.parentNode.removeChild(o);
      }
    }
  };

  Object.defineProperty(HTMLSelectElement.prototype, "type", {
    get: function () { return this.multiple ? "select-multiple" : "select-one"; },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "size", {
    get: function () {
      const raw = this.getAttribute ? this.getAttribute("size") : null;
      if (raw == null) return 0;
      const n = parseInt(String(raw), 10);
      return Number.isFinite(n) && n >= 0 ? n : 0;
    },
    set: function (v) {
      let n = Number(v) | 0;
      if (n < 0) n = 0;
      if (this.setAttribute) this.setAttribute("size", String(n));
    },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "options", {
    get: function () {
      return getSelectOptionsCollection(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "length", {
    get: function () { return this.options.length; },
    set: function (v) { this.options.length = v; },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "selectedIndex", {
    get: function () {
      return computeSelectedIndex(this);
    },
    set: function (idx) {
      const i = Number(idx);
      getSelectState(this).selectedIndex = i;
      const opts = this.options;
      for (let j = 0; j < opts.length; j++) {
        getOptionState(opts[j]).selected = (j === i);
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "selectedOptions", {
    get: function () {
      const self = this;
      return makeHtmlCollection(function () {
        const list = [];
        const opts = self.options;
        for (let i = 0; i < opts.length; i++) {
          if (opts[i].selected) {
            list.push(opts[i]);
          }
        }
        return list;
      });
    },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "value", {
    get: function () {
      const idx = this.selectedIndex;
      if (idx >= 0 && idx < this.options.length) {
        return this.options[idx].value;
      }
      return "";
    },
    set: function (v) {
      const str = String(v);
      const opts = this.options;
      for (let i = 0; i < opts.length; i++) {
        if (opts[i].value === str) {
          this.selectedIndex = i;
          return;
        }
      }
      this.selectedIndex = -1;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "multiple", {
    get: function () { return Boolean(this.hasAttribute && this.hasAttribute("multiple")); },
    set: function (v) { if (v) this.setAttribute("multiple", ""); else this.removeAttribute("multiple"); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "name", {
    get: function () { return (this.getAttribute && this.getAttribute("name")) || ""; },
    set: function (v) { if (this.setAttribute) this.setAttribute("name", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "disabled", {
    get: function () { return Boolean(this.hasAttribute && this.hasAttribute("disabled")); },
    set: function (v) { if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled"); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "required", {
    get: function () { return Boolean(this.hasAttribute && this.hasAttribute("required")); },
    set: function (v) { if (v) this.setAttribute("required", ""); else this.removeAttribute("required"); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "form", {
    get: function () { return typeof findAssociatedForm === "function" ? findAssociatedForm(this) : null; },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "willValidate", {
    get: function () { return computeWillValidate(this); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "validity", {
    get: function () { return makeValidityState(this); },
    configurable: true,
  });

  Object.defineProperty(HTMLSelectElement.prototype, "validationMessage", {
    get: function () {
      return computeValidationMessage(this);
    },
    configurable: true,
  });

  HTMLSelectElement.prototype.setCustomValidity = function (msg) {
    this._customValidityMessage = String(msg || "");
  };

  const _OrigSelectEvent = typeof Event === "function" ? Event : null;
  const _OrigSelectInputEvent = typeof InputEvent === "function" ? InputEvent : null;

  HTMLSelectElement.prototype.checkValidity = function () {
    if (!this.willValidate) return true;
    if (!this.validity.valid) {
      const Ev = typeof Event === "function" ? Event : _OrigSelectEvent;
      if (Ev) {
        const evt = new Ev("invalid", { bubbles: false, cancelable: true });
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dispatchTrustedEvent === "function") {
          globalThis.__capsurf_dispatchTrustedEvent(this, evt);
        } else {
          this.dispatchEvent(evt);
        }
      }
      return false;
    }
    return true;
  };

  HTMLSelectElement.prototype.reportValidity = function () {
    return this.checkValidity();
  };

  HTMLSelectElement.prototype.add = function (element, before) {
    getSelectState(this).selectedIndex = undefined;
    this.options.add(element, before);
  };

  HTMLSelectElement.prototype.remove = function (index) {
    getSelectState(this).selectedIndex = undefined;
    if (arguments.length === 0) {
      const p = this.parentElement || this.parentNode;
      if (p && p.removeChild) p.removeChild(this);
      return;
    }
    this.options.remove(index);
  };

  HTMLSelectElement.prototype.item = function (index) {
    return this.options.item(index);
  };

  HTMLSelectElement.prototype.namedItem = function (name) {
    return this.options.namedItem(name);
  };

  // Expose the displayed single-select label as a trailing Text node on childNodes
  // (used by forms-select-cdp-demo to inspect the rendered select label).
  let baseChildNodesDesc = null;
  let curProto = HTMLElementProto;
  while (curProto && !baseChildNodesDesc) {
    baseChildNodesDesc = Object.getOwnPropertyDescriptor(curProto, "childNodes");
    curProto = Object.getPrototypeOf(curProto);
  }
  if (!baseChildNodesDesc && typeof global.Node === "function" && global.Node.prototype) {
    baseChildNodesDesc = Object.getOwnPropertyDescriptor(global.Node.prototype, "childNodes");
  }
  Object.defineProperty(HTMLSelectElement.prototype, "childNodes", {
    get: function () {
      const base = baseChildNodesDesc && typeof baseChildNodesDesc.get === "function"
        ? baseChildNodesDesc.get.call(this)
        : null;
      if (this._inSelectChildNodes) {
        return base;
      }
      this._inSelectChildNodes = true;
      try {
        const arr = [];
        if (base && typeof base.length === "number") {
          for (let i = 0; i < base.length; i++) arr.push(base[i]);
        }
        const opts = this.options;
        if (!this.multiple && opts && opts.length > 0) {
          const idx = this.selectedIndex;
          const opt = (idx >= 0 && idx < opts.length) ? opts[idx] : opts[0];
          const label = opt ? String(opt.text !== undefined ? opt.text : (opt.textContent || "")) : "";
          if (label) {
            let textNode = null;
            if (typeof global.document === "object" && global.document && typeof global.document.createTextNode === "function") {
              try { textNode = global.document.createTextNode(label); } catch (e) {}
            }
            if (!textNode) {
              textNode = { nodeType: 3, nodeName: "#text", nodeValue: label, data: label, textContent: label };
            }
            arr.push(textNode);
          }
        }
        if (typeof global.NodeList === "function") {
          try { return new global.NodeList(arr); } catch (e) {}
        }
        return arr;
      } finally {
        this._inSelectChildNodes = false;
      }
    },
    configurable: true,
  });

  markNative(HTMLSelectElement, "HTMLSelectElement");
  markNative(HTMLSelectElement.prototype.setCustomValidity, "setCustomValidity");
  markNative(HTMLSelectElement.prototype.checkValidity, "checkValidity");
  markNative(HTMLSelectElement.prototype.add, "add");
  markNative(HTMLSelectElement.prototype.remove, "remove");
  markNative(HTMLSelectElement.prototype.item, "item");
  markNative(HTMLSelectElement.prototype.namedItem, "namedItem");

  global.HTMLSelectElement = HTMLSelectElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLSelectElement = HTMLSelectElement;
  }
  if (typeof window !== "undefined") {
    window.HTMLSelectElement = HTMLSelectElement;
  }

  let _openSelectState = null;

  function isOptionEffectivelyDisabled(opt) {
    if (!opt) return false;
    if (opt.disabled || (typeof opt.hasAttribute === "function" && opt.hasAttribute("disabled"))) return true;
    const p = opt.parentNode;
    if (p && p.nodeType === 1) {
      const pTag = String(p.tagName || p.localName || "").toLowerCase();
      if (pTag === "optgroup" && (p.disabled || (typeof p.hasAttribute === "function" && p.hasAttribute("disabled")))) {
        return true;
      }
    }
    return false;
  }

  function closeSelectDropdown() {
    if (!_openSelectState) return;
    const st = _openSelectState;
    _openSelectState = null;
    try {
      const doc = st.overlay.ownerDocument || (typeof document !== "undefined" ? document : null);
      if (doc && typeof doc.removeEventListener === "function") {
        doc.removeEventListener("click", st.outsideListener, true);
      }
    } catch (e) {}
    try {
      if (st.overlay && st.overlay.parentNode) {
        st.overlay.parentNode.removeChild(st.overlay);
      }
    } catch (e) {}
  }

  function openSelectDropdown(selectEl) {
    closeSelectDropdown();
    const doc = selectEl.ownerDocument || (typeof document !== "undefined" ? document : null);
    if (!doc || !doc.body || typeof doc.createElement !== "function") return;
    let rect = null;
    try {
      if (typeof selectEl.getBoundingClientRect === "function") {
        rect = selectEl.getBoundingClientRect();
      }
    } catch (e) {}
    if (!rect) rect = { left: 0, bottom: 24, width: 200 };
    const sx = (typeof global.scrollX === "number" ? global.scrollX : 0) | 0;
    const sy = (typeof global.scrollY === "number" ? global.scrollY : 0) | 0;
    const pageX = sx + (rect.left || 0);
    const pageY = sy + (rect.bottom || 24);
    const w = Math.max(0, rect.width || 200);

    const overlay = doc.createElement("div");
    overlay.setAttribute("data-kitesurf-ua", "select-dropdown");
    overlay.setAttribute(
      "style",
      "position:absolute;" +
        "left:" + pageX + "px;top:" + pageY + "px;" +
        "min-width:" + w + "px;" +
        "background:#fff;border:1px solid #999;" +
        "box-shadow:0 2px 8px rgba(0,0,0,0.25);" +
        "z-index:2147483647;max-height:300px;overflow-y:auto;" +
        "font:13px system-ui,sans-serif;color:#000;"
    );

    const opts = selectEl.options || [];
    const count = opts.length | 0;
    for (let i = 0; i < count; i++) {
      const opt = opts[i];
      const row = doc.createElement("div");
      row.setAttribute("data-kitesurf-ua", "select-option");
      const selected = Boolean(opt.selected);
      const disabled = isOptionEffectivelyDisabled(opt);
      row.setAttribute(
        "style",
        "padding:3px 8px;white-space:nowrap;cursor:default;display:block;height:24px;line-height:24px;" +
          (selected ? "background:#1e6fd9;color:#fff;" : "") +
          (disabled ? "color:#999;" : "")
      );
      row.textContent = opt.text || opt.textContent || "\u00a0";
      if (!disabled) {
        (function (index) {
          row.addEventListener("click", function (ev) {
            try { if (ev && typeof ev.stopPropagation === "function") ev.stopPropagation(); } catch (e) {}
            if (ev) ev._ksSelectHandled = true;
            const changed = selectEl.selectedIndex !== index;
            if (changed) {
              selectEl.selectedIndex = index;
              try {
                const InEv = typeof InputEvent === "function" ? InputEvent : (_OrigSelectInputEvent || (typeof Event === "function" ? Event : _OrigSelectEvent));
                if (InEv) selectEl.dispatchEvent(new InEv("input", { bubbles: true, cancelable: false, composed: true }));
              } catch (e) {}
              try {
                const ChEv = typeof Event === "function" ? Event : _OrigSelectEvent;
                if (ChEv) selectEl.dispatchEvent(new ChEv("change", { bubbles: true, cancelable: false }));
              } catch (e) {}
            }
            closeSelectDropdown();
          });
        })(i);
      }
      overlay.appendChild(row);
    }

    const outsideListener = function (ev) {
      let n = ev && ev.target;
      while (n) {
        if (n === overlay || n === selectEl) return;
        n = n.parentNode;
      }
      closeSelectDropdown();
    };
    doc.body.appendChild(overlay);
    try {
      doc.addEventListener("click", outsideListener, true);
    } catch (e) {}
    _openSelectState = { select: selectEl, overlay: overlay, outsideListener: outsideListener };
  }

  function toggleSelectDropdown(selectEl) {
    if (!selectEl || !(selectEl instanceof HTMLSelectElement)) return false;
    if (selectEl.disabled || (typeof selectEl.hasAttribute === "function" && selectEl.hasAttribute("disabled"))) return false;
    if (typeof selectEl.hasAttribute === "function" && selectEl.hasAttribute("multiple")) return false;
    const sizeAttr = parseInt((typeof selectEl.getAttribute === "function" ? selectEl.getAttribute("size") : null) || "0", 10);
    if (sizeAttr > 1) return false;
    if (_openSelectState && _openSelectState.select === selectEl) {
      closeSelectDropdown();
    } else {
      openSelectDropdown(selectEl);
    }
    return true;
  }

  if (typeof Proxy === "function" && global.HTMLSelectElement && global.HTMLSelectElement.prototype) {
    global.__capsurf_selectIndexedPropsProxy = new Proxy(global.HTMLSelectElement.prototype, {
      get: function (target, prop, receiver) {
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          const opts = receiver && receiver.options;
          return opts ? opts[Number(prop)] : undefined;
        }
        return Reflect.get(target, prop, receiver);
      },
    });
  }
  global.__capsurf_toggleSelectDropdown = toggleSelectDropdown;
  global.__capsurf_closeSelectDropdown = closeSelectDropdown;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_toggleSelectDropdown = toggleSelectDropdown;
    globalThis.__capsurf_closeSelectDropdown = closeSelectDropdown;
  }
}
