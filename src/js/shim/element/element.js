// src/js/shim/element/element.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/element/element.ts

const _elIsArray = Array.isArray;
const _elArrayFrom = Array.from;

const STYLE_DECL_MEMBERS = new Set([
  "cssText", "length", "parentRule", "item", "setProperty",
  "getPropertyValue", "getPropertyPriority", "removeProperty"
]);

function isHtmlElement(el) {
  if (!el) return true;
  if (el._namespaceURI !== undefined) {
    return el._namespaceURI === null || el._namespaceURI === "http://www.w3.org/1999/xhtml";
  }
  let curr = el;
  while (curr) {
    if (curr._namespaceURI !== undefined) {
      return curr._namespaceURI === null || curr._namespaceURI === "http://www.w3.org/1999/xhtml";
    }
    const tag = String(curr.localName || curr.tagName || "").toLowerCase();
    if (tag === "svg" || tag === "math") return false;
    curr = curr.parentElement || curr.parentNode;
  }
  return true;
}

function installElementExtensions(proto) {
  if (!proto) return;

  // Make Element inherit from Node / EventTarget
  Object.setPrototypeOf(proto, Node.prototype);
  proto.appendChild = Node.prototype.appendChild;
  proto.insertBefore = Node.prototype.insertBefore;
  proto.removeChild = Node.prototype.removeChild;
  proto.isSameNode = Node.prototype.isSameNode;

  if (proto.nodeType === undefined) {
    Object.defineProperty(proto, "nodeType", {
      value: ELEMENT_NODE,
      writable: false,
      configurable: true,
    });
  }

  function isElementCanBeDisabled(el) {
    if (!el || el.nodeType !== 1) return false;
    const tag = String(el.localName || el.tagName || "").toLowerCase();
    return tag === "button" || tag === "input" || tag === "select" || tag === "textarea" ||
      tag === "fieldset" || tag === "optgroup" || tag === "option";
  }

  const isElementActuallyDisabled = (el) => globalThis.__capsurf_isElementActuallyDisabled(el);
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_isElementDisabled = isElementActuallyDisabled;
    globalThis.__capsurf_isElementCanBeDisabled = isElementCanBeDisabled;
  }

  const origTagNameDesc = Object.getOwnPropertyDescriptor(proto, "tagName");
  const origTagNameGet = origTagNameDesc && origTagNameDesc.get;
  function asciiUpperTag(str) {
    return String(str).replace(/[a-z]/g, function (c) {
      return String.fromCharCode(c.charCodeAt(0) - 32);
    });
  }
  function isHtmlDocNode(doc) {
    if (!doc) return true;
    if (doc._isHtml !== undefined) return Boolean(doc._isHtml);
    if (doc.contentType !== undefined) return doc.contentType === "text/html";
    if (doc._contentType !== undefined) return doc._contentType === "text/html";
    return true;
  }
  Object.defineProperty(proto, "tagName", {
    get: function () {
      let qname;
      if (this._qname !== undefined) {
        qname = String(this._qname);
      } else if (this._localNameOverride !== undefined) {
        qname = this._prefix ? (String(this._prefix) + ":" + String(this._localNameOverride)) : String(this._localNameOverride);
      } else if (this._tagNameOverride !== undefined) {
        qname = String(this._tagNameOverride);
      } else if (origTagNameGet) {
        qname = origTagNameGet.call(this);
      } else {
        qname = "";
      }
      if (!qname) return qname || "";
      const ns = this._namespaceURI !== undefined ? this._namespaceURI : this.namespaceURI;
      const htmlDoc = isHtmlDocNode(this.ownerDocument);
      if (htmlDoc && ns === "http://www.w3.org/1999/xhtml") {
        return asciiUpperTag(qname);
      }
      if (!htmlDoc && ns === "http://www.w3.org/1999/xhtml" && this._qname === undefined && this._localNameOverride === undefined && this._tagNameOverride === undefined) {
        return qname.replace(/[A-Z]/g, function (c) {
          return String.fromCharCode(c.charCodeAt(0) + 32);
        });
      }
      return qname;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "nodeName", {
    get: function () {
      return this.tagName || "";
    },
    configurable: true,
  });

  Object.defineProperty(proto, "localName", {
    get: function () {
      if (this._localNameOverride !== undefined) return this._localNameOverride;
      const tag = this.tagName || "";
      const ns = this._namespaceURI !== undefined ? this._namespaceURI : this.namespaceURI;
      if (ns && ns !== "http://www.w3.org/1999/xhtml") {
        const colon = tag.indexOf(":");
        return colon !== -1 ? tag.slice(colon + 1) : tag;
      }
      return tag.replace(/[A-Z]/g, (c) => String.fromCharCode(c.charCodeAt(0) + 32));
    },
    configurable: true,
  });

  Object.defineProperty(proto, "prefix", {
    get: function () {
      if (this._prefix !== undefined) return this._prefix;
      const tag = this.tagName || "";
      const colon = tag.indexOf(":");
      return colon !== -1 ? tag.slice(0, colon) : null;
    },
    configurable: true,
  });

  let _internalGetAttribute = typeof proto.getAttribute === "function" ? proto.getAttribute : null;
  Object.defineProperty(proto, "namespaceURI", {
    get: function () {
      if (this._namespaceURI !== undefined) return this._namespaceURI;
      const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
      const isHtmlDoc = !doc || !doc.contentType || doc.contentType === "text/html";
      const ga = !isHtmlDoc ? (_internalGetAttribute || proto.getAttribute || this.getAttribute) : null;
      const selfQn = String(
        this._qname !== undefined
          ? this._qname
          : (this._localNameOverride !== undefined
            ? this._localNameOverride
            : (this._tagNameOverride !== undefined
              ? this._tagNameOverride
              : (Object.prototype.hasOwnProperty.call(this, "tagName")
                ? this.tagName
                : (origTagNameGet ? origTagNameGet.call(this) : ""))))
      );
      const selfColon = selfQn.indexOf(":");
      const selfPfx = selfColon > 0 ? selfQn.slice(0, selfColon) : "";
      let curr = this;
      while (curr) {
        if (ga && typeof curr.getAttribute === "function") {
          if (selfPfx) {
            const pfxNs = ga.call(curr, "xmlns:" + selfPfx);
            if (pfxNs !== null && pfxNs !== undefined && pfxNs !== "") return pfxNs;
          } else {
            const ancXmlns = ga.call(curr, "xmlns");
            if (ancXmlns !== null && ancXmlns !== undefined && ancXmlns !== "") return ancXmlns;
          }
        }
        const rawCurrTag = curr._qname !== undefined
          ? curr._qname
          : (curr._localNameOverride !== undefined
            ? curr._localNameOverride
            : (curr._tagNameOverride !== undefined
              ? curr._tagNameOverride
              : (Object.prototype.hasOwnProperty.call(curr, "tagName")
                ? curr.tagName
                : (origTagNameGet ? origTagNameGet.call(curr) : ""))));
        const tag = String(rawCurrTag || "").toLowerCase();
        if (curr !== this && tag === "foreignobject") break;
        if (tag === "svg") return "http://www.w3.org/2000/svg";
        if (tag === "math") return "http://www.w3.org/1998/Math/MathML";
        curr = curr.parentElement || curr.parentNode;
      }
      if (isHtmlDoc) {
        return "http://www.w3.org/1999/xhtml";
      }
      return null;
    },
    set: function (v) {
      this._namespaceURI = v;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "data", {
    get: function () {
      if (this.nodeType === 3 || this.nodeType === 8) {
        if (this._data !== undefined) return this._data;
        if (nativeElementGetTextContent) {
          try { return String(nativeElementGetTextContent.call(this) || ""); } catch (e) {}
        }
      }
      return this.textContent || "";
    },
    set: function (v) {
      const str = v === null ? "" : String(v);
      if (this.nodeType === 3 || this.nodeType === 8) {
        let cur = "";
        if (this._data !== undefined) {
          cur = String(this._data);
        } else if (nativeElementGetTextContent) {
          try { cur = String(nativeElementGetTextContent.call(this) || ""); } catch (e) {}
        }
        characterDataReplaceData(this, 0, cur.length, str);
        return;
      }
      this.textContent = str;
      if (typeof notifyMutation === "function") {
        notifyMutation(new MutationRecord("characterData", this));
      }
    },
    configurable: true,
  });

  if (!proto.lookupNamespaceURI) {
    proto.lookupNamespaceURI = Node.prototype.lookupNamespaceURI;
  }

  if (!proto.append) {
    proto.append = function (...nodes) {
      if (nodes.length === 0) return;
      this.appendChild(convertNodesToFragment(nodes, this.ownerDocument));
    };
    markNative(proto.append, "append");
  }

  if (!proto.prepend) {
    proto.prepend = function (...nodes) {
      if (nodes.length === 0) return;
      this.insertBefore(convertNodesToFragment(nodes, this.ownerDocument), this.firstChild || null);
    };
    markNative(proto.prepend, "prepend");
  }

  if (!proto.replaceChildren) {
    proto.replaceChildren = function (...nodes) {
      replaceChildrenImpl(this, nodes);
    };
    markNative(proto.replaceChildren, "replaceChildren");
  }

  proto.remove = function () {
    this._capsurf_disconnected = true;
    const t = String(this.tagName || "").toLowerCase();
    if (t === "iframe" || t === "frame") {
      try {
        Object.defineProperty(this, "contentWindow", {
          configurable: true,
          get: function () {
            if (!this.isConnected || this._capsurf_disconnected) return null;
            try { delete this.contentWindow; } catch (e) {}
            return this.contentWindow;
          },
        });
      } catch (e) {}
    }
    const parent = this.parentElement || this.parentNode;
    if (parent && parent.removeChild) {
      parent.removeChild(this);
    }
  };
  markNative(proto.remove, "remove");

  // Children and Element Traversal ([SameObject] semantics)
  Object.defineProperty(proto, "children", {
    get: function () {
      return getElementChildrenCollection(this);
    },
    configurable: true,
  });

  Object.defineProperty(proto, "firstElementChild", {
    get: function () {
      const kids = this.children;
      return (kids && kids.length > 0) ? kids[0] : null;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "lastElementChild", {
    get: function () {
      const kids = this.children;
      return (kids && kids.length > 0) ? kids[kids.length - 1] : null;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "childElementCount", {
    get: function () {
      const kids = this.children;
      return kids ? kids.length : 0;
    },
    configurable: true,
  });

  const origPrevSibDesc = Object.getOwnPropertyDescriptor(proto, "previousSibling");
  const nodePrevSibDesc = typeof Node !== "undefined" ? Object.getOwnPropertyDescriptor(Node.prototype, "previousSibling") : null;
  if (nodePrevSibDesc && nodePrevSibDesc.get) {
    Object.defineProperty(proto, "previousSibling", {
      get: function () {
        if (origPrevSibDesc && origPrevSibDesc.get) {
          const v = origPrevSibDesc.get.call(this);
          if (v) return v;
        }
        return nodePrevSibDesc.get.call(this);
      },
      configurable: true,
    });
  }

  const origNextSibDesc = Object.getOwnPropertyDescriptor(proto, "nextSibling");
  const nodeNextSibDesc = typeof Node !== "undefined" ? Object.getOwnPropertyDescriptor(Node.prototype, "nextSibling") : null;
  if (nodeNextSibDesc && nodeNextSibDesc.get) {
    Object.defineProperty(proto, "nextSibling", {
      get: function () {
        if (origNextSibDesc && origNextSibDesc.get) {
          const v = origNextSibDesc.get.call(this);
          if (v) return v;
        }
        return nodeNextSibDesc.get.call(this);
      },
      configurable: true,
    });
  }

  Object.defineProperty(proto, "previousElementSibling", {
    get: function () {
      let sib = this.previousSibling;
      while (sib) {
        if (sib.nodeType === 1) return sib;
        sib = sib.previousSibling;
      }
      return null;
    },
    configurable: true,
  });

  Object.defineProperty(proto, "nextElementSibling", {
    get: function () {
      let sib = this.nextSibling;
      while (sib) {
        if (sib.nodeType === 1) return sib;
        sib = sib.nextSibling;
      }
      return null;
    },
    configurable: true,
  });

  // classList getter
  Object.defineProperty(proto, "classList", {
    get: function () {
      if (!this._classList) {
        const self = this;
        this._classList = new DOMTokenList(
          function () {
            const cn = self.className;
            if (typeof cn === "string") return cn;
            if (cn && typeof cn.baseVal === "string") return cn.baseVal;
            return (self.getAttribute && self.getAttribute("class")) || "";
          },
          function (val) {
            if (self.setAttribute) {
              self.setAttribute("class", String(val));
            } else {
              self.className = val;
            }
            if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyCssStyleChange === "function") {
              globalThis.__capsurf_notifyCssStyleChange(self);
            }
          }
        );
      }
      return this._classList;
    },
    set: function (val) {
      const cl = this.classList;
      if (cl) cl.value = String(val);
    },
    configurable: true,
  });

  // part getter/setter ([SameObject, PutForwards=value] readonly attribute DOMTokenList part)
  Object.defineProperty(proto, "part", {
    get: function () {
      if (!this || this === proto || typeof this.getAttribute !== "function") {
        throw new TypeError("Illegal invocation");
      }
      if (!this._partList) {
        const self = this;
        this._partList = new DOMTokenList(
          function () { return self.getAttribute("part") || ""; },
          function (val) {
            if (self.setAttribute) self.setAttribute("part", String(val));
            if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyCssStyleChange === "function") {
              globalThis.__capsurf_notifyCssStyleChange(self);
            }
          }
        );
      }
      return this._partList;
    },
    set: function (v) {
      if (!this || this === proto || typeof this.getAttribute !== "function") {
        throw new TypeError("Illegal invocation");
      }
      this.part.value = v == null ? "" : String(v);
    },
    enumerable: true,
    configurable: true,
  });

  // relList getter/setter (HTML a/area/link, SVG a, MathML a)
  Object.defineProperty(proto, "relList", {
    get: function () {
      const ns = this.namespaceURI;
      const local = String(this.localName || this.tagName || "").toLowerCase();
      const ok =
        (ns === "http://www.w3.org/1999/xhtml" && (local === "a" || local === "area" || local === "link" || local === "form")) ||
        ((ns === "http://www.w3.org/2000/svg" || ns === "http://www.w3.org/1998/Math/MathML") && local === "a");
      if (!ok) return undefined;
      if (!this._relList) {
        const self = this;
        const supportedRel = local === "link"
          ? new Set(["stylesheet", "icon", "preload", "prefetch", "preconnect", "dns-prefetch", "modulepreload", "canonical", "manifest", "alternate", "pingback"])
          : new Set(["noopener", "noreferrer", "opener"]);
        this._relList = new DOMTokenList(
          function () {
            return (self.getAttribute && self.getAttribute("rel")) || "";
          },
          function (val) {
            if (self.setAttribute) self.setAttribute("rel", String(val));
          },
          supportedRel
        );
      }
      return this._relList;
    },
    set: function (v) {
      if (this.relList === undefined) return;
      if (this.setAttribute) this.setAttribute("rel", String(v));
    },
    configurable: true,
  });

  // Private internal slots stored in WeakMaps to avoid leaking own properties on Element instances
  const elementStyleProxyMap = new WeakMap();
  const elementAttrsMap = new WeakMap();
  const elementAttrListMap = new WeakMap();
  const elementDisplayNoneMap = new WeakMap();

  Object.defineProperty(proto, "_attrs", {
    get: function () { return elementAttrsMap.get(this); },
    set: function (v) { elementAttrsMap.set(this, v); },
    configurable: true,
  });
  Object.defineProperty(proto, "_attrList", {
    get: function () { return elementAttrListMap.get(this); },
    set: function (v) { elementAttrListMap.set(this, v); },
    configurable: true,
  });
  Object.defineProperty(proto, "_displayNone", {
    get: function () { return elementDisplayNoneMap.get(this); },
    set: function (v) { elementDisplayNoneMap.set(this, v); },
    configurable: true,
  });

  // style getter/setter
  Object.defineProperty(proto, "style", {
    get: function () {
      let sp = this._styleProxy;
      if (!sp) {
        sp = globalThis.__capsurf_createStyleProxy(this);
        this._styleProxy = sp;
      }
      return sp;
    },
    set: function (val) {
      this.style.cssText = val == null ? "" : String(val);
    },
    configurable: true,
  });

  // Internal attribute synchronization
  proto._syncAttrs = function () {
    if (!this._attrs) {
      this._attrs = new Map();
      this._attrList = [];
      const isHtml = isHtmlElement(this);
      const isSvg = this.namespaceURI === "http://www.w3.org/2000/svg";
      const SVG_ATTR_CASE = isSvg ? {
        attributename: "attributeName",
        attributetype: "attributeType",
        basefrequency: "baseFrequency",
        clippathunits: "clipPathUnits",
        gradienttransform: "gradientTransform",
        gradientunits: "gradientUnits",
        markerheight: "markerHeight",
        markerunits: "markerUnits",
        markerwidth: "markerWidth",
        maskcontentunits: "maskContentUnits",
        maskunits: "maskUnits",
        patterncontentunits: "patternContentUnits",
        patterntransform: "patternTransform",
        patternunits: "patternUnits",
        preserveaspectratio: "preserveAspectRatio",
        primitiveunits: "primitiveUnits",
        spreadmethod: "spreadMethod",
        startoffset: "startOffset",
        stddeviation: "stdDeviation",
        textlength: "textLength",
        viewbox: "viewBox",
        xchannelselector: "xChannelSelector",
        ychannelselector: "yChannelSelector",
      } : null;
      if (typeof this._getRawAttrs === "function") {
        const raw = this._getRawAttrs();
        if (raw && _elIsArray(raw)) {
          for (let i = 0; i < raw.length; i++) {
            const item = raw[i];
            if (item && item.name) {
              const asciiLower = item.name.replace(/[A-Z]/g, (c) => String.fromCharCode(c.charCodeAt(0) + 32));
              const adjName = isHtml
                ? asciiLower
                : ((SVG_ATTR_CASE && SVG_ATTR_CASE[asciiLower]) ? SVG_ATTR_CASE[asciiLower] : item.name);
              const colon = adjName.indexOf(":");
              const prefix = colon !== -1 ? adjName.slice(0, colon) : null;
              const localName = colon !== -1 ? adjName.slice(colon + 1) : adjName;
              let ns = null;
              if (!isHtml) {
                if (prefix === "xml") ns = "http://www.w3.org/XML/1998/namespace";
                else if (prefix === "xmlns" || adjName === "xmlns") ns = "http://www.w3.org/2000/xmlns/";
                else if (prefix === "xlink") ns = "http://www.w3.org/1999/xlink";
              }
              const entry = {
                name: adjName,
                value: item.value || "",
                namespaceURI: ns,
                localName: localName,
                prefix: prefix,
              };
              this._attrList.push(entry);
              const mapKey = isHtml ? asciiLower : adjName;
              this._attrs.set(mapKey, entry);
            }
          }
        }
      }
      if (this.id && !this._attrs.has("id")) {
        const entry = { name: "id", value: this.id, namespaceURI: null, localName: "id", prefix: null };
        this._attrList.push(entry);
        this._attrs.set("id", entry);
      }
      if (this.className && typeof this.className === "string" && !this._attrs.has("class")) {
        const entry = { name: "class", value: this.className, namespaceURI: null, localName: "class", prefix: null };
        this._attrList.push(entry);
        this._attrs.set("class", entry);
      }
      if (this.hasAttribute && this.hasAttribute("style") && !this._attrs.has("style")) {
        const entry = { name: "style", value: this.getAttribute("style") || "", namespaceURI: null, localName: "style", prefix: null };
        this._attrList.push(entry);
        this._attrs.set("style", entry);
      }
    }
  };

  if (!Object.getOwnPropertyDescriptor(proto, "currentCSSZoom")) {
    Object.defineProperty(proto, "currentCSSZoom", {
      get: function () {
        if (!this.isConnected) return 1;
        let total = 1;
        let cur = this;
        while (cur && cur.nodeType === 1) {
          const cs = (typeof getComputedStyle === "function") ? getComputedStyle(cur) : null;
          if (!cs || cs.display === "none") return 1;
          const rawZoom = String(cs.zoom || "1").trim();
          if (rawZoom && rawZoom !== "normal" && rawZoom !== "1") {
            let z = parseFloat(rawZoom);
            if (rawZoom.endsWith("%")) z /= 100;
            if (Number.isFinite(z) && z > 0) total *= z;
          }
          cur = cur.parentElement;
        }
        return total;
      },
      configurable: true,
    });
  }

  // attributes getter returning live NamedNodeMap
  Object.defineProperty(proto, "attributes", {
    get: function () {
      if (!this._attributesMap) {
        this._attributesMap = new NamedNodeMap(this);
      } else {
        this._attributesMap._sync();
      }
      return this._attributesMap;
    },
    configurable: true,
  });

  // setAttribute
  if (typeof global.__capsurf_patchElementCore === "function") global.__capsurf_patchElementCore(proto);
  // Wrap id & className accessors if present
  const idDesc = Object.getOwnPropertyDescriptor(proto, "id");
  if (idDesc && idDesc.set) {
    const origIdSet = idDesc.set;
    Object.defineProperty(proto, "id", {
      get: idDesc.get,
      set: function (v) {
        origIdSet.call(this, v);
        const str = String(v);
        if (!this._attrs) this._syncAttrs();
        const entry = { name: "id", value: str, namespaceURI: null, localName: "id", prefix: null };
        this._attrs.set("id", entry);
        if (this._attrList) {
          let found = false;
          for (let i = 0; i < this._attrList.length; i++) {
            if (this._attrList[i].name.toLowerCase() === "id") {
              this._attrList[i].value = str;
              found = true;
              break;
            }
          }
          if (!found) this._attrList.push(entry);
        }
        if (this._attributesMap) this._attributesMap._sync();
        if (this.isConnected && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncNamedGlobals === "function") {
          globalThis.__capsurf_syncNamedGlobals();
        }
      },
      configurable: true,
    });
  }
  const _pointerCaptures = new WeakMap();
  if (!proto.setPointerCapture) {
    proto.setPointerCapture = markNative(function (pointerId) {
      let set = _pointerCaptures.get(this);
      if (!set) {
        set = new Set();
        _pointerCaptures.set(this, set);
      }
      set.add(Number(pointerId));
    }, "setPointerCapture");
  }
  if (!proto.releasePointerCapture) {
    proto.releasePointerCapture = markNative(function (pointerId) {
      const set = _pointerCaptures.get(this);
      if (set) set.delete(Number(pointerId));
    }, "releasePointerCapture");
  }
  if (!proto.hasPointerCapture) {
    proto.hasPointerCapture = markNative(function (pointerId) {
      const set = _pointerCaptures.get(this);
      return Boolean(set && set.has(Number(pointerId)));
    }, "hasPointerCapture");
  }
  const clsDesc = Object.getOwnPropertyDescriptor(proto, "className");
  const origClsGet = clsDesc ? clsDesc.get : null;
  const origClsSet = clsDesc ? clsDesc.set : null;
  Object.defineProperty(proto, "className", {
    get: function () {
      if (!isHtmlElement(this)) {
        if (!this._svgClassName) {
          const animStr = Object.create(SVGAnimatedString.prototype);
          animStr._element = this;
          this._svgClassName = animStr;
        }
        return this._svgClassName;
      }
      if (origClsGet) return origClsGet.call(this);
      return this.getAttribute("class") || "";
    },
    set: function (v) {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_ensureBeforeChangeSnapshot === "function") {
        globalThis.__capsurf_ensureBeforeChangeSnapshot(this);
      }
      if (!isHtmlElement(this) && typeof v === "object" && v !== null && v.baseVal !== undefined) {
        v = v.baseVal;
      }
      if (origClsSet) {
        origClsSet.call(this, v);
      }
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
      }
      const str = String(v);
      if (!this._attrs) this._syncAttrs();
      if (str) {
        const entry = { name: "class", value: str, namespaceURI: null, localName: "class", prefix: null };
        this._attrs.set("class", entry);
        if (this._attrList) {
          let found = false;
          for (let i = 0; i < this._attrList.length; i++) {
            if (this._attrList[i].name.toLowerCase() === "class") {
              this._attrList[i].value = str;
              found = true;
              break;
            }
          }
          if (!found) this._attrList.push(entry);
        }
      } else {
        this._attrs.delete("class");
        if (this._attrList) {
          for (let i = 0; i < this._attrList.length; i++) {
            if (this._attrList[i].name.toLowerCase() === "class") {
              this._attrList.splice(i, 1);
              break;
            }
          }
        }
      }
      if (this._attributesMap) this._attributesMap._sync();
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyCssStyleChange === "function") {
        globalThis.__capsurf_notifyCssStyleChange(this);
      }
    },
    configurable: true,
  });

  // toggleAttribute
  // Directionality helpers (WHATWG HTML §3.2.6.4 + Shadow DOM + Selectors 4 :dir())
  function getElementDirAttr(el) {
    if (!el || el.nodeType !== 1 || typeof el.getAttribute !== "function") return "";
    const raw = el.getAttribute("dir");
    if (!raw) return "";
    const v = String(raw).trim().toLowerCase();
    if (v === "ltr" || v === "rtl" || v === "auto") return v;
    return "";
  }

  const getNodeDirectionality = (el) => globalThis.__capsurf_getNodeDirectionality(el);

  if (!Object.getOwnPropertyDescriptor(proto, "dir")) {
    Object.defineProperty(proto, "dir", {
      get: function () { return getElementDirAttr(this); },
      set: function (v) { this.setAttribute("dir", v == null ? "" : String(v)); },
      configurable: true,
    });
  }

  // Fallback firstChild / lastChild to _children when native DOM lacks JS-only children (e.g. CDATASection/PI)
  const origElFirstChildDesc = Object.getOwnPropertyDescriptor(proto, "firstChild") ||
    (global.Node && global.Node.prototype ? Object.getOwnPropertyDescriptor(global.Node.prototype, "firstChild") : null);
  const origElLastChildDesc = Object.getOwnPropertyDescriptor(proto, "lastChild") ||
    (global.Node && global.Node.prototype ? Object.getOwnPropertyDescriptor(global.Node.prototype, "lastChild") : null);
  if (origElFirstChildDesc && typeof origElFirstChildDesc.get === "function") {
    const origGet = origElFirstChildDesc.get;
    Object.defineProperty(proto, "firstChild", {
      get: function () {
        let out = origGet.call(this);
        if (!out && this._children && this._children.length > 0) out = this._children[0];
        return (out && out.nodeType === 1 && typeof upgradeElement === "function") ? upgradeElement(out) : out;
      },
      configurable: true,
    });
  }
  if (origElLastChildDesc && typeof origElLastChildDesc.get === "function") {
    const origGet = origElLastChildDesc.get;
    Object.defineProperty(proto, "lastChild", {
      get: function () {
        let res = origGet.call(this);
        if (this._children && this._children.length > 0 && !(res && (!this._children || this._children.length === 0))) {
          res = this._children[this._children.length - 1];
        }
        return (res && res.nodeType === 1 && typeof upgradeElement === "function") ? upgradeElement(res) : res;
      },
      configurable: true,
    });
  }

  // matches & closest
  const origProtoMatches = typeof proto.matches === "function" ? proto.matches : null;
  proto.matches = function (selector) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'matches' on 'Element': 1 argument required, but only 0 present.");
    }
    if (typeof validateSelector === "function") {
      selector = validateSelector(selector);
    }
    if (typeof stripPseudoElementSelectors === "function") {
      selector = stripPseudoElementSelectors(String(selector));
      if (!selector) return false;
    }
    const s = String(selector).trim();
    const dirCheckRe = /:dir\(([^)]*)\)/gi;
    let dcm;
    while ((dcm = dirCheckRe.exec(s)) !== null) {
      if (!/^\s*[a-zA-Z_-][a-zA-Z0-9_-]*\s*$/.test(dcm[1])) {
        throw new DOMException("The provided selector is invalid.", "SyntaxError");
      }
    }
    const dirMatch = s.match(/^:dir\(\s*([a-zA-Z0-9_-]+)\s*\)$/i);
    if (dirMatch) {
      const targetDir = dirMatch[1].toLowerCase();
      if (targetDir !== "ltr" && targetDir !== "rtl") {
        return false;
      }
      return getNodeDirectionality(this) === targetDir;
    }
    if (/::slotted\(/i.test(s) && s.indexOf(":not(") === -1) return false;
    if (origProtoMatches && s.indexOf("&") === -1) {
      try {
        if (origProtoMatches.call(this, selector)) return true;
        const rootNode = typeof this.getRootNode === "function" ? this.getRootNode() : null;
        if (!(rootNode && rootNode.host) &&
            !(s.includes("[") && (s.includes("\\") || s.includes("\0") || /[^\x00-\x7f]/.test(s))) &&
            !/:(?:is|where|has|not|scope|defined|state|dir|valid|invalid|first-child|last-child|only-child|first-of-type|last-of-type|only-of-type|nth-)/i.test(s)) {
          return false;
        }
      } catch (e) {
        if (e && e.name === "SyntaxError") throw e;
      }
    }
    if (s.indexOf("&") !== -1 && typeof matchesElementSelector === "function") {
      const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
      const sr = doc ? doc.documentElement : null;
      return matchesElementSelector(this, s, sr, true);
    }
    if (s === ":checked") return Boolean(this.checked || (String(this.tagName || "").toUpperCase() === "OPTION" && this.selected));
    if (s === ":disabled") return isElementActuallyDisabled(this);
    if (s === ":enabled") return isElementCanBeDisabled(this) && !isElementActuallyDisabled(this);
    if (s === ":focus") return Boolean(typeof document !== "undefined" && (document._activeElement === this || document.activeElement === this));
    if (s.endsWith(":focus")) {
      const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
      if (!doc || (doc._activeElement !== this && doc.activeElement !== this)) return false;
      const base = s.slice(0, -6).trim();
      if (!base || base === "*") return true;
      return this.matches(base);
    }
    if (s === "*") return true;
    if (s.startsWith("#") && this.id === s.slice(1)) return true;
    if (s.startsWith(".") && this.classList.contains(s.slice(1))) return true;
    if (s.toLowerCase() === this.localName) return true;
    const root = typeof this.getRootNode === "function" ? this.getRootNode() : (this.ownerDocument || (typeof document !== "undefined" ? document : null));
    if (typeof matchesElementSelector === "function") {
      try {
        const scopeEl = (root && root.nodeType === 9) ? root.documentElement : root;
        return matchesElementSelector(this, s, scopeEl, true);
      } catch (e) {
        if (e && e.name === "SyntaxError") throw e;
      }
    }
    if (root && typeof root.querySelectorAll === "function") {
      try {
        const matches = root.querySelectorAll(s);
        for (let i = 0; i < matches.length; i++) {
          if (matches[i] === this) return true;
        }
      } catch (e) {
        if (e && e.name === "SyntaxError") throw e;
      }
    }
    return false;
  };
  markNative(proto.matches, "matches");
  proto.webkitMatchesSelector = function (selector) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'webkitMatchesSelector' on 'Element': 1 argument required, but only 0 present.");
    }
    return this.matches(String(selector));
  };
  markNative(proto.webkitMatchesSelector, "webkitMatchesSelector");

  if (!proto.closest) {
    proto.closest = function (selector) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'closest' on 'Element': 1 argument required, but only 0 present.");
      }
      if (typeof validateSelector === "function") {
        selector = validateSelector(selector);
      }
      if (typeof stripPseudoElementSelectors === "function") {
        selector = stripPseudoElementSelectors(String(selector));
        if (!selector) return null;
      }
      const s = String(selector).trim();
      const useScopeMatch = typeof matchesElementSelector === "function" && /:scope(?![a-zA-Z0-9_-]|[^\x00-\x7f])/i.test(s);
      let curr = this;
      while (curr && curr.nodeType === ELEMENT_NODE) {
        if (useScopeMatch) {
          if (matchesElementSelector(curr, s, this, true)) return curr;
        } else if (curr.matches && curr.matches(s)) {
          return curr;
        }
        curr = curr.parentElement;
      }
      return null;
    };
    markNative(proto.closest, "closest");
  }

  if (!("role" in proto)) {
    Object.defineProperty(proto, "role", {
      get: function () {
        return typeof this.getAttribute === "function" ? this.getAttribute("role") : null;
      },
      set: function (v) {
        if (v === null || v === undefined) {
          if (typeof this.removeAttribute === "function") this.removeAttribute("role");
        } else {
          if (typeof this.setAttribute === "function") this.setAttribute("role", String(v));
        }
      },
      configurable: true,
    });
  }

  const ARIA_STRING_PROPS = [
    "ariaActiveDescendant", "ariaAtomic", "ariaAutoComplete", "ariaBrailleLabel",
    "ariaBrailleRoleDescription", "ariaBusy", "ariaChecked", "ariaColCount",
    "ariaColIndex", "ariaColIndexText", "ariaColSpan", "ariaCurrent",
    "ariaDescription", "ariaDisabled", "ariaExpanded", "ariaHasPopup",
    "ariaHidden", "ariaInvalid", "ariaKeyShortcuts", "ariaLabel",
    "ariaLevel", "ariaLive", "ariaModal", "ariaMultiLine",
    "ariaMultiSelectable", "ariaOrientation", "ariaPlaceholder", "ariaPosInSet",
    "ariaPressed", "ariaReadOnly", "ariaRelevant", "ariaRequired",
    "ariaRoleDescription", "ariaRowCount", "ariaRowIndex", "ariaRowIndexText",
    "ariaRowSpan", "ariaSelected", "ariaSetSize", "ariaSort",
    "ariaValueMax", "ariaValueMin", "ariaValueNow", "ariaValueText"
  ];
  for (let i = 0; i < ARIA_STRING_PROPS.length; i++) {
    const prop = ARIA_STRING_PROPS[i];
    if (prop in proto) continue;
    const attr = "aria-" + prop.slice(4).toLowerCase();
    Object.defineProperty(proto, prop, {
      get: function () {
        return typeof this.getAttribute === "function" ? this.getAttribute(attr) : null;
      },
      set: function (v) {
        if (v === null || v === undefined) {
          if (typeof this.removeAttribute === "function") this.removeAttribute(attr);
        } else {
          if (typeof this.setAttribute === "function") this.setAttribute(attr, String(v));
        }
      },
      configurable: true,
    });
  }

  if (!("ariaActiveDescendantElement" in proto)) {
    Object.defineProperty(proto, "ariaActiveDescendantElement", {
      get: function () {
        const exp = this._ariaExplicitMap ? this._ariaExplicitMap.get("aria-activedescendant") : undefined;
        if (exp !== undefined) {
          if (exp === null) return null;
          if (typeof this.getRootNode === "function" && typeof exp.getRootNode === "function" && this.getRootNode() === exp.getRootNode()) {
            return exp;
          }
          return null;
        }
        const id = this.getAttribute ? this.getAttribute("aria-activedescendant") : null;
        if (!id) return null;
        const root = typeof this.getRootNode === "function" ? this.getRootNode() : this.ownerDocument;
        return (root && typeof root.getElementById === "function") ? (root.getElementById(id.trim()) || null) : null;
      },
      set: function (v) {
        if (v === null || v === undefined) {
          if (this._ariaExplicitMap) this._ariaExplicitMap.delete("aria-activedescendant");
          if (this.removeAttribute) {
            this._settingAriaRef = true;
            try { this.removeAttribute("aria-activedescendant"); } finally { this._settingAriaRef = false; }
          }
          return;
        }
        if (typeof Element === "function" && !(v instanceof Element)) {
          throw new TypeError("Failed to set 'ariaActiveDescendantElement': value is not an Element.");
        }
        if (!this._ariaExplicitMap) this._ariaExplicitMap = new Map();
        this._ariaExplicitMap.set("aria-activedescendant", v);
        if (this.setAttribute) {
          this._settingAriaRef = true;
          try { this.setAttribute("aria-activedescendant", ""); } finally { this._settingAriaRef = false; }
        }
      },
      configurable: true,
    });
  }

  const ARIA_ELEMENTS_PROPS = [
    ["ariaControlsElements", "aria-controls"],
    ["ariaDescribedByElements", "aria-describedby"],
    ["ariaDetailsElements", "aria-details"],
    ["ariaErrorMessageElements", "aria-errormessage"],
    ["ariaFlowToElements", "aria-flowto"],
    ["ariaLabelledByElements", "aria-labelledby"],
    ["ariaOwnsElements", "aria-owns"],
  ];
  for (let i = 0; i < ARIA_ELEMENTS_PROPS.length; i++) {
    const [prop, attr] = ARIA_ELEMENTS_PROPS[i];
    if (prop in proto) continue;
    Object.defineProperty(proto, prop, {
      get: function () {
        const exp = this._ariaExplicitMap ? this._ariaExplicitMap.get(attr) : undefined;
        if (exp !== undefined) {
          if (exp === null) return null;
          const selfRoot = typeof this.getRootNode === "function" ? this.getRootNode() : null;
          const out = [];
          for (let j = 0; j < exp.length; j++) {
            const el = exp[j];
            if (el && (!selfRoot || (typeof el.getRootNode === "function" && el.getRootNode() === selfRoot))) {
              out.push(el);
            }
          }
          return out;
        }
        const raw = this.getAttribute ? this.getAttribute(attr) : null;
        if (raw === null) return null;
        const ids = String(raw).trim().split(/\s+/).filter(Boolean);
        const root = typeof this.getRootNode === "function" ? this.getRootNode() : this.ownerDocument;
        const out = [];
        for (let j = 0; j < ids.length; j++) {
          const hit = (root && typeof root.getElementById === "function") ? root.getElementById(ids[j]) : null;
          if (hit) out.push(hit);
        }
        return out;
      },
      set: function (v) {
        if (v === null || v === undefined) {
          if (this._ariaExplicitMap) this._ariaExplicitMap.delete(attr);
          if (this.removeAttribute) {
            this._settingAriaRef = true;
            try { this.removeAttribute(attr); } finally { this._settingAriaRef = false; }
          }
          return;
        }
        const arr = Array.from(v);
        for (let j = 0; j < arr.length; j++) {
          if (typeof Element === "function" && !(arr[j] instanceof Element)) {
            throw new TypeError("Failed to set '" + prop + "': item is not an Element.");
          }
        }
        if (!this._ariaExplicitMap) this._ariaExplicitMap = new Map();
        this._ariaExplicitMap.set(attr, arr);
        if (this.setAttribute) {
          this._settingAriaRef = true;
          try { this.setAttribute(attr, ""); } finally { this._settingAriaRef = false; }
        }
      },
      configurable: true,
    });
  }

  // getClientRects
  // Scroll and Box Geometry properties
  function triggerScrollEvents(el) {
    if (!el) return;
    const Ev = (typeof Event !== "undefined")
      ? Event
      : ((typeof global !== "undefined" && global.Event) || (typeof globalThis !== "undefined" && globalThis.Event) || null);
    if (!Ev) return;

    const scrollEv = new Ev("scroll", { bubbles: false, cancelable: false });
    scrollEv._isTrusted = true;
    if (typeof dispatchTrustedEvent === "function") {
      dispatchTrustedEvent(el, scrollEv);
    } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
      global.__capsurf_dispatchTrustedEvent(el, scrollEv);
    } else if (typeof el.dispatchEvent === "function") {
      scrollEv._isTrusted = true;
      el.dispatchEvent(scrollEv);
    }

    if (el._scrollendTimer) {
      clearTimeout(el._scrollendTimer);
    }
    el._scrollendTimer = setTimeout(function () {
      el._scrollendTimer = null;
      const endEv = new Ev("scrollend", { bubbles: false, cancelable: false });
      endEv._isTrusted = true;
      if (typeof dispatchTrustedEvent === "function") {
        dispatchTrustedEvent(el, endEv);
      } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
        global.__capsurf_dispatchTrustedEvent(el, endEv);
      } else if (typeof el.dispatchEvent === "function") {
        endEv._isTrusted = true;
        el.dispatchEvent(endEv);
      }
    }, 20);
  }

  Object.defineProperty(proto, "scrollTop", {
    get: function () {
      const doc = this.ownerDocument;
      if (!doc || !doc.defaultView) return 0;
      if (this === document.documentElement) {
        return (typeof window !== "undefined" && (window.scrollY || window.pageYOffset)) || this._scrollTop || 0;
      }
      return this._scrollTop || 0;
    },
    set: function (v) {
      const doc = this.ownerDocument;
      if (!doc || !doc.defaultView) return;
      const num = Number(v) || 0;
      let target = Math.max(0, num);
      const sh = this.scrollHeight;
      const ch = this.clientHeight;
      if (ch > 0) {
        target = Math.min(target, Math.max(0, sh - ch));
      }
      const prev = this._scrollTop || 0;
      this._scrollTop = target;
      if (this === document.documentElement && typeof window !== "undefined" && typeof window.scrollTo === "function") {
        window.scrollTo(window.scrollX || 0, target);
        return;
      }
      if (prev !== target) {
        triggerScrollEvents(this);
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "scrollLeft", {
    get: function () {
      const doc = this.ownerDocument;
      if (!doc || !doc.defaultView) return 0;
      if (this === document.documentElement) {
        return (typeof window !== "undefined" && (window.scrollX || window.pageXOffset)) || this._scrollLeft || 0;
      }
      return this._scrollLeft || 0;
    },
    set: function (v) {
      const doc = this.ownerDocument;
      if (!doc || !doc.defaultView) return;
      const num = Number(v) || 0;
      let target = Math.max(0, num);
      const sw = this.scrollWidth;
      const cw = this.clientWidth;
      if (cw > 0) {
        target = Math.min(target, Math.max(0, sw - cw));
      }
      const prev = this._scrollLeft || 0;
      this._scrollLeft = target;
      if (this === document.documentElement && typeof window !== "undefined" && typeof window.scrollTo === "function") {
        window.scrollTo(target, window.scrollY || 0);
        return;
      }
      if (prev !== target) {
        triggerScrollEvents(this);
      }
    },
    configurable: true,
  });

  const getScrollParent = (n) => globalThis.__capsurf_getScrollParent(n);
  const isHiddenInClosedDetails = (n) => globalThis.__capsurf_isHiddenInClosedDetails(n);
  const isElementInlineOrJsDisplayNone = (el) => globalThis.__capsurf_isElementInlineOrJsDisplayNone(el);
  const isElementDisplayNone = (el) => globalThis.__capsurf_isElementDisplayNone(el);
  const getBorderWidthPx = (el, s) => globalThis.__capsurf_getBorderWidthPx(el, s);
  const getComputedPosition = (el) => globalThis.__capsurf_getComputedPosition(el);
  const isOverflowClipped = (el) => globalThis.__capsurf_isOverflowClipped(el);
  const getDocRectForScroll = (el, c) => globalThis.__capsurf_getDocRectForScroll(el, c, typeof origGetBoundingClientRect === "function" ? origGetBoundingClientRect : undefined);
  const collectRootScrollExtents = (r, isDoc) => globalThis.__capsurf_collectRootScrollExtents(r, isDoc, typeof origGetBoundingClientRect === "function" ? origGetBoundingClientRect : undefined);
  const computeElementScrollExtents = (el) => globalThis.__capsurf_computeElementScrollExtents(el);

  function makeDomRect(x, y, width, height) {
    if (typeof DOMRect === "function") {
      return new DOMRect(x, y, width, height);
    }
    const nx = x || 0, ny = y || 0, nw = width || 0, nh = height || 0;
    const obj = {
      x: nx,
      y: ny,
      width: nw,
      height: nh,
      top: ny,
      right: nx + nw,
      bottom: ny + nh,
      left: nx,
    };
    obj.toJSON = function () {
      return { x: this.x, y: this.y, width: this.width, height: this.height, top: this.top, right: this.right, bottom: this.bottom, left: this.left };
    };
    return obj;
  }

  let inSiblingOffsetCalc = false;
  function getShadowEffectiveText(el) {
    if (!el) return "";
    let txt = String(el.textContent || "").trim();
    if (txt.length > 0) return txt;
    const t = String(el.localName || el.tagName || "").toUpperCase();
    const collectSlot = function (sl) {
      if (!sl || typeof sl.assignedNodes !== "function") return "";
      const nodes = sl.assignedNodes({ flatten: true });
      let s = "";
      for (let i = 0; i < nodes.length; i++) {
        if (nodes[i] && nodes[i].textContent) s += nodes[i].textContent;
      }
      return s.trim();
    };
    if (t === "SLOT") return collectSlot(el);
    if (typeof el.querySelectorAll === "function") {
      const slots = el.querySelectorAll("slot");
      for (let i = 0; i < slots.length; i++) {
        txt = collectSlot(slots[i]);
        if (txt.length > 0) return txt;
      }
    }
    return "";
  }

  const origGetBoundingClientRect = proto.getBoundingClientRect;
  proto.getBoundingClientRect = function () {
    const fastCheck = (typeof this._nid === "number" && this._nid > 0 && origGetBoundingClientRect)
      ? isElementInlineOrJsDisplayNone(this)
      : isElementDisplayNone(this);
    if (fastCheck) {
      return makeDomRect(0, 0, 0, 0);
    }
    const rawR = (origGetBoundingClientRect && typeof this._nid === "number" && this._nid > 0)
      ? origGetBoundingClientRect.call(this)
      : null;
    const r = rawR || { x: 0, y: 0, width: 0, height: 0, left: 0, top: 0, right: 0, bottom: 0 };
    if (this._shadowRoot) {
      if (this._inShadowRect) {
        const hw = r.width || 800;
        const hx = r.x || 0;
        const hy = r.y || 0;
        return makeDomRect(hx, hy, hw, 0);
      }
      let explicitH = 0;
      if (this.style && this.style.height) explicitH = parseFloat(this.style.height) || 0;
      if (!explicitH && typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
        try {
          const hcs = window.getComputedStyle(this);
          if (hcs && hcs.height && hcs.height !== "auto") explicitH = parseFloat(hcs.height) || 0;
        } catch (e) {}
      }
      if (!explicitH) {
        this._inShadowRect = true;
        let shadowH = 0;
        try {
          const sKids = _elArrayFrom(this._shadowRoot.childNodes || this._shadowRoot._children || []);
          for (let i = 0; i < sKids.length; i++) {
            const sk = sKids[i];
            if (sk && sk.nodeType === 1) {
              const stag = String(sk.localName || sk.tagName || "").toLowerCase();
              if (stag === "style" || stag === "script") continue;
              const sr = typeof sk.getBoundingClientRect === "function" ? sk.getBoundingClientRect() : null;
              if (sr && sr.height > 0) {
                shadowH += sr.height;
              } else if (getShadowEffectiveText(sk).length > 0) {
                shadowH += 16;
              }
            } else if (sk && sk.nodeType === 3 && String(sk.textContent || "").trim().length > 0) {
              shadowH += 16;
            }
          }
        } finally {
          this._inShadowRect = false;
        }
        const hostW = r.width || 800;
        const hostX = r.x || 0;
        const hostY = r.y || 0;
        return makeDomRect(hostX, hostY, hostW, shadowH);
      }
    }
    if (r.width === 0 && r.height === 0 && r.x === 0 && r.y === 0) {
      const tag = String(this.tagName || this.localName || "").toUpperCase();
      if (tag === "IMG") {
        const nw = Number(this.naturalWidth || 0);
        const nh = Number(this.naturalHeight || 0);
        if (nw > 0 || nh > 0) {
          return makeDomRect(0, 0, nw, nh);
        }
      }
      let childW = 0, childH = 0;
      let selfCs = null;
      if (this.style) {
        if (this.style.width) childW = parseFloat(this.style.width) || 0;
        if (this.style.height) childH = parseFloat(this.style.height) || 0;
      }
      if ((docHasCssSheets() || (this.getAttribute && this.getAttribute("style"))) && typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
        try {
          selfCs = window.getComputedStyle(this);
          if (selfCs) {
            if (!childW && selfCs.width && selfCs.width !== "auto") childW = parseFloat(selfCs.width) || 0;
            if (!childH && selfCs.height && selfCs.height !== "auto") childH = parseFloat(selfCs.height) || 0;
          }
        } catch (e) {}
      }
      if (selfCs && selfCs.boxSizing !== "border-box") {
        const padL = parseFloat(selfCs.paddingLeft) || 0;
        const padR = parseFloat(selfCs.paddingRight) || 0;
        const padT = parseFloat(selfCs.paddingTop) || 0;
        const padB = parseFloat(selfCs.paddingBottom) || 0;
        const bdrL = getBorderWidthPx(this, "left");
        const bdrR = getBorderWidthPx(this, "right");
        const bdrT = getBorderWidthPx(this, "top");
        const bdrB = getBorderWidthPx(this, "bottom");
        if (childW > 0) childW += padL + padR + bdrL + bdrR;
        if (childH > 0) childH += padT + padB + bdrT + bdrB;
      }
      const parent = getScrollParent(this);
      if (childW === 0 && childH === 0 && parent && parent.nodeType === 1) {
        const rn = typeof this.getRootNode === "function" ? this.getRootNode() : null;
        if (rn && rn.host) {
          const txt = getShadowEffectiveText(this);
          if (txt.length > 0 || tag === "BUTTON" || tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA") {
            childW = Math.max(20, txt.length * 8 + 16);
            childH = 24;
          }
        }
      }
      if (childW === 0 && childH === 0 && (tag === "IFRAME" || tag === "VIDEO" || tag === "SVG")) {
        const hasAttrW = typeof this.hasAttribute === "function" && this.hasAttribute("width");
        const hasAttrH = typeof this.hasAttribute === "function" && this.hasAttribute("height");
        if (!hasAttrW && !hasAttrH) {
          childW = 300;
          childH = 150;
        }
      }
      if (childW === 0 && childH === 0 && typeof this._nid !== "number" && this.ownerDocument && (this.ownerDocument._iframeElement || (this.ownerDocument.defaultView && this.ownerDocument.defaultView.frameElement) || (typeof document !== "undefined" && this.ownerDocument !== document))) {
        const ownerIframe = this.ownerDocument._iframeElement || (this.ownerDocument.defaultView && this.ownerDocument.defaultView.frameElement) || null;
        if (tag === "HTML" || tag === "BODY" || tag === "FRAMESET") {
          const fr = ownerIframe && typeof ownerIframe.getBoundingClientRect === "function" ? ownerIframe.getBoundingClientRect() : null;
          childW = (fr && fr.width > 0) ? fr.width : 300;
          childH = (fr && fr.height > 0) ? fr.height : 150;
          return makeDomRect(0, 0, childW, childH);
        } else if (tag === "IFRAME" || tag === "FRAME") {
          childW = 300;
          childH = 150;
        } else {
          const txt = getShadowEffectiveText(this);
          if (txt.length > 0 || tag === "BUTTON" || tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA") {
            childW = Math.max(20, txt.length * 8 + 16);
            childH = 24;
          }
        }
      }
      if (childW === 0 && childH === 0 && (tag === "IFRAME" || tag === "VIDEO" || tag === "SVG")) {
        const hasAttrW = typeof this.hasAttribute === "function" && this.hasAttribute("width");
        const hasAttrH = typeof this.hasAttribute === "function" && this.hasAttribute("height");
        if (!hasAttrW && !hasAttrH) {
          childW = 300;
          childH = 150;
        }
      }
      if (parent && parent.nodeType === 1 && (childW > 0 || childH > 0)) {
        const winX = (typeof window !== "undefined" && (window.scrollX || window.pageXOffset)) || 0;
        const winY = (typeof window !== "undefined" && (window.scrollY || window.pageYOffset)) || 0;
        const pos = getComputedPosition(this);
        if (pos === "absolute" || pos === "fixed") {
          let absLeft = 0;
          let absTop = 0;
          if (this.style && this.style.left) absLeft = parseFloat(this.style.left) || 0;
          if (this.style && this.style.top) absTop = parseFloat(this.style.top) || 0;
          if (typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
            try {
              const cs = window.getComputedStyle(this);
              if (cs) {
                if (!this.style?.left && cs.left && cs.left !== "auto") absLeft = parseFloat(cs.left) || 0;
                if (!this.style?.top && cs.top && cs.top !== "auto") absTop = parseFloat(cs.top) || 0;
              }
            } catch (e) {}
          }
          if (pos === "fixed") {
            return makeDomRect(absLeft, absTop, childW, childH);
          }
          return makeDomRect(absLeft - winX, absTop - winY, childW, childH);
        }
        let pr;
        if (parent._shadowRoot && !parent._inShadowRect) {
          parent._inShadowRect = true;
          try {
            pr = parent.getBoundingClientRect();
          } finally {
            parent._inShadowRect = false;
          }
        } else {
          pr = parent.getBoundingClientRect();
        }
        if (!childW && !(this.style && (this.style.width === "0" || this.style.width === "0px"))) childW = pr.width;
        let offsetTop = 0;
        if (!inSiblingOffsetCalc) {
          const siblings = (this.parentNode && (this.parentNode.children || this.parentNode._children || this.parentNode.childNodes)) ||
                           (parent.children || parent._children || []);
          inSiblingOffsetCalc = true;
          try {
            for (let i = 0; i < siblings.length; i++) {
              const sib = siblings[i];
              if (sib === this) break;
              if (sib && sib.nodeType === 1) {
                let sh = (sib.getBoundingClientRect ? sib.getBoundingClientRect().height : 0) || 0;
                if (!sh && sib.style && sib.style.height) sh = parseFloat(sib.style.height) || 0;
                offsetTop += sh;
              }
            }
          } finally {
            inSiblingOffsetCalc = false;
          }
        }
        const marginL = (selfCs && parseFloat(selfCs.marginLeft)) || 0;
        const marginT = (selfCs && parseFloat(selfCs.marginTop)) || 0;
        let pPadL = 0, pPadT = 0;
        if (typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
          try {
            const pcs = window.getComputedStyle(parent);
            if (pcs) {
              pPadL = parseFloat(pcs.paddingLeft) || 0;
              pPadT = parseFloat(pcs.paddingTop) || 0;
            }
          } catch (e) {}
        }
        const pBdrL = getBorderWidthPx(parent, "left");
        const pBdrT = getBorderWidthPx(parent, "top");
        const relX = pr.left + pPadL + pBdrL + marginL;
        const relY = pr.top + pPadT + pBdrT + marginT + offsetTop - (parent._scrollTop || 0);
        return makeDomRect(relX, relY, childW, childH);
      }
      return makeDomRect(0, 0, 0, 0);
    }
    const winX = (typeof window !== "undefined" && (window.scrollX || window.pageXOffset)) || 0;
    const winY = (typeof window !== "undefined" && (window.scrollY || window.pageYOffset)) || 0;
    let scrollOffsetParentX = 0;
    let scrollOffsetParentY = 0;
    let cur = getScrollParent(this);
    while (cur && cur !== document.body && cur !== document.documentElement && cur !== document) {
      if (cur._scrollTop) scrollOffsetParentY += cur._scrollTop;
      if (cur._scrollLeft) scrollOffsetParentX += cur._scrollLeft;
      cur = getScrollParent(cur);
    }
    const x = r.x - winX - scrollOffsetParentX;
    const y = r.y - winY - scrollOffsetParentY;
    const w = r.width;
    const h = r.height;
    return makeDomRect(x, y, w, h);
  };
  markNative(proto.getBoundingClientRect, "getBoundingClientRect");


  if (!Object.getOwnPropertyDescriptor(proto, "scrollHeight")) {
    Object.defineProperty(proto, "scrollHeight", {
      get: function () {
        if (this === document.documentElement || this === document.body) {
          return collectRootScrollExtents(this, this === document.documentElement).height;
        }
        return computeElementScrollExtents(this).height;
      },
      configurable: true,
    });
  }

  if (!Object.getOwnPropertyDescriptor(proto, "scrollWidth")) {
    Object.defineProperty(proto, "scrollWidth", {
      get: function () {
        if (this === document.documentElement || this === document.body) {
          return collectRootScrollExtents(this, this === document.documentElement).width;
        }
        return computeElementScrollExtents(this).width;
      },
      configurable: true,
    });
  }

  function computeAxis(elPos, elSize, viewSize, curScroll, mode) {
    switch (mode) {
      case "start":
        return elPos;
      case "end":
        return elPos + elSize - viewSize;
      case "center":
        return elPos + elSize / 2 - viewSize / 2;
      case "nearest": {
        if (elPos >= curScroll && elPos + elSize <= curScroll + viewSize) {
          return curScroll;
        }
        if (elPos < curScroll) return elPos;
        return elPos + elSize - viewSize;
      }
      default:
        return elPos;
    }
  }

  if (!proto.getHTML) {
    proto.getHTML = markNative(function (options) {
      if (typeof global.__capsurf_getHTMLImpl === "function") {
        return global.__capsurf_getHTMLImpl(this, options);
      }
      return this.innerHTML || "";
    }, "getHTML");
  }

  if (!proto.setHTMLUnsafe) {
    proto.setHTMLUnsafe = markNative(function (html) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'setHTMLUnsafe' on 'Element': 1 argument required, but only 0 present.");
      }
      this.innerHTML = String(html);
      const proc = (typeof globalThis !== "undefined" && globalThis.__capsurf_processSubtreeTemplates) ||
        (typeof global !== "undefined" && global.__capsurf_processSubtreeTemplates);
      if (typeof proc === "function") {
        proc(this);
      }
    }, "setHTMLUnsafe");
  }

  Object.defineProperty(proto, "slot", {
    get: function () {
      return this.getAttribute("slot") || "";
    },
    set: function (v) {
      this.setAttribute("slot", String(v));
    },
    enumerable: true,
    configurable: true,
  });

  // Universal Form & Control Properties on Element (only for elements that define .name in HTML)
  const ELEMENTS_WITH_NAME = new Set([
    "a", "button", "embed", "fieldset", "form", "frame", "frameset",
    "iframe", "img", "input", "map", "meta", "object", "output",
    "param", "select", "slot", "textarea",
  ]);
  Object.defineProperty(proto, "name", {
    get: function () {
      const tag = String(this.localName || this.tagName || "").toLowerCase();
      if (!ELEMENTS_WITH_NAME.has(tag)) return undefined;
      return this.getAttribute("name") || "";
    },
    set: function (v) {
      const tag = String(this.localName || this.tagName || "").toLowerCase();
      if (!ELEMENTS_WITH_NAME.has(tag)) {
        Object.defineProperty(this, "name", { value: v, writable: true, enumerable: true, configurable: true });
        return;
      }
      this.setAttribute("name", String(v));
    },
    configurable: true,
  });

  Object.defineProperty(proto, "type", {
    get: function () {
      const tag = (this.tagName || "").toLowerCase();
      const t = this.getAttribute("type");
      if (t) return t.toLowerCase();
      if (tag === "button") return "submit";
      if (tag === "select") return this.multiple ? "select-multiple" : "select-one";
      if (tag === "textarea") return "textarea";
      if (tag === "input") return "text";
      return "";
    },
    set: function (v) { this.setAttribute("type", String(v)); },
    configurable: true,
  });

  Object.defineProperty(proto, "value", {
    get: function () {
      const tag = (this.tagName || "").toLowerCase();
      if (tag === "select") {
        const idx = this.selectedIndex;
        const opts = this.options;
        if (idx >= 0 && idx < opts.length) {
          return opts[idx].value;
        }
        return "";
      }
      if (this._value !== undefined) return this._value;
      if (tag === "checkbox" || tag === "radio") {
        return this.getAttribute("value") ?? "on";
      }
      if (this.hasAttribute && this.hasAttribute("value")) return this.getAttribute("value");
      if (tag === "textarea" || tag === "option") return this.textContent || "";
      return "";
    },
    set: function (v) {
      const tag = (this.tagName || "").toLowerCase();
      if (tag === "select") {
        const str = String(v);
        const opts = this.options;
        for (let i = 0; i < opts.length; i++) {
          if (opts[i].value === str) {
            this.selectedIndex = i;
            return;
          }
        }
        this.selectedIndex = -1;
        return;
      }
      this._value = String(v);
      if (this.setAttribute) {
        this.setAttribute("value", String(v));
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "defaultValue", {
    get: function () {
      return this.getAttribute("value") || "";
    },
    set: function (v) {
      this.setAttribute("value", String(v));
    },
    configurable: true,
  });

  Object.defineProperty(proto, "checked", {
    get: function () {
      if (this._checkedDirty) return this._checked;
      return this.hasAttribute("checked");
    },
    set: function (v) {
      this._checkedDirty = true;
      this._checked = Boolean(v);
      const isRadio = (this.getAttribute && (this.getAttribute("type") || "").toLowerCase() === "radio");
      if (isRadio && v && this.name) {
        const root = (this.ownerDocument || (typeof document !== "undefined" ? document : null));
        if (root && root.querySelectorAll) {
          const radios = root.querySelectorAll('input[type="radio"][name="' + this.name + '"]');
          for (let i = 0; i < radios.length; i++) {
            if (radios[i] !== this) {
              radios[i]._checkedDirty = true;
              radios[i]._checked = false;
              if (radios[i].removeAttribute) radios[i].removeAttribute("checked");
            }
          }
        }
      }
      if (v) {
        if (this.setAttribute) this.setAttribute("checked", "");
      } else {
        if (this.removeAttribute) this.removeAttribute("checked");
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "selected", {
    get: function () {
      if ((this.tagName || "").toLowerCase() === "option" && typeof global !== "undefined" && global.HTMLOptionElement) {
        const desc = Object.getOwnPropertyDescriptor(global.HTMLOptionElement.prototype, "selected");
        if (desc && desc.get) return desc.get.call(this);
      }
      if (this._selected !== undefined) return this._selected;
      return this.hasAttribute("selected");
    },
    set: function (v) {
      if ((this.tagName || "").toLowerCase() === "option" && typeof global !== "undefined" && global.HTMLOptionElement) {
        const desc = Object.getOwnPropertyDescriptor(global.HTMLOptionElement.prototype, "selected");
        if (desc && desc.set) return desc.set.call(this, v);
      }
      this._selected = Boolean(v);
      if (v) {
        if (this.setAttribute) this.setAttribute("selected", "");
      } else {
        if (this.removeAttribute) this.removeAttribute("selected");
      }
    },
    configurable: true,
  });

  const DISABLED_TAGS = new Set(["button", "fieldset", "input", "optgroup", "option", "select", "textarea"]);
  Object.defineProperty(proto, "disabled", {
    get: function () {
      const t = String(this.localName || this.tagName || "").toLowerCase();
      return DISABLED_TAGS.has(t) ? this.hasAttribute("disabled") : undefined;
    },
    set: function (v) {
      const t = String(this.localName || this.tagName || "").toLowerCase();
      if (!DISABLED_TAGS.has(t)) return;
      if (v) this.setAttribute("disabled", ""); else this.removeAttribute("disabled");
    },
    configurable: true,
  });

  Object.defineProperty(proto, "placeholder", {
    get: function () { return this.getAttribute("placeholder") || ""; },
    set: function (v) { this.setAttribute("placeholder", String(v)); },
    configurable: true,
  });

  Object.defineProperty(proto, "options", {
    get: function () {
      if ((this.tagName || "").toLowerCase() === "select") {
        if (typeof getSelectOptionsCollection === "function") {
          return getSelectOptionsCollection(this);
        }
      }
      const opts = [];
      const up = typeof upgradeElement === "function" ? upgradeElement : (typeof globalThis !== "undefined" && globalThis.upgradeElement);
      let child = this.firstChild;
      while (child) {
        if ((child.tagName || "").toLowerCase() === "option") {
          if (up) up(child);
          opts.push(child);
        }
        child = child.nextSibling;
      }
      return new HTMLCollection(opts);
    },
    configurable: true,
  });

  Object.defineProperty(proto, "selectedIndex", {
    get: function () {
      if ((this.tagName || "").toLowerCase() === "select" && typeof global !== "undefined" && global.HTMLSelectElement) {
        const desc = Object.getOwnPropertyDescriptor(global.HTMLSelectElement.prototype, "selectedIndex");
        if (desc && desc.get) return desc.get.call(this);
      }
      const opts = this.options;
      for (let i = 0; i < opts.length; i++) {
        if (opts[i].selected) return i;
      }
      return opts.length > 0 && !this.multiple ? 0 : -1;
    },
    set: function (idx) {
      if ((this.tagName || "").toLowerCase() === "select" && typeof global !== "undefined" && global.HTMLSelectElement) {
        const desc = Object.getOwnPropertyDescriptor(global.HTMLSelectElement.prototype, "selectedIndex");
        if (desc && desc.set) return desc.set.call(this, idx);
      }
      const i = Number(idx);
      const opts = this.options;
      for (let j = 0; j < opts.length; j++) {
        opts[j].selected = (j === i);
      }
    },
    configurable: true,
  });

  Object.defineProperty(proto, "validity", {
    get: function () { return makeValidityState(this); },
    configurable: true,
  });

  Object.defineProperty(proto, "willValidate", {
    get: function () {
      return computeWillValidate(this);
    },
    configurable: true,
  });

  proto.checkValidity = function () {
    if (!this.willValidate) return true;
    if (this.validity && !this.validity.valid) {
      const evt = new Event("invalid", { bubbles: false, cancelable: true });
      try { evt._isTrusted = true; } catch (e) {}
      this.dispatchEvent(evt);
      return false;
    }
    return true;
  };
  markNative(proto.checkValidity, "checkValidity");

  proto.reportValidity = function () {
    return this.checkValidity();
  };
  markNative(proto.reportValidity, "reportValidity");

  proto.setCustomValidity = function (msg) {
    this._customValidityMessage = String(msg || "");
  };
  markNative(proto.setCustomValidity, "setCustomValidity");

  const activeCheckableClicks = new WeakSet();

  function setCheckedRawOn(el, val) {
    let cur = Object.getPrototypeOf(el);
    while (cur) {
      const desc = Object.getOwnPropertyDescriptor(cur, "checked");
      if (desc && typeof desc.set === "function") {
        desc.set.call(el, val);
        return;
      }
      cur = Object.getPrototypeOf(cur);
    }
    el.checked = val;
  }

  function findCheckedRadioPeer(el) {
    const name = el.getAttribute ? el.getAttribute("name") : el.name;
    if (!name) return null;
    const root = typeof el.getRootNode === "function"
      ? el.getRootNode()
      : (el.ownerDocument || (typeof document !== "undefined" ? document : null));
    if (!root || typeof root.querySelectorAll !== "function") return null;
    const ownerForm = el.form !== undefined ? el.form : null;
    const candidates = root.querySelectorAll('input[type="radio"]');
    for (let i = 0; i < candidates.length; i++) {
      const node = candidates[i];
      if (
        node &&
        node !== el &&
        (node.getAttribute ? node.getAttribute("name") : node.name) === name &&
        (node.form !== undefined ? node.form : null) === ownerForm &&
        node.checked === true
      ) {
        return node;
      }
    }
    return null;
  }

  function runCheckableClickActivation(el, ev, dispatch) {
    if (!el || typeof el !== "object" || el.nodeType !== 1) return dispatch();
    const tag = String(el.localName || el.tagName || el.nodeName || "").toUpperCase();
    const type = tag === "INPUT"
      ? String((el.getAttribute ? el.getAttribute("type") : "") || el.type || "text").toLowerCase()
      : "";
    const isCheckable =
      tag === "INPUT" &&
      (type === "checkbox" || type === "radio") &&
      !activeCheckableClicks.has(el);
    if (!isCheckable) return dispatch();

    const preChecked = Boolean(el.checked);
    const preIndeterminate = Boolean(el.indeterminate);
    const prevCheckedRadio = type === "radio" && !preChecked ? findCheckedRadioPeer(el) : null;
    activeCheckableClicks.add(el);
    if (ev && typeof ev === "object") ev._checkablePreClickHandled = true;
    setCheckedRawOn(el, type === "checkbox" ? !preChecked : true);
    el.indeterminate = false;
    let result;
    try {
      result = dispatch();
    } catch (e) {
      setCheckedRawOn(el, preChecked);
      el.indeterminate = preIndeterminate;
      if (prevCheckedRadio) setCheckedRawOn(prevCheckedRadio, true);
      throw e;
    } finally {
      activeCheckableClicks.delete(el);
    }
    if (ev && ev.defaultPrevented) {
      setCheckedRawOn(el, preChecked);
      el.indeterminate = preIndeterminate;
      if (prevCheckedRadio) setCheckedRawOn(prevCheckedRadio, true);
      return result;
    }
    if (el.isConnected) {
      try {
        const EventCtor = typeof Event === "function" ? Event : (global.Event || null);
        const dispatchTrusted = typeof dispatchTrustedEvent === "function"
          ? dispatchTrustedEvent
          : (typeof global.__capsurf_dispatchTrustedEvent === "function"
            ? global.__capsurf_dispatchTrustedEvent
            : function (t, e) { return t.dispatchEvent(e); });
        if (EventCtor && (type === "checkbox" || !preChecked)) {
          dispatchTrusted(el, new EventCtor("input", { bubbles: true, cancelable: false, composed: true }));
          dispatchTrusted(el, new EventCtor("change", { bubbles: true, cancelable: false }));
        }
      } catch (e) {}
    }
    return result;
  }

  global.__capsurf_setCheckedRawOn = setCheckedRawOn;
  global.__capsurf_findCheckedRadioPeer = findCheckedRadioPeer;
  global.__capsurf_runCheckableClickActivation = runCheckableClickActivation;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_runCheckableClickActivation = runCheckableClickActivation;
  }

  const baseDispatchEvent = typeof EventTarget !== "undefined" && EventTarget.prototype
    ? EventTarget.prototype.dispatchEvent
    : null;
  if (baseDispatchEvent) {
    proto.dispatchEvent = function (event) {
      const MouseEventCtor = typeof MouseEvent === "function"
        ? MouseEvent
        : (global.MouseEvent || (typeof globalThis !== "undefined" ? globalThis.MouseEvent : null));
      if (event && typeof event === "object" && event.type === "click" && (typeof MouseEventCtor !== "function" || event instanceof MouseEventCtor)) {
        const self = this;
        return runCheckableClickActivation(this, event, function () {
          return baseDispatchEvent.call(self, event);
        });
      }
      return baseDispatchEvent.call(this, event);
    };
    markNative(proto.dispatchEvent, "dispatchEvent");
  }
}
