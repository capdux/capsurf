// src/js/shim/element/forms/input.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/forms/input.ts

const VALID_INPUT_TYPES = new Set([
  "button",
  "checkbox",
  "color",
  "date",
  "datetime-local",
  "email",
  "file",
  "hidden",
  "image",
  "month",
  "number",
  "password",
  "radio",
  "range",
  "reset",
  "search",
  "submit",
  "tel",
  "text",
  "time",
  "url",
  "week",
]);

function normalizeInputType(raw) {
  if (!raw) return "text";
  const lower = String(raw).toLowerCase().trim();
  return VALID_INPUT_TYPES.has(lower) ? lower : "text";
}

function inputValueMode(type) {
  if (type === "checkbox" || type === "radio") return "default/on";
  if (type === "file") return "filename";
  if (
    type === "hidden" ||
    type === "submit" ||
    type === "reset" ||
    type === "image" ||
    type === "button"
  ) {
    return "default";
  }
  return "value";
}

function sanitizeForInput(el, raw) {
  const t = normalizeInputType(el.getAttribute ? el.getAttribute("type") : "");
  return sanitizeInputValue(t, raw, {
    multiple: el.hasAttribute ? el.hasAttribute("multiple") : false,
    minAttr: el.getAttribute ? el.getAttribute("min") : null,
    maxAttr: el.getAttribute ? el.getAttribute("max") : null,
    stepAttr: el.getAttribute ? el.getAttribute("step") : null,
  });
}

function findAssociatedForm(element) {
  if (!element) return null;
  const hasFormAttr = typeof element.hasAttribute === "function" && element.hasAttribute("form");
  const formAttr = (typeof element.getAttribute === "function") ? element.getAttribute("form") : null;
  if (hasFormAttr) {
    if (!formAttr || !element.isConnected) return null;
    const root = typeof element.getRootNode === "function" ? element.getRootNode() : null;
    if (root && typeof root.getElementById === "function") {
      const f = root.getElementById(formAttr);
      if (f && (f.tagName || "").toLowerCase() === "form") return f;
      return null;
    }
    // Walk root tree for detached documents/subtrees
    let walkRoot = root || element;
    while (!root && walkRoot.parentNode) walkRoot = walkRoot.parentNode;
    let found = null;
    function walkFind(n) {
      if (!n || found) return;
      if (n.nodeType === 1 && (n.tagName || "").toLowerCase() === "form") {
        const nid = typeof n.getAttribute === "function" ? n.getAttribute("id") : null;
        if (nid === formAttr) {
          found = n;
          return;
        }
      }
      let c = n.firstChild;
      while (c && !found) {
        walkFind(c);
        c = c.nextSibling;
      }
    }
    walkFind(walkRoot);
    return found || null;
  }
  let curr = element.parentElement || element.parentNode;
  while (curr) {
    if ((curr.tagName || "").toLowerCase() === "form") return curr;
    curr = curr.parentElement || curr.parentNode;
  }
  return null;
}

function installInputElement(global) {
  const ElementProto = global.Element ? global.Element.prototype : {};
  const HTMLElementProto = (global.HTMLElement && global.HTMLElement.prototype) || ElementProto;

  function HTMLInputElement() {
    this._value = "";
    this._valueDirty = false;
    this._checked = false;
    this._checkedDirty = false;
    this._indeterminate = false;
    this._userEdited = false;
    this._customValidityMessage = "";
    this._selectionStart = 0;
    this._selectionEnd = 0;
    this._selectionDirection = "none";
  }
  HTMLInputElement.prototype = Object.create(HTMLElementProto);
  HTMLInputElement.prototype.constructor = HTMLInputElement;
  Object.defineProperty(HTMLInputElement.prototype, Symbol.toStringTag, {
    value: "HTMLInputElement",
    configurable: true,
  });
  installSelectionMixin(HTMLInputElement);

  Object.defineProperty(HTMLInputElement.prototype, "type", {
    get: function () {
      return normalizeInputType(this.getAttribute("type"));
    },
    set: function (v) {
      const oldType = this.type;
      const oldMode = inputValueMode(oldType);
      const oldSelectable = oldType === "text" || oldType === "search" || oldType === "url" || oldType === "tel" || oldType === "password";
      const newType = normalizeInputType(String(v));
      const newMode = inputValueMode(newType);
      const newSelectable = newType === "text" || newType === "search" || newType === "url" || newType === "tel" || newType === "password";
      this.setAttribute("type", String(v));
      if (oldMode === "value" && (newMode === "default" || newMode === "default/on")) {
        if (this._valueDirty && this._value !== undefined && this._value !== "") {
          this.setAttribute("value", this._value);
        }
      } else if ((oldMode === "default" || oldMode === "default/on") && newMode === "value") {
        const attr = this.getAttribute("value");
        this._valueDirty = false;
        this._value = attr !== null ? sanitizeForInput(this, attr) : "";
      } else if (newMode === "filename") {
        this._valueDirty = false;
        this._value = "";
      } else if (oldMode === "filename" && newMode !== "filename") {
        this._valueDirty = false;
        this._value = "";
      } else if (newMode === "value" && this._valueDirty && this._value !== undefined) {
        this._value = sanitizeForInput(this, this._value);
      }
      if (!oldSelectable && newSelectable) {
        this._selectionStart = 0;
        this._selectionEnd = 0;
        this._selectionDirection = "none";
      } else if (newSelectable) {
        const len = String(this.value || "").length;
        if (this._selectionStart > len) this._selectionStart = len;
        if (this._selectionEnd > len) this._selectionEnd = len;
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "value", {
    get: function () {
      const t = this.type;
      const mode = inputValueMode(t);
      const attr = this.getAttribute("value");
      if (mode === "default/on") {
        return attr !== null ? attr : "on";
      }
      if (mode === "default") {
        return attr !== null ? attr : "";
      }
      if (mode === "filename") {
        if (this._fileList && this._fileList.length > 0 && this._fileList[0]) {
          return "C:\\fakepath\\" + this._fileList[0].name;
        }
        return this._valueDirty ? (this._value || "") : "";
      }
      if (this._valueDirty) return this._value;
      return sanitizeForInput(this, attr !== null ? attr : "");
    },
    set: function (v) {
      const t = this.type;
      const mode = inputValueMode(t);
      const str = v === null ? "" : String(v);
      if (mode === "filename") {
        if (str !== "") {
          const DOMEx = global.DOMException || Error;
          throw new DOMEx("HTMLInputElement.value: setting non-empty value on file input not allowed", "InvalidStateError");
        }
        this._valueDirty = true;
        this._value = "";
        if (this._fileList && Array.isArray(this._fileList._files)) {
          this._fileList._files.length = 0;
        }
        return;
      }
      if (mode === "default" || mode === "default/on") {
        this.setAttribute("value", str);
        return;
      }
      const curVal = this.value;
      const nextVal = sanitizeForInput(this, str);
      this._valueDirty = true;
      this._value = nextVal;
      if (nextVal !== curVal) {
        this._selectionStart = nextVal.length;
        this._selectionEnd = nextVal.length;
        this._selectionDirection = "none";
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "files", {
    get: function () {
      if (this.type !== "file") return null;
      if (!this._fileList) {
        this._fileList = typeof createFileList === "function" ? createFileList([]) : [];
      }
      return this._fileList;
    },
    set: function (v) {
      if (this.type !== "file") return;
      if (v === null) return;
      if (typeof FileList === "function" && !(v instanceof FileList)) {
        throw new TypeError("Failed to set the 'files' property on 'HTMLInputElement': Failed to convert value to 'FileList'.");
      }
      this._fileList = v;
      this._valueDirty = true;
      this._value = v && v.length > 0 && v[0] ? ("C:\\fakepath\\" + v[0].name) : "";
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "defaultValue", {
    get: function () {
      return (this.getAttribute && this.getAttribute("value")) || "";
    },
    set: function (v) {
      const str = String(v);
      this.setAttribute("value", str);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "checked", {
    get: function () {
      if (this._checkedDirty) return this._checked;
      return this.hasAttribute("checked");
    },
    set: function (v) {
      this._checkedDirty = true;
      this._checked = Boolean(v);
      const isRadio = this.type === "radio";
      if (isRadio && v && this.name) {
        const form = findAssociatedForm(this);
        const root = (typeof this.getRootNode === "function" ? this.getRootNode() : null)
          || this.ownerDocument
          || (typeof document !== "undefined" ? document : null);
        if (root && root.querySelectorAll) {
          const radios = root.querySelectorAll('input[type="radio"]');
          for (let i = 0; i < radios.length; i++) {
            const r = radios[i];
            if (r !== this && r.name === this.name && findAssociatedForm(r) === form) {
              r._checkedDirty = true;
              r._checked = false;
            }
          }
        }
      }
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "defaultChecked", {
    get: function () {
      return this.hasAttribute("checked");
    },
    set: function (v) {
      if (v) this.setAttribute("checked", "");
      else this.removeAttribute("checked");
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "indeterminate", {
    get: function () {
      return Boolean(this._indeterminate);
    },
    set: function (v) {
      this._indeterminate = Boolean(v);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "textLength", {
    get: function () {
      return this.value.length;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "valueAsNumber", {
    get: function () {
      const t = this.type;
      if (!isSteppableInputType(t)) return NaN;
      const parsed = parseInputByType(t, this.value);
      return parsed == null ? NaN : parsed;
    },
    set: function (v) {
      const n = Number(v);
      if (n === Infinity || n === -Infinity) {
        throw new TypeError("valueAsNumber: value is infinite");
      }
      const t = this.type;
      if (!isSteppableInputType(t)) {
        const DOMEx = global.DOMException || Error;
        throw new DOMEx("valueAsNumber: not supported on input[type=" + t + "]", "InvalidStateError");
      }
      if (isNaN(n)) {
        this.value = "";
        return;
      }
      const s = serializeInputByType(t, n);
      this.value = parseInputByType(t, s) == null ? "" : s;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "valueAsDate", {
    get: function () {
      const t = this.type;
      if (!acceptsValueAsDateType(t)) return null;
      return valueAsDateFromString(t, this.value);
    },
    set: function (v) {
      const t = this.type;
      if (!acceptsValueAsDateType(t)) {
        const DOMEx = global.DOMException || Error;
        throw new DOMEx("valueAsDate: not supported on input[type=" + t + "]", "InvalidStateError");
      }
      if (v !== null && !(v instanceof Date)) {
        throw new TypeError("valueAsDate: expected Date or null");
      }
      const s = valueAsDateToString(t, v);
      this.value = s == null ? "" : s;
    },
    configurable: true,
  });

  function applyStep(input, n) {
    const t = input.type;
    const step = input.getAttribute("step");
    const min = input.getAttribute("min");
    const max = input.getAttribute("max");
    const valAttr = input.getAttribute("value");
    const stepResult = computeInputStep(t, input.value, min, max, step, n, valAttr);
    if (stepResult.error) {
      const DOMEx = global.DOMException || Error;
      throw new DOMEx(
        "stepUp/stepDown: not supported on input[type=" + t + "] with step=" + (step || "default"),
        "InvalidStateError"
      );
    }
    if (stepResult.noop || stepResult.value === undefined) return;
    input.value = stepResult.value;
  }

  function stepArg(v) {
    const n = Number(v);
    if (!Number.isFinite(n)) return 0;
    return n | 0;
  }

  HTMLInputElement.prototype.stepUp = function (n) {
    applyStep(this, stepArg(arguments.length ? n : 1));
  };

  HTMLInputElement.prototype.stepDown = function (n) {
    applyStep(this, -stepArg(arguments.length ? n : 1));
  };

  Object.defineProperty(HTMLInputElement.prototype, "name", {
    get: function () { return this.getAttribute("name") || ""; },
    set: function (v) {
      const s = String(v);
      let usv = "";
      for (let i = 0; i < s.length; i++) {
        const c = s.charCodeAt(i);
        if (c >= 0xD800 && c <= 0xDBFF) {
          const next = (i + 1 < s.length) ? s.charCodeAt(i + 1) : 0;
          if (next >= 0xDC00 && next <= 0xDFFF) { usv += s[i] + s[i + 1]; i++; }
          else usv += "\uFFFD";
        } else if (c >= 0xDC00 && c <= 0xDFFF) {
          usv += "\uFFFD";
        } else {
          usv += s[i];
        }
      }
      this.setAttribute("name", usv);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "dirName", {
    get: function () { const v = this.getAttribute("dirname"); return v !== null && v !== undefined ? String(v) : ""; },
    set: function (v) { this.setAttribute("dirname", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "disabled", {
    get: function () { return this.hasAttribute("disabled"); },
    set: function (v) { if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "formAction", {
    get: function () {
      return typeof global.__capsurf_resolveFormActionUrl === "function"
        ? global.__capsurf_resolveFormActionUrl(this, "formaction")
        : (this.getAttribute("formaction") || "");
    },
    set: function (v) { this.setAttribute("formaction", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "required", {
    get: function () { return this.hasAttribute("required"); },
    set: function (v) { if (v) this.setAttribute("required", ""); else this.removeAttribute("required"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "readOnly", {
    get: function () { return this.hasAttribute("readonly"); },
    set: function (v) { if (v) this.setAttribute("readonly", ""); else this.removeAttribute("readonly"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "multiple", {
    get: function () { return this.hasAttribute("multiple"); },
    set: function (v) { if (v) this.setAttribute("multiple", ""); else this.removeAttribute("multiple"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "webkitdirectory", {
    get: function () { return this.hasAttribute("webkitdirectory"); },
    set: function (v) { if (v) this.setAttribute("webkitdirectory", ""); else this.removeAttribute("webkitdirectory"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "autofocus", {
    get: function () { return this.hasAttribute("autofocus"); },
    set: function (v) { if (v) this.setAttribute("autofocus", ""); else this.removeAttribute("autofocus"); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "placeholder", {
    get: function () { return this.getAttribute("placeholder") || ""; },
    set: function (v) { this.setAttribute("placeholder", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "autocomplete", {
    get: function () { return this.getAttribute("autocomplete") || ""; },
    set: function (v) { this.setAttribute("autocomplete", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "pattern", {
    get: function () { return this.getAttribute("pattern") || ""; },
    set: function (v) { this.setAttribute("pattern", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "min", {
    get: function () { return this.getAttribute("min") || ""; },
    set: function (v) { this.setAttribute("min", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "max", {
    get: function () { return this.getAttribute("max") || ""; },
    set: function (v) { this.setAttribute("max", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "step", {
    get: function () { return this.getAttribute("step") || ""; },
    set: function (v) { this.setAttribute("step", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "maxLength", {
    get: function () {
      const v = this.getAttribute("maxlength");
      if (v == null) return -1;
      const n = parseInt(v, 10);
      return isNaN(n) || n < 0 ? -1 : n;
    },
    set: function (v) {
      const n = Number(v) | 0;
      if (n < 0) {
        const DOMEx = global.DOMException || Error;
        throw new DOMEx("maxLength: negative value", "IndexSizeError");
      }
      this.setAttribute("maxlength", String(n));
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "minLength", {
    get: function () {
      const v = this.getAttribute("minlength");
      if (v == null) return -1;
      const n = parseInt(v, 10);
      return isNaN(n) || n < 0 ? -1 : n;
    },
    set: function (v) {
      const n = Number(v) | 0;
      if (n < 0) {
        const DOMEx = global.DOMException || Error;
        throw new DOMEx("minLength: negative value", "IndexSizeError");
      }
      this.setAttribute("minlength", String(n));
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "size", {
    get: function () {
      const v = this.getAttribute("size");
      if (v == null) return 20;
      const n = parseInt(v, 10);
      return isNaN(n) || n <= 0 ? 20 : n;
    },
    set: function (v) {
      const n = Number(v) | 0;
      if (n <= 0) {
        const DOMEx = global.DOMException || Error;
        throw new DOMEx("size: value must be > 0", "IndexSizeError");
      }
      this.setAttribute("size", String(n));
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "alpha", {
    get: function () {
      return this.hasAttribute ? this.hasAttribute("alpha") : false;
    },
    set: function (v) {
      if (v) this.setAttribute("alpha", "");
      else this.removeAttribute("alpha");
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "colorSpace", {
    get: function () {
      const v = this.getAttribute ? this.getAttribute("colorspace") : null;
      return (v && /^[dD][iI][sS][pP][lL][aA][yY]-[pP]3$/.test(v)) ? "display-p3" : "limited-srgb";
    },
    set: function (v) {
      this.setAttribute("colorspace", String(v));
    },
    configurable: true,
  });

  const origInputSetAttr = HTMLInputElement.prototype.setAttribute;
  HTMLInputElement.prototype.setAttribute = function (name, value) {
    if (origInputSetAttr) origInputSetAttr.call(this, name, value);
    if (String(name).toLowerCase() === "multiple" && this.type === "email" && this._valueDirty) {
      this._value = sanitizeForInput(this, this._value);
    }
  };

  const origInputRemoveAttr = HTMLInputElement.prototype.removeAttribute;
  HTMLInputElement.prototype.removeAttribute = function (name) {
    if (origInputRemoveAttr) origInputRemoveAttr.call(this, name);
    if (String(name).toLowerCase() === "multiple" && this.type === "email" && this._valueDirty) {
      this._value = sanitizeForInput(this, this._value);
    }
  };

  Object.defineProperty(HTMLInputElement.prototype, "form", {
    get: function () {
      return findAssociatedForm(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "list", {
    get: function () {
      const t = this.type;
      if (
        t === "hidden" || t === "password" || t === "checkbox" || t === "radio" ||
        t === "file" || t === "submit" || t === "image" || t === "reset" || t === "button"
      ) {
        return null;
      }
      const listId = this.getAttribute ? this.getAttribute("list") : null;
      if (!listId) return null;
      const root = typeof this.getRootNode === "function" ? this.getRootNode() : null;
      let el = null;
      if (root && typeof root.getElementById === "function") {
        el = root.getElementById(listId);
      } else if (root) {
        function walkList(n) {
          if (!n || el) return;
          if (n.nodeType === 1 && typeof n.getAttribute === "function" && n.getAttribute("id") === listId) {
            el = n;
            return;
          }
          const kids = n._children || n.childNodes;
          if (kids && kids.length) {
            for (let i = 0; i < kids.length && !el; i++) walkList(kids[i]);
          }
        }
        walkList(root);
      }
      if (!el) return null;
      const tag = String(el.localName || el.tagName || "").toLowerCase();
      if (tag !== "datalist") return null;
      return typeof upgradeElement === "function" ? upgradeElement(el) : el;
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "willValidate", {
    get: function () {
      return computeWillValidate(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "validity", {
    get: function () {
      return makeValidityState(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLInputElement.prototype, "validationMessage", {
    get: function () {
      return computeValidationMessage(this);
    },
    configurable: true,
  });

  HTMLInputElement.prototype.setCustomValidity = function (msg) {
    this._customValidityMessage = String(msg == null ? "" : msg)
      .replace(/\r\n/g, "\n")
      .replace(/\r/g, "\n");
  };

  HTMLInputElement.prototype.checkValidity = function () {
    if (!this.willValidate) return true;
    if (!this.validity.valid) {
      const evt = new Event("invalid", { bubbles: false, cancelable: true });
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dispatchTrustedEvent === "function") {
        globalThis.__capsurf_dispatchTrustedEvent(this, evt);
      } else {
        this.dispatchEvent(evt);
      }
      return false;
    }
    return true;
  };

  HTMLInputElement.prototype.reportValidity = function () {
    return this.checkValidity();
  };

  Object.defineProperty(HTMLInputElement.prototype, "popoverTargetElement", {
    get: markNative(function () {
      if (!(this instanceof HTMLInputElement)) {
        throw new TypeError("Illegal invocation");
      }
      if (this._popoverTargetExplicit !== undefined && this._popoverTargetExplicit !== null) {
        const t = this._popoverTargetExplicit;
        if (typeof this.getRootNode === "function" && typeof t.getRootNode === "function" && this.getRootNode() === t.getRootNode()) {
          return t;
        }
        return null;
      }
      const id = this.getAttribute ? this.getAttribute("popovertarget") : null;
      if (!id) return null;
      const root = typeof this.getRootNode === "function" ? this.getRootNode() : this.ownerDocument;
      if (root && typeof root.getElementById === "function") return root.getElementById(id) || null;
      if (this.ownerDocument && typeof this.ownerDocument.getElementById === "function") return this.ownerDocument.getElementById(id) || null;
      return null;
    }, "get popoverTargetElement"),
    set: markNative(function (v) {
      if (!(this instanceof HTMLInputElement)) {
        throw new TypeError("Illegal invocation");
      }
      if (v === null || v === undefined) {
        this._popoverTargetExplicit = null;
        if (this.removeAttribute) {
          this._settingPopoverTarget = true;
          try { this.removeAttribute("popovertarget"); } finally { this._settingPopoverTarget = false; }
        }
        return;
      }
      if (typeof Element === "function" && !(v instanceof Element)) {
        throw new TypeError("Failed to set the 'popoverTargetElement' property on 'HTMLInputElement': parameter 1 is not of type 'Element'.");
      }
      this._popoverTargetExplicit = v;
      if (this.setAttribute) {
        this._settingPopoverTarget = true;
        try { this.setAttribute("popovertarget", ""); } finally { this._settingPopoverTarget = false; }
      }
    }, "set popoverTargetElement"),
    enumerable: true,
    configurable: true,
  });

  markNative(HTMLInputElement, "HTMLInputElement");
  markNative(HTMLInputElement.prototype.stepUp, "stepUp");
  markNative(HTMLInputElement.prototype.stepDown, "stepDown");
  markNative(HTMLInputElement.prototype.setCustomValidity, "setCustomValidity");
  markNative(HTMLInputElement.prototype.checkValidity, "checkValidity");
  markNative(HTMLInputElement.prototype.reportValidity, "reportValidity");

  global.HTMLInputElement = HTMLInputElement;
}
