// src/js/shim/form-data.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/form-data.ts

function isFormControlActuallyDisabled(el) {
  if (!el || el.nodeType !== 1) return false;
  if (el.disabled || (typeof el.hasAttribute === "function" && el.hasAttribute("disabled"))) {
    return true;
  }
  let cur = el;
  let parent = el.parentElement || el.parentNode;
  while (parent && parent.nodeType === 1) {
    const pTag = (parent.tagName || "").toLowerCase();
    if (pTag === "fieldset" && (parent.disabled || (typeof parent.hasAttribute === "function" && parent.hasAttribute("disabled")))) {
      let firstLegend = null;
      let ch = parent.firstChild;
      while (ch) {
        if (ch.nodeType === 1 && (ch.tagName || "").toLowerCase() === "legend") {
          firstLegend = ch;
          break;
        }
        ch = ch.nextSibling;
      }
      if (!firstLegend || cur !== firstLegend) {
        return true;
      }
    }
    cur = parent;
    parent = parent.parentElement || parent.parentNode;
  }
  return false;
}

const _fdState = new WeakMap();
function getFdEntries(fd) {
  const entries = _fdState.get(fd);
  if (!entries) throw new TypeError("Illegal invocation");
  return entries;
}

function FormData(form) {
  const submitter = arguments[1];
  const entries = []; // Array of [name, value]
  _fdState.set(this, entries);
  if (form && (form.tagName || "").toUpperCase() === "FORM") {
    if (form._constructingEntryList) {
      const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
      throw new DOMEx("Failed to construct 'FormData': The form is already constructing an entry list.", "InvalidStateError");
    }
    let submitterEl = null;
    if (submitter && !isFormControlActuallyDisabled(submitter)) {
      const sType = (submitter.type || "").toLowerCase();
      if (submitter.name || sType === "image") {
        submitterEl = submitter;
      }
    }
    let submitterAppended = false;
    const resolveDirForControl = function (el) {
      const detectAutoDir = function (txt) {
        const s = String(txt || "");
        for (let k = 0; k < s.length; k++) {
          const cp = s.codePointAt(k);
          if (cp > 0xFFFF) k++;
          if ((cp >= 0x0590 && cp <= 0x08FF) || cp === 0x200F || (cp >= 0xFB1D && cp <= 0xFEFC)) return "rtl";
          if ((cp >= 0x0041 && cp <= 0x005A) || (cp >= 0x0061 && cp <= 0x007A) || (cp >= 0x00C0 && cp <= 0x02B8) || (cp >= 0x0370 && cp <= 0x052F)) return "ltr";
        }
        return "ltr";
      };
      let cur = el;
      while (cur && cur.nodeType === 1) {
        const d = (typeof cur.getAttribute === "function") ? cur.getAttribute("dir") : null;
        if (d !== null && d !== undefined) {
          const dl = String(d).trim().toLowerCase();
          if (dl === "ltr") return "ltr";
          if (dl === "rtl") return "rtl";
          if (dl === "auto") {
            return detectAutoDir(cur === el ? (el.value !== undefined ? el.value : "") : (cur.textContent || ""));
          }
        }
        cur = cur.parentNode;
      }
      return "ltr";
    };
    const controls = (typeof collectFormControls === "function") ? collectFormControls(form) : (form.elements || []);
    for (let i = 0; i < controls.length; i++) {
      const c = controls[i];
      const tag = (c.tagName || "").toLowerCase();
      if (tag === "fieldset" || tag === "output" || tag === "object") continue;
      let inDatalist = false;
      let anc = c.parentNode;
      while (anc) {
        if (anc.nodeType === 1 && (anc.tagName || "").toLowerCase() === "datalist") {
          inDatalist = true;
          break;
        }
        anc = anc.parentNode;
      }
      if (inDatalist) continue;
      const type = (c.type || "").toLowerCase();
      if (isFormControlActuallyDisabled(c)) continue;
      const dirnameAttr = (typeof c.getAttribute === "function") ? c.getAttribute("dirname") : null;
      const hasDirname = (tag === "textarea" || (tag === "input" && (type === "hidden" || type === "text" || type === "search" || type === "tel" || type === "url" || type === "email" || type === "password" || type === "submit" || type === ""))) && dirnameAttr !== null && dirnameAttr !== undefined && String(dirnameAttr) !== "";
      if (!c.name && !(type === "image" && c === submitterEl) && !hasDirname) continue;

      if (tag === "button" || type === "submit" || type === "reset" || type === "button" || type === "image") {
        if (c === submitterEl) {
          if (type === "image") {
            const prefix = c.name ? (c.name + ".") : "";
            this.append(prefix + "x", "0");
            this.append(prefix + "y", "0");
          } else {
            this.append(c.name, c.value !== undefined ? c.value : "");
            if (hasDirname) {
              this.append(String(dirnameAttr), resolveDirForControl(c));
            }
          }
          submitterAppended = true;
        }
        continue;
      }
      if ((type === "checkbox" || type === "radio") && !c.checked) {
        continue;
      }
      if (tag === "select") {
        const opts = c.options;
        for (let j = 0; j < opts.length; j++) {
          if (opts[j].selected && !opts[j].disabled) {
            this.append(c.name, opts[j].value);
          }
        }
      } else if (tag === "input" && type === "file") {
        const files = c.files;
        if (files && files.length > 0) {
          for (let j = 0; j < files.length; j++) {
            this.append(c.name, files[j]);
          }
        } else if (typeof File === "function") {
          this.append(c.name, new File([], "", { type: "application/octet-stream" }));
        }
      } else {
        if (c.name) {
          const charsetVal = form._capsurfSubmitCharset ? form._capsurfSubmitCharset : "UTF-8";
          this.append(c.name, (tag === "input" && type === "hidden" && c.name === "_charset_") ? charsetVal : c.value);
        }
        if (hasDirname) {
          this.append(String(dirnameAttr), resolveDirForControl(c));
        }
      }
    }
    if (!submitterAppended && submitterEl) {
      const sType = (submitterEl.type || "").toLowerCase();
      if (sType === "image") {
        const prefix = submitterEl.name ? (submitterEl.name + ".") : "";
        this.append(prefix + "x", "0");
        this.append(prefix + "y", "0");
      } else {
        this.append(submitterEl.name, submitterEl.value !== undefined ? submitterEl.value : "");
      }
    }

    // Dispatch "formdata" event per WHATWG HTML spec
    form._constructingEntryList = true;
    try {
      const eventFd = new FormData();
      const eventEntries = getFdEntries(eventFd);
      for (let i = 0; i < entries.length; i++) {
        eventEntries.push([entries[i][0], entries[i][1]]);
      }
      let evt;
      if (typeof FormDataEvent === "function") {
        evt = new FormDataEvent("formdata", { bubbles: true, cancelable: false, formData: eventFd });
      } else {
        evt = new Event("formdata", { bubbles: true, cancelable: false });
        Object.defineProperty(evt, "formData", { value: eventFd, configurable: true });
      }
      if (typeof form.dispatchEvent === "function") {
        form.dispatchEvent(evt);
      }
      entries.length = 0;
      for (let i = 0; i < eventEntries.length; i++) {
        entries.push([eventEntries[i][0], eventEntries[i][1]]);
      }
    } finally {
      form._constructingEntryList = false;
    }
  }
}

function toUSVString(val) {
  const s = String(val);
  if (typeof s.toWellFormed === "function") return s.toWellFormed();
  let out = "";
  for (let i = 0; i < s.length; i++) {
    const code = s.charCodeAt(i);
    if (code >= 0xD800 && code <= 0xDBFF) {
      if (i + 1 < s.length) {
        const next = s.charCodeAt(i + 1);
        if (next >= 0xDC00 && next <= 0xDFFF) {
          out += s[i] + s[i + 1];
          i++;
          continue;
        }
      }
      out += "\uFFFD";
    } else if (code >= 0xDC00 && code <= 0xDFFF) {
      out += "\uFFFD";
    } else {
      out += s[i];
    }
  }
  return out;
}

function normalizeFormDataValue(value, filename) {
  if (typeof File === "function" && value instanceof File) {
    if (filename !== undefined) {
      return new File([value], toUSVString(filename), { type: value.type, lastModified: value.lastModified });
    }
    return value;
  }
  if (typeof Blob === "function" && value instanceof Blob) {
    const fname = filename !== undefined ? toUSVString(filename) : "blob";
    if (typeof File === "function") {
      return new File([value], fname, { type: value.type });
    }
    return value;
  }
  return toUSVString(value);
}

FormData.prototype.append = function (name, value) {
  if (arguments.length >= 3 && (typeof Blob !== "function" || !(value instanceof Blob))) {
    throw new TypeError("Failed to execute 'append' on 'FormData': parameter 2 is not of type 'Blob'.");
  }
  const entries = getFdEntries(this);
  const filename = arguments[2];
  entries.push([toUSVString(name), normalizeFormDataValue(value, filename)]);
};

FormData.prototype.delete = function (name) {
  const entries = getFdEntries(this);
  const n = toUSVString(name);
  const kept = entries.filter(function (entry) {
    return entry[0] !== n;
  });
  _fdState.set(this, kept);
};

FormData.prototype.get = function (name) {
  const entries = getFdEntries(this);
  const n = toUSVString(name);
  for (let i = 0; i < entries.length; i++) {
    if (entries[i][0] === n) {
      return entries[i][1];
    }
  }
  return null;
};

FormData.prototype.getAll = function (name) {
  const entries = getFdEntries(this);
  const n = toUSVString(name);
  const res = [];
  for (let i = 0; i < entries.length; i++) {
    if (entries[i][0] === n) {
      res.push(entries[i][1]);
    }
  }
  return res;
};

FormData.prototype.has = function (name) {
  const entries = getFdEntries(this);
  const n = toUSVString(name);
  for (let i = 0; i < entries.length; i++) {
    if (entries[i][0] === n) return true;
  }
  return false;
};

FormData.prototype.set = function (name, value) {
  if (arguments.length >= 3 && (typeof Blob !== "function" || !(value instanceof Blob))) {
    throw new TypeError("Failed to execute 'set' on 'FormData': parameter 2 is not of type 'Blob'.");
  }
  const entries = getFdEntries(this);
  const filename = arguments[2];
  const n = toUSVString(name);
  const val = normalizeFormDataValue(value, filename);
  let found = false;
  const newEntries = [];
  for (let i = 0; i < entries.length; i++) {
    if (entries[i][0] === n) {
      if (!found) {
        newEntries.push([n, val]);
        found = true;
      }
    } else {
      newEntries.push(entries[i]);
    }
  }
  if (!found) {
    newEntries.push([n, val]);
  }
  _fdState.set(this, newEntries);
};

FormData.prototype.entries = function () {
  return getFdEntries(this).slice()[Symbol.iterator]();
};

FormData.prototype.keys = function () {
  return getFdEntries(this).map(function (e) { return e[0]; })[Symbol.iterator]();
};

FormData.prototype.values = function () {
  return getFdEntries(this).map(function (e) { return e[1]; })[Symbol.iterator]();
};

FormData.prototype.forEach = function (callback, thisArg) {
  const entries = getFdEntries(this);
  for (let i = 0; i < entries.length; i++) {
    callback.call(thisArg, entries[i][1], entries[i][0], this);
  }
};

FormData.prototype[Symbol.iterator] = function () {
  return this.entries();
};

markNative(FormData, "FormData");
markNative(FormData.prototype.append, "append");
markNative(FormData.prototype.delete, "delete");
markNative(FormData.prototype.get, "get");
markNative(FormData.prototype.getAll, "getAll");
markNative(FormData.prototype.has, "has");
markNative(FormData.prototype.set, "set");
markNative(FormData.prototype.entries, "entries");

try {
  Object.defineProperty(FormData, "length", { value: 0, configurable: true });
} catch (e) {}
