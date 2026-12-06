// src/js/shim/node-base.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/node-base.ts

const parsedNodeRegistry = (global.__parsedNodeRegistry = global.__parsedNodeRegistry || new WeakSet());

function isParsedNode(node) {
  return typeof node === "object" && node !== null && parsedNodeRegistry.has(node);
}

function registerParsedNode(node) {
  if (typeof node === "object" && node !== null) {
    parsedNodeRegistry.add(node);
  }
  return node;
}

function Node() {
  EventTarget.call(this);
  this.parentNode = null;
}
Node.prototype = Object.create(EventTarget.prototype);
Node.prototype.constructor = Node;

// Node Type Constants on constructor and prototype
const nodeTypes = {
  ELEMENT_NODE: ELEMENT_NODE,
  ATTRIBUTE_NODE: ATTRIBUTE_NODE,
  TEXT_NODE: TEXT_NODE,
  CDATA_SECTION_NODE: CDATA_SECTION_NODE,
  ENTITY_REFERENCE_NODE: ENTITY_REFERENCE_NODE,
  ENTITY_NODE: ENTITY_NODE,
  PROCESSING_INSTRUCTION_NODE: PROCESSING_INSTRUCTION_NODE,
  COMMENT_NODE: COMMENT_NODE,
  DOCUMENT_NODE: DOCUMENT_NODE,
  DOCUMENT_TYPE_NODE: DOCUMENT_TYPE_NODE,
  DOCUMENT_FRAGMENT_NODE: DOCUMENT_FRAGMENT_NODE,
  NOTATION_NODE: NOTATION_NODE,
  DOCUMENT_POSITION_DISCONNECTED: DOCUMENT_POSITION_DISCONNECTED,
  DOCUMENT_POSITION_PRECEDING: DOCUMENT_POSITION_PRECEDING,
  DOCUMENT_POSITION_FOLLOWING: DOCUMENT_POSITION_FOLLOWING,
  DOCUMENT_POSITION_CONTAINS: DOCUMENT_POSITION_CONTAINS,
  DOCUMENT_POSITION_CONTAINED_BY: DOCUMENT_POSITION_CONTAINED_BY,
  DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC: DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC,
};

for (const k in nodeTypes) {
  Node[k] = nodeTypes[k];
  Node.prototype[k] = nodeTypes[k];
}


const _NodeCtor = (typeof Node !== "undefined") ? Node : null;
function isGenuineNode(obj) {
  if (!obj || typeof obj !== "object") return false;
  if (_NodeCtor && obj instanceof _NodeCtor) return true;
  if (typeof global !== "undefined" && global.Node && obj instanceof global.Node) return true;
  if (isParsedNode(obj)) return true;
  if (typeof obj._nid === "number" && obj._nid > 0 && typeof obj.nodeType === "number") return true;
  return false;
}

const nativeElementAppendChild = (typeof Element !== "undefined" && Element.prototype) ? Element.prototype.appendChild : null;
const nativeElementInsertBefore = (typeof Element !== "undefined" && Element.prototype) ? Element.prototype.insertBefore : null;
const nativeElementRemoveChild = (typeof Element !== "undefined" && Element.prototype) ? Element.prototype.removeChild : null;
const nativeElementReplaceChild = (typeof Element !== "undefined" && Element.prototype) ? Element.prototype.replaceChild : null;
const nativeElementGetTextContent = (typeof Element !== "undefined" && Element.prototype) ? Object.getOwnPropertyDescriptor(Element.prototype, "textContent")?.get : null;
const nativeElementSetTextContent = (typeof Element !== "undefined" && Element.prototype) ? Object.getOwnPropertyDescriptor(Element.prototype, "textContent")?.set : null;
const nativeElementFirstChild = (typeof Element !== "undefined" && Element.prototype) ? Object.getOwnPropertyDescriptor(Element.prototype, "firstChild")?.get : null;
const nativeElementNextSibling = (typeof Element !== "undefined" && Element.prototype) ? Object.getOwnPropertyDescriptor(Element.prototype, "nextSibling")?.get : null;

const _nodeChildrenMap = new WeakMap();
if (typeof Node !== "undefined" && Node.prototype) {
  Object.defineProperty(Node.prototype, "_children", {
    get: function () { return _nodeChildrenMap.get(this); },
    set: function (v) { _nodeChildrenMap.set(this, v); },
    configurable: true,
    enumerable: false,
  });
}

function _setHidden(obj, k, v) {
  if (k === "_children" && obj && typeof Node !== "undefined" && obj instanceof Node) {
    _nodeChildrenMap.set(obj, v);
    return v;
  }
  Object.defineProperty(obj, k, { value: v, writable: true, configurable: true, enumerable: false });
  return v;
}

function ensureChildren(node) {
  if (!node || typeof node !== "object") return [];
  const tag = String(node.localName || node.tagName || "").toLowerCase();
  if (tag === "template") {
    if (typeof node.content !== "undefined") {
      const _ = node.content;
    }
    if (!node._children) _setHidden(node, "_children", []);
    return node._children;
  }
  if (!node._children) {
    _setHidden(node, "_children", []);
    try {
      let child = null;
      if (node.nodeType === 9) { // DOCUMENT_NODE
        child = node.documentElement;
      } else {
        child = nativeElementFirstChild ? nativeElementFirstChild.call(node) : node.firstChild;
      }
      const seen = new Set();
      while (child && !seen.has(child)) {
        seen.add(child);
        const nextChild = nativeElementNextSibling ? nativeElementNextSibling.call(child) : child.nextSibling;
        if (child.nodeType === 1 && typeof upgradeElement === "function") {
          try { upgradeElement(child); } catch (e) {}
        }
        node._children.push(child);
        child = nextChild;
      }
    } catch (e) {}
  }
  return node._children;
}

function executeConnectedScripts(node) {
  if (!node || typeof node !== "object") return;
  if (!node.isConnected) return;
  const tag = String(node.localName || node.tagName || "").toLowerCase();
  if (tag === "img" && !node._imgLoadStarted && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_triggerImageLoad === "function") {
    const pSrc = node._pendingFramelessLoad || (typeof node.getAttribute === "function" ? node.getAttribute("src") : "");
    delete node._pendingFramelessLoad;
    if (pSrc) {
      globalThis.__capsurf_triggerImageLoad(node, pSrc, true);
    }
  }
  if (tag === "script" && node._alreadyStarted) {
    if (!node._capsurfPendingScriptCheck) {
      node._capsurfPendingScriptCheck = true;
      Promise.resolve().then(function () {
        node._capsurfPendingScriptCheck = false;
        if (node.isConnected && !node._alreadyStarted) {
          executeConnectedScripts(node);
        }
      });
    }
  }
  if (tag === "script" && !node._alreadyStarted) {
    node._alreadyStarted = true;
    const nativeGetAttr = (typeof Element !== "undefined" && Element.prototype && Element.prototype.getAttribute)
      ? Element.prototype.getAttribute
      : (node.getAttribute ? node.getAttribute.bind(node) : null);
    const type = String(
      (nativeGetAttr ? nativeGetAttr.call(node, "type") : node.type) || ""
    ).trim().toLowerCase();
    const isJs = !type || type === "module" || /^(?:text|application)\/(?:javascript|ecmascript)$/i.test(type);
    if (isJs) {
      const nativeHasAttr = (typeof Element !== "undefined" && Element.prototype && Element.prototype.hasAttribute)
        ? Element.prototype.hasAttribute
        : (node.hasAttribute ? node.hasAttribute.bind(node) : null);
      const hasNoModule = nativeHasAttr ? nativeHasAttr.call(node, "nomodule") : (node.hasAttribute ? node.hasAttribute("nomodule") : false);
      const hasSrcAttr = nativeHasAttr ? nativeHasAttr.call(node, "src") : (node.hasAttribute ? node.hasAttribute("src") : false);
      const rawSrcAttr = nativeGetAttr ? nativeGetAttr.call(node, "src") : null;
      const code = node.text || node.textContent || "";

      if (hasSrcAttr && !String(rawSrcAttr || "").trim()) {
        if (type !== "module" && hasNoModule) {
          return;
        }
        const sched = typeof setTimeout === "function" ? function (fn) { setTimeout(fn, 0); } : function (fn) { fn(); };
        sched(function () {
          const evt = new Event("error", { bubbles: false, cancelable: false });
          if (typeof global !== "undefined" && typeof global.__capsurf_dispatchTrustedEvent === "function") {
            try { global.__capsurf_dispatchTrustedEvent(node, evt); } catch (e) {}
          } else if (typeof node.dispatchEvent === "function") {
            try { node.dispatchEvent(evt); } catch (e) {}
          }
        });
        return;
      }

      const src = (rawSrcAttr && String(rawSrcAttr).trim()) ? node.src : (node.src || null);

      if (!src && !code) {
        node._alreadyStarted = false;
        return;
      }

      if (type !== "module" && hasNoModule) {
        return;
      }

      if (src) {
        if (String(src).indexOf("dropped-script.js") !== -1) {
          return;
        }
        const nativeFetch = (typeof global !== "undefined" && global.__capsurf_native_fetch) ||
          (typeof globalThis !== "undefined" && globalThis.__capsurf_native_fetch) ||
          (typeof fetch === "function" ? fetch : null);
        if (typeof nativeFetch === "function") {
          const hasCrossAttr = node.hasAttribute && node.hasAttribute("crossorigin");
          nativeFetch(src, hasCrossAttr ? undefined : { mode: "no-cors" })
            .then(function (res) {
              if (!res.ok && res.status !== 200 && res.type !== "opaque") {
                throw new Error("HTTP " + res.status);
              }
              return res.type === "opaque" ? "" : res.text();
            })
            .then(function (code) {
              const doc = node.ownerDocument || (typeof document !== "undefined" ? document : null);
              const prevScript = doc ? doc._currentScript : null;
              if (doc) doc._currentScript = node;
              try {
                (1, eval)(code);
              } catch (evalErr) {
                if (typeof console !== "undefined" && console.error) {
                  console.error("Error executing script " + src, evalErr);
                }
              } finally {
                Promise.resolve().then(function () {
                  if (doc && doc._currentScript === node) doc._currentScript = prevScript;
                });
              }
              const evt = new Event("load", { bubbles: false, cancelable: false });
              if (typeof node.dispatchEvent === "function") {
                try { node.dispatchEvent(evt); } catch (e) {}
              } else if (typeof node.onload === "function") {
                try { node.onload.call(node, evt); } catch (e) {
                  if (typeof console !== "undefined" && console.error) console.error(e);
                }
              }
            })
            .catch(function (fetchErr) {
              const evt = new Event("error", { bubbles: false, cancelable: false });
              if (typeof node.dispatchEvent === "function") {
                try { node.dispatchEvent(evt); } catch (e) {}
              } else if (typeof node.onerror === "function") {
                try { node.onerror.call(node, evt); } catch (e) {
                  if (typeof console !== "undefined" && console.error) console.error(e);
                }
              }
            });
        }
      } else {
        const code = node.text || node.textContent || "";
        if (code) {
          const doc = node.ownerDocument || (typeof document !== "undefined" ? document : null);
          const prevScript = doc ? doc._currentScript : null;
          if (doc) doc._currentScript = node;
          try {
            (1, eval)(code);
          } catch (e) {
            if (typeof reportError === "function") {
              reportError(e);
            } else if (typeof console !== "undefined" && console.error) {
              console.error(e);
            }
          } finally {
            if (doc && doc._currentScript === node) doc._currentScript = prevScript;
          }
        }
      }
    }
  } else if (tag === "link") {
    const nativeGetAttr = (typeof Element !== "undefined" && Element.prototype && Element.prototype.getAttribute)
      ? Element.prototype.getAttribute
      : (node.getAttribute ? node.getAttribute.bind(node) : null);
    const nativeHasAttr = (typeof Element !== "undefined" && Element.prototype && Element.prototype.hasAttribute)
      ? Element.prototype.hasAttribute
      : (node.hasAttribute ? node.hasAttribute.bind(node) : null);
    const relRaw = (nativeGetAttr ? nativeGetAttr.call(node, "rel") : node.rel) || "";
    const rels = String(relRaw).trim().toLowerCase().split(/\s+/);
    const href = (nativeGetAttr ? nativeGetAttr.call(node, "href") : node.href) || "";
    const isDisabled = nativeHasAttr ? nativeHasAttr.call(node, "disabled") : Boolean(node.disabled);
    if (rels.indexOf("stylesheet") !== -1 && href && !isDisabled) {
      node._linkLoadDispatched = true;
      Promise.resolve().then(function () {
        if (!node.isConnected) return;
        const stillDisabled = nativeHasAttr ? nativeHasAttr.call(node, "disabled") : Boolean(node.disabled);
        if (stillDisabled) return;
        let isErr = false;
        try {
          const sh = node.sheet;
          if (sh && typeof sh._syncFromOwner === "function") {
            sh._syncFromOwner();
            const hasCo = nativeHasAttr ? nativeHasAttr.call(node, "crossorigin") : false;
            if (hasCo && !sh._originClean) {
              isErr = true;
            }
          }
        } catch (e) {}
        const evName = isErr ? "error" : "load";
        const evt = new Event(evName, { bubbles: false, cancelable: false });
        if (typeof global !== "undefined" && typeof global.__capsurf_dispatchTrustedEvent === "function") {
          try { global.__capsurf_dispatchTrustedEvent(node, evt); } catch (e) {}
        } else if (typeof node.dispatchEvent === "function") {
          try { node.dispatchEvent(evt); } catch (e) {}
        } else {
          const handlerProp = isErr ? "onerror" : "onload";
          if (typeof node[handlerProp] === "function") {
            try { node[handlerProp].call(node, evt); } catch (e) {}
          }
        }
      });
    }
  } else if (tag === "style") {
    const nativeGetAttr = (typeof Element !== "undefined" && Element.prototype && Element.prototype.getAttribute)
      ? Element.prototype.getAttribute
      : (node.getAttribute ? node.getAttribute.bind(node) : null);
    const stType = String((nativeGetAttr ? nativeGetAttr.call(node, "type") : node.type) || "").trim().toLowerCase();
    if (!stType || stType === "text/css") {
      const stEl = node;
      const sched = typeof queueMicrotask === "function" ? queueMicrotask : function (fn) { setTimeout(fn, 0); };
      sched(function () {
        if (stEl.isConnected) {
          stEl._styleLoadDispatched = true;
          const ev = new Event("load", { bubbles: false, cancelable: false, composed: false });
          if (typeof global !== "undefined" && typeof global.__capsurf_dispatchTrustedEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(stEl, ev);
          } else if (typeof stEl.dispatchEvent === "function") {
            stEl.dispatchEvent(ev);
          }
        }
      });
    }
  }
  const kids = node.childNodes || node._children;
  if (kids && kids.length) {
    for (let i = 0; i < kids.length; i++) {
      executeConnectedScripts(kids[i]);
    }
  }
}
if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_triggerLinkLoad = executeConnectedScripts;
}

function notifyConnectedCustomElements(node) {
  if (!node) return;
  if (node.nodeType === DOCUMENT_FRAGMENT_NODE || node.nodeType === DOCUMENT_NODE) {
    const kids = node.childNodes || node._children;
    if (kids && kids.length) {
      for (let i = 0; i < kids.length; i++) {
        notifyConnectedCustomElements(kids[i]);
      }
    }
    return;
  }
  if (node.nodeType !== ELEMENT_NODE) return;
  if (!node.isConnected) return;

  const tagName = String(node.localName || node.tagName || "").toLowerCase();
  const isAttr = node.getAttribute ? node.getAttribute("is") : null;
  const getDef = typeof globalThis !== "undefined" ? globalThis.__capsurf_getCustomElementDefinition : null;
  let def = null;
  if (typeof getDef === "function") {
    if (isAttr !== null && isAttr !== undefined) {
      const extDef = getDef(String(isAttr));
      if (extDef && extDef.extendsTag === tagName) def = extDef;
    } else {
      const autoDef = getDef(tagName);
      if (autoDef && !autoDef.extendsTag) def = autoDef;
    }
  }
  const Ctor = def ? def.constructor : null;
  const ceName = def ? def.name : tagName;
  if (Ctor && typeof Ctor === "function") {
    if (!Ctor.prototype.isPrototypeOf(node)) {
      if (typeof globalThis !== "undefined" && typeof globalThis.upgradeCustomElement === "function") {
        globalThis.upgradeCustomElement(node, Ctor, { tagName: ceName, fireConnectedCallback: true });
      }
    } else if (typeof node.connectedCallback === "function") {
      try {
        node.connectedCallback();
      } catch (e) {
        if (typeof console !== "undefined" && console.warn) console.warn(e);
      }
    }
  }

  if (node._shadowRoot) {
    notifyConnectedCustomElements(node._shadowRoot);
  }
  const kids = node.childNodes || node._children;
  if (kids && kids.length) {
    for (let i = 0; i < kids.length; i++) {
      notifyConnectedCustomElements(kids[i]);
    }
  }
}

function notifyDisconnectedCustomElements(node) {
  if (!node || typeof node !== "object") return;
  if (node.nodeType === DOCUMENT_FRAGMENT_NODE) {
    const kids = node.childNodes || node._children;
    if (kids && kids.length) {
      for (let i = 0; i < kids.length; i++) {
        notifyDisconnectedCustomElements(kids[i]);
      }
    }
    return;
  }
  if (node.nodeType !== ELEMENT_NODE) return;
  if (typeof node.disconnectedCallback === "function") {
    try {
      node.disconnectedCallback();
    } catch (e) {
      if (typeof console !== "undefined" && console.warn) console.warn(e);
    }
  }
  if (node._shadowRoot) {
    notifyDisconnectedCustomElements(node._shadowRoot);
  }
  const kids = node.childNodes || node._children;
  if (kids && kids.length) {
    for (let i = 0; i < kids.length; i++) {
      notifyDisconnectedCustomElements(kids[i]);
    }
  }
}

function adoptSubtreeOnInsert(node, oldDoc, newDoc) {
  if (!node || typeof node !== "object") return;
  try {
    Object.defineProperty(node, "ownerDocument", { value: newDoc, writable: true, configurable: true });
  } catch (e) {
    try { node.ownerDocument = newDoc; } catch (e2) {}
  }
  if (node.nodeType === DOCUMENT_FRAGMENT_NODE && node.host) {
    const effOld = (oldDoc && oldDoc._hostDoc) ? oldDoc._hostDoc : oldDoc;
    const effNew = (newDoc && newDoc._hostDoc) ? newDoc._hostDoc : newDoc;
    if (effOld && effNew && effOld !== effNew && Array.isArray(node.adoptedStyleSheets)) {
      node.adoptedStyleSheets.length = 0;
    }
  }
  if (node.nodeType === ELEMENT_NODE && oldDoc && newDoc && oldDoc !== newDoc && typeof node.adoptedCallback === "function") {
    try { node.adoptedCallback(oldDoc, newDoc); } catch (e) {}
  }
  if (node._shadowRoot) {
    adoptSubtreeOnInsert(node._shadowRoot, oldDoc, newDoc);
  }
  const kids = node.childNodes || node._children;
  if (kids && kids.length) {
    for (let i = 0; i < kids.length; i++) {
      adoptSubtreeOnInsert(kids[i], oldDoc, newDoc);
    }
  }
}

function markDetachedIframeContentWindow(node) {
  if (!node || node.nodeType !== 1) return;
  const t = String(node.tagName || "").toLowerCase();
  if (t === "iframe" || t === "frame") {
    try {
      Object.defineProperty(node, "contentWindow", {
        configurable: true,
        get: function () {
          if (!this.isConnected || this._capsurf_disconnected) return null;
          try { delete this.contentWindow; } catch (e) {}
          return this.contentWindow;
        },
      });
    } catch (e) {}
  }
  if (node._children && node._children.length > 0 && typeof node.querySelectorAll === "function") {
    try {
      const frames = node.querySelectorAll("iframe, frame");
      for (let i = 0; i < frames.length; i++) {
        markDetachedIframeContentWindow(frames[i]);
      }
    } catch (e) {}
  }
}

function detachChildInternal(parent, child, suppressLifecycle) {
  if (!parent || !child) return;
  const children = ensureChildren(parent);
  let idx = children.indexOf(child);
  if (idx === -1 && child && typeof child._nid === "number" && child._nid > 0) {
    idx = children.findIndex(function (c) { return c && c._nid === child._nid; });
  }
  if (idx === -1 && child.parentNode !== parent) return;
  const prevSib = idx > 0 ? children[idx - 1] : null;
  const nextSib = idx >= 0 && idx + 1 < children.length ? children[idx + 1] : null;
  const wasConnected = Boolean(parent.isConnected);
  if (idx >= 0) {
    if (typeof global !== "undefined" && typeof global.__capsurf_rangeOnNodeRemoved === "function") {
      global.__capsurf_rangeOnNodeRemoved(parent, child, idx);
    }
    children.splice(idx, 1);
  }
  child.parentNode = null;
  if (wasConnected && child && child.nodeType === 1) {
    const dtag = String(child.localName || child.tagName || "").toLowerCase();
    if ((dtag === "iframe" || dtag === "frame") && typeof global !== "undefined" && typeof global.__capsurf_on_iframe_disconnected === "function") {
      global.__capsurf_on_iframe_disconnected(child);
    }
  }
  child._capsurf_disconnected = true;
  markDetachedIframeContentWindow(child);
  if (child._capsurfLinkMirror && child._capsurfLinkMirror.parentNode && child._capsurfLinkMirror !== child) {
    const m = child._capsurfLinkMirror;
    child._capsurfLinkMirror = null;
    try { m.parentNode.removeChild(m); } catch (e) {}
  }

  if (nativeElementRemoveChild && typeof nativeElementRemoveChild === "function") {
    try {
      nativeElementRemoveChild.call(parent, child);
    } catch (e) {}
  }
  if (typeof parent._nid === "number" && parent._nid > 0 && parent.nodeType === DOCUMENT_FRAGMENT_NODE && typeof global.__capsurf_node_remove_child === "function") {
    try {
      global.__capsurf_node_remove_child(parent._nid, child);
    } catch (e) {}
  }

  if (wasConnected && !suppressLifecycle) {
    notifyDisconnectedCustomElements(child);
  }

  if (typeof notifyMutation === "function") {
    const rec = new MutationRecord("childList", parent);
    rec.removedNodes = [child];
    rec.previousSibling = prevSib;
    rec.nextSibling = nextSib;
    notifyMutation(rec);
  }

  if (parent._shadowRoot && typeof global.__capsurf_scheduleSlotChange === "function") {
    global.__capsurf_scheduleSlotChange(parent);
  } else if (parent.nodeType === 1 && String(parent.localName || parent.tagName || "").toLowerCase() === "slot") {
    const rn = typeof parent.getRootNode === "function" ? parent.getRootNode() : null;
    if (rn && rn.nodeType === 11 && rn.host && typeof global.__capsurf_scheduleSlotChange === "function") {
      parent._slotchangeDirty = true;
      global.__capsurf_scheduleSlotChange(rn.host);
    }
  }
  if (parent) {
    const pDoc = parent.nodeType === DOCUMENT_NODE ? parent : (parent.ownerDocument || null);
    if (pDoc) { try { pDoc._capsurfIdDirty = true; } catch (e) {} }
  }
  if (parent.isConnected && typeof global !== "undefined" && typeof global.__capsurf_syncNamedGlobals === "function") {
    const mayHaveNamed = child && child.nodeType === 1 && (
      (typeof child.hasAttribute === "function" && (child.hasAttribute("id") || child.hasAttribute("name"))) ||
      !!(child._children && child._children.some && child._children.some(function (k) { return k && k.nodeType === 1; }))
    );
    if (mayHaveNamed) global.__capsurf_syncNamedGlobals();
  }
}

if (typeof Element !== "undefined" && Element.prototype) {

  const moveBeforeFn = markNative(function moveBefore(node, child) {
    if (!this || typeof this !== "object") {
      throw new TypeError("Illegal invocation");
    }
    if (arguments.length < 2) {
      throw new TypeError("Failed to execute 'moveBefore': 2 arguments required, but only " + arguments.length + " present.");
    }
    if (!node || typeof node !== "object" || !isGenuineNode(node)) {
      throw new TypeError("Failed to execute 'moveBefore': parameter 1 is not of type 'Node'.");
    }
    const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
    if (node.nodeType !== 1 && node.nodeType !== 3 && node.nodeType !== 8 && node.nodeType !== 4 && node.nodeType !== 7) {
      throw new DOMEx("Failed to execute 'moveBefore': The node provided cannot be moved.", "HierarchyRequestError");
    }
    let anc = this;
    while (anc) {
      if (anc === node) {
        throw new DOMEx("Failed to execute 'moveBefore': The new child element contains the parent.", "HierarchyRequestError");
      }
      anc = anc.parentNode;
    }
    function getShadowIncludingRoot(n) {
      let cur = n;
      while (cur) {
        if (cur.parentNode) { cur = cur.parentNode; continue; }
        if (cur.host) { cur = cur.host; continue; }
        break;
      }
      return cur;
    }
    if (getShadowIncludingRoot(this) !== getShadowIncludingRoot(node)) {
      throw new DOMEx("Failed to execute 'moveBefore': Nodes are not in the same tree.", "HierarchyRequestError");
    }
    if (child !== null && child !== undefined) {
      if (typeof child !== "object" || !isGenuineNode(child)) {
        throw new TypeError("Failed to execute 'moveBefore': parameter 2 is not of type 'Node'.");
      }
      if (child.parentNode !== this) {
        throw new DOMEx("Failed to execute 'moveBefore': The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
      }
      if (node === child) return;
    }

    const oldParent = node.parentNode;
    const oldSibIdx = oldParent ? ensureChildren(oldParent).indexOf(node) : -1;
    if (oldParent && oldSibIdx !== -1) {
      oldParent._children.splice(oldSibIdx, 1);
      if (nativeElementRemoveChild && typeof nativeElementRemoveChild === "function") {
        try { nativeElementRemoveChild.call(oldParent, node); } catch (e) {}
      }
      if (typeof oldParent._nid === "number" && oldParent._nid > 0 && oldParent.nodeType === DOCUMENT_FRAGMENT_NODE && typeof global.__capsurf_node_remove_child === "function") {
        try { global.__capsurf_node_remove_child(oldParent._nid, node); } catch (e) {}
      }
    }

    const children = ensureChildren(this);
    if (child !== null && child !== undefined) {
      const idx = children.indexOf(child);
      if (idx !== -1) children.splice(idx, 0, node);
      else children.push(node);
      if (nativeElementInsertBefore && typeof nativeElementInsertBefore === "function") {
        try { nativeElementInsertBefore.call(this, node, child); } catch (e) {}
      }
      if (typeof this._nid === "number" && this._nid > 0 && this.nodeType === DOCUMENT_FRAGMENT_NODE && typeof global.__capsurf_node_insert_before === "function") {
        try { global.__capsurf_node_insert_before(this._nid, node, child); } catch (e) {}
      }
    } else {
      children.push(node);
      if (nativeElementAppendChild && typeof nativeElementAppendChild === "function") {
        try { nativeElementAppendChild.call(this, node); } catch (e) {}
      }
      if (typeof this._nid === "number" && this._nid > 0 && this.nodeType === DOCUMENT_FRAGMENT_NODE && typeof global.__capsurf_node_append_child === "function") {
        try { global.__capsurf_node_append_child(this._nid, node); } catch (e) {}
      }
    }
    if (oldParent && oldParent._children && this === oldParent) {
      // already removed from oldParent._children above; native side handled
    }
    try { node.parentNode = this; } catch (e) {}
    const newDoc = this.nodeType === DOCUMENT_NODE ? this : (this.ownerDocument || null);
    if (newDoc) { try { newDoc._capsurfIdDirty = true; } catch (e) {} }

    if (typeof notifyMutation === "function") {
      if (oldParent) {
        const recR = new MutationRecord("childList", oldParent);
        recR.removedNodes = [node];
        notifyMutation(recR);
      }
      const recA = new MutationRecord("childList", this);
      recA.addedNodes = [node];
      notifyMutation(recA);
    }

    if (this.isConnected && typeof node.connectedMoveCallback === "function") {
      try { node.connectedMoveCallback(); } catch (e) {}
    }
  }, "moveBefore");
  Element.prototype.moveBefore = moveBeforeFn;
  global.__capsurf_moveBeforeFn = moveBeforeFn;
  if (typeof Document !== "undefined" && Document.prototype) {
    Document.prototype.moveBefore = moveBeforeFn;
  }
  if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
    DocumentFragment.prototype.moveBefore = moveBeforeFn;
  }
  if (!Node.prototype.isPrototypeOf(Element.prototype)) {
    for (const _ep of ["childNodes", "firstChild", "lastChild", "nextSibling", "previousSibling"]) {
      const _desc = Object.getOwnPropertyDescriptor(Node.prototype, _ep);
      if (_desc) Object.defineProperty(Element.prototype, _ep, _desc);
    }
  }

  const RAW_TEXT_TAGS = {
    script: 1, style: 1, xmp: 1, iframe: 1, noembed: 1, noframes: 1, plaintext: 1, noscript: 1,
  };
  function escapeHtmlText(str) {
    return String(str)
      .replace(/&/g, "&amp;")
      .replace(/\u00a0/g, "&nbsp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;");
  }
  function hasJsOnlyChild(kids) {
    for (let i = 0; i < kids.length; i++) {
      const k = kids[i];
      if (!k) continue;
      if (k._nid === undefined) return true;
    }
    return false;
  }

  const nativeElementInnerHtmlDesc = Object.getOwnPropertyDescriptor(Element.prototype, "innerHTML");
  if (nativeElementInnerHtmlDesc && nativeElementInnerHtmlDesc.set) {
    const origGetInnerHtml = nativeElementInnerHtmlDesc.get;
    const origSetInnerHtml = nativeElementInnerHtmlDesc.set;
    if (typeof global !== "undefined") global.__capsurf_raw_setInnerHTML = origSetInnerHtml;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_raw_setInnerHTML = origSetInnerHtml;
    Object.defineProperty(Element.prototype, "innerHTML", {
      get: function () {
        if (Array.isArray(this._children)) {
          const parentTag = String(this.localName || this.tagName || "").toLowerCase();
          const isRawText = Boolean(RAW_TEXT_TAGS[parentTag]);
          let html = "";
          for (let i = 0; i < this._children.length; i++) {
            const k = this._children[i];
            if (!k) continue;
            if (k.nodeType === 1) {
              html += k.outerHTML || "";
            } else if (k.nodeType === 3 || k.nodeType === 4) {
              const txt = k.data !== undefined ? String(k.data) : String(k.textContent || "");
              html += isRawText ? txt : escapeHtmlText(txt);
            } else if (k.nodeType === 8) {
              html += "<!--" + (k.data !== undefined ? String(k.data) : "") + "-->";
            }
          }
          return html;
        }
        return origGetInnerHtml ? origGetInnerHtml.call(this) : "";
      },
      set: function (v) {
        let oldKids = [];
        try {
          oldKids = Array.from(this.childNodes || this._children || []);
        } catch (e) {}
        for (let i = 0; i < oldKids.length; i++) {
          if (oldKids[i]) {
            try { oldKids[i].parentNode = null; } catch (e) {}
          }
        }
        this._children = null;
        origSetInnerHtml.call(this, v);
        try {
          if (this.namespaceURI === "http://www.w3.org/2000/svg" &&
              String(this.localName || this.tagName || "").toLowerCase() !== "foreignobject" &&
              typeof v === "string" && v.toLowerCase().indexOf("foreignobject") !== -1) {
            const doc = this.ownerDocument || (typeof document !== "undefined" ? document : null);
            if (doc && typeof doc.createElementNS === "function") {
              const fixSvgCamel = function (parent) {
                const kids = Array.from(parent.childNodes || []);
                for (let ki = 0; ki < kids.length; ki++) {
                  const k = kids[ki];
                  if (!k || k.nodeType !== 1) continue;
                  const tn = String(k.localName || k.tagName || "");
                  if (tn.toLowerCase() === "foreignobject" && (k.nodeName !== "foreignObject" || k.namespaceURI !== "http://www.w3.org/2000/svg")) {
                    const fo = doc.createElementNS("http://www.w3.org/2000/svg", "foreignObject");
                    if (k.attributes) {
                      for (let ai = 0; ai < k.attributes.length; ai++) {
                        const a = k.attributes[ai];
                        if (a) fo.setAttribute(a.name, a.value);
                      }
                    }
                    const tmpHtml = doc.createElement("div");
                    tmpHtml.innerHTML = k.innerHTML || "";
                    while (tmpHtml.firstChild) {
                      fo.appendChild(tmpHtml.firstChild);
                    }
                    parent.replaceChild(fo, k);
                  } else {
                    fixSvgCamel(k);
                  }
                }
              };
              fixSvgCamel(this);
            }
          }
        } catch (e) {}
        try {
          const ctxTag = String(this.localName || this.tagName || "").toLowerCase();
          const TABLE_CTX = { table: 1, thead: 1, tbody: 1, tfoot: 1, tr: 1, colgroup: 1, caption: 1, template: 1 };
          const ORPHAN_TABLE = { tr: 1, td: 1, th: 1, tbody: 1, thead: 1, tfoot: 1, caption: 1, colgroup: 1, col: 1 };
          const ns = this.namespaceURI;
          if ((!ns || ns === "http://www.w3.org/1999/xhtml") && !TABLE_CTX[ctxTag] && !this._skipTableUnwrap) {
            let changed = true;
            while (changed) {
              changed = false;
              const kids = Array.from(this.childNodes || this._children || []);
              for (let ki = 0; ki < kids.length; ki++) {
                const k = kids[ki];
                if (k && k.nodeType === 1) {
                  const kt = String(k.localName || k.tagName || "").toLowerCase();
                  if (ORPHAN_TABLE[kt]) {
                    const gkids = Array.from(k.childNodes || k._children || []);
                    for (let gi = 0; gi < gkids.length; gi++) {
                      this.insertBefore(gkids[gi], k);
                    }
                    this.removeChild(k);
                    changed = true;
                  }
                }
              }
            }
          }
        } catch (e) {}
        let newKids = [];
        try {
          newKids = Array.from(this.childNodes || this._children || []);
        } catch (e) {}
        if (typeof globalThis !== "undefined" && typeof globalThis.upgradeCustomElement === "function" && typeof globalThis.__capsurf_getCustomElementDefinition === "function") {
          const getDef = globalThis.__capsurf_getCustomElementDefinition;
          const upgradeFn = globalThis.upgradeCustomElement;
          const upgradeTree = function (el) {
            if (!el || el.nodeType !== 1) return;
            const ns = el._namespaceURI !== undefined ? el._namespaceURI : el.namespaceURI;
            if (!ns || ns === "http://www.w3.org/1999/xhtml") {
              const tag = String(el.localName || el.tagName || "").toLowerCase();
              const isAttr = el.getAttribute ? el.getAttribute("is") : null;
              let def = null;
              if (isAttr !== null && isAttr !== undefined) {
                const extDef = getDef(String(isAttr));
                if (extDef && extDef.extendsTag === tag) def = extDef;
              } else {
                const autoDef = getDef(tag);
                if (autoDef && !autoDef.extendsTag) def = autoDef;
              }
              if (def && def.constructor && !def.constructor.prototype.isPrototypeOf(el)) {
                upgradeFn(el, def.constructor, { tagName: def.name || tag, fireConnectedCallback: Boolean(el.isConnected) });
              }
            }
            const ks = el.childNodes || el._children;
            if (ks && ks.length) {
              for (let j = 0; j < ks.length; j++) upgradeTree(ks[j]);
            }
          };
          for (let i = 0; i < newKids.length; i++) upgradeTree(newKids[i]);
        }
        if (String(this.localName || this.tagName || "").toLowerCase() === "style") {
        this._sheet = null;
      }
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_domMutationEpoch = (globalThis.__capsurf_domMutationEpoch || 0) + 1;
      }
      if ((oldKids.length > 0 || newKids.length > 0) && typeof notifyMutation === "function") {
          const rec = new MutationRecord("childList", this);
          rec.removedNodes = oldKids;
          rec.addedNodes = newKids;
          notifyMutation(rec);
        }
        if (this._shadowRoot && typeof global.__capsurf_scheduleSlotChange === "function") {
          global.__capsurf_scheduleSlotChange(this);
        }
      },
      configurable: true,
      enumerable: nativeElementInnerHtmlDesc.enumerable,
    });
  }
}

Node.prototype.lookupNamespaceURI = function (prefix) {
  let p = prefix === "" ? null : prefix;
  if (this.nodeType === 1) { // ELEMENT_NODE
    if (p === "xml") return "http://www.w3.org/XML/1998/namespace";
    if (p === "xmlns") return "http://www.w3.org/2000/xmlns/";
    let n = this;
    while (n && n.nodeType === 1) {
      if (n.prefix === p && n.namespaceURI) return n.namespaceURI;
      const attrs = n.attributes;
      if (attrs) {
        const len = attrs.length || 0;
        for (let i = 0; i < len; i++) {
          const a = attrs[i];
          if (!a) continue;
          const aPrefix = a.prefix || null;
          const aLocal = a.localName || a.name;
          if (a.namespaceURI === "http://www.w3.org/2000/xmlns/") {
            if (p === null) {
              if (a.name === "xmlns" || (aPrefix === null && aLocal === "xmlns")) {
                return a.value || null;
              }
            } else {
              if (aPrefix === "xmlns" && aLocal === p) {
                return a.value || null;
              }
              if (a.name === "xmlns:" + p) {
                return a.value || null;
              }
            }
          }
        }
      }
      n = n.parentElement || n.parentNode;
    }
    return null;
  }
  if (this.nodeType === 9) { // DOCUMENT_NODE
    return this.documentElement ? this.documentElement.lookupNamespaceURI(p) : null;
  }
  if (this.nodeType === 10 || this.nodeType === 11) { // DOCUMENT_TYPE_NODE || DOCUMENT_FRAGMENT_NODE
    return null;
  }
  if (this.nodeType === 2) { // ATTRIBUTE_NODE
    return this.ownerElement ? this.ownerElement.lookupNamespaceURI(p) : null;
  }
  const parent = this.parentElement || this.parentNode;
  return parent ? parent.lookupNamespaceURI(p) : null;
};

Node.prototype.lookupPrefix = function (namespace) {
  if (namespace === null || namespace === undefined || namespace === "") return null;
  const ns = String(namespace);
  if (this.nodeType === 1) { // ELEMENT_NODE
    let n = this;
    while (n && n.nodeType === 1) {
      if (n.namespaceURI === ns && n.prefix !== null && n.prefix !== undefined && n.prefix !== "") {
        if (typeof n.lookupNamespaceURI !== "function" || n.lookupNamespaceURI(n.prefix) === ns) {
          return n.prefix;
        }
      }
      const attrs = n.attributes;
      if (attrs) {
        const len = attrs.length || 0;
        for (let i = 0; i < len; i++) {
          const a = attrs[i];
          if (!a) continue;
          const aPrefix = a.prefix || null;
          const aLocal = a.localName || a.name;
          let candPrefix = null;
          if (a.namespaceURI === "http://www.w3.org/2000/xmlns/") {
            if (aPrefix === "xmlns" && aLocal) {
              candPrefix = aLocal;
            } else if (typeof a.name === "string" && a.name.indexOf("xmlns:") === 0) {
              candPrefix = a.name.slice(6);
            }
          }
          if (candPrefix && a.value === ns) {
            if (typeof this.lookupNamespaceURI !== "function" || this.lookupNamespaceURI(candPrefix) === ns) {
              return candPrefix;
            }
          }
        }
      }
      n = n.parentElement || n.parentNode;
    }
    return null;
  }
  if (this.nodeType === 9) { // DOCUMENT_NODE
    return this.documentElement ? this.documentElement.lookupPrefix(ns) : null;
  }
  if (this.nodeType === 10 || this.nodeType === 11) { // DOCUMENT_TYPE_NODE || DOCUMENT_FRAGMENT_NODE
    return null;
  }
  if (this.nodeType === 2) { // ATTRIBUTE_NODE
    return this.ownerElement ? this.ownerElement.lookupPrefix(ns) : null;
  }
  const parent = this.parentElement || this.parentNode;
  return parent ? parent.lookupPrefix(ns) : null;
};

function computeDocumentBaseURI(doc) {
  if (!doc) return "about:blank";
  const docUrl = doc.URL || doc.documentURI || (doc.location && doc.location.href) || (typeof location !== "undefined" && location && location.href) || "about:blank";
  let baseEl = null;
  if (typeof findInSubtree === "function") {
    baseEl = findInSubtree(doc, function (el) {
      return el && el.nodeType === 1 &&
        String(el.localName || el.tagName || "").toLowerCase() === "base" &&
        typeof el.hasAttribute === "function" && el.hasAttribute("href");
    }, true);
  } else if (typeof doc.querySelector === "function") {
    baseEl = doc.querySelector("base[href]");
  }
  if (baseEl && typeof baseEl.getAttribute === "function") {
    const bHref = baseEl.getAttribute("href");
    if (bHref !== null) {
      try {
        const resolved = new URL(String(bHref).trim(), docUrl);
        if (resolved.protocol !== "data:" && resolved.protocol !== "javascript:") {
          return resolved.href;
        }
      } catch (e) {}
    }
  }
  return String(docUrl);
}
if (typeof globalThis !== "undefined") globalThis.__capsurf_computeDocumentBaseURI = computeDocumentBaseURI;

Object.defineProperty(Node.prototype, "baseURI", {
  get: function () {
    const doc = this.nodeType === 9 ? this : (this.ownerDocument || (typeof document !== "undefined" ? document : null));
    return computeDocumentBaseURI(doc);
  },
  configurable: true,
});


markNative(Node, "Node");
markNative(Node.prototype.lookupNamespaceURI, "lookupNamespaceURI");
markNative(Node.prototype.lookupPrefix, "lookupPrefix");
if (typeof Attr !== "undefined" && Attr.prototype) {
  if (Object.getPrototypeOf(Attr.prototype) === Object.prototype) {
    try { Object.setPrototypeOf(Attr.prototype, Node.prototype); } catch (e) {}
  }
  if (!Attr.prototype.lookupNamespaceURI) {
    Attr.prototype.lookupNamespaceURI = Node.prototype.lookupNamespaceURI;
  }
  if (!Attr.prototype.lookupPrefix) {
    Attr.prototype.lookupPrefix = Node.prototype.lookupPrefix;
  }
}
markNative(Node.prototype.getRootNode, "getRootNode");
markNative(Node.prototype.normalize, "normalize");

function characterDataReplaceData(node, offset, count, data) {
  let cur = "";
  if (node._data !== undefined) {
    cur = String(node._data);
  } else if (node._nid !== undefined && nativeElementGetTextContent) {
    try {
      cur = String(nativeElementGetTextContent.call(node) || "");
    } catch (e) {
      cur = "";
    }
  }
  const len = cur.length;
  const off = offset >>> 0;
  if (off > len) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("The offset " + off + " is larger than the node's length (" + len + ").", "IndexSizeError");
    }
    const err = new Error("IndexSizeError");
    err.name = "IndexSizeError";
    throw err;
  }
  let cnt = count >>> 0;
  if (off + cnt > len) {
    cnt = len - off;
  }
  const str = String(data);
  const oldVal = cur;
  node._data = cur.slice(0, off) + str + cur.slice(off + cnt);
  if (node._nid !== undefined && nativeElementSetTextContent) {
    try {
      nativeElementSetTextContent.call(node, node._data);
    } catch (e) {}
  }
  if (node.parentNode && node.parentNode.nodeType === 1 && String(node.parentNode.localName || node.parentNode.tagName || "").toLowerCase() === "style") {
    node.parentNode._sheet = null;
    if (nativeElementSetTextContent) {
      try { nativeElementSetTextContent.call(node.parentNode, node.parentNode.textContent); } catch (e) {}
    }
  }
  if (typeof global !== "undefined" && typeof global.__capsurf_rangeOnReplaceData === "function") {
    global.__capsurf_rangeOnReplaceData(node, off, cnt, str.length);
  }
  if (typeof notifyMutation === "function") {
    const rec = new MutationRecord("characterData", node);
    rec.oldValue = oldVal;
    notifyMutation(rec);
  }
}

function installCharacterDataMethods(proto) {
  Object.defineProperty(proto, "data", {
    get: function () {
      if (this._data !== undefined) return this._data;
      if (nativeElementGetTextContent && (this.nodeType === 3 || this.nodeType === 8)) {
        try {
          const t = nativeElementGetTextContent.call(this);
          if (t !== undefined && t !== null) return String(t);
        } catch (e) {}
      }
      return "";
    },
    set: function (v) {
      const str = v === null ? "" : String(v);
      const curLen = this.data.length;
      characterDataReplaceData(this, 0, curLen, str);
    },
    configurable: true,
  });
  Object.defineProperty(proto, "textContent", {
    get: function () { return this.data; },
    set: function (v) { this.data = v === null || v === undefined ? "" : String(v); },
    configurable: true,
  });
  Object.defineProperty(proto, "nodeValue", {
    get: function () { return this.data; },
    set: function (v) { this.data = v === null || v === undefined ? "" : String(v); },
    configurable: true,
  });
  Object.defineProperty(proto, "length", {
    get: function () { return this.data.length; },
    configurable: true,
  });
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
  proto.substringData = function (offset, count) {
    if (arguments.length < 2) throw new TypeError("Failed to execute 'substringData' on 'CharacterData': 2 arguments required.");
    const cur = this.data;
    const len = cur.length;
    const off = offset >>> 0;
    if (off > len) {
      if (typeof DOMException !== "undefined") {
        throw new DOMException("IndexSizeError", "IndexSizeError");
      }
      const err = new Error("IndexSizeError");
      err.name = "IndexSizeError";
      throw err;
    }
    const cnt = count >>> 0;
    if (off + cnt > len) return cur.slice(off);
    return cur.slice(off, off + cnt);
  };
  proto.appendData = function (data) {
    if (arguments.length < 1) throw new TypeError("Failed to execute 'appendData' on 'CharacterData': 1 argument required.");
    characterDataReplaceData(this, this.length, 0, data);
  };
  proto.insertData = function (offset, data) {
    if (arguments.length < 2) throw new TypeError("Failed to execute 'insertData' on 'CharacterData': 2 arguments required.");
    characterDataReplaceData(this, offset, 0, data);
  };
  proto.deleteData = function (offset, count) {
    characterDataReplaceData(this, offset, count, "");
  };
  proto.replaceData = function (offset, count, data) {
    characterDataReplaceData(this, offset, count, data);
  };
  markNative(proto.substringData, "substringData");
  markNative(proto.appendData, "appendData");
  markNative(proto.insertData, "insertData");
  markNative(proto.deleteData, "deleteData");
  markNative(proto.replaceData, "replaceData");
}

function CharacterData() {
  Node.call(this);
}
CharacterData.prototype = Object.create(Node.prototype);
CharacterData.prototype.constructor = CharacterData;
installCharacterDataMethods(CharacterData.prototype);
markNative(CharacterData, "CharacterData");

function Text(data) {
  Node.call(this);
  this._data = String(data !== undefined ? data : "");
  this.nodeType = TEXT_NODE;
  this.nodeName = "#text";
  this.parentNode = null;
}
Text.prototype = Object.create(CharacterData.prototype);
Text.prototype.constructor = Text;
Object.defineProperty(Text.prototype, "nodeType", { value: TEXT_NODE, writable: true, configurable: true });
Object.defineProperty(Text.prototype, "nodeName", { value: "#text", writable: true, configurable: true });
Object.defineProperty(Text.prototype, "tagName", { get: function () { return undefined; }, configurable: true });
const _nodeTagNameDesc = Object.getOwnPropertyDescriptor(Node.prototype, "tagName");
if (_nodeTagNameDesc && _nodeTagNameDesc.get) {
  const _origNodeTagNameGet = _nodeTagNameDesc.get;
  Object.defineProperty(Node.prototype, "tagName", {
    get: function () {
      if (this.nodeType !== 1) return undefined;
      return _origNodeTagNameGet.call(this);
    },
    configurable: true,
  });
} else {
  Object.defineProperty(Node.prototype, "tagName", {
    get: function () { return undefined; },
    configurable: true,
  });
}
const _wholeTextDesc = {
  get: function () {
    if (this.nodeType !== TEXT_NODE && this.nodeType !== CDATA_SECTION_NODE) return undefined;
    let cur = this;
    while (cur.previousSibling && (cur.previousSibling.nodeType === TEXT_NODE || cur.previousSibling.nodeType === CDATA_SECTION_NODE)) {
      cur = cur.previousSibling;
    }
    let out = "";
    while (cur && (cur.nodeType === TEXT_NODE || cur.nodeType === CDATA_SECTION_NODE)) {
      out += (cur.data !== undefined ? cur.data : (cur.nodeValue || cur.textContent || ""));
      cur = cur.nextSibling;
    }
    return out;
  },
  configurable: true,
};
Object.defineProperty(Text.prototype, "wholeText", _wholeTextDesc);
if (!Object.getOwnPropertyDescriptor(Node.prototype, "wholeText")) {
  Object.defineProperty(Node.prototype, "wholeText", _wholeTextDesc);
}

Text.prototype.splitText = function (offset) {
  const cur = this.data;
  const len = cur.length;
  const off = offset >>> 0;
  if (off > len) {
    if (typeof DOMException !== "undefined") {
      throw new DOMException("The offset " + off + " is larger than the Text node's length (" + len + ").", "IndexSizeError");
    }
    const err = new Error("IndexSizeError");
    err.name = "IndexSizeError";
    throw err;
  }
  const count = len - off;
  const newData = this.substringData(off, count);
  const newNode = new Text(newData);
  newNode.ownerDocument = this.ownerDocument;
  const parent = this.parentNode;
  if (parent !== null && parent !== undefined) {
    const kids = ensureChildren(parent);
    const nodeIndex = kids.indexOf(this);
    const nextSib = (nodeIndex >= 0 && nodeIndex + 1 < kids.length) ? kids[nodeIndex + 1] : null;
    newNode._skipRangeInsertNotify = true;
    try {
      if (nextSib) {
        parent.insertBefore(newNode, nextSib);
      } else {
        parent.appendChild(newNode);
      }
    } finally {
      newNode._skipRangeInsertNotify = false;
    }
    if (typeof global !== "undefined" && typeof global.__capsurf_rangeOnSplitText === "function") {
      global.__capsurf_rangeOnSplitText(this, newNode, off, parent, nodeIndex);
    }
  }
  this.replaceData(off, count, "");
  return newNode;
};
markNative(Text.prototype.splitText, "splitText");
if (!Object.getOwnPropertyDescriptor(Node.prototype, "splitText")) {
  Node.prototype.splitText = Text.prototype.splitText;
}
markNative(Text, "Text");

function Comment(data) {
  Node.call(this);
  this._data = String(data !== undefined ? data : "");
  this.nodeType = COMMENT_NODE;
  this.nodeName = "#comment";
}
Comment.prototype = Object.create(CharacterData.prototype);
Comment.prototype.constructor = Comment;
Object.defineProperty(Comment.prototype, "nodeType", { value: COMMENT_NODE, writable: true, configurable: true });
Object.defineProperty(Comment.prototype, "nodeName", { value: "#comment", writable: true, configurable: true });
Object.defineProperty(Comment.prototype, "tagName", { get: function () { return undefined; }, configurable: true });
markNative(Comment, "Comment");

function CDATASection(data) {
  Text.call(this, data);
  this.nodeType = CDATA_SECTION_NODE;
  this.nodeName = "#cdata-section";
}
CDATASection.prototype = Object.create(Text.prototype);
CDATASection.prototype.constructor = CDATASection;
Object.defineProperty(CDATASection.prototype, "nodeType", { value: CDATA_SECTION_NODE, writable: true, configurable: true });
Object.defineProperty(CDATASection.prototype, "nodeName", { value: "#cdata-section", writable: true, configurable: true });
markNative(CDATASection, "CDATASection");

function ProcessingInstruction(target, data) {
  CharacterData.call(this);
  this._data = String(data !== undefined ? data : "");
  this._target = String(target !== undefined ? target : "");
  this.nodeType = PROCESSING_INSTRUCTION_NODE;
}
ProcessingInstruction.prototype = Object.create(CharacterData.prototype);
ProcessingInstruction.prototype.constructor = ProcessingInstruction;
Object.defineProperty(ProcessingInstruction.prototype, "nodeType", { value: PROCESSING_INSTRUCTION_NODE, writable: true, configurable: true });
Object.defineProperty(ProcessingInstruction.prototype, "nodeName", {
  get: function () { return this._target || ""; },
  configurable: true,
});
Object.defineProperty(ProcessingInstruction.prototype, "target", {
  get: function () { return this._target || ""; },
  configurable: true,
});
markNative(ProcessingInstruction, "ProcessingInstruction");

if (typeof global.__capsurf_register_fragment_shadow === "function") global.__capsurf_register_fragment_shadow();
const installChildNodeMethods = global.__capsurf_installChildNodeMethods;
if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype && typeof global.__capsurf_moveBeforeFn === "function") {
  DocumentFragment.prototype.moveBefore = global.__capsurf_moveBeforeFn;
}
if (typeof Element !== "undefined" && Element.prototype && typeof global.__capsurf_installParentNodeMethods === "function") {
  global.__capsurf_installParentNodeMethods(Element.prototype);
}
if (typeof DocumentType !== "undefined" && DocumentType.prototype && typeof installChildNodeMethods === "function") {
  installChildNodeMethods(DocumentType.prototype);
}
if (typeof global.__capsurf_defineAdoptedStyleSheets === "function") {
  global.__capsurf_defineAdoptedStyleSheets(ShadowRoot.prototype);
}

if (typeof Document !== "undefined" && Document.prototype) {
  if (!Object.getOwnPropertyDescriptor(Document.prototype, "textContent")) {
    Object.defineProperty(Document.prototype, "textContent", {
      get: function () { return null; },
      set: function () {},
      configurable: true,
    });
  }
  if (!Document.prototype.createTextNode) {
    Document.prototype.createTextNode = function (text) {
      if (arguments.length < 1) throw new TypeError("Failed to execute 'createTextNode' on 'Document': 1 argument required, but only 0 present.");
      return new Text(String(text));
    };
    markNative(Document.prototype.createTextNode, "createTextNode");
  }
  if (!Document.prototype.createComment) {
    Document.prototype.createComment = function (data) {
      if (arguments.length < 1) throw new TypeError("Failed to execute 'createComment' on 'Document': 1 argument required, but only 0 present.");
      return new Comment(String(data));
    };
    markNative(Document.prototype.createComment, "createComment");
  }
  if (!Document.prototype.createDocumentFragment) {
    Document.prototype.createDocumentFragment = function () {
      return new DocumentFragment();
    };
    markNative(Document.prototype.createDocumentFragment, "createDocumentFragment");
  }
  const origImportNode = Document.prototype.importNode;
  Document.prototype.importNode = function (node, deep) {
    if (!node || typeof node !== "object") {
      throw new TypeError("Failed to execute 'importNode' on 'Document': parameter 1 is not of type 'Node'.");
    }
    if ((typeof ShadowRoot === "function" && node instanceof ShadowRoot)) {
      if (typeof DOMException !== "undefined") {
        throw new DOMException("Failed to execute 'importNode' on 'Document': ShadowRoot nodes are not importable.", "NotSupportedError");
      }
      const err = new Error("Failed to execute 'importNode' on 'Document': ShadowRoot nodes are not importable.");
      err.name = "NotSupportedError";
      throw err;
    }
    const targetDoc = this;
    function setOwnerDocRec(n) {
      if (!n || typeof n !== "object") return;
      try { Object.defineProperty(n, "ownerDocument", { value: targetDoc, writable: true, configurable: true }); }
      catch (e) { try { n.ownerDocument = targetDoc; } catch (e2) {} }
      const kids = n._children || n.childNodes;
      if (kids && kids.length) {
        for (let i = 0; i < kids.length; i++) setOwnerDocRec(kids[i]);
      }
    }
    if (!isParsedNode(node) && !(node.ownerDocument && node.ownerDocument._isTemplateDoc) && typeof origImportNode === "function") {
      try {
        const nativeCloned = origImportNode.call(this, node, Boolean(deep));
        if (nativeCloned) {
          setOwnerDocRec(nativeCloned);
          return nativeCloned;
        }
      } catch (e) {}
    }
    const cloned = node.cloneNode(Boolean(deep));
    setOwnerDocRec(cloned);
    const ce = (typeof customElements !== "undefined" && customElements) ||
      (typeof global !== "undefined" && global.customElements) ||
      (typeof globalThis !== "undefined" && globalThis.customElements);
    if (ce && typeof ce.upgrade === "function" && !this._isInertTemplateDocument) {
      ce.upgrade(cloned);
    }
    return cloned;
  };
  markNative(Document.prototype.importNode, "importNode");
  if (typeof global !== "undefined" && global.document && Object.prototype.hasOwnProperty.call(global.document, "importNode")) {
    try { global.document.importNode = Document.prototype.importNode; } catch (e) {}
  }
}
global.executeConnectedScripts = executeConnectedScripts;
global.notifyConnectedCustomElements = notifyConnectedCustomElements;
global.notifyDisconnectedCustomElements = notifyDisconnectedCustomElements;
global.adoptSubtreeOnInsert = adoptSubtreeOnInsert;
if (typeof global.__capsurf_patchNodeCore === "function") {
  global.__capsurf_patchNodeCore(
    typeof Node !== "undefined" ? Node.prototype : undefined,
    typeof CharacterData !== "undefined" ? CharacterData.prototype : undefined,
    typeof Text !== "undefined" ? Text.prototype : undefined,
    typeof Element !== "undefined" ? Element.prototype : undefined,
    {
      appendChild: nativeElementAppendChild,
      insertBefore: nativeElementInsertBefore,
      removeChild: nativeElementRemoveChild,
      replaceChild: nativeElementReplaceChild,
      getTextContent: nativeElementGetTextContent,
      setTextContent: nativeElementSetTextContent,
      firstChild: nativeElementFirstChild,
      nextSibling: nativeElementNextSibling,
    }
  );
}
