// src/js/shim/element/forms/label.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/forms/label.ts

function isLabelable(el) {
  if (!el || el.nodeType !== 1) return false;
  const tag = (el.tagName || "").toLowerCase();
  if (tag === "input") {
    const type = (el.type || (typeof el.getAttribute === "function" ? el.getAttribute("type") : "") || "text").toLowerCase();
    return type !== "hidden";
  }
  return tag === "button" || tag === "select" || tag === "textarea" ||
         tag === "meter" || tag === "output" || tag === "progress";
}

const _labelsCache = new WeakMap();

function getLabelControl(labelEl) {
  if (!labelEl) return null;
  const hasFor = typeof labelEl.hasAttribute === "function" ? labelEl.hasAttribute("for") : (labelEl.getAttribute && labelEl.getAttribute("for") !== null);
  if (hasFor) {
    const forId = labelEl.getAttribute("for");
    if (!forId) return null;
    const root = typeof labelEl.getRootNode === "function" ? labelEl.getRootNode() : null;
    if (!root) return null;
    let el = typeof root.getElementById === "function" ? root.getElementById(forId) : null;
    if (!el) {
      function findById(node) {
        if (!node) return null;
        if (node.nodeType === 1) {
          const nid = typeof node.getAttribute === "function" ? node.getAttribute("id") : node.id;
          if (nid === forId) return node;
        }
        const kids = node.childNodes || node._children;
        if (kids && kids.length > 0) {
          for (let i = 0; i < kids.length; i++) {
            const found = findById(kids[i]);
            if (found) return found;
          }
        } else {
          let c = node.firstChild;
          while (c) {
            const found = findById(c);
            if (found) return found;
            c = c.nextSibling;
          }
        }
        return null;
      }
      el = findById(root);
    }
    return (el && isLabelable(el)) ? el : null;
  }
  function findFirst(node) {
    if (!node) return null;
    const kids = node.childNodes || node._children;
    if (!kids || !kids.length) return null;
    for (let i = 0; i < kids.length; i++) {
      const child = kids[i];
      if (child && child.nodeType === 1) {
        if (isLabelable(child)) return child;
        const sub = findFirst(child);
        if (sub) return sub;
      }
    }
    return null;
  }
  return findFirst(labelEl);
}

function collectLabelsArray(control) {
  if (!isLabelable(control)) return [];
  const root = typeof control.getRootNode === "function" ? control.getRootNode() : null;
  if (!root) return [];
  const matches = [];
  function walkLabels(n) {
    if (!n) return;
    if (n.nodeType === 1) {
      const tag = (n.tagName || n.localName || "").toLowerCase();
      if (tag === "label") {
        const up = typeof upgradeElement === "function" ? upgradeElement(n) : n;
        if (up && getLabelControl(up) === control) {
          matches.push(up);
        }
      }
    }
    const kids = n.childNodes || n._children;
    if (kids && kids.length > 0) {
      for (let i = 0; i < kids.length; i++) walkLabels(kids[i]);
    } else {
      let c = n.firstChild;
      while (c) {
        walkLabels(c);
        c = c.nextSibling;
      }
    }
  }
  walkLabels(root);
  return matches;
}

function getLabelsForControl(control) {
  let cached = _labelsCache.get(control);
  if (cached) return cached;
  const target = new NodeList([]);
  const proxy = new Proxy(target, {
    get: function (t, prop, receiver) {
      if (prop === "length") return collectLabelsArray(control).length;
      if (prop === "item") return function (idx) { const l = collectLabelsArray(control); const i = Number(idx); return i >= 0 && i < l.length ? l[i] : null; };
      if (prop === Symbol.iterator) {
        return function () {
          const l = collectLabelsArray(control);
          let idx = 0;
          return { next: function () { return idx < l.length ? { value: l[idx++], done: false } : { value: undefined, done: true }; } };
        };
      }
      if (typeof prop === "string" && /^\d+$/.test(prop)) {
        const l = collectLabelsArray(control);
        const i = Number(prop);
        return i >= 0 && i < l.length ? l[i] : undefined;
      }
      return Reflect.get(t, prop, receiver);
    },
    has: function (t, prop) {
      if (prop === "length" || prop === "item") return true;
      if (typeof prop === "string" && /^\d+$/.test(prop)) return Number(prop) < collectLabelsArray(control).length;
      return Reflect.has(t, prop);
    },
  });
  _labelsCache.set(control, proxy);
  return proxy;
}

function installLabelElement(global) {
  const ElementProto = global.Element ? global.Element.prototype : {};
  const HTMLElementProto = (global.HTMLElement && global.HTMLElement.prototype) || ElementProto;

  function HTMLLabelElement() {}
  HTMLLabelElement.prototype = Object.create(HTMLElementProto);
  HTMLLabelElement.prototype.constructor = HTMLLabelElement;
  Object.defineProperty(HTMLLabelElement.prototype, Symbol.toStringTag, {
    value: "HTMLLabelElement",
    configurable: true,
  });

  Object.defineProperty(HTMLLabelElement.prototype, "htmlFor", {
    get: function () { return this.getAttribute("for") || ""; },
    set: function (v) { this.setAttribute("for", String(v)); },
    configurable: true,
  });

  Object.defineProperty(HTMLLabelElement.prototype, "control", {
    get: function () {
      return getLabelControl(this);
    },
    configurable: true,
  });

  Object.defineProperty(HTMLLabelElement.prototype, "form", {
    get: function () {
      const c = this.control;
      return c ? c.form : null;
    },
    configurable: true,
  });

  markNative(HTMLLabelElement, "HTMLLabelElement");
  global.HTMLLabelElement = HTMLLabelElement;
  if (typeof globalThis !== "undefined") {
    globalThis.HTMLLabelElement = HTMLLabelElement;
  }

  // Define .labels on ElementProto for labelable elements
  Object.defineProperty(ElementProto, "labels", {
    get: function () {
      const tag = (this.tagName || "").toLowerCase();
      if (tag === "input") {
        const type = (this.type || (typeof this.getAttribute === "function" ? this.getAttribute("type") : "") || "text").toLowerCase();
        if (type === "hidden") return null;
      } else if (tag !== "button" && tag !== "select" && tag !== "textarea" && tag !== "meter" && tag !== "output" && tag !== "progress") {
        return undefined;
      }
      return getLabelsForControl(this);
    },
    configurable: true,
  });
}
