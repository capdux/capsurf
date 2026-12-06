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
  function parseScopePrelude(preludeRaw) {
    const s = String(preludeRaw || "").trim();
    if (!s) return { start: null, end: null, valid: true };
    let pos = 0;
    const skipWs = () => { while (pos < s.length && /\s/.test(s[pos])) pos++; };
    const readParen = () => {
      if (s[pos] !== "(") return null;
      let d = 0, q = "";
      const begin = pos + 1;
      for (; pos < s.length; pos++) {
        const c = s[pos];
        if (q) { if (c === "\\" && pos + 1 < s.length) pos++; else if (c === q) q = ""; continue; }
        if (c === "\"" || c === "'") q = c;
        else if (c === "(") d++;
        else if (c === ")") { d--; if (d === 0) { const inner = s.slice(begin, pos).trim(); pos++; return inner; } }
      }
      return null;
    };
    let start = null, end = null;
    skipWs();
    if (s[pos] === "(") {
      start = readParen();
      if (start === null) return { start: null, end: null, valid: false };
      skipWs();
    }
    if (pos < s.length) {
      const rest = s.slice(pos);
      const toM = /^to\s*(?=\()/i.exec(rest);
      if (!toM) return { start: null, end: null, valid: false };
      pos += toM[0].length;
      end = readParen();
      if (end === null) return { start: null, end: null, valid: false };
      skipWs();
    }
    if (pos < s.length) return { start: null, end: null, valid: false };
    return { start: start, end: end, valid: true };
  }
  global.parseScopePrelude = parseScopePrelude;
  function splitStylesheetRules(src) {
    const out = [];
    out.trailingGarbage = "";
    out.unbalanced = false;
    const text = String(src == null ? "" : src).replace(/\/\*[\s\S]*?\*\//g, "");
    const n = text.length;
    let i = 0;
    let chunkStart = 0;
    let depth = 0;
    let parenDepth = 0;
    let braceOpenAt = -1;
    let inStr = "";

    while (i < n) {
      const ch = text[i];
      if (inStr) {
        if (ch === "\\") { i += 2; continue; }
        if (ch === inStr) inStr = "";
        i++;
        continue;
      }
      if (ch === "\\") { i += 2; continue; }
      if (ch === '"' || ch === "'") { inStr = ch; i++; continue; }
      if (ch === "(") { parenDepth++; i++; continue; }
      if (ch === ")" && parenDepth > 0) { parenDepth--; i++; continue; }
      if (ch === "{") {
        if (depth === 0) braceOpenAt = i;
        depth++;
        i++;
        continue;
      }
      if (ch === "}") {
        depth--;
        if (depth === 0 && braceOpenAt >= 0) {
          let selectorText = text.slice(chunkStart, braceOpenAt).trim();
          while (/^(?:<!--|-->)/.test(selectorText)) {
            selectorText = selectorText.replace(/^(?:<!--|-->)\s*/, "");
          }
          const declText = text.slice(braceOpenAt + 1, i).trim();
          const cssText = selectorText
            ? selectorText + " { " + declText + " }"
            : text.slice(chunkStart, i + 1).trim();
          out.push({ cssText, selectorText, declText });
          chunkStart = i + 1;
          braceOpenAt = -1;
        }
        i++;
        continue;
      }
      if (depth === 0 && parenDepth === 0 && ch === ";") {
        const raw = text.slice(chunkStart, i + 1).trim();
        if (raw) out.push({ cssText: raw, selectorText: "", declText: "" });
        chunkStart = i + 1;
      }
      i++;
    }

    if (depth > 0 && braceOpenAt >= 0) {
      let selectorText = text.slice(chunkStart, braceOpenAt).trim();
      while (/^(?:<!--|-->)/.test(selectorText)) {
        selectorText = selectorText.replace(/^(?:<!--|-->)\s*/, "");
      }
      const declText = text.slice(braceOpenAt + 1).trim();
      const cssText = selectorText
        ? selectorText + " { " + declText + " }"
        : text.slice(chunkStart).trim();
      out.push({ cssText, selectorText, declText });
      out.trailingGarbage = "";
      out.unbalanced = true;
      return out;
    }

    const tail = text.slice(chunkStart).trim();
    if (depth === 0 && parenDepth === 0 && inStr === "" && /^@custom-media\b/i.test(tail)) {
      out.push({ cssText: tail, selectorText: "", declText: "" });
      out.trailingGarbage = "";
    } else {
      out.trailingGarbage = tail.length > 0 ? tail : "";
    }
    out.unbalanced = depth !== 0 || parenDepth !== 0 || inStr !== "";
    return out;
  }
  global.splitStylesheetRules = splitStylesheetRules;
  if (typeof globalThis !== "undefined") globalThis.splitStylesheetRules = splitStylesheetRules;
  global.__capsurf_splitStylesheetRules = splitStylesheetRules;
  function resolveUrlsInCssText(cssText, baseURL) {
    if (!baseURL || !cssText || typeof cssText !== "string" || cssText.indexOf("url(") === -1) {
      return cssText;
    }
    return cssText.replace(/url\(\s*(?:"([^"]*)"|'([^']*)'|([^)\s"']*))\s*\)/gi, function (m, d, s, u) {
      const raw = (d !== undefined ? d : (s !== undefined ? s : (u !== undefined ? u : ""))).trim();
      if (!raw) return 'url("")';
      if (/^#/i.test(raw)) return 'url("' + raw + '")';
      if (/^(?:data:|blob:|about:|javascript:)/i.test(raw)) return m;
      try {
        const resolved = new URL(raw, baseURL).href;
        const q = d !== undefined ? '"' : (s !== undefined ? "'" : '"');
        return "url(" + q + resolved + q + ")";
      } catch (e) {
        return m;
      }
    });
  }
  global.__capsurf_resolveUrlsInCssText = resolveUrlsInCssText;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_resolveUrlsInCssText = resolveUrlsInCssText;
  function detachStyleSheet(sheet) {
    if (!sheet) return;
    try { sheet._ownerNode = null; sheet.ownerNode = null; } catch (_) {}
  }
  global.__capsurf_detachStyleSheet = detachStyleSheet;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_detachStyleSheet = detachStyleSheet;
  function getOrCreateStyleSheet(ownerNode) {
    if (!ownerNode) return new CSSStyleSheet(null);
    if (!ownerNode._sheet) {
      ownerNode._sheet = new CSSStyleSheet(ownerNode);
    }
    return ownerNode._sheet;
  }
  global.getOrCreateStyleSheet = getOrCreateStyleSheet;
  if (typeof globalThis !== "undefined") globalThis.getOrCreateStyleSheet = getOrCreateStyleSheet;

  function createStyleSheetListProxy(root) {
    const target = new StyleSheetList();

    function getSheets() {
      const sheets = [];
      if (!root) return sheets;

      let elements = [];
      if (typeof root.querySelectorAll === "function") {
        try {
          elements = root.querySelectorAll("style, link");
        } catch (e) {}
      }
      if (!elements || elements.length === 0) {
        const list = [];
        function walk(n) {
          if (!n) return;
          if (n.nodeType === 1) {
            const tag = String(n.localName || n.tagName || "").toLowerCase();
            if (tag === "style" || tag === "link") list.push(n);
          }
          let c = n.firstChild;
          while (c) {
            walk(c);
            c = c.nextSibling;
          }
        }
        walk(root);
        elements = list;
      }

      for (let i = 0; i < elements.length; i++) {
        const el = elements[i];
        if (!el || el.isConnected === false) continue;
        const tag = String(el.localName || el.tagName || "").toLowerCase();
        if (tag === "style") {
          const s = el.sheet;
          if (s) sheets.push(s);
        } else if (tag === "link") {
          const rel = (el.getAttribute("rel") || "").trim().toLowerCase().split(/\s+/);
          if (rel.includes("stylesheet") && (!el.hasAttribute || !el.hasAttribute("disabled"))) {
            const s = el.sheet;
            if (s) sheets.push(s);
          }
        }
      }
      return sheets;
    }

    target._getSheets = getSheets;

    return new Proxy(target, {
      get: function (t, prop, receiver) {
        if (typeof prop === "symbol") {
          if (prop === Symbol.iterator) {
            return function () {
              const arr = getSheets();
              let idx = 0;
              return {
                next: function () {
                  if (idx < arr.length) {
                    return { value: arr[idx++], done: false };
                  }
                  return { value: undefined, done: true };
                }
              };
            };
          }
          return t[prop];
        }
        if (prop === "length") {
          return getSheets().length;
        }
        if (prop === "item") {
          return function (index) {
            const i = Number(index) >>> 0;
            const arr = getSheets();
            return (i < arr.length) ? arr[i] : null;
          };
        }
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          const i = Number(prop);
          const arr = getSheets();
          return (i >= 0 && i < arr.length) ? arr[i] : undefined;
        }
        return t[prop];
      },
      has: function (t, prop) {
        if (prop === "length") return true;
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          return Number(prop) < getSheets().length;
        }
        return prop in t;
      },
      ownKeys: function () {
        const len = getSheets().length;
        const keys = [];
        for (let i = 0; i < len; i++) {
          keys.push(String(i));
        }
        return keys;
      },
      getOwnPropertyDescriptor: function (t, prop) {
        if (prop === "length") {
          return { value: getSheets().length, writable: false, enumerable: false, configurable: true };
        }
        if (typeof prop === "string" && /^\d+$/.test(prop)) {
          const i = Number(prop);
          const arr = getSheets();
          if (i >= 0 && i < arr.length) {
            return { value: arr[i], writable: false, enumerable: true, configurable: true };
          }
        }
        return Reflect.getOwnPropertyDescriptor(t, prop);
      }
    });
  }

  const styleSheetListCache = new WeakMap();
  function getOrCreateStyleSheetList(root) {
    if (!root) return createStyleSheetListProxy(null);
    let cached = styleSheetListCache.get(root);
    if (!cached) {
      cached = createStyleSheetListProxy(root);
      styleSheetListCache.set(root, cached);
    }
    return cached;
  }
  global.getOrCreateStyleSheetList = getOrCreateStyleSheetList;
  if (typeof globalThis !== "undefined") globalThis.getOrCreateStyleSheetList = getOrCreateStyleSheetList;

  const docProtoForStylesheets = (global.Document && global.Document.prototype) ? global.Document.prototype : null;
  if (docProtoForStylesheets && !Object.getOwnPropertyDescriptor(docProtoForStylesheets, "styleSheets")) {
    Object.defineProperty(docProtoForStylesheets, "styleSheets", {
      get: function () {
        return getOrCreateStyleSheetList(this);
      },
      configurable: true,
    });
  }
  if (global.document && !Object.getOwnPropertyDescriptor(global.document, "styleSheets")) {
    Object.defineProperty(global.document, "styleSheets", {
      get: function () {
        return getOrCreateStyleSheetList(this);
      },
      configurable: true,
    });
  }

  const _adoptedSheetsMap = new WeakMap();
  function wrapAdoptedSheetArray(target, arr) {
    const mutators = ["push", "pop", "splice", "shift", "unshift"];
    for (let i = 0; i < mutators.length; i++) {
      const m = mutators[i];
      Object.defineProperty(arr, m, {
        value: function () {
          const res = Array.prototype[m].apply(this, arguments);
          syncAdoptedAndInvalidate(target);
          return res;
        },
        writable: true,
        configurable: true,
      });
    }
    return arr;
  }
  function getAdoptedStyleSheets(doc) {
    let arr = _adoptedSheetsMap.get(doc);
    if (!arr) {
      arr = wrapAdoptedSheetArray(doc, []);
      _adoptedSheetsMap.set(doc, arr);
    }
    return arr;
  }
  function setAdoptedStyleSheets(doc, val) {
    if (!val || typeof val[Symbol.iterator] !== "function") {
      throw new TypeError("Failed to set 'adoptedStyleSheets': Value cannot be converted to sequence.");
    }
    const next = Array.from(val);
    for (let i = 0; i < next.length; i++) {
      if (!(next[i] instanceof CSSStyleSheet)) {
        throw new TypeError("Failed to set 'adoptedStyleSheets': Failed to convert value to 'CSSStyleSheet'.");
      }
    }
    _adoptedSheetsMap.set(doc, wrapAdoptedSheetArray(doc, next));
    syncAdoptedAndInvalidate(doc);
  }
  function defineAdoptedStyleSheets(targetProto) {
    if (targetProto && !Object.getOwnPropertyDescriptor(targetProto, "adoptedStyleSheets")) {
      Object.defineProperty(targetProto, "adoptedStyleSheets", {
        get: function () { return getAdoptedStyleSheets(this); },
        set: function (v) { setAdoptedStyleSheets(this, v); },
        configurable: true,
      });
    }
  }
  global.__capsurf_defineAdoptedStyleSheets = defineAdoptedStyleSheets;
  if (docProtoForStylesheets && !Object.getOwnPropertyDescriptor(docProtoForStylesheets, "adoptedStyleSheets")) {
    defineAdoptedStyleSheets(docProtoForStylesheets);
  }
  if (global.document && !Object.getOwnPropertyDescriptor(global.document, "adoptedStyleSheets")) {
    defineAdoptedStyleSheets(global.document);
  }
  const shadowRootProtoForStylesheets = (global.ShadowRoot && global.ShadowRoot.prototype) ? global.ShadowRoot.prototype : null;
  if (shadowRootProtoForStylesheets) {
    defineAdoptedStyleSheets(shadowRootProtoForStylesheets);
  }
  const parsedDocProtoForStylesheets = (global.ParsedDocument && global.ParsedDocument.prototype) ? global.ParsedDocument.prototype : null;
  if (parsedDocProtoForStylesheets) {
    defineAdoptedStyleSheets(parsedDocProtoForStylesheets);
  }

  // 8. Global getComputedStyle wrapper -> migrated to CP native cssom_computed_impl.cp
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_installGetComputedStyle === "function") {
    globalThis.__capsurf_installGetComputedStyle(global);
    globalThis.__capsurf_installGetComputedStyle(globalThis);
    if (typeof window !== "undefined") globalThis.__capsurf_installGetComputedStyle(window);
  }
  if (typeof globalThis !== "undefined" && typeof globalThis.CSSStyleValue !== "function") {
    function CSSStyleValue() {}
    CSSStyleValue.prototype.toString = function () { return ""; };
    function CSSUnitValue(value, unit) {
      this.value = Number(value);
      this.unit = String(unit || "number");
    }
    CSSUnitValue.prototype = Object.create(CSSStyleValue.prototype);
    CSSUnitValue.prototype.constructor = CSSUnitValue;
    CSSUnitValue.prototype.toString = function () {
      return this.unit === "number" ? String(this.value) : (this.unit === "percent" ? String(this.value) + "%" : String(this.value) + this.unit);
    };
    function CSSUnparsedValue(members) {
      const arr = Array.isArray(members) ? members.slice() : [];
      arr.__proto__ = CSSUnparsedValue.prototype;
      return arr;
    }
    CSSUnparsedValue.prototype = Object.create(Array.prototype);
    CSSUnparsedValue.prototype.constructor = CSSUnparsedValue;
    CSSUnparsedValue.prototype.toString = function () { return this.join(""); };
    global.CSSStyleValue = globalThis.CSSStyleValue = CSSStyleValue;
    global.CSSUnitValue = globalThis.CSSUnitValue = CSSUnitValue;
    global.CSSUnparsedValue = globalThis.CSSUnparsedValue = CSSUnparsedValue;
    if (typeof window !== "undefined") {
      window.CSSStyleValue = CSSStyleValue;
      window.CSSUnitValue = CSSUnitValue;
      window.CSSUnparsedValue = CSSUnparsedValue;
    }
  }
  if (typeof Element !== "undefined" && Element.prototype) {
    Element.prototype.computedStyleMap = function () {
      const el = this;
      return {
        get: function (prop) {
          const pname = String(prop || "");
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAtProperties === "function") {
            globalThis.__capsurf_syncAtProperties(el && el.ownerDocument);
          }
          const cs = typeof getComputedStyle === "function" ? getComputedStyle(el) : null;
          const v = cs ? String(cs.getPropertyValue(pname) || "").trim() : "";
          if (pname.startsWith("--")) {
            const reg = (typeof globalThis !== "undefined" && globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(pname)) ||
              _atProperties.get(pname);
            const syn = reg && reg.syntax ? String(reg.syntax).trim() : "*";
            const UnitCtor = (typeof globalThis !== "undefined" && globalThis.CSSUnitValue) || null;
            if (syn !== "*" && v && typeof UnitCtor === "function") {
              const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(px|em|rem|ex|ch|vw|vh|vmin|vmax|cm|mm|q|in|pt|pc|deg|rad|grad|turn|s|ms|dppx|dpi|dpcm|%)?$/i.exec(v);
              if (m) {
                const u = m[2] ? (m[2] === "%" ? "percent" : m[2].toLowerCase()) : "number";
                return new UnitCtor(Number(m[1]), u);
              }
            }
            const UnparsedCtor = (typeof globalThis !== "undefined" && globalThis.CSSUnparsedValue) || null;
            if (typeof UnparsedCtor === "function") return new UnparsedCtor(v ? [v] : []);
          }
          return { toString: function () { return v; } };
        },
        has: function (prop) {
          const cs = typeof getComputedStyle === "function" ? getComputedStyle(el) : null;
          return !!(cs && cs.getPropertyValue(prop));
        },
      };
    };
  }

})(typeof window !== "undefined" ? window : globalThis);
