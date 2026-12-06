// src/js/runtime.js
// CapSurf High-Performance Native Web API Runtime
// Auto-bundled from src/js/shim/ (25 modules) - DO NOT EDIT BY HAND

(function (global) {
  "use strict";

  // =============================================================
  // Module: constants.js
  // =============================================================
  // src/js/shim/constants.js
  // Shared DOM node, namespace, viewport, and traversal constants.
  // Aligned with vendor/kitesurf/packages/dom-shim/src/constants.ts

  const ELEMENT_NODE = 1;
  const ATTRIBUTE_NODE = 2;
  const TEXT_NODE = 3;
  const CDATA_SECTION_NODE = 4;
  const ENTITY_REFERENCE_NODE = 5;
  const ENTITY_NODE = 6;
  const PROCESSING_INSTRUCTION_NODE = 7;
  const COMMENT_NODE = 8;
  const DOCUMENT_NODE = 9;
  const DOCUMENT_TYPE_NODE = 10;
  const DOCUMENT_FRAGMENT_NODE = 11;
  const NOTATION_NODE = 12;

  const DOCUMENT_POSITION_DISCONNECTED = 0x01;
  const DOCUMENT_POSITION_PRECEDING = 0x02;
  const DOCUMENT_POSITION_FOLLOWING = 0x04;
  const DOCUMENT_POSITION_CONTAINS = 0x08;
  const DOCUMENT_POSITION_CONTAINED_BY = 0x10;
  const DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC = 0x20;

  const HTML_NS = "http://www.w3.org/1999/xhtml";
  const SVG_NS = "http://www.w3.org/2000/svg";
  const MATHML_NS = "http://www.w3.org/1998/Math/MathML";
  const XML_NS = "http://www.w3.org/XML/1998/namespace";
  const XMLNS_NS = "http://www.w3.org/2000/xmlns/";

  const SHOW_ALL = 0xFFFFFFFF;
  const SHOW_ELEMENT = 0x1;
  const SHOW_ATTRIBUTE = 0x2;
  const SHOW_TEXT = 0x4;
  const SHOW_CDATA_SECTION = 0x8;
  const SHOW_ENTITY_REFERENCE = 0x10;
  const SHOW_ENTITY = 0x20;
  const SHOW_PROCESSING_INSTRUCTION = 0x40;
  const SHOW_COMMENT = 0x80;
  const SHOW_DOCUMENT = 0x100;
  const SHOW_DOCUMENT_TYPE = 0x200;
  const SHOW_DOCUMENT_FRAGMENT = 0x400;
  const SHOW_NOTATION = 0x800;

  const FILTER_ACCEPT = 1;
  const FILTER_REJECT = 2;
  const FILTER_SKIP = 3;

  // Helper: Masquerade engine/shim functions to stringify as `function <name>() { [native code] }`
  const _nativeFunctionNames = new WeakMap();
  const _origFunctionToString = Function.prototype.toString;
  const _patchedFunctionToString = function toString() {
    if (typeof this !== "function") {
      return _origFunctionToString.call(this);
    }
    const registeredName = _nativeFunctionNames.get(this);
    if (registeredName !== undefined) {
      return "function " + registeredName + "() { [native code] }";
    }
    const raw = _origFunctionToString.call(this);
    if (raw.indexOf("[native code]") !== -1) {
      const m = /^function\s*([^\(]*)\(\)\s*\{\s*\[native code\]\s*\}$/.exec(raw);
      if (m) {
        const nm = m[1].trim();
        return nm ? ("function " + nm + "() { [native code] }") : "function () { [native code] }";
      }
    }
    return raw;
  };
  _nativeFunctionNames.set(_patchedFunctionToString, "toString");
  try {
    Object.defineProperty(_patchedFunctionToString, "name", { value: "toString", configurable: true });
    Object.defineProperty(Function.prototype, "toString", {
      value: _patchedFunctionToString,
      writable: true,
      enumerable: false,
      configurable: true,
    });
  } catch (e) {}

  function markNative(fn, name) {
    if (typeof fn !== "function") return fn;
    try {
      const finalName = typeof name === "string" ? name : (fn.name || "");
      if (typeof name === "string" && name.length > 0) {
        Object.defineProperty(fn, "name", { value: name, configurable: true });
      }
      _nativeFunctionNames.set(fn, finalName);
    } catch (e) {}
    return fn;
  }

  // Global render configuration (toggleable at runtime)
  if (typeof globalThis.__CAP_RENDER_CONFIG === "undefined") {
    globalThis.__CAP_RENDER_CONFIG = {
      canvasRecording: false, // Default false: high-speed headless Agent mode; true: cloud visual vector recording
      animations: false,      // Default false: static headless mode; true: full WAAPI animation tick & timeline
    };
  }

  // DOMException is natively registered in CP (src/js/impl/core_events_impl.cp)
  if (typeof DOMException !== "undefined" && DOMException.prototype && typeof Symbol !== "undefined" && Symbol.toStringTag) {
    Object.defineProperty(DOMException.prototype, Symbol.toStringTag, {
      value: "DOMException",
      writable: false,
      enumerable: false,
      configurable: true,
    });
  }

  // Global kitesurf & capsurf internals stubs
  (function () {
    const ksSym = Symbol.for("kitesurf.internals");
    const csSym = Symbol.for("capsurf.internals");
    const rec = (typeof globalThis !== "undefined" && globalThis[ksSym]) || {
      canvasPushMs: 0,
      demandFontOutlines: function () {},
      fontsInflightCount: function () { return 0; },
      fontsReady: function () { return Promise.resolve(); },
    };
    let _clockFloorMs = (typeof rec.clockFloorMs === "number" && Number.isFinite(rec.clockFloorMs))
      ? rec.clockFloorMs
      : Date.now();
    if (!Object.getOwnPropertyDescriptor(rec, "clockFloorMs")) {
      Object.defineProperty(rec, "clockFloorMs", {
        get: function () {
          const now = Date.now();
          if (now > _clockFloorMs) _clockFloorMs = now;
          return _clockFloorMs;
        },
        set: function (v) {
          if (typeof v === "number" && Number.isFinite(v) && v > _clockFloorMs) {
            _clockFloorMs = v;
          }
        },
        enumerable: true,
        configurable: true,
      });
    }
    if (typeof globalThis !== "undefined") {
      if (!globalThis[ksSym]) {
        globalThis[ksSym] = rec;
      } else {
        if (globalThis[ksSym].canvasPushMs === undefined) globalThis[ksSym].canvasPushMs = 0;
        if (typeof globalThis[ksSym].fontsInflightCount !== "function") globalThis[ksSym].fontsInflightCount = function () { return 0; };
        if (typeof globalThis[ksSym].fontsReady !== "function") globalThis[ksSym].fontsReady = function () { return Promise.resolve(); };
        if (typeof globalThis[ksSym].demandFontOutlines !== "function") globalThis[ksSym].demandFontOutlines = function () {};
      }
      if (!globalThis[csSym]) globalThis[csSym] = globalThis[ksSym];
    }
    if (typeof window !== "undefined") {
      if (!window[ksSym]) {
        window[ksSym] = rec;
      } else {
        if (window[ksSym].canvasPushMs === undefined) window[ksSym].canvasPushMs = 0;
        if (typeof window[ksSym].fontsInflightCount !== "function") window[ksSym].fontsInflightCount = function () { return 0; };
        if (typeof window[ksSym].fontsReady !== "function") window[ksSym].fontsReady = function () { return Promise.resolve(); };
        if (typeof window[ksSym].demandFontOutlines !== "function") window[ksSym].demandFontOutlines = function () {};
      }
      if (!window[csSym]) window[csSym] = window[ksSym];
    }
  })();

  // V8-compatible Error.prototype.stack: lead with "Name: message" (or "Name" when message is empty)
  (function () {
    if (typeof Error === "undefined" || !Error.prototype) return;
    const desc = Object.getOwnPropertyDescriptor(Error.prototype, "stack");
    if (!desc || typeof desc.get !== "function" || !desc.configurable) return;
    const origGet = desc.get;
    const origSet = desc.set;
    Object.defineProperty(Error.prototype, "stack", {
      configurable: true,
      enumerable: Boolean(desc.enumerable),
      get: function () {
        const raw = origGet.call(this);
        if (typeof raw !== "string") return raw;
        let header;
        try {
          const name = this.name === undefined ? "Error" : String(this.name);
          const msg = this.message === undefined ? "" : String(this.message);
          header = name === "" ? msg : (msg === "" ? name : name + ": " + msg);
        } catch (_) {
          header = "Error";
        }
        if (!header) return raw;
        if (raw === header || raw.startsWith(header + "\n")) return raw;
        return raw ? header + "\n" + raw : header;
      },
      set: origSet,
    });
  })();

  // =============================================================
  // Module: util/strings.js
  // =============================================================
  // src/js/shim/util/strings.js — thin bridge to CP native window_page_ops_impl.cp

  function escapeHtml(str) { return globalThis.__capsurf_escapeHtml(str); }
  function unescapeHtml(str) { return globalThis.__capsurf_unescapeHtml(str); }
  function normalizeAttributeName(name) { return globalThis.__capsurf_normalizeAttributeName(name); }
  function errorMessage(err) { return normalizeErrorMessage(err instanceof Error ? err.message : String(err)); }
  function normalizeErrorMessage(s) { return globalThis.__capsurf_normalizeErrorMessage(s); }
  if (typeof globalThis.__capsurf_install_error_tostr === "function") globalThis.__capsurf_install_error_tostr();

  // =============================================================
  // Module: util/validation.js
  // =============================================================
  // src/js/shim/util/validation.js — thin bridge to CP native window_page_ops_impl.cp

  function isXmlName(name) { return globalThis.__capsurf_isXmlName(name); }
  function validateName(name) { return globalThis.__capsurf_validateName(name); }
  function validateAttributeName(name) { return globalThis.__capsurf_validateAttributeName(name); }

  // =============================================================
  // Module: events/event.js
  // =============================================================
  // Replaced by src/js/impl/events_core_impl.cp & src/js/impl/events_sub_impl.cp & src/js/impl/ui_events_impl.cp

  // =============================================================
  // Module: events/dispatch.js
  // =============================================================
  // Replaced by src/js/impl/events_core_impl.cp

  // =============================================================
  // Module: mutations/observer.js
  // =============================================================
  // src/js/shim/mutations/observer.js (MutationObserver & MutationRecord sunk to src/js/impl/node_core_impl.cp)
  const notifyMutation = global.__capsurf_notifyMutation;
  const suppressChildListMutations = global.__capsurf_suppressChildListMutations;

  // =============================================================
  // Module: collections.js
  // =============================================================
  // src/js/shim/collections.js — thin bridge to CP native collections_node_impl.cp & window_page_ops_impl.cp
  const makeHtmlCollection = global.__capsurf_makeHtmlCollection;
  const makeHtmlOptionsCollection = global.__capsurf_makeHtmlOptionsCollection;
  const makeHtmlAllCollection = global.__capsurf_makeHtmlAllCollection;
  const makeLiveNodeList = global.__capsurf_makeLiveNodeList;
  function getSelectOptionsCollection(select) { return globalThis.__capsurf_getSelectOptionsCollection(select); }
  function getElementChildren(parent) { return globalThis.__capsurf_getElementChildren(parent); }
  function getElementChildrenCollection(element) { return globalThis.__capsurf_getElementChildrenCollection(element); }

  // =============================================================
  // Module: cssom.js
  // =============================================================
  // src/js/shim/cssom.js
  // CSSOM implementation: CSSRule hierarchy, CSSStyleSheet, CSS.supports, CSSStyleDeclaration

  (function (global) {
    "use strict";

    // =========================================================================
    // 1. CSS Properties & Values Validation
    // =========================================================================

    const STANDARD_CSS_PROPERTIES = new Set([
      "accent-color", "align-content", "align-items", "align-self", "alignment-baseline", "all",
      "anchor-scope",
      "animation", "animation-composition", "animation-delay", "animation-direction",
      "anchor-name", "animation-duration", "animation-fill-mode", "animation-iteration-count",
      "animation-name", "animation-play-state", "animation-range", "animation-range-end", "animation-range-start",
      "animation-timeline", "animation-timing-function",
      "appearance", "aspect-ratio", "backdrop-filter", "backface-visibility",
      "background", "background-attachment", "background-blend-mode", "background-clip",
      "background-color", "background-image", "background-origin", "background-position",
      "background-position-x", "background-position-y", "background-repeat", "background-size",
      "base-palette", "baseline-shift", "block-ellipsis", "block-size", "bookmark-level", "bookmark-state",
      "border", "border-block", "border-block-color", "border-block-end", "border-block-end-color",
      "border-block-end-style", "border-block-end-width", "border-block-start", "border-block-start-color",
      "border-block-start-style", "border-block-start-width", "border-block-style", "border-block-width",
      "border-bottom", "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
      "border-bottom-style", "border-bottom-width", "border-clip", "border-collapse", "border-color",
      "border-end-end-radius", "border-end-start-radius", "border-image", "border-image-outset",
      "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
      "border-inline", "border-inline-color", "border-inline-end", "border-inline-end-color",
      "border-inline-end-style", "border-inline-end-width", "border-inline-start",
      "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
      "border-inline-style", "border-inline-width", "border-left", "border-left-color",
      "border-left-style", "border-left-width", "border-radius", "border-right",
      "border-right-color", "border-right-style", "border-right-width", "border-shape", "border-spacing",
      "border-start-end-radius", "border-start-start-radius", "border-style", "border-top",
      "border-top-color", "border-top-left-radius", "border-top-radius", "border-top-right-radius", "border-top-style",
      "border-top-width", "border-bottom-radius", "border-left-radius", "border-right-radius",
      "border-block-start-radius", "border-block-end-radius", "border-inline-start-radius", "border-inline-end-radius", "border-width", "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color", "box-shadow-offset", "box-shadow-position", "box-shadow-spread",
      "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape", "dynamic-range-limit", "math-depth", "math-style",
      "clear", "clip", "clip-path", "clip-rule", "color", "color-interpolation-filters", "color-scheme", "column-count", "column-fill",
      "column-gap", "column-height", "column-rule", "column-rule-color", "column-rule-style", "column-rule-width",
      "column-span", "column-width", "column-wrap", "columns", "contain", "contain-intrinsic-block-size",
      "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-size",
      "contain-intrinsic-width", "container", "container-name", "container-type", "content",
      "content-visibility", "continue", "counter-increment", "counter-reset", "counter-set", "cursor",
      "direction", "display", "dominant-baseline", "empty-cells", "field-sizing", "filter", "flex", "flex-basis", "flex-direction", "flood-color", "flood-opacity",
      "flex-flow", "flex-grow", "flex-shrink", "flex-wrap", "float", "flow-tolerance", "font", "font-family",
      "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette",
      "font-size", "font-size-adjust", "font-stretch", "font-style", "font-synthesis",
      "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
      "font-variant", "font-variant-alternates", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji",
      "font-variant-ligatures", "font-variant-numeric", "font-variant-position",
      "font-variation-settings", "font-weight", "font-width", "font-display", "forced-color-adjust", "gap",
      "grid", "grid-area", "grid-auto-columns", "grid-auto-flow", "grid-auto-rows",
      "grid-column", "grid-column-end", "grid-column-gap", "grid-column-start", "grid-gap",
      "grid-row", "grid-row-end", "grid-row-gap", "grid-row-start", "grid-lanes-direction", "grid-lanes-pack", "grid-template",
      "grid-template-areas", "grid-template-columns", "grid-template-rows", "hanging-punctuation", "height",
      "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution",
      "initial-letter", "inline-size", "inset", "inset-block", "inset-block-end", "inset-block-start",
      "inset-inline", "inset-inline-end", "inset-inline-start", "interactivity", "isolation", "justify-content",
      "justify-items", "justify-self", "left", "letter-spacing", "lighting-color", "line-break", "line-clamp", "line-height",
      "list-style", "list-style-image", "list-style-position", "list-style-type", "margin",
      "margin-block", "margin-block-end", "margin-block-start", "margin-bottom",
      "margin-inline", "margin-inline-end", "margin-inline-start", "margin-left",
      "margin-right", "margin-top", "margin-trim", "mask",
      "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
      "mask-clip", "mask-composite", "mask-image",
      "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type", "max-lines",
      "nav-down", "nav-left", "nav-right", "nav-up",
      "max-block-size", "max-height", "max-inline-size", "max-width", "min-block-size",
      "min-height", "min-inline-size", "min-width", "mix-blend-mode", "object-fit", "object-view-box",
      "object-position", "offset", "offset-anchor", "offset-distance", "offset-path",
      "offset-position", "offset-rotate", "opacity", "order", "orphans", "outline",
      "outline-color", "outline-offset", "outline-style", "outline-width", "overflow",
      "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline",
      "overflow-wrap", "overflow-x", "overflow-y", "overlay", "overscroll-behavior",
      "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x",
      "overscroll-behavior-y", "override-colors", "padding", "padding-block",
      "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline",
      "padding-inline-end", "padding-inline-start", "padding-left", "padding-right",
      "padding-top", "page", "page-break-after", "page-break-before", "page-break-inside",
      "paint-order", "perspective", "perspective-origin", "place-content", "place-items",
      "place-self", "pointer-events", "position", "position-anchor", "position-try", "position-try-fallbacks", "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate",
      "row-gap", "row-rule", "row-rule-color", "row-rule-style", "row-rule-width", "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position", "rule", "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior", "scroll-margin", "scroll-margin-block",
      "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
      "scroll-margin-inline", "scroll-margin-inline-end", "scroll-margin-inline-start",
      "scroll-margin-left", "scroll-margin-right", "scroll-margin-top", "scroll-padding",
      "scroll-padding-block", "scroll-padding-block-end", "scroll-padding-block-start",
      "scroll-padding-bottom", "scroll-padding-inline", "scroll-padding-inline-end",
      "scroll-padding-inline-start", "scroll-padding-left", "scroll-padding-right",
      "scroll-initial-target", "scroll-axis-lock", "scroll-marker-group", "scroll-target-group", "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type",
      "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "shape-image-threshold",
      "shape-margin", "shape-outside", "size", "tab-size", "table-layout",
      "text-align", "text-align-all", "text-align-last", "text-autospace", "text-combine-upright", "text-decoration",
      "text-box-edge", "text-decoration-color", "text-decoration-inset", "text-decoration-line", "text-decoration-skip-ink",
      "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness", "text-emphasis",
      "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent",
      "text-justify", "text-orientation", "text-overflow", "text-rendering", "text-shadow", "text-spacing", "text-spacing-trim",
      "text-transform", "text-underline-offset", "text-underline-position",
      "text-wrap", "text-wrap-mode", "text-wrap-style", "top",
      "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
      "transition", "transition-behavior", "transition-delay", "transition-duration", "transition-property",
      "transition-timing-function", "translate", "unicode-bidi", "unicode-range",
      "user-select", "vertical-align", "view-transition-class", "view-transition-group", "view-transition-name",
      "visibility", "white-space", "white-space-collapse", "widows", "width",
      "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap", "writing-mode", "z-index", "zoom",
      "accent-color", "font-stretch", "offset", "offset-anchor", "offset-distance", "offset-path", "offset-position", "offset-rotate",
      "text-size-adjust", "text-box-trim",
      "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule",
      "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width",
      "color-interpolation", "dominant-baseline", "marker", "marker-start", "marker-mid", "marker-end",
      "paint-order", "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "vector-effect",
      // Vendor prefixed & anchor positioning
      "position-area",
      "-webkit-border-radius", "-webkit-border-top-left-radius", "-webkit-border-top-right-radius", "-webkit-border-bottom-right-radius", "-webkit-border-bottom-left-radius", "-webkit-transform", "-webkit-transform-origin", "-webkit-perspective", "-webkit-transition", "-webkit-animation",
      "-webkit-user-select", "-webkit-box-sizing", "-webkit-appearance", "-webkit-line-clamp",
      "-webkit-align-content", "-webkit-align-items", "-webkit-align-self", "-webkit-flex",
      "-webkit-flex-basis", "-webkit-flex-direction", "-webkit-flex-flow", "-webkit-flex-grow",
      "-webkit-flex-shrink", "-webkit-flex-wrap", "-webkit-justify-content", "-webkit-order",
      "-webkit-box-orient", "-webkit-box-direction", "-webkit-background-clip",
      "-moz-animation", "-moz-transform", "-moz-box-sizing", "-moz-appearance"
    ]);

    const SHORTHAND_LONGHANDS = {
      "border-width": ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"],
      "border-style": ["border-top-style", "border-right-style", "border-bottom-style", "border-left-style"],
      "border-color": ["border-top-color", "border-right-color", "border-bottom-color", "border-left-color"],
      overflow: ["overflow-x", "overflow-y"]
    };

    function cssPropCamelToKebab(s) {
      const str = String(s);
      if (!str || str.startsWith("--")) return str;
      if (str.startsWith("-")) return str.toLowerCase();
      let body = str;
      let prefix = "";
      if (str.startsWith("webkit") || str.startsWith("Webkit")) {
        prefix = "-webkit-";
        body = str.slice(6);
      } else if (str.startsWith("Moz")) {
        prefix = "-moz-";
        body = str.slice(3);
      }
      if (body.length > 0) {
        body = body[0].toLowerCase() + body.slice(1);
      }
      return prefix + body.replace(/[A-Z]/g, (c) => "-" + c.toLowerCase());
    }

    const FONT_FACE_DESCRIPTORS = new Set([
      "src", "font-family", "font-style", "font-weight", "font-stretch", "font-width",
      "font-display", "font-variant", "font-feature-settings", "font-variation-settings",
      "unicode-range", "size-adjust", "ascent-override", "descent-override", "line-gap-override"
    ]);
    function isFontFaceDescriptor(prop) {
      if (typeof prop !== "string" || !prop || prop !== prop.trim()) return false;
      const kebab = cssPropCamelToKebab(prop);
      return FONT_FACE_DESCRIPTORS.has(kebab);
    }

    const isCssPropertySupported = globalThis.__capsurf_isCssPropertySupported;
    global.__isCssPropertySupported = isCssPropertySupported;
    if (typeof globalThis !== "undefined") globalThis.__isCssPropertySupported = isCssPropertySupported;
    const isValidColor = globalThis.__capsurf_isValidColor;
    const _isValidCalcSyntax = (expr) => globalThis.__capsurf_isValidCssValue("width", expr);
    let _parseAndNormalizeShape = null;
    function splitTopLevelComma(s) {
      const out = [];
      let cur = "", depth = 0, quote = "";
      for (let i = 0; i < s.length; i++) {
        const ch = s[i];
        if (quote) {
          cur += ch;
          if (ch === "\\" && i + 1 < s.length) { cur += s[++i]; continue; }
          if (ch === quote) quote = "";
          continue;
        }
        if (ch === '"' || ch === "'") { quote = ch; cur += ch; continue; }
        if (ch === "(") depth++;
        else if (ch === ")" && depth > 0) depth--;
        if (depth === 0 && ch === ",") {
          out.push(cur.trim());
          cur = "";
        } else {
          cur += ch;
        }
      }
      if (cur.trim() || out.length > 0) out.push(cur.trim());
      return out;
    }

    function parseGridTemplateAreasRows(str) {
      const s = String(str || "").trim();
      if (!s) return null;
      if (s.toLowerCase() === "none") return [];
      const strToks = [];
      let idx = 0;
      while (idx < s.length) {
        while (idx < s.length && /\s/.test(s[idx])) idx++;
        if (idx >= s.length) break;
        const q = s[idx];
        if (q !== '"' && q !== "'") return null;
        idx++;
        let inner = "";
        let closed = false;
        while (idx < s.length) {
          const ch = s[idx++];
          if (ch === "\\" && idx < s.length) { inner += s[idx++]; continue; }
          if (ch === q) { closed = true; break; }
          inner += ch;
        }
        if (!closed) return null;
        strToks.push(inner);
      }
      if (strToks.length === 0) return null;
      const rows = [];
      let cols = -1;
      const areas = new Map();
      for (let r = 0; r < strToks.length; r++) {
        const inner = strToks[r];
        const cells = [];
        let ci = 0;
        while (ci < inner.length) {
          while (ci < inner.length && /\s/.test(inner[ci])) ci++;
          if (ci >= inner.length) break;
          if (inner[ci] === ".") {
            while (ci < inner.length && inner[ci] === ".") ci++;
            cells.push(".");
          } else if (/[0-9a-zA-Z_\-\u0080-\uffff]/.test(inner[ci])) {
            let name = "";
            while (ci < inner.length && /[0-9a-zA-Z_\-\u0080-\uffff]/.test(inner[ci])) {
              name += inner[ci++];
            }
            cells.push(name);
          } else {
            return null;
          }
        }
        if (cells.length === 0) return null;
        if (cols === -1) cols = cells.length;
        else if (cells.length !== cols) return null;
        for (let c = 0; c < cells.length; c++) {
          const cell = cells[c];
          if (cell === ".") continue;
          let info = areas.get(cell);
          if (!info) {
            info = { minR: r, maxR: r, minC: c, maxC: c, count: 1 };
            areas.set(cell, info);
          } else {
            if (r < info.minR) info.minR = r;
            if (r > info.maxR) info.maxR = r;
            if (c < info.minC) info.minC = c;
            if (c > info.maxC) info.maxC = c;
            info.count++;
          }
        }
        rows.push(cells);
      }
      for (const [name, info] of areas.entries()) {
        if ((info.maxR - info.minR + 1) * (info.maxC - info.minC + 1) !== info.count) return null;
        for (let rr = info.minR; rr <= info.maxR; rr++) {
          for (let cc = info.minC; cc <= info.maxC; cc++) {
            if (rows[rr][cc] !== name) return null;
          }
        }
      }
      return rows;
    }

    function splitCssTokens(s) {
      const out = [];
      let cur = "";
      let depth = 0, quote = "";
      for (let i = 0; i < s.length; i++) {
        const ch = s[i];
        if (quote) {
          cur += ch;
          if (ch === "\\" && i + 1 < s.length) { cur += s[++i]; continue; }
          if (ch === quote) quote = "";
          continue;
        }
        if (ch === '"' || ch === "'") { quote = ch; cur += ch; continue; }
        if (ch === "\\" && i + 1 < s.length) { cur += ch + s[++i]; continue; }
        if (ch === "(") depth++;
        else if (ch === ")" && depth > 0) depth--;
        if (depth === 0 && /\s/.test(ch)) {
          if (cur) { out.push(cur); cur = ""; }
        } else {
          cur += ch;
        }
      }
      if (cur) out.push(cur);
      return out;
    }

    function isIntrinsicLength(t) {
      if (!t || typeof t !== "string") return false;
      const tl = t.toLowerCase().trim();
      if (tl.includes("%")) return false;
      if (/^-[0-9]/.test(tl)) return false;
      if (/^(?:calc|min|max|clamp)\(/i.test(tl)) return true;
      return /^(?:\+)?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|vw|vh|vmin|vmax|cqw|cqh|cqi|cqb|cqmin|cqmax|ex|ch|pt|pc|in|cm|mm|q)?$/i.test(tl) && (tl === "0" || tl === "+0" || !/^(?:\+)?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl));
    }

    function parseSingleIntrinsic(toks) {
      if (!toks || toks.length === 0) return null;
      if (toks.length === 1) {
        const t = toks[0].toLowerCase();
        if (t === "none") return "none";
        if (isIntrinsicLength(t)) return toks[0];
        return null;
      }
      if (toks.length === 2) {
        if (toks[0].toLowerCase() === "auto") {
          const t1 = toks[1].toLowerCase();
          if (t1 === "none") return "auto none";
          if (isIntrinsicLength(t1)) return "auto " + toks[1];
        }
        return null;
      }
      return null;
    }

    function parseContainIntrinsicSize(str) {
      const toks = splitCssTokens(String(str || "").trim());
      if (toks.length === 0) return null;
      if (toks.length === 1) {
        const it = parseSingleIntrinsic([toks[0]]);
        return it ? [it, it] : null;
      }
      if (toks.length === 2) {
        if (toks[0].toLowerCase() === "auto") {
          const it = parseSingleIntrinsic(toks);
          return it ? [it, it] : null;
        }
        const it1 = parseSingleIntrinsic([toks[0]]);
        const it2 = parseSingleIntrinsic([toks[1]]);
        if (it1 && it2) return [it1, it2];
        return null;
      }
      if (toks.length === 3) {
        if (toks[0].toLowerCase() === "auto") {
          const it1 = parseSingleIntrinsic([toks[0], toks[1]]);
          const it2 = parseSingleIntrinsic([toks[2]]);
          if (it1 && it2) return [it1, it2];
          return null;
        } else if (toks[1].toLowerCase() === "auto") {
          const it1 = parseSingleIntrinsic([toks[0]]);
          const it2 = parseSingleIntrinsic([toks[1], toks[2]]);
          if (it1 && it2) return [it1, it2];
          return null;
        }
        return null;
      }
      if (toks.length === 4) {
        if (toks[0].toLowerCase() === "auto" && toks[2].toLowerCase() === "auto") {
          const it1 = parseSingleIntrinsic([toks[0], toks[1]]);
          const it2 = parseSingleIntrinsic([toks[2], toks[3]]);
          if (it1 && it2) return [it1, it2];
          return null;
        }
        return null;
      }
      return null;
    }
    global.__capsurf_parseContainIntrinsicSize = parseContainIntrinsicSize;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_parseContainIntrinsicSize = parseContainIntrinsicSize;

    function parseNormalizeImageSet(raw) {
      const mSet = /^(?:-webkit-)?image-set\(\s*(.*)\s*\)$/i.exec(String(raw || "").trim());
      if (!mSet || !mSet[1].trim()) return null;
      const items = splitTopLevelComma(mSet[1]);
      if (items.length === 0) return null;
      const evalResCalc = (expr) => {
        const m = /^(calc|min|max|clamp)\((.*)\)$/i.exec(expr.trim());
        if (!m) return null;
        if (/(?:(?:\d|\.)(?:em|rem|ex|ch|lh|vw|vh|vmin|vmax|cqw|cqh)|\bsibling-(?:index|count))\b/i.test(m[2])) {
          return /(?:\d|\.)(?:x|dppx|dpi|dpcm)\b/i.test(m[2]) ? expr.trim() : null;
        }
        const inn = m[2].replace(/\bsign\(([^()]+)\)/gi, (_, a) => {
          const nm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))/.exec(a.trim());
          const nv = nm ? parseFloat(nm[1]) : 0;
          return String(nv > 0 ? 1 : (nv < 0 ? -1 : 0));
        });
        // Recursive descent parser returning { val, dim } where dim is 0 (number) or 1 (dppx)
        let pos = 0;
        const skipWs = () => { while (pos < inn.length && /\s/.test(inn[pos])) pos++; };
        const parseExpr = () => {
          let left = parseTerm();
          if (!left) return null;
          while (true) {
            skipWs();
            const op = inn[pos];
            if (op !== "+" && op !== "-") break;
            pos++;
            const right = parseTerm();
            if (!right || left.dim !== right.dim) return null;
            left = { val: op === "+" ? left.val + right.val : left.val - right.val, dim: left.dim };
          }
          return left;
        };
        const parseTerm = () => {
          let left = parseFactor();
          if (!left) return null;
          while (true) {
            skipWs();
            const op = inn[pos];
            if (op !== "*" && op !== "/") break;
            pos++;
            const right = parseFactor();
            if (!right) return null;
            if (op === "*") {
              if (left.dim && right.dim) return null;
              left = { val: left.val * right.val, dim: left.dim + right.dim };
            } else {
              if (right.dim || right.val === 0) return null;
              left = { val: left.val / right.val, dim: left.dim };
            }
          }
          return left;
        };
        const parseFactor = () => {
          skipWs();
          if (inn[pos] === "(") {
            pos++;
            const v = parseExpr();
            skipWs();
            if (!v || inn[pos] !== ")") return null;
            pos++;
            return v;
          }
          const rest = inn.slice(pos);
          const nm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(x|dppx|dpi|dpcm)?/i.exec(rest);
          if (!nm) return null;
          pos += nm[0].length;
          const num = parseFloat(nm[1]);
          if (!isFinite(num)) return null;
          if (!nm[2]) return { val: num, dim: 0 };
          const u = nm[2].toLowerCase();
          const factor = (u === "x" || u === "dppx") ? 1 : (u === "dpi" ? (1 / 96) : (2.54 / 96));
          return { val: num * factor, dim: 1 };
        };
        const res = parseExpr();
        skipWs();
        if (!res || pos !== inn.length || res.dim !== 1) return null;
        return "calc(" + String(Number(res.val.toFixed(6))) + "dppx)";
      };
      const outItems = [];
      for (let ii = 0; ii < items.length; ii++) {
        const it = items[ii].trim();
        if (!it) return null;
        const toks = splitCssTokens(it);
        if (toks.length < 1 || toks.length > 3) return null;
        const imgTk = toks[0];
        let imgNorm = "";
        if ((imgTk.startsWith("\"") && imgTk.endsWith("\"")) || (imgTk.startsWith("'") && imgTk.endsWith("'"))) {
          imgNorm = 'url("' + imgTk.slice(1, -1) + '")';
        } else if (/^url\(/i.test(imgTk)) {
          const um = /^url\(\s*(?:"([^"]*)"|'([^']*)'|([^)]*?))\s*\)$/i.exec(imgTk);
          if (!um) return null;
          imgNorm = 'url("' + (um[1] ?? um[2] ?? um[3] ?? "").trim() + '")';
        } else if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(imgTk)) {
          imgNorm = imgTk;
        } else if (/^image\(/i.test(imgTk)) {
          const im = /^image\(\s*(.*)\s*\)$/i.exec(imgTk);
          if (!im || !im[1] || !isValidColor(im[1])) return null;
          imgNorm = imgTk;
        } else {
          return null;
        }
        let resNorm = "", typeNorm = "";
        for (let ti = 1; ti < toks.length; ti++) {
          const tk = toks[ti], tkl = tk.toLowerCase();
          if (/^(?:\+?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(?:x|dppx|dpi|dpcm)$/i.test(tkl)) {
            if (resNorm) return null;
            resNorm = tkl;
          } else if (/^(?:calc|min|max|clamp)\(/i.test(tkl)) {
            if (resNorm) return null;
            const cr = evalResCalc(tk);
            if (!cr) return null;
            resNorm = cr;
          } else if (/^type\(\s*("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')\s*\)$/i.test(tk)) {
            if (typeNorm) return null;
            const tm = /^type\(\s*(?:"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)')\s*\)$/i.exec(tk);
            const tv = tm ? (tm[1] ?? tm[2] ?? "") : "";
            typeNorm = 'type("' + tv + '")';
          } else {
            return null;
          }
        }
        const parts = [imgNorm, resNorm || "1x"];
        if (typeNorm) parts.push(typeNorm);
        outItems.push(parts.join(" "));
      }
      return "image-set(" + outItems.join(", ") + ")";
    }

    function parseAndNormalizeFontShorthand(trimmed) {
      const low = trimmed.toLowerCase();
      if (/(?:^|[^a-z0-9_-])var\(/i.test(low)) return trimmed;
      const SYS_FONTS = new Set(["caption", "icon", "menu", "message-box", "small-caption", "status-bar"]);
      if (SYS_FONTS.has(low)) return low;
      const toks = [];
      let cur = "", d = 0, q = "";
      for (let i = 0; i < trimmed.length; i++) {
        const ch = trimmed[i];
        if (q) { cur += ch; if (ch === "\\" && i + 1 < trimmed.length) cur += trimmed[++i]; else if (ch === q) q = ""; continue; }
        if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
        if (ch === "(") { d++; cur += ch; continue; }
        if (ch === ")" && d > 0) { d--; cur += ch; continue; }
        if (d === 0 && /\s/.test(ch)) { if (cur) { toks.push(cur); cur = ""; } continue; }
        if (d === 0 && ch === "/") { if (cur) { toks.push(cur); cur = ""; } toks.push("/"); continue; }
        cur += ch;
      }
      if (cur) toks.push(cur);
      if (q || d !== 0 || toks.length < 2) return null;

      const STRETCH_KW = new Set(["ultra-condensed", "extra-condensed", "condensed", "semi-condensed", "semi-expanded", "expanded", "extra-expanded", "ultra-expanded"]);
      const SIZE_KW = new Set(["xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "smaller", "larger"]);
      const isLenPctTok = (t) => {
        const tl = t.toLowerCase();
        if (/^(?:calc|min|max|clamp)\(/i.test(tl)) return true;
        if (tl === "0" || tl === "+0") return true;
        return /^(?:\+?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|em|rem|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax|cm|mm|q|in|pt|pc|%)$/i.test(tl);
      };
      const isFontSizeTok = (t) => SIZE_KW.has(t.toLowerCase()) || isLenPctTok(t);
      const isLineHeightTok = (t) => {
        const tl = t.toLowerCase();
        if (tl === "normal") return true;
        if (/^(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl) && parseFloat(tl) >= 0) return true;
        return isLenPctTok(t);
      };

      let idx = 0;
      let styleVal = "", variantVal = "", weightVal = "", stretchVal = "";
      let hasStyle = false, hasVariant = false, hasWeight = false, hasStretch = false, normalCount = 0;
      while (idx < toks.length) {
        const t = toks[idx];
        const tl = t.toLowerCase();
        if (tl === "normal") {
          normalCount++;
          if ((hasStyle ? 1 : 0) + (hasVariant ? 1 : 0) + (hasWeight ? 1 : 0) + (hasStretch ? 1 : 0) + normalCount > 4) return null;
          idx++;
          continue;
        }
        if (tl === "italic" || tl === "oblique") {
          if (hasStyle) return null;
          hasStyle = true;
          styleVal = tl;
          idx++;
          if (tl === "oblique" && idx < toks.length && /^-?(?:\d+(?:\.\d+)?|\.\d+)(?:deg|rad|grad|turn)$/i.test(toks[idx])) {
            const am = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))(deg|rad|grad|turn)$/i.exec(toks[idx]);
            if (!am) return null;
            const av = Number(am[1]), au = am[2].toLowerCase();
            const adeg = au === "deg" ? av : (au === "turn" ? av * 360 : (au === "grad" ? av * 0.9 : av * 180 / Math.PI));
            if (adeg < -90 || adeg > 90) return null;
            styleVal += " " + toks[idx].toLowerCase();
            idx++;
          }
          continue;
        }
        if (tl === "small-caps") {
          if (hasVariant) return null;
          hasVariant = true;
          variantVal = "small-caps";
          idx++;
          continue;
        }
        if (tl === "bold" || tl === "bolder" || tl === "lighter" || (/^(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl) && parseFloat(tl) >= 1 && parseFloat(tl) <= 1000) || (/^(?:calc|min|max|clamp)\(/i.test(tl) && isValidCssValue("font-weight", t))) {
          if (hasWeight) return null;
          hasWeight = true;
          weightVal = /^(?:calc|min|max|clamp)\(/i.test(tl) ? canonicalizeCalcToken(t) : tl;
          idx++;
          continue;
        }
        if (STRETCH_KW.has(tl)) {
          if (hasStretch) return null;
          hasStretch = true;
          stretchVal = tl;
          idx++;
          continue;
        }
        break;
      }

      if ((hasStyle ? 1 : 0) + (hasVariant ? 1 : 0) + (hasWeight ? 1 : 0) + (hasStretch ? 1 : 0) + normalCount > 4) return null;
      if (idx >= toks.length || !isFontSizeTok(toks[idx])) return null;
      const sizeTok = toks[idx++];
      let lhTok = "";
      if (idx < toks.length && toks[idx] === "/") {
        idx++;
        if (idx >= toks.length || !isLineHeightTok(toks[idx])) return null;
        const rawLh = toks[idx++];
        if (rawLh.toLowerCase() !== "normal") lhTok = rawLh;
      }
      if (idx >= toks.length) return null;
      for (let j = idx; j < toks.length; j++) {
        if (toks[j] === "/") return null;
      }
      const famStr = toks.slice(idx).join(" ");
      const famParts = famStr.split(",");
      for (let fp = 0; fp < famParts.length; fp++) {
        const item = famParts[fp].trim();
        if (!item) return null;
        if ((item.startsWith('"') && item.endsWith('"')) || (item.startsWith("'") && item.endsWith("'"))) continue;
        const ft0 = item.split(/\s+/)[0].toLowerCase();
        if (/^\d/.test(ft0) || ft0 === "initial" || ft0 === "inherit" || ft0 === "unset" || ft0 === "revert" || ft0 === "default") return null;
      }
      const out = [];
      if (styleVal) out.push(styleVal);
      if (variantVal) out.push(variantVal);
      if (weightVal) out.push(weightVal);
      if (stretchVal) out.push(stretchVal);
      out.push(/^calc\(/i.test(sizeTok) ? canonicalizeCalcToken(sizeTok) : sizeTok.toLowerCase());
      if (lhTok) {
        out.push("/");
        out.push(/^calc\(/i.test(lhTok) ? canonicalizeCalcToken(lhTok) : lhTok.toLowerCase());
      }
      for (let j = idx; j < toks.length; j++) out.push(toks[j]);
      return out.join(" ");
    }

    function parseGridTemplateShorthand(trimmed) {
      const low = trimmed.toLowerCase();
      if (/(?:^|[^a-z0-9_-])var\(/i.test(low)) return { rows: trimmed, columns: trimmed, areas: trimmed, canonical: trimmed };
      if (low === "none") return { rows: "none", columns: "none", areas: "none", canonical: "none" };
      // Split top-level '/'
      const slashParts = [];
      let cur = "", pd = 0, bd = 0, q = "";
      for (let i = 0; i < trimmed.length; i++) {
        const ch = trimmed[i];
        if (q) { cur += ch; if (ch === "\\" && i + 1 < trimmed.length) cur += trimmed[++i]; else if (ch === q) q = ""; continue; }
        if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
        if (ch === "(") pd++;
        else if (ch === ")" && pd > 0) pd--;
        else if (ch === "[" && pd === 0) bd++;
        else if (ch === "]" && pd === 0 && bd > 0) bd--;
        if (pd === 0 && bd === 0 && ch === "/") { slashParts.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      slashParts.push(cur.trim());
      if (q || pd !== 0 || bd !== 0 || slashParts.length > 2) return null;

      const cleanLineNames = (tok) => {
        const inner = tok.slice(1, -1).trim();
        return inner ? inner.split(/\s+/) : [];
      };
      const tokGrid = (str) => {
        const out = [];
        let c = "", p = 0, b = 0, qt = "";
        for (let i = 0; i < str.length; i++) {
          const ch = str[i];
          if (qt) { c += ch; if (ch === "\\" && i + 1 < str.length) c += str[++i]; else if (ch === qt) { qt = ""; out.push(c); c = ""; } continue; }
          if (ch === '"' || ch === "'") { if (c) { out.push(c); c = ""; } qt = ch; c += ch; continue; }
          if (ch === "(") p++; else if (ch === ")" && p > 0) p--;
          else if (ch === "[" && p === 0) { if (c) { out.push(c); c = ""; } b++; }
          else if (ch === "]" && p === 0 && b > 0) { b--; c += ch; if (b === 0) { out.push(c); c = ""; } continue; }
          if (p === 0 && b === 0 && /\s/.test(ch)) { if (c) { out.push(c); c = ""; } }
          else c += ch;
        }
        if (c) out.push(c);
        return out;
      };
      const isLineTok = (t) => t.startsWith("[") && t.endsWith("]");
      const isStrTok = (t) => (t.startsWith('"') && t.endsWith('"')) || (t.startsWith("'") && t.endsWith("'"));
      const normZero = (t) => (t === "0" || t === "+0" || t === "-0") ? "0px" : (/^calc\(/i.test(t) ? canonicalizeCalcToken(t) : t);
      const hasQuotes = /["']/.test(slashParts[0]);

      if (!hasQuotes) {
        if (slashParts.length !== 2 || !slashParts[0] || !slashParts[1]) return null;
        if (!isValidCssValue("grid-template-rows", slashParts[0])) return null;
        if (!isValidCssValue("grid-template-columns", slashParts[1])) return null;
        const rowsN = normalizeCssSpecifiedValue("grid-template-rows", slashParts[0]);
        const colsN = normalizeCssSpecifiedValue("grid-template-columns", slashParts[1]);
        if (rowsN === "none" && colsN === "none") return { rows: "none", columns: "none", areas: "none", canonical: "none" };
        return { rows: rowsN, columns: colsN, areas: "none", canonical: rowsN + " / " + colsN };
      }

      // Areas form: [ <line-names>? <string> <track-size>? <line-names>? ]+ [ / <explicit-track-list> ]?
      let colsN = "none";
      if (slashParts.length === 2) {
        const colStr = slashParts[1];
        if (!colStr || colStr.toLowerCase() === "none" || /repeat\(/i.test(colStr)) return null;
        if (!isValidCssValue("grid-template-columns", colStr)) return null;
        colsN = normalizeCssSpecifiedValue("grid-template-columns", colStr);
        if (colsN === "0" || colsN === "+0" || colsN === "-0") colsN = "0px";
      }
      const toks = tokGrid(slashParts[0]);
      if (toks.length === 0) return null;
      const areaToks = [];
      const rowOut = [];
      const canonOut = [];
      let ti = 0;
      let prevTrailing = [];
      while (ti < toks.length) {
        let leading = [];
        if (ti < toks.length && isLineTok(toks[ti])) {
          if (!isValidCssValue("grid-template-rows", toks[ti] + " 10px")) return null;
          leading = cleanLineNames(toks[ti]);
          ti++;
        }
        if (ti >= toks.length || !isStrTok(toks[ti])) return null;
        const mergedBefore = prevTrailing.concat(leading);
        prevTrailing = [];
        if (mergedBefore.length > 0) {
          const lnStr = "[" + mergedBefore.join(" ") + "]";
          rowOut.push(lnStr);
          canonOut.push(lnStr);
        }
        const strRaw = toks[ti++];
        const innerArea = strRaw.slice(1, -1).trim();
        if (!innerArea) return null;
        const normArea = '"' + innerArea.split(/\s+/).map((c) => (/^\.+$/.test(c) ? "." : c)).join(" ") + '"';
        areaToks.push(normArea);

        let trackSz = "auto";
        if (ti < toks.length && !isLineTok(toks[ti]) && !isStrTok(toks[ti])) {
          const cand = toks[ti++];
          if (cand.toLowerCase() === "none" || /^repeat\(/i.test(cand)) return null;
          if (!isValidCssValue("grid-template-rows", cand)) return null;
          trackSz = normZero(cand);
        }
        rowOut.push(trackSz);
        canonOut.push(normArea);
        if (trackSz.toLowerCase() !== "auto") canonOut.push(trackSz);

        if (ti < toks.length && isLineTok(toks[ti])) {
          if (!isValidCssValue("grid-template-rows", toks[ti] + " 10px")) return null;
          prevTrailing = cleanLineNames(toks[ti]);
          ti++;
        }
      }
      if (areaToks.length === 0) return null;
      if (prevTrailing.length > 0) {
        const lnStr = "[" + prevTrailing.join(" ") + "]";
        rowOut.push(lnStr);
        canonOut.push(lnStr);
      }
      const areasStr = areaToks.join(" ");
      const rowsStr = rowOut.join(" ");
      const canonStr = canonOut.join(" ") + (colsN !== "none" ? (" / " + colsN) : "");
      return { rows: rowsStr, columns: colsN, areas: areasStr, canonical: canonStr };
    }

    function parseGridShorthand(trimmed) {
      const low = trimmed.toLowerCase();
      if (/(?:^|[^a-z0-9_-])var\(/i.test(low)) {
        return { rows: trimmed, columns: trimmed, areas: trimmed, autoFlow: trimmed, autoRows: trimmed, autoColumns: trimmed, canonical: trimmed };
      }
      if (/\bauto-flow\b/i.test(low)) {
        const slashParts = [];
        let cur = "", pd = 0, bd = 0, q = "";
        for (let i = 0; i < trimmed.length; i++) {
          const ch = trimmed[i];
          if (q) { cur += ch; if (ch === "\\" && i + 1 < trimmed.length) cur += trimmed[++i]; else if (ch === q) q = ""; continue; }
          if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
          if (ch === "(") pd++; else if (ch === ")" && pd > 0) pd--;
          else if (ch === "[" && pd === 0) bd++; else if (ch === "]" && pd === 0 && bd > 0) bd--;
          if (pd === 0 && bd === 0 && ch === "/") { slashParts.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
        slashParts.push(cur.trim());
        if (q || pd !== 0 || bd !== 0 || slashParts.length !== 2 || !slashParts[0] || !slashParts[1]) return null;
        const parseAutoSide = (sideStr) => {
          const toks = splitCssTokens(sideStr);
          let hasAf = false, hasDense = false, idx = 0;
          while (idx < toks.length && idx < 2) {
            const tl = toks[idx].toLowerCase();
            if (tl === "auto-flow" && !hasAf) { hasAf = true; idx++; continue; }
            if (tl === "dense" && !hasDense) { hasDense = true; idx++; continue; }
            break;
          }
          if (!hasAf) return null;
          const rest = toks.slice(idx).join(" ");
          if (rest && !isValidCssValue("grid-auto-rows", rest)) return null;
          const restN = rest ? normalizeCssSpecifiedValue("grid-auto-rows", rest) : "";
          return { dense: hasDense, track: restN };
        };
        const leftAf = /\bauto-flow\b/i.test(slashParts[0]);
        const rightAf = /\bauto-flow\b/i.test(slashParts[1]);
        if (leftAf && rightAf) return null;
        if (leftAf) {
          const af = parseAutoSide(slashParts[0]);
          if (!af || !isValidCssValue("grid-template-columns", slashParts[1])) return null;
          const colsN = normalizeCssSpecifiedValue("grid-template-columns", slashParts[1]);
          const flow = af.dense ? "dense" : "row";
          const autoR = af.track || "auto";
          const canon = "auto-flow" + (af.dense ? " dense" : "") + (af.track ? (" " + af.track) : "") + " / " + colsN;
          return { rows: "none", columns: colsN, areas: "none", autoFlow: flow, autoRows: autoR, autoColumns: "auto", canonical: canon };
        } else {
          const af = parseAutoSide(slashParts[1]);
          if (!af || !isValidCssValue("grid-template-rows", slashParts[0])) return null;
          const rowsN = normalizeCssSpecifiedValue("grid-template-rows", slashParts[0]);
          const flow = af.dense ? "column dense" : "column";
          const autoC = af.track || "auto";
          const canon = rowsN + " / auto-flow" + (af.dense ? " dense" : "") + (af.track ? (" " + af.track) : "");
          return { rows: rowsN, columns: "none", areas: "none", autoFlow: flow, autoRows: "auto", autoColumns: autoC, canonical: canon };
        }
      }
      const gt = parseGridTemplateShorthand(trimmed);
      if (!gt) return null;
      return { rows: gt.rows, columns: gt.columns, areas: gt.areas, autoFlow: "row", autoRows: "auto", autoColumns: "auto", canonical: gt.canonical };
    }

    function isValidEnvCalls(val) {
      const s = String(val || "");
      let i = 0;
      while (i < s.length) {
        const rest = s.slice(i);
        const m = /(?:^|[^a-z0-9_-])env\(/i.exec(rest);
        if (!m) break;
        const openIdx = i + m.index + m[0].length - 1;
        let j = openIdx + 1;
        const stack = ["("];
        let commaIdx = -1;
        let inStr = "";
        while (j < s.length && stack.length > 0) {
          const ch = s[j];
          if (inStr) {
            if (ch === "\\" && j + 1 < s.length) { j += 2; continue; }
            if (ch === inStr) inStr = "";
            j++;
            continue;
          }
          if (ch === "/" && s[j + 1] === "*") {
            const endC = s.indexOf("*/", j + 2);
            if (endC === -1) return false;
            j = endC + 2;
            continue;
          }
          if (ch === '"' || ch === "'") { inStr = ch; j++; continue; }
          if (ch === "(" || ch === "[" || ch === "{") stack.push(ch);
          else if (ch === ")" || ch === "]" || ch === "}") {
            const top = stack.pop();
            if ((ch === ")" && top !== "(") || (ch === "]" && top !== "[") || (ch === "}" && top !== "{")) return false;
          } else if (ch === "," && stack.length === 1 && commaIdx === -1) {
            commaIdx = j;
          }
          j++;
        }
        if (stack.length > 0 || inStr) return false;
        const firstArgRaw = (commaIdx === -1 ? s.slice(openIdx + 1, j - 1) : s.slice(openIdx + 1, commaIdx));
        const firstArg = firstArgRaw.replace(/\/\*[\s\S]*?\*\//g, " ").trim();
        if (!firstArg) return false;
        const toks = firstArg.split(/\s+/);
        if (!/^(?:--|-?[a-z_\\])[a-z0-9_\\-]*$/i.test(toks[0])) return false;
        for (let ti = 1; ti < toks.length; ti++) {
          if (!/^\d+$/.test(toks[ti])) return false;
        }
        if (commaIdx !== -1) {
          const fb = s.slice(commaIdx + 1, j - 1);
          if (/(?:^|[^a-z0-9_-])env\(/i.test(fb) && !isValidEnvCalls(fb)) return false;
        }
        i = j;
      }
      return true;
    }

    const CLIP_PATH_GBOX = new Set(["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box"]);
    const SHAPE_OUTSIDE_GBOX = new Set(["content-box", "padding-box", "border-box", "margin-box"]);

    const isValidCssValue = globalThis.__capsurf_isValidCssValue;
    global.__capsurf_splitCssTokens = splitCssTokens;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_splitCssTokens = splitCssTokens;
    const NUM_NORM_PROPS = new Set(["flex-grow", "flex-shrink", "opacity", "fill-opacity", "stroke-opacity", "stroke-miterlimit", "z-index", "order", "orphans", "widows", "column-count", "font-weight"]);
    const ZERO_PX_PROPS = new Set([
      "margin-top", "margin-right", "margin-bottom", "margin-left", "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
      "padding-top", "padding-right", "padding-bottom", "padding-left", "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
      "top", "right", "bottom", "left", "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
      "width", "height", "min-width", "min-height", "max-width", "max-height", "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
      "row-gap", "column-gap", "grid-row-gap", "grid-column-gap", "border-top-width", "border-right-width", "border-bottom-width", "border-left-width",
      "outline-width", "outline-offset", "column-rule-width", "letter-spacing", "word-spacing", "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
      "perspective", "column-width", "column-height", "flex-basis", "translate", "font-size", "text-underline-offset", "text-decoration-thickness", "baseline-shift", "offset-distance"
    ]);
    const TWO_SIDE_PROPS = new Set([
      "inset-block", "inset-inline", "margin-block", "margin-inline", "padding-block", "padding-inline",
      "overflow", "gap", "grid-gap"
    ]);
    function canonicalizeCalcToken(t) {
      const MATH_TOP_RE = /^(calc|min|max|clamp|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(/i;
      if (MATH_TOP_RE.test(t)) {
        let bal = 0;
        for (let bi = 0; bi < t.length; bi++) {
          if (t[bi] === "(") bal++;
          else if (t[bi] === ")") bal--;
        }
        if (bal > 0) t = t + ")".repeat(bal);
      }
      const topM = /^(calc|min|max|clamp|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(\s*(.+)\s*\)$/i.exec(t);
      if (!topM) return t;
      const topFn = topM[1].toLowerCase();
      const topSrc = topM[2].trim();
      if (!topSrc) return t;

      const UNIT_SCALE = {
        px: ["px", 1], in: ["px", 96], cm: ["px", 96 / 2.54], mm: ["px", 96 / 25.4],
        q: ["px", 96 / 101.6], pt: ["px", 96 / 72], pc: ["px", 16],
        deg: ["deg", 1], rad: ["deg", 180 / Math.PI], grad: ["deg", 0.9], turn: ["deg", 360],
        s: ["s", 1], ms: ["s", 0.001],
        hz: ["hz", 1], khz: ["hz", 1000],
        dppx: ["dppx", 1], x: ["dppx", 1], dpi: ["dppx", 1 / 96], dpcm: ["dppx", 2.54 / 96]
      };

      const addMaps = (a, b, sgn) => {
        const res = new Map(a);
        for (const [u, v] of b.entries()) res.set(u, (res.get(u) || 0) + sgn * v);
        return res;
      };
      const scaleMap = (m, k) => {
        const res = new Map();
        for (const [u, v] of m.entries()) res.set(u, v * k);
        return res;
      };
      const mulMaps = (a, b) => {
        if (a.size === 1 && a.has("")) return scaleMap(b, a.get(""));
        if (b.size === 1 && b.has("")) return scaleMap(a, b.get(""));
        return null;
      };
      const getSingleUnit = (m) => {
        if (!m || m.size !== 1) return null;
        const first = m.entries().next().value;
        return { unit: first[0], val: first[1] };
      };
      const formatNonFinite = (v, unit) => {
        const sym = isNaN(v) ? "NaN" : (v < 0 ? "-infinity" : "infinity");
        return unit ? (sym + " * 1" + unit) : sym;
      };
      const formatLinearMap = (combined, wrapCalc) => {
        const entries = [];
        for (const [u, v] of combined.entries()) {
          if (!isFinite(v)) {
            entries.push({ unit: u, val: v, nonFinite: true });
          } else {
            let r = Number(v.toFixed(6));
            if (Object.is(r, -0)) r = 0;
            if (r !== 0 || combined.size === 1 || u === "%" || u === "px" || u === "deg") entries.push({ unit: u, val: r, nonFinite: false });
          }
        }
        if (entries.length === 0) entries.push({ unit: combined.has("px") ? "px" : "", val: 0, nonFinite: false });
        entries.sort((a, b) => {
          const ra = a.unit === "" ? 0 : (a.unit === "%" ? 1 : 2);
          const rb = b.unit === "" ? 0 : (b.unit === "%" ? 1 : 2);
          if (ra !== rb) return ra - rb;
          return a.unit < b.unit ? -1 : (a.unit > b.unit ? 1 : 0);
        });
        let out = "";
        for (let i = 0; i < entries.length; i++) {
          const e = entries[i];
          if (e.nonFinite) {
            const nf = formatNonFinite(e.val, e.unit);
            if (i === 0) out += nf;
            else if (nf.startsWith("-")) out += " - " + nf.slice(1);
            else out += " + " + nf;
          } else {
            const absMag = String(Math.abs(e.val)) + e.unit;
            if (i === 0) out += (e.val < 0 ? "-" : "") + absMag;
            else out += (e.val < 0 ? " - " : " + ") + absMag;
          }
        }
        return wrapCalc ? ("calc(" + out + ")") : out;
      };

      const parseLinearSrc = (src) => {
        let pos = 0;
        const skipWs = () => { while (pos < src.length && /\s/.test(src[pos])) pos++; };
        const parseExpr = () => {
          let left = parseTerm();
          if (!left) return null;
          while (true) {
            skipWs();
            const op = src[pos];
            if (op !== "+" && op !== "-") break;
            pos++;
            const right = parseTerm();
            if (!right) return null;
            left = addMaps(left, right, op === "-" ? -1 : 1);
          }
          return left;
        };
        const parseTerm = () => {
          let left = parseFactor();
          if (!left) return null;
          while (true) {
            skipWs();
            const op = src[pos];
            if (op !== "*" && op !== "/") break;
            pos++;
            const right = parseFactor();
            if (!right) return null;
            if (op === "*") {
              left = mulMaps(left, right);
              if (!left) return null;
            } else {
              if (right.size !== 1 || !right.has("")) return null;
              const d = right.get("");
              left = scaleMap(left, 1 / d);
            }
          }
          return left;
        };
        const parseFactor = () => {
          skipWs();
          if (pos >= src.length) return null;
          if ((src[pos] === "+" || src[pos] === "-") && !/^[+-]?(?:\d|\.)/.test(src.slice(pos))) {
            const sgn = src[pos++] === "-" ? -1 : 1;
            const inner = parseFactor();
            return inner ? scaleMap(inner, sgn) : null;
          }
          const fnM = /^(calc|min|max|clamp|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\s*\(/i.exec(src.slice(pos));
          if (fnM) {
            const fn = fnM[1].toLowerCase();
            pos += fnM[0].length;
            const args = [];
            while (pos < src.length) {
              const arg = parseExpr();
              if (!arg) return null;
              args.push(arg);
              skipWs();
              if (src[pos] === ",") { pos++; continue; }
              if (src[pos] === ")") { pos++; break; }
              return null;
            }
            if (fn === "calc") return args.length === 1 ? args[0] : null;
            if (fn === "abs") {
              if (args.length !== 1) return null;
              const su = getSingleUnit(args[0]);
              if (!su) return null;
              return new Map([[su.unit, Math.abs(su.val)]]);
            }
            if (fn === "sign") {
              if (args.length !== 1) return null;
              const su = getSingleUnit(args[0]);
              if (!su) return null;
              return new Map([["", isNaN(su.val) ? NaN : (su.val > 0 ? 1 : (su.val < 0 ? -1 : 0))]]);
            }
            if (fn === "sin" || fn === "cos" || fn === "tan") {
              if (args.length !== 1) return null;
              const su = getSingleUnit(args[0]);
              if (!su || (su.unit !== "" && su.unit !== "deg")) return null;
              const rad = su.unit === "deg" ? (su.val * Math.PI / 180) : su.val;
              let r = fn === "sin" ? Math.sin(rad) : (fn === "cos" ? Math.cos(rad) : Math.tan(rad));
              return new Map([["", r]]);
            }
            if (fn === "asin" || fn === "acos" || fn === "atan") {
              if (args.length !== 1) return null;
              const su = getSingleUnit(args[0]);
              if (!su || su.unit !== "") return null;
              const rad = fn === "asin" ? Math.asin(su.val) : (fn === "acos" ? Math.acos(su.val) : Math.atan(su.val));
              return new Map([["deg", rad * 180 / Math.PI]]);
            }
            if (fn === "atan2") {
              if (args.length !== 2) return null;
              const y = getSingleUnit(args[0]);
              const x = getSingleUnit(args[1]);
              if (!y || !x || y.unit !== x.unit) return null;
              return new Map([["deg", Math.atan2(y.val, x.val) * 180 / Math.PI]]);
            }
            if (fn === "pow") {
              if (args.length !== 2) return null;
              const a = getSingleUnit(args[0]);
              const b = getSingleUnit(args[1]);
              if (!a || !b || a.unit !== "" || b.unit !== "") return null;
              return new Map([["", Math.pow(a.val, b.val)]]);
            }
            if (fn === "sqrt" || fn === "exp") {
              if (args.length !== 1) return null;
              const su = getSingleUnit(args[0]);
              if (!su || su.unit !== "") return null;
              return new Map([["", fn === "sqrt" ? Math.sqrt(su.val) : Math.exp(su.val)]]);
            }
            if (fn === "log") {
              if (args.length < 1 || args.length > 2) return null;
              const a = getSingleUnit(args[0]);
              if (!a || a.unit !== "") return null;
              if (args.length === 1) return new Map([["", Math.log(a.val)]]);
              const b = getSingleUnit(args[1]);
              if (!b || b.unit !== "") return null;
              return new Map([["", Math.log(a.val) / Math.log(b.val)]]);
            }
            if (fn === "hypot") {
              if (args.length === 0) return null;
              const first = getSingleUnit(args[0]);
              if (!first) return null;
              const vals = [first.val];
              for (let ai = 1; ai < args.length; ai++) {
                const s = getSingleUnit(args[ai]);
                if (!s || s.unit !== first.unit) return null;
                vals.push(s.val);
              }
              return new Map([[first.unit, Math.hypot.apply(null, vals)]]);
            }
            if (fn === "min" || fn === "max" || fn === "clamp") {
              if (args.length === 0) return null;
              if (fn === "clamp" && args.length !== 3) return null;
              const first = getSingleUnit(args[0]);
              if (!first) return null;
              const vals = [first.val];
              for (let ai = 1; ai < args.length; ai++) {
                const s = getSingleUnit(args[ai]);
                if (!s || s.unit !== first.unit) return null;
                vals.push(s.val);
              }
              let r = null;
              if (fn === "min") r = Math.min.apply(null, vals);
              else if (fn === "max") r = Math.max.apply(null, vals);
              else r = Math.max(vals[0], Math.min(vals[1], vals[2]));
              return new Map([[first.unit, r]]);
            }
            return null;
          }
          if (src[pos] === "(") {
            pos++;
            const inner = parseExpr();
            skipWs();
            if (src[pos] !== ")") return null;
            pos++;
            return inner;
          }
          const cm = /^(pi|e|infinity|nan)(?![a-z0-9_-])/i.exec(src.slice(pos));
          if (cm) {
            pos += cm[0].length;
            const k = cm[1].toLowerCase();
            const cv = k === "pi" ? Math.PI : (k === "e" ? Math.E : (k === "infinity" ? Infinity : NaN));
            return new Map([["", cv]]);
          }
          const nm = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)([a-z%]*)/i.exec(src.slice(pos));
          if (!nm) return null;
          pos += nm[0].length;
          const val = Number(nm[1]);
          let unit = (nm[2] || "").toLowerCase();
          let scaled = val;
          if (Object.prototype.hasOwnProperty.call(UNIT_SCALE, unit)) {
            const info = UNIT_SCALE[unit];
            unit = info[0];
            scaled = val * info[1];
          }
          const res = new Map();
          res.set(unit, scaled);
          return res;
        };
        const combined = parseExpr();
        skipWs();
        if (!combined || pos !== src.length) return null;
        return combined;
      };

      if (topFn !== "min" && topFn !== "max" && topFn !== "clamp") {
        const combined = topFn === "calc" ? parseLinearSrc(topSrc) : parseLinearSrc(t);
        if (!combined) {
          if (topFn === "calc" && topSrc[0] === "(") {
            let d = 0, i = 0;
            for (; i < topSrc.length; i++) {
              if (topSrc[i] === "(") d++;
              else if (topSrc[i] === ")") { d--; if (d === 0) break; }
            }
            if (d === 0 && i < topSrc.length - 1) {
              const leftExpr = topSrc.slice(0, i + 1);
              const rightRest = topSrc.slice(i + 1).trim();
              const rm = /^\*\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)$/i.exec(rightRest);
              if (rm) {
                return "calc(" + Number(rm[1]) + " * " + leftExpr + ")";
              }
            }
          }
          return t;
        }
        return formatLinearMap(combined, true);
      }

      // min(), max(), clamp(): try full simplification to a single calc(...) first
      const args = splitTopLevelComma(topSrc);
      if (args.length === 0 || (topFn === "clamp" && args.length !== 3)) return t;
      const parsedArgs = [];
      let allSameSingle = true;
      let commonUnit = null;
      for (let ai = 0; ai < args.length; ai++) {
        const pm = parseLinearSrc(args[ai].trim());
        parsedArgs.push(pm);
        const su = getSingleUnit(pm);
        if (!su) {
          allSameSingle = false;
        } else if (commonUnit === null) {
          commonUnit = su.unit;
        } else if (su.unit !== commonUnit) {
          allSameSingle = false;
        }
      }
      if (allSameSingle && commonUnit !== null) {
        const vals = parsedArgs.map((pm) => getSingleUnit(pm).val);
        let r = null;
        if (topFn === "min") r = Math.min.apply(null, vals);
        else if (topFn === "max") r = Math.max.apply(null, vals);
        else r = Math.max(vals[0], Math.min(vals[1], vals[2]));
        if (r !== null) {
          const resMap = new Map([[commonUnit, r]]);
          return formatLinearMap(resMap, true);
        }
      }
      // Partial simplification for each argument in min/max/clamp
      const normArgs = args.map((a, idx) => {
        const tr = a.trim();
        const pm = parsedArgs[idx];
        if (pm) return formatLinearMap(pm, false);
        if (/^(?:calc|min|max|clamp)\(/i.test(tr)) {
          const sub = canonicalizeCalcToken(tr);
          if (/^calc\((.+)\)$/i.test(sub)) return sub.slice(5, -1).trim();
          return sub;
        }
        return tr;
      });
      return topFn + "(" + normArgs.join(", ") + ")";
    }

    // canonicalizeDisplayValue, normalizeCssSpecifiedValue, expandCssShorthand sunk to src/js/impl/cssom_norm_impl.cp
    const SHORTHAND_EXPAND_LONGHANDS = {
      "border-radius": ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"],
      "border-top-radius": ["border-top-left-radius", "border-top-right-radius"],
      "border-bottom-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
      "border-left-radius": ["border-top-left-radius", "border-bottom-left-radius"],
      "border-right-radius": ["border-top-right-radius", "border-bottom-right-radius"],
      "border-block-start-radius": ["border-top-left-radius", "border-top-right-radius"],
      "border-block-end-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
      "border-inline-start-radius": ["border-top-left-radius", "border-bottom-left-radius"],
      "border-inline-end-radius": ["border-top-right-radius", "border-bottom-right-radius"],
      "border-color": ["border-top-color", "border-right-color", "border-bottom-color", "border-left-color"],
      "border-style": ["border-top-style", "border-right-style", "border-bottom-style", "border-left-style"],
      "border-width": ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"],
      "border": [
        "border-top-width", "border-top-style", "border-top-color",
        "border-right-width", "border-right-style", "border-right-color",
        "border-bottom-width", "border-bottom-style", "border-bottom-color",
        "border-left-width", "border-left-style", "border-left-color",
        "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat"
      ],
      "border-top": ["border-top-width", "border-top-style", "border-top-color"],
      "border-right": ["border-right-width", "border-right-style", "border-right-color"],
      "border-bottom": ["border-bottom-width", "border-bottom-style", "border-bottom-color"],
      "border-left": ["border-left-width", "border-left-style", "border-left-color"],
      "offset": ["offset-position", "offset-path", "offset-distance", "offset-rotate", "offset-anchor"],
      "position-try": ["position-try-order", "position-try-fallbacks"],
      "border-image": ["border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat"],
      "text-decoration": ["text-decoration-line", "text-decoration-style", "text-decoration-thickness", "text-decoration-color"],
      "list-style": ["list-style-position", "list-style-image", "list-style-type"],
      "place-content": ["align-content", "justify-content"],
      "place-items": ["align-items", "justify-items"],
      "place-self": ["align-self", "justify-self"],
      "flex-flow": ["flex-direction", "flex-wrap"],
      flex: ["flex-grow", "flex-shrink", "flex-basis"],
      "text-emphasis": ["text-emphasis-style", "text-emphasis-color"],
      "text-wrap": ["text-wrap-mode", "text-wrap-style"],
      "white-space": ["white-space-collapse", "text-wrap-mode"],
      "text-spacing": ["text-spacing-trim", "text-autospace"],
      animation: ["animation-duration", "animation-timing-function", "animation-delay", "animation-iteration-count", "animation-direction", "animation-fill-mode", "animation-play-state", "animation-name", "animation-timeline", "animation-range-start", "animation-range-end"],
      "animation-range": ["animation-range-start", "animation-range-end"],
      transition: ["transition-property", "transition-duration", "transition-timing-function", "transition-delay", "transition-behavior"],
      outline: ["outline-color", "outline-style", "outline-width"],
      "column-rule": ["column-rule-width", "column-rule-style", "column-rule-color"],
      "row-rule": ["row-rule-width", "row-rule-style", "row-rule-color"],
      "rule": ["rule-width", "rule-style", "rule-color"],
      columns: ["column-width", "column-count", "column-height", "column-wrap"],
      overflow: ["overflow-x", "overflow-y"],
      gap: ["row-gap", "column-gap"],
      "grid-gap": ["row-gap", "column-gap"],
      "contain-intrinsic-size": ["contain-intrinsic-width", "contain-intrinsic-height"],
      container: ["container-name", "container-type"],
      "scroll-margin": ["scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left"],
      "scroll-margin-block": ["scroll-margin-block-start", "scroll-margin-block-end"],
      "scroll-margin-inline": ["scroll-margin-inline-start", "scroll-margin-inline-end"],
      "scroll-padding": ["scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left"],
      "scroll-padding-block": ["scroll-padding-block-start", "scroll-padding-block-end"],
      "scroll-padding-inline": ["scroll-padding-inline-start", "scroll-padding-inline-end"],
      inset: ["top", "right", "bottom", "left"],
      margin: ["margin-top", "margin-right", "margin-bottom", "margin-left"],
      padding: ["padding-top", "padding-right", "padding-bottom", "padding-left"],
      "inset-block": ["inset-block-start", "inset-block-end"],
      "inset-inline": ["inset-inline-start", "inset-inline-end"],
      "margin-block": ["margin-block-start", "margin-block-end"],
      "margin-inline": ["margin-inline-start", "margin-inline-end"],
      "padding-block": ["padding-block-start", "padding-block-end"],
      "padding-inline": ["padding-inline-start", "padding-inline-end"],
      "border-block-width": ["border-block-start-width", "border-block-end-width"],
      "border-block-style": ["border-block-start-style", "border-block-end-style"],
      "border-block-color": ["border-block-start-color", "border-block-end-color"],
      "border-inline-width": ["border-inline-start-width", "border-inline-end-width"],
      "border-inline-style": ["border-inline-start-style", "border-inline-end-style"],
      "border-inline-color": ["border-inline-start-color", "border-inline-end-color"],
      "border-block-start": ["border-block-start-width", "border-block-start-style", "border-block-start-color"],
      "border-block-end": ["border-block-end-width", "border-block-end-style", "border-block-end-color"],
      "border-inline-start": ["border-inline-start-width", "border-inline-start-style", "border-inline-start-color"],
      "border-inline-end": ["border-inline-end-width", "border-inline-end-style", "border-inline-end-color"],
      "border-block": ["border-block-start-width", "border-block-start-style", "border-block-start-color", "border-block-end-width", "border-block-end-style", "border-block-end-color"],
      "border-inline": ["border-inline-start-width", "border-inline-start-style", "border-inline-start-color", "border-inline-end-width", "border-inline-end-style", "border-inline-end-color"],
      "grid-row": ["grid-row-start", "grid-row-end"],
      "grid-column": ["grid-column-start", "grid-column-end"],
      "grid-area": ["grid-row-start", "grid-column-start", "grid-row-end", "grid-column-end"],
      "grid-template": ["grid-template-rows", "grid-template-columns", "grid-template-areas"],
      "grid": ["grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-auto-flow", "grid-auto-rows", "grid-auto-columns"],
      "overscroll-behavior": ["overscroll-behavior-x", "overscroll-behavior-y"],
      "font-variant": ["font-variant-ligatures", "font-variant-caps", "font-variant-alternates", "font-variant-numeric", "font-variant-east-asian", "font-variant-position", "font-variant-emoji"],
      "font": ["font-style", "font-variant-caps", "font-weight", "font-stretch", "font-size", "line-height", "font-family"],
      background: ["background-image", "background-position", "background-size", "background-repeat", "background-attachment", "background-origin", "background-clip", "background-color"],
      mask: ["mask-image", "mask-position", "mask-size", "mask-repeat", "mask-origin", "mask-clip", "mask-composite", "mask-mode", "mask-border-source", "mask-border-slice", "mask-border-width", "mask-border-outset", "mask-border-repeat"]
    };
    global.__capsurf_shorthandLonghands = SHORTHAND_EXPAND_LONGHANDS;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_shorthandLonghands = SHORTHAND_EXPAND_LONGHANDS;
    const ALL_SKIP_PROPS = new Set(["all", "direction", "unicode-bidi", "word-wrap", "grid-row-gap", "grid-column-gap", "grid-gap", "css-float", "cssfloat"]);
    const ALL_EXPAND_LONGHANDS = [];
    for (const _p of STANDARD_CSS_PROPERTIES) {
      if (ALL_SKIP_PROPS.has(_p) || _p.startsWith("-")) continue;
      if (Object.prototype.hasOwnProperty.call(SHORTHAND_EXPAND_LONGHANDS, _p)) continue;
      ALL_EXPAND_LONGHANDS.push(_p);
    }
    global.__capsurf_allExpandLonghands = ALL_EXPAND_LONGHANDS;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_allExpandLonghands = ALL_EXPAND_LONGHANDS;

    // serializeExpandedShorthand sunk to src/js/impl/cssom_norm_impl.cp
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_serializeShorthand === "function") {
      globalThis.__capsurf_serializeShorthandMap = (sh, obj) => globalThis.__capsurf_serializeShorthand(sh, (k) => obj[k]);
    }

    function declSupported(name, value) {
      if (!name || typeof name !== "string") return false;
      if (name.startsWith("--")) return name.length > 2 && typeof value === "string" && value.trim() !== "";
      if (name !== name.trim()) return false;
      const lower = name.toLowerCase();
      const kebab = STANDARD_CSS_PROPERTIES.has(lower) ? lower : cssPropCamelToKebab(name);
      if (!isCssPropertySupported(kebab)) return false;
      return isValidCssValue(kebab, value);
    }

    function selectorSupported(selector) {
      if (typeof selector !== "string") return false;
      if (/::slotted\([\s\S]*\)\s*:(?:is|where)\(/i.test(selector)) return false;
      if (/::part\([^)]*\)\s*:(?:is|where)\([^)]*:(?:empty|first-child|first-of-type|last-child|last-of-type|nth-|only-|host|has|scope|left|right|first)\b/i.test(selector)) return false;
      // selector() in @supports takes a single <complex-selector>, not a selector list with top-level commas
      {
        let pDepth = 0, bDepth = 0, q = null;
        for (let i = 0; i < selector.length; i++) {
          const ch = selector[i];
          if (q) { if (ch === "\\") i++; else if (ch === q) q = null; continue; }
          if (ch === '"' || ch === "'") q = ch;
          else if (ch === "(") pDepth++;
          else if (ch === ")") pDepth = Math.max(0, pDepth - 1);
          else if (ch === "[") bDepth++;
          else if (ch === "]") bDepth = Math.max(0, bDepth - 1);
          else if (ch === "," && pDepth === 0 && bDepth === 0) return false;
        }
      }
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_canonicalizeSelector === "function") {
        return globalThis.__capsurf_canonicalizeSelector(selector, false) !== null;
      }
      return selector.trim().length > 0;
    }

    function matchParen(text, openParenIndex) {
      let depth = 0;
      let quote = null;
      for (let index = openParenIndex; index < text.length; index++) {
        const character = text[index];
        if (quote) {
          if (character === "\\") index++;
          else if (character === quote) quote = null;
          continue;
        }
        if (character === '"' || character === "'") quote = character;
        else if (character === "(") depth++;
        else if (character === ")") {
          depth--;
          if (depth === 0) return index + 1;
        }
      }
      return -1;
    }

    function evalCondition(condition) {
      let cursor = 0;
      const skipWhitespace = () => {
        while (cursor < condition.length && /\s/.test(condition[cursor])) cursor++;
      };

      const parseInParens = () => {
        skipWhitespace();
        const remainingCondition = condition.slice(cursor);
        const functionMatch = /^([a-zA-Z][a-zA-Z0-9-]*)\(/.exec(remainingCondition);
        if (functionMatch) {
          const openParenIndex = cursor + functionMatch[1].length;
          const endIndex = matchParen(condition, openParenIndex);
          if (endIndex < 0) return null;
          const innerCondition = condition.slice(openParenIndex + 1, endIndex - 1);
          cursor = endIndex;
          if (functionMatch[1].toLowerCase() === "selector") {
            return selectorSupported(innerCondition);
          }
          return "unknown";
        }
        if (condition[cursor] !== "(") return null;
        const endIndex = matchParen(condition, cursor);
        if (endIndex < 0) return null;
        const innerCondition = condition.slice(cursor + 1, endIndex - 1);
        cursor = endIndex;
        const nested = evalCondition(innerCondition);
        if (nested !== null) return nested;
        const colon = innerCondition.indexOf(":");
        if (colon > 0) {
          const name = innerCondition.slice(0, colon).trim();
          if (/^-{0,2}[a-zA-Z_][a-zA-Z0-9_-]*$/.test(name)) {
            return declSupported(name, innerCondition.slice(colon + 1).trim());
          }
        }
        return "unknown";
      };

      skipWhitespace();
      if (/^not(?![a-zA-Z0-9_-])/i.test(condition.slice(cursor))) {
        cursor += 3;
        const conditionValue = parseInParens();
        if (conditionValue === null) return null;
        skipWhitespace();
        if (cursor < condition.length) return null;
        return conditionValue === "unknown" ? "unknown" : !conditionValue;
      }

      let result = parseInParens();
      if (result === null) return null;
      skipWhitespace();
      let combinator = null;
      while (cursor < condition.length) {
        const keywordMatch = /^(and|or)(?![a-zA-Z0-9_-])/i.exec(condition.slice(cursor));
        if (!keywordMatch) return null;
        const keyword = keywordMatch[1].toLowerCase();
        if (combinator && keyword !== combinator) return null;
        combinator = keyword;
        cursor += keyword.length;
        const conditionValue = parseInParens();
        if (conditionValue === null) return null;
        if (keyword === "and") {
          if (result === false || conditionValue === false) result = false;
          else if (result === "unknown" || conditionValue === "unknown") result = "unknown";
        } else {
          if (result === true || conditionValue === true) result = true;
          else if (result === "unknown" || conditionValue === "unknown") result = "unknown";
        }
        skipWhitespace();
      }
      return result;
    }

    function normalizeUrlModifiersStr(restRaw) {
      if (!restRaw) return "";
      const mods = [];
      let i = 0;
      const n = restRaw.length;
      while (i < n) {
        while (i < n && /\s/.test(restRaw[i])) i++;
        if (i >= n) break;
        const start = i;
        let depth = 0;
        let q = "";
        while (i < n) {
          const ch = restRaw[i];
          if (q) {
            if (ch === "\\" && i + 1 < n) { i += 2; continue; }
            if (ch === q) q = "";
            i++;
            continue;
          }
          if (ch === '"' || ch === "'") { q = ch; i++; continue; }
          if (ch === "(") { depth++; i++; continue; }
          if (ch === ")") {
            if (depth > 0) depth--;
            i++;
            if (depth === 0) break;
            continue;
          }
          if (depth === 0 && /\s/.test(ch)) break;
          i++;
        }
        let tok = restRaw.slice(start, i).trim();
        if (!tok) continue;
        // Normalize single-quoted string inside integrity('...') to double quotes
        tok = tok.replace(/^(integrity\(\s*)'([^']*)'(\s*\))$/i, function (_, a, s, b) {
          return a.toLowerCase() + '"' + s + '"' + b;
        });
        const low = tok.toLowerCase();
        let order = 3;
        if (low.startsWith("cross-origin(")) { order = 0; tok = low; }
        else if (low.startsWith("integrity(")) { order = 1; }
        else if (low.startsWith("referrer-policy(")) { order = 2; tok = low; }
        mods.push({ order: order, idx: mods.length, tok: tok });
      }
      mods.sort(function (a, b) { return a.order !== b.order ? a.order - b.order : a.idx - b.idx; });
      return mods.map(function (m) { return m.tok; }).join(" ");
    }

    function normalizeCssUrlCalls(input, urlTransform) {
      const str = String(input);
      if (!/url\(/i.test(str)) return str;
      let out = "";
      let i = 0;
      const n = str.length;
      let outerQ = "";
      while (i < n) {
        const ch = str[i];
        if (outerQ) {
          out += ch;
          if (ch === "\\" && i + 1 < n) {
            out += str[i + 1];
            i += 2;
            continue;
          }
          if (ch === outerQ) outerQ = "";
          i++;
          continue;
        }
        if (ch === '"' || ch === "'") {
          outerQ = ch;
          out += ch;
          i++;
          continue;
        }
        if ((ch === "u" || ch === "U") && str.slice(i, i + 4).toLowerCase() === "url(") {
          const prev = i > 0 ? str[i - 1] : "";
          if (!prev || !/[a-zA-Z0-9_-]/.test(prev)) {
            let j = i + 4;
            while (j < n && /\s/.test(str[j])) j++;
            let rawUrl = "";
            if (j < n && (str[j] === '"' || str[j] === "'")) {
              const uq = str[j++];
              const uStart = j;
              while (j < n) {
                if (str[j] === "\\" && j + 1 < n) { j += 2; continue; }
                if (str[j] === uq) break;
                j++;
              }
              rawUrl = str.slice(uStart, j);
              if (j < n && str[j] === uq) j++;
            } else {
              const uStart = j;
              while (j < n && !/[\s)]/.test(str[j])) j++;
              rawUrl = str.slice(uStart, j);
            }
            const restStart = j;
            let depth = 1;
            let rq = "";
            while (j < n && depth > 0) {
              const rc = str[j];
              if (rq) {
                if (rc === "\\" && j + 1 < n) { j += 2; continue; }
                if (rc === rq) rq = "";
                j++;
                continue;
              }
              if (rc === '"' || rc === "'") { rq = rc; j++; continue; }
              if (rc === "(") depth++;
              else if (rc === ")") {
                depth--;
                if (depth === 0) break;
              }
              j++;
            }
            const restRaw = str.slice(restStart, j).trim();
            if (j < n && str[j] === ")") j++;
            const finalUrl = typeof urlTransform === "function" ? urlTransform(rawUrl) : rawUrl;
            const normRest = restRaw ? normalizeUrlModifiersStr(restRaw) : "";
            out += 'url("' + finalUrl + '"' + (normRest ? " " + normRest : "") + ")";
            i = j;
            continue;
          }
        }
        out += ch;
        i++;
      }
      return out;
    }
    global.__capsurf_normalizeCssUrlCalls = normalizeCssUrlCalls;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_normalizeCssUrlCalls = normalizeCssUrlCalls;

    function serializeCssValue(val) {
      const out = normalizeCssUrlCalls(String(val));
      const nm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)([a-z%]*)$/i.exec(out.trim());
      if (nm) {
        const n = Number(nm[1]);
        if (isFinite(n)) return (n === 0 ? (nm[1].startsWith("-") ? "-0" : "0") : String(n)) + nm[2].toLowerCase();
      }
      return out;
    }

    function splitCssDeclarations(block) {
      const parts = [];
      let depth = 0;
      let braceDepth = 0;
      let inAtBlock = false;
      let inQuote = null;
      let start = 0;
      for (let i = 0; i < block.length; i++) {
        const c = block[i];
        if (inQuote) {
          if (c === inQuote && block[i - 1] !== "\\") {
            inQuote = null;
          }
        } else if (c === '"' || c === "'") {
          inQuote = c;
        } else if (c === "(") {
          depth++;
        } else if (c === ")") {
          depth = Math.max(0, depth - 1);
        } else if (c === "{" && depth === 0) {
          if (braceDepth === 0 && block.slice(start, i).trimStart().startsWith("@")) {
            inAtBlock = true;
          }
          braceDepth++;
        } else if (c === "}" && depth === 0 && braceDepth > 0) {
          braceDepth--;
          if (inAtBlock && braceDepth === 0) {
            inAtBlock = false;
            start = i + 1;
          }
        } else if (c === ";" && depth === 0 && braceDepth === 0) {
          parts.push(block.slice(start, i));
          start = i + 1;
        }
      }
      if (start < block.length) {
        parts.push(block.slice(start));
      }
      return parts;
    }

    // =========================================================================
    // 2. CSS Namespace & CSS.supports
    // =========================================================================

    const CSS = {
      escape(ident) {
        const s = String(ident).replace(/\0/g, "\uFFFD");
        if (s === "-") return "\\-";
        return s.replace(/[\x01-\x1f\x7f]/g, (c) => "\\" + c.charCodeAt(0).toString(16) + " ").replace(/[^\x80-\uFFFFa-zA-Z0-9_-]/g, (c) => (c === "\\" || c === " ") ? c : "\\" + c).replace(/^-?[0-9]/, (m) => (m.length === 2 ? "-\\3" + m[1] + " " : "\\3" + m[0] + " "));
      },
      supports(propertyOrCondition, value) {
        if (typeof propertyOrCondition === "string" && typeof value === "string") {
          return declSupported(propertyOrCondition, value);
        }
        if (typeof propertyOrCondition === "string") {
          const conditionResult = evalCondition(propertyOrCondition);
          if (conditionResult !== null) return conditionResult === true;
          const colon = propertyOrCondition.indexOf(":");
          if (colon > 0) {
            return declSupported(
              propertyOrCondition.slice(0, colon).trim(),
              propertyOrCondition.slice(colon + 1).trim()
            );
          }
        }
        return false;
      }
    };

    const _registeredProperties = (typeof globalThis !== "undefined" && globalThis.__capsurf_registeredProperties instanceof Map)
      ? globalThis.__capsurf_registeredProperties
      : new Map();
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_registeredProperties = _registeredProperties;
    }

    const _atProperties = (typeof globalThis !== "undefined" && globalThis.__capsurf_atProperties instanceof Map)
      ? globalThis.__capsurf_atProperties
      : new Map();
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_atProperties = _atProperties;
    }

    const _PROP_DATA_TYPES = new Set([
      "<length>", "<number>", "<percentage>", "<length-percentage>", "<color>",
      "<image>", "<url>", "<integer>", "<angle>", "<time>", "<resolution>",
      "<transform-function>", "<transform-list>", "<custom-ident>", "<string>"
    ]);
    const _CSS_WIDE_KW_SET = new Set(["initial", "inherit", "unset", "revert", "revert-layer"]);

    function parsePropertySyntax(syntaxStr) {
      if (typeof syntaxStr !== "string") return null;
      const s = syntaxStr.trim();
      if (!s) return null;
      if (s === "*") return { universal: true, components: [] };
      const parts = s.split("|");
      const components = [];
      for (let i = 0; i < parts.length; i++) {
        let comp = parts[i].trim();
        if (!comp) return null;
        let mult = "";
        if (comp.endsWith("+") || comp.endsWith("#")) {
          mult = comp[comp.length - 1];
          comp = comp.slice(0, -1);
        }
        if (!comp || comp === "*") return null;
        if (comp.startsWith("<") && comp.endsWith(">")) {
          if (!_PROP_DATA_TYPES.has(comp)) return null;
          if (comp === "<transform-list>" && mult) return null;
          components.push({ kind: "type", name: comp, mult: mult });
        } else {
          const cssIdentEscRe = /^(?:--|-?(?:[a-zA-Z_\u0080-\uFFFF]|\\(?:[0-9a-fA-F]{1,6}\s?|[^\r\n\f])))(?:[a-zA-Z0-9_\-\u0080-\uFFFF]|\\(?:[0-9a-fA-F]{1,6}\s?|[^\r\n\f]))*$/;
          const unescComp = comp.replace(/\\([0-9a-fA-F]{1,6})\s?|\\([\s\S])/g, (_, hex, ch) => {
            if (hex) {
              const cp = parseInt(hex, 16);
              return (cp > 0 && cp <= 0x10ffff) ? String.fromCodePoint(cp) : "\uFFFD";
            }
            return ch;
          });
          if (cssIdentEscRe.test(comp) && unescComp.length > 0 && !_CSS_WIDE_KW_SET.has(unescComp.toLowerCase()) && unescComp.toLowerCase() !== "default") {
            components.push({ kind: "ident", name: unescComp, mult: mult });
          } else {
            return null;
          }
        }
      }
      return { universal: false, components: components };
    }

    function isComputationallyIndependentValue(valStr) {
      const s = String(valStr || "");
      if (/(?:^|[^a-zA-Z0-9_-])(?:var|env)\s*\(/i.test(s)) return false;
      if (/\bcurrentcolor\b/i.test(s)) return false;
      if (/\d(?:\.\d+)?(?:e[+-]?\d+)?(?:em|ex|cap|ch|ic|rem|lh|rlh|cqw|cqh|cqi|cqb|cqmin|cqmax)\b/i.test(s)) return false;
      return true;
    }

    function matchSingleSyntaxComponent(comp, tok) {
      const t = String(tok || "").trim();
      if (!t) return false;
      if (comp.kind === "ident") {
        const unescTok = t.replace(/\\([0-9a-fA-F]{1,6})\s?|\\([\s\S])/g, (_, hex, ch) => {
          if (hex) {
            const cp = parseInt(hex, 16);
            return (cp > 0 && cp <= 0x10ffff) ? String.fromCodePoint(cp) : "\uFFFD";
          }
          return ch;
        });
        return unescTok === comp.name;
      }
      const ty = comp.name;
      if (ty === "<length>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?(?:px|cm|mm|q|in|pt|pc|em|rem|ex|ch|cap|ic|lh|rlh|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax)$/i.test(t) || t === "0" || (/^(?:calc|min|max|clamp)\(/i.test(t) && !/%/.test(t) && _isValidCalcSyntax(t));
      if (ty === "<percentage>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?%$/i.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<length-percentage>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?(?:%|px|cm|mm|q|in|pt|pc|em|rem|ex|ch|cap|ic|lh|rlh|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax)$/i.test(t) || t === "0" || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<number>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<integer>") return /^[+-]?\d+$/.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<color>") return isValidCssValue("color", t);
      if (ty === "<angle>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?(?:deg|grad|rad|turn)$/i.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<time>") return /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?(?:s|ms)$/i.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<resolution>") return /^[+]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?(?:dpi|dpcm|dppx|x)$/i.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && _isValidCalcSyntax(t));
      if (ty === "<custom-ident>") {
        const cssIdentEscRe = /^(?:--|-?(?:[a-zA-Z_\u0080-\uFFFF]|\\(?:[0-9a-fA-F]{1,6}\s?|[^\r\n\f])))(?:[a-zA-Z0-9_\-\u0080-\uFFFF]|\\(?:[0-9a-fA-F]{1,6}\s?|[^\r\n\f]))*$/;
        return cssIdentEscRe.test(t) && !_CSS_WIDE_KW_SET.has(t.toLowerCase()) && t.toLowerCase() !== "default";
      }
      if (ty === "<url>") return /^url\(/i.test(t);
      if (ty === "<image>") return /^(?:url|light-dark|image-set|-webkit-image-set|cross-fade|element|paint|(?:repeating-)?(?:linear|radial|conic)-gradient)\(/i.test(t);
      if (ty === "<string>") return /^"(?:[^"\\\n\r\f]|\\[\s\S])*(?:"|$)|^'(?:[^'\\\n\r\f]|\\[\s\S])*(?:'|$)/.test(t);
      if (ty === "<transform-function>" || ty === "<transform-list>") return isValidCssValue("transform", t);
      return false;
    }

    function isValidDeclarationValue(valStr) {
      const s = String(valStr || "");
      const stack = [];
      for (let i = 0; i < s.length; i++) {
        const ch = s[i];
        if (ch === "/" && s[i + 1] === "*") {
          const end = s.indexOf("*/", i + 2);
          if (end === -1) return true;
          i = end + 1;
          continue;
        }
        if (ch === '"' || ch === "'") {
          const q = ch;
          i++;
          while (i < s.length) {
            const c = s[i];
            if (c === "\\") { i++; if (s[i] === "\r" && s[i + 1] === "\n") i++; }
            else if (c === "\n" || c === "\r" || c === "\f") return false;
            else if (c === q) break;
            i++;
          }
          continue;
        }
        if (ch === "(" || ch === "[" || ch === "{") {
          if (ch === "(" && i >= 3 && s.slice(i - 3, i).toLowerCase() === "url" &&
              (i === 3 || !/[a-zA-Z0-9_-\u0080-\uFFFF]/.test(s[i - 4]))) {
            let j = i + 1;
            while (j < s.length && (s[j] === " " || s[j] === "\t" || s[j] === "\n" || s[j] === "\r" || s[j] === "\f")) j++;
            if (j < s.length && s[j] !== '"' && s[j] !== "'") {
              let sawWsAfterNonWs = false;
              let sawNonWs = false;
              while (j < s.length) {
                const uc = s[j];
                const code = s.charCodeAt(j);
                if (uc === ")") break;
                if (uc === '"' || uc === "'" || uc === "(" || code <= 0x08 || code === 0x0b || (code >= 0x0e && code <= 0x1f) || code === 0x7f) {
                  return false;
                }
                if (uc === " " || uc === "\t" || uc === "\n" || uc === "\r" || uc === "\f") {
                  if (sawNonWs) sawWsAfterNonWs = true;
                } else {
                  if (sawWsAfterNonWs) return false;
                  sawNonWs = true;
                  if (uc === "\\") {
                    if (j + 1 >= s.length || s[j + 1] === "\n" || s[j + 1] === "\r" || s[j + 1] === "\f") return false;
                    j++;
                  }
                }
                j++;
              }
              i = j;
              continue;
            }
          }
          stack.push(ch === "(" ? ")" : (ch === "[" ? "]" : "}"));
        } else if (ch === ")" || ch === "]" || ch === "}") {
          if (stack.length === 0 || stack[stack.length - 1] !== ch) return false;
          stack.pop();
        } else if ((ch === ";" || ch === "!") && stack.length === 0) {
          return false;
        }
      }
      return true;
    }

    function isValidRegisteredPropertyValue(syntaxStr, valStr, requireIndependent) {
      const parsed = parsePropertySyntax(syntaxStr);
      if (!parsed) return false;
      let raw = String(valStr == null ? "" : valStr).trim();
      if (parsed.universal) {
        if (typeof valStr === "string" && valStr.length > 0 && !_CSS_WIDE_KW_SET.has(raw.toLowerCase())) {
          if (!isValidDeclarationValue(valStr)) return false;
          return !requireIndependent || isComputationallyIndependentValue(valStr);
        }
        return false;
      }
      raw = raw.replace(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\/\*[\s\S]*?\*\//g, (m) => (m[0] === "/" ? " " : m)).trim();
      if (!raw) return false;
      if (_CSS_WIDE_KW_SET.has(raw.toLowerCase())) return false;
      if (requireIndependent && !isComputationallyIndependentValue(raw)) return false;
      for (let i = 0; i < parsed.components.length; i++) {
        const comp = parsed.components[i];
        if (!comp.mult) {
          if (comp.name === "<transform-list>") {
            if (matchSingleSyntaxComponent(comp, raw)) return true;
          } else {
            const toks = splitCssTokens(raw);
            if (toks.length === 1 && matchSingleSyntaxComponent(comp, toks[0])) return true;
          }
        } else if (comp.mult === "+") {
          const toks = splitCssTokens(raw);
          if (toks.length >= 1 && toks.every((tk) => matchSingleSyntaxComponent(comp, tk))) return true;
        } else if (comp.mult === "#") {
          const items = splitTopLevelComma(raw);
          if (items.length >= 1 && items.every((it) => {
            const toks = splitCssTokens(it.trim());
            return toks.length === 1 && matchSingleSyntaxComponent(comp, toks[0]);
          })) return true;
        }
      }
      return false;
    }

    CSS.registerProperty = markNative(function registerProperty(definition) {
      if (!definition || typeof definition !== "object") {
        throw new TypeError("Failed to execute 'registerProperty' on 'CSS': parameter 1 is not of type 'PropertyDefinition'.");
      }
      if (definition.name === undefined) {
        throw new TypeError("Failed to execute 'registerProperty' on 'CSS': Failed to read the 'name' property from 'PropertyDefinition': Required member is undefined.");
      }
      const name = String(definition.name == null ? "" : definition.name);
      if (!name.startsWith("--") || name.length <= 2) {
        throw new DOMException("Failed to execute 'registerProperty' on 'CSS': The name provided ('" + name + "') is not a valid custom property name.", "SyntaxError");
      }
      if (typeof definition.inherits !== "boolean") {
        throw new TypeError("Failed to execute 'registerProperty' on 'CSS': Failed to read the 'inherits' property from 'PropertyDefinition': The provided value is not of type 'boolean'.");
      }
      const syntax = definition.syntax !== undefined ? String(definition.syntax) : "*";
      const parsedSyntax = parsePropertySyntax(syntax);
      if (!parsedSyntax) {
        throw new DOMException("Failed to execute 'registerProperty' on 'CSS': The syntax provided ('" + syntax + "') is not a valid syntax string.", "SyntaxError");
      }
      let initialValue = null;
      if (definition.initialValue !== undefined) {
        initialValue = String(definition.initialValue);
        if (!isValidRegisteredPropertyValue(syntax, initialValue, true)) {
          throw new DOMException("Failed to execute 'registerProperty' on 'CSS': The initial value provided ('" + initialValue + "') is not valid for the given syntax.", "SyntaxError");
        }
      } else if (!parsedSyntax.universal) {
        throw new DOMException("Failed to execute 'registerProperty' on 'CSS': An initialValue must be provided for non-universal syntax.", "SyntaxError");
      }
      if (_registeredProperties.has(name)) {
        throw new DOMException("Failed to execute 'registerProperty' on 'CSS': The name provided ('" + name + "') has already been registered.", "InvalidModificationError");
      }
      _registeredProperties.set(name, {
        name: name,
        syntax: syntax,
        inherits: definition.inherits,
        initialValue: initialValue
      });
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_cssom_epoch = (globalThis.__capsurf_cssom_epoch || 0) + 1;
      }
    }, "registerProperty");
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_isValidRegisteredPropertyValue = isValidRegisteredPropertyValue;
      globalThis.__capsurf_parsePropertySyntax = parsePropertySyntax;
    }

    const CSS_UNITS = [
      "number", "percent", "px", "cm", "mm", "Q", "in", "pt", "pc",
      "em", "ex", "ch", "cap", "ic", "rem", "lh", "rlh", "rcap", "rch",
      "rex", "ric", "vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "svh",
      "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin",
      "lvmax", "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh",
      "cqi", "cqb", "cqmin", "cqmax", "deg", "grad", "rad", "turn", "s",
      "ms", "Hz", "kHz", "dpi", "dpcm", "dppx", "fr"
    ];
    for (let i = 0; i < CSS_UNITS.length; i++) {
      const unit = CSS_UNITS[i];
      CSS[unit] = function (val) {
        return { value: Number(val), unit: unit };
      };
    }

    if (typeof CSS.elementSources === "undefined") {
      CSS.elementSources = new Map();
    }
    try {
      Object.defineProperty(CSS, Symbol.toStringTag, { value: "CSS", configurable: true });
    } catch (e) {}
    global.__capsurf_evalSupportsCondition = evalCondition;
    global.CSS = CSS;
    if (typeof globalThis !== "undefined") globalThis.CSS = CSS;
    if (typeof window !== "undefined") window.CSS = CSS;


    // 3-7.5 MediaList, CSSRule*, StyleSheet, CSSStyleSheet, StyleSheetList sunk to src/js/impl/cssom_rules_impl.cp
    const _inlineStyleLookup = new WeakMap();
    global.__capsurf_inlineStyleLookup = _inlineStyleLookup;
    // parseScopePrelude, splitStylesheetRules, resolveUrlsInCssText, detachStyleSheet, getOrCreateStyleSheet -> native CP (cssom_rules_impl.cp)
    if (typeof global.__capsurf_install_stylesheet_lists === "function") global.__capsurf_install_stylesheet_lists();
    // 8. Global getComputedStyle wrapper -> migrated to CP native cssom_computed_impl.cp
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_installGetComputedStyle === "function") {
      globalThis.__capsurf_installGetComputedStyle(global);
      globalThis.__capsurf_installGetComputedStyle(globalThis);
      if (typeof window !== "undefined") globalThis.__capsurf_installGetComputedStyle(window);
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_install_cssom_typed_tail === "function") globalThis.__capsurf_install_cssom_typed_tail();
  })(typeof window !== "undefined" ? window : globalThis);

  // =============================================================
  // Module: node-base.js
  // =============================================================
  // src/js/shim/node-base.js -> 100% sunk to native CP (src/js/impl/node_dom_core_impl.cp + src/js/impl/node_core_impl.cp)

  // =============================================================
  // Module: selector.js
  // =============================================================
  // src/js/shim/selector.js (selector parser & matcher sunk to src/js/impl/selector_impl.cp & window_page_ops_impl.cp)
  if (typeof globalThis.__capsurf_install_docfrag_selectors === "function") globalThis.__capsurf_install_docfrag_selectors();
  if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
    DocumentFragment.prototype.querySelector = wrapQuerySelector(function (sel) {
      const self = this;
      const found = findInSubtree(this, function (el) { return matchesElementSelector(el, sel, self); }, true);
      return found ? (typeof upgradeElement === "function" ? upgradeElement(found) : found) : null;
    });
    markNative(DocumentFragment.prototype.querySelector, "querySelector");
    DocumentFragment.prototype.querySelectorAll = wrapQuerySelectorAll(function (sel) {
      const self = this;
      return findInSubtree(this, function (el) { return matchesElementSelector(el, sel, self); }, false) || [];
    });
    markNative(DocumentFragment.prototype.querySelectorAll, "querySelectorAll");
  }

  // =============================================================
  // Module: element/element.js
  // =============================================================
  // src/js/shim/element/element.js — thin bridge to CP native src/js/impl/element_ext_impl.cp

  function installElementExtensions(proto) {
    if (typeof globalThis.__capsurf_register_element_ext === "function") globalThis.__capsurf_register_element_ext(proto);
  }

  // =============================================================
  // Module: element/html-element.js
  // =============================================================
  // src/js/shim/element/html-element.js — migrated to CP native src/js/impl/html_element_impl.cp

  function installHtmlElementExtensions(proto) {}

  // =============================================================
  // Module: element/html-classes.js
  // =============================================================
  // src/js/shim/element/html-classes.js — thin bridge to CP native html_innertext_slot_impl, html_image_iframe_impl, html_media_track_impl

  function installHtmlClasses(global) {
    if (typeof global.__capsurf_register_html_innertext_slot === "function") global.__capsurf_register_html_innertext_slot();
    if (typeof global.__capsurf_register_html_image_iframe === "function") global.__capsurf_register_html_image_iframe();
    if (typeof global.__capsurf_register_html_media_track === "function") global.__capsurf_register_html_media_track();
  }

  // =============================================================
  // Module: element/dialog.js
  // =============================================================
  // Replaced by src/js/impl/html_element_impl.cp

  // =============================================================
  // Module: element/forms/validity.js
  // =============================================================
  // src/js/shim/element/forms/validity.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/selection.js
  // =============================================================
  // src/js/shim/element/forms/selection.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/input.js
  // =============================================================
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

  // =============================================================
  // Module: element/forms/textarea.js
  // =============================================================
  // src/js/shim/element/forms/textarea.js — thin bridge to CP native html_forms_core_impl.cp

  function installTextAreaElement(global) {
    if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
  }

  // =============================================================
  // Module: element/forms/select.js
  // =============================================================
  // src/js/shim/element/forms/select.js — thin bridge to CP native html_forms_core_impl.cp

  function installSelectElement(global) {
    if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
  }

  // =============================================================
  // Module: element/forms/button.js
  // =============================================================
  // src/js/shim/element/forms/button.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/form.js
  // =============================================================
  // src/js/shim/element/forms/form.js — thin bridge to CP native html_forms_core_impl.cp

  function collectFormControls(form) {
    return typeof globalThis.__capsurf_collectFormControls === "function" ? globalThis.__capsurf_collectFormControls(form) : [];
  }

  function submitForm(form, submitter) {
    if (typeof globalThis.__capsurf_submitForm === "function") return globalThis.__capsurf_submitForm(form, submitter);
  }

  function installFormElement(global) {
    if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
  }

  // =============================================================
  // Module: element/forms/fieldset.js
  // =============================================================
  // src/js/shim/element/forms/fieldset.js — thin bridge to CP native html_forms_aux_impl.cp

  function installFieldSetElement(global) {
    if (typeof global.__capsurf_register_forms_aux === "function") global.__capsurf_register_forms_aux();
  }

  // =============================================================
  // Module: element/forms/label.js
  // =============================================================
  // src/js/shim/element/forms/label.js — thin bridge to CP native html_forms_aux_impl.cp

  function collectLabelsArray(control) {
    return typeof globalThis.__capsurf_collectLabelsArray === "function" ? globalThis.__capsurf_collectLabelsArray(control) : [];
  }

  function getLabelsForControl(control) {
    return typeof globalThis.__capsurf_getLabelsForControl === "function" ? globalThis.__capsurf_getLabelsForControl(control) : [];
  }

  function installLabelElement(global) {
    if (typeof global.__capsurf_register_forms_aux === "function") global.__capsurf_register_forms_aux();
  }

  // =============================================================
  // Module: streams.js
  // =============================================================
  // Replaced by src/js/impl/streams_core_impl.cp & src/js/impl/encoding_impl.cp

  // =============================================================
  // Module: file.js
  // =============================================================
  // src/js/shim/file.js — FileList/DataTransfer* sunk to src/js/impl/blob_file_impl.cp
  function stringToUtf8(str) {
    return typeof globalThis.__capsurf_utf8_encode === "function" ? globalThis.__capsurf_utf8_encode(String(str)) : new Uint8Array(0);
  }
  function utf8ToString(bytes) {
    return typeof globalThis.__capsurf_utf8_decode === "function" ? globalThis.__capsurf_utf8_decode(bytes) : "";
  }
  function createFileList(initialFiles) {
    return typeof globalThis.__capsurf_createFileList === "function" ? globalThis.__capsurf_createFileList(initialFiles) : [];
  }

  // =============================================================
  // Module: form-data.js
  // =============================================================
  // Replaced by src/js/impl/formdata_filereader_impl.cp

  // =============================================================
  // Module: traversal.js
  // =============================================================
  // src/js/shim/traversal.js
  // NodeFilter, TreeWalker, NodeIterator -> native CP (src/js/impl/traversal_impl.cp)

  // =============================================================
  // Module: range.js
  // =============================================================
  // src/js/shim/range.js
  // AbstractRange, StaticRange, Range -> native CP (src/js/impl/range_impl.cp)
  // Selection -> native CP (src/js/impl/selection_impl.cp)

  // =============================================================
  // Module: parser.js
  // =============================================================
  // src/js/shim/parser.js — sunk to src/js/impl/html_shim_parser_impl.cp & src/js/impl/dom_parser_impl.cp

  // =============================================================
  // Module: xpath.js
  // =============================================================
  // Replaced by src/js/impl/xpath_impl.cp

  // =============================================================
  // Module: canvas2d.js
  // =============================================================
  // src/js/shim/canvas2d.js — completely sunk to src/js/impl/canvas2d_impl.cp

  // =============================================================
  // Module: animations.js
  // =============================================================
  // Replaced by src/js/impl/animations_impl.cp & src/js/impl/animations_css_impl.cp

  // =============================================================
  // Module: window.js
  // =============================================================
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

  // =============================================================
  // Module: fonts.js
  // =============================================================
  // src/js/shim/fonts.js — sunk to src/js/impl/fonts_impl.cp
  if (typeof global.__capsurf_fonts_init === "function") global.__capsurf_fonts_init();

  // =============================================================
  // Module: element/custom-element.js
  // =============================================================
  // Replaced by src/js/impl/html_element_impl.cp

  // =============================================================
  // Module: index.js
  // =============================================================
  // src/js/shim/index.js
  // Aligned with vendor/kitesurf/packages/dom-shim/src/index.ts
  // Entry point for CapSurf Web API Runtime Shim.

  function _makeTagCollection(root, q) { return globalThis.__capsurf_makeTagCollection(root, q); }
  function _makeTagNSCollection(root, ns, ln) { return globalThis.__capsurf_makeTagNSCollection(root, ns, ln); }
  function _makeClassCollection(root, cls) { return globalThis.__capsurf_makeClassCollection(root, cls); }
  function installShim(global) {
    try {
      Object.defineProperty(global, "__capsurf_nativeEvents", {
        value: {
          Event: Event,
          MouseEvent: MouseEvent,
          PointerEvent: PointerEvent,
          WheelEvent: WheelEvent,
          InputEvent: InputEvent,
          KeyboardEvent: KeyboardEvent,
          MessageEvent: MessageEvent,
          HashChangeEvent: HashChangeEvent,
          PopStateEvent: PopStateEvent,
          Touch: Touch,
          TouchList: TouchList,
          TouchEvent: TouchEvent,
        },
        configurable: true,
        writable: true,
      });
    } catch (e) {}
    // 1. Expose Event classes
    global.Event = Event;
    global.CustomEvent = CustomEvent;
    global.UIEvent = UIEvent;
    global.MouseEvent = MouseEvent;
    global.KeyboardEvent = KeyboardEvent;
    global.FocusEvent = FocusEvent;
    global.InputEvent = InputEvent;
    global.MessageEvent = MessageEvent;
    global.SubmitEvent = SubmitEvent;
    global.FormDataEvent = FormDataEvent;
    global.EventTarget = EventTarget;
    global.DeviceMotionEvent = DeviceMotionEvent;
    global.DeviceMotionEventAcceleration = DeviceMotionEventAcceleration;
    global.DeviceMotionEventRotationRate = DeviceMotionEventRotationRate;
    global.DeviceOrientationEvent = DeviceOrientationEvent;
    global.PromiseRejectionEvent = PromiseRejectionEvent;
    global.WheelEvent = WheelEvent;
    global.PointerEvent = PointerEvent;
    global.DragEvent = DragEvent;
    global.TextEvent = TextEvent;
    global.CompositionEvent = CompositionEvent;
    global.StorageEvent = StorageEvent;
    global.ErrorEvent = ErrorEvent;
    global.GamepadEvent = GamepadEvent;
    global.HashChangeEvent = HashChangeEvent;
    global.PopStateEvent = PopStateEvent;
    global.PageTransitionEvent = PageTransitionEvent;
    Object.defineProperty(global, "TransitionEvent", { value: TransitionEvent, writable: true, enumerable: false, configurable: true });
    Object.defineProperty(global, "AnimationEvent", { value: AnimationEvent, writable: true, enumerable: false, configurable: true });
    global.BeforeUnloadEvent = BeforeUnloadEvent;
    global.Touch = Touch;
    global.TouchList = TouchList;
    global.TouchEvent = TouchEvent;
    global.ClipboardEvent = ClipboardEvent;
    global.SecurityPolicyViolationEvent = SecurityPolicyViolationEvent;

    if (typeof globalThis !== "undefined") {
      globalThis.Event = Event;
      globalThis.CustomEvent = CustomEvent;
      globalThis.UIEvent = UIEvent;
      globalThis.MouseEvent = MouseEvent;
      globalThis.KeyboardEvent = KeyboardEvent;
      globalThis.FocusEvent = FocusEvent;
      globalThis.InputEvent = InputEvent;
      globalThis.MessageEvent = MessageEvent;
      globalThis.SubmitEvent = SubmitEvent;
      globalThis.FormDataEvent = FormDataEvent;
      globalThis.EventTarget = EventTarget;
      globalThis.DeviceMotionEvent = DeviceMotionEvent;
      globalThis.DeviceMotionEventAcceleration = DeviceMotionEventAcceleration;
      globalThis.DeviceMotionEventRotationRate = DeviceMotionEventRotationRate;
      globalThis.DeviceOrientationEvent = DeviceOrientationEvent;
      globalThis.PromiseRejectionEvent = PromiseRejectionEvent;
      globalThis.WheelEvent = WheelEvent;
      globalThis.PointerEvent = PointerEvent;
      globalThis.DragEvent = DragEvent;
      globalThis.TextEvent = TextEvent;
      globalThis.CompositionEvent = CompositionEvent;
      globalThis.StorageEvent = StorageEvent;
      globalThis.ErrorEvent = ErrorEvent;
      globalThis.GamepadEvent = GamepadEvent;
      globalThis.HashChangeEvent = HashChangeEvent;
      globalThis.PopStateEvent = PopStateEvent;
      globalThis.PageTransitionEvent = PageTransitionEvent;
      Object.defineProperty(globalThis, "TransitionEvent", { value: TransitionEvent, writable: true, enumerable: false, configurable: true });
      Object.defineProperty(globalThis, "AnimationEvent", { value: AnimationEvent, writable: true, enumerable: false, configurable: true });
      globalThis.BeforeUnloadEvent = BeforeUnloadEvent;
      globalThis.Touch = Touch;
      globalThis.TouchList = TouchList;
      globalThis.TouchEvent = TouchEvent;
      globalThis.ClipboardEvent = ClipboardEvent;
      globalThis.SecurityPolicyViolationEvent = SecurityPolicyViolationEvent;
    }

    // 2. Expose DOM Collections and Nodes
    global.DOMTokenList = DOMTokenList;
    global.HTMLCollection = HTMLCollection;
    global.HTMLOptionsCollection = HTMLOptionsCollection;
    if (typeof HTMLFormControlsCollection !== "undefined") {
      global.HTMLFormControlsCollection = HTMLFormControlsCollection;
    }
    if (typeof RadioNodeList !== "undefined") {
      global.RadioNodeList = RadioNodeList;
    }
    global.NodeList = NodeList;
    global.NamedNodeMap = NamedNodeMap;
    global.Attr = Attr;
    global.Node = Node;
    try { Object.defineProperty(global, "__capsurf_orig_Node", { value: Node, enumerable: false, writable: false, configurable: false }); } catch (e) {}
    global.CharacterData = CharacterData;
    global.Text = Text;
    global.Comment = Comment;
    global.CDATASection = CDATASection;
    global.ProcessingInstruction = ProcessingInstruction;
    global.DocumentFragment = DocumentFragment;

    // 3. Expose Mutation Observer
    global.MutationObserver = MutationObserver;
    try { Object.defineProperty(global, "__capsurf_orig_MutationObserver", { value: MutationObserver, enumerable: false, writable: false, configurable: false }); } catch (e) {}
    global.MutationRecord = MutationRecord;

    if (typeof global.__capsurf_install_proxy_fmt_hook === "function") global.__capsurf_install_proxy_fmt_hook();
    // 4. Register native FormData, FileReader, Request, Response and expose FileList/DataTransfer
    if (typeof global.__capsurf_register_formdata_filereader_classes === "function") {
      global.__capsurf_register_formdata_filereader_classes();
    }
    if (typeof global.__capsurf_register_request_response_classes === "function") {
      global.__capsurf_register_request_response_classes();
    }
    global.Blob = Blob;
    global.File = File;
    if (typeof FileList !== "undefined") global.FileList = FileList;
    if (typeof DataTransfer !== "undefined") global.DataTransfer = DataTransfer;
    if (typeof DataTransferItem !== "undefined") global.DataTransferItem = DataTransferItem;
    if (typeof DataTransferItemList !== "undefined") global.DataTransferItemList = DataTransferItemList;
    if (typeof globalThis !== "undefined") {
      if (typeof global.FormData !== "undefined") globalThis.FormData = global.FormData;
      globalThis.Blob = Blob;
      globalThis.File = File;
      if (typeof global.FileReader !== "undefined") globalThis.FileReader = global.FileReader;
      if (typeof FileList !== "undefined") globalThis.FileList = FileList;
      if (typeof DataTransfer !== "undefined") globalThis.DataTransfer = DataTransfer;
      if (typeof DataTransferItem !== "undefined") globalThis.DataTransferItem = DataTransferItem;
      if (typeof DataTransferItemList !== "undefined") globalThis.DataTransferItemList = DataTransferItemList;
    }
    if (typeof Headers !== "undefined") global.Headers = Headers;
    if (typeof global.Request !== "undefined" && typeof globalThis !== "undefined") globalThis.Request = global.Request;
    if (typeof global.Response !== "undefined" && typeof globalThis !== "undefined") globalThis.Response = global.Response;
    if (typeof History !== "undefined") {
      Object.defineProperty(global, "History", { value: History, writable: true, enumerable: false, configurable: true });
      if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "History", { value: History, writable: true, enumerable: false, configurable: true });
      if (typeof window !== "undefined") Object.defineProperty(window, "History", { value: History, writable: true, enumerable: false, configurable: true });
    }
    if (typeof WebSocket !== "undefined") {
      global.WebSocket = WebSocket;
      if (typeof globalThis !== "undefined") globalThis.WebSocket = WebSocket;
      if (typeof window !== "undefined") window.WebSocket = WebSocket;
    }
    if (typeof CloseEvent !== "undefined") {
      global.CloseEvent = CloseEvent;
      if (typeof globalThis !== "undefined") globalThis.CloseEvent = CloseEvent;
      if (typeof window !== "undefined") window.CloseEvent = CloseEvent;
    }
    if (typeof XMLHttpRequest !== "undefined") {
      global.XMLHttpRequest = XMLHttpRequest;
      if (typeof globalThis !== "undefined") globalThis.XMLHttpRequest = XMLHttpRequest;
      if (typeof window !== "undefined") window.XMLHttpRequest = XMLHttpRequest;
    }
    if (typeof XMLHttpRequestEventTarget !== "undefined") {
      global.XMLHttpRequestEventTarget = XMLHttpRequestEventTarget;
      if (typeof globalThis !== "undefined") globalThis.XMLHttpRequestEventTarget = XMLHttpRequestEventTarget;
      if (typeof window !== "undefined") window.XMLHttpRequestEventTarget = XMLHttpRequestEventTarget;
    }
    if (typeof XMLHttpRequestUpload !== "undefined") {
      global.XMLHttpRequestUpload = XMLHttpRequestUpload;
      if (typeof globalThis !== "undefined") globalThis.XMLHttpRequestUpload = XMLHttpRequestUpload;
      if (typeof window !== "undefined") window.XMLHttpRequestUpload = XMLHttpRequestUpload;
    }

    // 5. Expose Traversal
    global.NodeFilter = NodeFilter;
    global.TreeWalker = TreeWalker;
    global.NodeIterator = NodeIterator;

    // 6. Expose Range and Selection
    global.AbstractRange = AbstractRange;
    global.StaticRange = StaticRange;
    global.Range = Range;
    global.__capsurf_upgradeElement = upgradeElement;
    global.Selection = Selection;

    // 7. Expose DOMParser & XMLSerializer
    global.DOMParser = DOMParser;
    global.XMLSerializer = XMLSerializer;

    // 7.5. Expose XPath
    if (typeof XPathResult !== "undefined") {
      global.XPathResult = XPathResult;
      global.XPathExpression = XPathExpression;
      global.XPathEvaluator = XPathEvaluator;
    }

    // 8. Canvas 2D registered via native CP (registerCanvas2DClasses); expose OffscreenCanvas
    if (typeof OffscreenCanvas !== "undefined") {
      global.OffscreenCanvas = OffscreenCanvas;
      if (typeof window !== "undefined") global.window.OffscreenCanvas = OffscreenCanvas;
      if (typeof globalThis !== "undefined") globalThis.OffscreenCanvas = OffscreenCanvas;
    }

    // 9. Web Animations registered via native CP (animations_impl.cp + animations_css_impl.cp)

    // 10. Install Element & HTML extensions
    if (global.Element && typeof global.Element !== "function") {
      const nativeElProto = global.Element.prototype;
      const ElementCtor = function Element() {
        throw new TypeError("Illegal constructor");
      };
      ElementCtor.prototype = nativeElProto;
      nativeElProto.constructor = ElementCtor;
      Object.defineProperty(ElementCtor.prototype, Symbol.toStringTag, {
        value: "Element",
        configurable: true,
      });
      markNative(ElementCtor, "Element");
      global.Element = ElementCtor;
      if (typeof globalThis !== "undefined") globalThis.Element = ElementCtor;
      if (typeof window !== "undefined") window.Element = ElementCtor;
    }
    if (global.Document && typeof global.Document !== "function") {
      const nativeDocProto = global.Document.prototype;
      const DocumentCtor = function Document() {
        this._children = [];
        this._isJsDocument = true;
        try {
          if (this.nodeType !== 9) Object.defineProperty(this, "nodeType", { value: 9, writable: true, configurable: true });
          if (this.nodeName !== "#document") Object.defineProperty(this, "nodeName", { value: "#document", writable: true, configurable: true });
          if (this.URL === undefined) Object.defineProperty(this, "URL", { value: "about:blank", writable: true, configurable: true });
          if (this.documentURI === undefined) Object.defineProperty(this, "documentURI", { value: "about:blank", writable: true, configurable: true });
          if (this.compatMode === undefined) Object.defineProperty(this, "compatMode", { value: "CSS1Compat", writable: true, configurable: true });
          if (this.characterSet === undefined) Object.defineProperty(this, "characterSet", { value: "UTF-8", writable: true, configurable: true });
          if (this.charset === undefined) Object.defineProperty(this, "charset", { value: "UTF-8", writable: true, configurable: true });
          if (this.inputEncoding === undefined) Object.defineProperty(this, "inputEncoding", { value: "UTF-8", writable: true, configurable: true });
          this._contentType = "application/xml";
          Object.defineProperty(this, "contentType", { value: "application/xml", writable: true, configurable: true });
          if (this.readyState === undefined) Object.defineProperty(this, "readyState", { value: "complete", writable: true, configurable: true });
          if (this.location === undefined) Object.defineProperty(this, "location", { value: null, writable: true, configurable: true });
        } catch (e) {}
      };
      DocumentCtor.prototype = nativeDocProto;
      nativeDocProto.constructor = DocumentCtor;
      Object.defineProperty(DocumentCtor.prototype, Symbol.toStringTag, {
        value: "Document",
        configurable: true,
      });
      markNative(DocumentCtor, "Document");
      global.Document = DocumentCtor;
      if (typeof globalThis !== "undefined") globalThis.Document = DocumentCtor;
      if (typeof window !== "undefined") window.Document = DocumentCtor;
    }
    if (global.Window && typeof global.Window !== "function") {
      const nativeWinProto = global.Window.prototype;
      const WindowCtor = function Window() {
        throw new TypeError("Illegal constructor");
      };
      WindowCtor.prototype = nativeWinProto;
      nativeWinProto.constructor = WindowCtor;
      Object.defineProperty(WindowCtor.prototype, Symbol.toStringTag, {
        value: "Window",
        configurable: true,
      });
      markNative(WindowCtor, "Window");
      Object.defineProperty(global, "Window", { value: WindowCtor, writable: true, enumerable: false, configurable: true });
      if (typeof globalThis !== "undefined") Object.defineProperty(globalThis, "Window", { value: WindowCtor, writable: true, enumerable: false, configurable: true });
      if (typeof window !== "undefined") Object.defineProperty(window, "Window", { value: WindowCtor, writable: true, enumerable: false, configurable: true });
    }
    if (global.Element) {
      installElementExtensions(global.Element.prototype);
      installHtmlElementExtensions(global.Element.prototype);
      try {
        const elProto = global.Element.prototype;
        const origElTagDesc = Object.getOwnPropertyDescriptor(elProto, "tagName");
        if (origElTagDesc && origElTagDesc.get && origElTagDesc.configurable) {
          const origElTagGet = origElTagDesc.get;
          Object.defineProperty(elProto, "tagName", {
            get: function () {
              if (this.nodeType !== 1) return undefined;
              return origElTagGet.call(this);
            },
            configurable: true,
          });
        }
        if (global.Text && global.Text.prototype) {
          const wtDesc = Object.getOwnPropertyDescriptor(global.Text.prototype, "wholeText");
          if (wtDesc && !Object.getOwnPropertyDescriptor(elProto, "wholeText")) {
            Object.defineProperty(elProto, "wholeText", wtDesc);
          }
          if (typeof elProto.splitText !== "function" && typeof global.Text.prototype.splitText === "function") {
            elProto.splitText = global.Text.prototype.splitText;
          }
        }
        if (global.CharacterData && global.CharacterData.prototype) {
          if (!Object.getOwnPropertyDescriptor(elProto, "data")) {
            Object.defineProperty(elProto, "data", {
              get: function () {
                if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                  if (this._data !== undefined) return this._data;
                  const nv = this.nodeValue;
                  if (typeof nv === "string") return nv;
                  const tc = this.textContent;
                  return typeof tc === "string" ? tc : "";
                }
                return undefined;
              },
              set: function (v) {
                if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                  const s = v === null ? "" : String(v);
                  this._data = s;
                  this.nodeValue = s;
                }
              },
              configurable: true,
            });
          }
          if (!Object.getOwnPropertyDescriptor(elProto, "length")) {
            Object.defineProperty(elProto, "length", {
              get: function () {
                if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                  const d = this.data;
                  return typeof d === "string" ? d.length : 0;
                }
                return undefined;
              },
              configurable: true,
            });
          }
          for (const cdMethod of ["substringData", "appendData", "insertData", "deleteData", "replaceData"]) {
            if (typeof elProto[cdMethod] !== "function" && typeof global.CharacterData.prototype[cdMethod] === "function") {
              elProto[cdMethod] = global.CharacterData.prototype[cdMethod];
            }
          }
          const nativeNodeProto = Object.getPrototypeOf(elProto);
          const targetsToPatch = (nativeNodeProto && nativeNodeProto !== Object.prototype && nativeNodeProto !== elProto)
            ? [elProto, nativeNodeProto]
            : [elProto];
          for (const tp of targetsToPatch) {
            if (tp === nativeNodeProto && global.CharacterData && global.CharacterData.prototype) {
              if (!Object.getOwnPropertyDescriptor(tp, "data")) {
                Object.defineProperty(tp, "data", {
                  get: function () {
                    if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                      if (this._data !== undefined) return this._data;
                      const tc = this.textContent;
                      return typeof tc === "string" ? tc : "";
                    }
                    return undefined;
                  },
                  set: function (v) {
                    if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                      const s = v === null ? "" : String(v);
                      this._data = s;
                      this.textContent = s;
                    }
                  },
                  configurable: true,
                });
              }
            }
            const origNvDesc = Object.getOwnPropertyDescriptor(tp, "nodeValue");
            const origNvGet = origNvDesc && origNvDesc.get ? origNvDesc.get : null;
            const origNvSet = origNvDesc && origNvDesc.set ? origNvDesc.set : null;
            if (!origNvDesc || origNvDesc.configurable) {
              Object.defineProperty(tp, "nodeValue", {
                get: function () {
                  const v = origNvGet ? origNvGet.call(this) : null;
                  if (v === null && (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8)) {
                    if (this._data !== undefined) return this._data;
                    const tc = this.textContent;
                    return typeof tc === "string" ? tc : "";
                  }
                  return v;
                },
                set: function (v) {
                  if (origNvSet) origNvSet.call(this, v);
                  if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                    const s = v === null || v === undefined ? "" : String(v);
                    this._data = s;
                    if (!origNvSet) {
                      try { this.textContent = s; } catch (_) {}
                    }
                  }
                },
                configurable: true,
              });
            }
            const origTcDesc = Object.getOwnPropertyDescriptor(tp, "textContent");
            if (origTcDesc && origTcDesc.get && origTcDesc.set && origTcDesc.configurable) {
              const origTcGet = origTcDesc.get;
              const origTcSet = origTcDesc.set;
              Object.defineProperty(tp, "textContent", {
                get: function () {
                  if ((this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) && this._data !== undefined) {
                    return this._data;
                  }
                  return origTcGet.call(this);
                },
                set: function (v) {
                  if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                    this._data = v === null || v === undefined ? "" : String(v);
                  }
                  origTcSet.call(this, v);
                },
                configurable: true,
              });
            }
          }
        }
      } catch (e) {}

      function copyCloneFormState(src, dst, deep) {
        if (!src || !dst) return dst;
        const tag = String(src.localName || src.tagName || "").toLowerCase();
        if (tag === "input") {
          if (src._valueDirty) {
            dst._valueDirty = true;
            dst._value = src._value;
          }
          if (src._checkedDirty) {
            dst._checkedDirty = true;
            dst._checked = src._checked;
          }
        } else if (tag === "textarea") {
          if (src._valueDirty) {
            dst._valueDirty = true;
            dst._value = src._value;
          } else if (src._value !== undefined) {
            dst._value = src._value;
          }
        } else if (tag === "script") {
          if (src._alreadyStarted) {
            dst._alreadyStarted = true;
          }
        }
        if (src._shadowRoot && src._shadowRoot.clonable && !dst._shadowRoot && typeof dst.attachShadow === "function") {
          const sr = src._shadowRoot;
          const clonedSr = dst.attachShadow({
            mode: sr.mode || "open",
            clonable: true,
            delegatesFocus: Boolean(sr.delegatesFocus),
            serializable: Boolean(sr.serializable),
            slotAssignment: sr.slotAssignment || "named",
          });
          const srKids = sr.childNodes || sr._children || [];
          for (let si = 0; si < srKids.length; si++) {
            clonedSr.appendChild(srKids[si].cloneNode(true));
          }
        }
        if (deep) {
          if (tag === "template" && src.content && dst.content) {
            while (dst.content.firstChild) dst.content.removeChild(dst.content.firstChild);
            const tKids = src.content.childNodes || src.content._children || [];
            for (let ti = 0; ti < tKids.length; ti++) {
              dst.content.appendChild(tKids[ti].cloneNode(true));
            }
          }
          const sk = src.children || src._children || [];
          const dk = dst.children || dst._children || [];
          const len = sk.length < dk.length ? sk.length : dk.length;
          for (let i = 0; i < len; i++) {
            copyCloneFormState(sk[i], upgradeElement(dk[i]), true);
          }
        }
        return dst;
      }

      if (typeof global.Element.prototype.cloneNode === "function") {
        const origElCloneNode = global.Element.prototype.cloneNode;
        global.Element.prototype.cloneNode = markNative(function (deep) {
          const ns = this._namespaceURI !== undefined ? this._namespaceURI : this.namespaceURI;
          const isNonHtmlNs = Boolean(ns && ns !== "http://www.w3.org/1999/xhtml");
          const isXmlOrNullNs = (ns === null) || Boolean(this._xmlOwned);
          const hasJsChildren = Array.isArray(this._children) && this._children.some((c) => c && (c.nodeType === 8 || c.nodeType === 4 || c.nodeType === 7));
          if ((isNonHtmlNs || isXmlOrNullNs || hasJsChildren) && typeof Node !== "undefined" && Node.prototype && typeof Node.prototype.cloneNode === "function") {
            const cloned = Node.prototype.cloneNode.call(this, Boolean(deep));
            if (!cloned) return cloned;
            return copyCloneFormState(this, upgradeElement(cloned), Boolean(deep));
          }
          const cloned = origElCloneNode.call(this, Boolean(deep));
          if (!cloned) return cloned;
          const upgraded = upgradeElement(cloned);
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getCustomElementDefinition === "function" && typeof globalThis.upgradeCustomElement === "function") {
            const upgradeTree = function (node) {
              if (!node || node.nodeType !== 1) return;
              const localName = (node.localName || node.tagName || "").toLowerCase();
              const isAttr = node.getAttribute ? node.getAttribute("is") : null;
              const def = globalThis.__capsurf_getCustomElementDefinition(localName, isAttr);
              if (def && def.constructor && !def.constructor.prototype.isPrototypeOf(node)) {
                globalThis.upgradeCustomElement(node, def.constructor, { tagName: def.name, fireConnectedCallback: false });
              }
              if (deep && node.children) {
                for (let ci = 0; ci < node.children.length; ci++) upgradeTree(node.children[ci]);
              }
            };
            upgradeTree(upgraded);
          }
          return copyCloneFormState(this, upgraded, Boolean(deep));
        }, "cloneNode");
      }

      const outerHtmlDesc = Object.getOwnPropertyDescriptor(global.Element.prototype, "outerHTML");
      if (outerHtmlDesc && typeof outerHtmlDesc.get === "function" && !outerHtmlDesc.set) {
        const origOuterGet = outerHtmlDesc.get;
        const VOID_OUTER_TAGS = new Set([
          "area", "base", "basefont", "bgsound", "br", "col", "embed", "frame",
          "hr", "img", "input", "keygen", "link", "meta", "param", "source", "track", "wbr"
        ]);
        Object.defineProperty(global.Element.prototype, "outerHTML", {
          get: function () {
            let raw = origOuterGet.call(this);
            const ns = this._namespaceURI !== undefined ? this._namespaceURI : this.namespaceURI;
            const isHtml = !ns || ns === "http://www.w3.org/1999/xhtml";
            const tag = String(this.localName || this.tagName || "").toLowerCase();
            if (typeof raw === "string") {
              if (ns === "http://www.w3.org/2000/svg") {
                if (!this._attrs && typeof this._syncAttrs === "function") this._syncAttrs();
                if (this._attrList && this._attrList.length > 0) {
                  const gt = raw.indexOf(">");
                  const closeIdx = raw.lastIndexOf("</");
                  if (gt !== -1) {
                    const tagName = this.localName || this.tagName || tag;
                    let open = "<" + tagName;
                    for (let ai = 0; ai < this._attrList.length; ai++) {
                      const a = this._attrList[ai];
                      if (a && a.name) {
                        const esc = String(a.value || "").replace(/&/g, "&amp;").replace(/"/g, "&quot;");
                        open += " " + a.name + '="' + esc + '"';
                      }
                    }
                    open += ">";
                    if (closeIdx > gt) {
                      const inner = (this._children && this._children.length > 0) ? (this.innerHTML || "") : raw.slice(gt + 1, closeIdx);
                      return open + inner + "</" + tagName + ">";
                    }
                    return open + raw.slice(gt + 1);
                  }
                }
              }
              if (isHtml && VOID_OUTER_TAGS.has(tag)) {
                const closeSuffix = "</" + tag + ">";
                if (raw.toLowerCase().endsWith(closeSuffix)) {
                  raw = raw.slice(0, raw.length - closeSuffix.length);
                }
                return raw;
              }
            }
            if (((this._children && this._children.length > 0) || (isHtml && tag === "template")) && typeof raw === "string") {
              const gt = raw.indexOf(">");
              const closeIdx = raw.lastIndexOf("</");
              if (gt !== -1 && closeIdx > gt) {
                return raw.slice(0, gt + 1) + (this.innerHTML || "") + raw.slice(closeIdx);
              }
            }
            return raw;
          },
          set: function (val) {
            const parent = this.parentNode;
            if (!parent) return;
            const doc = this.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
            const nativeCreate = global.__capsurf_native_createElement;
            let ctxTag = "div";
            if (parent.nodeType === 1) {
              const pTag = String(parent.localName || parent.tagName || "").toLowerCase();
              if (pTag && pTag !== "html" && pTag !== "head") ctxTag = pTag;
            }
            const temp = (doc && typeof nativeCreate === "function")
              ? nativeCreate.call(doc, ctxTag)
              : (doc ? doc.createElement(ctxTag) : null);
            if (!temp) return;
            temp.innerHTML = String(val == null ? "" : val);
            while (temp.firstChild) {
              const ch = temp.firstChild;
              try { temp.removeChild(ch); } catch (e) {}
              parent.insertBefore(ch, this);
            }
            parent.removeChild(this);
          },
          configurable: true,
          enumerable: true,
        });
      }

      if (global.HTMLElement && global.HTMLElement.prototype && !global.HTMLElement.prototype.attachInternals && typeof global.__capsurf_attachInternalsFn === "function") {
        global.HTMLElement.prototype.attachInternals = global.__capsurf_attachInternalsFn;
      }

      global.Element.prototype.animate = markNative(function (keyframes, options) {
        return globalThis.__capsurf_animateElement(this, keyframes, options);
      }, "animate");

      global.Element.prototype.getAnimations = markNative(function () {
        return globalThis.__capsurf_animationsFor(this);
      }, "getAnimations");

      global.Element.prototype.getContext = markNative(function (type) {
        if (typeof upgradeElement === "function") {
          upgradeElement(this);
        }
        const t = String(type).toLowerCase();
        if (t === "webgl" || t === "webgl2" || t === "experimental-webgl") {
          return null;
        }
        if (t === "2d") {
          if (!this._ctx2d) {
            this._ctx2d = globalThis.__capsurf_createCanvasRenderingContext2D(this);
          }
          return this._ctx2d;
        }
        return null;
      }, "getContext");

      // Add selector methods
      const _origElQS = global.Element.prototype.querySelector;
      const _origElQSA = global.Element.prototype.querySelectorAll;
      global.Element.prototype.querySelector = wrapQuerySelector(function(sel) {
          if (_origElQS && typeof sel === "string" && !(this._shadowRoot || this.shadowRoot) &&
              !/:(?:dir|focus|state|valid|invalid|defined)|::slotted|&|\\|\0|[^\x00-\x7f]/i.test(sel)) {
              return _origElQS.call(this, sel);
          }
          if (typeof findInScope === "function" && typeof matchesElementSelector === "function") {
              const self = this;
              return findInScope(self, sel, function (el) {
                  return matchesElementSelector(el, sel, self, true);
              }, true);
          }
          return null;
      });
      global.Element.prototype.querySelectorAll = wrapQuerySelectorAll(function(sel) {
          if (_origElQSA && typeof sel === "string" && !(this._shadowRoot || this.shadowRoot) &&
              !/:(?:dir|focus|state|valid|invalid|defined)|::slotted|&|\\|\0|[^\x00-\x7f]/i.test(sel)) {
              return _origElQSA.call(this, sel);
          }
          if (typeof findInScope === "function" && typeof matchesElementSelector === "function") {
              const self = this;
              return findInScope(self, sel, function (el) {
                  return matchesElementSelector(el, sel, self, true);
              }, false) || [];
          }
          return [];
      });

      global.Element.prototype.getElementsByTagName = markNative(function(qualifiedName) {
          if (arguments.length === 0) throw new TypeError("getElementsByTagName: 1 argument required");
          return _makeTagCollection(this, qualifiedName);
      }, "getElementsByTagName");

      global.Element.prototype.getElementsByTagNameNS = markNative(function(namespace, localName) {
          if (arguments.length < 2) throw new TypeError("getElementsByTagNameNS: 2 arguments required");
          return _makeTagNSCollection(this, namespace, localName);
      }, "getElementsByTagNameNS");

      global.Element.prototype.getElementsByClassName = markNative(function(classNames) {
          if (arguments.length === 0) throw new TypeError("getElementsByClassName: 1 argument required");
          return _makeClassCollection(this, classNames);
      }, "getElementsByClassName");

      global.Element.prototype.toDataURL = markNative(function (type) {
        const w = this.width !== undefined ? Number(this.width) : Number(this.getAttribute("width") ?? 300);
        const h = this.height !== undefined ? Number(this.height) : Number(this.getAttribute("height") ?? 150);
        if (w === 0 || h === 0) {
          return "data:,";
        }
        if (this._ctx2d) {
          const bm = ensureBitmap(this._ctx2d);
          if (typeof encodePngBase64 === "function") {
            return encodePngBase64(w, h, bm);
          }
        }
        return VALID_PNG_BASE64;
      }, "toDataURL");

      global.Element.prototype.toBlob = markNative(function (callback, type, quality) {
        if (typeof callback !== "function") {
          throw new TypeError("Failed to execute 'toBlob' on 'HTMLCanvasElement': parameter 1 is not of type 'Function'.");
        }
        const w = this.width !== undefined ? Number(this.width) : Number(this.getAttribute("width") ?? 300);
        const h = this.height !== undefined ? Number(this.height) : Number(this.getAttribute("height") ?? 150);
        const dataUrl = (w === 0 || h === 0) ? "data:," : this.toDataURL(type, quality);
        const schedule = typeof setTimeout === "function" ? setTimeout : function (fn) { Promise.resolve().then(fn); };
        schedule(function () {
          if (dataUrl === "data:," || w === 0 || h === 0) {
            callback(null);
            return;
          }
          const comma = dataUrl.indexOf(",");
          const b64 = comma >= 0 ? dataUrl.slice(comma + 1) : "";
          const bin = typeof atob === "function" ? atob(b64) : "";
          const u8 = new Uint8Array(bin.length);
          for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i);
          callback(new Blob([u8], { type: "image/png" }));
        }, 0);
      }, "toBlob");
    }

    // 11. Install specialized elements and forms
    installHtmlClasses(global);
    installInputElement(global);
    installTextAreaElement(global);
    installSelectElement(global);
    installButtonElement(global);
    installFormElement(global);
    if (typeof installFieldSetElement === "function") {
      installFieldSetElement(global);
    }
    if (typeof installLabelElement === "function") {
      installLabelElement(global);
    }
    if (typeof global.__capsurf_register_custom_element_and_dialog === "function") {
      global.__capsurf_register_custom_element_and_dialog();
    }

    // 12. Install window environment
    installWindow(global);

    const upgradedElementsSet = new WeakSet();
    const elementNidMap = new WeakMap();
    if (global.Node && global.Node.prototype && !Object.getOwnPropertyDescriptor(global.Node.prototype, "_nid")) {
      Object.defineProperty(global.Node.prototype, "_nid", {
        get: function () { return elementNidMap.get(this); },
        set: function (v) { elementNidMap.set(this, v); },
        configurable: true,
      });
    }
    function hideInternalNid(el) {
      if (!el || typeof el !== "object") return;
      if (Object.prototype.hasOwnProperty.call(el, "_nid")) {
        const n = el._nid;
        if (typeof n === "number") {
          elementNidMap.set(el, n);
          if (el._id === undefined) el._id = n;
        }
        try { delete el._nid; } catch (e) {}
      }
    }

    function upgradeElement(el) {
      if (!el || typeof el !== "object") return el;
      if (typeof isParsedNode === "function" && isParsedNode(el)) return el;
      hideInternalNid(el);
      if (el.nodeType === 3) {
        if (global.Text && global.Text.prototype && !global.Text.prototype.isPrototypeOf(el)) {
          if (el._data === undefined) {
            try {
              const t = el.textContent;
              if (typeof t === "string") el._data = t;
            } catch (e) {}
          }
          Object.setPrototypeOf(el, global.Text.prototype);
        }
        return el;
      }
      if (el.nodeType === 8) {
        if (global.Comment && global.Comment.prototype && !global.Comment.prototype.isPrototypeOf(el)) {
          if (el._data === undefined) {
            try {
              const t = el.textContent;
              if (typeof t === "string") el._data = t;
            } catch (e) {}
          }
          Object.setPrototypeOf(el, global.Comment.prototype);
        }
        return el;
      }
      if (el.nodeType !== undefined && el.nodeType !== 1) {
        return el;
      }
      if (typeof isParsedNode === "function" && isParsedNode(el)) {
        return el;
      }
      const nidForCe = typeof el._nid === "number" ? el._nid : (typeof el._id === "number" ? el._id : -1);
      if (nidForCe > 0 && global.__capsurf_upgradedCustomNodeIds && global.__capsurf_upgradedCustomNodeIds.has(nidForCe)) {
        const CeCtor = global.__capsurf_upgradedCustomNodeIds.get(nidForCe);
        if (CeCtor && CeCtor.prototype && !CeCtor.prototype.isPrototypeOf(el)) {
          Object.setPrototypeOf(el, CeCtor.prototype);
        }
        upgradedElementsSet.add(el);
        return el;
      }
      if (upgradedElementsSet.has(el)) return el;
      upgradedElementsSet.add(el);
      if (typeof el._nid === "number" && el._id === undefined) {
        el._id = el._nid;
      }
      if (typeof global.__capsurf_recordCanonicalId === "function") {
        global.__capsurf_recordCanonicalId(el);
      }
      const tag = String(el._localNameOverride !== undefined ? el._localNameOverride : (el.localName || el.tagName || "")).toLowerCase();
      const ns = el.namespaceURI;
      if (ns === "http://www.w3.org/2000/svg") {
        const exactTag = String(el._localNameOverride !== undefined ? el._localNameOverride : (el.localName || el.tagName || ""));
        const svgCtorMap = {
          svg: global.SVGSVGElement,
          g: global.SVGGElement,
          defs: global.SVGDefsElement,
          desc: global.SVGDescElement,
          metadata: global.SVGMetadataElement,
          title: global.SVGTitleElement,
          symbol: global.SVGSymbolElement,
          a: global.SVGAElement,
          use: global.SVGUseElement,
          switch: global.SVGSwitchElement,
          view: global.SVGViewElement,
          foreignObject: global.SVGForeignObjectElement,
          image: global.SVGImageElement,
          path: global.SVGPathElement,
          rect: global.SVGRectElement,
          circle: global.SVGCircleElement,
          ellipse: global.SVGEllipseElement,
          line: global.SVGLineElement,
          polyline: global.SVGPolylineElement,
          polygon: global.SVGPolygonElement,
          text: global.SVGTextElement,
          tspan: global.SVGTSpanElement,
          textPath: global.SVGTextPathElement,
          linearGradient: global.SVGLinearGradientElement,
          radialGradient: global.SVGRadialGradientElement,
          stop: global.SVGStopElement,
          clipPath: global.SVGClipPathElement,
          mask: global.SVGMaskElement,
          marker: global.SVGMarkerElement,
          pattern: global.SVGPatternElement,
          filter: global.SVGFilterElement,
          feBlend: global.SVGFEBlendElement,
          feColorMatrix: global.SVGFEColorMatrixElement,
          feComponentTransfer: global.SVGFEComponentTransferElement,
          feComposite: global.SVGFECompositeElement,
          feConvolveMatrix: global.SVGFEConvolveMatrixElement,
          feDiffuseLighting: global.SVGFEDiffuseLightingElement,
          feDisplacementMap: global.SVGFEDisplacementMapElement,
          feDistantLight: global.SVGFEDistantLightElement,
          feDropShadow: global.SVGFEDropShadowElement,
          feFlood: global.SVGFEFloodElement,
          feFuncA: global.SVGFEFuncAElement,
          feFuncB: global.SVGFEFuncBElement,
          feFuncG: global.SVGFEFuncGElement,
          feFuncR: global.SVGFEFuncRElement,
          feGaussianBlur: global.SVGFEGaussianBlurElement,
          feImage: global.SVGFEImageElement,
          feMerge: global.SVGFEMergeElement,
          feMergeNode: global.SVGFEMergeNodeElement,
          feMorphology: global.SVGFEMorphologyElement,
          feOffset: global.SVGFEOffsetElement,
          fePointLight: global.SVGFEPointLightElement,
          feSpecularLighting: global.SVGFESpecularLightingElement,
          feSpotLight: global.SVGFESpotLightElement,
          feTile: global.SVGFETileElement,
          feTurbulence: global.SVGFETurbulenceElement,
        };
        const svgHtmlFallbackMap = {
          foreignobject: global.SVGForeignObjectElement,
          textpath: global.SVGTextPathElement,
          lineargradient: global.SVGLinearGradientElement,
          radialgradient: global.SVGRadialGradientElement,
          clippath: global.SVGClipPathElement,
          feblend: global.SVGFEBlendElement,
          fecolormatrix: global.SVGFEColorMatrixElement,
          fecomponenttransfer: global.SVGFEComponentTransferElement,
          fecomposite: global.SVGFECompositeElement,
          feconvolvematrix: global.SVGFEConvolveMatrixElement,
          fediffuselighting: global.SVGFEDiffuseLightingElement,
          fedisplacementmap: global.SVGFEDisplacementMapElement,
          fedistantlight: global.SVGFEDistantLightElement,
          fedropshadow: global.SVGFEDropShadowElement,
          feflood: global.SVGFEFloodElement,
          fefunca: global.SVGFEFuncAElement,
          fefuncb: global.SVGFEFuncBElement,
          fefuncg: global.SVGFEFuncGElement,
          fefuncr: global.SVGFEFuncRElement,
          fegaussianblur: global.SVGFEGaussianBlurElement,
          feimage: global.SVGFEImageElement,
          femerge: global.SVGFEMergeElement,
          femergenode: global.SVGFEMergeNodeElement,
          femorphology: global.SVGFEMorphologyElement,
          feoffset: global.SVGFEOffsetElement,
          fepointlight: global.SVGFEPointLightElement,
          fespecularlighting: global.SVGFESpecularLightingElement,
          fespotlight: global.SVGFESpotLightElement,
          fetile: global.SVGFETileElement,
          feturbulence: global.SVGFETurbulenceElement,
        };
        const SvgCtor = svgCtorMap[exactTag] || (el._localNameOverride === undefined ? (svgCtorMap[exactTag.toLowerCase()] || svgHtmlFallbackMap[exactTag.toLowerCase()]) : null) || global.SVGElement;
        if (SvgCtor && SvgCtor.prototype) {
          Object.setPrototypeOf(el, SvgCtor.prototype);
        }
        return el;
      }
      if (ns === "http://www.w3.org/1998/Math/MathML") {
        if (global.MathMLElement && global.MathMLElement.prototype) {
          Object.setPrototypeOf(el, global.MathMLElement.prototype);
        }
        return el;
      }
      if (ns && ns !== "http://www.w3.org/1999/xhtml") {
        return el;
      }
      switch (tag) {
        case "base": Object.setPrototypeOf(el, (global.HTMLBaseElement || global.HTMLElement).prototype); break;
        case "input": Object.setPrototypeOf(el, global.HTMLInputElement.prototype); break;
        case "textarea": Object.setPrototypeOf(el, global.HTMLTextAreaElement.prototype); break;
        case "select": Object.setPrototypeOf(el, global.__capsurf_selectIndexedPropsProxy || global.HTMLSelectElement.prototype); break;
        case "option": Object.setPrototypeOf(el, global.HTMLOptionElement.prototype); break;
        case "optgroup": Object.setPrototypeOf(el, (global.HTMLOptGroupElement || global.HTMLElement).prototype); break;
        case "button": Object.setPrototypeOf(el, global.HTMLButtonElement.prototype); break;
        case "form": Object.setPrototypeOf(el, global.__capsurf_formNamedPropsProxy || global.HTMLFormElement.prototype); break;
        case "fieldset": Object.setPrototypeOf(el, (global.HTMLFieldSetElement || global.HTMLElement).prototype); break;
        case "legend": Object.setPrototypeOf(el, (global.HTMLLegendElement || global.HTMLElement).prototype); break;
        case "label": Object.setPrototypeOf(el, (global.HTMLLabelElement || global.HTMLElement).prototype); break;
        case "a": Object.setPrototypeOf(el, global.HTMLAnchorElement.prototype); break;
        case "area": Object.setPrototypeOf(el, global.HTMLAreaElement.prototype); break;
        case "img": Object.setPrototypeOf(el, global.HTMLImageElement.prototype); break;
        case "picture": Object.setPrototypeOf(el, (global.HTMLPictureElement || global.HTMLElement).prototype); break;
        case "source": Object.setPrototypeOf(el, (global.HTMLSourceElement || global.HTMLElement).prototype); break;
        case "canvas": Object.setPrototypeOf(el, global.HTMLCanvasElement.prototype); break;
        case "script": Object.setPrototypeOf(el, global.HTMLScriptElement.prototype); break;
        case "frame": Object.setPrototypeOf(el, (global.HTMLFrameElement || global.HTMLIFrameElement).prototype); break;
        case "iframe": Object.setPrototypeOf(el, global.HTMLIFrameElement.prototype); break;
        case "embed": Object.setPrototypeOf(el, (global.HTMLEmbedElement || global.HTMLElement).prototype); break;
        case "template": Object.setPrototypeOf(el, global.HTMLTemplateElement.prototype); break;
        case "slot": Object.setPrototypeOf(el, (global.HTMLSlotElement || global.HTMLElement).prototype); break;
        case "details": Object.setPrototypeOf(el, (global.HTMLDetailsElement || global.HTMLElement).prototype); break;
        case "dialog": Object.setPrototypeOf(el, global.HTMLDialogElement ? global.HTMLDialogElement.prototype : global.HTMLElement.prototype); break;
        case "style": Object.setPrototypeOf(el, (global.HTMLStyleElement || global.HTMLElement).prototype); break;
        case "link": Object.setPrototypeOf(el, (global.HTMLLinkElement || global.HTMLElement).prototype); break;
        case "base": Object.setPrototypeOf(el, (global.HTMLBaseElement || global.HTMLElement).prototype); break;
        case "video": Object.setPrototypeOf(el, (global.HTMLVideoElement || global.HTMLMediaElement || global.HTMLElement).prototype); break;
        case "audio": Object.setPrototypeOf(el, (global.HTMLAudioElement || global.HTMLMediaElement || global.HTMLElement).prototype); break;
        case "track": Object.setPrototypeOf(el, (global.HTMLTrackElement || global.HTMLElement).prototype); break;
        case "datalist": Object.setPrototypeOf(el, (global.HTMLDataListElement || global.HTMLElement).prototype); break;
        case "div": Object.setPrototypeOf(el, (global.HTMLDivElement || global.HTMLElement).prototype); break;
        case "h1":
        case "h2":
        case "h3":
        case "h4":
        case "h5":
        case "h6": Object.setPrototypeOf(el, (global.HTMLHeadingElement || global.HTMLElement).prototype); break;
        case "span": Object.setPrototypeOf(el, (global.HTMLSpanElement || global.HTMLElement).prototype); break;
        case "p": Object.setPrototypeOf(el, (global.HTMLParagraphElement || global.HTMLElement).prototype); break;
        case "ul": Object.setPrototypeOf(el, (global.HTMLUListElement || global.HTMLElement).prototype); break;
        case "ol": Object.setPrototypeOf(el, (global.HTMLOListElement || global.HTMLElement).prototype); break;
        case "dl": Object.setPrototypeOf(el, (global.HTMLDListElement || global.HTMLElement).prototype); break;
        case "li": Object.setPrototypeOf(el, (global.HTMLLIElement || global.HTMLElement).prototype); break;
        case "pre": Object.setPrototypeOf(el, (global.HTMLPreElement || global.HTMLElement).prototype); break;
        case "br": Object.setPrototypeOf(el, (global.HTMLBRElement || global.HTMLElement).prototype); break;
        case "hr": Object.setPrototypeOf(el, (global.HTMLHRElement || global.HTMLElement).prototype); break;
        case "body": Object.setPrototypeOf(el, (global.HTMLBodyElement || global.HTMLElement).prototype); break;
        case "frameset": Object.setPrototypeOf(el, (global.HTMLFrameSetElement || global.HTMLElement).prototype); break;
        case "head": Object.setPrototypeOf(el, (global.HTMLHeadElement || global.HTMLElement).prototype); break;
        case "html": Object.setPrototypeOf(el, (global.HTMLHtmlElement || global.HTMLElement).prototype); break;
        case "title": Object.setPrototypeOf(el, (global.HTMLTitleElement || global.HTMLElement).prototype); break;
        case "meta": Object.setPrototypeOf(el, (global.HTMLMetaElement || global.HTMLElement).prototype); break;
        case "table": Object.setPrototypeOf(el, (global.HTMLTableElement || global.HTMLElement).prototype); break;
        case "tr": Object.setPrototypeOf(el, (global.HTMLTableRowElement || global.HTMLElement).prototype); break;
        case "td":
        case "th": Object.setPrototypeOf(el, (global.HTMLTableCellElement || global.HTMLElement).prototype); break;
        case "thead":
        case "tbody":
        case "tfoot": Object.setPrototypeOf(el, (global.HTMLTableSectionElement || global.HTMLElement).prototype); break;
        case "output": Object.setPrototypeOf(el, (global.HTMLOutputElement || global.HTMLElement).prototype); break;
        case "progress": Object.setPrototypeOf(el, (global.HTMLProgressElement || global.HTMLElement).prototype); break;
        case "meter": Object.setPrototypeOf(el, (global.HTMLMeterElement || global.HTMLElement).prototype); break;
        case "marquee": Object.setPrototypeOf(el, (global.HTMLMarqueeElement || global.HTMLElement).prototype); break;
        case "time": Object.setPrototypeOf(el, (global.HTMLTimeElement || global.HTMLElement).prototype); break;
        case "blockquote":
        case "q": Object.setPrototypeOf(el, (global.HTMLQuoteElement || global.HTMLElement).prototype); break;
        case "param": Object.setPrototypeOf(el, (global.HTMLParamElement || global.HTMLElement).prototype); break;
        case "font": Object.setPrototypeOf(el, (global.HTMLFontElement || global.HTMLElement).prototype); break;
        case "abbr":
        case "acronym":
        case "address":
        case "article":
        case "aside":
        case "b":
        case "basefont":
        case "bdi":
        case "bdo":
        case "big":
        case "center":
        case "cite":
        case "code":
        case "dd":
        case "dfn":
        case "dt":
        case "em":
        case "figcaption":
        case "figure":
        case "footer":
        case "header":
        case "hgroup":
        case "i":
        case "kbd":
        case "main":
        case "mark":
        case "nav":
        case "nobr":
        case "noembed":
        case "noframes":
        case "noscript":
        case "plaintext":
        case "rb":
        case "rp":
        case "rt":
        case "rtc":
        case "ruby":
        case "s":
        case "samp":
        case "search":
        case "section":
        case "small":
        case "strike":
        case "strong":
        case "sub":
        case "summary":
        case "sup":
        case "tt":
        case "u":
        case "var":
        case "wbr":
          Object.setPrototypeOf(el, global.HTMLElement.prototype);
          break;
        default:
          if (tag.indexOf("-") !== -1) {
            Object.setPrototypeOf(el, global.HTMLElement.prototype);
          } else {
            Object.setPrototypeOf(el, (global.HTMLUnknownElement || global.HTMLElement).prototype);
          }
          break;
      }
      return el;
    }
    global.upgradeElement = upgradeElement;
    if (typeof globalThis !== "undefined") {
      globalThis.upgradeElement = upgradeElement;
    }

    // 13. Enhance Document prototype and instance
    const docProto = (global.Document && global.Document.prototype) ? global.Document.prototype : null;
    if (docProto) {
      // Inherit from Node
      Object.setPrototypeOf(docProto, Node.prototype);

      if (typeof docProto.getElementsByTagName !== "function") {
        docProto.getElementsByTagName = markNative(function (qualifiedName) {
          if (arguments.length === 0) throw new TypeError("getElementsByTagName: 1 argument required");
          return _makeTagCollection(this, qualifiedName);
        }, "getElementsByTagName");
      }
      if (typeof docProto.getElementsByTagNameNS !== "function") {
        docProto.getElementsByTagNameNS = markNative(function (namespace, localName) {
          if (arguments.length < 2) throw new TypeError("getElementsByTagNameNS: 2 arguments required");
          return _makeTagNSCollection(this, namespace, localName);
        }, "getElementsByTagNameNS");
      }
      if (typeof docProto.getElementsByClassName !== "function") {
        docProto.getElementsByClassName = markNative(function (classNames) {
          if (arguments.length === 0) throw new TypeError("getElementsByClassName: 1 argument required");
          return _makeClassCollection(this, classNames);
        }, "getElementsByClassName");
      }
      docProto.getElementsByName = markNative(function (elementName) {
        if (arguments.length === 0) throw new TypeError("getElementsByName: 1 argument required");
        const targetName = String(elementName);
        const doc = this;
        const getList = function () {
          const list = findInSubtree(doc, function (el) {
            return typeof el.getAttribute === "function" && el.getAttribute("name") === targetName;
          }, false) || [];
          if (typeof upgradeElement === "function") {
            for (let i = 0; i < list.length; i++) list[i] = upgradeElement(list[i]);
          }
          return list;
        };
        return (typeof makeHtmlCollection === "function") ? makeHtmlCollection(getList) : getList();
      }, "getElementsByName");
      if (global.document) global.document.getElementsByName = docProto.getElementsByName;

      // Upgrade document.body / document.head / document.documentElement so HTMLBodyElement/HTMLElement
      // prototype getters (e.g. innerText) are always available even before querySelector is called.
      const docElemProps = ["body", "head", "documentElement"];
      for (let dpIdx = 0; dpIdx < docElemProps.length; dpIdx++) {
        const propName = docElemProps[dpIdx];
        const ownDesc = Object.getOwnPropertyDescriptor(docProto, propName);
        if (ownDesc && typeof ownDesc.get === "function") {
          const origGet = ownDesc.get;
          const origSet = ownDesc.set;
          Object.defineProperty(docProto, propName, {
            get: function () {
              if (this._isJsDocument) {
                const kids = this._children || [];
                let de = null;
                for (let ki = 0; ki < kids.length; ki++) {
                  if (kids[ki] && kids[ki].nodeType === 1) { de = kids[ki]; break; }
                }
                if (propName === "documentElement") return de ? upgradeElement(de) : null;
                if (!de) return null;
                const deKids = de._children || (de.children ? Array.from(de.children) : []);
                for (let ki = 0; ki < deKids.length; ki++) {
                  const k = deKids[ki];
                  if (!k || k.nodeType !== 1) continue;
                  const tn = String(k.localName || k.tagName || "").toLowerCase();
                  if (propName === "head" && tn === "head") return upgradeElement(k);
                  if (propName === "body" && (tn === "body" || tn === "frameset")) return upgradeElement(k);
                }
                return null;
              }
              return upgradeElement(origGet.call(this));
            },
            set: propName === "body" ? function (val) {
              const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
              if (val === null) {
                throw new DOMEx("Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
              }
              if (!val || typeof val !== "object" || val.nodeType === undefined) {
                throw new TypeError("Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
              }
              if (val.nodeType !== 1) {
                throw new TypeError("Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
              }
              const tag = String(val.localName || val.tagName || "").toLowerCase();
              if (tag !== "body" && tag !== "frameset") {
                throw new DOMEx("Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
              }
              const current = this.body;
              if (current === val) return;
              const de = this.documentElement;
              if (!de) {
                throw new DOMEx("Failed to set the 'body' property on 'Document': No documentElement.", "HierarchyRequestError");
              }
              if (current && current.parentNode === de) {
                de.replaceChild(val, current);
              } else {
                de.appendChild(val);
              }
            } : origSet,
            configurable: true,
            enumerable: ownDesc.enumerable !== false,
          });
        }
      }

      // Include document.doctype in document.firstChild and document.childNodes per DOM spec
      const origDoctypeDesc = Object.getOwnPropertyDescriptor(docProto, "doctype");
      if (origDoctypeDesc && origDoctypeDesc.get) {
        const origDoctypeGet = origDoctypeDesc.get;
        Object.defineProperty(docProto, "doctype", {
          get: function () {
            const dt = origDoctypeGet.call(this);
            if (!dt || !dt.name) return null;
            if (!dt._capsurfDtNormalized) {
              try { dt._capsurfDtNormalized = true; } catch (e) {}
              try { if (typeof dt.nodeType !== "number") Object.defineProperty(dt, "nodeType", { value: 10, writable: true, configurable: true }); } catch (e) {}
              try { if (!dt.nodeName) Object.defineProperty(dt, "nodeName", { value: dt.name, writable: true, configurable: true }); } catch (e) {}
              const docRef = this;
              try { Object.defineProperty(dt, "parentNode", { value: docRef, writable: true, configurable: true }); } catch (e) {}
              try { Object.defineProperty(dt, "ownerDocument", { value: docRef, writable: true, configurable: true }); } catch (e) {}
              try { Object.defineProperty(dt, "previousSibling", { value: null, writable: true, configurable: true }); } catch (e) {}
              try {
                let _dtNextSib = docRef.documentElement || null;
                Object.defineProperty(dt, "nextSibling", {
                  get: function () { return _dtNextSib !== undefined ? _dtNextSib : (docRef.documentElement || null); },
                  set: function (v) { _dtNextSib = v; },
                  configurable: true,
                });
              } catch (e) {}
            }
            return dt;
          },
          configurable: true,
          enumerable: true,
        });
      }
      const origDocFirstChildDesc = Object.getOwnPropertyDescriptor(docProto, "firstChild")
        || Object.getOwnPropertyDescriptor(Node.prototype, "firstChild");
      const origDocFirstChildGet = origDocFirstChildDesc && origDocFirstChildDesc.get;
      Object.defineProperty(docProto, "firstChild", {
        get: function () {
          if (this._isJsDocument) {
            const kids = this._children || [];
            return kids.length > 0 ? kids[0] : (this.doctype || null);
          }
          const orig = origDocFirstChildGet ? origDocFirstChildGet.call(this) : null;
          const dt = this.doctype;
          if (dt && (!orig || orig.nodeType !== 10)) {
            return dt;
          }
          return orig;
        },
        configurable: true,
        enumerable: true,
      });

      const origDocLastChildDesc = Object.getOwnPropertyDescriptor(docProto, "lastChild")
        || Object.getOwnPropertyDescriptor(Node.prototype, "lastChild");
      const origDocLastChildGet = origDocLastChildDesc && origDocLastChildDesc.get;
      Object.defineProperty(docProto, "lastChild", {
        get: function () {
          if (this._isJsDocument) {
            const kids = this._children || [];
            return kids.length > 0 ? kids[kids.length - 1] : (this.doctype || null);
          }
          const orig = origDocLastChildGet ? origDocLastChildGet.call(this) : null;
          return orig || this.documentElement || this.doctype || null;
        },
        configurable: true,
        enumerable: true,
      });

      const origDocChildNodesDesc = Object.getOwnPropertyDescriptor(docProto, "childNodes")
        || Object.getOwnPropertyDescriptor(Node.prototype, "childNodes");
      const origDocChildNodesGet = origDocChildNodesDesc && origDocChildNodesDesc.get;
      Object.defineProperty(docProto, "childNodes", {
        get: function () {
          if (this._isJsDocument) {
            return new NodeList(this._children || []);
          }
          const orig = origDocChildNodesGet ? origDocChildNodesGet.call(this) : null;
          const arr = orig ? Array.from(orig) : [];
          const dt = this.doctype;
          if (dt && (arr.length === 0 || arr[0].nodeType !== 10)) {
            arr.unshift(dt);
          }
          return new NodeList(arr);
        },
        configurable: true,
        enumerable: true,
      });

      const origDocCompatModeDesc = Object.getOwnPropertyDescriptor(docProto, "compatMode");
      const origDocCompatModeGet = origDocCompatModeDesc && origDocCompatModeDesc.get;
      Object.defineProperty(docProto, "compatMode", {
        get: markNative(function compatMode() {
          const ct = this && (this._contentType || this.contentType);
          if (ct && String(ct).toLowerCase() !== "text/html") {
            return "CSS1Compat";
          }
          const url = this && (this.URL || this.documentURI || (this === global.document && global.location ? global.location.href : ""));
          if (url) {
            const path = String(url).split("?")[0].split("#")[0].toLowerCase();
            if (path.endsWith(".xhtml") || path.endsWith(".xht") || path.endsWith(".xml") || path.endsWith(".svg")) {
              return "CSS1Compat";
            }
          }
          if (origDocCompatModeGet) return origDocCompatModeGet.call(this);
          return "CSS1Compat";
        }, "get compatMode"),
        configurable: true,
        enumerable: true,
      });

      if (docProto.createElement) {
        const origCreateElement = docProto.createElement;
        global.__capsurf_createRawElement = function (doc, tagName) {
          const d = doc || global.document;
          if (!d) return null;
          let el = origCreateElement.call(d, tagName);
          if (el) {
            const docContentType = d && d.contentType;
            const isHtmlDoc = !docContentType || docContentType === "text/html";
            if (isHtmlDoc) {
              el._namespaceURI = "http://www.w3.org/1999/xhtml";
              try {
                Object.defineProperty(el, "namespaceURI", {
                  value: "http://www.w3.org/1999/xhtml",
                  writable: true,
                  configurable: true,
                  enumerable: true,
                });
              } catch (_) {}
              const lowerTag = String(tagName).replace(/[A-Z]/g, (c) => String.fromCharCode(c.charCodeAt(0) + 32));
              el._qname = lowerTag;
              el._localNameOverride = lowerTag;
              el._prefix = null;
            } else {
              el._namespaceURI = null;
              try {
                Object.defineProperty(el, "namespaceURI", {
                  value: null,
                  writable: true,
                  configurable: true,
                  enumerable: true,
                });
              } catch (_) {}
              const rawTag = String(tagName);
              el._qname = rawTag;
              el._localNameOverride = rawTag;
              el._prefix = null;
            }
            el = upgradeElement(el);
          }
          return el;
        };
        docProto.createElement = function (tagName) {
          const options = arguments.length > 1 ? arguments[1] : undefined;
          const rawTag = String(tagName);
          const docContentType = this && this.contentType;
          const isHtmlDoc = (this && this._isHtml !== undefined)
            ? Boolean(this._isHtml)
            : (!docContentType || docContentType === "text/html");
          if (!isHtmlDoc) {
            if (typeof isXmlName === "function" && !isXmlName(rawTag)) {
              const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
              throw new DOMEx("Failed to execute 'createElement' on 'Document': The tag name provided ('" + rawTag + "') is not a valid name.", "InvalidCharacterError");
            }
          }
          let el = origCreateElement.call(this, tagName);
          if (!el && this && this !== global.document && global.document) {
            el = origCreateElement.call(global.document, tagName);
            if (el) {
              try { el.ownerDocument = this; } catch (_) {}
            }
          }
          if (el) {
            if (isHtmlDoc) {
              el._namespaceURI = "http://www.w3.org/1999/xhtml";
              try {
                Object.defineProperty(el, "namespaceURI", {
                  value: "http://www.w3.org/1999/xhtml",
                  writable: true,
                  configurable: true,
                  enumerable: true,
                });
              } catch (_) {}
              const lowerTag = rawTag.replace(/[A-Z]/g, (c) => String.fromCharCode(c.charCodeAt(0) + 32));
              el._qname = lowerTag;
              el._localNameOverride = lowerTag;
              el._prefix = null;
            } else {
              const HTML_NS = "http://www.w3.org/1999/xhtml";
              const xmlNs = (this && this._createElementNs === HTML_NS) ? HTML_NS : null;
              el._namespaceURI = xmlNs;
              el._prefix = null;
              el._qname = rawTag;
              el._viaNS = false;
              el._xmlOwned = true;
              el._localNameOverride = rawTag;
              try {
                Object.defineProperty(el, "namespaceURI", {
                  value: xmlNs,
                  writable: true,
                  configurable: true,
                  enumerable: true,
                });
              } catch (_) {}
            }
            const isOpt = (options && typeof options === "object" && options.is !== undefined && options.is !== null) ? String(options.is) : null;
            el._isValue = isOpt;
            if (isOpt !== null && typeof el.setAttribute === "function") {
              try { el.setAttribute("is", isOpt); } catch (_) {}
            }
            const tag = rawTag.toLowerCase();
            const getDef = typeof globalThis !== "undefined" ? globalThis.__capsurf_getCustomElementDefinition : null;
            let def = null;
            if (isHtmlDoc && typeof getDef === "function") {
              if (isOpt !== null) {
                const extDef = getDef(isOpt);
                if (extDef && extDef.extendsTag === tag) def = extDef;
              } else {
                const autoDef = getDef(tag);
                if (autoDef && !autoDef.extendsTag) def = autoDef;
              }
            }
            const Ctor = def ? def.constructor : null;
            if (Ctor && typeof Ctor === "function" && !Ctor.prototype.isPrototypeOf(el)) {
              upgradedElementsSet.add(el);
              if (typeof globalThis.upgradeCustomElement === "function") {
                globalThis.upgradeCustomElement(el, Ctor, { tagName: def.name });
              } else {
                Object.setPrototypeOf(el, Ctor.prototype);
                const HEl = global.HTMLElement || (typeof HTMLElement !== "undefined" ? HTMLElement : null);
                if (HEl) HEl._upgradeTarget = el;
                try { new Ctor(); } catch (e) {} finally { if (HEl) HEl._upgradeTarget = null; }
              }
            }
          }
          el = upgradeElement(el);
          if (el && String(tagName).toLowerCase() === "script") {
            if (typeof globalThis !== "undefined" && globalThis.__capsurf_markScriptForceAsync) {
              globalThis.__capsurf_markScriptForceAsync(el);
            }
          }
          return el;
        };
        markNative(docProto.createElement, "createElement");
        global.__capsurf_native_createElement = docProto.createElement;
        if (typeof docProto.createDocumentFragment === "function") {
          const origCreateDocumentFragment = docProto.createDocumentFragment;
          docProto.createDocumentFragment = markNative(function () {
            if (this && this._isJsDocument && typeof DocumentFragment === "function") {
              const frag = new DocumentFragment();
              frag.ownerDocument = this;
              return frag;
            }
            const frag = origCreateDocumentFragment.call(this);
            if (!frag && this && this !== global.document && global.document) {
              const f2 = origCreateDocumentFragment.call(global.document);
              if (f2) { try { f2.ownerDocument = this; } catch (_) {} }
              return f2;
            }
            return frag;
          }, "createDocumentFragment");
          global.__capsurf_native_createDocumentFragment = docProto.createDocumentFragment;
        }
        if (typeof docProto.createTextNode === "function") {
          const origCreateTextNode = docProto.createTextNode;
          docProto.createTextNode = markNative(function (data) {
            if (arguments.length < 1) {
              throw new TypeError("Failed to execute 'createTextNode' on 'Document': 1 argument required, but only 0 present.");
            }
            const str = String(data);
            if (this && this._isJsDocument && typeof Text === "function") {
              const tn = new Text(str);
              tn.ownerDocument = this;
              return tn;
            }
            const tn = origCreateTextNode.call(this, str);
            if (!tn && this && this !== global.document && global.document) {
              const t2 = origCreateTextNode.call(global.document, str);
              if (t2) { try { t2.ownerDocument = this; } catch (_) {} }
              return t2;
            }
            return tn;
          }, "createTextNode");
          global.__capsurf_native_createTextNode = docProto.createTextNode;
          try {
            if (global.document && global.Text && global.Text.prototype) {
              const sampleText = docProto.createTextNode.call(global.document, "");
              const nativeTextProto = Object.getPrototypeOf(sampleText);
              if (nativeTextProto && nativeTextProto !== global.Text.prototype && !nativeTextProto.__capsurfPatched) {
                nativeTextProto.__capsurfPatched = true;
                const wtDesc = Object.getOwnPropertyDescriptor(global.Text.prototype, "wholeText");
                if (wtDesc && !Object.getOwnPropertyDescriptor(nativeTextProto, "wholeText")) {
                  Object.defineProperty(nativeTextProto, "wholeText", wtDesc);
                }
                if (typeof nativeTextProto.splitText !== "function" && typeof global.Text.prototype.splitText === "function") {
                  nativeTextProto.splitText = global.Text.prototype.splitText;
                }
                const origTagDesc = Object.getOwnPropertyDescriptor(nativeTextProto, "tagName");
                if (origTagDesc && origTagDesc.get) {
                  const origTagGet = origTagDesc.get;
                  Object.defineProperty(nativeTextProto, "tagName", {
                    get: function () {
                      if (this.nodeType !== 1) return undefined;
                      return origTagGet.call(this);
                    },
                    configurable: true,
                  });
                } else {
                  Object.defineProperty(nativeTextProto, "tagName", {
                    get: function () { return undefined; },
                    configurable: true,
                  });
                }
                if (global.CharacterData && global.CharacterData.prototype) {
                  Object.defineProperty(nativeTextProto, "data", {
                    get: function () {
                      if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                        if (this._data !== undefined) return this._data;
                        const tc = this.textContent;
                        return typeof tc === "string" ? tc : "";
                      }
                      return undefined;
                    },
                    set: function (v) {
                      if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                        const s = v === null ? "" : String(v);
                        this._data = s;
                        this.textContent = s;
                      }
                    },
                    configurable: true,
                  });
                  Object.defineProperty(nativeTextProto, "nodeValue", {
                    get: function () {
                      if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                        return this.data;
                      }
                      return null;
                    },
                    set: function (v) {
                      if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                        this.data = v === null || v === undefined ? "" : String(v);
                      }
                    },
                    configurable: true,
                  });
                  const origTextContentDesc = Object.getOwnPropertyDescriptor(nativeTextProto, "textContent") ||
                    (global.Node && global.Node.prototype ? Object.getOwnPropertyDescriptor(global.Node.prototype, "textContent") : null);
                  if (origTextContentDesc && origTextContentDesc.get && origTextContentDesc.set) {
                    const origTcGet = origTextContentDesc.get;
                    const origTcSet = origTextContentDesc.set;
                    Object.defineProperty(nativeTextProto, "textContent", {
                      get: function () {
                        if (this._data !== undefined) return this._data;
                        return origTcGet.call(this);
                      },
                      set: function (v) {
                        const s = v === null || v === undefined ? "" : String(v);
                        this._data = s;
                        origTcSet.call(this, s);
                      },
                      configurable: true,
                    });
                  }
                  if (!Object.getOwnPropertyDescriptor(nativeTextProto, "length")) {
                    Object.defineProperty(nativeTextProto, "length", {
                      get: function () {
                        if (this.nodeType === 3 || this.nodeType === 4 || this.nodeType === 8) {
                          const d = this.data;
                          return typeof d === "string" ? d.length : 0;
                        }
                        return undefined;
                      },
                      configurable: true,
                    });
                  }
                  for (const cdMethod of ["substringData", "appendData", "insertData", "deleteData", "replaceData"]) {
                    if (typeof nativeTextProto[cdMethod] !== "function" && typeof global.CharacterData.prototype[cdMethod] === "function") {
                      nativeTextProto[cdMethod] = global.CharacterData.prototype[cdMethod];
                    }
                  }
                  const pesDesc = Object.getOwnPropertyDescriptor(global.CharacterData.prototype, "previousElementSibling");
                  if (pesDesc && !Object.getOwnPropertyDescriptor(nativeTextProto, "previousElementSibling")) {
                    Object.defineProperty(nativeTextProto, "previousElementSibling", pesDesc);
                  }
                  const nesDesc = Object.getOwnPropertyDescriptor(global.CharacterData.prototype, "nextElementSibling");
                  if (nesDesc && !Object.getOwnPropertyDescriptor(nativeTextProto, "nextElementSibling")) {
                    Object.defineProperty(nativeTextProto, "nextElementSibling", nesDesc);
                  }
                }
              }
            }
          } catch (e) {}
        }
        if (typeof docProto.createComment === "function") {
          const origCreateComment = docProto.createComment;
          docProto.createComment = markNative(function (data) {
            if (arguments.length < 1) {
              throw new TypeError("Failed to execute 'createComment' on 'Document': 1 argument required, but only 0 present.");
            }
            const str = String(data);
            if (this && this._isJsDocument && typeof Comment === "function") {
              const cm = new Comment(str);
              cm.ownerDocument = this;
              return cm;
            }
            const cm = origCreateComment.call(this, str);
            if (!cm && this && this !== global.document && global.document) {
              const c2 = origCreateComment.call(global.document, str);
              if (c2) { try { c2.ownerDocument = this; } catch (_) {} }
              return c2;
            }
            return cm;
          }, "createComment");
          global.__capsurf_native_createComment = docProto.createComment;
        }
        if (true) {
          docProto.createEvent = markNative(function (iface) {
            if (arguments.length < 1) {
              throw new TypeError("Failed to execute 'createEvent' on 'Document': 1 argument required, but only 0 present.");
            }
            const key = String(iface).toLowerCase();
            const EventCtor = global.Event;
            let createdEv = null;
            if (key === "beforeunloadevent") {
              const C = global.BeforeUnloadEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "compositionevent") {
              const C = global.CompositionEvent || global.UIEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "textevent") {
              const C = global.TextEvent || global.UIEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "customevent") {
              const C = global.CustomEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "devicemotionevent" || key === "deviceorientationevent" || key === "event" || key === "events" || key === "htmlevents" || key === "svgevents") {
              createdEv = new EventCtor("");
            } else if (key === "dragevent") {
              const C = global.DragEvent || global.MouseEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "focusevent") {
              const C = global.FocusEvent || global.UIEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "hashchangeevent") {
              const C = global.HashChangeEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "keyboardevent" || key === "keyevents") {
              const C = global.KeyboardEvent || global.UIEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "messageevent") {
              const C = global.MessageEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "mouseevent" || key === "mouseevents") {
              const C = global.MouseEvent || global.UIEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "storageevent") {
              const C = global.StorageEvent || EventCtor;
              createdEv = new C("");
            } else if (key === "touchevent" || key === "uievent" || key === "uievents") {
              const C = global.UIEvent || EventCtor;
              createdEv = new C("");
            }
            if (createdEv) {
              const evSt = typeof _eventState !== "undefined" ? _eventState.get(createdEv) : null;
              if (evSt) evSt.initialized = false;
              return createdEv;
            }
            throw new DOMException("The operation is not supported.", "NotSupportedError");
          }, "createEvent");
        }
        if (typeof docProto.createCDATASection !== "function") {
          docProto.createCDATASection = markNative(function (data) {
            if (arguments.length < 1) {
              throw new TypeError("Failed to execute 'createCDATASection' on 'Document': 1 argument required, but only 0 present.");
            }
            const s = String(data);
            if (s.includes("]]>")) {
              throw new DOMException("String contains an invalid character", "InvalidCharacterError");
            }
            const isHtml = this.contentType === "text/html" || (!this.contentType && this === global.document);
            if (isHtml) {
              throw new DOMException("This operation is not supported for HTML documents.", "NotSupportedError");
            }
            const node = new CDATASection(s);
            node.ownerDocument = this;
            return node;
          }, "createCDATASection");
        }
        docProto.createProcessingInstruction = markNative(function (target, data) {
          if (arguments.length < 2) {
            throw new TypeError("Failed to execute 'createProcessingInstruction' on 'Document': 2 arguments required.");
          }
          const t = String(target);
          const d = String(data);
          if (!/^[A-Za-z_\xC0-\uFFFF][A-Za-z0-9._:\xC0-\uFFFF-]*$/.test(t) || d.includes("?>")) {
            throw new DOMException("String contains an invalid character", "InvalidCharacterError");
          }
          const node = new ProcessingInstruction(t, d);
          node.ownerDocument = this;
          return node;
        }, "createProcessingInstruction");
        if (global.document) {
          global.document.createElement = docProto.createElement;
          if (typeof global.document.createEvent !== "function") {
            global.document.createEvent = docProto.createEvent;
          }
          if (typeof global.document.createCDATASection !== "function") {
            global.document.createCDATASection = docProto.createCDATASection;
          }
          global.document.createProcessingInstruction = docProto.createProcessingInstruction;
        }
      }

      const origCreateElement = docProto.createElement;
      const origCreateElementNS = docProto.createElementNS || function (ns, tagName) {
        let el = origCreateElement ? origCreateElement.call(this, tagName) : null;
        if (!el) {
          el = Object.create(global.Element ? global.Element.prototype : Object.prototype);
          el.localName = String(tagName).toLowerCase();
          el.tagName = String(tagName).toUpperCase();
        }
        return el;
      };
      docProto.createElementNS = function (ns, tagName) {
        const nsVal = (ns !== undefined && ns !== null && String(ns) !== "") ? String(ns) : null;
        const qName = String(tagName);
        const colon = qName.indexOf(":");
        const prefixVal = colon !== -1 ? qName.slice(0, colon) : null;
        const localVal = colon !== -1 ? qName.slice(colon + 1) : qName;
        const isHtmlNs = nsVal === "http://www.w3.org/1999/xhtml";
        const desiredTagName = isHtmlNs ? qName.replace(/[a-z]/g, (c) => String.fromCharCode(c.charCodeAt(0) - 32)) : qName;
        let el = origCreateElementNS.call(this, ns, tagName);
        if (!el && this && this !== global.document && global.document) {
          el = origCreateElementNS.call(global.document, ns, tagName);
          if (el) {
            try { el.ownerDocument = this; } catch (_) {}
          }
        }
        if (el) {
          el._namespaceURI = nsVal;
          el._prefix = prefixVal;
          el._qname = qName;
          el._viaNS = true;
          el._localNameOverride = localVal;
          try {
            Object.defineProperty(el, "namespaceURI", {
              value: nsVal,
              writable: true,
              configurable: true,
              enumerable: true,
            });
          } catch (e) {
            try { el.namespaceURI = nsVal; } catch (e2) {}
          }
          if (!isHtmlNs || prefixVal !== null || localVal !== localVal.toLowerCase()) {
            upgradedElementsSet.delete(el);
            const nonHtmlNid = typeof el._nid === "number" ? el._nid : (typeof el._id === "number" ? el._id : -1);
            if (nonHtmlNid > 0 && global.__capsurf_upgradedCustomNodeIds) {
              global.__capsurf_upgradedCustomNodeIds.delete(nonHtmlNid);
            }
            if (!isHtmlNs && global.Element && global.Element.prototype) {
              Object.setPrototypeOf(el, global.Element.prototype);
            } else if (isHtmlNs && prefixVal !== null) {
              upgradeElement(el);
            } else if (isHtmlNs && global.HTMLUnknownElement && global.HTMLUnknownElement.prototype) {
              Object.setPrototypeOf(el, global.HTMLUnknownElement.prototype);
            }
            if (nsVal === "http://www.w3.org/2000/svg") {
              el = upgradeElement(el);
            }
          }
        }
        if (el && isHtmlNs && localVal === localVal.toLowerCase()) {
          const tag = localVal;
          const registry = global.customElements || (typeof customElements !== "undefined" ? customElements : null);
          const Ctor = (registry && registry.get) ? registry.get(tag) : null;
          if (Ctor && typeof Ctor === "function" && !Ctor.prototype.isPrototypeOf(el)) {
            upgradedElementsSet.add(el);
            if (typeof globalThis.upgradeCustomElement === "function") {
              globalThis.upgradeCustomElement(el, Ctor, { tagName: tag });
            } else {
              Object.setPrototypeOf(el, Ctor.prototype);
              const HEl = global.HTMLElement || (typeof HTMLElement !== "undefined" ? HTMLElement : null);
              if (HEl) HEl._upgradeTarget = el;
              try { new Ctor(); } catch (e) {} finally { if (HEl) HEl._upgradeTarget = null; }
            }
          }
          el = upgradeElement(el);
        }
        if (el && isHtmlNs && localVal === "script") {
          if (typeof globalThis !== "undefined" && globalThis.__capsurf_markScriptForceAsync) {
            globalThis.__capsurf_markScriptForceAsync(el);
          }
        }
        return el;
      };
      markNative(docProto.createElementNS, "createElementNS");
      global.__capsurf_native_createElementNS = docProto.createElementNS;
      if (global.document) {
        global.document.createElementNS = docProto.createElementNS;
      }

      if (typeof docProto.adoptNode !== "function") {
        docProto.adoptNode = markNative(function (node) {
          if (!node || typeof node !== "object") return node;
          if (node.nodeType === 9) {
            if (typeof DOMException !== "undefined") {
              throw new DOMException("Failed to execute 'adoptNode' on 'Document': The node provided is of type 'DOCUMENT_NODE', which may not be adopted.", "NotSupportedError");
            }
            const err = new Error("NotSupportedError");
            err.name = "NotSupportedError";
            throw err;
          }
          if ((typeof ShadowRoot === "function" && node instanceof ShadowRoot) || (node.nodeType === 11 && node.host !== undefined && node.mode !== undefined)) {
            if (typeof DOMException !== "undefined") {
              throw new DOMException("Failed to execute 'adoptNode' on 'Document': The node provided is a shadow root, which may not be adopted.", "HierarchyRequestError");
            }
            const err = new Error("Failed to execute 'adoptNode' on 'Document': The node provided is a shadow root, which may not be adopted.");
            err.name = "HierarchyRequestError";
            throw err;
          }
          const oldDoc = node.ownerDocument || null;
          const newDoc = this;
          if (node.parentNode && typeof node.parentNode.removeChild === "function") {
            try { node.parentNode.removeChild(node); } catch (e) {}
          }
          function adoptSubtree(n) {
            if (!n || typeof n !== "object") return;
            try {
              Object.defineProperty(n, "ownerDocument", { value: newDoc, writable: true, configurable: true });
            } catch (e) {
              try { n.ownerDocument = newDoc; } catch (e2) {}
            }
            if (n.nodeType === 1) {
              const attrs = n.attributes;
              if (attrs && attrs.length) {
                for (let ai = 0; ai < attrs.length; ai++) {
                  const a = attrs[ai];
                  if (a && typeof a === "object") {
                    try {
                      Object.defineProperty(a, "ownerDocument", { value: newDoc, writable: true, configurable: true });
                    } catch (e) {
                      try { a.ownerDocument = newDoc; } catch (e2) {}
                    }
                  }
                }
              }
              if (oldDoc !== newDoc && typeof n.adoptedCallback === "function") {
                try { n.adoptedCallback(oldDoc, newDoc); } catch (e) {}
              }
            }
            const kids = n.childNodes || n._children;
            if (kids && kids.length) {
              for (let i = 0; i < kids.length; i++) {
                adoptSubtree(kids[i]);
              }
            }
          }
          adoptSubtree(node);
          return node;
        }, "adoptNode");
        if (global.document && !global.document.adoptNode) {
          global.document.adoptNode = docProto.adoptNode;
        }
      }

      const isInShadowTree = (node) => {
        let cur = node;
        while (cur) {
          if (cur.nodeType === 11 && cur.host) return true;
          cur = cur.parentNode;
        }
        return false;
      };
      const findLightElementById = (root, targetId) => {
        if (!root) return null;
        const kids = (!root._isJsDocument && typeof root._nid === "number" && root._nid > 0 && root.childNodes)
          ? root.childNodes
          : (Array.isArray(root._children) ? root._children : (root._children || root.childNodes));
        if (!kids) return null;
        for (let i = 0; i < kids.length; i++) {
          const k = kids[i];
          if (!k || k.nodeType !== 1) continue;
          const attrId = (typeof k.getAttribute === "function") ? k.getAttribute("id") : null;
          const kid = (attrId !== null && attrId !== undefined) ? attrId : (typeof k.id === "string" ? k.id : "");
          if (kid === targetId) return k;
          const found = findLightElementById(k, targetId);
          if (found) return found;
        }
        return null;
      };

      if (docProto.getElementById) {
        const origGetElementById = docProto.getElementById;
        docProto.getElementById = function (id) {
          let raw = (this._isJsDocument || this._capsurfIdDirty)
            ? findLightElementById(this.documentElement || this, String(id))
            : origGetElementById.call(this, id);
          if (raw && isInShadowTree(raw)) {
            raw = findLightElementById(this.documentElement || this, String(id));
          }
          const el = upgradeElement(raw);
          if (el && typeof global.__capsurf_setLastQueriedNode === "function") {
            global.__capsurf_setLastQueriedNode(el);
          }
          return el;
        };
        markNative(docProto.getElementById, "getElementById");
        if (global.document && Object.prototype.hasOwnProperty.call(global.document, "getElementById")) {
          try { global.document.getElementById = docProto.getElementById; } catch (e) {}
        }
      }

      const checkDirSelector = (selStr) => {
        const str = String(selStr || "");
        const re = /:dir\(([^)]*)\)/gi;
        let m;
        while ((m = re.exec(str)) !== null) {
          if (!/^\s*[a-zA-Z_-][a-zA-Z0-9_-]*\s*$/.test(m[1])) {
            throw new DOMException("The provided selector is invalid.", "SyntaxError");
          }
        }
      };
      try {
        Object.defineProperty(docProto, "tagName", {
          get: function () { return undefined; },
          configurable: true,
        });
      } catch (_) {}

      if (docProto.querySelector) {
        const origQuerySelector = docProto.querySelector;
        docProto.querySelector = function (sel) {
          checkDirSelector(sel);
          if ((this._isJsDocument || this._capsurfIdDirty) && typeof sel === "string") {
            const idm = /^#([a-zA-Z_-][a-zA-Z0-9_-]*)$/.exec(sel.trim());
            if (idm && typeof this.getElementById === "function") {
              return this.getElementById(idm[1]);
            }
          }
          let raw = origQuerySelector.call(this, sel);
          if (raw && isInShadowTree(raw) && docProto.querySelectorAll) {
            const all = docProto.querySelectorAll.call(this, sel);
            raw = all && all.length ? all[0] : null;
          }
          const el = upgradeElement(raw);
          if (el && typeof global.__capsurf_setLastQueriedNode === "function") {
            global.__capsurf_setLastQueriedNode(el);
          }
          return el;
        };
        markNative(docProto.querySelector, "querySelector");
      }

      if (docProto.querySelectorAll) {
        const origQuerySelectorAll = docProto.querySelectorAll;
        docProto.querySelectorAll = function (sel) {
          checkDirSelector(sel);
          if (typeof sel === "string" && /:(disabled|enabled|read-write|read-only)\b/i.test(sel) &&
              typeof findInSubtree === "function" && typeof matchesElementSelector === "function") {
            const rootEl = this.documentElement || this;
            const matched = findInSubtree(rootEl, function (el) {
              return matchesElementSelector(el, sel, rootEl, true);
            }, false) || [];
            const upgraded = [];
            for (let i = 0; i < matched.length; i++) {
              if (!isInShadowTree(matched[i])) upgraded.push(upgradeElement(matched[i]));
            }
            return typeof NodeList === "function" ? new NodeList(upgraded) : upgraded;
          }
          const nodes = origQuerySelectorAll.call(this, sel);
          if (nodes && nodes.length) {
            let hasShadow = false;
            for (let i = 0; i < nodes.length; i++) {
              if (isInShadowTree(nodes[i])) { hasShadow = true; break; }
            }
            if (hasShadow) {
              const filtered = [];
              for (let i = 0; i < nodes.length; i++) {
                if (!isInShadowTree(nodes[i])) {
                  filtered.push(upgradeElement(nodes[i]));
                }
              }
              return typeof NodeList === "function" ? new NodeList(filtered) : filtered;
            }
            for (let i = 0; i < nodes.length; i++) upgradeElement(nodes[i]);
          }
          return nodes;
        };
        markNative(docProto.querySelectorAll, "querySelectorAll");
      }


      docProto.createRange = markNative(function () {
        return new Range(this);
      }, "createRange");

      const origDocOpenFn = docProto.open;
      docProto.open = markNative(function () {
        if (typeof globalThis !== "undefined" && globalThis.__capsurf_throwOnDynamicMarkupInsertionDepth > 0) {
          throw new DOMException("Failed to execute 'open' on 'Document': Cannot call open() during custom element reactions.", "InvalidStateError");
        }
        this._reopened = true;
        if (this._writeAnchors && typeof this._writeAnchors.clear === "function") {
          this._writeAnchors.clear();
        }
        if (origDocOpenFn) return origDocOpenFn.apply(this, arguments);
        return this;
      }, "open");
      const origDocCloseFn = docProto.close;
      docProto.close = markNative(function () {
        if (typeof globalThis !== "undefined" && globalThis.__capsurf_throwOnDynamicMarkupInsertionDepth > 0) {
          throw new DOMException("Failed to execute 'close' on 'Document': Cannot call close() during custom element reactions.", "InvalidStateError");
        }
        this._reopened = false;
        if (this._writeAnchors && typeof this._writeAnchors.clear === "function") {
          this._writeAnchors.clear();
        }
        if (origDocCloseFn) return origDocCloseFn.apply(this, arguments);
      }, "close");
      if (global.document) {
        global.document.open = docProto.open;
        global.document.close = docProto.close;
      }
      if (!docProto.write) {
        const writtenQueue = [];
        let writtenRunning = false;
        let writtenInWriter = false;

        function flushWrittenQueue() {
          if (writtenRunning) return;
          if (writtenQueue.length === 0) {
            global.__capsurf_written_script_queue_pending = false;
            if (typeof global.__capsurf_flush_deferred_lifecycle === "function") {
              global.__capsurf_flush_deferred_lifecycle();
            }
            return;
          }
          const head = writtenQueue[0];
          if (head.kind === "external") {
            if (!head.ready) {
              return;
            }
            writtenQueue.shift();
            writtenRunning = true;
            const prevInWriter = writtenInWriter;
            writtenInWriter = true;
            const savedQueue = writtenQueue.splice(0, writtenQueue.length);
            try {
              if (head.code) {
                (1, eval)(head.code);
              }
            } catch (e) {
              if (typeof console !== "undefined" && console.error) console.error(e);
            } finally {
              for (let si = 0; si < savedQueue.length; si++) {
                writtenQueue.push(savedQueue[si]);
              }
              writtenInWriter = prevInWriter;
              writtenRunning = false;
            }
            flushWrittenQueue();
            return;
          }
          if (head.kind === "inline") {
            writtenQueue.shift();
            writtenRunning = true;
            const prevInWriter = writtenInWriter;
            writtenInWriter = true;
            const savedQueue = writtenQueue.splice(0, writtenQueue.length);
            try {
              if (head.code) {
                (1, eval)(head.code);
              }
            } catch (e) {
              if (typeof console !== "undefined" && console.error) console.error(e);
            } finally {
              for (let si = 0; si < savedQueue.length; si++) {
                writtenQueue.push(savedQueue[si]);
              }
              writtenInWriter = prevInWriter;
              writtenRunning = false;
            }
            flushWrittenQueue();
          }
        }

        function enqueueWrittenScripts(markup, doc) {
          const scriptRe = /<script\b([^>]*)>([\s\S]*?)<\/script>/gi;
          const items = [];
          let m;
          while ((m = scriptRe.exec(markup)) !== null) {
            const attrs = m[1] || "";
            const body = m[2] || "";
            const srcMatch = /\bsrc\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i.exec(attrs);
            const src = srcMatch ? (srcMatch[1] !== undefined ? srcMatch[1] : (srcMatch[2] !== undefined ? srcMatch[2] : srcMatch[3])) : null;
            if (src) {
              items.push({ kind: "external", src: src, ready: false, code: "" });
            } else {
              items.push({ kind: "inline", code: body });
            }
          }
          if (items.length === 0) return false;

          for (let i = 0; i < items.length; i++) {
            const item = items[i];
            if (item.kind === "inline" && writtenQueue.length === 0) {
              try {
                if (item.code) (1, eval)(item.code);
              } catch (e) {
                if (typeof console !== "undefined" && console.error) console.error(e);
              }
            } else {
              writtenQueue.push(item);
              global.__capsurf_written_script_queue_pending = true;
              const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) ||
                (typeof globalThis !== "undefined" && globalThis.__capsurf_native_fetch) ||
                (typeof fetch === "function" ? fetch : null);
              if (item.kind === "external" && typeof nativeFetch === "function") {
                (function (entry) {
                  nativeFetch(entry.src)
                    .then(function (res) { return res.text(); })
                    .then(function (txt) {
                      entry.code = txt;
                      entry.ready = true;
                      flushWrittenQueue();
                    })
                    .catch(function () {
                      entry.code = "";
                      entry.ready = true;
                      flushWrittenQueue();
                    });
                })(item);
              }
            }
          }
          if (!writtenInWriter) {
            flushWrittenQueue();
          }
          return true;
        }

        function _resolveWriteInsertionPoint(doc) {
          if (!doc) return null;
          const body = doc.body;
          const script = doc._reopened ? null : (doc._currentScript || doc.currentScript || null);
          const parent = script && script.parentNode ? script.parentNode : null;
          if (
            body &&
            script &&
            parent &&
            (parent === body || (typeof body.contains === "function" && body.contains(parent)))
          ) {
            if (!doc._writeAnchors) doc._writeAnchors = new Map();
            let anchor = doc._writeAnchors.has(script)
              ? (doc._writeAnchors.get(script) || null)
              : (script.nextSibling || null);
            if (anchor && anchor.parentNode !== parent) {
              anchor = script.nextSibling || null;
            }
            doc._writeAnchors.set(script, anchor);
            return { host: parent, before: anchor };
          }
          const host = body || doc.documentElement;
          return host ? { host: host, before: null } : null;
        }

        docProto.write = markNative(function () {
          if (typeof globalThis !== "undefined" && globalThis.__capsurf_throwOnDynamicMarkupInsertionDepth > 0) {
            throw new DOMException("Failed to execute 'write' on 'Document': Cannot call write() during custom element reactions.", "InvalidStateError");
          }
          let markup = "";
          for (let i = 0; i < arguments.length; i++) {
            markup += String(arguments[i]);
          }
          const hadScripts = enqueueWrittenScripts(markup, this);
          const nonScriptMarkup = hadScripts ? markup.replace(/<script\b[^>]*>[\s\S]*?<\/script>/gi, "") : markup;
          if (nonScriptMarkup) {
            const bodyOpenMatch = /<body\b([^>]*)>/i.exec(nonScriptMarkup);
            if (bodyOpenMatch && bodyOpenMatch[1] && this.body && typeof this.body.setAttribute === "function") {
              const attrRe = /([a-zA-Z_:][\w:.-]*)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/g;
              let am;
              while ((am = attrRe.exec(bodyOpenMatch[1])) !== null) {
                this.body.setAttribute(am[1], am[2] !== undefined ? am[2] : (am[3] !== undefined ? am[3] : (am[4] || "")));
              }
            }
            const target = _resolveWriteInsertionPoint(this);
            if (target && target.host && typeof this.createElement === "function") {
              const temp = this.createElement("div");
              temp.innerHTML = nonScriptMarkup;
              while (temp.firstChild) {
                const ch = temp.firstChild;
                try { temp.removeChild(ch); } catch (e) {}
                if (typeof target.host.insertBefore === "function") {
                  target.host.insertBefore(ch, target.before);
                } else {
                  target.host.appendChild(ch);
                }
              }
            }
          }
        }, "write");
        if (global.document) {
          global.document.write = docProto.write;
        }
      } else {
        const origDocWriteFn = docProto.write;
        docProto.write = markNative(function () {
          if (typeof globalThis !== "undefined" && globalThis.__capsurf_throwOnDynamicMarkupInsertionDepth > 0) {
            throw new DOMException("Failed to execute 'write' on 'Document': Cannot call write() during custom element reactions.", "InvalidStateError");
          }
          return origDocWriteFn.apply(this, arguments);
        }, "write");
        if (global.document) {
          global.document.write = docProto.write;
        }
      }
      if (!docProto.writeln) {
        docProto.writeln = markNative(function () {
          let markup = "";
          for (let i = 0; i < arguments.length; i++) {
            markup += String(arguments[i]);
          }
          return this.write(markup + "\n");
        }, "writeln");
        if (global.document) {
          global.document.writeln = docProto.writeln;
        }
      }
      if (typeof ParsedDocument !== "undefined" && ParsedDocument.prototype) {
        if (!ParsedDocument.prototype.open) {
          ParsedDocument.prototype.open = markNative(function () {
            this._reopenActive = true;
            if (this.head && this.head._children) this.head._children.length = 0;
            if (this.body && this.body._children) this.body._children.length = 0;
            return docProto.open.apply(this, arguments);
          }, "open");
        }
        if (!ParsedDocument.prototype.close) {
          ParsedDocument.prototype.close = markNative(function () {
            if (this._reopenActive) {
              this._reopenActive = false;
              const dv = this.defaultView;
              const fe = dv && dv.frameElement;
              if (fe) {
                if (typeof globalThis.__capsurf_fire_iframe_load === "function") {
                  try { globalThis.__capsurf_fire_iframe_load(fe); } catch (e) {}
                }
                const fid = (dv && dv.__capsurf_frame_id) || fe._capsurf_frame_id || "";
                if (fid) {
                  if (!Array.isArray(globalThis.__capsurf_reopen_child_frames)) {
                    globalThis.__capsurf_reopen_child_frames = [];
                  }
                  globalThis.__capsurf_reopen_child_frames.push(String(fid));
                }
              }
            }
            return docProto.close.apply(this, arguments);
          }, "close");
        }
        if (!ParsedDocument.prototype.write) {
          ParsedDocument.prototype.write = docProto.write;
        }
        if (!ParsedDocument.prototype.writeln) {
          ParsedDocument.prototype.writeln = docProto.writeln;
        }
      }

      docProto.createAttribute = markNative(function (localName) {
        const name = String(localName);
        if (!name || /[\t\n\f\r \0=/>]/.test(name)) {
          const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
          const e = new DOMEx("Failed to execute 'createAttribute' on 'Document': The string provided ('" + name + "') is not a valid attribute name.", "InvalidCharacterError");
          try { Object.defineProperty(e, "code", { value: 5, configurable: true }); } catch (_) {}
          throw e;
        }
        const isHtmlDoc = !this.contentType || String(this.contentType).toLowerCase() === "text/html";
        const finalName = isHtmlDoc ? name.toLowerCase() : name;
        const attr = new Attr(finalName, "", null, null, finalName, null);
        attr.ownerDocument = this;
        return attr;
      }, "createAttribute");

      docProto.createAttributeNS = markNative(function (namespace, qualifiedName) {
        const qn = String(qualifiedName);
        const ns = namespace ? String(namespace) : null;
        const colon = qn.indexOf(":");
        const prefix = colon !== -1 ? qn.slice(0, colon) : null;
        const localName = colon !== -1 ? qn.slice(colon + 1) : qn;
        const attr = new Attr(qn, "", null, ns, localName, prefix);
        attr.ownerDocument = this;
        return attr;
      }, "createAttributeNS");

      docProto.createTreeWalker = markNative(function (root, whatToShow, filter) {
        return new TreeWalker(root, whatToShow, filter);
      }, "createTreeWalker");

      docProto.createNodeIterator = markNative(function (root, whatToShow, filter) {
        return new NodeIterator(root, whatToShow, filter);
      }, "createNodeIterator");

      docProto.getSelection = markNative(function () {
        if (!this._selection) this._selection = new Selection(this);
        return this._selection;
      }, "getSelection");

      docProto.getAnimations = markNative(function () {
        return globalThis.__capsurf_animationsFor(this);
      }, "getAnimations");

      if (typeof ParsedDocument !== "undefined" && ParsedDocument.prototype) {
        if (!ParsedDocument.prototype.createAttribute) ParsedDocument.prototype.createAttribute = docProto.createAttribute;
        if (!ParsedDocument.prototype.createAttributeNS) ParsedDocument.prototype.createAttributeNS = docProto.createAttributeNS;
        if (!ParsedDocument.prototype.createTreeWalker) ParsedDocument.prototype.createTreeWalker = docProto.createTreeWalker;
        if (!ParsedDocument.prototype.createNodeIterator) ParsedDocument.prototype.createNodeIterator = docProto.createNodeIterator;
        if (!ParsedDocument.prototype.getSelection) ParsedDocument.prototype.getSelection = docProto.getSelection;
        if (!ParsedDocument.prototype.getAnimations) ParsedDocument.prototype.getAnimations = docProto.getAnimations;
      }

      docProto.hasFocus = markNative(function () {
        return true;
      }, "hasFocus");
      if (global.document && typeof global.document.hasFocus !== "function") {
        global.document.hasFocus = docProto.hasFocus;
      }

      if (true) {
        docProto.append = function (...nodes) {
          const converted = [];
          for (const n of nodes) {
            let node;
            if (n && typeof n === "object" && typeof n.nodeType === "number") {
              node = n;
            } else if (typeof document !== "undefined" && document.createTextNode) {
              node = document.createTextNode(String(n));
            } else {
              node = new Text(String(n));
            }
            converted.push(node);
          }
          if (typeof _validateDocumentChildren === "function") {
            const existing = Array.from(this.childNodes || []);
            _validateDocumentChildren(existing.concat(converted));
          }
          if (converted.length > 0) {
            this.appendChild(convertNodesToFragment(converted, this));
          }
        };
        markNative(docProto.append, "append");
      }
      if (true) {
        docProto.prepend = function (...nodes) {
          const converted = [];
          for (const n of nodes) {
            let node;
            if (n && typeof n === "object" && typeof n.nodeType === "number") {
              node = n;
            } else if (typeof document !== "undefined" && document.createTextNode) {
              node = document.createTextNode(String(n));
            } else {
              node = new Text(String(n));
            }
            converted.push(node);
          }
          if (typeof _validateDocumentChildren === "function") {
            const existing = Array.from(this.childNodes || []);
            _validateDocumentChildren(converted.concat(existing));
          }
          const first = this.firstChild;
          for (const node of converted) {
            this.insertBefore(node, first);
          }
        };
        markNative(docProto.prepend, "prepend");
      }
      if (true) {
        docProto.replaceChildren = function (...nodes) {
          if (typeof replaceChildrenImpl === "function") {
            replaceChildrenImpl(this, nodes);
            return;
          }
          while (this.firstChild) {
            this.removeChild(this.firstChild);
          }
          this.append(...nodes);
        };
        markNative(docProto.replaceChildren, "replaceChildren");
      }

      if (!Object.getOwnPropertyDescriptor(docProto, "all")) {
        Object.defineProperty(docProto, "all", {
          get: function () {
            const docRef = this;
            const base = {
              item: function (idxOrName) {
                const list = docRef.querySelectorAll("*");
                if (typeof idxOrName === "number") return list[idxOrName] || null;
                return base.namedItem(String(idxOrName));
              },
              namedItem: function (name) {
                const list = docRef.querySelectorAll("*");
                const k = String(name);
                for (let i = 0; i < list.length; i++) {
                  const el = list[i];
                  if ((el.getAttribute && el.getAttribute("id") === k) || (el.getAttribute && el.getAttribute("name") === k)) {
                    return el;
                  }
                }
                return null;
              },
            };
            return new Proxy(base, {
              get: function (target, prop) {
                if (prop === "length") return docRef.querySelectorAll("*").length;
                if (prop in target) return target[prop];
                if (typeof prop === "string") {
                  if (/^\d+$/.test(prop)) return docRef.querySelectorAll("*")[parseInt(prop, 10)];
                  return target.namedItem(prop) || undefined;
                }
                return undefined;
              },
            });
          },
          configurable: true,
        });
      }
      if (!docProto.children) {
        Object.defineProperty(docProto, "children", {
          get: function () {
            return getElementChildrenCollection(this);
          },
          configurable: true,
        });
      }
      if (!docProto.firstElementChild) {
        Object.defineProperty(docProto, "firstElementChild", {
          get: function () {
            const kids = this.children;
            return (kids && kids.length > 0) ? kids[0] : null;
          },
          configurable: true,
        });
      }
      if (!docProto.lastElementChild) {
        Object.defineProperty(docProto, "lastElementChild", {
          get: function () {
            const kids = this.children;
            return (kids && kids.length > 0) ? kids[kids.length - 1] : null;
          },
          configurable: true,
        });
      }
      if (!docProto.childElementCount) {
        Object.defineProperty(docProto, "childElementCount", {
          get: function () {
            const kids = this.children;
            return kids ? kids.length : 0;
          },
          configurable: true,
        });
      }

      function defineLiveCollection(name, pred) {
        Object.defineProperty(docProto, name, {
          get: function () {
            const doc = this;
            return makeHtmlCollection(function () {
              return pred ? getAllDocumentElements(doc).filter(pred) : [];
            });
          },
          configurable: true,
        });
      }
      function tagIs() {
        const names = arguments;
        return function (el) {
          const t = String(el.localName || el.tagName || "").toLowerCase();
          for (let i = 0; i < names.length; i++) if (t === names[i]) return true;
          return false;
        };
      }
      const isEmbed = tagIs("embed");
      defineLiveCollection("images", tagIs("img"));
      defineLiveCollection("forms", tagIs("form"));
      defineLiveCollection("scripts", tagIs("script"));
      defineLiveCollection("embeds", isEmbed);
      defineLiveCollection("plugins", isEmbed);
      defineLiveCollection("links", function (el) {
        return tagIs("a", "area")(el) && el.hasAttribute("href");
      });
      defineLiveCollection("anchors", function (el) {
        return tagIs("a")(el) && el.hasAttribute("name");
      });
      defineLiveCollection("applets", null);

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

      if (!Object.getOwnPropertyDescriptor(docProto, "title")) {
        let docTitle = "";
        Object.defineProperty(docProto, "title", {
          get: function () {
            const el = this.querySelector ? this.querySelector("title") : null;
            return el ? (el.textContent || "") : docTitle;
          },
          set: function (v) {
            docTitle = String(v);
            const el = this.querySelector ? this.querySelector("title") : null;
            if (el) el.textContent = docTitle;
          },
          configurable: true,
        });
      }

      Object.defineProperty(docProto, "timeline", {
        get: function () {
          if (!this._defaultTimeline && typeof DocumentTimeline === "function") {
            this._defaultTimeline = new DocumentTimeline();
          }
          return this._defaultTimeline || null;
        },
        configurable: true,
      });

      Object.defineProperty(docProto, "defaultView", {
        get: function () { return global; },
        configurable: true,
      });

      const origUrlDesc = Object.getOwnPropertyDescriptor(docProto, "URL");
      if (!origUrlDesc || origUrlDesc.configurable) {
        Object.defineProperty(docProto, "URL", {
          get: function () {
            if (this._url !== undefined) return this._url;
            const orig = origUrlDesc && origUrlDesc.get
              ? origUrlDesc.get.call(this)
              : (origUrlDesc && "value" in origUrlDesc ? origUrlDesc.value : undefined);
            if (orig && orig !== "about:blank") return orig;
            if (this === global.document && global.__capsurfWptBaseUrl) return global.__capsurfWptBaseUrl;
            if (this.location && this.location.href && this.location.href !== "about:blank") return this.location.href;
            if (this === global.document && typeof location !== "undefined" && location && location.href && location.href !== "about:blank") return location.href;
            return orig || "about:blank";
          },
          set: function (v) {
            this._url = v === undefined || v === null ? "about:blank" : String(v);
          },
          configurable: true,
          enumerable: true,
        });
      }

      const origDocUriDesc = Object.getOwnPropertyDescriptor(docProto, "documentURI");
      if (!origDocUriDesc || origDocUriDesc.configurable) {
        Object.defineProperty(docProto, "documentURI", {
          get: function () {
            if (this._documentURI !== undefined) return this._documentURI;
            const orig = origDocUriDesc && origDocUriDesc.get
              ? origDocUriDesc.get.call(this)
              : (origDocUriDesc && "value" in origDocUriDesc ? origDocUriDesc.value : undefined);
            if (orig && orig !== "about:blank") return orig;
            if (this === global.document && global.__capsurfWptBaseUrl) return global.__capsurfWptBaseUrl;
            if (this.location && this.location.href && this.location.href !== "about:blank") return this.location.href;
            if (this === global.document && typeof location !== "undefined" && location && location.href && location.href !== "about:blank") return location.href;
            return orig || "about:blank";
          },
          set: function (v) {
            this._documentURI = v === undefined || v === null ? "about:blank" : String(v);
          },
          configurable: true,
          enumerable: true,
        });
      }

      Object.defineProperty(docProto, "activeElement", {
        get: function () {
          const ae = this._activeElement;
          if (ae && ae.isConnected !== false) {
            let cur = ae;
            while (cur && typeof cur.getRootNode === "function") {
              const rn = cur.getRootNode();
              if (rn && rn !== this && rn.host) {
                cur = rn.host;
              } else {
                break;
              }
            }
            return cur;
          }
          return this.body || this.documentElement || null;
        },
        set: function (v) {
          this._activeElement = v || null;
        },
        configurable: true,
      });

      let docCookie = "";
      function clearDocCookie() {
        docCookie = "";
      }
      global.__capsurf_clear_doc_cookie = clearDocCookie;
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_clear_doc_cookie = clearDocCookie;
      }

      function isCookieAverseDoc(doc) {
        if (!doc || typeof doc !== "object") return true;
        if (doc._cookieAverse) return true;
        if (doc._isJsDocument && doc !== global.document) return true;
        if (global.document && doc !== global.document && !doc._hasBrowsingContext) return true;
        return false;
      }

      function getDocUrl(doc) {
        if (doc && doc.URL) return String(doc.URL);
        if (global && global.document && global.document.URL) return String(global.document.URL);
        if (typeof globalThis !== "undefined" && globalThis.document && globalThis.document.URL) return String(globalThis.document.URL);
        if (global && global.location && global.location.href) return String(global.location.href);
        if (typeof globalThis !== "undefined" && globalThis.location && globalThis.location.href) return String(globalThis.location.href);
        return "about:blank";
      }

      Object.defineProperty(docProto, "cookie", {
        get: function () {
          if (isCookieAverseDoc(this)) return "";
          const docUrl = getDocUrl(this);
          const getFn = (typeof __capsurf_get_cookie_header === "function") ? __capsurf_get_cookie_header : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_cookie_header === "function") ? globalThis.__capsurf_get_cookie_header : null);
          if (getFn) {
            const hdr = getFn(docUrl);
            if (hdr !== null && hdr !== undefined) {
              return String(hdr);
            }
          }
          if (docUrl.startsWith("http://") || docUrl.startsWith("https://")) {
            return "";
          }
          return docCookie;
        },
        set: function (v) {
          if (isCookieAverseDoc(this)) return;
          const raw = v === undefined ? "undefined" : String(v);
          if (/[\x00-\x08\x0A-\x1F\x7F]/.test(raw)) return;
          const str = raw.trim();
          if (!str) return;
          const docUrl = getDocUrl(this);
          const setFn = (typeof __capsurf_set_cookie === "function") ? __capsurf_set_cookie : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_set_cookie === "function") ? globalThis.__capsurf_set_cookie : null);
          if (setFn) {
            setFn(docUrl, str);
          }
          const parts = str.split(";");
          const pair = parts[0].trim();
          const eq = pair.indexOf("=");
          if (eq !== -1) {
            const k = pair.slice(0, eq).trim();
            const val = pair.slice(eq + 1).trim();
            let expired = false;
            for (let i = 1; i < parts.length; i++) {
              const attr = parts[i].trim();
              const aEq = attr.indexOf("=");
              const aName = (aEq !== -1 ? attr.slice(0, aEq) : attr).trim().toLowerCase();
              const aVal = aEq !== -1 ? attr.slice(aEq + 1).trim() : "";
              if (aName === "max-age") {
                const secs = Number(aVal);
                if (!Number.isNaN(secs) && secs <= 0) expired = true;
              } else if (aName === "expires") {
                const ts = Date.parse(aVal);
                if (!Number.isNaN(ts) && ts <= Date.now()) expired = true;
              }
            }
            const cookies = docCookie ? docCookie.split("; ").filter(function (c) { return !c.startsWith(k + "="); }) : [];
            if (!expired) {
              cookies.push(k + "=" + val);
            }
            docCookie = cookies.join("; ");
          }
        },
        configurable: true,
      });

      if (typeof evaluateXPath !== "undefined") {
        docProto.evaluate = markNative(function (expression, contextNode, resolver, type, result) {
          return evaluateXPath(expression, contextNode || this, resolver, type, result);
        }, "evaluate");
        docProto.createExpression = markNative(function (expression, resolver) {
          return createExpression(expression, resolver);
        }, "createExpression");
        docProto.createNSResolver = markNative(function (nodeResolver) {
          return nodeResolver;
        }, "createNSResolver");
      }

      // 13.5 ModelContext (WebMCP) sunk to src/js/impl/editing_modelcontext_impl.cp
      Object.defineProperty(docProto, "modelContext", {
        get: function () { return global.__capsurf_getOrCreateDocModelContext(this); },
        configurable: true,
      });
    }

    if (global.document) {
      if (!global.document.modelContext) {
        Object.defineProperty(global.document, "modelContext", {
          get: function () { return global.__capsurf_getOrCreateDocModelContext(global.document); },
          configurable: true,
        });
      }
      const docLocDesc = Object.getOwnPropertyDescriptor(global.document, "location");
      if (!docLocDesc || docLocDesc.configurable) {
        try {
          Object.defineProperty(global.document, "location", {
            get: function () { return global.location; },
            set: function (val) { if (global.location) global.location.href = val; },
            enumerable: true,
            configurable: false,
          });
        } catch (e) {}
      }
      if (!global.document.createRange) global.document.createRange = function () { return new Range(); };
      if (!global.document.getSelection) global.document.getSelection = function () {
        if (!global.document._selection) global.document._selection = new Selection(global.document);
        return global.document._selection;
      };
      if (docProto) {
        if (!docProto.elementsFromPoint) {
          docProto.elementsFromPoint = markNative(function (x, y) {
            const out = [];
            const top = typeof this.elementFromPoint === "function" ? this.elementFromPoint(x, y) : null;
            let cur = top;
            while (cur && cur.nodeType === 1) {
              out.push(cur);
              cur = cur.parentElement;
            }
            return out;
          }, "elementsFromPoint");
        }
        if (!docProto.caretRangeFromPoint) {
          docProto.caretRangeFromPoint = markNative(function (x, y) {
            const hit = (typeof this.elementFromPoint === "function" ? this.elementFromPoint(Number(x) || 0, Number(y) || 0) : null) || this.documentElement || this.body;
            if (!hit) return null;
            const r = typeof this.createRange === "function" ? this.createRange() : new Range();
            r.setStart(hit, 0);
            r.setEnd(hit, 0);
            return r;
          }, "caretRangeFromPoint");
        }
        if (!global.document.elementFromPoint && docProto.elementFromPoint) {
          global.document.elementFromPoint = docProto.elementFromPoint.bind(global.document);
        }
        if (!global.document.elementsFromPoint && docProto.elementsFromPoint) {
          global.document.elementsFromPoint = docProto.elementsFromPoint.bind(global.document);
        }
        if (!global.document.caretRangeFromPoint && docProto.caretRangeFromPoint) {
          global.document.caretRangeFromPoint = docProto.caretRangeFromPoint.bind(global.document);
        }
        if (typeof evaluateXPath !== "undefined") {
          if (!global.document.evaluate && docProto.evaluate) global.document.evaluate = docProto.evaluate.bind(global.document);
          if (!global.document.createExpression && docProto.createExpression) global.document.createExpression = docProto.createExpression.bind(global.document);
          if (!global.document.createNSResolver && docProto.createNSResolver) global.document.createNSResolver = docProto.createNSResolver.bind(global.document);
        }
      }
      if (typeof processSubtreeTemplates === "function") {
        processSubtreeTemplates(global.document);
      }
    }

    // 14-15 & HTML*Element/HTMLDocument -> native CP (window_page_ops_impl.cp)
    if (typeof global.__capsurf_install_window_page_ops === "function") global.__capsurf_install_window_page_ops();

    // W3C Editing API: document.execCommand / queryCommand*
    const editingStateMap = new WeakMap();
    // Editing commands sunk to src/js/impl/editing_modelcontext_impl.cp
    if (typeof global.__capsurf_installEditingCommands === "function") {
      if (docProto) global.__capsurf_installEditingCommands(docProto);
      if (global.document && typeof global.document.execCommand !== "function") global.__capsurf_installEditingCommands(global.document);
    }

    // Wrap Document.prototype.implementation getter so createHTMLDocument returns a detached document
    // whose elements properly report ownerDocument === doc and resolve getElementById within doc.
    if (docProto) {
      const implDesc = Object.getOwnPropertyDescriptor(docProto, "implementation");
      if (implDesc && typeof implDesc.get === "function") {
        const origImplGet = implDesc.get;
        const implCache = new WeakMap();
        Object.defineProperty(docProto, "implementation", {
          get: function () {
            let cached = implCache.get(this);
            if (cached) return cached;
            const impl = origImplGet.call(this);
            const implProto = Object.getPrototypeOf(impl);
            if (impl && typeof impl.createHTMLDocument === "function" && implProto && !implProto.__capsurfWrapped) {
              implProto.__capsurfWrapped = true;
              const origCreateHTMLDoc = impl.createHTMLDocument;
              try { delete impl.createHTMLDocument; } catch (e) {}
              implProto.createHTMLDocument = markNative(function (title) {
                const doc = origCreateHTMLDoc.apply(this, arguments);
                if (doc && typeof doc === "object") {
                  doc._isHtml = true;
                  doc._cookieAverse = true;
                  doc._createElementNs = "http://www.w3.org/1999/xhtml";
                  doc._contentType = "text/html";
                  try {
                    Object.defineProperty(doc, "location", { value: null, configurable: true });
                  } catch (e) {
                    try { doc.location = null; } catch (e2) {}
                  }
                  const setDocOwner = function (node) {
                    if (!node || typeof node !== "object") return;
                    try {
                      Object.defineProperty(node, "ownerDocument", { value: doc, writable: true, configurable: true });
                    } catch (e) {
                      try { node.ownerDocument = doc; } catch (e2) {}
                    }
                  };
                  const setParent = function (node, parent) {
                    if (!node || typeof node !== "object" || !parent) return;
                    try {
                      Object.defineProperty(node, "parentNode", { value: parent, writable: true, configurable: true });
                    } catch (e) {
                      try { node.parentNode = parent; } catch (e2) {}
                    }
                  };
                  const cachedBody = doc.body ? upgradeElement(doc.body) : null;
                  const cachedHead = doc.head ? upgradeElement(doc.head) : null;
                  const cachedDocEl = doc.documentElement ? upgradeElement(doc.documentElement) : null;
                  if (cachedDocEl) {
                    setDocOwner(cachedDocEl);
                    setParent(cachedDocEl, doc);
                    let docElRemoved = false;
                    const origDocElRemove = cachedDocEl.remove;
                    Object.defineProperty(doc, "documentElement", {
                      get: function () {
                        if (this._children) {
                          for (let i = 0; i < this._children.length; i++) {
                            if (this._children[i].nodeType === 1) return upgradeElement(this._children[i]);
                          }
                        }
                        return (!docElRemoved && cachedDocEl && cachedDocEl.parentNode === this) ? cachedDocEl : null;
                      },
                      configurable: true
                    });
                    cachedDocEl.remove = function () {
                      docElRemoved = true;
                      if (typeof origDocElRemove === "function") return origDocElRemove.apply(this, arguments);
                    };
                  }
                  if (cachedHead) {
                    setDocOwner(cachedHead);
                    setParent(cachedHead, cachedDocEl || doc);
                    Object.defineProperty(doc, "head", { value: cachedHead, configurable: true });
                    const setSubtreeOwner = function (node) {
                      if (!node || typeof node !== "object") return;
                      setDocOwner(node);
                      const kids = node._children || node.childNodes;
                      if (kids && kids.length) {
                        for (let i = 0; i < kids.length; i++) setSubtreeOwner(kids[i]);
                      } else {
                        let c = node.firstChild;
                        while (c) {
                          setSubtreeOwner(c);
                          c = c.nextSibling;
                        }
                      }
                    };
                    setSubtreeOwner(cachedHead);
                  }
                  if (cachedBody) {
                    setDocOwner(cachedBody);
                    setParent(cachedBody, cachedDocEl || doc);
                  }
                  Object.defineProperty(doc, "body", {
                    get: function () {
                      const de = this.documentElement;
                      if (de) {
                        const kids = de.children || [];
                        for (let i = 0; i < kids.length; i++) {
                          const t = (kids[i].tagName || "").toUpperCase();
                          if (t === "BODY" || t === "FRAMESET") return upgradeElement(kids[i]);
                        }
                        return null;
                      }
                      return cachedBody;
                    },
                    set: function (val) {
                      const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
                      if (val === null) {
                        throw new DOMEx("Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
                      }
                      if (!val || typeof val !== "object" || val.nodeType === undefined) {
                        throw new TypeError("Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
                      }
                      if (val.nodeType !== 1) {
                        throw new TypeError("Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
                      }
                      const tag = String(val.localName || val.tagName || "").toLowerCase();
                      if (tag !== "body" && tag !== "frameset") {
                        throw new DOMEx("Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
                      }
                      const current = this.body;
                      if (current === val) return;
                      const de = this.documentElement;
                      if (!de) {
                        throw new DOMEx("Failed to set the 'body' property on 'Document': No documentElement.", "HierarchyRequestError");
                      }
                      setDocOwner(val);
                      if (current && current.parentNode === de) {
                        de.replaceChild(val, current);
                      } else {
                        de.appendChild(val);
                      }
                      cachedBody = val;
                    },
                    configurable: true
                  });
                  const origDocCreateElement = doc.createElement;
                  if (typeof origDocCreateElement === "function") {
                    doc.createElement = function (tagName) {
                      const el = origDocCreateElement.call(this, tagName);
                      if (el) {
                        const upgraded = upgradeElement(el);
                        setDocOwner(upgraded);
                        return upgraded;
                      }
                      return el;
                    };
                  }
                  doc.getElementById = function (id) {
                    const targetId = String(id);
                    let found = null;
                    function walk(n) {
                      if (!n || found) return;
                      if (n.nodeType === 1 && typeof n.getAttribute === "function" && n.getAttribute("id") === targetId) {
                        found = upgradeElement(n);
                        return;
                      }
                      let c = n.firstChild;
                      while (c && !found) {
                        walk(c);
                        c = c.nextSibling;
                      }
                    }
                    walk(cachedDocEl || cachedBody || doc);
                    return found;
                  };
                }
                try {
                  Object.defineProperty(doc, "readyState", { value: "complete", writable: true, configurable: true });
                } catch (e) {}
                return doc;
              }, "createHTMLDocument");
            }
            if (impl && typeof impl.createDocument !== "function" && implProto) {
              const createHtmlDocFn = implProto.createHTMLDocument || impl.createHTMLDocument;
              implProto.createDocument = markNative(function (namespaceURI, qualifiedNameStr, _doctype) {
                const HTML_NS = "http://www.w3.org/1999/xhtml";
                const SVG_NS = "http://www.w3.org/2000/svg";
                const ns = (namespaceURI !== undefined && namespaceURI !== null && String(namespaceURI) !== "") ? String(namespaceURI) : null;
                const doc = typeof createHtmlDocFn === "function" ? createHtmlDocFn.call(this, "") : Object.create(docProto);
                if (doc && typeof doc === "object") {
                  if (doc.documentElement && typeof doc.documentElement.remove === "function") {
                    try { doc.documentElement.remove(); } catch (e) {}
                  }
                  if (Array.isArray(doc._children)) {
                    doc._children.length = 0;
                  }
                  let rmGuard = 0;
                  while (doc.firstChild && typeof doc.removeChild === "function" && rmGuard++ < 64) {
                    const fc = doc.firstChild;
                    try { doc.removeChild(fc); } catch (e) { break; }
                    if (doc.firstChild === fc) break;
                  }
                  try {
                    Object.defineProperty(doc, "head", { value: null, writable: true, configurable: true });
                    Object.defineProperty(doc, "body", { value: null, writable: true, configurable: true });
                  } catch (e) {}
                  doc._isHtml = false;
                  doc._cookieAverse = true;
                  doc._createElementNs = (ns === HTML_NS) ? HTML_NS : null;
                  const ct = ns === HTML_NS ? "application/xhtml+xml" : (ns === SVG_NS ? "image/svg+xml" : "application/xml");
                  doc._contentType = ct;
                  try {
                    Object.defineProperty(doc, "contentType", { value: ct, writable: true, configurable: true });
                  } catch (e) {}
                  let rootEl = null;
                  if (qualifiedNameStr) {
                    const nativeNS = global.__capsurf_native_createElementNS || doc.createElementNS;
                    if (typeof nativeNS === "function") {
                      rootEl = nativeNS.call(doc, ns, String(qualifiedNameStr));
                    }
                    if (rootEl) {
                      try {
                        Object.defineProperty(rootEl, "ownerDocument", { value: doc, writable: true, configurable: true });
                      } catch (e) {}
                      if (ns === HTML_NS) {
                        const qn = String(qualifiedNameStr);
                        rootEl._xmlOwned = true;
                        rootEl._viaNS = true;
                        rootEl._namespaceURI = HTML_NS;
                        rootEl._qname = qn;
                      }
                      if (typeof doc.appendChild === "function") {
                        try { doc.appendChild(rootEl); } catch (e) {}
                      }
                    }
                  }
                  try {
                    Object.defineProperty(doc, "documentElement", { value: rootEl, writable: true, configurable: true });
                  } catch (e) {}
                }
                return doc;
              }, "createDocument");
            }
            if (impl && typeof impl.createDocumentType !== "function" && implProto) {
              const ownerDoc = this;
              implProto.createDocumentType = markNative(function (qualifiedNameStr, publicId, systemId) {
                const dt = Object.create(global.DocumentType ? global.DocumentType.prototype : (global.Node ? global.Node.prototype : Object.prototype));
                dt.nodeType = 10;
                dt.nodeName = String(qualifiedNameStr || "");
                dt.name = String(qualifiedNameStr || "");
                dt.publicId = String(publicId || "");
                dt.systemId = String(systemId || "");
                dt.ownerDocument = ownerDoc;
                dt.parentNode = null;
                return dt;
              }, "createDocumentType");
            }
            implCache.set(this, impl);
            return impl;
          },
          configurable: true,
        });
      }
    }
    // Mark all built-in / shim functions and prototype accessors as native so Function.prototype.toString
    // returns Chrome-compatible `function <name>() { [native code] }`.
    (function markAllShimBuiltinsNative() {
      const visitedObjs = new WeakSet();
      function markObjMembers(obj) {
        if (!obj || (typeof obj !== "object" && typeof obj !== "function")) return;
        if (visitedObjs.has(obj)) return;
        visitedObjs.add(obj);
        let keys;
        try {
          keys = Object.getOwnPropertyNames(obj);
        } catch (e) {
          return;
        }
        for (let i = 0; i < keys.length; i++) {
          const k = keys[i];
          if (k === "constructor" || k === "prototype" || k === "__proto__" || k.startsWith("__capsurf_")) continue;
          let desc;
          try {
            desc = Object.getOwnPropertyDescriptor(obj, k);
          } catch (e) {
            continue;
          }
          if (!desc) continue;
          if (typeof desc.value === "function") {
            if (!_nativeFunctionNames.has(desc.value)) {
              markNative(desc.value, k);
            }
            if (desc.value.prototype && typeof desc.value.prototype === "object") {
              markObjMembers(desc.value.prototype);
            }
          }
          if (typeof desc.get === "function" && !_nativeFunctionNames.has(desc.get)) {
            markNative(desc.get, "get " + k);
          }
          if (typeof desc.set === "function" && !_nativeFunctionNames.has(desc.set)) {
            markNative(desc.set, "set " + k);
          }
        }
      }
      markObjMembers(global);
      if (typeof globalThis !== "undefined" && globalThis !== global) markObjMembers(globalThis);
      if (typeof window !== "undefined" && window !== global) markObjMembers(window);
      if (global.document) {
        markObjMembers(global.document);
        const docProto = Object.getPrototypeOf(global.document);
        if (docProto) markObjMembers(docProto);
      }
      if (typeof Node !== "undefined" && Node.prototype) markObjMembers(Node.prototype);
      if (typeof Element !== "undefined" && Element.prototype) markObjMembers(Element.prototype);
      if (typeof HTMLElement !== "undefined" && HTMLElement.prototype) markObjMembers(HTMLElement.prototype);
      if (typeof EventTarget !== "undefined" && EventTarget.prototype) markObjMembers(EventTarget.prototype);
    })();
    if (typeof global.__capsurf_install_index_tail === "function") global.__capsurf_install_index_tail();
  }

  // Auto-install on globalThis/window
  installShim(typeof window !== "undefined" ? window : globalThis);

})(typeof window !== "undefined" ? window : globalThis);
