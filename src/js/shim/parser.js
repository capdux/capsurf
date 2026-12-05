// src/js/shim/parser.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/parser.ts

const SUPPORTED_MIME_TYPES = new Set([
  "text/html",
  "text/xml",
  "application/xml",
  "application/xhtml+xml",
  "image/svg+xml",
]);

const HTML_VOID_TAGS = new Set([
  "area", "base", "br", "col", "embed", "frame", "hr", "img", "input",
  "link", "meta", "param", "source", "track", "wbr",
]);

function camelToDash(str) {
  return String(str).replace(/[A-Z]/g, function (m) {
    return "-" + m.toLowerCase();
  });
}

function dashToCamel(str) {
  return String(str).replace(/-([a-z])/g, function (_, c) {
    return c.toUpperCase();
  });
}

function leadingDoctype(source, html) {
  const m = /^<!doctype(?:\s+([^\s>]+))?([^>]*)>/i.exec(source);
  if (!m) return null;
  const rest = m[2] || "";
  const quoted = function (s) {
    return /^\s*("([^"]*)"|'([^']*)')/.exec(s);
  };
  let publicId = "";
  let systemId = "";
  const kw = /^\s*(public|system)/i.exec(rest);
  if (kw) {
    let after = rest.slice(kw[0].length);
    const first = quoted(after);
    if (first) {
      const value = first[2] !== undefined ? first[2] : (first[3] !== undefined ? first[3] : "");
      after = after.slice(first[0].length);
      if ((kw[1] || "").toLowerCase() === "public") {
        publicId = value;
        const second = quoted(after);
        if (second) {
          systemId = second[2] !== undefined ? second[2] : (second[3] !== undefined ? second[3] : "");
        }
      } else {
        systemId = value;
      }
    }
  }
  const name = m[1] || "";
  return {
    name: html ? name.toLowerCase() : name,
    publicId: publicId,
    systemId: systemId,
  };
}

function unescapeEntities(str) {
  return str.replace(/&([a-zA-Z0-9]+|#[0-9]+|#x[0-9a-fA-F]+);/g, function (match, ent) {
    if (ent === "amp") return "&";
    if (ent === "lt") return "<";
    if (ent === "gt") return ">";
    if (ent === "quot") return '"';
    if (ent === "apos") return "'";
    if (ent.startsWith("#x") || ent.startsWith("#X")) {
      const code = parseInt(ent.slice(2), 16);
      return !isNaN(code) ? String.fromCharCode(code) : match;
    }
    if (ent.startsWith("#")) {
      const code = parseInt(ent.slice(1), 10);
      return !isNaN(code) ? String.fromCharCode(code) : match;
    }
    return match;
  });
}

function matchesSimpleSelector(el, s) {
  if (!el || el.nodeType !== 1) return false;
  s = s.trim();
  if (s === "*") return true;

  let rest = s;
  const tagMatch = rest.match(/^[a-zA-Z0-9_-]+/);
  if (tagMatch) {
    const tag = tagMatch[0].toLowerCase();
    rest = rest.slice(tag.length);
    const elTag = (el.localName || el.tagName || "").toLowerCase();
    if (elTag !== tag) return false;
  }

  while (rest.length > 0) {
    if (rest.startsWith("#")) {
      const idMatch = rest.match(/^#([a-zA-Z0-9_-]+)/);
      if (!idMatch) return false;
      const id = idMatch[1];
      if (el.getAttribute("id") !== id && el.id !== id) return false;
      rest = rest.slice(idMatch[0].length);
    } else if (rest.startsWith(".")) {
      const clsMatch = rest.match(/^\.([a-zA-Z0-9_-]+)/);
      if (!clsMatch) return false;
      const cls = clsMatch[1];
      const clsAttr = el.getAttribute("class") || el.className || "";
      if (!clsAttr.split(/\s+/).includes(cls)) return false;
      rest = rest.slice(clsMatch[0].length);
    } else if (rest.startsWith("[")) {
      const attrMatch = rest.match(/^\[([a-zA-Z0-9_:-]+)(?:([*^$]?=)(?:"([^"]*)"|'([^']*)'|([^\]]+)))?\]/);
      if (!attrMatch) return false;
      const attrName = attrMatch[1];
      const op = attrMatch[2];
      const attrVal = attrMatch[3] !== undefined ? attrMatch[3] : (attrMatch[4] !== undefined ? attrMatch[4] : attrMatch[5]);
      if (!el.hasAttribute(attrName)) return false;
      if (op) {
        const actual = el.getAttribute(attrName) || "";
        if (op === "=" && actual !== attrVal) return false;
        if (op === "*=" && !actual.includes(attrVal)) return false;
        if (op === "^=" && !actual.startsWith(attrVal)) return false;
        if (op === "$=" && !actual.endsWith(attrVal)) return false;
      }
      rest = rest.slice(attrMatch[0].length);
    } else {
      break;
    }
  }

  return true;
}

function matchesSelector(el, sel) {
  if (!el || el.nodeType !== 1) return false;
  const s = sel.trim();
  if (s === "*") return true;

  if (s.includes(",")) {
    const parts = s.split(",");
    for (let i = 0; i < parts.length; i++) {
      if (matchesSelector(el, parts[i])) return true;
    }
    return false;
  }

  const tokens = s.replace(/\s*([>+~])\s*/g, " $1 ").trim().split(/\s+/);
  if (tokens.length > 1) {
    if (!matchesSimpleSelector(el, tokens[tokens.length - 1])) return false;
    let curr = el;
    let i = tokens.length - 2;
    while (i >= 0) {
      const tok = tokens[i];
      if (tok === ">") {
        i--;
        if (i < 0) return false;
        curr = curr.parentNode;
        if (!curr || curr.nodeType !== 1 || !matchesSimpleSelector(curr, tokens[i])) return false;
        i--;
      } else if (tok === "+") {
        i--;
        if (i < 0) return false;
        curr = curr.previousElementSibling;
        if (!curr || curr.nodeType !== 1 || !matchesSimpleSelector(curr, tokens[i])) return false;
        i--;
      } else if (tok === "~") {
        i--;
        if (i < 0) return false;
        let sib = curr.previousElementSibling;
        let matched = false;
        while (sib) {
          if (sib.nodeType === 1 && matchesSimpleSelector(sib, tokens[i])) {
            curr = sib;
            matched = true;
            break;
          }
          sib = sib.previousElementSibling;
        }
        if (!matched) return false;
        i--;
      } else {
        let anc = curr.parentNode;
        let matched = false;
        while (anc) {
          if (anc.nodeType === 1 && matchesSimpleSelector(anc, tok)) {
            curr = anc;
            matched = true;
            break;
          }
          anc = anc.parentNode;
        }
        if (!matched) return false;
        i--;
      }
    }
    return true;
  }

  return matchesSimpleSelector(el, s);
}

function ParsedText(data, ownerDoc) {
  this.nodeType = TEXT_NODE;
  this.nodeName = "#text";
  this.data = String(data !== undefined ? data : "");
  this.ownerDocument = ownerDoc || null;
  this.parentNode = null;
  registerParsedNode(this);
}
Object.defineProperty(ParsedText.prototype, "textContent", {
  get: function () { return this.data; },
  set: function (v) { this.data = String(v); },
  configurable: true,
});
Object.defineProperty(ParsedText.prototype, "nodeValue", {
  get: function () { return this.data; },
  set: function (v) { this.data = String(v); },
  configurable: true,
});
Object.defineProperty(ParsedText.prototype, "length", {
  get: function () { return this.data.length; },
  configurable: true,
});
Object.defineProperty(ParsedText.prototype, "parentElement", {
  get: function () { return (this.parentNode && this.parentNode.nodeType === ELEMENT_NODE) ? this.parentNode : null; },
  configurable: true,
});
Object.defineProperty(ParsedText.prototype, "tagName", {
  get: function () { return undefined; },
  configurable: true,
});
Object.defineProperty(ParsedText.prototype, "childNodes", {
  get: function () { return new NodeList([]); },
  configurable: true,
});

function ParsedComment(data, ownerDoc) {
  this.nodeType = COMMENT_NODE;
  this.nodeName = "#comment";
  this.data = String(data !== undefined ? data : "");
  this.ownerDocument = ownerDoc || null;
  this.parentNode = null;
  registerParsedNode(this);
}
Object.defineProperty(ParsedComment.prototype, "textContent", {
  get: function () { return this.data; },
  set: function (v) { this.data = String(v); },
  configurable: true,
});
Object.defineProperty(ParsedComment.prototype, "nodeValue", {
  get: function () { return this.data; },
  set: function (v) { this.data = String(v); },
  configurable: true,
});
Object.defineProperty(ParsedComment.prototype, "length", {
  get: function () { return this.data.length; },
  configurable: true,
});
Object.defineProperty(ParsedComment.prototype, "parentElement", {
  get: function () { return (this.parentNode && this.parentNode.nodeType === ELEMENT_NODE) ? this.parentNode : null; },
  configurable: true,
});
Object.defineProperty(ParsedComment.prototype, "childNodes", {
  get: function () { return new NodeList([]); },
  configurable: true,
});

function ParsedFragment(ownerDoc) {
  this.nodeType = DOCUMENT_FRAGMENT_NODE;
  this.nodeName = "#document-fragment";
  this.ownerDocument = ownerDoc || null;
  this.parentNode = null;
  this._children = [];
  registerParsedNode(this);
}
ParsedFragment.prototype.appendChild = function (child) {
  if (!child || typeof child !== "object") {
    throw new TypeError("Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.");
  }
  if (child.nodeType === DOCUMENT_FRAGMENT_NODE) {
    const kids = Array.from(child.childNodes || child._children || []);
    for (let i = 0; i < kids.length; i++) {
      this.appendChild(kids[i]);
    }
    if (child._children) child._children.length = 0;
    return child;
  }
  if (child.parentNode && typeof child.parentNode.removeChild === "function") {
    try { child.parentNode.removeChild(child); } catch (e) {}
  }
  child.parentNode = this;
  child.ownerDocument = this.ownerDocument || this;
  this._children.push(child);
  return child;
};
ParsedFragment.prototype.removeChild = function (child) {
  if (!child || child.parentNode !== this || this._children.indexOf(child) === -1) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("NotFoundError: Node was not found", "NotFoundError");
    }
    const err = new Error("NotFoundError: Node was not found");
    err.name = "NotFoundError";
    throw err;
  }
  const idx = this._children.indexOf(child);
  if (idx >= 0) this._children.splice(idx, 1);
  child.parentNode = null;
  return child;
};
ParsedFragment.prototype.replaceChild = function (newChild, oldChild) {
  this.insertBefore(newChild, oldChild);
  return this.removeChild(oldChild);
};
Object.defineProperty(ParsedFragment.prototype, "childNodes", {
  get: function () {
    return new NodeList(this._children);
  },
  configurable: true,
});
Object.defineProperty(ParsedFragment.prototype, "children", {
  get: function () {
    return this._children.filter(function (n) { return n.nodeType === ELEMENT_NODE; });
  },
  configurable: true,
});
Object.defineProperty(ParsedFragment.prototype, "firstChild", {
  get: function () {
    return this._children.length > 0 ? this._children[0] : null;
  },
  configurable: true,
});
Object.defineProperty(ParsedFragment.prototype, "lastChild", {
  get: function () {
    return this._children.length > 0 ? this._children[this._children.length - 1] : null;
  },
  configurable: true,
});

function ParsedElement(tagName, ownerDoc, namespaceURI) {
  const defineOwn = function (obj, key, val) {
    Object.defineProperty(obj, key, {
      value: val,
      writable: true,
      configurable: true,
      enumerable: true,
    });
  };
  defineOwn(this, "nodeType", ELEMENT_NODE);
  const isHtml = !ownerDoc || ownerDoc.contentType === "text/html";
  const rawName = String(tagName);
  const colonIdx = rawName.indexOf(":");
  if (isHtml) {
    const loc = rawName.toLowerCase();
    defineOwn(this, "localName", loc);
    defineOwn(this, "prefix", null);
    this._qname = loc;
    defineOwn(this, "namespaceURI", namespaceURI !== undefined ? namespaceURI : "http://www.w3.org/1999/xhtml");
  } else {
    if (colonIdx !== -1) {
      defineOwn(this, "prefix", rawName.slice(0, colonIdx));
      defineOwn(this, "localName", rawName.slice(colonIdx + 1));
    } else {
      defineOwn(this, "prefix", null);
      defineOwn(this, "localName", rawName);
    }
    this._qname = rawName;
    defineOwn(this, "namespaceURI", namespaceURI !== undefined ? (namespaceURI || null) : null);
  }
  defineOwn(this, "ownerDocument", ownerDoc || null);
  defineOwn(this, "parentNode", null);
  this._attrs = new Map();
  this._attrCases = new Map();
  this._nsAttrs = new Map();
  this._children = [];
  registerParsedNode(this);
}

Object.defineProperty(ParsedElement.prototype, "tagName", {
  get: function () {
    const qname = this._qname !== undefined ? String(this._qname) : (this.prefix ? (this.prefix + ":" + this.localName) : (this.localName || ""));
    const isHtml = !this.ownerDocument || (this.ownerDocument._isHtml !== undefined ? Boolean(this.ownerDocument._isHtml) : (!this.ownerDocument.contentType || this.ownerDocument.contentType === "text/html"));
    if (isHtml && this.namespaceURI === "http://www.w3.org/1999/xhtml") {
      return qname.replace(/[a-z]/g, function (c) { return String.fromCharCode(c.charCodeAt(0) - 32); });
    }
    return qname;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "nodeName", {
  get: function () {
    return this.tagName;
  },
  configurable: true,
});

ParsedElement.prototype.getAttribute = function (name) {
  const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
  const k = isHtml ? String(name).toLowerCase() : String(name);
  if (this._attrs.has(k)) return this._attrs.get(k);
  if (!isHtml) {
    const kl = k.toLowerCase();
    if (this._attrs.has(kl)) return this._attrs.get(kl);
  }
  return null;
};

ParsedElement.prototype.setAttribute = function (name, value) {
  const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
  const rawName = String(name);
  const k = isHtml ? rawName.replace(/[A-Z]/g, (c) => String.fromCharCode(c.charCodeAt(0) + 32)) : rawName;
  const val = String(value);
  this._attrs.set(k, val);
  if (!this._attrCases.has(k)) {
    this._attrCases.set(k, rawName);
  }
};

ParsedElement.prototype.hasAttribute = function (name) {
  const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
  const k = isHtml ? String(name).toLowerCase() : String(name);
  if (this._attrs.has(k)) return true;
  if (!isHtml) return this._attrs.has(k.toLowerCase());
  return false;
};

ParsedElement.prototype.removeAttribute = function (name) {
  const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
  const k = isHtml ? String(name).toLowerCase() : String(name);
  this._attrs.delete(k);
  this._attrCases.delete(k);
};

ParsedElement.prototype.setAttributeNS = function (ns, qname, value) {
  const normNs = (ns === "" || ns === null || ns === undefined) ? "" : String(ns);
  const rawName = String(qname);
  const colonIdx = rawName.indexOf(":");
  const local = colonIdx !== -1 ? rawName.slice(colonIdx + 1) : rawName;
  const val = String(value);
  if (!this._nsAttrs) this._nsAttrs = new Map();
  this._nsAttrs.set(normNs + "\0" + local, { ns: normNs || null, qname: rawName, localName: local, value: val });
  this._attrs.set(rawName, val);
  if (!this._attrCases.has(rawName)) this._attrCases.set(rawName, rawName);
};

ParsedElement.prototype.getAttributeNS = function (ns, localName) {
  const normNs = (ns === "" || ns === null || ns === undefined) ? "" : String(ns);
  const key = normNs + "\0" + String(localName);
  if (this._nsAttrs && this._nsAttrs.has(key)) {
    return this._nsAttrs.get(key).value;
  }
  if (normNs === "") {
    return this.getAttribute(localName);
  }
  return null;
};

ParsedElement.prototype.hasAttributeNS = function (ns, localName) {
  const normNs = (ns === "" || ns === null || ns === undefined) ? "" : String(ns);
  const key = normNs + "\0" + String(localName);
  if (this._nsAttrs && this._nsAttrs.has(key)) return true;
  if (normNs === "") return this.hasAttribute(localName);
  return false;
};

ParsedElement.prototype.removeAttributeNS = function (ns, localName) {
  const normNs = (ns === "" || ns === null || ns === undefined) ? "" : String(ns);
  const key = normNs + "\0" + String(localName);
  if (this._nsAttrs && this._nsAttrs.has(key)) {
    const entry = this._nsAttrs.get(key);
    this._nsAttrs.delete(key);
    this._attrs.delete(entry.qname);
    this._attrCases.delete(entry.qname);
  }
};

ParsedElement.prototype.lookupNamespaceURI = function (prefix) {
  const p = (prefix === undefined || prefix === null) ? "" : String(prefix);
  let cur = this;
  while (cur && cur.nodeType === ELEMENT_NODE) {
    if (p === "") {
      if (cur.hasAttribute && cur.hasAttribute("xmlns")) {
        const v = cur.getAttribute("xmlns");
        return v === "" ? null : v;
      }
      if (cur.namespaceURI && !cur.prefix) return cur.namespaceURI;
    } else {
      const attrName = "xmlns:" + p;
      if (cur.hasAttribute && cur.hasAttribute(attrName)) {
        const v = cur.getAttribute(attrName);
        return v === "" ? null : v;
      }
      if (cur.namespaceURI && cur.prefix === p) return cur.namespaceURI;
    }
    cur = cur.parentNode;
  }
  return null;
};

ParsedElement.prototype.getAttributeNames = function () {
  return Array.from(this._attrCases.values());
};

Object.defineProperty(ParsedElement.prototype, "attributes", {
  get: function () {
    const items = [];
    const byName = new Map();
    const map = {};
    if (this._attrs instanceof Map) {
      const self = this;
      this._attrs.forEach((val, key) => {
        const name = (this._attrCases && this._attrCases.get(key)) || key;
        let nsUri = null;
        let prefix = null;
        let localName = name;
        if (this._nsAttrs instanceof Map) {
          this._nsAttrs.forEach((entry) => {
            if (entry && entry.qname === name) {
              nsUri = entry.ns || null;
              localName = entry.localName || name;
              const cIdx = name.indexOf(":");
              prefix = cIdx !== -1 ? name.slice(0, cIdx) : null;
            }
          });
        }
        let attr;
        if (typeof Attr === "function") {
          attr = new Attr(name, val, self);
          attr._ownerDocument = self.ownerDocument || null;
          if (nsUri !== null) attr._namespaceURI = nsUri;
          if (prefix !== null) attr._prefix = prefix;
          if (localName !== name) attr._localName = localName;
        } else {
          attr = {
            name: name,
            value: val,
            nodeName: name,
            nodeValue: val,
            namespaceURI: nsUri,
            prefix: prefix,
            localName: localName,
            specified: true,
            ownerElement: self,
            ownerDocument: self.ownerDocument || null,
          };
        }
        map[items.length] = attr;
        items.push(attr);
        byName.set(String(key).toLowerCase(), attr);
      });
    }
    Object.defineProperties(map, {
      length: { value: items.length, enumerable: false, configurable: true },
      item: {
        value: function (i) {
          const idx = Number(i);
          return Number.isInteger(idx) && idx >= 0 && idx < items.length ? items[idx] : null;
        },
        enumerable: false,
        configurable: true,
      },
      getNamedItem: {
        value: function (name) {
          return byName.get(String(name).toLowerCase()) || null;
        },
        enumerable: false,
        configurable: true,
      },
      [Symbol.iterator]: {
        value: function () {
          return items[Symbol.iterator]();
        },
        enumerable: false,
        configurable: true,
      },
    });
    return map;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "nodeValue", {
  get: function () { return null; },
  set: function () {},
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "id", {
  get: function () { return this.getAttribute("id") || ""; },
  set: function (v) { this.setAttribute("id", v); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "className", {
  get: function () { return this.getAttribute("class") || ""; },
  set: function (v) { this.setAttribute("class", v); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "classList", {
  get: function () {
    const cls = this.className;
    const tokens = cls.split(/\s+/).filter(Boolean);
    const self = this;
    tokens.contains = function (t) { return tokens.indexOf(t) >= 0; };
    tokens.add = function (t) {
      if (!tokens.contains(t)) {
        tokens.push(t);
        self.className = tokens.join(" ");
      }
    };
    tokens.remove = function (t) {
      const i = tokens.indexOf(t);
      if (i >= 0) {
        tokens.splice(i, 1);
        self.className = tokens.join(" ");
      }
    };
    return tokens;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "dataset", {
  get: function () {
    const el = this;
    return new Proxy(Object.create(null), {
      get: function (target, prop) {
        if (typeof prop !== "string") return undefined;
        const attrName = "data-" + camelToDash(prop);
        return el.hasAttribute(attrName) ? el.getAttribute(attrName) : undefined;
      },
      set: function (target, prop, value) {
        if (typeof prop !== "string") return true;
        const attrName = "data-" + camelToDash(prop);
        el.setAttribute(attrName, String(value));
        return true;
      },
      has: function (target, prop) {
        if (typeof prop !== "string") return false;
        const attrName = "data-" + camelToDash(prop);
        return el.hasAttribute(attrName);
      },
      deleteProperty: function (target, prop) {
        if (typeof prop !== "string") return true;
        const attrName = "data-" + camelToDash(prop);
        el.removeAttribute(attrName);
        return true;
      },
      ownKeys: function () {
        const keys = [];
        const names = el.getAttributeNames ? el.getAttributeNames() : [];
        for (let i = 0; i < names.length; i++) {
          if (names[i].startsWith("data-")) {
            keys.push(dashToCamel(names[i].slice(5)));
          }
        }
        return keys;
      },
      getOwnPropertyDescriptor: function (target, prop) {
        if (typeof prop === "string") {
          const attrName = "data-" + camelToDash(prop);
          if (el.hasAttribute(attrName)) {
            return {
              value: el.getAttribute(attrName),
              writable: true,
              enumerable: true,
              configurable: true,
            };
          }
        }
        return undefined;
      },
    });
  },
  configurable: true,
});

function collectParsedText(node) {
  if (node.nodeType === TEXT_NODE) return node.data || "";
  if (node.nodeType === ELEMENT_NODE || node.nodeType === DOCUMENT_FRAGMENT_NODE || node.nodeType === DOCUMENT_NODE) {
    let res = "";
    const kids = node._children || [];
    for (let i = 0; i < kids.length; i++) {
      res += collectParsedText(kids[i]);
    }
    return res;
  }
  return "";
}

Object.defineProperty(ParsedElement.prototype, "textContent", {
  get: function () {
    return collectParsedText(this);
  },
  set: function (v) {
    this._children = [];
    const val = String(v);
    if (val.length > 0) {
      const t = this.ownerDocument ? this.ownerDocument.createTextNode(val) : new ParsedText(val, null);
      t.parentNode = this;
      this._children.push(t);
    }
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "innerText", {
  get: function () {
    return collectParsedText(this);
  },
  set: function (v) {
    this.textContent = v;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "childNodes", {
  get: function () {
    return new NodeList(this._children);
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "children", {
  get: function () {
    return this._children.filter(function (n) { return n.nodeType === ELEMENT_NODE; });
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "firstChild", {
  get: function () {
    return this._children.length > 0 ? this._children[0] : null;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "lastChild", {
  get: function () {
    return this._children.length > 0 ? this._children[this._children.length - 1] : null;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "previousSibling", {
  get: function () {
    if (!this.parentNode || !this.parentNode._children) return null;
    const idx = this.parentNode._children.indexOf(this);
    return idx > 0 ? this.parentNode._children[idx - 1] : null;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "nextSibling", {
  get: function () {
    if (!this.parentNode || !this.parentNode._children) return null;
    const idx = this.parentNode._children.indexOf(this);
    return (idx >= 0 && idx < this.parentNode._children.length - 1) ? this.parentNode._children[idx + 1] : null;
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "parentElement", {
  get: function () {
    return (this.parentNode && this.parentNode.nodeType === ELEMENT_NODE) ? this.parentNode : null;
  },
  configurable: true,
});

function adoptParsedSubtree(node, oldDoc, newDoc) {
  if (!node || typeof node !== "object") return;
  try {
    node.ownerDocument = newDoc;
  } catch (e) {}
  if (node.nodeType === 11 && node.host) {
    const effOld = (oldDoc && oldDoc._hostDoc) ? oldDoc._hostDoc : oldDoc;
    const effNew = (newDoc && newDoc._hostDoc) ? newDoc._hostDoc : newDoc;
    if (effOld && effNew && effOld !== effNew && Array.isArray(node.adoptedStyleSheets)) {
      node.adoptedStyleSheets.length = 0;
    }
  }
  if (node._shadowRoot) {
    adoptParsedSubtree(node._shadowRoot, oldDoc, newDoc);
  }
  const kids = node.childNodes || node._children;
  if (kids && kids.length) {
    for (let i = 0; i < kids.length; i++) {
      adoptParsedSubtree(kids[i], oldDoc, newDoc);
    }
  }
}

ParsedElement.prototype.appendChild = function (child) {
  if (!child || typeof child !== "object") {
    throw new TypeError("Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.");
  }
  const cType = child.nodeType;
  if (cType !== 1 && cType !== 3 && cType !== 4 && cType !== 7 && cType !== 8 && cType !== 11) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("Failed to execute 'appendChild' on 'Node': Nodes of this type cannot be inserted.", "HierarchyRequestError");
    }
    throw new Error("HierarchyRequestError");
  }
  let anc = this;
  while (anc) {
    if (anc === child) {
      if (typeof DOMException !== "undefined") {
        throw new DOMException("Failed to execute 'appendChild' on 'Node': The new child element contains the parent.", "HierarchyRequestError");
      }
      throw new Error("HierarchyRequestError");
    }
    anc = anc.parentNode;
  }
  if (child.nodeType === DOCUMENT_FRAGMENT_NODE) {
    const kids = Array.from(child.childNodes || child._children || []);
    for (let i = 0; i < kids.length; i++) {
      this.appendChild(kids[i]);
    }
    if (child._children) child._children.length = 0;
    return child;
  }
  if (child.parentNode && typeof child.parentNode.removeChild === "function") {
    try { child.parentNode.removeChild(child); } catch (e) {}
  }
  const oldDoc = child.ownerDocument || null;
  const newDoc = this.ownerDocument || this;
  child.parentNode = this;
  if (child.parentNode !== this) {
    try { Object.defineProperty(child, "parentNode", { value: this, writable: true, configurable: true }); } catch (_ep) {}
  }
  if (oldDoc !== newDoc) {
    adoptParsedSubtree(child, oldDoc, newDoc);
  } else {
    child.ownerDocument = newDoc;
  }
  if (child.ownerDocument !== newDoc) {
    try { Object.defineProperty(child, "ownerDocument", { value: newDoc, writable: true, configurable: true }); } catch (_eo) {}
  }
  this._children.push(child);
  return child;
};

ParsedElement.prototype.removeChild = function (child) {
  if (!child || child.parentNode !== this || this._children.indexOf(child) === -1) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("NotFoundError: Node was not found", "NotFoundError");
    }
    const err = new Error("NotFoundError: Node was not found");
    err.name = "NotFoundError";
    throw err;
  }
  const idx = this._children.indexOf(child);
  if (idx >= 0) this._children.splice(idx, 1);
  child.parentNode = null;
  return child;
};
ParsedElement.prototype.remove = function () {
  if (this.parentNode && typeof this.parentNode.removeChild === "function") {
    this.parentNode.removeChild(this);
  }
};
ParsedElement.prototype.replaceChild = function (newChild, oldChild) {
  this.insertBefore(newChild, oldChild);
  return this.removeChild(oldChild);
};

ParsedElement.prototype.insertBefore = function (newChild, refChild) {
  if (!newChild || typeof newChild !== "object") {
    throw new TypeError("Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
  }
  if (refChild == null) {
    return this.appendChild(newChild);
  }
  const idx = this._children.indexOf(refChild);
  if (idx === -1) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("NotFoundError: Node was not found", "NotFoundError");
    }
    const err = new Error("NotFoundError: Node was not found");
    err.name = "NotFoundError";
    throw err;
  }
  if (newChild.nodeType === DOCUMENT_FRAGMENT_NODE) {
    const kids = Array.from(newChild.childNodes || newChild._children || []);
    for (let i = 0; i < kids.length; i++) {
      this.insertBefore(kids[i], refChild);
    }
    if (newChild._children) newChild._children.length = 0;
    return newChild;
  }
  if (newChild.parentNode && typeof newChild.parentNode.removeChild === "function") {
    try { newChild.parentNode.removeChild(newChild); } catch (e) {}
  }
  const oldDoc = newChild.ownerDocument || null;
  const newDoc = this.ownerDocument || this;
  newChild.parentNode = this;
  if (oldDoc !== newDoc) {
    adoptParsedSubtree(newChild, oldDoc, newDoc);
  } else {
    newChild.ownerDocument = newDoc;
  }
  const curIdx = this._children.indexOf(refChild);
  this._children.splice(curIdx >= 0 ? curIdx : this._children.length, 0, newChild);
  return newChild;
};

ParsedElement.prototype.querySelector = function (sel) {
  if (arguments.length === 0) throw new TypeError("querySelector: 1 argument required");
  if (typeof validateSelector === "function") sel = validateSelector(sel);
  const eff = typeof stripPseudoElementSelectors === "function" ? stripPseudoElementSelectors(String(sel)) : String(sel);
  if (!eff) return null;
  const useMatcher = typeof matchesElementSelector === "function";
  const root = useMatcher ? (typeof this.getRootNode === "function" ? this.getRootNode() : (this.ownerDocument || null)) : null;
  const scopeEl = root ? (root.nodeType === 9 ? root.documentElement : root) : null;
  function walk(node) {
    const kids = node._children || node.childNodes || [];
    for (let i = 0; i < kids.length; i++) {
      const k = kids[i];
      if (k.nodeType === ELEMENT_NODE) {
        if (useMatcher ? matchesElementSelector(k, eff, scopeEl, true) : matchesSelector(k, eff)) return k;
        const found = walk(k);
        if (found) return found;
      }
    }
    return null;
  }
  return walk(this);
};

ParsedElement.prototype.querySelectorAll = function (sel) {
  if (arguments.length === 0) throw new TypeError("querySelectorAll: 1 argument required");
  if (typeof validateSelector === "function") sel = validateSelector(sel);
  const eff = typeof stripPseudoElementSelectors === "function" ? stripPseudoElementSelectors(String(sel)) : String(sel);
  if (!eff) return new NodeList([]);
  const useMatcher = typeof matchesElementSelector === "function";
  const root = useMatcher ? (typeof this.getRootNode === "function" ? this.getRootNode() : (this.ownerDocument || null)) : null;
  const scopeEl = root ? (root.nodeType === 9 ? root.documentElement : root) : null;
  const results = [];
  function walk(node) {
    const kids = node._children || node.childNodes || [];
    for (let i = 0; i < kids.length; i++) {
      const k = kids[i];
      if (k.nodeType === ELEMENT_NODE) {
        if (useMatcher ? matchesElementSelector(k, eff, scopeEl, true) : matchesSelector(k, eff)) results.push(k);
        walk(k);
      }
    }
  }
  walk(this);
  return new NodeList(results);
};

ParsedElement.prototype.getElementById = function (id) {
  return this.querySelector("#" + id);
};

ParsedElement.prototype.getElementsByTagName = function (tag) {
  const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
  if (isHtml) return this.querySelectorAll(tag);
  const q = String(tag);
  const results = [];
  function walk(node) {
    const cs = node._children || [];
    for (let i = 0; i < cs.length; i++) {
      const c = cs[i];
      if (c.nodeType === ELEMENT_NODE) {
        if (q === "*" || c.tagName === q) results.push(c);
        walk(c);
      }
    }
  }
  walk(this);
  return new NodeList(results);
};

ParsedElement.prototype.getElementsByTagNameNS = function (ns, localName) {
  const targetNs = (ns === "" || ns === null || ns === undefined) ? null : String(ns);
  const targetLocal = String(localName);
  const results = [];
  function walk(node) {
    const cs = node._children || [];
    for (let i = 0; i < cs.length; i++) {
      const c = cs[i];
      if (c.nodeType === ELEMENT_NODE) {
        const cNs = c.namespaceURI || null;
        if ((ns === "*" || cNs === targetNs) && (targetLocal === "*" || c.localName === targetLocal)) {
          results.push(c);
        }
        walk(c);
      }
    }
  }
  walk(this);
  return new NodeList(results);
};

ParsedElement.prototype.getElementsByClassName = function (cls) {
  return this.querySelectorAll("." + cls);
};

function serializeHtmlNode(node) {
  if (!node || typeof node !== "object") return "";
  const nt = node.nodeType;
  if (nt === 3 || nt === 4) {
    return String(node.data !== undefined ? node.data : (node.textContent || ""))
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/\u00A0/g, "&nbsp;");
  }
  if (nt === 8) return "<!--" + String(node.data !== undefined ? node.data : (node.textContent || "")) + "-->";
  if (nt === 10) return serializeXmlDoctype(node);
  if (nt === 11) {
    const cs = node.childNodes || node._children || [];
    let out = "";
    for (let i = 0; i < cs.length; i++) out += serializeHtmlNode(cs[i]);
    return out;
  }
  if (nt === 1) {
    const tag = String(node.localName || node.tagName || "div").toLowerCase();
    let attrsStr = "";
    if (node._attrs instanceof Map) {
      node._attrs.forEach((val, key) => {
        const origName = (node._attrCases && node._attrCases.get(key)) || key;
        const v = String(val)
          .replace(/&/g, "&amp;")
          .replace(/"/g, "&quot;")
          .replace(/\u00A0/g, "&nbsp;");
        attrsStr += " " + origName + '="' + v + '"';
      });
    } else if (node.attributes) {
      const attrs = node.attributes;
      for (let i = 0; i < attrs.length; i++) {
        const a = attrs[i];
        if (!a) continue;
        const v = String(a.value || "")
          .replace(/&/g, "&amp;")
          .replace(/"/g, "&quot;")
          .replace(/\u00A0/g, "&nbsp;");
        attrsStr += " " + a.name + '="' + v + '"';
      }
    }
    if (HTML_VOID_TAGS.has(tag)) {
      return "<" + tag + attrsStr + ">";
    }
    const rawText = tag === "script" || tag === "style" || tag === "xmp" || tag === "iframe" ||
      tag === "noembed" || tag === "noframes" || tag === "plaintext" || tag === "noscript";
    const cs = (tag === "template" && node.content && (!node._children || node._children.length === 0))
      ? (node.content.childNodes || node.content._children || [])
      : (node.childNodes || node._children || []);
    let inner = "";
    for (let i = 0; i < cs.length; i++) {
      const c = cs[i];
      if (rawText && c && c.nodeType === 3) {
        inner += String(c.data !== undefined ? c.data : (c.textContent || ""));
      } else {
        inner += serializeHtmlNode(c);
      }
    }
    return "<" + tag + attrsStr + ">" + inner + "</" + tag + ">";
  }
  return "";
}

Object.defineProperty(ParsedElement.prototype, "outerHTML", {
  get: function () {
    const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
    return isHtml ? serializeHtmlNode(this) : serializeXmlNode(this, true);
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "innerHTML", {
  get: function () {
    const isHtml = !this.ownerDocument || this.ownerDocument.contentType === "text/html";
    const kids = this._children || [];
    let out = "";
    for (let i = 0; i < kids.length; i++) {
      out += isHtml ? serializeHtmlNode(kids[i]) : serializeXmlNode(kids[i]);
    }
    return out;
  },
  set: function (val) {
    this._children = [];
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
    }
    const str = String(val);
    if (!str) return;
    const parsed = parseDocument(str, "text/html");
    const headNodes = (parsed.head && parsed.head._children) ? parsed.head._children : [];
    const bodyNodes = (parsed.body && parsed.body._children) ? parsed.body._children : [];
    const rawNodes = (headNodes.length > 0 || bodyNodes.length > 0)
      ? headNodes.concat(bodyNodes)
      : (parsed._children || []);
    const nodes = rawNodes.slice();
    const targetDoc = this.ownerDocument || null;
    function setOwnerDoc(node, doc) {
      if (!node || typeof node !== "object") return;
      node.ownerDocument = doc;
      const cs = node._children;
      if (cs && cs.length) {
        for (let i = 0; i < cs.length; i++) setOwnerDoc(cs[i], doc);
      }
    }
    for (let i = 0; i < nodes.length; i++) {
      const n = nodes[i];
      this.appendChild(n);
      if (targetDoc) setOwnerDoc(n, targetDoc);
    }
  },
  configurable: true,
});

ParsedElement.prototype.getAttributeNode = function (name) {
  return this.attributes.getNamedItem(name);
};

ParsedElement.prototype.lookupNamespaceURI = function (prefix) {
  const p = (prefix === "" || prefix === undefined || prefix === null) ? null : String(prefix);
  if (p === "xml") return "http://www.w3.org/XML/1998/namespace";
  if (p === "xmlns") return "http://www.w3.org/2000/xmlns/";
  let n = this;
  while (n && n.nodeType === ELEMENT_NODE) {
    if (p === null) {
      if (n.hasAttribute("xmlns")) return n.getAttribute("xmlns") || null;
    } else {
      if (n.hasAttribute("xmlns:" + p)) return n.getAttribute("xmlns:" + p) || null;
      const attrs = n.attributes;
      if (attrs) {
        for (let i = 0; i < attrs.length; i++) {
          const a = attrs[i];
          if (a && a.prefix === "xmlns" && a.localName === p) {
            return a.value || null;
          }
        }
      }
    }
    n = n.parentElement || n.parentNode;
  }
  return null;
};

ParsedElement.prototype.addEventListener = function (type, listener, options) {
  if (typeof EventTarget === "function" && EventTarget.prototype.addEventListener) {
    return EventTarget.prototype.addEventListener.call(this, type, listener, options);
  }
};
ParsedElement.prototype.removeEventListener = function (type, listener, options) {
  if (typeof EventTarget === "function" && EventTarget.prototype.removeEventListener) {
    return EventTarget.prototype.removeEventListener.call(this, type, listener, options);
  }
};
ParsedElement.prototype.dispatchEvent = function (event) {
  if (typeof EventTarget === "function" && EventTarget.prototype.dispatchEvent) {
    return EventTarget.prototype.dispatchEvent.call(this, event);
  }
  return true;
};
ParsedElement.prototype.attachInternals = function () {
  if (typeof HTMLElement !== "undefined" && HTMLElement.prototype && typeof HTMLElement.prototype.attachInternals === "function") {
    return HTMLElement.prototype.attachInternals.call(this);
  }
  throw new DOMException("Failed to execute 'attachInternals' on 'HTMLElement': The target element is not a custom element.", "NotSupportedError");
};

Object.defineProperty(ParsedElement.prototype, "isConnected", {
  get: function () {
    let curr = this;
    while (curr) {
      if (curr.nodeType === DOCUMENT_NODE) return true;
      if (curr.nodeType === DOCUMENT_FRAGMENT_NODE && curr.host) {
        curr = curr.host;
        continue;
      }
      curr = curr.parentNode || curr.parentElement;
    }
    return false;
  },
  configurable: true,
});

ParsedElement.prototype.getBoundingClientRect = function () {
  if (typeof Element !== "undefined" && Element.prototype && typeof Element.prototype.getBoundingClientRect === "function") {
    return Element.prototype.getBoundingClientRect.call(this);
  }
  return { x: 0, y: 0, left: 0, top: 0, right: 0, bottom: 0, width: 0, height: 0 };
};

ParsedElement.prototype.getClientRects = function () {
  if (typeof Element !== "undefined" && Element.prototype && typeof Element.prototype.getClientRects === "function") {
    return Element.prototype.getClientRects.call(this);
  }
  return [this.getBoundingClientRect()];
};

ParsedElement.prototype.checkVisibility = function (options) {
  if (typeof Element !== "undefined" && Element.prototype && typeof Element.prototype.checkVisibility === "function") {
    return Element.prototype.checkVisibility.call(this, options);
  }
  return Boolean(this.isConnected);
};

ParsedElement.prototype.matches = function (sel) {
  if (arguments.length === 0) {
    throw new TypeError("Failed to execute 'matches' on 'Element': 1 argument required, but only 0 present.");
  }
  if (typeof validateSelector === "function") {
    sel = validateSelector(sel);
  }
  const eff = typeof stripPseudoElementSelectors === "function" ? stripPseudoElementSelectors(String(sel)) : String(sel);
  if (!eff) return false;
  if (typeof matchesElementSelector === "function") {
    const root = typeof this.getRootNode === "function" ? this.getRootNode() : (this.ownerDocument || null);
    const scopeEl = (root && root.nodeType === 9) ? root.documentElement : root;
    return matchesElementSelector(this, eff, scopeEl, true);
  }
  return matchesSelector(this, eff);
};

ParsedElement.prototype.webkitMatchesSelector = function (sel) {
  if (arguments.length === 0) {
    throw new TypeError("Failed to execute 'webkitMatchesSelector' on 'Element': 1 argument required, but only 0 present.");
  }
  return this.matches(String(sel));
};

ParsedElement.prototype.closest = function (sel) {
  if (arguments.length === 0) {
    throw new TypeError("Failed to execute 'closest' on 'Element': 1 argument required, but only 0 present.");
  }
  if (typeof validateSelector === "function") {
    sel = validateSelector(sel);
  }
  if (typeof stripPseudoElementSelectors === "function") {
    sel = stripPseudoElementSelectors(String(sel));
    if (!sel) return null;
  }
  const s = String(sel).trim();
  const useScopeMatch = typeof matchesElementSelector === "function" && /:scope(?![a-zA-Z0-9_-]|[^\x00-\x7f])/i.test(s);
  let curr = this;
  while (curr && curr.nodeType === ELEMENT_NODE) {
    if (useScopeMatch) {
      if (matchesElementSelector(curr, s, this, true)) return curr;
    } else if (curr.matches(s)) {
      return curr;
    }
    curr = curr.parentElement || curr.parentNode;
  }
  return null;
};

ParsedElement.prototype.cloneNode = function (deep) {
  const doc = this.ownerDocument || null;
  const qname = this._qname !== undefined ? this._qname : (this.prefix ? (this.prefix + ":" + this.localName) : (this.localName || this.tagName));
  const clone = new ParsedElement(qname, doc, this.namespaceURI);
  const attrNames = this.getAttributeNames ? this.getAttributeNames() : [];
  for (let i = 0; i < attrNames.length; i++) {
    clone.setAttribute(attrNames[i], this.getAttribute(attrNames[i]));
  }
  if (deep && this._children && this._children.length) {
    for (let i = 0; i < this._children.length; i++) {
      const child = this._children[i];
      if (!child) continue;
      if (typeof child.cloneNode === "function") {
        clone.appendChild(child.cloneNode(true));
      } else if (child.nodeType === TEXT_NODE) {
        const t = doc && typeof doc.createTextNode === "function"
          ? doc.createTextNode(child.textContent || child.nodeValue || "")
          : { nodeType: TEXT_NODE, nodeName: "#text", textContent: child.textContent || "", nodeValue: child.textContent || "", ownerDocument: doc, parentNode: clone };
        clone.appendChild(t);
      } else if (child.nodeType === COMMENT_NODE) {
        const c = doc && typeof doc.createComment === "function"
          ? doc.createComment(child.textContent || child.nodeValue || "")
          : { nodeType: COMMENT_NODE, nodeName: "#comment", textContent: child.textContent || "", nodeValue: child.textContent || "", ownerDocument: doc, parentNode: clone };
        clone.appendChild(c);
      }
    }
  }
  return clone;
};

Object.defineProperty(ParsedElement.prototype, Symbol.toStringTag, {
  get: function () {
    const t = String(this.localName || this.tagName || "").toLowerCase();
    if (t === "div") return "HTMLDivElement";
    if (t === "span") return "HTMLSpanElement";
    if (t === "p") return "HTMLParagraphElement";
    if (t === "a") return "HTMLAnchorElement";
    if (t === "img") return "HTMLImageElement";
    if (t === "input") return "HTMLInputElement";
    if (t === "button") return "HTMLButtonElement";
    if (t === "form") return "HTMLFormElement";
    if (t === "select") return "HTMLSelectElement";
    if (t === "option") return "HTMLOptionElement";
    if (t === "textarea") return "HTMLTextAreaElement";
    if (t === "label") return "HTMLLabelElement";
    if (t === "iframe") return "HTMLIFrameElement";
    if (t === "script") return "HTMLScriptElement";
    if (t === "style") return "HTMLStyleElement";
    if (t === "link") return "HTMLLinkElement";
    if (t === "meta") return "HTMLMetaElement";
    if (t === "title") return "HTMLTitleElement";
    if (t === "head") return "HTMLHeadElement";
    if (t === "body") return "HTMLBodyElement";
    if (t === "html") return "HTMLHtmlElement";
    if (t === "canvas") return "HTMLCanvasElement";
    if (t === "template") return "HTMLTemplateElement";
    if (t === "table") return "HTMLTableElement";
    if (t === "tr") return "HTMLTableRowElement";
    if (t === "td" || t === "th") return "HTMLTableCellElement";
    if (t === "ul") return "HTMLUListElement";
    if (t === "ol") return "HTMLOListElement";
    if (t === "dl") return "HTMLDListElement";
    if (t === "li") return "HTMLLIElement";
    if (t === "br") return "HTMLBRElement";
    if (t === "hr") return "HTMLHRElement";
    if (t === "pre") return "HTMLPreElement";
    if (/^h[1-6]$/.test(t)) return "HTMLHeadingElement";
    return "HTMLElement";
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "type", {
  get: function () {
    if (this.localName === "input") {
      if (typeof HTMLInputElement !== "undefined" && HTMLInputElement.prototype) {
        const d = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "type");
        if (d && d.get) return d.get.call(this);
      }
      return String(this.getAttribute("type") || "text").toLowerCase();
    }
    if (this.localName === "button") return String(this.getAttribute("type") || "submit").toLowerCase();
    if (this.localName === "select") return this.hasAttribute("multiple") ? "select-multiple" : "select-one";
    if (this.localName === "textarea") return "textarea";
    return this.getAttribute("type");
  },
  set: function (v) {
    this.setAttribute("type", String(v));
  },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "disabled", {
  get: function () { return this.hasAttribute("disabled"); },
  set: function (v) { if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled"); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "multiple", {
  get: function () { return this.hasAttribute("multiple"); },
  set: function (v) { if (v) this.setAttribute("multiple", ""); else this.removeAttribute("multiple"); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "checked", {
  get: function () { return this._checked !== undefined ? Boolean(this._checked) : this.hasAttribute("checked"); },
  set: function (v) { this._checked = Boolean(v); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "value", {
  get: function () { return this._value !== undefined ? this._value : (this.getAttribute("value") || ""); },
  set: function (v) { this._value = String(v); },
  configurable: true,
});

Object.defineProperty(ParsedElement.prototype, "files", {
  get: function () { return this.localName === "input" ? (this._files || []) : undefined; },
  set: function (v) { this._files = v; },
  configurable: true,
});

ParsedElement.prototype.click = function () {
  if (typeof HTMLElement !== "undefined" && HTMLElement.prototype && typeof HTMLElement.prototype.click === "function") {
    return HTMLElement.prototype.click.call(this);
  }
};

ParsedElement.prototype.focus = function () {
  if (typeof HTMLElement !== "undefined" && HTMLElement.prototype && typeof HTMLElement.prototype.focus === "function") {
    return HTMLElement.prototype.focus.call(this);
  }
};

ParsedElement.prototype.blur = function () {
  if (typeof HTMLElement !== "undefined" && HTMLElement.prototype && typeof HTMLElement.prototype.blur === "function") {
    return HTMLElement.prototype.blur.call(this);
  }
};

ParsedElement.prototype.getRootNode = function () {
  let cur = this;
  while (cur && cur.parentNode) cur = cur.parentNode;
  return cur;
};

ParsedElement.prototype.contains = function (other) {
  let cur = other;
  while (cur) {
    if (cur === this) return true;
    cur = cur.parentNode;
  }
  return false;
};

Object.defineProperty(ParsedElement.prototype, "sheet", {
  get: function () {
    const tag = String(this.localName || this.tagName || "").toLowerCase();
    if (tag === "style") {
      if (!this.isConnected) {
        this._sheet = null;
        return null;
      }
      const rawType = this.getAttribute ? this.getAttribute("type") : null;
      if (rawType !== null && rawType !== undefined) {
        const trimmedType = String(rawType).trim().toLowerCase();
        if (trimmedType !== "" && trimmedType !== "text/css") {
          this._sheet = null;
          return null;
        }
      }
      if (!this._sheet) {
        const fn = global.getOrCreateStyleSheet || (typeof globalThis !== "undefined" && globalThis.getOrCreateStyleSheet);
        if (typeof fn === "function") this._sheet = fn(this);
      }
      return this._sheet || null;
    }
    if (tag === "link") {
      const rel = String((this.getAttribute && this.getAttribute("rel")) || "").trim().toLowerCase().split(/\s+/);
      if (!this.isConnected || !rel.includes("stylesheet")) {
        this._sheet = null;
        return null;
      }
      if (!this._sheet) {
        const fn = global.getOrCreateStyleSheet || (typeof globalThis !== "undefined" && globalThis.getOrCreateStyleSheet);
        if (typeof fn === "function") this._sheet = fn(this);
      }
      return this._sheet || null;
    }
    return undefined;
  },
  configurable: true,
});

ParsedElement.prototype.scrollIntoView = function () {};
ParsedElement.prototype.scrollIntoViewIfNeeded = function () {};

function ParsedDocument(contentType, compatMode) {
  this.nodeType = DOCUMENT_NODE;
  this.nodeName = "#document";
  this.contentType = contentType || "text/html";
  this.compatMode = compatMode || "CSS1Compat";
  this.characterSet = "UTF-8";
  this.charset = "UTF-8";
  this.inputEncoding = "UTF-8";
  this.referrer = "";
  this.URL = "";
  this.documentURI = "";
  this.baseURI = "";
  this.readyState = "complete";
  this.defaultView = null;
  this.location = null;
  this.ownerDocument = null;
  this.parentNode = null;
  this._children = [];
  this.documentElement = null;
  this.head = null;
  this.body = null;
  this._title = "";
  this._doctypeInfo = null;
  this._doctypeNode = null;
  registerParsedNode(this);
}

Object.defineProperty(ParsedDocument.prototype, Symbol.toStringTag, {
  get: function () {
    return this.contentType === "text/html" ? "HTMLDocument" : "XMLDocument";
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "isConnected", {
  get: function () {
    return true;
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "title", {
  get: function () {
    const titleEl = this.querySelector ? this.querySelector("title") : null;
    return titleEl ? (titleEl.textContent || "") : this._title;
  },
  set: function (v) {
    this._title = String(v);
    const titleEl = this.querySelector ? this.querySelector("title") : null;
    if (titleEl) {
      titleEl.textContent = this._title;
    }
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "styleSheets", {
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

if (typeof global.__capsurf_defineAdoptedStyleSheets === "function") {
  global.__capsurf_defineAdoptedStyleSheets(ParsedDocument.prototype);
}
global.ParsedDocument = ParsedDocument;

Object.defineProperty(ParsedDocument.prototype, "doctype", {
  get: function () {
    if (!this._doctypeInfo) return null;
    if (!this._doctypeNode) {
      this._doctypeNode = {
        nodeType: DOCUMENT_TYPE_NODE,
        nodeName: this._doctypeInfo.name,
        name: this._doctypeInfo.name,
        publicId: this._doctypeInfo.publicId,
        systemId: this._doctypeInfo.systemId,
        ownerDocument: this,
        parentNode: this,
        childNodes: new NodeList([]),
      };
    }
    return this._doctypeNode;
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "childNodes", {
  get: function () {
    return new NodeList(this._children);
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "children", {
  get: function () {
    return this._children.filter(function (n) { return n.nodeType === ELEMENT_NODE; });
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "firstChild", {
  get: function () {
    return this._children.length > 0 ? this._children[0] : null;
  },
  configurable: true,
});

Object.defineProperty(ParsedDocument.prototype, "lastChild", {
  get: function () {
    return this._children.length > 0 ? this._children[this._children.length - 1] : null;
  },
  configurable: true,
});

ParsedDocument.prototype.elementFromPoint = function (x, y) {
  if (typeof ShadowRoot !== "undefined" && ShadowRoot.prototype && typeof ShadowRoot.prototype.elementFromPoint === "function") {
    return ShadowRoot.prototype.elementFromPoint.call(this, x, y);
  }
  return this.body || this.documentElement || null;
};

ParsedDocument.prototype.elementsFromPoint = function (x, y) {
  const out = [];
  let cur = this.elementFromPoint(x, y);
  while (cur && cur.nodeType === 1) {
    out.push(cur);
    cur = cur.parentElement || cur.parentNode;
  }
  return out;
};

ParsedDocument.prototype.createElement = function (tagName) {
  const el = new ParsedElement(tagName, this);
  const lowerTag = String(tagName).toLowerCase();
  if (lowerTag === "iframe" || lowerTag === "frame") {
    Object.defineProperty(el, "contentWindow", {
      get: function () {
        if (!this.isConnected) return null;
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getOrCreateIframeWindow === "function") {
          return globalThis.__capsurf_getOrCreateIframeWindow(this);
        }
        return null;
      },
      configurable: true,
    });
    Object.defineProperty(el, "contentDocument", {
      get: function () {
        const win = this.contentWindow;
        return (win && win.document) || this._contentDocument || null;
      },
      configurable: true,
    });
  }
  return el;
};

function normalizeParsedChildren(node) {
  if (!node || !Array.isArray(node._children)) return;
  const kids = node._children;
  let i = 0;
  while (i < kids.length) {
    const ch = kids[i];
    if (ch && ch.nodeType === TEXT_NODE) {
      if (ch.data === "") {
        ch.parentNode = null;
        kids.splice(i, 1);
        continue;
      }
      while (i + 1 < kids.length && kids[i + 1] && kids[i + 1].nodeType === TEXT_NODE) {
        const next = kids[i + 1];
        ch.data += next.data;
        next.parentNode = null;
        kids.splice(i + 1, 1);
      }
      i++;
    } else {
      if (ch && Array.isArray(ch._children)) {
        normalizeParsedChildren(ch);
      }
      i++;
    }
  }
}

ParsedElement.prototype.normalize = function () {
  normalizeParsedChildren(this);
};

ParsedDocument.prototype.normalize = function () {
  normalizeParsedChildren(this);
};

ParsedDocument.prototype.createTextNode = function (text) {
  return new ParsedText(String(text), this);
};

ParsedDocument.prototype.createComment = function (data) {
  return new ParsedComment(String(data), this);
};

ParsedDocument.prototype.createCDATASection = function (data) {
  if (arguments.length === 0) throw new TypeError("Failed to execute 'createCDATASection': 1 argument required.");
  const s = String(data);
  if (s.indexOf("]]>") !== -1) {
    throw new DOMException("String contains ']]>'", "InvalidCharacterError");
  }
  if (this.contentType === "text/html") {
    throw new DOMException("Operation is not supported for HTML documents.", "NotSupportedError");
  }
  if (typeof CDATASection === "function") {
    const node = new CDATASection(s);
    node.ownerDocument = this;
    node.parentNode = null;
    registerParsedNode(node);
    return node;
  }
  const node = new ParsedText(s, this);
  node.nodeType = 4;
  node.nodeName = "#cdata-section";
  return node;
};

ParsedDocument.prototype.createProcessingInstruction = function (target, data) {
  if (arguments.length < 2) throw new TypeError("Failed to execute 'createProcessingInstruction': 2 arguments required.");
  const t = String(target);
  const d = String(data);
  if (!/^[A-Za-z_:\xC0-\uFFFF][A-Za-z0-9._:\-\xC0-\uFFFF]*$/.test(t)) {
    throw new DOMException("The string contains invalid characters.", "InvalidCharacterError");
  }
  if (d.indexOf("?>") !== -1) {
    throw new DOMException("String contains '?>'", "InvalidCharacterError");
  }
  if (typeof ProcessingInstruction === "function") {
    const node = new ProcessingInstruction(t, d);
    node.ownerDocument = this;
    node.parentNode = null;
    registerParsedNode(node);
    return node;
  }
  const node = new ParsedText(d, this);
  node.nodeType = 7;
  node.nodeName = t;
  node.target = t;
  return node;
};

ParsedDocument.prototype.createDocumentFragment = function () {
  return new ParsedFragment(this);
};

ParsedDocument.prototype.querySelector = function (sel) {
  if (arguments.length === 0) throw new TypeError("querySelector: 1 argument required");
  for (let i = 0; i < this._children.length; i++) {
    const root = this._children[i];
    if (root.nodeType === ELEMENT_NODE) {
      if (matchesSelector(root, sel)) return root;
      const found = root.querySelector(sel);
      if (found) return found;
    }
  }
  return null;
};

ParsedDocument.prototype.querySelectorAll = function (sel) {
  if (arguments.length === 0) throw new TypeError("querySelectorAll: 1 argument required");
  const list = [];
  for (let i = 0; i < this._children.length; i++) {
    const root = this._children[i];
    if (root.nodeType === ELEMENT_NODE) {
      if (matchesSelector(root, sel)) list.push(root);
      const sub = root.querySelectorAll(sel);
      for (let j = 0; j < sub.length; j++) list.push(sub[j]);
    }
  }
  return new NodeList(list);
};

ParsedDocument.prototype.getElementById = function (id) {
  return this.querySelector("#" + id);
};

ParsedDocument.prototype.createElementNS = function (ns, qname) {
  return new ParsedElement(qname, this, ns ? String(ns) : null);
};

ParsedDocument.prototype.getElementsByTagName = function (tag) {
  if (this.contentType === "text/html") return this.querySelectorAll(tag);
  const q = String(tag);
  const results = [];
  function walk(node) {
    const cs = node._children || [];
    for (let i = 0; i < cs.length; i++) {
      const c = cs[i];
      if (c.nodeType === ELEMENT_NODE) {
        if (q === "*" || c.tagName === q) results.push(c);
        walk(c);
      }
    }
  }
  walk(this);
  return new NodeList(results);
};

ParsedDocument.prototype.getElementsByTagNameNS = function (ns, localName) {
  const targetNs = (ns === "" || ns === null || ns === undefined) ? null : String(ns);
  const targetLocal = String(localName);
  const results = [];
  function walk(node) {
    const cs = node._children || [];
    for (let i = 0; i < cs.length; i++) {
      const c = cs[i];
      if (c.nodeType === ELEMENT_NODE) {
        const cNs = c.namespaceURI || null;
        if ((ns === "*" || cNs === targetNs) && (targetLocal === "*" || c.localName === targetLocal)) {
          results.push(c);
        }
        walk(c);
      }
    }
  }
  walk(this);
  return new NodeList(results);
};

ParsedDocument.prototype.getElementsByClassName = function (cls) {
  return this.querySelectorAll("." + cls);
};

ParsedDocument.prototype.createNSResolver = function (nodeResolver) {
  return nodeResolver;
};

ParsedDocument.prototype.evaluate = function (expression, contextNode, resolver, type, result) {
  if (typeof evaluateXPath !== "undefined") {
    return evaluateXPath(expression, contextNode || this, resolver, type, result);
  }
  throw new TypeError("evaluateXPath is not available");
};

ParsedDocument.prototype.createExpression = function (expression, resolver) {
  if (typeof createExpression !== "undefined") {
    return createExpression(expression, resolver);
  }
  throw new TypeError("createExpression is not available");
};

ParsedDocument.prototype.lookupNamespaceURI = function (prefix) {
  return this.documentElement ? this.documentElement.lookupNamespaceURI(prefix) : null;
};

ParsedDocument.prototype.addEventListener = function (type, listener, options) {
  if (typeof EventTarget === "function" && EventTarget.prototype.addEventListener) {
    return EventTarget.prototype.addEventListener.call(this, type, listener, options);
  }
};
ParsedDocument.prototype.removeEventListener = function (type, listener, options) {
  if (typeof EventTarget === "function" && EventTarget.prototype.removeEventListener) {
    return EventTarget.prototype.removeEventListener.call(this, type, listener, options);
  }
};
ParsedDocument.prototype.dispatchEvent = function (event) {
  if (typeof EventTarget === "function" && EventTarget.prototype.dispatchEvent) {
    return EventTarget.prototype.dispatchEvent.call(this, event);
  }
  return true;
};

Object.defineProperty(ParsedDocument.prototype, "implementation", {
  get: function () {
    if (!this._implementation) {
      const dp = global.Document && global.Document.prototype;
      const desc = dp && Object.getOwnPropertyDescriptor(dp, "implementation");
      if (desc && typeof desc.get === "function") {
        this._implementation = desc.get.call(this);
      } else {
        const refDoc = global.document || (typeof document !== "undefined" ? document : null);
        if (refDoc && refDoc !== this && refDoc.implementation) {
          this._implementation = refDoc.implementation;
        }
      }
    }
    return this._implementation || null;
  },
  configurable: true,
});

function _syncParsedDocSpecialRefs(doc) {
  let docEl = null;
  let dtNode = null;
  for (let i = 0; i < doc._children.length; i++) {
    const ch = doc._children[i];
    if (!ch) continue;
    if (!docEl && ch.nodeType === ELEMENT_NODE) docEl = ch;
    if (!dtNode && ch.nodeType === DOCUMENT_TYPE_NODE) dtNode = ch;
  }
  doc.documentElement = docEl;
  doc._doctypeNode = dtNode;
  if (!dtNode) doc._doctypeInfo = null;
  if (docEl) {
    let h = null, b = null;
    const kids = docEl._children || docEl.childNodes || [];
    for (let i = 0; i < kids.length; i++) {
      const k = kids[i];
      if (!k || k.nodeType !== ELEMENT_NODE) continue;
      const t = String(k.localName || k.tagName || "").toLowerCase();
      if (!h && t === "head") h = k;
      if (!b && (t === "body" || t === "frameset")) b = k;
    }
    doc.head = h;
    doc.body = b;
  } else {
    doc.head = null;
    doc.body = null;
  }
}

ParsedDocument.prototype.hasChildNodes = function () {
  return this._children.length > 0;
};

ParsedDocument.prototype.contains = function (other) {
  if (!other || typeof other !== "object") return false;
  let cur = other;
  while (cur) {
    if (cur === this) return true;
    cur = cur.parentNode || null;
  }
  return false;
};

ParsedDocument.prototype.appendChild = function (child) {
  return this.insertBefore(child, null);
};

ParsedDocument.prototype.insertBefore = function (newChild, refChild) {
  if (!newChild || typeof newChild !== "object" || typeof newChild.nodeType !== "number") {
    throw new TypeError("Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
  }
  if (refChild != null && refChild.parentNode !== this) {
    throw new DOMException("The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
  }
  if (newChild.nodeType === 11) { // DOCUMENT_FRAGMENT_NODE
    const fragKids = (newChild._children || []).slice();
    for (let i = 0; i < fragKids.length; i++) {
      this.insertBefore(fragKids[i], refChild);
    }
    return newChild;
  }
  if (newChild.parentNode && typeof newChild.parentNode.removeChild === "function") {
    newChild.parentNode.removeChild(newChild);
  }
  const setOwner = (n, doc) => {
    try { n.ownerDocument = doc; } catch (e) {}
    const ch = n._children || n.childNodes || [];
    for (let i = 0; i < ch.length; i++) setOwner(ch[i], doc);
  };
  setOwner(newChild, this);
  newChild.parentNode = this;
  if (refChild == null) {
    this._children.push(newChild);
  } else {
    const idx = this._children.indexOf(refChild);
    if (idx === -1) this._children.push(newChild);
    else this._children.splice(idx, 0, newChild);
  }
  _syncParsedDocSpecialRefs(this);
  return newChild;
};

ParsedDocument.prototype.removeChild = function (child) {
  if (!child || typeof child !== "object" || typeof child.nodeType !== "number") {
    throw new TypeError("Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
  }
  const idx = this._children.indexOf(child);
  if (idx === -1) {
    throw new DOMException("The node to be removed is not a child of this node.", "NotFoundError");
  }
  this._children.splice(idx, 1);
  child.parentNode = null;
  _syncParsedDocSpecialRefs(this);
  return child;
};

ParsedDocument.prototype.replaceChild = function (newChild, oldChild) {
  if (!oldChild || this._children.indexOf(oldChild) === -1) {
    throw new DOMException("The node to be replaced is not a child of this node.", "NotFoundError");
  }
  this.insertBefore(newChild, oldChild);
  return this.removeChild(oldChild);
};

ParsedDocument.prototype.createRange = function () {
  const dp = global.Document && global.Document.prototype;
  if (dp && typeof dp.createRange === "function") return dp.createRange.call(this);
  if (typeof Range === "function") return new Range();
  return null;
};

ParsedDocument.prototype.importNode = function (node, deep) {
  const dp = global.Document && global.Document.prototype;
  if (dp && typeof dp.importNode === "function") return dp.importNode.call(this, node, deep);
  return node && typeof node.cloneNode === "function" ? node.cloneNode(Boolean(deep)) : node;
};

ParsedDocument.prototype.adoptNode = function (node) {
  const dp = global.Document && global.Document.prototype;
  if (dp && typeof dp.adoptNode === "function") return dp.adoptNode.call(this, node);
  if (node && node.parentNode && typeof node.parentNode.removeChild === "function") {
    node.parentNode.removeChild(node);
  }
  return node;
};

ParsedDocument.prototype.createNodeIterator = function (root, whatToShow, filter) {
  const dp = global.Document && global.Document.prototype;
  if (dp && typeof dp.createNodeIterator === "function") return dp.createNodeIterator.call(this, root, whatToShow, filter);
  return null;
};

ParsedDocument.prototype.createTreeWalker = function (root, whatToShow, filter) {
  const dp = global.Document && global.Document.prototype;
  if (dp && typeof dp.createTreeWalker === "function") return dp.createTreeWalker.call(this, root, whatToShow, filter);
  return null;
};

function parseDocument(str, mime) {
  const type = String(mime || "").toLowerCase();
  if (!SUPPORTED_MIME_TYPES.has(type)) {
    throw new TypeError(
      "Failed to execute 'parseFromString' on 'DOMParser': The provided value '" +
        mime +
        "' is not a valid enum value of type SupportedType."
    );
  }

  let input = (typeof str === "string" ? str : String(str ?? "")).replace(/\r\n?/g, "\n");
  const trimmed = input.replace(/^\uFEFF/, "").trim();
  const isHtml = type === "text/html";
  const compatMode = isHtml ? (/^<!doctype\s+html\s*>/i.test(trimmed) ? "CSS1Compat" : "BackCompat") : "CSS1Compat";
  const doc = new ParsedDocument(type, compatMode);
  doc._doctypeInfo = leadingDoctype(trimmed, isHtml);

  if (isHtml) {
    if (input.startsWith("<?")) {
      const end = input.indexOf(">");
      const rawPI = input.slice(1, end < 0 ? undefined : end);
      const cNode = doc.createComment(rawPI);
      cNode.parentNode = doc;
      doc._children.push(cNode);
      input = end < 0 ? "" : input.slice(end + 1);
    }

    const root = doc.createElement("html");
    const head = doc.createElement("head");
    const body = doc.createElement("body");
    root.appendChild(head);
    root.appendChild(body);
    root.parentNode = doc;
    doc._children.push(root);
    doc.documentElement = root;
    doc.head = head;
    doc.body = body;

    const tokenRegex = /<!--([\s\S]*?)-->|<!\[CDATA\[([\s\S]*?)\]\]>|<!doctype[^>]*>|<\?([\s\S]*?)\?>|<\/([a-zA-Z0-9_:-]+)\s*>|<([a-zA-Z0-9_:-]+)((?:\s+[^=>/\s]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^>\s]+))?)*)\s*(\/?)>/gi;
    let stack = [body];
    let lastIndex = 0;
    let match;

    while ((match = tokenRegex.exec(input)) !== null) {
      if (match.index > lastIndex) {
        const text = unescapeEntities(input.slice(lastIndex, match.index));
        if (text.length > 0) {
          const tNode = doc.createTextNode(text);
          stack[stack.length - 1].appendChild(tNode);
        }
      }
      lastIndex = tokenRegex.lastIndex;

      if (match[1] !== undefined) {
        // Comment
        const cNode = doc.createComment(match[1]);
        stack[stack.length - 1].appendChild(cNode);
      } else if (match[2] !== undefined) {
        // CDATA
        const tNode = doc.createTextNode(match[2]);
        stack[stack.length - 1].appendChild(tNode);
      } else if (match[3] !== undefined) {
        // PI
        const cNode = doc.createComment("?" + match[3]);
        stack[stack.length - 1].appendChild(cNode);
      } else if (match[4] !== undefined) {
        // End tag
        const endTag = match[4].toLowerCase();
        for (let i = stack.length - 1; i > 0; i--) {
          if (stack[i].localName === endTag) {
            stack.length = i;
            break;
          }
        }
      } else if (match[5] !== undefined) {
        // Start tag
        const tagName = match[5];
        const lowerTag = tagName.toLowerCase();
        const attrStr = match[6] || "";
        const isSelfClosing = Boolean(match[7]);

        if (lowerTag === "html") {
          applyAttributes(root, attrStr);
        } else if (lowerTag === "head") {
          applyAttributes(head, attrStr);
          stack = [head];
        } else if (lowerTag === "body") {
          applyAttributes(body, attrStr);
          stack = [body];
        } else if (lowerTag === "frameset" && stack.length === 1 && stack[0] === body && body._children.length === 0) {
          const el = doc.createElement(tagName);
          applyAttributes(el, attrStr);
          root.removeChild(body);
          root.appendChild(el);
          doc.body = el;
          if (!isSelfClosing) {
            stack = [el];
          }
        } else {
          const el = doc.createElement(tagName);
          applyAttributes(el, attrStr);

          const appendRawTextIfNeeded = (tagEl, lTag) => {
            if (lTag === "style" || lTag === "script" || lTag === "title" || lTag === "textarea") {
              const closeRe = new RegExp("</" + lTag + "\\s*>", "i");
              const rest = input.slice(tokenRegex.lastIndex);
              const cm = closeRe.exec(rest);
              const rawEnd = cm ? tokenRegex.lastIndex + cm.index : input.length;
              const rawBody = input.slice(tokenRegex.lastIndex, rawEnd);
              const textBody = (lTag === "title" || lTag === "textarea") ? unescapeEntities(rawBody) : rawBody;
              if (textBody.length > 0) tagEl.appendChild(doc.createTextNode(textBody));
              tokenRegex.lastIndex = cm ? (rawEnd + cm[0].length) : input.length;
              return true;
            }
            return false;
          };

          if (lowerTag === "title" || lowerTag === "meta" || lowerTag === "link" || lowerTag === "style") {
            head.appendChild(el);
            if ((lowerTag === "title" || lowerTag === "style") && !isSelfClosing) {
              if (!appendRawTextIfNeeded(el, lowerTag)) stack.push(el);
            }
          } else {
            stack[stack.length - 1].appendChild(el);
            if (!isSelfClosing && !HTML_VOID_TAGS.has(lowerTag)) {
              if (!appendRawTextIfNeeded(el, lowerTag)) stack.push(el);
            }
          }
        }
      }
    }

    if (lastIndex < input.length) {
      const text = unescapeEntities(input.slice(lastIndex));
      if (text.length > 0) {
        const tNode = doc.createTextNode(text);
        stack[stack.length - 1].appendChild(tNode);
      }
    }

    const titleEl = head.querySelector("title");
    if (titleEl) {
      doc._title = titleEl.textContent;
    }
  } else {
    // XML / SVG mode
    const tokenRegex = /<!--([\s\S]*?)-->|<!\[CDATA\[([\s\S]*?)\]\]>|<!doctype[^>]*>|<\?([\s\S]*?)\?>|<\/([a-zA-Z0-9_:-]+)\s*>|<([a-zA-Z0-9_:-]+)((?:\s+[^=>/\s]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^>\s]+))?)*)\s*(\/?)>/gi;
    let stack = [doc];
    let nsStack = [{
      "": null,
      "xml": "http://www.w3.org/XML/1998/namespace",
      "xmlns": "http://www.w3.org/2000/xmlns/"
    }];
    let lastIndex = 0;
    let match;

    while ((match = tokenRegex.exec(input)) !== null) {
      if (match.index > lastIndex) {
        const text = unescapeEntities(input.slice(lastIndex, match.index));
        if (text.length > 0 && stack.length > 1) {
          const tNode = doc.createTextNode(text);
          stack[stack.length - 1].appendChild(tNode);
        }
      }
      lastIndex = tokenRegex.lastIndex;

      if (match[1] !== undefined) {
        const cNode = doc.createComment(match[1]);
        if (stack.length === 1) {
          cNode.parentNode = doc;
          doc._children.push(cNode);
        } else {
          stack[stack.length - 1].appendChild(cNode);
        }
      } else if (match[2] !== undefined) {
        if (stack.length > 1) {
          const cdataNode = typeof doc.createCDATASection === "function"
            ? doc.createCDATASection(match[2])
            : { nodeType: 4, nodeName: "#cdata-section", data: match[2], textContent: match[2], ownerDocument: doc };
          stack[stack.length - 1].appendChild(cdataNode);
        }
      } else if (match[3] !== undefined) {
        const rawPi = match[3];
        const spIdx = rawPi.search(/\s/);
        const piTarget = spIdx === -1 ? rawPi : rawPi.slice(0, spIdx);
        const piData = spIdx === -1 ? "" : rawPi.slice(spIdx + 1).replace(/^\s+/, "");
        if (piTarget.toLowerCase() !== "xml") {
          const piNode = typeof ProcessingInstruction === "function"
            ? new ProcessingInstruction(piTarget, piData)
            : { nodeType: 7, nodeName: piTarget, target: piTarget, data: piData, textContent: piData, ownerDocument: doc };
          piNode.ownerDocument = doc;
          if (stack.length === 1) {
            piNode.parentNode = doc;
            doc._children.push(piNode);
          } else {
            stack[stack.length - 1].appendChild(piNode);
          }
        }
      } else if (match[4] !== undefined) {
        const endTag = match[4];
        for (let i = stack.length - 1; i > 0; i--) {
          if (stack[i].tagName === endTag || stack[i].localName === endTag.toLowerCase()) {
            stack.length = i;
            nsStack.length = i;
            break;
          }
        }
      } else if (match[5] !== undefined) {
        const tagName = match[5];
        const attrStr = match[6] || "";
        const isSelfClosing = Boolean(match[7]);

        const scope = Object.assign({}, nsStack[nsStack.length - 1]);
        const nsDecls = [];
        const otherAttrs = [];
        if (attrStr) {
          const attrRegex = /([a-zA-Z0-9_:-]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g;
          let am;
          while ((am = attrRegex.exec(attrStr)) !== null) {
            const name = am[1];
            const val = unescapeEntities(am[2] !== undefined ? am[2] : (am[3] !== undefined ? am[3] : (am[4] !== undefined ? am[4] : "")));
            if (name === "xmlns") {
              scope[""] = val === "" ? null : val;
              nsDecls.push([name, val]);
            } else if (name.startsWith("xmlns:")) {
              const pfx = name.slice(6);
              scope[pfx] = val === "" ? null : val;
              nsDecls.push([name, val]);
            } else {
              otherAttrs.push([name, val]);
            }
          }
        }

        const colonIdx = tagName.indexOf(":");
        const elPrefix = colonIdx !== -1 ? tagName.slice(0, colonIdx) : "";
        const elNs = scope[elPrefix] !== undefined ? scope[elPrefix] : null;
        const el = doc.createElementNS(elNs, tagName);

        for (let i = 0; i < nsDecls.length; i++) {
          el.setAttributeNS("http://www.w3.org/2000/xmlns/", nsDecls[i][0], nsDecls[i][1]);
        }
        for (let i = 0; i < otherAttrs.length; i++) {
          const aName = otherAttrs[i][0];
          const aVal = otherAttrs[i][1];
          const aColon = aName.indexOf(":");
          if (aColon !== -1) {
            const aPrefix = aName.slice(0, aColon);
            const aNs = scope[aPrefix] !== undefined ? scope[aPrefix] : null;
            el.setAttributeNS(aNs, aName, aVal);
          } else {
            el.setAttribute(aName, aVal);
          }
        }

        if (stack.length === 1) {
          el.parentNode = doc;
          doc._children.push(el);
          doc.documentElement = el;
          if (!isSelfClosing) {
            stack.push(el);
            nsStack.push(scope);
          }
        } else {
          stack[stack.length - 1].appendChild(el);
          if (!isSelfClosing) {
            stack.push(el);
            nsStack.push(scope);
          }
        }
      }
    }

    if (lastIndex < input.length) {
      const text = unescapeEntities(input.slice(lastIndex));
      if (text.length > 0 && stack.length > 1) {
        const tNode = doc.createTextNode(text);
        stack[stack.length - 1].appendChild(tNode);
      }
    }
  }

  if (!isHtml && !doc.documentElement) {
    const errEl = doc.createElement("parsererror");
    errEl.textContent = "Document is empty";
    errEl.parentNode = doc;
    doc._children.push(errEl);
    doc.documentElement = errEl;
  }

  return doc;
}

function applyAttributes(el, attrStr) {
  if (!attrStr) return;
  const attrRegex = /([a-zA-Z0-9_:-]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g;
  let m;
  while ((m = attrRegex.exec(attrStr)) !== null) {
    const name = m[1];
    const val = m[2] !== undefined ? m[2] : (m[3] !== undefined ? m[3] : (m[4] !== undefined ? m[4] : ""));
    el.setAttribute(name, unescapeEntities(val));
  }
}

function DOMParser() {}

DOMParser.prototype.parseFromString = function (str, mimeType) {
  const doc = parseDocument(str, mimeType);
  const realmWin = (this && this._realmWindow) || null;
  let realmUrl = "";
  if (realmWin && realmWin.location && realmWin.location.href && realmWin.location.href !== "about:blank") {
    realmUrl = String(realmWin.location.href);
  } else if (realmWin && realmWin.document && realmWin.document.URL && realmWin.document.URL !== "about:blank") {
    realmUrl = String(realmWin.document.URL);
  } else if (typeof location !== "undefined" && location && location.href && location.href !== "about:blank") {
    realmUrl = String(location.href);
  }
  if (doc && realmUrl) {
    doc.URL = realmUrl;
    doc.documentURI = realmUrl;
    doc.baseURI = realmUrl;
  }
  return doc;
};

markNative(DOMParser, "DOMParser");
markNative(DOMParser.prototype.parseFromString, "parseFromString");

function XMLSerializer() {}

function serializeXmlDoctype(dt) {
  if (!dt || !dt.name) return "";
  let out = "<!DOCTYPE " + dt.name;
  if (dt.publicId) {
    out += ' PUBLIC "' + dt.publicId + '"';
    if (dt.systemId !== undefined && dt.systemId !== null) {
      out += ' "' + dt.systemId + '"';
    }
  } else if (dt.systemId) {
    out += ' SYSTEM "' + dt.systemId + '"';
  }
  return out + ">";
}

function serializeXmlNode(node, parentNs) {
  if (!node || typeof node !== "object") {
    throw new TypeError("Failed to execute 'serializeToString' on 'XMLSerializer': parameter 1 is not of type 'Node'.");
  }
  const nt = node.nodeType;
  if (nt === 9) {
    const cs = node.childNodes || [];
    const hasOverrideDt = Object.prototype.hasOwnProperty.call(node, "_reopenDoctype");
    let out = "";
    let sawDoctype = false;
    for (let i = 0; i < cs.length; i++) {
      if (cs[i] && cs[i].nodeType === 10) {
        if (hasOverrideDt) continue;
        sawDoctype = true;
      }
      out += serializeXmlNode(cs[i], null);
    }
    if (hasOverrideDt) {
      if (node._reopenDoctype) {
        out = serializeXmlDoctype(node._reopenDoctype) + out;
      }
    } else if (!sawDoctype && node.doctype) {
      out = serializeXmlDoctype(node.doctype) + out;
    }
    if (!out && node.documentElement) {
      out = serializeXmlNode(node.documentElement, null);
    }
    return out;
  }
  if (nt === 11) {
    const cs = node.childNodes || [];
    let out = "";
    for (let i = 0; i < cs.length; i++) out += serializeXmlNode(cs[i], null);
    return out;
  }
  if (nt === 10) {
    const ownerDoc = node.ownerDocument || (typeof document !== "undefined" ? document : null);
    if (ownerDoc && Object.prototype.hasOwnProperty.call(ownerDoc, "_reopenDoctype")) {
      return ownerDoc._reopenDoctype ? serializeXmlDoctype(ownerDoc._reopenDoctype) : "";
    }
    return serializeXmlDoctype(node);
  }
  if (nt === 3 || nt === 4) {
    return String(node.data !== undefined ? node.data : (node.textContent || ""))
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;");
  }
  if (nt === 4) return "<![CDATA[" + String(node.data !== undefined ? node.data : (node.textContent || "")) + "]]>";
  if (nt === 8) return "<!--" + String(node.data !== undefined ? node.data : (node.textContent || "")) + "-->";
  if (nt === 7) return "<?" + String(node.target || "") + " " + String(node.data || "") + "?>";
  if (nt === 1) {
    const ns = node.namespaceURI !== undefined
      ? (node.namespaceURI || null)
      : ((node.ownerDocument && (!node.ownerDocument.contentType || node.ownerDocument.contentType === "text/html")) ? "http://www.w3.org/1999/xhtml" : null);
    const rawLocal = String(node.localName || node.tagName || "div");
    const local = (ns === "http://www.w3.org/1999/xhtml") ? rawLocal.toLowerCase() : rawLocal;
    const prefix = node.prefix ? String(node.prefix) : null;
    const tag = prefix ? (prefix + ":" + local) : local;
    let attrsStr = "";
    let hasXmlns = false;
    const xmlnsAttrName = prefix ? ("xmlns:" + prefix) : "xmlns";
    if (node._attrs instanceof Map) {
      node._attrs.forEach((val, key) => {
        const origName = (node._attrCases && node._attrCases.get(key)) || key;
        if (origName === xmlnsAttrName || origName === "xmlns") hasXmlns = true;
        const rawVal = (val && typeof val === "object" && "value" in val) ? val.value : val;
        const v = String(rawVal == null ? "" : rawVal)
          .replace(/&/g, "&amp;")
          .replace(/"/g, "&quot;")
          .replace(/</g, "&lt;")
          .replace(/>/g, "&gt;")
          .replace(/\t/g, "&#9;")
          .replace(/\n/g, "&#10;")
          .replace(/\r/g, "&#13;");
        attrsStr += " " + origName + '="' + v + '"';
      });
    } else if (node.attributes) {
      const attrs = node.attributes;
      for (let i = 0; i < attrs.length; i++) {
        const a = attrs[i];
        if (!a) continue;
        if (a.name === xmlnsAttrName || a.name === "xmlns") hasXmlns = true;
        const v = String(a.value || "")
          .replace(/&/g, "&amp;")
          .replace(/"/g, "&quot;")
          .replace(/</g, "&lt;")
          .replace(/>/g, "&gt;")
          .replace(/\t/g, "&#9;")
          .replace(/\n/g, "&#10;")
          .replace(/\r/g, "&#13;");
        attrsStr += " " + a.name + '="' + v + '"';
      }
    }
    if (ns && ns !== parentNs && !hasXmlns) {
      const escNs = String(ns).replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
      attrsStr = " " + xmlnsAttrName + '="' + escNs + '"' + attrsStr;
    } else if (!ns && parentNs && !hasXmlns && !prefix) {
      attrsStr = ' xmlns=""' + attrsStr;
    }
    const cs = (tag === "template" && node.content && (!node.childNodes || node.childNodes.length === 0))
      ? (node.content.childNodes || [])
      : (node.childNodes || []);
    let inner = "";
    for (let i = 0; i < cs.length; i++) inner += serializeXmlNode(cs[i], ns);
    const isXmlNode = !ns || ns !== "http://www.w3.org/1999/xhtml" || (node.ownerDocument && node.ownerDocument.contentType && node.ownerDocument.contentType !== "text/html");
    if (inner.length === 0 && (isXmlNode || HTML_VOID_TAGS.has(tag))) {
      return inner.length === 0 && ns === "http://www.w3.org/1999/xhtml" && HTML_VOID_TAGS.has(tag)
        ? "<" + tag + attrsStr + " />"
        : "<" + tag + attrsStr + "/>";
    }
    return "<" + tag + attrsStr + ">" + inner + "</" + tag + ">";
  }
  if (typeof node.outerHTML === "string") return node.outerHTML;
  return "";
}

XMLSerializer.prototype.serializeToString = function (root) {
  return serializeXmlNode(root);
};

markNative(XMLSerializer, "XMLSerializer");
markNative(XMLSerializer.prototype.serializeToString, "serializeToString");

if (typeof globalThis !== "undefined") {
  globalThis.DOMParser = DOMParser;
  globalThis.XMLSerializer = XMLSerializer;
}
if (typeof window !== "undefined") {
  window.DOMParser = DOMParser;
  window.XMLSerializer = XMLSerializer;
}
