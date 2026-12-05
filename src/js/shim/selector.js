// src/js/shim/selector.js
// CSS Selector validation and QuerySelector wrappers

const FUNC_SELECTOR_PSEUDOS = new Set([":not", ":is", ":where", ":has", "::slotted"]);
const REQUIRED_FUNC_PSEUDOS = new Set([
  ":not", ":is", ":where", ":has", ":state", ":lang", ":dir", ":host-context",
  ":nth-child", ":nth-last-child", ":nth-of-type", ":nth-last-of-type",
  "::slotted", "::part", "::scroll-button", "::picker", ":active-view-transition-type",
  "::view-transition-group", "::view-transition-image-pair", "::view-transition-new", "::view-transition-old"
]);
const NON_EMPTY_FUNC_PSEUDOS = new Set([
  ":not", ":has", ":state", ":host-context", "::slotted", "::part", ":lang", ":dir", ":active-view-transition-type",
  "::view-transition-group", "::view-transition-image-pair", "::view-transition-new", "::view-transition-old"
]);
const PART_DISALLOWED_PSEUDOS = new Set([
  ":empty", ":first-child", ":first-of-type", ":last-child", ":last-of-type",
  ":nth-child", ":nth-last-child", ":nth-last-of-type", ":nth-of-type",
  ":only-child", ":only-of-type", ":host", ":host-context", ":has", ":scope",
  ":left", ":right", ":first", "::part", ":not"
]);
const KNOWN_PSEUDO_CLASSES = new Set([
  ":hover", ":active", ":focus", ":focus-visible", ":focus-within", ":target",
  ":visited", ":link", ":any-link", ":local-link", ":enabled", ":disabled",
  ":read-only", ":read-write", ":placeholder-shown", ":default", ":checked",
  ":indeterminate", ":valid", ":invalid", ":in-range", ":out-of-range",
  ":required", ":optional", ":user-valid", ":user-invalid", ":root", ":empty",
  ":first-child", ":last-child", ":only-child", ":first-of-type", ":last-of-type",
  ":only-of-type", ":nth-child", ":nth-last-child", ":nth-of-type", ":nth-last-of-type",
  ":not", ":is", ":where", ":has", ":lang", ":dir", ":scope", ":defined", ":state",
  ":host", ":host-context", ":fullscreen", ":modal", ":picture-in-picture",
  ":popover-open", ":autofill", ":playing", ":paused", ":muted", ":seeking",
  ":stalled", ":buffering", ":volume-locked", ":open", ":closed", ":target-within",
  ":past", ":current", ":future", ":blank", ":heading", ":before", ":after",
  ":first-line", ":first-letter", ":active-view-transition", ":active-view-transition-type", ":xr-overlay",
  ":has-slotted"
]);
const KNOWN_PSEUDO_ELEMENTS = new Set([
  "::before", "::after", "::first-line", "::first-letter", "::selection",
  "::marker", "::placeholder", "::backdrop", "::slotted", "::part",
  "::file-selector-button", "::target-text", "::spelling-error", "::grammar-error",
  "::highlight", "::search-text", "::view-transition", "::details-content",
  "::column", "::scroll-marker", "::scroll-button", "::picker", "::picker-icon", "::checkmark", "::cue",
  "::view-transition-group", "::view-transition-image-pair", "::view-transition-new", "::view-transition-old"
]);

function splitTopLevelSelectorList(str) {
  const out = [];
  let cur = "", depthP = 0, depthB = 0, quote = "";
  for (let i = 0; i < str.length; i++) {
    const ch = str[i];
    if (quote) {
      cur += ch;
      if (ch === "\\" && i + 1 < str.length) { cur += str[++i]; continue; }
      if (ch === quote) quote = "";
      continue;
    }
    if (ch === '"' || ch === "'") { quote = ch; cur += ch; continue; }
    if (ch === "(") depthP++;
    else if (ch === ")") { if (depthP === 0) return null; depthP--; }
    else if (ch === "[") depthB++;
    else if (ch === "]") { if (depthB === 0) return null; depthB--; }
    if (depthP === 0 && depthB === 0 && ch === ",") {
      out.push(cur);
      cur = "";
    } else {
      cur += ch;
    }
  }
  if (quote) return null;
  out.push(cur);
  return out;
}

function validateQuotedCssString(rawQuoted) {
  for (let qi = 1; qi < rawQuoted.length - 1; qi++) {
    const ch = rawQuoted[qi];
    if (ch === "\\") {
      if (qi + 1 >= rawQuoted.length - 1) return false;
      if (rawQuoted[qi + 1] === "\r" && qi + 2 < rawQuoted.length - 1 && rawQuoted[qi + 2] === "\n") {
        qi += 2;
      } else {
        qi += 1;
      }
      continue;
    }
    if (ch === "\n" || ch === "\r" || ch === "\f") return false;
  }
  return true;
}

function isValidUnquotedAttrIdent(rawVal) {
  let k = 0;
  while (k < rawVal.length && /[ \t\r\n\f]/.test(rawVal[k])) k++;
  if (k >= rawVal.length) return false;
  // Must start like a CSS <ident-token>
  if (rawVal[k] === "-") {
    k++;
    if (k >= rawVal.length) return false;
    if (rawVal[k] >= "0" && rawVal[k] <= "9") return false;
    if (rawVal[k] === "\\") {
      const nx = consumeCssEscape(rawVal, k);
      if (nx < 0) return false;
      k = nx;
    } else if (!/[a-zA-Z_-]|[^\x00-\x7f]|\x00/.test(rawVal[k])) {
      return false;
    } else {
      k++;
    }
  } else if (rawVal[k] === "\\") {
    const nx = consumeCssEscape(rawVal, k);
    if (nx < 0) return false;
    k = nx;
  } else if (/[a-zA-Z_]|[^\x00-\x7f]|\x00/.test(rawVal[k])) {
    k++;
  } else {
    return false;
  }
  while (k < rawVal.length) {
    const ch = rawVal[k];
    if (ch === "\\") {
      const nx = consumeCssEscape(rawVal, k);
      if (nx < 0) return false;
      k = nx;
      continue;
    }
    if (/[a-zA-Z0-9_-]|[^\x00-\x7f]|\x00/.test(ch)) {
      k++;
      continue;
    }
    if (/[ \t\r\n\f]/.test(ch)) {
      while (k < rawVal.length && /[ \t\r\n\f]/.test(rawVal[k])) k++;
      return k === rawVal.length;
    }
    return false;
  }
  return true;
}

function unescapeCssStringOrIdent(raw, isQuoted) {
  if (!raw) return raw;
  let s = raw.replace(/\0/g, "\uFFFD");
  if (isQuoted) {
    s = s.replace(/\\(?:\r\n|[\n\r\f])/g, "");
  }
  return unescapeCssIdent(s);
}

function consumeSelectorIdent(s, pos) {
  let k = pos;
  if (k >= s.length) return -1;
  if (s[k] === "-") {
    k++;
    if (k >= s.length) return -1;
    if (s[k] >= "0" && s[k] <= "9") return -1;
    if (s[k] === "\\") {
      const nx = consumeCssEscape(s, k);
      if (nx < 0) return -1;
      k = nx;
    } else if (/[a-zA-Z_-]|[^\x00-\x7f]/.test(s[k])) {
      k++;
    } else {
      return -1;
    }
  } else if (s[k] === "\\") {
    const nx = consumeCssEscape(s, k);
    if (nx < 0) return -1;
    k = nx;
  } else if (/[a-zA-Z_]|[^\x00-\x7f]/.test(s[k])) {
    k++;
  } else {
    return -1;
  }
  while (k < s.length) {
    const ch = s[k];
    if (ch === "\\") {
      const nx = consumeCssEscape(s, k);
      if (nx < 0) return -1;
      k = nx;
      continue;
    }
    if (/[a-zA-Z0-9_-]|[^\x00-\x7f]/.test(ch)) {
      k++;
      continue;
    }
    break;
  }
  return k;
}

function canonicalizeComplexSelector(raw, inHas, inFunc, inPart, nsOpts) {
  const hasDefaultNs = !!(nsOpts && nsOpts.hasDefaultNs);
  const declaredPrefixes = (nsOpts && nsOpts.declaredPrefixes) ? nsOpts.declaredPrefixes : null;
  if (/[\x01-\x08\x0b\x0e-\x1f\x7f]/.test(raw)) return null;
  const s = raw.trim();
  if (!s) return null;
  let i = 0;
  let out = "";
  let prevWasCombinator = false;
  let atStart = true;
  let seenTerminalPseudoEl = false;
  let seenPart = !!inPart;
  let lastPseudoEl = "";

  while (i < s.length) {
    // Whitespace -> descendant combinator (unless adjacent to > + ~ or start)
    if (/\s/.test(s[i])) {
      while (i < s.length && /\s/.test(s[i])) i++;
      if (i < s.length && s[i] !== ">" && s[i] !== "+" && s[i] !== "~" && !prevWasCombinator && !atStart) {
        if ((seenTerminalPseudoEl || seenPart) && s[i] !== ":") return null;
        out += " ";
        prevWasCombinator = true;
      }
      continue;
    }
    // Combinator > + ~
    if (s[i] === ">" || s[i] === "+" || s[i] === "~") {
      if ((seenTerminalPseudoEl || seenPart) && s[i] !== ":") return null;
      const comb = s[i++];
      while (i < s.length && /\s/.test(s[i])) i++;
      if (i >= s.length || s[i] === ">" || s[i] === "+" || s[i] === "~") return null;
      if (atStart) {
        if (!inHas) return null;
        out += comb + " ";
      } else {
        out = out.trimEnd() + " " + comb + " ";
      }
      prevWasCombinator = true;
      atStart = false;
      continue;
    }
    if ((seenTerminalPseudoEl || seenPart) && s[i] !== ":") return null;
    const atSimpleStart = (atStart || prevWasCombinator);
    atStart = false;
    prevWasCombinator = false;
    if (atSimpleStart && /[0-9]/.test(s[i])) return null;
    if (s[i] === "\\") {
      const nx = consumeCssEscape(s, i);
      if (nx < 0) return null;
      out += s.slice(i, nx);
      i = nx;
      continue;
    }

    // Attribute selector [...]
    if (s[i] === "[") {
      let j = i + 1, q = "";
      while (j < s.length) {
        if (q) {
          if (s[j] === "\\" && j + 1 < s.length) { j += 2; continue; }
          if (s[j] === q) q = "";
        } else {
          if (s[j] === '"' || s[j] === "'") q = s[j];
          else if (s[j] === "]") break;
        }
        j++;
      }
      // At EOF, unclosed '[' is auto-closed per CSS Syntax Level 3
      const inner = s.slice(i + 1, j).trim();
      if (!inner) return null;
      let aPos = 0;
      let attrPrefix = "";
      if (inner.startsWith("*|")) {
        attrPrefix = "*|";
        aPos = 2;
      } else if (inner.startsWith("|")) {
        attrPrefix = "|";
        aPos = 1;
      } else {
        const nsEnd = consumeSelectorIdent(inner, 0);
        if (nsEnd > 0 && nsEnd < inner.length && inner[nsEnd] === "|" && inner[nsEnd + 1] !== "=") {
          attrPrefix = inner.slice(0, nsEnd + 1);
          aPos = nsEnd + 1;
        }
      }
      const attrEnd = consumeSelectorIdent(inner, aPos);
      if (attrEnd < 0) return null;
      const attrName = (attrPrefix === "|" ? "" : attrPrefix) + inner.slice(aPos, attrEnd);
      if (!attrName || attrName === "*" || attrName.endsWith("|*")) return null;
      const restAttr = inner.slice(attrEnd).trimStart();
      if (restAttr.length > 0) {
        const opm = /^([~|^$*]?=)\s*([\s\S]*)$/.exec(restAttr);
        if (!opm) return null;
        const op = opm[1];
        let rawAttrVal = opm[2];
        let attrVal = rawAttrVal.trim();
        let mod = "";
        const modMatch = /^(?:("(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*')\s*([iIsS])|([^\s"']+)\s+([iIsS]))$/.exec(attrVal);
        if (modMatch) {
          attrVal = (modMatch[1] || modMatch[3]).trim();
          rawAttrVal = attrVal;
          mod = " " + (modMatch[2] || modMatch[4]).toLowerCase();
        }
        if ((attrVal.startsWith('"') && attrVal.endsWith('"')) || (attrVal.startsWith("'") && attrVal.endsWith("'"))) {
          if (!validateQuotedCssString(attrVal)) return null;
          const innerV = attrVal.slice(1, -1).replace(/\\'/g, "'").replace(/\\.|"/g, function (m) { return m === '"' ? '\\"' : m; });
          attrVal = '"' + innerV + '"';
        } else {
          if (!isValidUnquotedAttrIdent(rawAttrVal)) return null;
          attrVal = '"' + attrVal.replace(/"/g, '\\"') + '"';
        }
        out += "[" + attrName + op + attrVal + mod + "]";
      } else {
        out += "[" + attrName + "]";
      }
      i = j < s.length ? j + 1 : j;
      continue;
    }

    // Pseudo-element ::name or pseudo-class :name
    if (s[i] === ":") {
      const isDouble = (i + 1 < s.length && s[i + 1] === ":");
      let j = i + (isDouble ? 2 : 1);
      if (j >= s.length || !/[a-zA-Z_-]/.test(s[j])) return null;
      while (j < s.length && /[a-zA-Z0-9_-]/.test(s[j])) j++;
      const pName = s.slice(i, j).toLowerCase();
      const outPName = (!isDouble && (pName === ":before" || pName === ":after" || pName === ":first-line" || pName === ":first-letter")) ? (":" + pName) : pName;
      const isPseudoEl = isDouble || outPName !== pName;
      let chainedPseudoOk = false;
      if (seenTerminalPseudoEl) {
        const allowChain = (isDouble && (
          (pName === "::column" && (lastPseudoEl === "::before" || lastPseudoEl === "::after")) ||
          (pName === "::marker" && (lastPseudoEl === "::before" || lastPseudoEl === "::after")) ||
          (pName === "::scroll-marker" && lastPseudoEl === "::column") ||
          (lastPseudoEl === "::picker" && (pName === "::picker" || pName === "::before" || pName === "::after" || pName === "::marker" || pName === "::placeholder"))
        )) || (!isDouble && lastPseudoEl.startsWith("::-webkit-scrollbar") && (
          pName === ":hover" || pName === ":active" || pName === ":focus" ||
          pName === ":horizontal" || pName === ":vertical" || pName === ":decrement" || pName === ":increment" ||
          pName === ":start" || pName === ":end" || pName === ":double-button" || pName === ":single-button" ||
          pName === ":no-button" || pName === ":corner-present" || pName === ":window-inactive"
        )) || (!isDouble && lastPseudoEl === "::selection" && (
          pName === ":window-inactive"
        )) || (!isDouble && lastPseudoEl === "::scroll-marker" && (
          pName === ":target-current"
        )) || (!isDouble && (lastPseudoEl === "::before" || lastPseudoEl === "::after") && (
          pName === ":is" || pName === ":where"
        )) || (!isDouble && lastPseudoEl === "::file-selector-button" && (
          pName === ":hover" || pName === ":focus" || pName === ":active" || pName === ":focus-visible" || pName === ":focus-within" ||
          pName === ":is" || pName === ":where"
        )) || (!isDouble && lastPseudoEl === "::search-text" && (
          pName === ":current" || pName === ":not"
        )) || (!isDouble && lastPseudoEl === "::scroll-button" && (
          pName === ":focus" || pName === ":disabled" || pName === ":enabled" ||
          pName === ":hover" || pName === ":active" || pName === ":focus-visible" || pName === ":focus-within"
        )) || (lastPseudoEl === "::slotted" && (
          (isDouble && (
            pName === "::before" || pName === "::after" || pName === "::details-content" ||
            pName === "::file-selector-button" || pName === "::placeholder" || pName === "::marker" ||
            pName === "::picker" || pName === "::picker-icon" || pName === "::checkmark" || pName === "::backdrop"
          )) ||
          (!isDouble && (pName === ":is" || pName === ":where"))
        )) || (!isDouble && (
          lastPseudoEl === "::view-transition-group" ||
          lastPseudoEl === "::view-transition-image-pair" ||
          lastPseudoEl === "::view-transition-new" ||
          lastPseudoEl === "::view-transition-old"
        ) && pName === ":only-child");
        if (!allowChain) return null;
        chainedPseudoOk = true;
      }
      if (seenPart && !seenTerminalPseudoEl && PART_DISALLOWED_PSEUDOS.has(pName)) return null;
      if (isDouble) {
        if (inFunc || (!KNOWN_PSEUDO_ELEMENTS.has(pName) && !(pName.startsWith("::-webkit-") && pName !== "::-webkit-autofill"))) return null;
      } else {
        if (!KNOWN_PSEUDO_CLASSES.has(pName) && !chainedPseudoOk) return null;
      }
      if (j < s.length && s[j] === "(") {
        if (pName === "::view-transition" || pName === ":current") return null;
        if (!REQUIRED_FUNC_PSEUDOS.has(pName) && pName !== ":host" && pName !== ":host-context" && pName !== ":has-slotted" && pName !== ":heading" && pName !== "::highlight" && pName !== "::cue") {
          return null;
        }
        let k = j + 1, dp = 1, q = "";
        while (k < s.length && dp > 0) {
          if (s[k] === "\\" && k + 1 < s.length) { k += 2; continue; }
          if (q) {
            if (s[k] === q) q = "";
          } else {
            if (s[k] === '"' || s[k] === "'") q = s[k];
            else if (s[k] === "(") dp++;
            else if (s[k] === ")") dp--;
          }
          k++;
        }
        const closedAtEof = (dp > 0 && k === s.length);
        if (dp !== 0 && !closedAtEof) return null;
        const rawInner = s.slice(j + 1, closedAtEof ? k : k - 1);
        const inner = rawInner.trim();
        if (NON_EMPTY_FUNC_PSEUDOS.has(pName) && !inner) return null;
        if (pName === ":has" && inHas) return null;
        if (pName === "::part") {
          // Collapse unescaped whitespace, preserving escaped trailing spaces (e.g. "bar\ ")
          let pOut = "", pi = 0;
          while (pi < rawInner.length && /\s/.test(rawInner[pi])) pi++;
          let inWs = false;
          while (pi < rawInner.length) {
            if (rawInner[pi] === "\\" && pi + 1 < rawInner.length) {
              if (inWs && pOut) pOut += " ";
              inWs = false;
              pOut += rawInner[pi] + rawInner[pi + 1];
              pi += 2;
            } else if (/\s/.test(rawInner[pi])) {
              inWs = true;
              pi++;
            } else {
              if (inWs && pOut) pOut += " ";
              inWs = false;
              pOut += rawInner[pi++];
            }
          }
          if (!pOut) return null;
          const partNames = pOut.split(" ");
          for (let pni = 0; pni < partNames.length; pni++) {
            const pn = partNames[pni];
            if (!pn || consumeSelectorIdent(pn, 0) !== pn.length) return null;
          }
          out += "::part(" + pOut + ")";
          seenPart = true;
          i = k;
          continue;
        }
        if (pName === "::slotted") {
          const sub = canonicalizeComplexSelector(inner, false, true, false, nsOpts);
          if (sub === null || /[\s>+~]/.test(sub.replace(/\[[^\]]*\]/g, "").replace(/\([^)]*\)/g, ""))) return null;
          out += "::slotted(" + sub + ")";
          seenTerminalPseudoEl = true;
          lastPseudoEl = "::slotted";
        } else if (pName === ":host" || pName === ":host-context" || pName === ":has-slotted") {
          if (!inner) return null;
          const sub = canonicalizeComplexSelector(inner, false, true, false, nsOpts);
          if (sub === null || /[\s>+~]/.test(sub.replace(/\[[^\]]*\]/g, ""))) return null;
          out += pName + "(" + sub + ")";
        } else if (pName === ":is" || pName === ":where") {
          if (!inner) return null;
          {
            const items = splitTopLevelSelectorList(inner);
            if (!items) return null;
            const kept = [];
            for (let ii = 0; ii < items.length; ii++) {
              const allowPseudo = (lastPseudoEl === "::slotted" && pName === ":where" && /^::(?:before|after|marker|placeholder|file-selector-button|details-content|picker-icon|backdrop)$/i.test(items[ii].trim()));
              const c = canonicalizeComplexSelector(items[ii], inHas, !allowPseudo, false, nsOpts);
              if (c !== null) kept.push(c);
            }
            out += pName + "(" + kept.join(", ") + ")";
          }
        } else if (pName === ":not" && seenPart && !seenTerminalPseudoEl) {
          if (!inner) return null;
          const items = splitTopLevelSelectorList(inner);
          if (!items) return null;
          const kept = [];
          for (let ii = 0; ii < items.length; ii++) {
            const c = canonicalizeComplexSelector(items[ii], inHas, true, true, nsOpts);
            if (c === null) return null;
            kept.push(c);
          }
          out += ":not(" + kept.join(", ") + ")";
        } else if (FUNC_SELECTOR_PSEUDOS.has(pName)) {
          if (!inner) {
            out += pName + "()";
          } else {
            const sub = canonicalizeSelectorList(inner, pName === ":has", true, nsOpts);
            if (sub === null) return null;
            out += pName + "(" + sub + ")";
          }
        } else if (pName === ":state") {
          if (!/^--?(?:[a-zA-Z0-9_-]|[^\x00-\x7f])+$|^(?:[a-zA-Z_-]|[^\x00-\x7f])(?:[a-zA-Z0-9_-]|[^\x00-\x7f])*$/.test(inner)) return null;
          out += ":state(" + inner + ")";
        } else if (pName === ":nth-child" || pName === ":nth-last-child" || pName === ":nth-of-type" || pName === ":nth-last-of-type") {
          let anbPart = inner, ofPart = null;
          if (pName === ":nth-child" || pName === ":nth-last-child") {
            const ofM = /^([\s\S]*?)\s+of\s+([\s\S]+)$/i.exec(inner);
            if (ofM) { anbPart = ofM[1].trim(); ofPart = ofM[2].trim(); }
          }
          const al = anbPart.toLowerCase();
          let A = 0, B = 0, ok = true;
          if (al === "odd") { A = 2; B = 1; }
          else if (al === "even") { A = 2; B = 0; }
          else if (/^[+-]?\d+$/.test(al)) { A = 0; B = parseInt(al, 10); }
          else {
            const am = /^([+-]?\d*)n(?:\s*([+-])\s*(\d+))?$/.exec(al);
            if (!am) ok = false;
            else {
              A = am[1] === "" || am[1] === "+" ? 1 : (am[1] === "-" ? -1 : parseInt(am[1], 10));
              B = am[2] ? parseInt(am[2] + am[3], 10) : 0;
            }
          }
          if (!ok) return null;
          let anbStr = A === 0 ? String(B) : ((A === 1 ? "n" : (A === -1 ? "-n" : A + "n")) + (B === 0 ? "" : (B > 0 ? "+" + B : String(B))));
          if (ofPart !== null) {
            const sub = canonicalizeSelectorList(ofPart, inHas, true, nsOpts);
            if (sub === null) return null;
            anbStr += " of " + sub;
          }
          out += pName + "(" + anbStr + ")";
        } else if (pName === ":heading") {
          if (!inner) return null;
          const hItems = splitTopLevelSelectorList(inner);
          if (!hItems || hItems.length === 0) return null;
          const hOut = [];
          for (let hi = 0; hi < hItems.length; hi++) {
            const hTok = hItems[hi].trim().toLowerCase();
            if (!hTok) return null;
            let A = 0, B = 0, ok = true;
            if (hTok === "odd") { A = 2; B = 1; }
            else if (hTok === "even") { A = 2; B = 0; }
            else if (/^[+-]?\d+$/.test(hTok)) { A = 0; B = parseInt(hTok, 10); }
            else {
              const am = /^([+-]?\d*)n(?:\s*([+-])\s*(\d+))?$/.exec(hTok);
              if (!am) ok = false;
              else {
                A = am[1] === "" || am[1] === "+" ? 1 : (am[1] === "-" ? -1 : parseInt(am[1], 10));
                B = am[2] ? parseInt(am[2] + am[3], 10) : 0;
              }
            }
            if (!ok) return null;
            hOut.push(A === 0 ? String(B) : ((A === 1 ? "n" : (A === -1 ? "-n" : A + "n")) + (B === 0 ? "" : (B > 0 ? "+" + B : String(B)))));
          }
          out += ":heading(" + hOut.join(", ") + ")";
        } else if (pName === "::scroll-button") {
          const sbArg = inner.toLowerCase();
          const SB_ARGS = new Set(["*", "up", "down", "left", "right", "block-start", "block-end", "inline-start", "inline-end"]);
          if (!SB_ARGS.has(sbArg)) return null;
          out += "::scroll-button(" + sbArg + ")";
          seenTerminalPseudoEl = true;
          lastPseudoEl = "::scroll-button";
        } else if (
          pName === "::view-transition-group" ||
          pName === "::view-transition-image-pair" ||
          pName === "::view-transition-new" ||
          pName === "::view-transition-old"
        ) {
          if (!inner || /[\s,>+~#()[\]]/.test(inner)) return null;
          const vtParts = inner.split(".");
          const VT_EXCLUDED = new Set(["default", "unset", "initial", "inherit", "revert", "revert-layer"]);
          const isVtIdent = (id) => !!id && !VT_EXCLUDED.has(id.toLowerCase()) && /^(?:--|[a-z_-]|[^\x00-\x7f])(?:[a-z0-9_-]|[^\x00-\x7f])*$/i.test(id);
          if (vtParts[0] !== "*" && !isVtIdent(vtParts[0])) return null;
          for (let vi = 1; vi < vtParts.length; vi++) {
            if (!isVtIdent(vtParts[vi])) return null;
          }
          out += pName + "(" + inner + ")";
          seenTerminalPseudoEl = true;
          lastPseudoEl = pName;
        } else if (pName === "::picker") {
          if (inner.toLowerCase() !== "select") return null;
          out += "::picker(" + inner.toLowerCase() + ")";
          seenTerminalPseudoEl = true;
          lastPseudoEl = "::picker";
        } else {
          out += pName + "(" + inner + ")";
          if (isDouble && pName !== "::part") { seenTerminalPseudoEl = true; lastPseudoEl = pName; }
        }
        i = k;
        continue;
      } else {
        if (REQUIRED_FUNC_PSEUDOS.has(pName)) return null;
        out += outPName;
        if (isPseudoEl && outPName !== "::part") { seenTerminalPseudoEl = true; lastPseudoEl = outPName; }
        i = j;
        continue;
      }
    }

    // Class (.ident) and ID (#ident)
    if (s[i] === "." || s[i] === "#") {
      const ch = s[i];
      const nx = consumeSelectorIdent(s, i + 1);
      if (nx < 0) return null;
      out += ch + s.slice(i + 1, nx);
      i = nx;
      continue;
    }

    // Universal *|*, *|ident, *
    if (s.slice(i, i + 3) === "*|*") {
      if (!atSimpleStart) return null;
      if (hasDefaultNs) {
        out += "*|*";
      } else {
        const nextCh = s[i + 3] || "";
        if (nextCh === ":" || nextCh === "." || nextCh === "#" || nextCh === "[") {
          // *|*:has(*) -> :has(*) when no default namespace
        } else {
          out += "*";
        }
      }
      i += 3;
      continue;
    }
    if (s.slice(i, i + 2) === "*|") {
      if (!atSimpleStart) return null;
      const nx = consumeSelectorIdent(s, i + 2);
      if (nx < 0) return null;
      const ident = s.slice(i + 2, nx);
      out += hasDefaultNs ? ("*|" + ident) : ident;
      i = nx;
      continue;
    }
    if (s[i] === "|") {
      if (!atSimpleStart) return null;
      if (s[i + 1] === "*") {
        out += "|*";
        i += 2;
        continue;
      }
      const nx = consumeSelectorIdent(s, i + 1);
      if (nx < 0) return null;
      out += "|" + s.slice(i + 1, nx);
      i = nx;
      continue;
    }
    if (s[i] === "*") {
      if (!atSimpleStart) return null;
      const nextCh = s[i + 1] || "";
      if (nextCh === "." || nextCh === "#" || nextCh === "[" || nextCh === ":") {
        i++;
        continue;
      }
      out += s[i++];
      continue;
    }

    // Type selector / named namespace prefix (<ns>|ident or <ns>|* or ident)
    if (s[i] === "-" || /[a-zA-Z_]|[^\x00-\x7f]/.test(s[i])) {
      const nx = consumeSelectorIdent(s, i);
      if (nx < 0) return null;
      if (nx < s.length && s[nx] === "|") {
        if (!atSimpleStart) return null;
        const prefix = s.slice(i, nx);
        if (!declaredPrefixes || !declaredPrefixes.has(prefix)) return null;
        if (s[nx + 1] === "*") {
          out += prefix + "|*";
          i = nx + 2;
          continue;
        }
        const nx2 = consumeSelectorIdent(s, nx + 1);
        if (nx2 < 0) return null;
        out += prefix + "|" + s.slice(nx + 1, nx2);
        i = nx2;
        continue;
      }
      out += s.slice(i, nx);
      i = nx;
      continue;
    }

    // Invalid stray characters
    if (s[i] === "&") { out += s[i++]; continue; }
    if (/[!@$%^;{}()\]=<>?`"'/]/.test(s[i])) return null;
    out += s[i++];
  }

  return prevWasCombinator ? null : out.trim();
}

function stripSelectorComments(str) {
  let out = "", q = "";
  for (let i = 0; i < str.length; i++) {
    const ch = str[i];
    if (q) {
      out += ch;
      if (ch === "\\" && i + 1 < str.length) { out += str[++i]; continue; }
      if (ch === q) q = "";
      continue;
    }
    if (ch === '"' || ch === "'") { q = ch; out += ch; continue; }
    if (ch === "/" && i + 1 < str.length && str[i + 1] === "*") {
      const end = str.indexOf("*/", i + 2);
      if (end === -1) return null;
      i = end + 1;
      continue;
    }
    out += ch;
  }
  return out;
}

function preprocessCssInput(str) {
  if (!str) return str;
  if (!/[\0\r\f\uD800-\uDFFF]/.test(str)) return str;
  let out = "";
  for (let i = 0; i < str.length; i++) {
    const c = str.charCodeAt(i);
    if (c === 0) {
      out += "\uFFFD";
    } else if (c === 0x0D) {
      if (i + 1 < str.length && str.charCodeAt(i + 1) === 0x0A) i++;
      out += "\n";
    } else if (c === 0x0C) {
      out += "\n";
    } else if (c >= 0xD800 && c <= 0xDBFF) {
      if (i + 1 < str.length) {
        const c2 = str.charCodeAt(i + 1);
        if (c2 >= 0xDC00 && c2 <= 0xDFFF) {
          out += str[i] + str[i + 1];
          i++;
          continue;
        }
      }
      out += "\uFFFD";
    } else if (c >= 0xDC00 && c <= 0xDFFF) {
      out += "\uFFFD";
    } else {
      out += str[i];
    }
  }
  return out;
}

function canonicalizeSelectorList(selector, inHas, inFunc, nsOpts) {
  if (typeof selector !== "string") selector = String(selector);
  selector = preprocessCssInput(selector);
  if (/[\x01-\x08\x0b\x0e-\x1f\x7f]/.test(selector)) return null;
  const noComments = stripSelectorComments(selector);
  if (noComments === null) return null;
  const parts = splitTopLevelSelectorList(noComments.trim());
  if (!parts || parts.length === 0) return null;
  const out = [];
  for (let i = 0; i < parts.length; i++) {
    const c = canonicalizeComplexSelector(parts[i], !!inHas, !!inFunc, false, nsOpts);
    if (c === null) return null;
    out.push(c);
  }
  return out.join(", ");
}

if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_canonicalizeSelector = canonicalizeSelectorList;
  globalThis.__capsurf_matchesElementSelector = matchesElementSelector;
}

function validateSelector(selector) {
  const res = canonicalizeSelectorList(selector, false);
  if (res === null) {
    throw new DOMException("The provided selector is invalid.", "SyntaxError");
  }
  return res;
}

function hasTopLevelPseudoElement(sel) {
  let dp = 0, db = 0, q = "";
  for (let i = 0; i < sel.length; i++) {
    const ch = sel[i];
    if (q) {
      if (ch === "\\" && i + 1 < sel.length) { i++; continue; }
      if (ch === q) q = "";
      continue;
    }
    if (ch === '"' || ch === "'") { q = ch; continue; }
    if (ch === "(") { dp++; continue; }
    if (ch === ")") { if (dp > 0) dp--; continue; }
    if (ch === "[") { db++; continue; }
    if (ch === "]") { if (db > 0) db--; continue; }
    if (dp === 0 && db === 0 && ch === ":") {
      if (sel[i + 1] === ":") return true;
      const rest = sel.slice(i + 1).toLowerCase();
      if (/^(?:before|after|first-line|first-letter)(?![a-z0-9_-])/.test(rest)) return true;
    }
  }
  return false;
}

function stripPseudoElementSelectors(s) {
  const parts = splitTopLevelSelectorList(s);
  if (!parts) return s;
  const kept = [];
  for (let i = 0; i < parts.length; i++) {
    const p = parts[i].trim();
    if (p && !hasTopLevelPseudoElement(p)) kept.push(p);
  }
  return kept.join(", ");
}

function wrapQuerySelector(origFn) {
  return function (sel) {
    if (arguments.length === 0) throw new TypeError("querySelector: 1 argument required");
    const s = String(sel).trim();
    const canon = validateSelector(s);
    const eff = stripPseudoElementSelectors(canon);
    if (!eff) {
      return null;
    }
    const docForId = this.nodeType === 9 ? this : (this.ownerDocument || null);
    if ((eff.includes(":checked") || eff.includes(":valid") || eff.includes(":invalid") || eff.includes(":scope") || eff.includes("&") || eff.includes(":has(") || eff.includes(":dir(") ||
         /:(?:is|where)\(/i.test(eff) ||
         (docForId && docForId._capsurfIdDirty && eff.includes("#")) ||
         (eff.includes("[") && (eff.includes("\\") || eff.includes("\0") || /[^\x00-\x7f]/.test(eff))) ||
         ((this === document || this.nodeType === 11) && /:(?:first-child|last-child|only-child|first-of-type|last-of-type|only-of-type|nth-)/i.test(eff))) &&
        typeof findInSubtree === "function" && typeof matchesElementSelector === "function") {
      const scopeEl = this === document ? (document.documentElement || document) : this;
      const found = findInScope(this, eff, function (el) {
        const up = typeof upgradeElement === "function" ? upgradeElement(el) : el;
        return matchesElementSelector(up, eff, scopeEl, true);
      }, true);
      return found ? (typeof upgradeElement === "function" ? upgradeElement(found) : found) : null;
    }
    if (origFn) {
      const res = origFn.call(this, eff);
      return res ? (typeof upgradeElement === "function" ? upgradeElement(res) : res) : null;
    }
    return null;
  };
}

function wrapQuerySelectorAll(origFn) {
  return function (sel) {
    if (arguments.length === 0) throw new TypeError("querySelectorAll: 1 argument required");
    const s = String(sel).trim();
    const canon = validateSelector(s);
    const eff = stripPseudoElementSelectors(canon);
    if (!eff) {
      return new NodeList([]);
    }
    const docForId = this.nodeType === 9 ? this : (this.ownerDocument || null);
    if ((eff.includes(":checked") || eff.includes(":valid") || eff.includes(":invalid") || eff.includes(":scope") || eff.includes("&") || eff.includes(":has(") || eff.includes(":dir(") ||
         /:(?:is|where)\(/i.test(eff) ||
         (docForId && docForId._capsurfIdDirty && eff.includes("#")) ||
         (eff.includes("[") && (eff.includes("\\") || eff.includes("\0") || /[^\x00-\x7f]/.test(eff))) ||
         ((this === document || this.nodeType === 11) && /:(?:first-child|last-child|only-child|first-of-type|last-of-type|only-of-type|nth-)/i.test(eff))) &&
        typeof findInSubtree === "function" && typeof matchesElementSelector === "function") {
      const scopeEl = this === document ? (document.documentElement || document) : this;
      const matched = findInScope(this, eff, function (el) {
        const up = typeof upgradeElement === "function" ? upgradeElement(el) : el;
        return matchesElementSelector(up, eff, scopeEl, true);
      }, false);
      const out = [];
      for (let i = 0; i < matched.length; i++) {
        out.push(typeof upgradeElement === "function" ? upgradeElement(matched[i]) : matched[i]);
      }
      return new NodeList(out);
    }
    let raw = null;
    if (origFn) {
      raw = origFn.call(this, eff);
    }
    const list = [];
    if (raw && raw.length) {
      for (let i = 0; i < raw.length; i++) {
        const el = typeof upgradeElement === "function" ? upgradeElement(raw[i]) : raw[i];
        list.push(el);
      }
    }
    return new NodeList(list);
  };
}

function getElementValidityState(el) {
  if (!el || el.nodeType !== 1) return "none";
  const tag = String(el.localName || el.tagName || "").toLowerCase();
  if (tag === "fieldset" || tag === "form") {
    const stack = [];
    let c = el.firstElementChild;
    while (c) {
      stack.push(c);
      c = c.nextElementSibling;
    }
    while (stack.length > 0) {
      const cur = stack.pop();
      const cTag = String(cur.localName || cur.tagName || "").toLowerCase();
      if (cTag !== "fieldset" && cTag !== "form" && getElementValidityState(cur) === "invalid") {
        return "invalid";
      }
      let ch = cur.firstElementChild;
      while (ch) {
        stack.push(ch);
        ch = ch.nextElementSibling;
      }
    }
    if (tag === "form" && el.elements) {
      for (let k = 0; k < el.elements.length; k++) {
        const ctrl = el.elements[k];
        if (ctrl && getElementValidityState(ctrl) === "invalid") return "invalid";
      }
    }
    return "valid";
  }
  if (tag === "input" || tag === "select" || tag === "textarea" || tag === "button" || tag === "output" ||
      (typeof el.willValidate === "boolean" && el.validity && typeof el.validity.valid === "boolean")) {
    if (el.willValidate === false) return "none";
    if (el.validity && typeof el.validity.valid === "boolean") {
      return el.validity.valid ? "valid" : "invalid";
    }
    return "valid";
  }
  return "none";
}

function matchesCompoundSelector(el, compound, scopeRoot, nsMap) {
  if (!el || el.nodeType !== 1 || !compound) return false;
  const s = compound.trim();
  if (!s) return false;
  if (s === "*") {
    if (nsMap && nsMap.defaultNs !== null) {
      return (el.namespaceURI || "") === nsMap.defaultNs;
    }
    return true;
  }

  // Tokenize compound selector into tag, #id, .class, [attr...], :pseudo
  let i = 0;
  const len = s.length;
  let hasExplicitNsOrType = false;
  while (i < len) {
    const ch = s[i];
    if (ch === "&") {
      i++;
      const sr = scopeRoot || (typeof document !== "undefined" ? document.documentElement : null);
      if (!sr) return false;
      const same = el === sr || (typeof el._nid === "number" && typeof sr._nid === "number" && el._nid > 0 && el._nid === sr._nid);
      if (!same) return false;
    } else if (ch === "#") {
      i++;
      const start = i;
      i = scanIdentWithEscapes(s, i);
      const id = unescapeCssIdent(s.slice(start, i));
      const doc = el.ownerDocument || (typeof document !== "undefined" ? document : null);
      const quirks = doc && doc.compatMode === "BackCompat";
      const actualId = el.id || (typeof el.getAttribute === "function" ? el.getAttribute("id") : "") || "";
      if (quirks ? (actualId.toLowerCase() !== id.toLowerCase()) : (actualId !== id)) {
        return false;
      }
    } else if (ch === ".") {
      i++;
      const start = i;
      i = scanIdentWithEscapes(s, i);
      const cls = unescapeCssIdent(s.slice(start, i));
      const doc = el.ownerDocument || (typeof document !== "undefined" ? document : null);
      const quirks = doc && doc.compatMode === "BackCompat";
      const clsStr = ((el.className || (typeof el.getAttribute === "function" && el.getAttribute("class")) || "") + "");
      let hasClass = !quirks && Boolean(el.classList && el.classList.contains(cls));
      if (!hasClass && clsStr) {
        const parts = clsStr.split(/\s+/);
        const target = quirks ? cls.toLowerCase() : cls;
        for (let k = 0; k < parts.length; k++) {
          if ((quirks ? parts[k].toLowerCase() : parts[k]) === target) {
            hasClass = true;
            break;
          }
        }
      }
      if (!hasClass) return false;
    } else if (ch === "[") {
      let closeIdx = i + 1;
      let bq = "";
      while (closeIdx < len) {
        if (bq) {
          if (s[closeIdx] === "\\" && closeIdx + 1 < len) { closeIdx += 2; continue; }
          if (s[closeIdx] === bq) bq = "";
        } else {
          if (s[closeIdx] === '"' || s[closeIdx] === "'") bq = s[closeIdx];
          else if (s[closeIdx] === "]") break;
        }
        closeIdx++;
      }
      if (closeIdx >= len) return false;
      const inside = s.slice(i + 1, closeIdx).trim();
      i = closeIdx + 1;
      const eqIdx = inside.indexOf("=");
      if (eqIdx === -1) {
        let attrName = inside;
        if (attrName.startsWith("*|")) attrName = attrName.slice(2);
        else if (attrName.startsWith("|")) attrName = attrName.slice(1);
        attrName = unescapeCssIdent(attrName);
        if (!(typeof el.hasAttribute === "function" && el.hasAttribute(attrName))) return false;
      } else {
        let op = "=";
        let attrName = inside.slice(0, eqIdx).trim();
        const lastChar = attrName[attrName.length - 1];
        if (lastChar === "~" || lastChar === "|" || lastChar === "^" || lastChar === "$" || lastChar === "*") {
          op = lastChar + "=";
          attrName = attrName.slice(0, -1).trim();
        }
        let expectedVal = inside.slice(eqIdx + 1).trim();
        let caseInsensitive = false;
        if (/(?:\s+|["'])[iI]$/.test(expectedVal)) {
          caseInsensitive = true;
          expectedVal = expectedVal.slice(0, -1).trim();
        } else if (/(?:\s+|["'])[sS]$/.test(expectedVal)) {
          expectedVal = expectedVal.slice(0, -1).trim();
        }
        const isQuotedVal = (expectedVal.startsWith('"') && expectedVal.endsWith('"')) ||
            (expectedVal.startsWith("'") && expectedVal.endsWith("'"));
        if (isQuotedVal) {
          expectedVal = expectedVal.slice(1, -1);
        }
        expectedVal = unescapeCssStringOrIdent(expectedVal, isQuotedVal);
        if (attrName.startsWith("*|")) attrName = attrName.slice(2);
        else if (attrName.startsWith("|")) attrName = attrName.slice(1);
        attrName = unescapeCssIdent(attrName);
        let actualVal = typeof el.getAttribute === "function" ? el.getAttribute(attrName) : null;
        if (actualVal === null) return false;
        if (caseInsensitive) {
          actualVal = actualVal.toLowerCase();
          expectedVal = expectedVal.toLowerCase();
        }
        if (op === "=" && actualVal !== expectedVal) return false;
        if (op === "~=" && actualVal.split(/\s+/).indexOf(expectedVal) === -1) return false;
        if (op === "|=" && actualVal !== expectedVal && !actualVal.startsWith(expectedVal + "-")) return false;
        if (op === "^=" && (!expectedVal || !actualVal.startsWith(expectedVal))) return false;
        if (op === "$=" && (!expectedVal || !actualVal.endsWith(expectedVal))) return false;
        if (op === "*=" && (!expectedVal || actualVal.indexOf(expectedVal) === -1)) return false;
      }
    } else if (ch === ":") {
      // Pseudo-class
      const start = i;
      i++;
      while (i < len && !/[.#:\[\s(]/.test(s[i])) i++;
      if (i < len && s[i] === "(") {
        let depth = 1;
        i++;
        while (i < len && depth > 0) {
          if (s[i] === "(") depth++;
          else if (s[i] === ")") depth--;
          i++;
        }
      }
      const pseudo = s.slice(start, i).toLowerCase();
      if (pseudo === ":checked") { if (!el.checked && !(String(el.tagName || "").toUpperCase() === "OPTION" && el.selected)) return false; }
      else if (pseudo === ":valid" || pseudo === ":invalid") {
        const vState = getElementValidityState(el);
        if (pseudo === ":valid" && vState !== "valid") return false;
        if (pseudo === ":invalid" && vState !== "invalid") return false;
      }
      else if (pseudo === ":popover-open") { if (!el._popoverOpen) return false; }
      else if (pseudo === ":disabled") {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDisabled === "function") {
          if (!globalThis.__capsurf_isElementDisabled(el)) return false;
        } else if (!el.disabled) {
          return false;
        }
      }
      else if (pseudo === ":enabled") {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDisabled === "function") {
          if (!globalThis.__capsurf_isElementCanBeDisabled(el) || globalThis.__capsurf_isElementDisabled(el)) return false;
        } else if (el.disabled) {
          return false;
        }
      }
      else if (pseudo === ":read-write" || pseudo === ":read-only") {
        const doc = el.ownerDocument || (typeof document !== "undefined" ? document : null);
        const inDesignMode = doc && String(doc.designMode || "").toLowerCase() === "on" && el.isConnected !== false;
        const t = String(el.localName || el.tagName || "").toLowerCase();
        const isDisabled = typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDisabled === "function"
          ? globalThis.__capsurf_isElementDisabled(el) : Boolean(el.disabled);
        const isEditableControl = (t === "input" || t === "textarea") && !el.readOnly && !isDisabled;
        const rw = Boolean(inDesignMode || el.isContentEditable || isEditableControl);
        if (pseudo === ":read-write" && !rw) return false;
        if (pseudo === ":read-only" && rw) return false;
      }
      else if (pseudo === ":focus") {
        const doc = el.ownerDocument || (typeof document !== "undefined" ? document : null);
        const ae = doc && (doc.activeElement || doc._activeElement);
        if (!ae || (ae !== el && !(typeof ae._nid === "number" && typeof el._nid === "number" && ae._nid > 0 && ae._nid === el._nid))) return false;
      }
      else if (pseudo === ":hover") {
        const hn = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
        if (!el || hn <= 0) return false;
        let matchedHover = (el._nid === hn);
        if (!matchedHover && typeof globalThis.__capsurf_find_node_by_id === "function") {
          let cur = globalThis.__capsurf_find_node_by_id(hn);
          let g = 0;
          while (cur && g++ < 128) {
            if (cur === el || (typeof cur._nid === "number" && typeof el._nid === "number" && cur._nid > 0 && cur._nid === el._nid)) { matchedHover = true; break; }
            cur = cur.parentElement || (cur.parentNode && cur.parentNode.nodeType === 1 ? cur.parentNode : (cur.parentNode && cur.parentNode.host ? cur.parentNode.host : null));
          }
        }
        if (!matchedHover) return false;
      }
      else if (pseudo === ":host") {
        if (!scopeRoot || !scopeRoot.host) return false;
        const h = scopeRoot.host;
        const same = el === h || (typeof el._nid === "number" && typeof h._nid === "number" && el._nid > 0 && el._nid === h._nid);
        if (!same) return false;
      }
      else if (pseudo.startsWith(":host(") && pseudo.endsWith(")")) {
        if (!scopeRoot || !scopeRoot.host) return false;
        const h = scopeRoot.host;
        const same = el === h || (typeof el._nid === "number" && typeof h._nid === "number" && el._nid > 0 && el._nid === h._nid);
        if (!same) return false;
        const inner = pseudo.slice(6, -1).trim();
        if (!inner || !matchesCompoundSelector(el, inner, scopeRoot, nsMap)) return false;
      }
      else if (pseudo === ":scope") {
        const sr = scopeRoot || (typeof document !== "undefined" ? document.documentElement : null);
        if (!sr) return false;
        const same = el === sr || (typeof el._nid === "number" && typeof sr._nid === "number" && el._nid > 0 && el._nid === sr._nid);
        if (!same) return false;
      }
      else if (pseudo === ":root") {
        const pn = el.parentNode;
        if (!pn || pn.nodeType !== 9) return false;
      }
      else if (pseudo === ":has-slotted") {
        if (String(el.localName || el.tagName || "").toLowerCase() !== "slot") return false;
        if (typeof el.assignedNodes !== "function" || el.assignedNodes().length === 0) return false;
      }
      else if (pseudo.startsWith(":has-slotted(") && pseudo.endsWith(")")) {
        if (String(el.localName || el.tagName || "").toLowerCase() !== "slot") return false;
        if (typeof el.assignedNodes !== "function") return false;
        const inner = pseudo.slice(13, -1).trim();
        if (!inner) return false;
        const assigned = el.assignedNodes();
        let anyMatch = false;
        for (let ai = 0; ai < assigned.length; ai++) {
          const an = assigned[ai];
          if (an && an.nodeType === 1 && matchesComplexSelector(an, inner, an.getRootNode ? an.getRootNode() : scopeRoot, nsMap)) {
            anyMatch = true;
            break;
          }
        }
        if (!anyMatch) return false;
      }
      else if (pseudo === ":first-child") { if (el.previousElementSibling) return false; }
      else if (pseudo === ":last-child") { if (el.nextElementSibling) return false; }
      else if (pseudo === ":only-child") { if (el.previousElementSibling || el.nextElementSibling) return false; }
      else if (pseudo === ":first-of-type") { if (!matchesNthChild(el, "1", false, true, scopeRoot, nsMap)) return false; }
      else if (pseudo === ":last-of-type") { if (!matchesNthChild(el, "1", true, true, scopeRoot, nsMap)) return false; }
      else if (pseudo === ":only-of-type") { if (!matchesNthChild(el, "1", false, true, scopeRoot, nsMap) || !matchesNthChild(el, "1", true, true, scopeRoot, nsMap)) return false; }
      else if (pseudo === ":empty") { if (el.firstChild) return false; }
      else if (pseudo === ":defined") {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isElementDefined === "function") {
          if (!globalThis.__capsurf_isElementDefined(el)) return false;
        }
      }
      else if (pseudo.startsWith(":lang(") && pseudo.endsWith(")")) {
        const langArg = s.slice(start + 6, i - 1).trim();
        if (!langArg) return false;
        let elLang = null;
        let cur = el;
        while (cur && cur.nodeType === 1) {
          if (typeof cur.hasAttribute === "function") {
            if (cur.hasAttribute("lang")) {
              elLang = cur.getAttribute("lang");
              break;
            }
            if (cur.hasAttribute("xml:lang")) {
              elLang = cur.getAttribute("xml:lang");
              break;
            }
          }
          cur = cur.parentElement || (cur.parentNode && cur.parentNode.nodeType === 1 ? cur.parentNode : null);
        }
        if (elLang === null || elLang === undefined) return false;
        const normElLang = String(elLang).trim().toLowerCase();
        if (!normElLang) return false;
        const eSubtags = normElLang.split("-");
        const ranges = langArg.split(",");
        let matchedLang = false;
        for (let ri = 0; ri < ranges.length && !matchedLang; ri++) {
          let r = ranges[ri].trim();
          if ((r.startsWith('"') && r.endsWith('"')) || (r.startsWith("'") && r.endsWith("'"))) {
            r = r.slice(1, -1).trim();
          }
          r = r.toLowerCase();
          if (!r) continue;
          if (r === "*") {
            matchedLang = true;
            break;
          }
          if (r.indexOf("*") === -1) {
            if (normElLang === r || normElLang.startsWith(r + "-")) {
              matchedLang = true;
              break;
            }
          } else {
            const rSubtags = r.split("-");
            if (rSubtags[0] !== "*" && rSubtags[0] !== eSubtags[0]) continue;
            let rIdx = 1;
            let eIdx = 1;
            let ok = true;
            while (rIdx < rSubtags.length) {
              const rs = rSubtags[rIdx];
              if (rs === "*") { rIdx++; continue; }
              let found = false;
              while (eIdx < eSubtags.length) {
                if (eSubtags[eIdx] === rs) { eIdx++; found = true; break; }
                if (eSubtags[eIdx].length === 1) break;
                eIdx++;
              }
              if (!found) { ok = false; break; }
              rIdx++;
            }
            if (ok) { matchedLang = true; break; }
          }
        }
        if (!matchedLang) return false;
      }
      else if (pseudo.startsWith(":dir(") && pseudo.endsWith(")")) {
        const dVal = pseudo.slice(5, -1).trim().toLowerCase();
        if (dVal !== "ltr" && dVal !== "rtl") return false;
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getNodeDirectionality === "function") {
          if (globalThis.__capsurf_getNodeDirectionality(el) !== dVal) return false;
        } else {
          return false;
        }
      }
      else if (pseudo.startsWith(":state(") && pseudo.endsWith(")")) {
        const stName = pseudo.slice(7, -1).trim();
        if (!el._customStates || !el._customStates.has(stName)) return false;
      }
      else if (pseudo.startsWith(":nth-child(") && pseudo.endsWith(")")) {
        if (!matchesNthChild(el, pseudo.slice(11, -1), false, false, scopeRoot, nsMap)) return false;
      }
      else if (pseudo.startsWith(":nth-last-child(") && pseudo.endsWith(")")) {
        if (!matchesNthChild(el, pseudo.slice(16, -1), true, false, scopeRoot, nsMap)) return false;
      }
      else if (pseudo.startsWith(":nth-of-type(") && pseudo.endsWith(")")) {
        if (!matchesNthChild(el, pseudo.slice(13, -1), false, true, scopeRoot, nsMap)) return false;
      }
      else if (pseudo.startsWith(":nth-last-of-type(") && pseudo.endsWith(")")) {
        if (!matchesNthChild(el, pseudo.slice(18, -1), true, true, scopeRoot, nsMap)) return false;
      }
      else if (pseudo.startsWith(":is(") && pseudo.endsWith(")")) {
        if (!matchesElementSelector(el, s.slice(start + 4, i - 1), scopeRoot, true, nsMap)) return false;
      }
      else if (pseudo.startsWith(":where(") && pseudo.endsWith(")")) {
        if (!matchesElementSelector(el, s.slice(start + 7, i - 1), scopeRoot, true, nsMap)) return false;
      }
      else if (pseudo.startsWith(":matches(") && pseudo.endsWith(")")) {
        if (!matchesElementSelector(el, s.slice(start + 9, i - 1), scopeRoot, true, nsMap)) return false;
      }
      else if (pseudo.startsWith(":not(") && pseudo.endsWith(")")) {
        if (matchesElementSelector(el, s.slice(start + 5, i - 1), scopeRoot, true, nsMap)) return false;
      }
      else if (pseudo.startsWith(":has(") && pseudo.endsWith(")")) {
        const hasInner = s.slice(start + 5, i - 1);
        const hasItems = splitTopLevelSelectorList(hasInner);
        if (!hasItems || hasItems.length === 0) return false;
        let anyHas = false;
        for (let hi = 0; hi < hasItems.length && !anyHas; hi++) {
          const rawItem = hasItems[hi].trim();
          if (!rawItem) continue;
          let leadComb = " ", rest = rawItem;
          if (rawItem[0] === ">" || rawItem[0] === "+" || rawItem[0] === "~") {
            leadComb = rawItem[0];
            rest = rawItem.slice(1).trim();
          }
          const subParts = splitComplexSelector(rest);
          if (subParts.length === 0) continue;
          const hasScopeHead = (leadComb === " " && subParts[0] === ":scope");
          const relParts = ["__HAS_ANCHOR__", leadComb].concat(subParts);
          const matchScope = scopeRoot || el;
          const matchAnchor = el;
          const hasDescendantComb = subParts.includes(" ") || subParts.includes(">");
          if (leadComb === " " && subParts.length === 1 && /:scope\b/i.test(subParts[0])) {
            if (matchesComplexParts(el, subParts, matchScope, null, nsMap)) {
              anyHas = true;
              continue;
            }
          }
          if (hasScopeHead) {
            if (findInSubtree(el, (cand) => matchesComplexParts(cand, relParts, matchScope, matchAnchor, nsMap), true, true)) {
              anyHas = true;
            } else if (subParts.includes("+") || subParts.includes("~")) {
              for (let ns = el.nextElementSibling; ns && !anyHas; ns = ns.nextElementSibling) {
                if (matchesComplexParts(ns, relParts, matchScope, matchAnchor, nsMap) ||
                    findInSubtree(ns, (cand) => matchesComplexParts(cand, relParts, matchScope, matchAnchor, nsMap), true, true)) {
                  anyHas = true;
                  break;
                }
              }
            }
          } else if (leadComb === "+" || leadComb === "~") {
            for (let ns = el.nextElementSibling; ns && !anyHas; ns = ns.nextElementSibling) {
              if (matchesComplexParts(ns, relParts, matchScope, matchAnchor, nsMap)) { anyHas = true; break; }
              if (hasDescendantComb && findInSubtree(ns, (cand) => matchesComplexParts(cand, relParts, matchScope, matchAnchor, nsMap), true, true)) {
                anyHas = true;
                break;
              }
              if (leadComb === "+" && !hasDescendantComb && !subParts.includes("+") && !subParts.includes("~")) break;
            }
          } else {
            if (leadComb === ">" && !hasDescendantComb) {
              for (let c = el.firstElementChild; c; c = c.nextElementSibling) {
                if (matchesComplexParts(c, relParts, matchScope, matchAnchor, nsMap)) { anyHas = true; break; }
              }
              if (!anyHas && el.shadowRoot) {
                for (let c = el.shadowRoot.firstElementChild; c; c = c.nextElementSibling) {
                  if (matchesComplexParts(c, relParts, matchScope, matchAnchor, nsMap)) { anyHas = true; break; }
                }
              }
            } else {
              if (findInSubtree(el, (cand) => matchesComplexParts(cand, relParts, matchScope, matchAnchor, nsMap), true, true)) {
                anyHas = true;
              }
            }
          }
        }
        if (!anyHas) return false;
      }
      else return false;
    } else if (ch === "|") {
      hasExplicitNsOrType = true;
      i++;
      if ((el.namespaceURI || "") !== "") return false;
      if (i < len && s[i] === "*") {
        i++;
      } else if (i < len && !/[.#:\[\s|]/.test(s[i])) {
        const start = i;
        i = scanIdentWithEscapes(s, i);
        const tag = unescapeCssIdent(s.slice(start, i)).toLowerCase();
        const elTag = String(el.localName || el.tagName || "").toLowerCase();
        if (elTag !== tag) return false;
      } else {
        return false;
      }
    } else if (ch === "*") {
      hasExplicitNsOrType = true;
      i++;
      if (i < len && s[i] === "|") {
        i++;
        if (i < len && s[i] === "*") {
          i++;
        } else if (i < len && !/[.#:\[\s|]/.test(s[i])) {
          const start = i;
          i = scanIdentWithEscapes(s, i);
          const tag = unescapeCssIdent(s.slice(start, i)).toLowerCase();
          const elTag = String(el.localName || el.tagName || "").toLowerCase();
          if (elTag !== tag) return false;
        } else {
          return false;
        }
      } else {
        if (nsMap && nsMap.defaultNs !== null && (el.namespaceURI || "") !== nsMap.defaultNs) {
          return false;
        }
      }
    } else {
      hasExplicitNsOrType = true;
      const start = i;
      i = scanIdentWithEscapes(s, i);
      if (i < len && s[i] === "|") {
        const nsPrefix = unescapeCssIdent(s.slice(start, i));
        i++;
        if (!nsMap || !nsMap.prefixes || !nsMap.prefixes.has(nsPrefix)) return false;
        const expectedNs = nsMap.prefixes.get(nsPrefix);
        if ((el.namespaceURI || "") !== expectedNs) return false;
        if (i < len && s[i] === "*") {
          i++;
        } else if (i < len && !/[.#:\[\s|]/.test(s[i])) {
          const tStart = i;
          i = scanIdentWithEscapes(s, i);
          const tag = unescapeCssIdent(s.slice(tStart, i)).toLowerCase();
          const elTag = String(el.localName || el.tagName || "").toLowerCase();
          if (elTag !== tag) return false;
        } else {
          return false;
        }
      } else {
        if (nsMap && nsMap.defaultNs !== null && (el.namespaceURI || "") !== nsMap.defaultNs) {
          return false;
        }
        const tag = unescapeCssIdent(s.slice(start, i)).toLowerCase();
        const elTag = String(el.localName || el.tagName || "").toLowerCase();
        if (elTag !== tag) return false;
      }
    }
  }
  if (!hasExplicitNsOrType && nsMap && nsMap.defaultNs !== null) {
    if ((el.namespaceURI || "") !== nsMap.defaultNs) return false;
  }
  return true;
}

function consumeCssEscape(s, i) {
  if (s[i] !== "\\" || i + 1 >= s.length) return -1;
  const hm = /^[0-9a-fA-F]{1,6}[ \t\r\n\f]?/.exec(s.slice(i + 1));
  if (hm) return i + 1 + hm[0].length;
  if (s[i + 1] === "\n" || s[i + 1] === "\r" || s[i + 1] === "\f") return -1;
  return i + 2;
}

function unescapeCssIdent(raw) {
  if (!raw || raw.indexOf("\\") === -1) return raw;
  return raw.replace(/\\([0-9a-fA-F]{1,6})[ \t\r\n\f]?|\\(.)/g, function (_, hex, ch) {
    if (hex) {
      const cp = parseInt(hex, 16);
      if (cp === 0 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return "\uFFFD";
      return String.fromCodePoint(cp);
    }
    return ch;
  });
}

function scanIdentWithEscapes(s, i) {
  const len = s.length;
  while (i < len) {
    if (s[i] === "\\") {
      const nx = consumeCssEscape(s, i);
      if (nx > i) { i = nx; continue; }
    }
    if (/[.#:\[\s|]/.test(s[i])) break;
    i++;
  }
  return i;
}

function splitComplexSelector(sel) {
  // Split into alternating [compound, combinator, compound, ...]
  const parts = [];
  let i = 0;
  const len = sel.length;
  let buf = "";
  let inBracket = 0;
  let inParen = 0;
  let quote = "";
  while (i < len) {
    const ch = sel[i];
    if (quote) {
      buf += ch;
      if (ch === quote) quote = "";
      i++;
      continue;
    }
    if (ch === "\\") {
      const nx = consumeCssEscape(sel, i);
      if (nx > i) {
        buf += sel.slice(i, nx);
        i = nx;
        continue;
      }
    }
    if (ch === '"' || ch === "'") {
      quote = ch;
      buf += ch;
      i++;
      continue;
    }
    if (ch === "[") { inBracket++; buf += ch; i++; continue; }
    if (ch === "]") { if (inBracket > 0) inBracket--; buf += ch; i++; continue; }
    if (ch === "(") { inParen++; buf += ch; i++; continue; }
    if (ch === ")") { if (inParen > 0) inParen--; buf += ch; i++; continue; }
    if (inBracket === 0 && inParen === 0 && (ch === ">" || ch === "+" || ch === "~" || /\s/.test(ch))) {
      if (buf.trim()) parts.push(buf.trim());
      buf = "";
      let comb = " ";
      while (i < len && /\s/.test(sel[i])) i++;
      if (i < len && (sel[i] === ">" || sel[i] === "+" || sel[i] === "~")) {
        comb = sel[i];
        i++;
        while (i < len && /\s/.test(sel[i])) i++;
      }
      if (parts.length > 0 && i < len) {
        parts.push(comb);
      }
      continue;
    }
    buf += ch;
    i++;
  }
  if (buf.trim()) parts.push(buf.trim());
  return parts;
}

function matchesComplexParts(el, parts, scopeRoot, hasAnchorEl, nsMap) {
  if (!parts || parts.length === 0) return false;
  const matchComp = (node, comp) => {
    if (comp === "__HAS_ANCHOR__") {
      return Boolean(hasAnchorEl && (node === hasAnchorEl || (typeof node._nid === "number" && node._nid > 0 && node._nid === hasAnchorEl._nid)));
    }
    return matchesCompoundSelector(node, comp, scopeRoot, nsMap);
  };
  if (!matchComp(el, parts[parts.length - 1])) return false;
  if (parts.length === 1) return true;

  function getParentOrHost(n) {
    if (n.parentElement) return n.parentElement;
    const pn = n.parentNode;
    if (!pn) return null;
    if (pn.nodeType === 1) return pn;
    if (pn.nodeType === 11 && pn.host) return pn.host;
    return null;
  }
  function matchFrom(node, idx) {
    if (idx < 0) return true;
    const comb = parts[idx];
    const targetCompound = parts[idx - 1];
    if (comb === " ") {
      let anc = getParentOrHost(node);
      while (anc) {
        if (matchComp(anc, targetCompound) && matchFrom(anc, idx - 2)) {
          return true;
        }
        anc = getParentOrHost(anc);
      }
      return false;
    }
    if (comb === ">") {
      const p = getParentOrHost(node);
      if (!p) return false;
      return matchComp(p, targetCompound) && matchFrom(p, idx - 2);
    }
    if (comb === "+") {
      const prev = node.previousElementSibling;
      if (!prev) return false;
      return matchComp(prev, targetCompound) && matchFrom(prev, idx - 2);
    }
    if (comb === "~") {
      let prev = node.previousElementSibling;
      while (prev) {
        if (matchComp(prev, targetCompound) && matchFrom(prev, idx - 2)) {
          return true;
        }
        prev = prev.previousElementSibling;
      }
      return false;
    }
    return false;
  }

  return matchFrom(el, parts.length - 2);
}

function matchesComplexSelector(el, sel, scopeRoot, nsMap) {
  return matchesComplexParts(el, splitComplexSelector(sel), scopeRoot, null, nsMap);
}

function matchesNthChild(el, exprRaw, fromLast, ofType, scopeRoot, nsMap) {
  let anbRaw = String(exprRaw || "").trim();
  let ofSel = "";
  if (!ofType) {
    const ofM = /^([\s\S]*?)\s+of\s+([\s\S]+)$/i.exec(anbRaw);
    if (ofM) {
      anbRaw = ofM[1].trim();
      ofSel = ofM[2].trim();
    }
  }
  if (ofSel && !matchesElementSelector(el, ofSel, scopeRoot, true, nsMap)) return false;
  const p = el.parentNode;
  let idx = 0;
  let total = 0;
  if (!p || p.nodeType === 9) {
    idx = 1;
    total = 1;
  } else {
    const elTag = ofType ? String(el.localName || el.tagName || "").toLowerCase() : "";
    if (p.firstChild) {
      for (let ch = p.firstChild; ch; ch = ch.nextSibling) {
        if (ch.nodeType === 1) {
          if (ofType && String(ch.localName || ch.tagName || "").toLowerCase() !== elTag) continue;
          if (ofSel && !matchesElementSelector(ch, ofSel, scopeRoot, true)) continue;
          total++;
          if (ch === el || (typeof el._nid === "number" && el._nid > 0 && ch._nid === el._nid)) {
            idx = total;
          }
        }
      }
    } else {
      const kids = p._children || p.childNodes || [];
      for (let k = 0; k < kids.length; k++) {
        const ch = kids[k];
        if (ch && ch.nodeType === 1) {
          if (ofType && String(ch.localName || ch.tagName || "").toLowerCase() !== elTag) continue;
          if (ofSel && !matchesElementSelector(ch, ofSel, scopeRoot, true)) continue;
          total++;
          if (ch === el || (typeof el._nid === "number" && el._nid > 0 && ch._nid === el._nid)) {
            idx = total;
          }
        }
      }
    }
  }
  if (idx === 0) return false;
  const targetIdx = fromLast ? (total - idx + 1) : idx;
  const expr = anbRaw.toLowerCase().replace(/\s+/g, "");
  if (expr === "odd") return targetIdx % 2 === 1;
  if (expr === "even") return targetIdx % 2 === 0;
  if (/^[+-]?\d+$/.test(expr)) return targetIdx === parseInt(expr, 10);
  const m = expr.match(/^([+-]?\d*)n([+-]\d+)?$/);
  if (!m) return false;
  const aStr = m[1];
  const a = (aStr === "" || aStr === "+") ? 1 : (aStr === "-" ? -1 : parseInt(aStr, 10));
  const b = m[2] ? parseInt(m[2], 10) : 0;
  if (a === 0) return targetIdx === b;
  const diff = targetIdx - b;
  if (a > 0) return diff >= 0 && diff % a === 0;
  return diff <= 0 && diff % a === 0;
}

function splitSelectorList(sel) {
  const list = [];
  let buf = "";
  let inBracket = 0;
  let inParen = 0;
  let quote = "";
  for (let i = 0; i < sel.length; i++) {
    const ch = sel[i];
    if (quote) {
      buf += ch;
      if (ch === "\\" && i + 1 < sel.length) { buf += sel[++i]; continue; }
      if (ch === quote) quote = "";
      continue;
    }
    if (ch === '"' || ch === "'") { quote = ch; buf += ch; continue; }
    if (ch === "[") { inBracket++; buf += ch; continue; }
    if (ch === "]") { if (inBracket > 0) inBracket--; buf += ch; continue; }
    if (ch === "(") { inParen++; buf += ch; continue; }
    if (ch === ")") { if (inParen > 0) inParen--; buf += ch; continue; }
    if (ch === "," && inBracket === 0 && inParen === 0) {
      if (buf.trim()) list.push(buf.trim());
      buf = "";
      continue;
    }
    buf += ch;
  }
  if (buf.trim()) list.push(buf.trim());
  return list;
}

function matchesElementSelector(el, selector, scopeRoot, noNativeFallback, nsMap) {
  if (!el || el.nodeType !== 1 || !selector) return false;
  const s = selector.trim();
  if (s === "*") {
    if (nsMap && nsMap.defaultNs !== null) {
      return (el.namespaceURI || "") === nsMap.defaultNs;
    }
    return true;
  }

  // Handle comma-separated selector lists (respecting parens/brackets)
  const list = splitSelectorList(s);
  for (let i = 0; i < list.length; i++) {
    const item = list[i];
    if (item && matchesComplexSelector(el, item, scopeRoot, nsMap)) return true;
  }

  if (noNativeFallback) return false;

  // Fallback to el.matches only if element is connected to document (not inside ShadowRoot)
  const root = typeof el.getRootNode === "function" ? el.getRootNode() : null;
  if ((!root || !root.host) && el.isConnected && typeof el.matches === "function") {
    try {
      return el.matches(s);
    } catch (e) {}
  }

  return false;
}

function findInSubtree(root, predicate, single, pierceShadow) {
  const result = single ? null : [];
  function walk(node) {
    if (!node) return false;
    let kids = null;
    if (node._children && node._children.length > 0) {
      kids = node._children;
    } else if (node.nodeType === 9 && !node._isJsDocument && node.documentElement) {
      kids = [node.documentElement];
    } else if (node.firstChild) {
      kids = [];
      for (let c = node.firstChild; c; c = c.nextSibling) kids.push(c);
    } else if (node.childNodes && node.childNodes.length > 0) {
      kids = node.childNodes;
    }
    if (kids) {
      for (let i = 0; i < kids.length; i++) {
        const child = kids[i];
        if (!child) continue;
        if (child.nodeType === 1) { // ELEMENT_NODE
          if (predicate(child)) {
            if (single) return child;
            result.push(child);
          }
        }
        const found = walk(child);
        if (single && found) return found;
      }
    }
    if (pierceShadow && node.shadowRoot) {
      const srFound = walk(node.shadowRoot);
      if (single && srFound) return srFound;
    }
    return false;
  }
  const r = walk(root);
  return single ? (r || null) : result;
}

function hasTopLevelScope(sel) {
  if (!sel || sel.indexOf(":scope") === -1) return false;
  let i = 0;
  const len = sel.length;
  let inBracket = 0;
  let quote = "";
  while (i < len) {
    const ch = sel[i];
    if (quote) {
      if (ch === "\\" && i + 1 < len) { i += 2; continue; }
      if (ch === quote) quote = "";
      i++;
      continue;
    }
    if (ch === "\\" && i + 1 < len) { i += 2; continue; }
    if (ch === '"' || ch === "'") { quote = ch; i++; continue; }
    if (ch === "[") { inBracket++; i++; continue; }
    if (ch === "]") { if (inBracket > 0) inBracket--; i++; continue; }
    if (inBracket === 0) {
      if (sel.slice(i, i + 5).toLowerCase() === ":has(") {
        i += 5;
        let depth = 1;
        let hQuote = "";
        while (i < len && depth > 0) {
          const hc = sel[i];
          if (hQuote) {
            if (hc === "\\" && i + 1 < len) { i += 2; continue; }
            if (hc === hQuote) hQuote = "";
          } else {
            if (hc === "\\" && i + 1 < len) { i += 2; continue; }
            if (hc === '"' || hc === "'") hQuote = hc;
            else if (hc === "(") depth++;
            else if (hc === ")") depth--;
          }
          i++;
        }
        continue;
      }
      if (sel.slice(i, i + 6).toLowerCase() === ":scope") {
        const nextCh = i + 6 < len ? sel[i + 6] : "";
        if (!nextCh || !/[a-zA-Z0-9_-]|[^\x00-\x7f]/.test(nextCh)) return true;
      }
    }
    i++;
  }
  return false;
}

function hasTopLevelSiblingCombinator(sel) {
  if (!sel || (sel.indexOf("+") === -1 && sel.indexOf("~") === -1)) return false;
  let i = 0;
  const len = sel.length;
  let inBracket = 0;
  let quote = "";
  while (i < len) {
    const ch = sel[i];
    if (quote) {
      if (ch === "\\" && i + 1 < len) { i += 2; continue; }
      if (ch === quote) quote = "";
      i++;
      continue;
    }
    if (ch === "\\" && i + 1 < len) { i += 2; continue; }
    if (ch === '"' || ch === "'") { quote = ch; i++; continue; }
    if (ch === "[") { inBracket++; i++; continue; }
    if (ch === "]") { if (inBracket > 0) inBracket--; i++; continue; }
    if (inBracket === 0) {
      if (sel.slice(i, i + 5).toLowerCase() === ":has(") {
        i += 5;
        let depth = 1;
        let hQuote = "";
        while (i < len && depth > 0) {
          const hc = sel[i];
          if (hQuote) {
            if (hc === "\\" && i + 1 < len) { i += 2; continue; }
            if (hc === hQuote) hQuote = "";
          } else {
            if (hc === "\\" && i + 1 < len) { i += 2; continue; }
            if (hc === '"' || hc === "'") hQuote = hc;
            else if (hc === "(") depth++;
            else if (hc === ")") depth--;
          }
          i++;
        }
        continue;
      }
      if (ch === "+" || ch === "~") return true;
    }
    i++;
  }
  return false;
}

function findInScope(root, eff, predicate, single) {
  if (!root || root.nodeType !== 1 || !hasTopLevelScope(eff)) {
    return findInSubtree(root, predicate, single);
  }
  const result = single ? null : [];
  if (predicate(root)) {
    if (single) return root;
    result.push(root);
  }
  const sub = findInSubtree(root, predicate, single);
  if (single) {
    if (sub) return sub;
  } else {
    for (let i = 0; i < sub.length; i++) result.push(sub[i]);
  }
  if (hasTopLevelSiblingCombinator(eff)) {
    for (let sib = root.nextElementSibling; sib; sib = sib.nextElementSibling) {
      if (predicate(sib)) {
        if (single) return sib;
        result.push(sib);
      }
      const sibSub = findInSubtree(sib, predicate, single);
      if (single) {
        if (sibSub) return sibSub;
      } else {
        for (let j = 0; j < sibSub.length; j++) result.push(sibSub[j]);
      }
    }
  }
  return single ? null : result;
}

if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
  DocumentFragment.prototype.getElementById = function (id) {
    const targetId = String(id);
    if (!targetId) return null;
    const found = findInSubtree(this, function (el) {
      return el.id === targetId || (typeof el.getAttribute === "function" && el.getAttribute("id") === targetId);
    }, true);
    return found ? (typeof upgradeElement === "function" ? upgradeElement(found) : found) : null;
  };
  markNative(DocumentFragment.prototype.getElementById, "getElementById");

  DocumentFragment.prototype.querySelector = wrapQuerySelector(function (sel) {
    const self = this;
    const found = findInSubtree(this, function (el) {
      return matchesElementSelector(el, sel, self);
    }, true);
    return found ? (typeof upgradeElement === "function" ? upgradeElement(found) : found) : null;
  });
  markNative(DocumentFragment.prototype.querySelector, "querySelector");

  DocumentFragment.prototype.querySelectorAll = wrapQuerySelectorAll(function (sel) {
    const self = this;
    return findInSubtree(this, function (el) {
      return matchesElementSelector(el, sel, self);
    }, false) || [];
  });
  markNative(DocumentFragment.prototype.querySelectorAll, "querySelectorAll");
}
