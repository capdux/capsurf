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

  // =========================================================================
  // 8. Global getComputedStyle wrapper for var() resolution & padding/margin expansion
  // =========================================================================

  const _WIDE_KW_SET = new Set(["initial", "inherit", "unset", "revert", "revert-layer", "revert-rule"]);
  const _INHERITED_STD_PROPS = new Set([
    "color", "direction", "font-family", "font-size", "font-style", "font-variant", "font-weight",
    "letter-spacing", "line-height", "text-align", "text-indent", "text-transform", "visibility",
    "white-space", "word-spacing", "border-spacing", "border-collapse", "caption-side", "cursor",
    "empty-cells", "list-style", "list-style-image", "list-style-position", "list-style-type",
    "orphans", "quotes", "widows", "text-size-adjust", "dynamic-range-limit",
    "font-size-adjust", "font-synthesis", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-synthesis-position",
    "font-variant-alternates", "font-variant-caps", "font-variant-east-asian",
    "font-variant-ligatures", "font-variant-numeric",
    "math-depth", "math-style"
  ]);
  const _STD_INITIAL_VALUES = {
    "display": "inline",
    "text-size-adjust": "auto",
    "dynamic-range-limit": "no-limit",
    "math-depth": "0",
    "math-style": "normal",
    "border-spacing": "0px",
    "text-indent": "0px",
    "margin": "0px",
    "margin-top": "0px",
    "margin-right": "0px",
    "margin-bottom": "0px",
    "margin-left": "0px",
    "padding": "0px",
    "padding-top": "0px",
    "padding-right": "0px",
    "padding-bottom": "0px",
    "padding-left": "0px",
    "background-color": "rgba(0, 0, 0, 0)",
    "background-image": "none",
    "background-position": "0% 0%",
    "background-size": "auto",
    "background-repeat": "repeat",
    "background-attachment": "scroll",
    "background-origin": "padding-box",
    "background-clip": "border-box",
    "color": "rgb(0, 0, 0)",
    "white-space": "normal",
    "transition-duration": "0s",
    "transition-delay": "0s",
    "transition-property": "all",
    "transition-timing-function": "ease",
    "border-top-width": "0px",
    "border-right-width": "0px",
    "border-bottom-width": "0px",
    "border-left-width": "0px",
    "border-top-style": "none",
    "border-right-style": "none",
    "border-bottom-style": "none",
    "border-left-style": "none",
    "border-top-color": "rgb(0, 0, 0)",
    "border-right-color": "rgb(0, 0, 0)",
    "border-bottom-color": "rgb(0, 0, 0)",
    "border-left-color": "rgb(0, 0, 0)"
  };

  const _LONGHAND_TO_SHORTHANDS = Object.create(null);
  for (const _sh in SHORTHAND_EXPAND_LONGHANDS) {
    if (!Object.prototype.hasOwnProperty.call(SHORTHAND_EXPAND_LONGHANDS, _sh)) continue;
    const _lhs = SHORTHAND_EXPAND_LONGHANDS[_sh];
    for (let _i = 0; _i < _lhs.length; _i++) {
      const _lh = _lhs[_i];
      if (!_LONGHAND_TO_SHORTHANDS[_lh]) _LONGHAND_TO_SHORTHANDS[_lh] = [];
      _LONGHAND_TO_SHORTHANDS[_lh].push(_sh);
    }
  }

  const _UA_BLOCK_TAGS = new Set([
    "ADDRESS", "ARTICLE", "ASIDE", "BLOCKQUOTE", "BODY", "DD", "DETAILS", "DIALOG",
    "DIV", "DL", "DT", "FIELDSET", "FIGCAPTION", "FIGURE", "FOOTER", "FORM",
    "H1", "H2", "H3", "H4", "H5", "H6", "HEADER", "HGROUP", "HR", "HTML",
    "LI", "MAIN", "NAV", "OL", "P", "PRE", "SEARCH", "SECTION", "UL"
  ]);
  function getUaDefaultValue(el, prop) {
    if (prop === "display") {
      const tag = el && el.tagName ? String(el.tagName).toUpperCase() : "";
      if (_UA_BLOCK_TAGS.has(tag)) return "block";
      return "inline";
    }
    return Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null;
  }

  function calcSingleSelectorSpecificity(sel) {
    let ids = 0, cls = 0, typ = 0;
    const cleaned = sel.replace(/:where\([^()]*\)/gi, "").replace(/::[a-zA-Z0-9_-]+/g, () => { typ++; return ""; });
    for (let i = 0; i < cleaned.length; i++) {
      const c = cleaned[i];
      if (c === "#") { ids++; }
      else if (c === "." || c === "[") { cls++; if (c === "[") { const end = cleaned.indexOf("]", i); if (end !== -1) i = end; } }
      else if (c === ":" && cleaned[i + 1] !== ":") { cls++; }
      else if (/[a-zA-Z]/.test(c) && (i === 0 || /[\s>+~,(|]/.test(cleaned[i - 1]))) {
        let j = i;
        while (j < cleaned.length && /[a-zA-Z0-9_-]/.test(cleaned[j])) j++;
        if (cleaned[j] !== "|") typ++;
        i = j - 1;
      }
    }
    return [ids, cls, typ];
  }

  function calcMatchingSpecificity(el, selectorText, nsMap) {
    const parts = splitTopLevelComma(selectorText);
    let best = null;
    const useNs = nsMap && (nsMap.defaultNs !== null || (nsMap.prefixes && nsMap.prefixes.size > 0)) && typeof globalThis.__capsurf_matchesElementSelector === "function";
    for (let i = 0; i < parts.length; i++) {
      const s = parts[i].trim();
      if (!s) continue;
      let ok = false;
      try {
        ok = useNs ? globalThis.__capsurf_matchesElementSelector(el, s, null, true, nsMap) : (typeof el.matches === "function" && el.matches(s));
      } catch (e) {}
      if (!ok) continue;
      const sp = calcSingleSelectorSpecificity(s);
      if (!best || sp[0] > best[0] || (sp[0] === best[0] && (sp[1] > best[1] || (sp[1] === best[1] && sp[2] > best[2])))) {
        best = sp;
      }
    }
    return best;
  }

  function parseDeclsIntoMap(declText) {
    const map = new Map();
    if (!declText) return map;
    const parts = splitCssDeclarations(declText);
    for (let i = 0; i < parts.length; i++) {
      const colon = parts[i].indexOf(":");
      if (colon <= 0) continue;
      const rawName = parts[i].slice(0, colon).trim();
      const key = rawName.startsWith("--") ? rawName : rawName.toLowerCase();
      if (key === "--") continue;
      let val = parts[i].slice(colon + 1);
      let pri = "";
      if (/!\s*important\s*$/i.test(val.trim())) {
        pri = "important";
        val = val.replace(/!\s*important\s*$/i, "");
      }
      const trimmed = val.trim();
      if (key.startsWith("--")) {
        const stored = trimmed === "" ? " " : trimmed;
        const cur = map.get(key);
        if (!cur || cur.priority !== "important" || pri === "important") {
          map.set(key, { value: stored, priority: pri, seq: i });
        }
      } else if (trimmed !== "" || key === "initial-value") {
        const stored = (key === "initial-value" && trimmed === "") ? " " : trimmed;
        const cur = map.get(key);
        if (!cur || cur.priority !== "important" || pri === "important") {
          map.set(key, { value: stored, priority: pri, seq: i });
        }
      }
    }
    return map;
  }

  function collectDocCascadeData(el) {
    const doc = el?.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
    const rules = [];
    const regProps = Object.create(null);
    let hasNamespace = false;
    if (!doc || !doc.querySelectorAll) return { rules, regProps, hasNamespace };
    const styles = doc.querySelectorAll("style");
    let layerSeq = 0;
    let ruleSeq = 0;
    function walkBlock(text, layerOrder, parentSel, nsMap) {
      const chunks = splitStylesheetRules(text);
      for (let i = 0; i < chunks.length; i++) {
        const c = chunks[i];
        const rawCss = (c.cssText || "").trim();
        const nsM = rawCss.match(/^@namespace\s+(?:([a-zA-Z_-][a-zA-Z0-9_-]*)\s+)?(?:url\(\s*(?:"([^"]*)"|'([^']*)'|([^)"']*))\s*\)|"([^"]*)"|'([^']*)')\s*;?\s*$/i);
        if (nsM) {
          hasNamespace = true;
          const prefix = nsM[1] || "";
          const uri = nsM[2] ?? nsM[3] ?? (nsM[4] !== undefined ? nsM[4].trim() : undefined) ?? nsM[5] ?? nsM[6] ?? "";
          if (nsMap) {
            if (!prefix) nsMap.defaultNs = uri;
            else nsMap.prefixes.set(prefix, uri);
          }
          continue;
        }
        const rawSel = (c.selectorText || "").trim();
        if (!rawSel) continue;
        if (rawSel.startsWith("@property ")) {
          const pname = rawSel.slice(10).trim();
          if (pname.startsWith("--") && pname.length > 2) {
            const pm = parseDeclsIntoMap(c.declText || "");
            const synE = pm.get("syntax");
            const inhE = pm.get("inherits");
            const initE = pm.get("initial-value");
            if (synE && inhE) {
              let synStr = synE.value.trim();
              if ((synStr.startsWith('"') && synStr.endsWith('"')) || (synStr.startsWith("'") && synStr.endsWith("'"))) {
                synStr = synStr.slice(1, -1);
                const ps = parsePropertySyntax(synStr);
                const inhLow = inhE.value.trim().toLowerCase();
                if (ps && (inhLow === "true" || inhLow === "false")) {
                  const initVal = initE ? (initE.value.trim() === "" ? " " : initE.value.trim()) : null;
                  if ((initVal !== null && isValidRegisteredPropertyValue(synStr, initVal, true)) || (initVal === null && ps.universal)) {
                    const atObj = {
                      name: pname,
                      syntax: synStr,
                      initialValue: initVal,
                      inherits: inhLow === "true"
                    };
                    regProps[pname] = atObj;
                    _atProperties.set(pname, atObj);
                  }
                }
              }
            }
          }
          continue;
        }
        if (rawSel.startsWith("@layer")) {
          const myLayer = ++layerSeq;
          walkBlock(c.declText || "", myLayer, parentSel, nsMap);
          continue;
        }
        if (rawSel.startsWith("@")) {
          walkBlock(c.declText || "", layerOrder, parentSel, nsMap);
          continue;
        }
        const effSel = parentSel ? (rawSel.includes("&") ? rawSel.replace(/&/g, parentSel) : (parentSel + " " + rawSel)) : rawSel;
        const body = c.declText || "";
        if (body.includes("{")) {
          walkBlock(body, layerOrder, effSel, nsMap);
        } else {
          const decls = parseDeclsIntoMap(body);
          if (decls.size > 0) {
            rules.push({
              selectorText: effSel,
              layerOrder: layerOrder,
              ruleOrder: ++ruleSeq,
              decls: decls,
              nsMap: nsMap
            });
          }
        }
      }
    }
    for (let i = 0; i < styles.length; i++) {
      const nsMap = { defaultNs: null, prefixes: new Map() };
      walkBlock(styles[i].textContent || "", 1e9, "", nsMap);
    }
    // Also collect @property rules from any shadow roots in the document,
    // and normal rules from the element's own shadow root (if inside one).
    const elRoot = el && typeof el.getRootNode === "function" ? el.getRootNode() : null;
    const isElInShadow = !!(elRoot && elRoot !== doc && elRoot.host);
    const visitedRoots = new Set();
    function walkShadowRootsForCascade(rootNode) {
      if (!rootNode || visitedRoots.has(rootNode)) return;
      visitedRoots.add(rootNode);
      if (rootNode !== doc && typeof rootNode.querySelectorAll === "function") {
        const sStyles = rootNode.querySelectorAll("style");
        for (let i = 0; i < sStyles.length; i++) {
          const nsMap = { defaultNs: null, prefixes: new Map() };
          if (isElInShadow && rootNode === elRoot) {
            walkBlock(sStyles[i].textContent || "", 1e9, "", nsMap);
          } else {
            const chunks = splitStylesheetRules(sStyles[i].textContent || "");
            for (let ci = 0; ci < chunks.length; ci++) {
              const rawSel = (chunks[ci].selectorText || "").trim();
              if (rawSel.startsWith("@property ")) {
                walkBlock(chunks[ci].cssText || (rawSel + "{" + (chunks[ci].declText || "") + "}"), 1e9, "", nsMap);
              }
            }
          }
        }
      }
      if (typeof rootNode.querySelectorAll === "function") {
        const allEls = rootNode.querySelectorAll("*");
        for (let i = 0; i < allEls.length; i++) {
          const sr = allEls[i]._shadowRoot || allEls[i].shadowRoot;
          if (sr) walkShadowRootsForCascade(sr);
        }
      }
    }
    walkShadowRootsForCascade(doc);
    return { rules, regProps, hasNamespace };
  }

  let _lastAtPropEpochKey = "";
  const _atPropDocIds = typeof WeakMap === "function" ? new WeakMap() : null;
  let _nextAtPropDocId = 1;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_syncAtProperties = function (doc) {
      const d = doc || global.document || (typeof document !== "undefined" ? document : null);
      if (!d || !d.querySelectorAll) return;
      let docId = 0;
      if (_atPropDocIds) {
        docId = _atPropDocIds.get(d) || 0;
        if (!docId) { docId = _nextAtPropDocId++; _atPropDocIds.set(d, docId); }
      }
      const epochKey = String(docId) + ":" + String(globalThis.__capsurf_domMutationEpoch || 0) + ":" + String(globalThis.__capsurf_cssom_epoch || 0);
      if (epochKey === _lastAtPropEpochKey) return;
      _lastAtPropEpochKey = epochKey;
      _atProperties.clear();
      collectDocCascadeData({ ownerDocument: d });
    };
  }

  function getElementInlineDecl(el, prop, fromShorthand) {
    if (!el || !el.style || typeof el.style.getPropertyValue !== "function") return null;
    const v = el.style.getPropertyValue(prop);
    if (v === "" || v === undefined || v === null) return null;
    const pri = typeof el.style.getPropertyPriority === "function" ? (el.style.getPropertyPriority(prop) || "") : "";
    const seq = typeof el.style.__capsurf_getSeq === "function" ? el.style.__capsurf_getSeq(prop) : 0;
    return { value: v, priority: pri, layerOrder: 2e9, ruleOrder: 2e9, seq: seq, spec: [1e9, 0, 0], fromShorthand: fromShorthand || null };
  }

  function findWinningDecl(el, prop, cascade, maxLayerOrder, maxRuleOrder, skipDecls) {
    const candidates = [];
    const shList = !prop.startsWith("--") ? _LONGHAND_TO_SHORTHANDS[prop] : null;
    if (maxLayerOrder >= 2e9 && maxRuleOrder >= 2e9) {
      const inlineAttr = el.getAttribute ? (el.getAttribute("style") || "") : "";
      const inlineMap = inlineAttr ? parseDeclsIntoMap(inlineAttr) : null;
      const pushInline = (pName, fromSh, idxBias) => {
        const mapEntry = inlineMap ? inlineMap.get(pName) : null;
        const domVal = (el.style && typeof el.style.getPropertyValue === "function") ? el.style.getPropertyValue(pName) : "";
        const domPri = (el.style && typeof el.style.getPropertyPriority === "function") ? (el.style.getPropertyPriority(pName) || "") : "";
        const domSeq = (el.style && typeof el.style.__capsurf_getSeq === "function") ? el.style.__capsurf_getSeq(pName) : 0;
        if (domVal !== "" && domVal !== undefined && domVal !== null) {
          const seq = domSeq > 0 ? domSeq : (mapEntry && mapEntry.value === domVal ? mapEntry.seq : (1e6 + idxBias));
          candidates.push({ value: domVal, priority: domPri, layerOrder: 2e9, ruleOrder: 2e9, seq: seq, spec: [1e9, 0, 0], fromShorthand: fromSh });
        } else if (mapEntry) {
          candidates.push({ value: mapEntry.value, priority: mapEntry.priority, layerOrder: 2e9, ruleOrder: 2e9, seq: mapEntry.seq || 0, spec: [1e9, 0, 0], fromShorthand: fromSh });
        }
      };
      pushInline(prop, null, 0);
      if (shList) {
        for (let si = 0; si < shList.length; si++) {
          pushInline(shList[si], shList[si], si + 1);
        }
      }
    }
    const rules = cascade.rules;
    for (let i = 0; i < rules.length; i++) {
      const r = rules[i];
      if (r.layerOrder > maxLayerOrder) continue;
      if (r.layerOrder === maxLayerOrder && r.ruleOrder > maxRuleOrder) continue;
      const directD = r.decls.get(prop);
      let matchedSpec = null;
      let checkedMatch = false;
      const ensureMatch = () => {
        if (!checkedMatch) {
          checkedMatch = true;
          matchedSpec = calcMatchingSpecificity(el, r.selectorText, r.nsMap);
        }
        return matchedSpec;
      };
      if (directD) {
        const sp = ensureMatch();
        if (sp) {
          candidates.push({ value: directD.value, priority: directD.priority, layerOrder: r.layerOrder, ruleOrder: r.ruleOrder, seq: directD.seq || 0, spec: sp, fromShorthand: null });
        }
      }
      if (shList) {
        for (let si = 0; si < shList.length; si++) {
          const shName = shList[si];
          const shD = r.decls.get(shName);
          if (!shD) continue;
          const sp = ensureMatch();
          if (sp) {
            candidates.push({ value: shD.value, priority: shD.priority, layerOrder: r.layerOrder, ruleOrder: r.ruleOrder, seq: shD.seq || 0, spec: sp, fromShorthand: shName });
          }
        }
      }
    }
    if (candidates.length === 0) return null;
    candidates.sort((a, b) => {
      const ai = a.priority === "important" ? 1 : 0;
      const bi = b.priority === "important" ? 1 : 0;
      if (ai !== bi) return bi - ai;
      if (a.layerOrder !== b.layerOrder) return b.layerOrder - a.layerOrder;
      const sa = a.spec || [0, 0, 0], sb = b.spec || [0, 0, 0];
      if (sa[0] !== sb[0]) return sb[0] - sa[0];
      if (sa[1] !== sb[1]) return sb[1] - sa[1];
      if (sa[2] !== sb[2]) return sb[2] - sa[2];
      if (a.ruleOrder !== b.ruleOrder) return b.ruleOrder - a.ruleOrder;
      if ((a.seq || 0) !== (b.seq || 0)) return (b.seq || 0) - (a.seq || 0);
      if (a.fromShorthand && !b.fromShorthand) return 1;
      if (!a.fromShorthand && b.fromShorthand) return -1;
      return 0;
    });
    if (skipDecls && skipDecls.size > 0) {
      for (let ci = 0; ci < candidates.length; ci++) {
        const c = candidates[ci];
        const key = c.layerOrder + ":" + c.ruleOrder + ":" + c.priority + ":" + (c.seq || 0);
        if (!skipDecls.has(key)) return c;
      }
      return null;
    }
    return candidates[0];
  }

  function hasVarOrEnvCall(str) {
    return typeof str === "string" && /(?:^|[^a-zA-Z0-9_-])(?:var|env)\(/i.test(str);
  }

  function findFirstVarCall(str) {
    for (let i = 0; i < str.length - 3; i++) {
      const ch = str[i];
      let kind = "";
      if ((ch === "v" || ch === "V") && /^var\(/i.test(str.slice(i, i + 4)) && (i === 0 || !/[a-zA-Z0-9_-]/.test(str[i - 1]))) {
        kind = "var";
      } else if ((ch === "e" || ch === "E") && /^env\(/i.test(str.slice(i, i + 4)) && (i === 0 || !/[a-zA-Z0-9_-]/.test(str[i - 1]))) {
        kind = "env";
      }
      if (kind) {
        let depth = 1, inSq = false, inDq = false, commaIdx = -1, j = i + 4;
        for (; j < str.length && depth > 0; j++) {
          const c = str[j];
          if (inSq) { if (c === "\\" && j + 1 < str.length) { j++; continue; } if (c === "'") inSq = false; continue; }
          if (inDq) { if (c === "\\" && j + 1 < str.length) { j++; continue; } if (c === '"') inDq = false; continue; }
          if (c === "'") { inSq = true; continue; }
          if (c === '"') { inDq = true; continue; }
          if (c === "(") depth++;
          else if (c === ")") { depth--; if (depth === 0) break; }
          else if (c === "," && depth === 1 && commaIdx === -1) commaIdx = j;
        }
        if (depth === 0) {
          const rawName = (commaIdx !== -1 ? str.slice(i + 4, commaIdx) : str.slice(i + 4, j));
          const name = rawName.replace(/\/\*[\s\S]*?\*\//g, "").trim();
          const hasFb = commaIdx !== -1;
          const fb = hasFb ? str.slice(commaIdx + 1, j) : "";
          return { kind, start: i, end: j + 1, name, hasFb, fb };
        }
      }
    }
    return null;
  }

  const _SYS_COLOR_LIGHT = {
    canvas: "rgb(255, 255, 255)", canvastext: "rgb(0, 0, 0)", linktext: "rgb(0, 0, 238)",
    visitedtext: "rgb(85, 26, 139)", activetext: "rgb(255, 0, 0)", buttonface: "rgb(240, 240, 240)",
    buttontext: "rgb(0, 0, 0)", buttonborder: "rgb(118, 118, 118)", field: "rgb(255, 255, 255)",
    fieldtext: "rgb(0, 0, 0)", highlight: "rgb(0, 120, 215)", highlighttext: "rgb(255, 255, 255)",
    selecteditem: "rgb(0, 120, 215)", selecteditemtext: "rgb(255, 255, 255)", mark: "rgb(255, 255, 0)",
    marktext: "rgb(0, 0, 0)", graytext: "rgb(109, 109, 109)", accentcolor: "rgb(0, 120, 215)",
    accentcolortext: "rgb(255, 255, 255)", activeborder: "rgb(180, 180, 180)", activecaption: "rgb(153, 180, 209)",
    appworkspace: "rgb(171, 171, 171)", background: "rgb(0, 0, 0)", buttonhighlight: "rgb(255, 255, 255)",
    buttonshadow: "rgb(160, 160, 160)", captiontext: "rgb(0, 0, 0)", inactiveborder: "rgb(244, 247, 252)",
    inactivecaption: "rgb(191, 205, 219)", inactivecaptiontext: "rgb(0, 0, 0)", infobackground: "rgb(255, 255, 225)",
    infotext: "rgb(0, 0, 0)", menu: "rgb(240, 240, 240)", menutext: "rgb(0, 0, 0)",
    scrollbar: "rgb(200, 200, 200)", threeddarkshadow: "rgb(105, 105, 105)", threedface: "rgb(240, 240, 240)",
    threedhighlight: "rgb(255, 255, 255)", threedlightshadow: "rgb(227, 227, 227)", threedshadow: "rgb(160, 160, 160)",
    window: "rgb(255, 255, 255)", windowframe: "rgb(100, 100, 100)", windowtext: "rgb(0, 0, 0)",
  };
  const _SYS_COLOR_DARK = {
    canvas: "rgb(18, 18, 18)", canvastext: "rgb(255, 255, 255)", linktext: "rgb(158, 158, 255)",
    visitedtext: "rgb(208, 173, 240)", activetext: "rgb(255, 158, 158)", buttonface: "rgb(59, 59, 59)",
    buttontext: "rgb(255, 255, 255)", buttonborder: "rgb(133, 133, 133)", field: "rgb(59, 59, 59)",
    fieldtext: "rgb(255, 255, 255)", highlight: "rgb(26, 115, 232)", highlighttext: "rgb(255, 255, 255)",
    selecteditem: "rgb(26, 115, 232)", selecteditemtext: "rgb(255, 255, 255)", mark: "rgb(255, 255, 0)",
    marktext: "rgb(0, 0, 0)", graytext: "rgb(166, 166, 166)", accentcolor: "rgb(26, 115, 232)",
    accentcolortext: "rgb(255, 255, 255)", activeborder: "rgb(80, 80, 80)", activecaption: "rgb(40, 50, 60)",
    appworkspace: "rgb(40, 40, 40)", background: "rgb(0, 0, 0)", buttonhighlight: "rgb(100, 100, 100)",
    buttonshadow: "rgb(30, 30, 30)", captiontext: "rgb(255, 255, 255)", inactiveborder: "rgb(50, 50, 50)",
    inactivecaption: "rgb(60, 60, 60)", inactivecaptiontext: "rgb(200, 200, 200)", infobackground: "rgb(50, 50, 40)",
    infotext: "rgb(255, 255, 255)", menu: "rgb(30, 30, 30)", menutext: "rgb(255, 255, 255)",
    scrollbar: "rgb(60, 60, 60)", threeddarkshadow: "rgb(20, 20, 20)", threedface: "rgb(59, 59, 59)",
    threedhighlight: "rgb(100, 100, 100)", threedlightshadow: "rgb(80, 80, 80)", threedshadow: "rgb(30, 30, 30)",
    window: "rgb(18, 18, 18)", windowframe: "rgb(80, 80, 80)", windowtext: "rgb(255, 255, 255)",
  };
  const _SYS_COLOR_RE = /\b(activetext|buttonborder|buttonface|buttontext|canvas|canvastext|field|fieldtext|graytext|highlight|highlighttext|linktext|mark|marktext|selecteditem|selecteditemtext|visitedtext|accentcolor|accentcolortext|activeborder|activecaption|appworkspace|background|buttonhighlight|buttonshadow|captiontext|inactiveborder|inactivecaption|inactivecaptiontext|infobackground|infotext|menu|menutext|scrollbar|threeddarkshadow|threedface|threedhighlight|threedlightshadow|threedshadow|window|windowframe|windowtext)\b/gi;
  function resolveSystemColorForEl(el, val, cascade) {
    if (!val || typeof val !== "string" || !_SYS_COLOR_RE.test(val)) return val;
    _SYS_COLOR_RE.lastIndex = 0;
    let isDark = false;
    if (el && el.nodeType === 1 && cascade) {
      const cs = resolvePropCascade(el, "color-scheme", cascade, 2e9, 2e9, new Set(), false, new Set());
      if (cs && /\bdark\b/i.test(cs)) {
        const toks = cs.trim().toLowerCase().split(/\s+/);
        if (toks[0] === "dark") isDark = true;
      }
    }
    const map = isDark ? _SYS_COLOR_DARK : _SYS_COLOR_LIGHT;
    return val.replace(_SYS_COLOR_RE, (m) => map[m.toLowerCase()] || m);
  }

  function resolvePropCascade(el, prop, cascade, maxLayerOrder, maxRuleOrder, visited, isInheritedWalk, cyclicSet, skipDecls) {
    if (!el || el.nodeType !== 1) return null;
    const isCustom = prop.startsWith("--");
    if (isCustom && !isInheritedWalk) {
      if (visited.has(prop)) return null;
      visited.add(prop);
    }
    try {
      const reg = isCustom ? (_registeredProperties.get(prop) || cascade.regProps[prop] || null) : null;
      const canonCustom = (v) => {
        if (v !== null && v !== undefined && isCustom && reg && reg.syntax && reg.syntax.trim() !== "*" &&
            typeof globalThis !== "undefined" && typeof globalThis.__capsurf_canonicalizeRegisteredPropVal === "function") {
          let fsPx = 16;
          if (prop !== "font-size" && (!visited || !visited.has("font-size"))) {
            const fsRaw = resolvePropCascade(el, "font-size", cascade, 2e9, 2e9, visited || new Set(), false, cyclicSet);
            const fm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(String(fsRaw || "").trim());
            if (fm) fsPx = parseFloat(fm[1]) || 16;
          }
          return globalThis.__capsurf_canonicalizeRegisteredPropVal(reg.syntax, v, fsPx, el);
        }
        return v;
      };
      const d = findWinningDecl(el, prop, cascade, maxLayerOrder, maxRuleOrder, skipDecls);
      if (!d) {
        if (isCustom) {
          if (reg && !reg.inherits) return canonCustom(reg.initialValue);
          const parent = el.parentElement || el.parentNode;
          return (parent && parent.nodeType === 1) ? resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet) : canonCustom(reg ? reg.initialValue : null);
        }
        if (_INHERITED_STD_PROPS.has(prop)) {
          const parent = el.parentElement || el.parentNode;
          if (parent && parent.nodeType === 1) {
            const pv = resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet);
            if (pv !== null) return pv;
          }
        }
        return Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null;
      }

      let val = d.value;
      if (hasVarOrEnvCall(val)) {
        const substituted = substituteVarsWithCascade(el, val, cascade, visited, cyclicSet, isCustom ? prop : null);
        if (substituted === null) {
          if (isCustom && !reg) return null;
          if (isCustom && reg && (!reg.syntax || reg.syntax.trim() === "*")) return "";
          val = "unset";
        } else if (isCustom && reg && reg.syntax && reg.syntax.trim() !== "*" && !isValidRegisteredPropertyValue(reg.syntax, substituted, false)) {
          val = "unset";
        } else {
          val = substituted;
        }
      } else if (isCustom && reg && reg.syntax && reg.syntax.trim() !== "*" && !_WIDE_KW_SET.has(val.trim().toLowerCase()) && !isValidRegisteredPropertyValue(reg.syntax, val, false)) {
        val = "unset";
      }

      const low = val.trim().toLowerCase();
      if (_WIDE_KW_SET.has(low)) {
        if (low === "initial") {
          if (isCustom) return reg ? reg.initialValue : null;
          return Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null;
        }
        if (low === "inherit") {
          const parent = el.parentElement || el.parentNode;
          if (parent && parent.nodeType === 1) {
            return resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet);
          }
          return isCustom ? (reg ? reg.initialValue : null) : (Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null);
        }
        if (low === "unset") {
          if (isCustom) {
            if (reg && !reg.inherits) return reg.initialValue;
            const parent = el.parentElement || el.parentNode;
            return (parent && parent.nodeType === 1) ? resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet) : (reg ? reg.initialValue : null);
          }
          if (_INHERITED_STD_PROPS.has(prop)) {
            const parent = el.parentElement || el.parentNode;
            if (parent && parent.nodeType === 1) return resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet);
          }
          return Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null;
        }
        if (low === "revert") {
          if (isCustom) {
            if (reg && !reg.inherits) return reg.initialValue;
            const parent = el.parentElement || el.parentNode;
            return (parent && parent.nodeType === 1) ? resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet) : (reg ? reg.initialValue : null);
          }
          return getUaDefaultValue(el, prop);
        }
        if (low === "revert-layer") {
          return resolvePropCascade(el, prop, cascade, d.layerOrder - 1, 2e9, visited, true, cyclicSet);
        }
        if (low === "revert-rule") {
          if (d.layerOrder >= 2e9) {
            return resolvePropCascade(el, prop, cascade, 1e9, 2e9, visited, true, cyclicSet, skipDecls);
          }
          const nextSkip = new Set(skipDecls || []);
          nextSkip.add(d.layerOrder + ":" + d.ruleOrder + ":" + d.priority + ":" + (d.seq || 0));
          return resolvePropCascade(el, prop, cascade, maxLayerOrder, maxRuleOrder, visited, true, cyclicSet, nextSkip);
        }
      }

      if (d.fromShorthand) {
        const shVal = val.trim();
        let lhVal = null;
        if (shVal && isValidCssValue(d.fromShorthand, shVal)) {
          const normSh = normalizeCssSpecifiedValue(d.fromShorthand, shVal);
          const expanded = expandCssShorthand(d.fromShorthand, normSh);
          if (expanded) {
            for (let ei = 0; ei < expanded.length; ei++) {
              if (expanded[ei][0] === prop) {
                lhVal = expanded[ei][1];
                break;
              }
            }
          }
        }
        if (lhVal === null) {
          if (_INHERITED_STD_PROPS.has(prop)) {
            const parent = el.parentElement || el.parentNode;
            if (parent && parent.nodeType === 1) return resolvePropCascade(parent, prop, cascade, 2e9, 2e9, visited, true, cyclicSet);
          }
          return Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop) ? _STD_INITIAL_VALUES[prop] : null;
        }
        val = lhVal;
      }
      if (!isCustom && (prop === "color" || prop.endsWith("-color") || prop === "box-shadow" || prop === "text-shadow" || prop === "fill" || prop === "stroke" || MULTI_COLOR_PROPS.has(prop))) {
        val = resolveSystemColorForEl(el, val, cascade);
      }
      return isCustom ? canonCustom(val) : val;
    } finally {
      if (isCustom && !isInheritedWalk) visited.delete(prop);
    }
  }

  function substituteVarsWithCascade(el, val, cascade, visited, cyclicSet, ownerProp) {
    if (!val || typeof val !== "string" || !hasVarOrEnvCall(val)) return val;
    let res = val;
    let guard = 0;
    while (guard++ < 32) {
      const call = findFirstVarCall(res);
      if (!call) break;
      let replacement = null;
      if (call.kind === "env") {
        if (!/^[a-zA-Z_-][a-zA-Z0-9_-]*(?:\s+(?:0|[1-9][0-9]*))*$/.test(call.name)) {
          return null;
        }
        // No built-in env variables resolve differently here; use fallback or guaranteed-invalid
        if (!call.hasFb) {
          return null;
        }
        replacement = (call.start === 0 && call.end === res.length && call.fb.trim() !== "") ? call.fb.trim() : call.fb;
      } else {
        if (!/^--[a-zA-Z0-9_-]+$/.test(call.name) && !call.name.startsWith("--")) {
          return null;
        }
        if (call.name === "--" || !call.name.startsWith("--")) {
          if (!call.hasFb) return null;
        }
        if (visited.has(call.name)) {
          if (cyclicSet) {
            let inCycle = false;
            for (const vp of visited) {
              if (vp === call.name) inCycle = true;
              if (inCycle) cyclicSet.add(vp);
            }
          }
          return null;
        }
        if (call.name.startsWith("--") && call.name.length > 2) {
          replacement = resolvePropCascade(el, call.name, cascade, 2e9, 2e9, visited, false, cyclicSet);
        }
        if (replacement === null || replacement === undefined) {
          if (cyclicSet && ownerProp && cyclicSet.has(ownerProp)) {
            if (hasVarOrEnvCall(res.slice(call.end))) {
              substituteVarsWithCascade(el, res.slice(call.end), cascade, visited, cyclicSet, ownerProp);
            }
            return null;
          }
          if (!call.hasFb) {
            if (hasVarOrEnvCall(res.slice(call.end))) {
              substituteVarsWithCascade(el, res.slice(call.end), cascade, visited, cyclicSet, ownerProp);
            }
            return null;
          }
          replacement = (call.start === 0 && call.end === res.length && call.fb.trim() !== "") ? call.fb.trim() : call.fb;
        }
      }
      if (hasVarOrEnvCall(replacement)) {
        replacement = substituteVarsWithCascade(el, replacement, cascade, visited, cyclicSet, ownerProp);
        if (replacement === null) return null;
      }
      const beforeChar = call.start > 0 ? res[call.start - 1] : "";
      const afterChar = call.end < res.length ? res[call.end] : "";
      let repStr = String(replacement);
      if (repStr.length > 0) {
        if (beforeChar && /[a-zA-Z0-9_-]/.test(beforeChar) && /^[a-zA-Z0-9_-]/.test(repStr)) {
          repStr = " " + repStr;
        }
        if (afterChar && (afterChar === "%" || /[a-zA-Z0-9_-]/.test(afterChar)) && /[a-zA-Z0-9_.-]$/.test(repStr)) {
          repStr = repStr + " ";
        }
      }
      res = res.slice(0, call.start) + repStr + res.slice(call.end);
    }
    return res;
  }

  function resolveCssVars(el, val) {
    if (!val || typeof val !== "string" || !hasVarOrEnvCall(val)) return val;
    const cascade = collectDocCascadeData(el);
    const out = substituteVarsWithCascade(el, val, cascade, new Set(), new Set(), null);
    return out === null ? "" : out;
  }

  function resolveWithCascadeIfNeeded(el, prop, val) {
    if (!el || el.nodeType !== 1) return val;
    const isCustom = prop.startsWith("--");
    const low = typeof val === "string" ? val.trim().toLowerCase() : "";
    const hasSpecialVal = typeof val === "string" && (hasVarOrEnvCall(val) || low === "revert-layer" || low === "revert-rule");
    if (!hasSpecialVal && val && typeof globalThis !== "undefined" &&
        ((typeof globalThis.__capsurf_hasAnyCssAnimState === "function" && globalThis.__capsurf_hasAnyCssAnimState(el)) ||
         (typeof globalThis.__capsurf_hasWebAnimForEl === "function" && globalThis.__capsurf_hasWebAnimForEl(el)) ||
         (typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(el)))) {
      return val;
    }
    if (isCustom) {
      const cascade = collectDocCascadeData(el);
      const win = findWinningDecl(el, prop, cascade, 2e9, 2e9);
      if (!val || _WIDE_KW_SET.has(low) || hasVarOrEnvCall(val) || (win && (hasVarOrEnvCall(win.value) || _WIDE_KW_SET.has(win.value.trim().toLowerCase())))) {
        const r = resolvePropCascade(el, prop, cascade, 2e9, 2e9, new Set(), false, new Set());
        if (r !== null && r !== undefined) return r;
        if (_WIDE_KW_SET.has(low) || (win && hasVarOrEnvCall(win.value))) return "";
      }
      return val;
    }
    let maybeAuthoredVar = hasSpecialVal;
    const _ADV_COLOR_RE = /\b(?:color-mix|contrast-color|light-dark)\(|\bfrom\s+|@layer|@property|@namespace|\b(?:activetext|buttonborder|buttonface|buttontext|canvas|canvastext|field|fieldtext|graytext|highlight|highlighttext|linktext|visitedtext|mark|marktext|selecteditem|selecteditemtext|accentcolor|accentcolortext|menu|menutext|window|windowtext)\b/i;
    const isAdvColorProp = prop === "color" || prop.endsWith("-color") || prop === "box-shadow" || prop === "text-shadow" || prop === "fill" || prop === "stroke" || MULTI_COLOR_PROPS.has(prop);
    const isColorOnlyProp = prop === "color" || prop.endsWith("-color");
    if (!maybeAuthoredVar) {
      const inlineAttr = el.getAttribute ? (el.getAttribute("style") || "") : "";
      if (hasVarOrEnvCall(inlineAttr) || _ADV_COLOR_RE.test(inlineAttr) || /\brevert-rule\b/i.test(inlineAttr) || (isColorOnlyProp && /\bcurrentcolor\b/i.test(inlineAttr))) maybeAuthoredVar = true;
      else if (isColorOnlyProp && el.style && typeof el.style.getPropertyValue === "function" && /\bcurrentcolor\b/i.test(el.style.getPropertyValue(prop) || "")) {
        maybeAuthoredVar = true;
      } else {
        const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
        if (doc && doc.querySelectorAll) {
          const inlineOnly = (typeof globalThis !== "undefined" && globalThis.__capsurf_inlineStyleEpoch) || 0;
          const treeDe = ((typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0) - inlineOnly;
          const sheetCe = ((typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0) - inlineOnly;
          let cache = doc._advColorStyleCache;
          if (!cache || cache.treeDe !== treeDe || cache.sheetCe !== sheetCe) {
            let hasAdv = false;
            let hasCurrentColor = false;
            const styles = doc.querySelectorAll("style");
            for (let i = 0; i < styles.length; i++) {
              const txt = styles[i].textContent || "";
              if (hasVarOrEnvCall(txt) || _ADV_COLOR_RE.test(txt)) {
                hasAdv = true;
                break;
              }
              if (!hasCurrentColor && /\bcurrentcolor\b/i.test(txt)) {
                hasCurrentColor = true;
              }
            }
            cache = { treeDe, sheetCe, hasAdv, hasCurrentColor };
            doc._advColorStyleCache = cache;
          }
          if (cache.hasAdv || (isColorOnlyProp && cache.hasCurrentColor)) {
            maybeAuthoredVar = true;
          }
        }
      }
    }
    if (!maybeAuthoredVar) return val;
    const cascade = collectDocCascadeData(el);
    const win = findWinningDecl(el, prop, cascade, 2e9, 2e9);
    if (win && (hasVarOrEnvCall(win.value) || _WIDE_KW_SET.has(win.value.trim().toLowerCase()) || prop === "white-space" || cascade.hasNamespace || (isAdvColorProp && _ADV_COLOR_RE.test(win.value)) || (isColorOnlyProp && /\bcurrentcolor\b/i.test(win.value)))) {
      const resolved = resolvePropCascade(el, prop, cascade, 2e9, 2e9, new Set(), false, new Set());
      if (resolved !== null && resolved !== undefined) {
        if (!isValidCssValue(prop, resolved)) {
          if (_INHERITED_STD_PROPS.has(prop)) {
            const parent = el.parentElement || el.parentNode;
            if (parent && parent.nodeType === 1) {
              const pv = resolvePropCascade(parent, prop, cascade, 2e9, 2e9, new Set(), true, new Set());
              if (pv !== null && pv !== undefined) return pv;
            }
          }
          if (Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop)) {
            return _STD_INITIAL_VALUES[prop];
          }
        }
        return resolved;
      }
      if (Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop)) {
        return _STD_INITIAL_VALUES[prop];
      }
    }
    if (!win && cascade.hasNamespace && Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop)) {
      return _STD_INITIAL_VALUES[prop];
    }
    if (typeof val === "string" && val.includes("var(")) {
      const out = substituteVarsWithCascade(el, val, cascade, new Set(), new Set(), null);
      if (out === null || (!isValidCssValue(prop, out) && Object.prototype.hasOwnProperty.call(_STD_INITIAL_VALUES, prop))) {
        return _STD_INITIAL_VALUES[prop] || "";
      }
      return out;
    }
    return val;
  }
  global.__capsurf_normalizeSingleColor = normalizeSingleColor;
  global.__capsurf_normalizeCssColor = normalizeCssColor;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_normalizeSingleColor = normalizeSingleColor;
    globalThis.__capsurf_normalizeCssColor = normalizeCssColor;
  }

  function lookupNamedColorRgb(name) {
    return typeof globalThis !== "undefined" && typeof globalThis.__capsurf_named_color_rgb === "function"
      ? globalThis.__capsurf_named_color_rgb(name)
      : null;
  }

  const _c4 = (function () {
    const srgbToLin = (c) => (Math.abs(c) <= 0.04045 ? c / 12.92 : Math.sign(c) * Math.pow((Math.abs(c) + 0.055) / 1.055, 2.4));
    const linToSrgb = (c) => (Math.abs(c) <= 0.0031308 ? 12.92 * c : Math.sign(c) * (1.055 * Math.pow(Math.abs(c), 1 / 2.4) - 0.055));
    const a98ToLin = (c) => Math.sign(c) * Math.pow(Math.abs(c), 563 / 256);
    const linToA98 = (c) => Math.sign(c) * Math.pow(Math.abs(c), 256 / 563);
    const prophotoToLin = (c) => (Math.abs(c) <= 16 / 512 ? c / 16 : Math.sign(c) * Math.pow(Math.abs(c), 1.8));
    const linToProphoto = (c) => (Math.abs(c) < 1 / 512 ? 16 * c : Math.sign(c) * Math.pow(Math.abs(c), 1 / 1.8));
    const rec2020ToLin = (c) => {
      const a = 1.09929682680944, b = 0.018053968510807;
      return Math.abs(c) < b * 4.5 ? c / 4.5 : Math.sign(c) * Math.pow((Math.abs(c) + a - 1) / a, 1 / 0.45);
    };
    const linToRec2020 = (c) => {
      const a = 1.09929682680944, b = 0.018053968510807;
      return Math.abs(c) < b ? 4.5 * c : Math.sign(c) * (a * Math.pow(Math.abs(c), 0.45) - (a - 1));
    };

    const linSrgbToXyzD65 = (r, g, b) => [
      0.4123907992659595 * r + 0.357584339383878 * g + 0.1804807884018343 * b,
      0.21263900587151036 * r + 0.715168678767756 * g + 0.07219231536073371 * b,
      0.01933081871559185 * r + 0.11919477979462599 * g + 0.9505321522496607 * b,
    ];
    const xyzD65ToLinSrgb = (x, y, z) => [
      3.2409699419045213 * x - 1.5373831775700935 * y - 0.4986107602930033 * z,
      -0.9692436362808798 * x + 1.8759675015077206 * y + 0.04155505740717561 * z,
      0.05563007969699361 * x - 0.20397695888897657 * y + 1.0569715142428786 * z,
    ];
    const linP3ToXyzD65 = (r, g, b) => [
      0.4865709486482162 * r + 0.26566769316909306 * g + 0.1982172852343625 * b,
      0.2289745640697488 * r + 0.6917385218365064 * g + 0.079286914093745 * b,
      0.04511338185890264 * g + 1.043944368900976 * b,
    ];
    const xyzD65ToLinP3 = (x, y, z) => [
      2.493496911941425 * x - 0.9313836179191239 * y - 0.40271078445071684 * z,
      -0.8294889695615747 * x + 1.7626640603183463 * y + 0.023624685841943577 * z,
      0.03584583024378447 * x - 0.07617238926804182 * y + 0.9568845240076872 * z,
    ];
    const linA98ToXyzD65 = (r, g, b) => [
      0.5766690429101305 * r + 0.1855582379065463 * g + 0.1882286462349947 * b,
      0.29734497525053605 * r + 0.6273635662554661 * g + 0.07529145849399788 * b,
      0.02703136138641234 * r + 0.07068885253582723 * g + 0.9913375368376388 * b,
    ];
    const xyzD65ToLinA98 = (x, y, z) => [
      2.0415879038107465 * x - 0.5650069742788596 * y - 0.34473135077832956 * z,
      -0.9692436362808795 * x + 1.8759675015077202 * y + 0.04155505740717557 * z,
      0.013444280632031142 * x - 0.11836239223101838 * y + 1.0151749943912054 * z,
    ];
    const linRec2020ToXyzD65 = (r, g, b) => [
      0.6369580483012914 * r + 0.14461690358620832 * g + 0.1688809751641721 * b,
      0.2627002120112671 * r + 0.6779980715188708 * g + 0.05930171646986196 * b,
      0.028072693049087428 * g + 1.060985057710791 * b,
    ];
    const xyzD65ToLinRec2020 = (x, y, z) => [
      1.7166511879712674 * x - 0.35567078377639233 * y - 0.25336628137365974 * z,
      -0.6666843518324892 * x + 1.6164812366349395 * y + 0.01576854581391113 * z,
      0.017639857445310783 * x - 0.042770613257808524 * y + 0.9421031212354738 * z,
    ];
    const linProphotoToXyzD50 = (r, g, b) => [
      0.7977604896723027 * r + 0.13518583717574031 * g + 0.0313493495815248 * b,
      0.2880711282292934 * r + 0.7118432178101014 * g + 0.00008565396060525902 * b,
      0.8251046025104601 * b,
    ];
    const xyzD50ToLinProphoto = (x, y, z) => [
      1.3457989731028281 * x - 0.25558010007997534 * y - 0.05110628506753401 * z,
      -0.5446224939028347 * x + 1.5082327413132781 * y + 0.02053603239147973 * z,
      1.2119675456389454 * z,
    ];
    const xyzD65ToXyzD50 = (x, y, z) => [
      1.0479298208405488 * x + 0.022946793341019088 * y - 0.05019222954313557 * z,
      0.029627815688159344 * x + 0.990434484573249 * y - 0.01707382502938514 * z,
      -0.009243058152591178 * x + 0.015055144896577895 * y + 0.7518742899580008 * z,
    ];
    const xyzD50ToXyzD65 = (x, y, z) => [
      0.9554734527042182 * x - 0.023098536874261423 * y + 0.0632593086610217 * z,
      -0.028369706963208136 * x + 1.0099954580058226 * y + 0.021041398966943008 * z,
      0.012314001688319899 * x - 0.020507696433477912 * y + 1.3303659366080753 * z,
    ];

    const D50_X = 0.3457 / 0.3585, D50_Y = 1.0, D50_Z = (1 - 0.3457 - 0.3585) / 0.3585;
    const xyzD50ToLab = (x, y, z) => {
      const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
      const fx = f(x / D50_X), fy = f(y / D50_Y), fz = f(z / D50_Z);
      return [116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)];
    };
    const labToXyzD50 = (L, a, b) => {
      const k = 24389 / 27, e = 216 / 24389;
      const f1 = (L + 16) / 116, f0 = a / 500 + f1, f2 = f1 - b / 200;
      const xr = f0 * f0 * f0 > e ? f0 * f0 * f0 : (116 * f0 - 16) / k;
      const yr = L > k * e ? Math.pow((L + 16) / 116, 3) : L / k;
      const zr = f2 * f2 * f2 > e ? f2 * f2 * f2 : (116 * f2 - 16) / k;
      return [xr * D50_X, yr * D50_Y, zr * D50_Z];
    };
    const linSrgbToOklab = (lr, lg, lb) => {
      const l_ = Math.cbrt(0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb);
      const m_ = Math.cbrt(0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb);
      const s_ = Math.cbrt(0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb);
      return [
        0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_,
      ];
    };
    const oklabToLinSrgb = (L, a, b) => {
      const l_ = L + 0.3963377774 * a + 0.2158037573 * b;
      const m_ = L - 0.1055613458 * a - 0.0638541728 * b;
      const s_ = L - 0.0894841775 * a - 1.2914855480 * b;
      const l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
      return [
        4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s,
      ];
    };
    const srgbToHsl = (r, g, b) => {
      const max = Math.max(r, g, b), min = Math.min(r, g, b), d = max - min;
      const l = (min + max) / 2;
      let h = null, s = 0;
      if (d > 1e-7) {
        s = (l === 0 || l === 1) ? 0 : (max - l) / Math.min(l, 1 - l);
        if (max === r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (max === g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h *= 60;
        if (s < 0) { h = (h + 180) % 360; s = -s; }
      }
      return [h, s * 100, l * 100];
    };
    const hslToSrgb = (h, sPct, lPct) => {
      const hh = h === null ? 0 : (((h % 360) + 360) % 360);
      const s = sPct / 100, l = lPct / 100;
      const a = s * Math.min(l, 1 - l);
      const f = (n) => { const k = (n + hh / 30) % 12; return l - a * Math.max(-1, Math.min(k - 3, 9 - k, 1)); };
      return [f(0), f(8), f(4)];
    };
    const srgbToHwb = (r, g, b) => {
      const max = Math.max(r, g, b), min = Math.min(r, g, b), d = max - min;
      let h = null;
      if (d > 1e-7) {
        if (max === r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (max === g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h *= 60;
      }
      const w = min * 100, bk = (1 - max) * 100;
      if (w + bk >= 100 - 1e-5) h = null;
      return [h, w, bk];
    };
    const hwbToSrgb = (h, wPct, bPct) => {
      const w = wPct / 100, bk = bPct / 100;
      if (w + bk >= 1) { const g = w / (w + bk); return [g, g, g]; }
      const hh = h === null ? 0 : (((h % 360) + 360) % 360);
      const f = (n) => { const k = (n + hh / 30) % 12; return 0.5 - 0.5 * Math.max(-1, Math.min(k - 3, 9 - k, 1)); };
      const fac = 1 - w - bk;
      return [f(0) * fac + w, f(8) * fac + w, f(4) * fac + w];
    };

    const CAT_MAP = {
      "srgb": ["r", "g", "b"], "srgb-linear": ["r", "g", "b"],
      "display-p3": ["r", "g", "b"], "display-p3-linear": ["r", "g", "b"],
      "a98-rgb": ["r", "g", "b"], "prophoto-rgb": ["r", "g", "b"], "rec2020": ["r", "g", "b"],
      "xyz-d65": ["r", "g", "b"], "xyz-d50": ["r", "g", "b"],
      "lab": ["L", "a", "b"], "oklab": ["L", "a", "b"],
      "lch": ["L", "C", "H"], "oklch": ["L", "C", "H"],
      "hsl": ["H", "C", "L"], "hwb": ["H", "W", "B"],
    };

    const parseNumOrNone = (tok) => {
      if (!tok) return null;
      let t = tok.trim().toLowerCase();
      if (t === "none") return null;
      if (/^calc\((.+)\)$/i.test(t)) {
        if (typeof evalColorExpr === "function") {
          const ev = evalColorExpr(t);
          if (ev !== t && !/^(?:calc|min|max|clamp)\(/i.test(ev)) {
            t = ev;
          }
        }
        if (/^calc\((.+)\)$/i.test(t)) {
          const inner = t.slice(5, -1).trim();
          if (/^[0-9eE.+\-*/()\s]+$/.test(inner)) {
            try {
              const rv = Function('"use strict"; return (' + inner + ');')();
              if (typeof rv === "number" && isFinite(rv)) return rv;
            } catch (e) {}
          }
          return NaN;
        }
      }
      if (/^(?:var|env|min|max|clamp)\(/i.test(t)) return NaN;
      const v = parseFloat(t);
      if (isNaN(v)) return NaN;
      return t.endsWith("%") ? (v / 100) : v;
    };

    const parseAnyColor = (cStr) => {
      if (!cStr || typeof cStr !== "string") return null;
      const raw = cStr.trim();
      if (!raw || /^(?:currentcolor|inherit|initial|unset|revert|revert-layer)$/i.test(raw)) return null;
      if (/^contrast-color\(/i.test(raw)) {
        const cc = evalContrastColor(raw);
        if (!cc) return null;
        return parseAnyColor(cc);
      }
      if (/\bfrom\s+/i.test(raw)) {
        const resolved = resolveRelativeColor(raw, "rgb(0, 0, 0)");
        if (resolved && resolved !== raw && !/\bfrom\s+/i.test(resolved)) {
          return parseAnyColor(resolved);
        }
      }
      if (/^rgba?\s*\(/i.test(raw) && /\bnone\b/i.test(raw)) {
        const m = raw.match(/^rgba?\(\s*([^\s,/]+)\s+([^\s,/]+)\s+([^\s,/]+)(?:\s*\/\s*([^\s)]+))?\s*\)$/i);
        if (m) {
          const to01 = (tok) => {
            const tl = tok.toLowerCase();
            if (tl === "none") return null;
            const n = parseFloat(tl);
            if (isNaN(n)) return NaN;
            return tl.endsWith("%") ? n / 100 : n / 255;
          };
          const r = to01(m[1]), g = to01(m[2]), b = to01(m[3]);
          const a = m[4] !== undefined ? parseNumOrNone(m[4]) : 1;
          if (!Number.isNaN(r) && !Number.isNaN(g) && !Number.isNaN(b) && !Number.isNaN(a)) {
            return { space: "srgb", ch: [r, g, b, a] };
          }
        }
      }
      const nc = normalizeSingleColor(raw);
      if (!nc || typeof nc !== "string") return null;
      const low = nc.trim().toLowerCase();
      if (low === "transparent") return { space: "srgb", ch: [0, 0, 0, 0] };
      const rm = /^rgba?\(\s*([0-9.eE+-]+)\s*,\s*([0-9.eE+-]+)\s*,\s*([0-9.eE+-]+)(?:\s*,\s*([0-9.eE+-]+))?\s*\)$/.exec(low);
      if (rm) {
        return { space: "srgb", ch: [Number(rm[1]) / 255, Number(rm[2]) / 255, Number(rm[3]) / 255, rm[4] !== undefined ? Number(rm[4]) : 1] };
      }
      const cm = /^color\(\s*([a-z0-9-]+)\s+([^\s/]+)\s+([^\s/]+)\s+([^\s/)]+)(?:\s*\/\s*([^\s)]+))?\s*\)$/.exec(low);
      if (cm) {
        let sp = cm[1]; if (sp === "xyz") sp = "xyz-d65";
        if (!CAT_MAP[sp]) return null;
        const c0 = parseNumOrNone(cm[2]), c1 = parseNumOrNone(cm[3]), c2 = parseNumOrNone(cm[4]);
        const ca = cm[5] !== undefined ? parseNumOrNone(cm[5]) : 1;
        if (Number.isNaN(c0) || Number.isNaN(c1) || Number.isNaN(c2) || Number.isNaN(ca)) return null;
        return { space: sp, ch: [c0, c1, c2, ca] };
      }
      const lm = /^(lab|lch|oklab|oklch)\(\s*([^\s/]+)\s+([^\s/]+)\s+([^\s/)]+)(?:\s*\/\s*([^\s)]+))?\s*\)$/.exec(low);
      if (lm) {
        const sp = lm[1];
        const c0 = parseNumOrNone(lm[2]), c1 = parseNumOrNone(lm[3]), c2 = parseNumOrNone(lm[4]);
        const ca = lm[5] !== undefined ? parseNumOrNone(lm[5]) : 1;
        if (Number.isNaN(c0) || Number.isNaN(c1) || Number.isNaN(c2) || Number.isNaN(ca)) return null;
        if ((sp === "lch" || sp === "oklch") && c1 !== null && c1 < 1e-6) return { space: sp, ch: [c0, c1, null, ca] };
        return { space: sp, ch: [c0, c1, c2, ca] };
      }
      const hm = /^(hsl|hwb)\(\s*([^\s/]+)\s+([^\s/]+)\s+([^\s/)]+)(?:\s*\/\s*([^\s)]+))?\s*\)$/.exec(low);
      if (hm) {
        const sp = hm[1];
        const c0 = parseNumOrNone(hm[2]), c1 = parseNumOrNone(hm[3]), c2 = parseNumOrNone(hm[4]);
        const ca = hm[5] !== undefined ? parseNumOrNone(hm[5]) : 1;
        if (Number.isNaN(c0) || Number.isNaN(c1) || Number.isNaN(c2) || Number.isNaN(ca)) return null;
        return { space: sp, ch: [c0, c1, c2, ca] };
      }
      return null;
    };

    const toXyzD65 = (parsed) => {
      const sp = parsed.space;
      const c0 = parsed.ch[0] === null ? 0 : parsed.ch[0];
      const c1 = parsed.ch[1] === null ? 0 : parsed.ch[1];
      const c2 = parsed.ch[2] === null ? 0 : parsed.ch[2];
      if (sp === "xyz-d65") return [c0, c1, c2];
      if (sp === "xyz-d50") return xyzD50ToXyzD65(c0, c1, c2);
      if (sp === "srgb") return linSrgbToXyzD65(srgbToLin(c0), srgbToLin(c1), srgbToLin(c2));
      if (sp === "srgb-linear") return linSrgbToXyzD65(c0, c1, c2);
      if (sp === "display-p3") return linP3ToXyzD65(srgbToLin(c0), srgbToLin(c1), srgbToLin(c2));
      if (sp === "display-p3-linear") return linP3ToXyzD65(c0, c1, c2);
      if (sp === "a98-rgb") return linA98ToXyzD65(a98ToLin(c0), a98ToLin(c1), a98ToLin(c2));
      if (sp === "prophoto-rgb") {
        const d50 = linProphotoToXyzD50(prophotoToLin(c0), prophotoToLin(c1), prophotoToLin(c2));
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
      }
      if (sp === "rec2020") return linRec2020ToXyzD65(rec2020ToLin(c0), rec2020ToLin(c1), rec2020ToLin(c2));
      if (sp === "lab") {
        const d50 = labToXyzD50(c0, c1, c2);
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
      }
      if (sp === "lch") {
        const rad = c2 * Math.PI / 180;
        const d50 = labToXyzD50(c0, c1 * Math.cos(rad), c1 * Math.sin(rad));
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
      }
      if (sp === "oklab") {
        const lrgb = oklabToLinSrgb(c0, c1, c2);
        return linSrgbToXyzD65(lrgb[0], lrgb[1], lrgb[2]);
      }
      if (sp === "oklch") {
        const rad = c2 * Math.PI / 180;
        const lrgb = oklabToLinSrgb(c0, c1 * Math.cos(rad), c1 * Math.sin(rad));
        return linSrgbToXyzD65(lrgb[0], lrgb[1], lrgb[2]);
      }
      if (sp === "hsl") {
        const rgb = hslToSrgb(c0, c1, c2);
        return linSrgbToXyzD65(srgbToLin(rgb[0]), srgbToLin(rgb[1]), srgbToLin(rgb[2]));
      }
      if (sp === "hwb") {
        const rgb = hwbToSrgb(c0, c1, c2);
        return linSrgbToXyzD65(srgbToLin(rgb[0]), srgbToLin(rgb[1]), srgbToLin(rgb[2]));
      }
      return [0, 0, 0];
    };

    const fromXyzD65 = (xyz, targetSpace) => {
      const [x, y, z] = xyz;
      if (targetSpace === "xyz-d65") return [x, y, z];
      if (targetSpace === "xyz-d50") return xyzD65ToXyzD50(x, y, z);
      if (targetSpace === "srgb" || targetSpace === "srgb-linear" || targetSpace === "hsl" || targetSpace === "hwb") {
        const lr = xyzD65ToLinSrgb(x, y, z);
        if (targetSpace === "srgb-linear") return lr;
        const sr = [linToSrgb(lr[0]), linToSrgb(lr[1]), linToSrgb(lr[2])];
        if (targetSpace === "srgb") return sr;
        if (targetSpace === "hsl") return srgbToHsl(sr[0], sr[1], sr[2]);
        return srgbToHwb(sr[0], sr[1], sr[2]);
      }
      if (targetSpace === "display-p3" || targetSpace === "display-p3-linear") {
        const lr = xyzD65ToLinP3(x, y, z);
        return targetSpace === "display-p3-linear" ? lr : [linToSrgb(lr[0]), linToSrgb(lr[1]), linToSrgb(lr[2])];
      }
      if (targetSpace === "a98-rgb") {
        const lr = xyzD65ToLinA98(x, y, z);
        return [linToA98(lr[0]), linToA98(lr[1]), linToA98(lr[2])];
      }
      if (targetSpace === "prophoto-rgb") {
        const d50 = xyzD65ToXyzD50(x, y, z);
        const lr = xyzD50ToLinProphoto(d50[0], d50[1], d50[2]);
        return [linToProphoto(lr[0]), linToProphoto(lr[1]), linToProphoto(lr[2])];
      }
      if (targetSpace === "rec2020") {
        const lr = xyzD65ToLinRec2020(x, y, z);
        return [linToRec2020(lr[0]), linToRec2020(lr[1]), linToRec2020(lr[2])];
      }
      if (targetSpace === "lab" || targetSpace === "lch") {
        const d50 = xyzD65ToXyzD50(x, y, z);
        const lab = xyzD50ToLab(d50[0], d50[1], d50[2]);
        if (targetSpace === "lab") return lab;
        const C = Math.hypot(lab[1], lab[2]);
        const H = C < 1e-6 ? null : ((Math.atan2(lab[2], lab[1]) * 180 / Math.PI + 360) % 360);
        return [lab[0], C, H];
      }
      if (targetSpace === "oklab" || targetSpace === "oklch") {
        const lr = xyzD65ToLinSrgb(x, y, z);
        const ok = linSrgbToOklab(lr[0], lr[1], lr[2]);
        if (targetSpace === "oklab") return ok;
        const C = Math.hypot(ok[1], ok[2]);
        const H = C < 1e-6 ? null : ((Math.atan2(ok[2], ok[1]) * 180 / Math.PI + 360) % 360);
        return [ok[0], C, H];
      }
      return [0, 0, 0];
    };

    const convertColor = (parsed, targetSpace) => {
      if (!parsed) return null;
      const sp = targetSpace === "xyz" ? "xyz-d65" : targetSpace;
      if (parsed.space === sp) return parsed.ch.slice();
      const missingCats = new Set();
      const srcCats = CAT_MAP[parsed.space];
      if (srcCats) {
        for (let i = 0; i < 3; i++) {
          if (parsed.ch[i] === null) missingCats.add(srcCats[i]);
        }
      }
      const xyz = toXyzD65(parsed);
      const out = fromXyzD65(xyz, sp);
      const dstCats = CAT_MAP[sp];
      if (dstCats) {
        for (let i = 0; i < 3; i++) {
          if (missingCats.has(dstCats[i])) out[i] = null;
        }
      }
      return [out[0], out[1], out[2], parsed.ch[3]];
    };

    const fmtNum = (n) => {
      if (n === null) return "none";
      if (typeof n !== "number" || !isFinite(n)) return "0";
      if (Math.abs(n) < 1e-7) return "0";
      return String(Number(n.toFixed(6)));
    };

    const mixColors = (rawSpace, hueMethod, c1Str, p1, c2Str, p2) => {
      let space = rawSpace === "xyz" ? "xyz-d65" : rawSpace;
      if (!CAT_MAP[space]) return null;
      const parsed1 = parseAnyColor(c1Str), parsed2 = parseAnyColor(c2Str);
      if (!parsed1 || !parsed2) return null;
      const c1 = convertColor(parsed1, space), c2 = convertColor(parsed2, space);
      if (!c1 || !c2) return null;
      const sum = p1 + p2;
      const alphaMult = sum < 100 ? (sum / 100) : 1;
      const t1 = p1 / sum, t2 = p2 / sum;
      const a1 = c1[3], a2 = c2[3];
      let a;
      if (a1 === null && a2 === null) a = null;
      else if (a1 === null) a = a2;
      else if (a2 === null) a = a1;
      else a = a1 * t1 + a2 * t2;
      const pa1 = a1 === null ? (a === null ? 1 : a) : a1, pa2 = a2 === null ? (a === null ? 1 : a) : a2, pa = a === null ? 1 : a;

      const cats = CAT_MAP[space];
      const res = [0, 0, 0];
      for (let i = 0; i < 3; i++) {
        const v1 = c1[i], v2 = c2[i];
        if (v1 === null && v2 === null) { res[i] = null; continue; }
        if (v1 === null) { res[i] = v2; continue; }
        if (v2 === null) { res[i] = v1; continue; }
        if (cats[i] === "H") {
          let h1 = v1, h2 = v2, diff = h2 - h1;
          if (hueMethod.startsWith("shorter")) {
            if (diff > 180) h1 += 360; else if (diff < -180) h2 += 360;
          } else if (hueMethod.startsWith("longer")) {
            if (diff > 0 && diff < 180) h1 += 360; else if (diff > -180 && diff <= 0) h2 += 360;
          } else if (hueMethod.startsWith("increasing")) {
            if (h2 < h1) h2 += 360;
          } else if (hueMethod.startsWith("decreasing")) {
            if (h1 < h2) h1 += 360;
          }
          res[i] = ((h1 * t1 + h2 * t2) % 360 + 360) % 360;
        } else {
          res[i] = pa > 0 ? (v1 * pa1 * t1 + v2 * pa2 * t2) / pa : (v1 * t1 + v2 * t2);
        }
      }

      let outSpace = space;
      let outCh = res;
      if (space === "hsl" || space === "hwb") {
        const tmp = convertColor({ space, ch: [res[0], res[1], res[2], a] }, "srgb");
        outSpace = "srgb";
        outCh = [tmp[0], tmp[1], tmp[2]];
      }
      const fa = a === null ? null : a * alphaMult;
      const aStr = fa === null ? " / none" : (fa >= 1 - 1e-6 ? "" : " / " + fmtNum(fa));
      if (outSpace === "lab" || outSpace === "lch" || outSpace === "oklab" || outSpace === "oklch") {
        return outSpace + "(" + fmtNum(outCh[0]) + " " + fmtNum(outCh[1]) + " " + fmtNum(outCh[2]) + aStr + ")";
      }
      return "color(" + outSpace + " " + fmtNum(outCh[0]) + " " + fmtNum(outCh[1]) + " " + fmtNum(outCh[2]) + aStr + ")";
    };

    const evalContrastColor = (val) => {
      if (!val || typeof val !== "string") return null;
      const m = /^contrast-color\(\s*([\s\S]+)\s*\)$/i.exec(val.trim());
      if (!m) return null;
      const parsed = parseAnyColor(m[1].trim());
      if (!parsed) return null;
      const srgb = convertColor(parsed, "srgb");
      if (!srgb) return null;
      const r = srgb[0] === null ? 0 : srgb[0];
      const g = srgb[1] === null ? 0 : srgb[1];
      const b = srgb[2] === null ? 0 : srgb[2];
      const Y = 0.21263900587151036 * srgbToLin(r) + 0.715168678767756 * srgbToLin(g) + 0.07219231536073371 * srgbToLin(b);
      return Y <= 0.179128784747792 ? "rgb(255, 255, 255)" : "rgb(0, 0, 0)";
    };

    return {
      srgbToLin, linToSrgb, parseAnyColor, convertColor, mixColors, evalContrastColor, fmtNum,
    };
  })();

  function normalizeSingleColor(val) {
    if (!val || typeof val !== "string") return val;
    const s = val.trim().toLowerCase();
    if (/^(?:rgba?|hsla?|hwb|lab|lch|oklab|oklch|color)\(\s*from\s+/i.test(s) && !/\bcurrentcolor\b/i.test(s)) {
      const rel = resolveRelativeColor(val, "rgb(0, 0, 0)");
      if (rel) return rel;
    }
    const namedRgb = lookupNamedColorRgb(s);
    if (namedRgb) return namedRgb;
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_parse_color_css4 === "function") {
      const nativeCol = globalThis.__capsurf_parse_color_css4(s);
      if (nativeCol) return nativeCol;
    }
    if (s.startsWith("#")) {
      const hex = s.slice(1);
      if (hex.length === 3) {
        const r = parseInt(hex[0] + hex[0], 16);
        const g = parseInt(hex[1] + hex[1], 16);
        const b = parseInt(hex[2] + hex[2], 16);
        if (!isNaN(r) && !isNaN(g) && !isNaN(b)) return "rgb(" + r + ", " + g + ", " + b + ")";
      } else if (hex.length === 4) {
        const r = parseInt(hex[0] + hex[0], 16);
        const g = parseInt(hex[1] + hex[1], 16);
        const b = parseInt(hex[2] + hex[2], 16);
        const a = parseInt(hex[3] + hex[3], 16) / 255;
        if (!isNaN(r) && !isNaN(g) && !isNaN(b) && !isNaN(a)) {
          if (a >= 1) return "rgb(" + r + ", " + g + ", " + b + ")";
          return "rgba(" + r + ", " + g + ", " + b + ", " + Number(a.toFixed(3)) + ")";
        }
      } else if (hex.length === 6) {
        const r = parseInt(hex.slice(0, 2), 16);
        const g = parseInt(hex.slice(2, 4), 16);
        const b = parseInt(hex.slice(4, 6), 16);
        if (!isNaN(r) && !isNaN(g) && !isNaN(b)) return "rgb(" + r + ", " + g + ", " + b + ")";
      } else if (hex.length === 8) {
        const r = parseInt(hex.slice(0, 2), 16);
        const g = parseInt(hex.slice(2, 4), 16);
        const b = parseInt(hex.slice(4, 6), 16);
        const a = parseInt(hex.slice(6, 8), 16) / 255;
        if (!isNaN(r) && !isNaN(g) && !isNaN(b) && !isNaN(a)) {
          if (a >= 1) return "rgb(" + r + ", " + g + ", " + b + ")";
          return "rgba(" + r + ", " + g + ", " + b + ", " + Number(a.toFixed(3)) + ")";
        }
      }
    }
    const fmtRgb = (r, g, b, a) => {
      const clamp255 = (x) => (isNaN(x) ? 0 : (x === Infinity ? 255 : (x === -Infinity ? 0 : Math.max(0, Math.min(255, Math.round(x))))));
      const rr = clamp255(r);
      const gg = clamp255(g);
      const bb = clamp255(b);
      if (a === undefined || a >= 1) return "rgb(" + rr + ", " + gg + ", " + bb + ")";
      const aa = isNaN(a) ? 0 : (a === -Infinity ? 0 : Math.max(0, Math.min(1, a)));
      return "rgba(" + rr + ", " + gg + ", " + bb + ", " + Number(aa.toFixed(6)) + ")";
    };
    const splitTopSlash = (str) => {
      const out = [];
      let cur = "", d = 0;
      for (let i = 0; i < str.length; i++) {
        const ch = str[i];
        if (ch === "(") d++;
        else if (ch === ")" && d > 0) d--;
        if (d === 0 && ch === "/") { out.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      out.push(cur.trim());
      return out;
    };
    const splitColorCh = (str) => {
      if (str.includes(",")) {
        const out = [];
        let cur = "", d = 0;
        for (let i = 0; i < str.length; i++) {
          const ch = str[i];
          if (ch === "(") d++;
          else if (ch === ")" && d > 0) d--;
          if (d === 0 && ch === ",") { if (cur.trim()) out.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
        if (cur.trim()) out.push(cur.trim());
        return out;
      }
      return splitCssTokens(str);
    };
    const evalColorExpr = (tok) => {
      const t = String(tok || "").trim().toLowerCase();
      if (!/^(?:calc|min|max|clamp)\(/i.test(t)) return t;
      const body = t.replace(/^(?:calc)\(/i, "(");
      let pos = 0;
      const skipWs = () => { while (pos < body.length && /\s/.test(body[pos])) pos++; };
      const parseExpr = () => {
        let left = parseTerm();
        if (left === null) return null;
        while (true) {
          skipWs();
          const op = body[pos];
          if (op !== "+" && op !== "-") break;
          pos++;
          const right = parseTerm();
          if (right === null) return null;
          left = { v: op === "+" ? left.v + right.v : left.v - right.v, u: left.u || right.u };
        }
        return left;
      };
      const parseTerm = () => {
        let left = parseFactor();
        if (left === null) return null;
        while (true) {
          skipWs();
          const op = body[pos];
          if (op !== "*" && op !== "/") break;
          pos++;
          const right = parseFactor();
          if (right === null) return null;
          if (op === "*") left = { v: left.v * right.v, u: left.u || right.u };
          else {
            left = { v: left.v / right.v, u: left.u };
          }
        }
        return left;
      };
      const parseFactor = () => {
        skipWs();
        if (body[pos] === "+" || body[pos] === "-") {
          const sgn = body[pos++] === "-" ? -1 : 1;
          const inner = parseFactor();
          if (inner === null) return null;
          return { v: sgn * inner.v, u: inner.u };
        }
        if (body[pos] === "(") {
          pos++;
          const inner = parseExpr();
          skipWs();
          if (body[pos] !== ")") return null;
          pos++;
          return inner;
        }
        const cm = /^(infinity|nan|pi|e)(?![a-z0-9_-])/i.exec(body.slice(pos));
        if (cm) {
          pos += cm[0].length;
          const kw = cm[1].toLowerCase();
          const val = kw === "infinity" ? Infinity : (kw === "nan" ? NaN : (kw === "pi" ? Math.PI : Math.E));
          return { v: val, u: "" };
        }
        const m = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(%|deg|rad|grad|turn)?/i.exec(body.slice(pos));
        if (!m) return null;
        pos += m[0].length;
        return { v: parseFloat(m[1]), u: m[2] || "" };
      };
      const res = parseExpr();
      skipWs();
      if (!res || pos !== body.length) return t;
      if (isNaN(res.v)) return "0" + res.u;
      return String(res.v) + res.u;
    };
    const evalSpecCalc = (raw) => {
      const t = String(raw || "").trim();
      if (!/^calc\(/i.test(t)) return null;
      const ev = evalColorExpr(t);
      if (ev === t) return canonCalcColor(t);
      const body = t.slice(5, -1).trim();
      if (/\b(?:NaN|0\s*\/\s*0)\b/i.test(body) && ev === "0") return null;
      if (ev === "Infinity") return "calc(infinity)";
      if (ev === "-Infinity") return "calc(-infinity)";
      const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(%|deg|rad|grad|turn)?$/i.exec(ev);
      if (m) return null;
      return canonCalcColor(t);
    };
    const canonCalcColor = (t) => t.replace(/\(\s*(sign\([^()]+\))\s*\*\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|%|deg|rad|grad|turn)?)\s*\)/gi, "($2 * $1)");
    const normHueDeg = (t) => {
      if (/^calc\(/i.test(t)) return canonCalcColor(t);
      if (t.toLowerCase() === "none") return "none";
      let h = parseFloat(t);
      if (t.endsWith("rad")) h = h * 180 / Math.PI;
      else if (t.endsWith("grad")) h = h * 0.9;
      else if (t.endsWith("turn")) h = h * 360;
      if (!isFinite(h)) return "0";
      const deg = ((h % 360) + 360) % 360;
      return String(Number(deg.toFixed(6)));
    };
    const normAlphaOut = (atRaw) => {
      const at = evalColorExpr(atRaw);
      if (/^calc\(/i.test(at)) return " / " + canonCalcColor(at);
      if (at.toLowerCase() === "none") return " / none";
      const av = Math.max(0, Math.min(1, at.endsWith("%") ? (parseFloat(at) / 100) : parseFloat(at)));
      if (!isFinite(av) || av >= 1) return "";
      return " / " + String(Number(av.toFixed(6)));
    };
    const rgbM = /^rgba?\(\s*(.+)\s*\)$/i.exec(s);
    if (rgbM && !/\bfrom\b/i.test(rgbM[1])) {
      const slash = splitTopSlash(rgbM[1]);
      const chParts = splitColorCh(slash[0]);
      if (chParts.length === 3 || (chParts.length === 4 && slash.length === 1)) {
        const ev0 = evalColorExpr(chParts[0]), ev1 = evalColorExpr(chParts[1]), ev2 = evalColorExpr(chParts[2]);
        const evA = slash.length === 2 ? evalColorExpr(slash[1]) : (chParts.length === 4 ? evalColorExpr(chParts[3]) : "");
        if (/^calc\(/i.test(ev0) || /^calc\(/i.test(ev1) || /^calc\(/i.test(ev2) || /^calc\(/i.test(evA)) {
          const fmtRgbCh = (ev) => {
            if (/^calc\(/i.test(ev)) return canonCalcColor(ev);
            if (ev.toLowerCase() === "none") return "none";
            const v = ev.endsWith("%") ? ((parseFloat(ev) / 100) * 255) : parseFloat(ev);
            if (!isFinite(v)) return "0";
            return String(Number(Math.max(0, Math.min(255, v)).toFixed(6)));
          };
          const aOut = evA ? normAlphaOut(slash.length === 2 ? slash[1] : chParts[3]) : "";
          return "rgb(" + fmtRgbCh(ev0) + " " + fmtRgbCh(ev1) + " " + fmtRgbCh(ev2) + aOut + ")";
        }
        const parseCh = (t) => t.endsWith("%") ? ((parseFloat(t) / 100) * 255) : parseFloat(t);
        const r = parseCh(ev0), g = parseCh(ev1), b = parseCh(ev2);
        let a = 1;
        if (evA) a = evA.endsWith("%") ? (parseFloat(evA) / 100) : parseFloat(evA);
        if (!isNaN(r) && !isNaN(g) && !isNaN(b) && !isNaN(a)) return fmtRgb(r, g, b, a);
      }
    }
    const hslM = /^hsla?\(\s*(.+)\s*\)$/i.exec(s);
    if (hslM && !/\bfrom\b/i.test(hslM[1])) {
      const slash = splitTopSlash(hslM[1]);
      const chParts = splitColorCh(slash[0]);
      if (chParts.length === 3 || (chParts.length === 4 && slash.length === 1)) {
        const ev0 = evalColorExpr(chParts[0]), ev1 = evalColorExpr(chParts[1]), ev2 = evalColorExpr(chParts[2]);
        const evA = slash.length === 2 ? evalColorExpr(slash[1]) : (chParts.length === 4 ? evalColorExpr(chParts[3]) : "");
        if (/\bnone\b/i.test(hslM[1]) || /^calc\(/i.test(ev0) || /^calc\(/i.test(ev1) || /^calc\(/i.test(ev2) || /^calc\(/i.test(evA)) {
          const fmtSl = (ev, clampZero) => {
            if (/^calc\(/i.test(ev)) return canonCalcColor(ev);
            if (ev.toLowerCase() === "none") return "none";
            let v = parseFloat(ev);
            if (!isFinite(v)) return "0";
            if (clampZero && v < 0) v = 0;
            return String(Number(v.toFixed(8)));
          };
          const aOut = evA ? normAlphaOut(slash.length === 2 ? slash[1] : chParts[3]) : "";
          return "hsl(" + normHueDeg(ev0) + " " + fmtSl(ev1, true) + " " + fmtSl(ev2, false) + aOut + ")";
        }
        let h = parseFloat(ev0);
        if (ev0.endsWith("rad")) h = h * 180 / Math.PI;
        else if (ev0.endsWith("grad")) h = h * 0.9;
        else if (ev0.endsWith("turn")) h = h * 360;
        h = isFinite(h) ? (((h % 360) + 360) % 360) : 0;
        const satRaw = parseFloat(ev1) / 100;
        const litRaw = parseFloat(ev2) / 100;
        const sat = isNaN(satRaw) ? 0 : Math.max(0, Math.min(1, satRaw));
        const lit = isNaN(litRaw) ? 0 : Math.max(0, Math.min(1, litRaw));
        let a = 1;
        if (evA) a = evA.endsWith("%") ? (parseFloat(evA) / 100) : parseFloat(evA);
        if (isFinite(h) && !isNaN(sat) && !isNaN(lit) && !isNaN(a)) {
          const c = (1 - Math.abs(2 * lit - 1)) * sat;
          const x = c * (1 - Math.abs(((h / 60) % 2) - 1));
          const m = lit - c / 2;
          let r1 = 0, g1 = 0, b1 = 0;
          if (h < 60) { r1 = c; g1 = x; }
          else if (h < 120) { r1 = x; g1 = c; }
          else if (h < 180) { g1 = c; b1 = x; }
          else if (h < 240) { g1 = x; b1 = c; }
          else if (h < 300) { r1 = x; b1 = c; }
          else { r1 = c; b1 = x; }
          return fmtRgb((r1 + m) * 255, (g1 + m) * 255, (b1 + m) * 255, a);
        }
      }
    }
    const hwbM = /^hwb\(\s*(.+)\s*\)$/i.exec(s);
    if (hwbM && !/\bfrom\b/i.test(hwbM[1])) {
      const slash = splitTopSlash(hwbM[1]);
      const chParts = splitColorCh(slash[0]);
      if (chParts.length === 3 && slash.length <= 2) {
        const ev0 = evalColorExpr(chParts[0]), ev1 = evalColorExpr(chParts[1]), ev2 = evalColorExpr(chParts[2]);
        const evA = slash.length === 2 ? evalColorExpr(slash[1]) : "";
        if (/\bnone\b/i.test(hwbM[1]) || /^calc\(/i.test(ev0) || /^calc\(/i.test(ev1) || /^calc\(/i.test(ev2) || /^calc\(/i.test(evA)) {
          const fmtWb = (ev) => {
            if (/^calc\(/i.test(ev)) return canonCalcColor(ev);
            if (ev.toLowerCase() === "none") return "none";
            const v = parseFloat(ev);
            return isFinite(v) ? String(Number(v.toFixed(6))) : ev;
          };
          const aOut = evA ? normAlphaOut(slash[1]) : "";
          return "hwb(" + normHueDeg(ev0) + " " + fmtWb(ev1) + " " + fmtWb(ev2) + aOut + ")";
        }
        let h = parseFloat(ev0);
        if (ev0.endsWith("rad")) h = h * 180 / Math.PI;
        else if (ev0.endsWith("grad")) h = h * 0.9;
        else if (ev0.endsWith("turn")) h = h * 360;
        h = isFinite(h) ? (((h % 360) + 360) % 360) : 0;
        const wRaw = parseFloat(ev1) / 100;
        const bkRaw = parseFloat(ev2) / 100;
        const w = isNaN(wRaw) ? 0 : Math.max(0, wRaw);
        const bk = isNaN(bkRaw) ? 0 : Math.max(0, bkRaw);
        let a = 1;
        if (evA) a = evA.endsWith("%") ? (parseFloat(evA) / 100) : parseFloat(evA);
        if (isFinite(h) && !isNaN(w) && !isNaN(bk) && !isNaN(a)) {
          if (w + bk >= 1) {
            const g = (w === Infinity && bk === Infinity) ? 127.5 : (w === Infinity ? 255 : (bk === Infinity ? 0 : Number((w / (w + bk)).toFixed(10)) * 255));
            return fmtRgb(g, g, g, a);
          }
          const x = 1 - Math.abs(((h / 60) % 2) - 1);
          let r1 = 0, g1 = 0, b1 = 0;
          if (h < 60) { r1 = 1; g1 = x; }
          else if (h < 120) { r1 = x; g1 = 1; }
          else if (h < 180) { g1 = 1; b1 = x; }
          else if (h < 240) { g1 = x; b1 = 1; }
          else if (h < 300) { r1 = x; b1 = 1; }
          else { r1 = 1; b1 = x; }
          const f = 1 - w - bk;
          return fmtRgb(Number((r1 * f + w).toFixed(10)) * 255, Number((g1 * f + w).toFixed(10)) * 255, Number((b1 * f + w).toFixed(10)) * 255, a);
        }
      }
    }
    const labM = /^(lab|lch|oklab|oklch)\(\s*(.+)\s*\)$/i.exec(s);
    if (labM && !/\bfrom\b/i.test(labM[2])) {
      const fn = labM[1].toLowerCase();
      const isOk = fn === "oklab" || fn === "oklch";
      const isLch = fn === "lch" || fn === "oklch";
      const slash = splitTopSlash(labM[2]);
      const chParts = splitColorCh(slash[0]);
      if (chParts.length === 3 && slash.length <= 2) {
        const fmtN = (n) => {
          if (n === 0 || Object.is(n, -0)) return "0";
          return String(Number(n.toFixed(6)));
        };
        const parseL = (raw) => {
          const t = evalColorExpr(raw);
          if (t.toLowerCase() === "none") return "none";
          if (/^calc\(/i.test(t)) return t;
          let v = parseFloat(t);
          if (isNaN(v)) return t;
          if (isOk) {
            if (t.endsWith("%")) v = v / 100;
            v = Math.max(0, Math.min(1, v));
          } else {
            v = Math.max(0, Math.min(100, v));
          }
          return fmtN(v);
        };
        const parseABOrC = (raw, isChroma) => {
          const sc = evalSpecCalc(raw);
          if (sc !== null) return sc;
          const t = evalColorExpr(raw);
          if (t.toLowerCase() === "none") return "none";
          if (/^calc\(/i.test(t)) return canonCalcColor(t);
          let v = parseFloat(t);
          if (isNaN(v)) return t;
          if (t.endsWith("%")) {
            v = isOk ? (v * 0.004) : (isChroma ? (v * 1.5) : (v * 1.25));
          }
          if (isChroma) v = Math.max(0, v);
          return fmtN(v);
        };
        const parseH = (raw) => {
          const sc = evalSpecCalc(raw);
          if (sc !== null) return sc;
          const t = evalColorExpr(raw);
          if (t.toLowerCase() === "none") return "none";
          if (/^calc\(/i.test(t)) return canonCalcColor(t);
          let h = parseFloat(t);
          if (isNaN(h)) return t;
          if (t.endsWith("rad")) h = h * 180 / Math.PI;
          else if (t.endsWith("grad")) h = h * 0.9;
          else if (t.endsWith("turn")) h = h * 360;
          h = ((h % 360) + 360) % 360;
          return String(Number(h.toPrecision(6)));
        };
        const scL = evalSpecCalc(chParts[0]);
        const c0 = scL !== null ? scL : parseL(chParts[0]);
        const c1 = parseABOrC(chParts[1], isLch);
        const c2 = isLch ? parseH(chParts[2]) : parseABOrC(chParts[2], false);
        let aStr = "";
        if (slash.length === 2) {
          const scA = evalSpecCalc(slash[1]);
          if (scA !== null) aStr = " / " + scA;
          else {
            const at = evalColorExpr(slash[1]);
            if (at === "none") aStr = " / none";
            else {
              const av = Math.max(0, Math.min(1, at.endsWith("%") ? (parseFloat(at) / 100) : parseFloat(at)));
              if (isFinite(av) && av < 1) aStr = " / " + String(Number(av.toFixed(6)));
            }
          }
        }
        return fn + "(" + c0 + " " + c1 + " " + c2 + aStr + ")";
      }
    }
    const colorFnM = /^color\(\s*(.+)\s*\)$/i.exec(s);
    if (colorFnM && !/\bfrom\b/i.test(colorFnM[1])) {
      const slash = splitTopSlash(colorFnM[1]);
      const toks = splitColorCh(slash[0]);
      if (toks.length === 4 && slash.length <= 2) {
        let sp = toks[0].toLowerCase();
        if (sp === "xyz") sp = "xyz-d65";
        const fmtC = (raw) => {
          const sc = evalSpecCalc(raw);
          if (sc !== null) return sc;
          const t = evalColorExpr(raw);
          if (t.toLowerCase() === "none") return "none";
          if (/^calc\(/i.test(t)) return canonCalcColor(t);
          let v = parseFloat(t);
          if (isNaN(v)) return t;
          if (t.endsWith("%")) v = v / 100;
          if (v === 0 || Object.is(v, -0)) return "0";
          return String(Number(v.toFixed(8)));
        };
        let aStr = "";
        if (slash.length === 2) {
          const scA = evalSpecCalc(slash[1]);
          if (scA !== null) aStr = " / " + scA;
          else {
            const at = evalColorExpr(slash[1]);
            if (at === "none") aStr = " / none";
            else {
              const av = Math.max(0, Math.min(1, at.endsWith("%") ? (parseFloat(at) / 100) : parseFloat(at)));
              if (isFinite(av) && av < 1) aStr = " / " + String(Number(av.toFixed(6)));
            }
          }
        }
        return "color(" + sp + " " + fmtC(toks[1]) + " " + fmtC(toks[2]) + " " + fmtC(toks[3]) + aStr + ")";
      }
    }
    if (s.startsWith("color-mix(") && s.endsWith(")")) {
      const inner = s.slice(10, -1).trim();
      const parts = [];
      let cur = "", d = 0;
      for (let i = 0; i < inner.length; i++) {
        const ch = inner[i];
        if (ch === "(") d++;
        else if (ch === ")" && d > 0) d--;
        if (d === 0 && ch === ",") { parts.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) parts.push(cur.trim());
      let space = null, hueMethod = "shorter hue", item1 = null, item2 = null;
      if (parts.length === 3 && /^in\s+/i.test(parts[0])) {
        const spTokens = parts[0].slice(3).trim().toLowerCase().split(/\s+/);
        space = spTokens[0];
        hueMethod = spTokens.slice(1).join(" ") || "shorter hue";
        item1 = parts[1];
        item2 = parts[2];
      } else if (parts.length === 2 && !/^in\s+/i.test(parts[0])) {
        space = "oklab";
        hueMethod = "shorter hue";
        item1 = parts[0];
        item2 = parts[1];
      }
      if (space) {
        const parseMixItem = (item) => {
          const toks = [];
          let tc = "", td = 0;
          for (let i = 0; i < item.length; i++) {
            const ch = item[i];
            if (ch === "(") td++;
            else if (ch === ")" && td > 0) td--;
            if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
            else tc += ch;
          }
          if (tc) toks.push(tc);
          const pctRe = /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/;
          if (toks.length === 1) return { col: toks[0], pct: null };
          if (toks.length >= 2 && pctRe.test(toks[0])) return { col: toks.slice(1).join(" "), pct: parseFloat(toks[0]) };
          if (toks.length >= 2 && pctRe.test(toks[toks.length - 1])) return { col: toks.slice(0, -1).join(" "), pct: parseFloat(toks[toks.length - 1]) };
          return { col: item, pct: null };
        };
        const m1 = parseMixItem(item1), m2 = parseMixItem(item2);
        let p1 = m1.pct, p2 = m2.pct;
        if (p1 === null && p2 === null) { p1 = 50; p2 = 50; }
        else if (p1 === null) p1 = 100 - p2;
        else if (p2 === null) p2 = 100 - p1;
        if (p1 >= 0 && p2 >= 0 && p1 + p2 > 0) {
          let alphaMult = 1;
          const sum = p1 + p2;
          if (sum < 100) alphaMult = sum / 100;
          const t1 = p1 / sum, t2 = p2 / sum;
          const mixed = _c4.mixColors(space, hueMethod, m1.col, p1, m2.col, p2);
          if (mixed) return mixed;
        }
      }
    }
    return val;
  }

  function resolveRelativeColor(val, currentColorStr) {
    if (!val || typeof val !== "string") return val;
    const trimmed = val.trim();
    const outerM = trimmed.match(/^(rgba?|hsla?|hwb|lab|lch|oklab|oklch|color)\(\s*from\s+([\s\S]+)\s*\)$/i);
    if (!outerM) return val;
    const fn = outerM[1].toLowerCase();
    const body = outerM[2];
    let mainPart = body;
    let alphaPart = undefined;
    let depth = 0;
    for (let i = 0; i < body.length; i++) {
      const ch = body[i];
      if (ch === "(") depth++;
      else if (ch === ")" && depth > 0) depth--;
      else if (ch === "/" && depth === 0) {
        mainPart = body.slice(0, i).trim();
        alphaPart = body.slice(i + 1).trim();
        break;
      }
    }
    const toks = splitCssTokens(mainPart);
    const isColorFn = fn === "color";
    if ((isColorFn && toks.length !== 5) || (!isColorFn && toks.length !== 4)) return val;

    let originStr = toks[0].trim();
    if (originStr.toLowerCase() === "currentcolor") {
      originStr = currentColorStr || "rgb(0, 0, 0)";
    }
    originStr = normalizeCssColor(originStr);

    const fmtN = function (n) {
      if (typeof n !== "number" || !isFinite(n)) return "0";
      if (Math.abs(n) < 1e-7) return "0";
      return String(Number(n.toFixed(6)));
    };
    const srgbToLin = (c) => {
      const s = c < 0 ? -1 : 1;
      const a = Math.abs(c);
      return a <= 0.04045 ? c / 12.92 : s * Math.pow((a + 0.055) / 1.055, 2.4);
    };
    const linToSrgb = (c) => {
      const s = c < 0 ? -1 : 1;
      const a = Math.abs(c);
      return a <= 0.0031308 ? 12.92 * c : s * (1.055 * Math.pow(a, 1 / 2.4) - 0.055);
    };

    // Parse origin into sRGB [r, g, b, a] in 0..1 (plus native channels if already in target space)
    const parsedOrigin = _c4.parseAnyColor(originStr);
    if (!parsedOrigin) return val;
    const srgbOrigin = _c4.convertColor(parsedOrigin, "srgb");
    if (!srgbOrigin) return val;
    const or = srgbOrigin[0] === null ? 0 : srgbOrigin[0];
    const og = srgbOrigin[1] === null ? 0 : srgbOrigin[1];
    const ob = srgbOrigin[2] === null ? 0 : srgbOrigin[2];
    const oa = parsedOrigin.ch[3] === null ? 0 : parsedOrigin.ch[3];

    const evalRelExpr = function (expr, vars, pctScale, isAngle) {
      const e = String(expr).trim().toLowerCase();
      if (e === "none") return "none";
      if (Object.prototype.hasOwnProperty.call(vars, e)) return vars[e];
      if (e.endsWith("%")) {
        const n = parseFloat(e);
        return isNaN(n) ? 0 : (n / 100) * pctScale;
      }
      if (isAngle) {
        const angM = e.match(/^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i);
        if (angM) {
          const v = parseFloat(angM[1]);
          const u = angM[2].toLowerCase();
          if (u === "deg") return v;
          if (u === "rad") return v * 180 / Math.PI;
          if (u === "grad") return v * 0.9;
          if (u === "turn") return v * 360;
        }
      }
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(e)) {
        return parseFloat(e);
      }
      const calcM = e.match(/^calc\(([\s\S]+)\)$/i);
      if (calcM) {
        let inner = calcM[1].trim();
        inner = inner.replace(/\b([a-z]+)\b/gi, function (m, k) {
          const kl = k.toLowerCase();
          if (Object.prototype.hasOwnProperty.call(vars, kl)) return "(" + String(vars[kl]) + ")";
          if (kl === "pi") return String(Math.PI);
          if (kl === "e") return String(Math.E);
          return m;
        });
        inner = inner.replace(/([0-9.]+)%/g, function (_, num) {
          return "(" + String((parseFloat(num) / 100) * pctScale) + ")";
        });
        inner = inner.replace(/([0-9.]+)(deg|rad|grad|turn)\b/gi, function (_, num, u) {
          const v = parseFloat(num);
          const ul = u.toLowerCase();
          if (ul === "deg") return String(v);
          if (ul === "rad") return String(v * 180 / Math.PI);
          if (ul === "grad") return String(v * 0.9);
          if (ul === "turn") return String(v * 360);
          return num;
        });
        if (/^[0-9eE.+\-*/()\s]+$/.test(inner)) {
          try {
            const res = Function('"use strict"; return (' + inner + ');')();
            if (typeof res === "number" && isFinite(res)) return res;
          } catch (err2) {}
        }
      }
      return 0;
    };

    const resolveAlpha = function () {
      if (alphaPart === undefined) return oa;
      const aVal = evalRelExpr(alphaPart, { alpha: oa }, 1, false);
      if (aVal === "none") return "none";
      return Math.max(0, Math.min(1, aVal));
    };
    const appendAlpha = function (baseStr, aRes) {
      if (aRes === "none") return baseStr.slice(0, -1) + " / none)";
      if (Math.abs(aRes - 1) > 1e-6) return baseStr.slice(0, -1) + " / " + fmtN(aRes) + ")";
      return baseStr;
    };

    if (fn === "rgb" || fn === "rgba") {
      const vars = { r: or * 255, g: og * 255, b: ob * 255, alpha: oa };
      const c1 = evalRelExpr(toks[1], vars, 255, false);
      const c2 = evalRelExpr(toks[2], vars, 255, false);
      const c3 = evalRelExpr(toks[3], vars, 255, false);
      const cr = c1 === "none" ? "none" : fmtN(c1 / 255);
      const cg = c2 === "none" ? "none" : fmtN(c2 / 255);
      const cb = c3 === "none" ? "none" : fmtN(c3 / 255);
      return appendAlpha("color(srgb " + cr + " " + cg + " " + cb + ")", resolveAlpha());
    }

    if (fn === "hsl" || fn === "hsla") {
      const max = Math.max(or, og, ob), min = Math.min(or, og, ob);
      const d = max - min;
      let oh = 0, os = 0, ol = (max + min) / 2;
      if (d > 1e-9) {
        os = ol > 0.5 ? d / (2 - max - min) : d / (max + min);
        if (max === or) oh = ((og - ob) / d + (og < ob ? 6 : 0)) * 60;
        else if (max === og) oh = ((ob - or) / d + 2) * 60;
        else oh = ((or - og) / d + 4) * 60;
      }
      const vars = { h: oh, s: os * 100, l: ol * 100, alpha: oa };
      const hVal = evalRelExpr(toks[1], vars, 100, true);
      const sVal = evalRelExpr(toks[2], vars, 100, false);
      const lVal = evalRelExpr(toks[3], vars, 100, false);
      const h = hVal === "none" ? 0 : (((hVal % 360) + 360) % 360);
      const s = sVal === "none" ? 0 : Math.max(0, sVal) / 100;
      const l = lVal === "none" ? 0 : lVal / 100;
      const a = s * Math.min(l, 1 - l);
      const f = (n) => {
        const k = (n + h / 30) % 12;
        return l - a * Math.max(-1, Math.min(k - 3, 9 - k, 1));
      };
      return appendAlpha("color(srgb " + fmtN(f(0)) + " " + fmtN(f(8)) + " " + fmtN(f(4)) + ")", resolveAlpha());
    }

    if (fn === "hwb") {
      const max = Math.max(or, og, ob), min = Math.min(or, og, ob);
      const d = max - min;
      let oh = 0;
      if (d > 1e-9) {
        if (max === or) oh = ((og - ob) / d + (og < ob ? 6 : 0)) * 60;
        else if (max === og) oh = ((ob - or) / d + 2) * 60;
        else oh = ((or - og) / d + 4) * 60;
      }
      const ow = min * 100, obk = (1 - max) * 100;
      const vars = { h: oh, w: ow, b: obk, alpha: oa };
      const hVal = evalRelExpr(toks[1], vars, 100, true);
      const wVal = evalRelExpr(toks[2], vars, 100, false);
      const bVal = evalRelExpr(toks[3], vars, 100, false);
      const h = hVal === "none" ? 0 : (((hVal % 360) + 360) % 360);
      let w = wVal === "none" ? 0 : wVal / 100;
      let bk = bVal === "none" ? 0 : bVal / 100;
      let rr, gg, bb;
      if (w + bk >= 1) {
        const gray = w / (w + bk);
        rr = gg = bb = gray;
      } else {
        const f = (n) => {
          const k = (n + h / 30) % 12;
          return 0.5 - 0.5 * Math.max(-1, Math.min(k - 3, 9 - k, 1));
        };
        const factor = 1 - w - bk;
        rr = f(0) * factor + w;
        gg = f(8) * factor + w;
        bb = f(4) * factor + w;
      }
      return appendAlpha("color(srgb " + fmtN(rr) + " " + fmtN(gg) + " " + fmtN(bb) + ")", resolveAlpha());
    }

    if (fn === "lab" || fn === "lch") {
      const labCh = _c4.convertColor(parsedOrigin, "lab");
      const oL = labCh[0] === null ? 0 : labCh[0];
      const oaLab = labCh[1] === null ? 0 : labCh[1];
      const obLab = labCh[2] === null ? 0 : labCh[2];
      if (fn === "lab") {
        const vars = { l: oL, a: oaLab, b: obLab, alpha: oa };
        const cL = evalRelExpr(toks[1], vars, 100, false);
        const ca = evalRelExpr(toks[2], vars, 125, false);
        const cb = evalRelExpr(toks[3], vars, 125, false);
        return appendAlpha("lab(" + (cL === "none" ? "none" : fmtN(Math.max(0, cL))) + " " + (ca === "none" ? "none" : fmtN(ca)) + " " + (cb === "none" ? "none" : fmtN(cb)) + ")", resolveAlpha());
      } else {
        const oC = Math.hypot(oaLab, obLab);
        const oH = oC < 1e-6 ? 0 : ((Math.atan2(obLab, oaLab) * 180 / Math.PI + 360) % 360);
        const vars = { l: oL, c: oC, h: oH, alpha: oa };
        const cL = evalRelExpr(toks[1], vars, 100, false);
        const cC = evalRelExpr(toks[2], vars, 150, false);
        const cH = evalRelExpr(toks[3], vars, 100, true);
        const hStr = cH === "none" ? "none" : fmtN(((cH % 360) + 360) % 360);
        return appendAlpha("lch(" + (cL === "none" ? "none" : fmtN(Math.max(0, cL))) + " " + (cC === "none" ? "none" : fmtN(Math.max(0, cC))) + " " + hStr + ")", resolveAlpha());
      }
    }

    if (fn === "oklab" || fn === "oklch") {
      const okCh = _c4.convertColor(parsedOrigin, "oklab");
      const oL = okCh[0] === null ? 0 : okCh[0];
      const oaOk = okCh[1] === null ? 0 : okCh[1];
      const obOk = okCh[2] === null ? 0 : okCh[2];
      if (fn === "oklab") {
        const vars = { l: oL, a: oaOk, b: obOk, alpha: oa };
        const cL = evalRelExpr(toks[1], vars, 1, false);
        const ca = evalRelExpr(toks[2], vars, 0.4, false);
        const cb = evalRelExpr(toks[3], vars, 0.4, false);
        return appendAlpha("oklab(" + (cL === "none" ? "none" : fmtN(Math.max(0, Math.min(1, cL)))) + " " + (ca === "none" ? "none" : fmtN(ca)) + " " + (cb === "none" ? "none" : fmtN(cb)) + ")", resolveAlpha());
      } else {
        const oC = Math.hypot(oaOk, obOk);
        const oH = oC < 1e-6 ? 0 : ((Math.atan2(obOk, oaOk) * 180 / Math.PI + 360) % 360);
        const vars = { l: oL, c: oC, h: oH, alpha: oa };
        const cL = evalRelExpr(toks[1], vars, 1, false);
        const cC = evalRelExpr(toks[2], vars, 0.4, false);
        const cH = evalRelExpr(toks[3], vars, 100, true);
        const hStr = cH === "none" ? "none" : fmtN(((cH % 360) + 360) % 360);
        return appendAlpha("oklch(" + (cL === "none" ? "none" : fmtN(Math.max(0, Math.min(1, cL)))) + " " + (cC === "none" ? "none" : fmtN(Math.max(0, cC))) + " " + hStr + ")", resolveAlpha());
      }
    }

    if (fn === "color") {
      const space = toks[1].trim().toLowerCase();
      const targetSp = space === "xyz" ? "xyz-d65" : space;
      const conv = _c4.convertColor(parsedOrigin, targetSp);
      if (!conv) return val;
      const v1 = conv[0] === null ? 0 : conv[0];
      const v2 = conv[1] === null ? 0 : conv[1];
      const v3 = conv[2] === null ? 0 : conv[2];
      const isXyz = targetSp === "xyz-d65" || targetSp === "xyz-d50";
      const vars = isXyz ? { x: v1, y: v2, z: v3, alpha: oa } : { r: v1, g: v2, b: v3, alpha: oa };
      const c1 = evalRelExpr(toks[2], vars, 1, false);
      const c2 = evalRelExpr(toks[3], vars, 1, false);
      const c3 = evalRelExpr(toks[4], vars, 1, false);
      return appendAlpha("color(" + targetSp + " " + (c1 === "none" ? "none" : fmtN(c1)) + " " + (c2 === "none" ? "none" : fmtN(c2)) + " " + (c3 === "none" ? "none" : fmtN(c3)) + ")", resolveAlpha());
    }

    return val;
  }

  function normalizeCssColor(val) {
    if (!val || typeof val !== "string") return val;
    if (/^rgb\(\d+, \d+, \d+\)$/.test(val) || /^rgba\(\d+, \d+, \d+, (?:0(?:\.\d+)?|1)\)$/.test(val)) return val;
    let trimmed = val.trim();
    if (trimmed.indexOf("/*") !== -1) trimmed = trimmed.replace(/\/\*[\s\S]*?\*\//g, " ").trim();
    if (trimmed.indexOf("\\") !== -1) {
      trimmed = trimmed.replace(/\\([0-9a-fA-F]{1,6}\s?|.)/g, function (_, esc) {
        if (/^[0-9a-fA-F]/.test(esc)) {
          const cp = parseInt(esc.trim(), 16);
          return (cp > 0 && cp <= 0x10FFFF) ? String.fromCodePoint(cp) : "\uFFFD";
        }
        return esc;
      });
    }
    // CSS Color 4: rgb()/rgba() containing `none` serializes as color(srgb ...)
    if (/^rgba?\s*\(/i.test(trimmed) && /\bnone\b/i.test(trimmed)) {
      const m = trimmed.match(/^rgba?\(\s*([^\s,/]+)\s+([^\s,/]+)\s+([^\s,/]+)(?:\s*\/\s*([^\s)]+))?\s*\)$/i);
      if (m) {
        const fmtSrgb = function (c) {
          const cl = c.toLowerCase();
          if (cl === "none") return "none";
          if (cl.endsWith("%")) return String(Number((parseFloat(cl) / 100).toFixed(8)));
          return String(Number((parseFloat(cl) / 255).toFixed(8)));
        };
        const r = fmtSrgb(m[1]);
        const g = fmtSrgb(m[2]);
        const b = fmtSrgb(m[3]);
        if (m[4] !== undefined) {
          const al = m[4].toLowerCase();
          const a = al === "none" ? "none" : (al.endsWith("%") ? String(Number((parseFloat(al) / 100).toFixed(8))) : String(Number(parseFloat(al).toFixed(8))));
          if (a !== "1") return "color(srgb " + r + " " + g + " " + b + " / " + a + ")";
        }
        return "color(srgb " + r + " " + g + " " + b + ")";
      }
    }
    let res = normalizeSingleColor(trimmed);
    if (res.includes("rgb(") || res.includes("rgba(")) {
      res = res.replace(/rgba?\(\s*([0-9.]+%?)\s*[, /]\s*([0-9.]+%?)\s*[, /]\s*([0-9.]+%?)(?:\s*[, /]\s*([0-9.]+%?))?\s*\)/gi, function (match, p1, p2, p3, p4) {
        const parseComp = function (p) {
          if (typeof p !== "string") return 0;
          if (p.endsWith("%")) return Math.round((parseFloat(p) / 100.0) * 255.0);
          return Math.round(parseFloat(p));
        };
        const r = Math.min(255, Math.max(0, parseComp(p1)));
        const g = Math.min(255, Math.max(0, parseComp(p2)));
        const b = Math.min(255, Math.max(0, parseComp(p3)));
        let a = 1.0;
        if (p4 !== undefined && p4 !== null) {
          if (String(p4).endsWith("%")) a = parseFloat(p4) / 100.0;
          else a = parseFloat(p4);
          a = Math.min(1.0, Math.max(0.0, a));
        }
        if (!isNaN(r) && !isNaN(g) && !isNaN(b)) {
          if (a >= 1.0) {
            return "rgb(" + r + ", " + g + ", " + b + ")";
          } else {
            return "rgba(" + r + ", " + g + ", " + b + ", " + Number(a.toFixed(3)) + ")";
          }
        }
        return match;
      });
    }
    return res;
  }
  global.__capsurf_normalizeSingleColor = normalizeSingleColor;
  global.__capsurf_normalizeCssColor = normalizeCssColor;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_normalizeSingleColor = normalizeSingleColor;
    globalThis.__capsurf_normalizeCssColor = normalizeCssColor;
  }

  function evalComputedLengthExprPx(expr, fontPx, rootPx) {
    let s = String(expr || "").trim().toLowerCase();
    if (!s) return null;
    if (/^(?:calc|min|max|clamp)\(/.test(s)) {
      const m = /^(calc|min|max|clamp)\((.*)\)$/.exec(s);
      if (m) {
        const fn = m[1], inner = m[2];
        if (fn === "calc") return evalComputedLengthExprPx(inner, fontPx, rootPx);
        const parts = [];
        let cur = "", pd = 0;
        for (let i = 0; i < inner.length; i++) {
          const c = inner[i];
          if (c === "(") pd++;
          else if (c === ")") pd--;
          if (pd === 0 && c === ",") { parts.push(cur.trim()); cur = ""; }
          else cur += c;
        }
        parts.push(cur.trim());
        const vals = parts.map((p) => evalComputedLengthExprPx(p, fontPx, rootPx));
        if (vals.some((v) => v === null)) return null;
        if (fn === "min") return Math.min(...vals);
        if (fn === "max") return Math.max(...vals);
        if (fn === "clamp" && vals.length === 3) return Math.max(vals[0], Math.min(vals[1], vals[2]));
      }
    }
    const vw = (typeof window !== "undefined" && window.innerWidth) ? window.innerWidth : 800;
    const vh = (typeof window !== "undefined" && window.innerHeight) ? window.innerHeight : 600;
    const replaced = s.replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)\s*(px|em|rem|pt|pc|in|cm|mm|q|vw|vh|vmin|vmax)\b/gi, function (_, n, u) {
      const v = parseFloat(n);
      if (u === "px") return String(v);
      if (u === "em") return String(v * fontPx);
      if (u === "rem") return String(v * rootPx);
      if (u === "pt") return String(v * 96 / 72);
      if (u === "pc") return String(v * 16);
      if (u === "in") return String(v * 96);
      if (u === "cm") return String(v * 96 / 2.54);
      if (u === "mm") return String(v * 96 / 25.4);
      if (u === "q") return String(v * 96 / 101.6);
      if (u === "vw") return String(v * vw / 100);
      if (u === "vh") return String(v * vh / 100);
      if (u === "vmin") return String(v * Math.min(vw, vh) / 100);
      if (u === "vmax") return String(v * Math.max(vw, vh) / 100);
      return String(v);
    });
    if (/^[0-9eE.+\-*/()\s]+$/.test(replaced)) {
      try {
        const v = Function("return (" + replaced + ")")();
        if (typeof v === "number" && Number.isFinite(v)) return v;
      } catch (_) {}
    }
    return null;
  }

  function getPseudoHitRect(el, pseudo) {
    if (!el || el.nodeType !== 1) return null;
    const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
    if (!doc || !doc.querySelectorAll) return null;
    const styles = doc.querySelectorAll("style");
    let hasPseudo = false;
    for (let i = 0; i < styles.length; i++) {
      const t = styles[i].textContent || "";
      if (t.includes("::before") || t.includes("::after")) { hasPseudo = true; break; }
    }
    if (!hasPseudo) return null;
    const cascade = collectDocCascadeData(el);
    const props = Object.create(null);
    const pLow = pseudo.toLowerCase();
    for (let i = 0; i < cascade.rules.length; i++) {
      const r = cascade.rules[i];
      const selParts = splitTopLevelComma(r.selectorText);
      let matched = false;
      for (let j = 0; j < selParts.length; j++) {
        const sp = selParts[j].trim();
        const idx = sp.toLowerCase().lastIndexOf(pLow);
        if (idx !== -1 && idx + pLow.length === sp.length) {
          const base = sp.slice(0, idx).trim() || "*";
          try {
            if (typeof el.matches === "function" && el.matches(base)) { matched = true; break; }
          } catch (_) {}
        }
      }
      if (matched) {
        r.decls.forEach((d, k) => { props[k] = d.value; });
      }
    }
    const content = props.content;
    if (content === undefined || content === "none" || content === "normal") return null;
    if (props.display === "none" || props["pointer-events"] === "none" || props.visibility === "hidden") return null;
    const pos = String(props.position || "static").toLowerCase();
    if (pos === "absolute" || pos === "fixed") {
      let cbRect = null;
      if (pos === "fixed") {
        const vw = (typeof window !== "undefined" && window.innerWidth) ? window.innerWidth : 800;
        const vh = (typeof window !== "undefined" && window.innerHeight) ? window.innerHeight : 600;
        cbRect = { left: 0, top: 0, right: vw, bottom: vh, width: vw, height: vh };
      } else {
        let cur = el.parentElement;
        while (cur && cur.nodeType === 1) {
          try {
            const pcs = typeof getComputedStyle === "function" ? getComputedStyle(cur) : null;
            if (pcs && pcs.position && pcs.position !== "static") {
              cbRect = cur.getBoundingClientRect();
              break;
            }
          } catch (_) {}
          cur = cur.parentElement;
        }
        if (!cbRect && doc.documentElement && typeof doc.documentElement.getBoundingClientRect === "function") {
          cbRect = doc.documentElement.getBoundingClientRect();
        }
      }
      if (!cbRect || cbRect.width <= 0 || cbRect.height <= 0) return null;
      const parseEdge = (v, dim) => {
        if (v === undefined || v === "auto") return null;
        const n = parseFloat(v);
        if (!Number.isFinite(n)) return null;
        return String(v).trim().endsWith("%") ? (n * dim / 100) : n;
      };
      const insetParts = props.inset ? splitCssTokens(props.inset) : [];
      const topRaw = props.top ?? insetParts[0];
      const rightRaw = props.right ?? (insetParts[1] ?? insetParts[0]);
      const bottomRaw = props.bottom ?? (insetParts[2] ?? insetParts[0]);
      const leftRaw = props.left ?? (insetParts[3] ?? insetParts[1] ?? insetParts[0]);
      const tOff = parseEdge(topRaw, cbRect.height) ?? 0;
      const lOff = parseEdge(leftRaw, cbRect.width) ?? 0;
      const rOff = parseEdge(rightRaw, cbRect.width);
      const bOff = parseEdge(bottomRaw, cbRect.height);
      const wVal = parseEdge(props.width, cbRect.width);
      const hVal = parseEdge(props.height, cbRect.height);
      const left = cbRect.left + lOff;
      const top = cbRect.top + tOff;
      const right = wVal !== null ? (left + wVal) : (rOff !== null ? (cbRect.right - rOff) : cbRect.right);
      const bottom = hVal !== null ? (top + hVal) : (bOff !== null ? (cbRect.bottom - bOff) : cbRect.bottom);
      return { left, top, right, bottom, width: Math.max(0, right - left), height: Math.max(0, bottom - top) };
    }
    if (typeof el.getBoundingClientRect === "function") {
      const r = el.getBoundingClientRect();
      if (r && r.width > 0 && r.height > 0) return r;
    }
    return null;
  }
  global.__capsurf_getPseudoHitRect = getPseudoHitRect;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_getPseudoHitRect = getPseudoHitRect;

  let _capturedGetComputedStyle = null;

  function serializeComputedTransform(val, element, computedDecl) {
    if (!val || typeof val !== "string") return val;
    const trimmed = val.trim();
    if (!trimmed || trimmed === "none") return trimmed;
    const disp = computedDecl && computedDecl.getPropertyValue ? String(computedDecl.getPropertyValue("display") || "").trim().toLowerCase() : "";
    if (disp === "none") return "none";
    let refW = 0, refH = 0;
    if (computedDecl && computedDecl.getPropertyValue) {
      const wStr = computedDecl.getPropertyValue("width");
      const hStr = computedDecl.getPropertyValue("height");
      if (wStr && wStr.endsWith("px")) refW = parseFloat(wStr) || 0;
      if (hStr && hStr.endsWith("px")) refH = parseFloat(hStr) || 0;
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_serialize_transform === "function") {
      const nativeRes = globalThis.__capsurf_serialize_transform(trimmed, refW, refH);
      if (nativeRes !== null) return nativeRes;
    }
    return trimmed;
  }

  function evalLinkMediaMatchesScreen(mediaAttr) {
    const raw = String(mediaAttr == null ? "" : mediaAttr).trim().toLowerCase();
    if (!raw || raw === "all" || raw === "screen") return true;
    const queries = raw.split(",");
    for (let i = 0; i < queries.length; i++) {
      const q = queries[i].trim();
      if (!q) continue;
      if (q === "all" || q === "screen" || q === "only screen" || q === "only all") return true;
      if (q.startsWith("not print")) return true;
      if (q === "print" || q === "only print" || q === "speech" || q === "not screen" || q === "not all") continue;
      if (q.indexOf("print") === -1) return true;
    }
    return false;
  }

  function dedupAdoptedSheetsLast(arr) {
    if (!Array.isArray(arr) || arr.length === 0) return [];
    const seen = new Set();
    const out = [];
    for (let i = arr.length - 1; i >= 0; i--) {
      const s = arr[i];
      if (!s || seen.has(s)) continue;
      seen.add(s);
      out.push(s);
    }
    out.reverse();
    return out;
  }

  function applySheetCssTextOverrides(cssText, element, matchFn, overrides) {
    if (!cssText) return overrides;
    const clean = cssText.replace(/\/\*[\s\S]*?\*\//g, "");
    const chunks = splitStylesheetRules(clean);
    for (let j = 0; j < chunks.length; j++) {
      const item = chunks[j];
      if (!item) continue;
      let selText = "";
      let bodyText = "";
      if (typeof item === "string") {
        const chunk = item.trim();
        if (!chunk || chunk.startsWith("@")) continue;
        const brace = chunk.indexOf("{");
        const close = chunk.lastIndexOf("}");
        if (brace <= 0 || close <= brace) continue;
        selText = chunk.slice(0, brace).trim();
        bodyText = chunk.slice(brace + 1, close).trim();
      } else if ((item.selectorText || item.selector) && item.declText) {
        selText = String(item.selectorText || item.selector).trim();
        bodyText = String(item.declText).trim();
      } else {
        continue;
      }
      let matched = false;
      try {
        matched = matchFn(element, selText);
      } catch (e) {}
      if (!matched) continue;
      if (!overrides) overrides = Object.create(null);
      const decls = bodyText.split(";");
      for (let k = 0; k < decls.length; k++) {
        const colon = decls[k].indexOf(":");
        if (colon <= 0) continue;
        const propName = decls[k].slice(0, colon).trim();
        const normName = propName.startsWith("--") ? propName : propName.toLowerCase();
        let propVal = decls[k].slice(colon + 1).trim();
        propVal = propVal.replace(/\s*!important\s*$/i, "").trim();
        if (normName && propVal) {
          overrides[normName] = propVal;
        }
      }
    }
    return overrides;
  }

  function matchShadowRule(element, selText) {
    const parts = splitSelectorList(selText);
    for (let i = 0; i < parts.length; i++) {
      const s = parts[i].trim();
      if (!s || s === ":host" || s.startsWith(":host(")) continue;
      if (typeof element.matches === "function" && element.matches(s)) return true;
    }
    return false;
  }

  function matchHostRule(element, selText) {
    const parts = splitSelectorList(selText);
    for (let i = 0; i < parts.length; i++) {
      const s = parts[i].trim();
      if (s === ":host") return true;
      if (s.startsWith(":host(") && s.endsWith(")")) {
        const inner = s.slice(6, -1).trim();
        if (inner && typeof element.matches === "function" && element.matches(inner)) return true;
      }
    }
    return false;
  }

  function getDynamicLinkOverrides(element) {
    if (!element || element.nodeType !== 1 || element.isConnected === false) return null;
    let overrides = null;
    if (element._shadowRoot && Array.isArray(element._shadowRoot.adoptedStyleSheets) && element._shadowRoot.adoptedStyleSheets.length > 0) {
      const hostSheets = dedupAdoptedSheetsLast(element._shadowRoot.adoptedStyleSheets);
      for (let i = 0; i < hostSheets.length; i++) {
        const s = hostSheets[i];
        if (!s || s.disabled) continue;
        overrides = applySheetCssTextOverrides(s._cascadeCssText || "", element, matchHostRule, overrides);
      }
    }
    const rn = typeof element.getRootNode === "function" ? element.getRootNode() : null;
    if (rn && rn.nodeType === 11 && rn.host) {
      if (Array.isArray(rn.adoptedStyleSheets) && rn.adoptedStyleSheets.length > 0) {
        const srSheets = dedupAdoptedSheetsLast(rn.adoptedStyleSheets);
        for (let i = 0; i < srSheets.length; i++) {
          const s = srSheets[i];
          if (!s || s.disabled) continue;
          overrides = applySheetCssTextOverrides(s._cascadeCssText || "", element, matchShadowRule, overrides);
        }
      }
      return overrides;
    }
    const doc = element.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
    if (!doc || typeof doc.querySelectorAll !== "function") return overrides;
    const inlineOnly = (typeof globalThis !== "undefined" && globalThis.__capsurf_inlineStyleEpoch) || 0;
    const curDomEpoch = ((typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0) - inlineOnly;
    if (doc._noLinkCacheEpoch === curDomEpoch) return overrides;
    const links = doc.querySelectorAll("link");
    if (!links || links.length === 0) {
      doc._noLinkCacheEpoch = curDomEpoch;
      return overrides;
    }
    for (let i = 0; i < links.length; i++) {
      const link = links[i];
      if (!link || link.isConnected === false || typeof link.getAttribute !== "function") continue;
      if (link.disabled || (link.hasAttribute && link.hasAttribute("disabled"))) continue;
      const rel = String(link.getAttribute("rel") || "").trim().toLowerCase().split(/\s+/);
      if (!rel.includes("stylesheet")) continue;
      if (rel.includes("alternate") && !link._explicitlyEnabled) continue;
      const mediaAttr = link.getAttribute("media");
      if (!evalLinkMediaMatchesScreen(mediaAttr)) continue;
      const sheet = link.sheet;
      if (!sheet || sheet.disabled) continue;
      if (typeof sheet._loadLinkSheet === "function") {
        sheet._loadLinkSheet();
      }
      const rawCssText = sheet._cascadeCssText || "";
      if (!rawCssText) continue;
      const cssText = rawCssText.replace(/\/\*[\s\S]*?\*\//g, "");
      const chunks = splitStylesheetRules(cssText);
      for (let j = 0; j < chunks.length; j++) {
        const item = chunks[j];
        if (!item) continue;
        let selText = "";
        let bodyText = "";
        if (typeof item === "string") {
          const chunk = item.trim();
          if (!chunk || chunk.startsWith("@")) continue;
          const brace = chunk.indexOf("{");
          const close = chunk.lastIndexOf("}");
          if (brace <= 0 || close <= brace) continue;
          selText = chunk.slice(0, brace).trim();
          bodyText = chunk.slice(brace + 1, close).trim();
        } else if ((item.selectorText || item.selector) && item.declText) {
          selText = String(item.selectorText || item.selector).trim();
          bodyText = String(item.declText).trim();
        } else {
          continue;
        }
        let matched = false;
        try {
          if (typeof element.matches === "function") {
            matched = element.matches(selText);
          }
        } catch (e) {}
        if (!matched) continue;
        if (!overrides) overrides = Object.create(null);
        const decls = bodyText.split(";");
        for (let k = 0; k < decls.length; k++) {
          const colon = decls[k].indexOf(":");
          if (colon <= 0) continue;
          const propName = decls[k].slice(0, colon).trim().toLowerCase();
          let propVal = decls[k].slice(colon + 1).trim();
          propVal = propVal.replace(/\s*!important\s*$/i, "").trim();
          if (propName && propVal) {
            overrides[propName] = propVal;
          }
        }
      }
    }
    return overrides;
  }

  function serializeComputedGradient(val) {
    const m = val.trim().match(/^((?:repeating-)?(?:linear|radial|conic)-gradient)\(([\s\S]*)\)$/i);
    if (!m) return val;
    const fn = m[1].toLowerCase();
    const inner = m[2];
    const args = splitTopLevelComma(inner);
    if (!args || args.length === 0) return val;
    const normStop = (s) => {
      const toks = splitCssTokens(s.trim());
      return toks.map((t) => {
        const tl = t.toLowerCase();
        const namedRgb = lookupNamedColorRgb(tl);
        if (namedRgb) return namedRgb;
        if (/^(?:#|rgba?\(|hsla?\(|hwb\(|lab\(|lch\(|oklab\(|oklch\(|color\()/i.test(t)) return normalizeCssColor(t);
        return t;
      }).join(" ");
    };
    if (args.length >= 2) {
      const toks0 = splitCssTokens(args[0]);
      const RECT_SP = new Set(["srgb", "srgb-linear", "display-p3", "a98-rgb", "prophoto-rgb", "rec2020", "lab", "oklab", "xyz", "xyz-d50", "xyz-d65"]);
      const POLAR_SP = new Set(["hsl", "hwb", "lch", "oklch"]);
      const HUE_M = new Set(["shorter", "longer", "increasing", "decreasing"]);
      const inIdx = toks0.findIndex((t) => t.toLowerCase() === "in");
      let interpStr = "", remToks0 = toks0;
      if (inIdx !== -1 && inIdx + 1 < toks0.length) {
        const spL = toks0[inIdx + 1].toLowerCase();
        if (RECT_SP.has(spL)) {
          interpStr = "in " + (spL === "xyz" ? "xyz-d65" : spL);
          remToks0 = toks0.slice(0, inIdx).concat(toks0.slice(inIdx + 2));
        } else if (POLAR_SP.has(spL)) {
          let endIdx = inIdx + 2, huePart = "";
          if (inIdx + 3 < toks0.length && HUE_M.has(toks0[inIdx + 2].toLowerCase()) && toks0[inIdx + 3].toLowerCase() === "hue") {
            const hm = toks0[inIdx + 2].toLowerCase();
            if (hm !== "shorter") huePart = hm + " hue";
            endIdx = inIdx + 4;
          }
          interpStr = "in " + spL + (huePart ? " " + huePart : "");
          remToks0 = toks0.slice(0, inIdx).concat(toks0.slice(endIdx));
        }
      }
      if (interpStr) {
        const hasNonLegacy = args.slice(1).some((a) => /\b(?:lab|oklab|lch|oklch|color|color-mix)\(/i.test(a));
        if ((!hasNonLegacy && interpStr === "in srgb") || (hasNonLegacy && interpStr === "in oklab")) interpStr = "";
      }
      const remStr = remToks0.join(" ").trim();
      const remLow = remStr.toLowerCase().replace(/\s+/g, " ");
      if (fn === "linear-gradient" || fn === "repeating-linear-gradient") {
        let head = (remLow === "to bottom" || remLow === "180deg") ? "" : remStr;
        const comb = [head, interpStr].filter(Boolean).join(" ").trim();
        if (comb) args[0] = comb;
        else if (inIdx !== -1 || remLow === "to bottom" || remLow === "180deg") args.shift();
        return fn + "(" + args.map((a, idx) => (idx === 0 && comb) ? a : normStop(a)).join(", ") + ")";
      }
      if (fn === "radial-gradient" || fn === "repeating-radial-gradient") {
        let head = remStr;
        if (/\b(?:ellipse|circle|closest-side|closest-corner|farthest-side|farthest-corner|at)\b/i.test(remLow)) {
          const atIdx = remLow.indexOf(" at ");
          let shapePart = atIdx !== -1 ? remStr.slice(0, atIdx) : (remLow.startsWith("at ") ? "" : remStr);
          let posPart = atIdx !== -1 ? remStr.slice(atIdx + 1) : (remLow.startsWith("at ") ? remStr : "");
          if (shapePart) {
            shapePart = splitCssTokens(shapePart).filter((t) => {
              const tl = t.toLowerCase();
              return tl !== "ellipse" && tl !== "farthest-corner";
            }).join(" ");
          }
          head = [shapePart, posPart].filter(Boolean).join(" ").trim();
        }
        const comb = [head, interpStr].filter(Boolean).join(" ").trim();
        if (comb) args[0] = comb;
        else if (inIdx !== -1 || /\b(?:ellipse|farthest-corner)\b/i.test(remLow)) args.shift();
        return fn + "(" + args.map((a, idx) => (idx === 0 && comb) ? a : normStop(a)).join(", ") + ")";
      }
      if (inIdx !== -1) {
        const comb = [remStr, interpStr].filter(Boolean).join(" ").trim();
        if (comb) args[0] = comb;
        else args.shift();
        return fn + "(" + args.map((a, idx) => (idx === 0 && comb) ? a : normStop(a)).join(", ") + ")";
      }
    }
    return fn + "(" + args.map(normStop).join(", ") + ")";
  }

  const MULTI_COLOR_PROPS = new Set(["border-color", "border-block-color", "border-inline-color", "caret-color", "scrollbar-color"]);
  function normalizePropColors(k, val, curColor) {
    if (!val || typeof val !== "string") return val;
    if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(val.trim())) {
      return serializeComputedGradient(val);
    }
    if (k === "cursor" && /(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(val)) {
      const parts = splitTopLevelComma(val);
      if (parts && parts.length > 0) {
        return parts.map((p) => {
          const pt = p.trim();
          return /^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(pt) ? serializeComputedGradient(pt) : pt;
        }).join(", ");
      }
    }
    if ((k === "box-shadow" || k === "text-shadow") && val.trim().toLowerCase() !== "none") {
      const layers = splitTopLevelComma(val);
      if (layers && layers.length > 0) {
        return layers.map((layer) => {
          const toks = splitCssTokens(layer.trim());
          let col = "", hasInset = false;
          const lens = [];
          for (let i = 0; i < toks.length; i++) {
            const t = toks[i], tl = t.toLowerCase();
            if (tl === "inset") hasInset = true;
            else if (/^[+-]?(?:\d|\.)/.test(tl) || /^(?:calc|min|max|clamp)\(/i.test(tl)) lens.push(tl === "0" ? "0px" : t);
            else if (tl === "currentcolor") col = curColor || "rgb(0, 0, 0)";
            else col = normalizeCssColor(t);
          }
          const parts = [];
          if (col) parts.push(col);
          for (let i = 0; i < lens.length; i++) parts.push(lens[i]);
          if (hasInset) parts.push("inset");
          return parts.join(" ");
        }).join(", ");
      }
    }
    if (k === "outline-color") {
      const vl = val.trim().toLowerCase();
      if (vl === "auto") return vl;
    }
    if (k === "animation-name" || k === "font-family" || k === "content" || k === "quotes" ||
        k === "grid-row-start" || k === "grid-row-end" || k === "grid-column-start" || k === "grid-column-end" ||
        k === "grid-row" || k === "grid-column" || k === "grid-area") return val;
    if (MULTI_COLOR_PROPS.has(k)) {
      if (k === "caret-color" && val.trim().toLowerCase() === "auto") return "auto";
      const arr = splitCssTokens(val).map((t) => {
        const tl = t.trim().toLowerCase();
        if (tl === "currentcolor" || (k === "caret-color" && tl === "auto")) return curColor || "rgb(0, 0, 0)";
        if (/\bfrom\s+/i.test(t)) return resolveRelativeColor(t, curColor || "rgb(0, 0, 0)");
        return normalizeCssColor(t);
      });
      if ((k === "border-block-color" || k === "border-inline-color") && arr.length === 2 && arr[0] === arr[1]) {
        return arr[0];
      }
      return arr.join(" ");
    }
    let resolvedVal = val;
    if (/\bcurrentcolor\b/i.test(resolvedVal)) {
      const cc = curColor || "rgb(0, 0, 0)";
      resolvedVal = resolvedVal.replace(/\bcurrentcolor\b/gi, cc);
    }
    if (/\bfrom\s+/i.test(resolvedVal)) {
      resolvedVal = resolveRelativeColor(resolvedVal, curColor || "rgb(0, 0, 0)");
    }
    if (/^contrast-color\(/i.test(resolvedVal.trim())) {
      const evaluated = _c4.evalContrastColor(resolvedVal);
      if (evaluated) return evaluated;
    }
    const out = normalizeCssColor(resolvedVal);
    if (out.startsWith("hwb(")) {
      return out.replace(/^hwb\(\s*([^\s/]+)\s+([^\s/]+)\s+([^\s/)]+)(\s*\/[^)]+)?\s*\)$/i, (_, h, w, b, a) => {
        const addPct = (x) => (/^[+-]?(?:\d+\.?\d*|\.\d+)$/.test(x) ? (x + "%") : x);
        return "hwb(" + h + " " + addPct(w) + " " + addPct(b) + (a || "") + ")";
      });
    }
    return out;
  }

  function resolveVarsWithOverrides(element, val, overrides) {
    if (!val || typeof val !== "string" || !val.includes("var(")) return val;
    let cur = val;
    if (overrides) {
      for (let pass = 0; pass < 8 && cur.includes("var("); pass++) {
        let changed = false;
        cur = cur.replace(/var\(\s*(--[A-Za-z0-9_-]+)\s*(?:,\s*([^)]*))?\)/g, function (full, name) {
          if (Object.prototype.hasOwnProperty.call(overrides, name) && overrides[name] !== "") {
            changed = true;
            return overrides[name];
          }
          return full;
        });
        if (!changed) break;
      }
    }
    return resolveCssVars(element, cur);
  }

  function wrapComputedStyleDecl(decl, element, pseudoElt) {
    if (!decl || typeof decl !== "object") return decl;
    const hasPseudo = String(pseudoElt || "").trim().length > 0;
    const linkOverrides = hasPseudo ? null : getDynamicLinkOverrides(element);
    return new Proxy(decl, {
      get: function (target, prop, receiver) {
        if (typeof prop === "symbol") return target[prop];
        if (typeof prop === "string") {
          if (prop === "getPropertyValue") {
            return function (propertyName) {
              const rawName = String(propertyName || "").trim();
              if (!rawName) return "";
              const k = rawName.startsWith("--") ? rawName : rawName.toLowerCase();
              if (linkOverrides && Object.prototype.hasOwnProperty.call(linkOverrides, k)) {
                let ov = resolveVarsWithOverrides(element, linkOverrides[k], linkOverrides);
                const curCol = (k === "color") ? ((target.getPropertyValue ? target.getPropertyValue("color") : target.color) || "rgb(0, 0, 0)") : receiver.color;
                if (k === "color" || k.endsWith("-color")) ov = normalizePropColors(k, ov, curCol);
                if (k === "align-content" || k === "align-items" || k === "align-self" || k === "justify-items" || k === "justify-self") {
                  ov = ov.trim().replace(/\s+/g, " ").toLowerCase();
                  if (ov === "first baseline") ov = "baseline";
                  else if (k === "justify-items" && (ov === "left legacy" || ov === "right legacy" || ov === "center legacy")) {
                    ov = "legacy " + ov.split(" ")[0];
                  }
                }
                return ov;
              }
              if (k === "-webkit-transform" || k === "transform") {
                let tv = (target.getPropertyValue ? (target.getPropertyValue("transform") || target.getPropertyValue("-webkit-transform")) : "") || target.transform || "";
                if (tv) {
                  tv = resolveCssVars(element, tv);
                  tv = serializeComputedTransform(tv, element, target);
                }
                return tv || "none";
              }
              let val = receiver[k] || (target.getPropertyValue ? target.getPropertyValue(propertyName) : "");
              if (!val && (k.startsWith("-webkit-") || k.startsWith("-moz-"))) {
                const unprefixed = k.replace(/^-(?:webkit|moz)-/, "");
                val = receiver[unprefixed] || (target.getPropertyValue ? target.getPropertyValue(unprefixed) : "");
              }
              if (typeof val === "string") {
                val = resolveWithCascadeIfNeeded(element, k, val);
                if (!k.startsWith("--")) {
                  val = resolveCssVars(element, val);
                }
                if (k === "outline-color" && val.trim().toLowerCase() === "auto") {
                  const os = (target.getPropertyValue ? target.getPropertyValue("outline-style") : target.outlineStyle) || "";
                  if (String(os).trim().toLowerCase() !== "auto") {
                    val = receiver.color || "rgb(0, 0, 0)";
                  }
                }
                if ((k === "color" || k.endsWith("-color")) && val.trim().toLowerCase() === "currentcolor") {
                  val = receiver.color || "rgb(0, 0, 0)";
                }
                if ((k === "color" || k.endsWith("-color")) && /\bfrom\s+/i.test(val)) {
                  val = resolveRelativeColor(val, receiver.color || "rgb(0, 0, 0)");
                }
                if (k === "shape-outside" || k === "clip-path" || k === "offset-path") {
                  val = val.replace(/\bpath\(\s*'([^']*)'\s*\)/gi, 'path("$1")');
                }
                if (!k.startsWith("--") && k !== "shape-outside" && k !== "clip-path" && k !== "offset-path") {
                  const needsCurCol = k === "color" || k.endsWith("-color") || /\bcurrentcolor\b|\bfrom\s+|contrast-color\(/i.test(val);
                  val = normalizePropColors(k, val, needsCurCol ? receiver.color : undefined);
                }
              }
              return val || "";
            };
          }
          if (prop === "cssFloat" || prop === "float") {
            return target.getPropertyValue ? target.getPropertyValue("float") : (target.float || "");
          }
          if (prop === "webkitTransform" || prop === "-webkit-transform" || prop === "transform") {
            let tv = (target.getPropertyValue ? (target.getPropertyValue("transform") || target.getPropertyValue("-webkit-transform")) : "") || target.transform || "";
            if (tv) {
              tv = resolveCssVars(element, tv);
              tv = serializeComputedTransform(tv, element, target);
            }
            return tv || "none";
          }
          const kebab = cssPropCamelToKebab(prop);

          if (linkOverrides && Object.prototype.hasOwnProperty.call(linkOverrides, kebab)) {
            let ov = resolveVarsWithOverrides(element, linkOverrides[kebab], linkOverrides);
            const curCol = (kebab === "color") ? ((target.getPropertyValue ? target.getPropertyValue("color") : target.color) || "rgb(0, 0, 0)") : receiver.color;
            if (kebab === "color" || kebab.endsWith("-color")) ov = normalizePropColors(kebab, ov, curCol);
            return ov;
          }

          // If color is unstyled, default to rgb(0, 0, 0)
          if (kebab === "color") {
            let val = target.getPropertyValue ? target.getPropertyValue("color") : target[prop];
            val = resolveWithCascadeIfNeeded(element, "color", val || "");
            if (val) {
              if (/^rgb\(\d+, \d+, \d+\)$/.test(val) || /^rgba\(\d+, \d+, \d+, (?:0(?:\.\d+)?|1)\)$/.test(val)) {
                return val;
              }
              const needsParentCol = /\bcurrentcolor\b|\bfrom\s+|contrast-color\(/i.test(val);
              const parentEl = needsParentCol && element && element.parentElement;
              const parentCol = (parentEl && typeof getComputedStyle === "function") ? getComputedStyle(parentEl).color : "rgb(0, 0, 0)";
              val = normalizePropColors("color", val, parentCol);
            }
            return val || "rgb(0, 0, 0)";
          }

          if (kebab === "direction") {
            let val = target.getPropertyValue ? target.getPropertyValue("direction") : target[prop];
            if (val) {
              val = resolveCssVars(element, val);
              const lower = String(val).trim().toLowerCase();
              if (lower === "ltr" || lower === "rtl") return lower;
            }
            if (typeof global !== "undefined" && typeof global.__capsurf_getComputedDirection === "function") {
              return global.__capsurf_getComputedDirection(element);
            }
            return "ltr";
          }

          if (kebab === "background-color") {
            let val = target.getPropertyValue ? target.getPropertyValue("background-color") : target[prop];
            if (!val && target.getPropertyValue) {
              val = target.getPropertyValue("background");
            }
            if (!val && target.background) val = target.background;
            val = resolveWithCascadeIfNeeded(element, "background-color", val || "");
            if (val) {
              val = resolveCssVars(element, val);
              if (/\bfrom\s+/i.test(val)) {
                val = resolveRelativeColor(val, receiver.color || "rgb(0, 0, 0)");
              }
              val = normalizePropColors("background-color", val, receiver.color);
            }
            return val || "";
          }

          if (kebab.endsWith("-color")) {
            let val = target.getPropertyValue ? target.getPropertyValue(kebab) : target[prop];
            val = resolveWithCascadeIfNeeded(element, kebab, val || "");
            if (val) {
              val = resolveCssVars(element, val);
              if (kebab === "outline-color" && val.trim().toLowerCase() === "auto") {
                const os = (target.getPropertyValue ? target.getPropertyValue("outline-style") : target.outlineStyle) || "";
                if (String(os).trim().toLowerCase() !== "auto") {
                  val = receiver.color || "rgb(0, 0, 0)";
                }
              }
              if (val.trim().toLowerCase() === "currentcolor") {
                val = receiver.color || "rgb(0, 0, 0)";
              }
              if (/\bfrom\s+/i.test(val)) {
                val = resolveRelativeColor(val, receiver.color || "rgb(0, 0, 0)");
              }
              val = normalizePropColors(kebab, val, receiver.color);
            }
            return val || "";
          }

          if (kebab === "shape-outside" || kebab === "clip-path" || kebab === "offset-path") {
            let val = target.getPropertyValue ? target.getPropertyValue(kebab) : target[prop];
            if (typeof val === "string" && val) {
              val = resolveCssVars(element, val);
              val = val.replace(/\bpath\(\s*'([^']*)'\s*\)/gi, 'path("$1")');
            }
            return val || "";
          }

          if (kebab === "border-top-width" || kebab === "border-right-width" || kebab === "border-bottom-width" || kebab === "border-left-width") {
            let val = target.getPropertyValue ? target.getPropertyValue(kebab) : target[prop];
            val = resolveWithCascadeIfNeeded(element, kebab, val || "");
            if (val) val = resolveCssVars(element, val);
            const side = kebab.slice(7, -6);
            const styleProp = "border-" + side + "-style";
            let bStyle = target.getPropertyValue ? target.getPropertyValue(styleProp) : target[cssPropKebabToCamel(styleProp)];
            bStyle = resolveWithCascadeIfNeeded(element, styleProp, bStyle || "");
            if ((!bStyle || bStyle === "none") && element && element.nodeType === 1) {
              const cascade = collectDocCascadeData(element);
              const winStyle = findWinningDecl(element, styleProp, cascade, 2e9, 2e9);
              if (winStyle && winStyle.value) bStyle = winStyle.value;
            }
            if (bStyle) bStyle = resolveCssVars(element, bStyle);
            const bStyleLow = String(bStyle || "").trim().toLowerCase();
            if (!bStyleLow || bStyleLow === "none" || bStyleLow === "hidden") return "0px";
            let authored = (element && element.style && element.style.getPropertyValue) ? (element.style.getPropertyValue(kebab) || "") : "";
            if (!authored && element && element.nodeType === 1) {
              const cascade = collectDocCascadeData(element);
              const win = findWinningDecl(element, kebab, cascade, 2e9, 2e9);
              if (win && win.value) authored = win.value;
            }
            if (authored) authored = resolveCssVars(element, authored);
            const authLow = String(authored || "").trim().toLowerCase();
            if ((!authLow || authLow === "initial" || authLow === "unset" || authLow === "revert" || authLow === "medium") && (!val || val === "0px")) return "3px";
            if (authored && /^(?:calc|min|max|clamp)\(/i.test(authored.trim())) {
              const fsRaw = receiver.fontSize || (target.getPropertyValue ? target.getPropertyValue("font-size") : "16px");
              const fontPx = parseFloat(fsRaw) || 16;
              let rootPx = 16;
              try {
                const docEl = element && element.ownerDocument && element.ownerDocument.documentElement;
                if (docEl && docEl !== element && typeof getComputedStyle === "function") {
                  rootPx = parseFloat(getComputedStyle(docEl).fontSize) || 16;
                } else if (docEl === element) {
                  rootPx = fontPx;
                }
              } catch (_) {}
              const pxVal = evalComputedLengthExprPx(authored, fontPx, rootPx);
              if (pxVal !== null && Number.isFinite(pxVal)) {
                const clamped = Math.max(0, pxVal);
                return String(Number(clamped.toFixed(6))) + "px";
              }
            }
            return val || "0px";
          }

          // Shorthand padding -> paddingTop / paddingBottom / etc.
          if (kebab.startsWith("padding-")) {
            let val = target.getPropertyValue ? target.getPropertyValue(kebab) : target[prop];
            val = resolveWithCascadeIfNeeded(element, kebab, val || "");
            if (!val) {
              const shorthand = target.getPropertyValue ? target.getPropertyValue("padding") : target.padding;
              if (shorthand) val = resolveCssVars(element, shorthand);
            } else {
              val = resolveCssVars(element, val);
            }
            return val || "";
          }

          // Shorthand margin -> marginTop / marginBottom / etc.
          if (kebab.startsWith("margin-")) {
            let val = target.getPropertyValue ? target.getPropertyValue(kebab) : target[prop];
            val = resolveWithCascadeIfNeeded(element, kebab, val || "");
            if (!val) {
              const shorthand = target.getPropertyValue ? target.getPropertyValue("margin") : target.margin;
              if (shorthand) val = resolveCssVars(element, shorthand);
            } else {
              val = resolveCssVars(element, val);
            }
            return val || "";
          }

          let val = target[prop];
          if (typeof val === "string") {
            val = resolveWithCascadeIfNeeded(element, kebab, val);
            if (!prop.startsWith("--")) {
              val = resolveCssVars(element, val);
            }
            if (!prop.startsWith("--") && kebab !== "animation-name" && kebab !== "font-family" && kebab !== "content" && kebab !== "quotes" &&
                kebab !== "grid-row-start" && kebab !== "grid-row-end" && kebab !== "grid-column-start" && kebab !== "grid-column-end" &&
                kebab !== "grid-row" && kebab !== "grid-column" && kebab !== "grid-area") {
              val = normalizePropColors("background-color", val, receiver.color);
            }
          }
          return val;
        }
        return target[prop];
      },
      has: function (target, prop) {
        if (prop in target) return true;
        if (typeof prop === "string") {
          const k = cssPropCamelToKebab(prop);
          if (Object.prototype.hasOwnProperty.call(SHORTHAND_EXPAND_LONGHANDS, k)) return true;
          if (k === "border" || k === "border-top" || k === "border-right" || k === "border-bottom" || k === "border-left" ||
              k === "font" || k === "margin" || k === "padding" || k === "background" || k === "outline") return true;
        }
        return false;
      }
    });
  }

  function enhancedGetComputedStyle(element, pseudoElt) {
    if (!_capturedGetComputedStyle) {
      throw new TypeError("getComputedStyle is not initialized");
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAtProperties === "function" && element && element.nodeType === 1) {
      globalThis.__capsurf_syncAtProperties(element.ownerDocument);
    }
    const raw = _capturedGetComputedStyle.call(this, element, pseudoElt);
    return wrapComputedStyleDecl(raw, element, pseudoElt);
  }
  markNative(enhancedGetComputedStyle, "getComputedStyle");

  let _overrideGetComputedStyle = null;

  function installGetComputedStyle(targetObj) {
    if (!targetObj) return;
    Object.defineProperty(targetObj, "getComputedStyle", {
      get: function () {
        if (_overrideGetComputedStyle !== null) return _overrideGetComputedStyle;
        return _capturedGetComputedStyle ? enhancedGetComputedStyle : undefined;
      },
      set: function (fn) {
        if (fn === enhancedGetComputedStyle || fn === _capturedGetComputedStyle) return;
        if (_capturedGetComputedStyle === null && typeof fn === "function") {
          _capturedGetComputedStyle = fn;
        } else {
          _overrideGetComputedStyle = fn;
        }
      },
      configurable: true,
      enumerable: true,
    });
  }

  installGetComputedStyle(global);
  if (typeof globalThis !== "undefined") installGetComputedStyle(globalThis);
  if (typeof window !== "undefined") installGetComputedStyle(window);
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
