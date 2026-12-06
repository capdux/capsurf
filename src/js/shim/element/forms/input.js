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
  if (typeof global.__capsurf_register_html_input === "function") global.__capsurf_register_html_input();
}
