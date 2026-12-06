// src/js/shim/range.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/range.ts

// AbstractRange, StaticRange, Range -> native CP (src/js/impl/range_impl.cp)
function getRangeRoot(node) {
  let cur = node;
  while (cur && cur.parentNode) {
    cur = cur.parentNode;
  }
  return cur;
}

function isNodeInDocument(node, doc) {
  if (!node) return false;
  if (!doc) doc = typeof document !== "undefined" ? document : null;
  if (!doc) return true;
  if (node === doc) return true;
  let curr = node;
  while (curr) {
    if (curr === doc) return true;
    curr = curr.parentNode || curr.parentElement || (curr.nodeType === 11 ? curr.host : null);
  }
  return false;
}

function compareBoundaryPoints(nodeA, offsetA, nodeB, offsetB) {
  if (nodeA === nodeB) {
    if (offsetA === offsetB) return 0;
    return offsetA < offsetB ? -1 : 1;
  }
  if (isInclusiveAncestorNode(nodeA, nodeB)) {
    let child = nodeB;
    while (child && (child.parentNode || child.parentElement) !== nodeA) {
      child = child.parentNode || child.parentElement;
    }
    if (child) {
      let idx = 0;
      let sibling = nodeA.firstChild;
      while (sibling && sibling !== child) {
        idx++;
        sibling = sibling.nextSibling;
      }
      if (idx < offsetA) return 1;
      return -1;
    }
  }
  if (isInclusiveAncestorNode(nodeB, nodeA)) {
    let child = nodeA;
    while (child && (child.parentNode || child.parentElement) !== nodeB) {
      child = child.parentNode || child.parentElement;
    }
    if (child) {
      let idx = 0;
      let sibling = nodeB.firstChild;
      while (sibling && sibling !== child) {
        idx++;
        sibling = sibling.nextSibling;
      }
      if (offsetB <= idx) return 1;
      return -1;
    }
  }
  // Find lowest common ancestor via parentNode chains
  const ancestorsA = [];
  let cur = nodeA;
  while (cur) {
    ancestorsA.push(cur);
    cur = cur.parentNode || cur.parentElement;
  }
  let curB = nodeB;
  let prevB = null;
  while (curB) {
    const idxA = ancestorsA.indexOf(curB);
    if (idxA > 0 && prevB) {
      const childA = ancestorsA[idxA - 1];
      let s = childA.nextSibling;
      while (s) {
        if (s === prevB) return -1; // nodeA precedes nodeB
        s = s.nextSibling;
      }
      return 1; // nodeB precedes nodeA
    }
    prevB = curB;
    curB = curB.parentNode || curB.parentElement;
  }
  if (typeof nodeA.compareDocumentPosition === "function") {
    const pos = nodeA.compareDocumentPosition(nodeB);
    if (pos & 4) { // DOCUMENT_POSITION_FOLLOWING: nodeB follows nodeA
      return -1;
    }
    if (pos & 2) { // DOCUMENT_POSITION_PRECEDING: nodeB precedes nodeA
      return 1;
    }
  }
  return 0;
}

const _pendingSelectionChangeDocs = new WeakSet();

function scheduleDocumentSelectionChange(doc) {
  const targetDoc = doc || (typeof document !== "undefined" ? document : null);
  if (!targetDoc || typeof targetDoc.dispatchEvent !== "function") return;
  if (_pendingSelectionChangeDocs.has(targetDoc)) return;
  _pendingSelectionChangeDocs.add(targetDoc);
  const sched = typeof setTimeout === "function"
    ? function (fn) { setTimeout(fn, 0); }
    : (typeof queueMicrotask === "function" ? queueMicrotask : function (fn) { fn(); });
  sched(function () {
    _pendingSelectionChangeDocs.delete(targetDoc);
    try {
      targetDoc.dispatchEvent(new Event("selectionchange"));
    } catch (e) {}
  });
}

const _selState = new WeakMap();

function selLive(sel) {
  const st = _selState.get(sel);
  if (!st || !st.range) return null;
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (st.range.startContainer && !isNodeInDocument(st.range.startContainer, doc)) {
    if (st.range._selection === sel) st.range._selection = null;
    st.range = null;
    st.direction = "none";
    return null;
  }
  if (st.range.endContainer && !isNodeInDocument(st.range.endContainer, doc)) {
    if (st.range._selection === sel) st.range._selection = null;
    st.range = null;
    st.direction = "none";
    return null;
  }
  return st.range;
}

function selScheduleChange(sel) {
  const st = _selState.get(sel);
  scheduleDocumentSelectionChange(st ? st.doc : null);
}

let _selSuppressDepth = 0;

function selOnRangeMutated(sel, range) {
  if (_selSuppressDepth > 0) return;
  const st = _selState.get(sel);
  if (st && range === st.range) {
    selScheduleChange(sel);
  }
}

function Selection(doc) {
  _selState.set(this, {
    doc: doc || (typeof document !== "undefined" ? document : null),
    range: null,
    direction: "none",
  });
}

Object.defineProperty(Selection.prototype, "rangeCount", {
  get: function () {
    return selLive(this) ? 1 : 0;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "isCollapsed", {
  get: function () {
    const r = selLive(this);
    return r ? r.collapsed : true;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "type", {
  get: function () {
    const r = selLive(this);
    if (!r) return "None";
    return r.collapsed ? "Caret" : "Range";
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "direction", {
  get: function () {
    if (!selLive(this)) return "none";
    const st = _selState.get(this);
    return (st && st.direction) || "none";
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "anchorNode", {
  get: function () {
    const r = selLive(this);
    if (!r) return null;
    const st = _selState.get(this);
    return st && st.direction === "backward" ? r.endContainer : r.startContainer;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "anchorOffset", {
  get: function () {
    const r = selLive(this);
    if (!r) return 0;
    const st = _selState.get(this);
    return st && st.direction === "backward" ? r.endOffset : r.startOffset;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "focusNode", {
  get: function () {
    const r = selLive(this);
    if (!r) return null;
    const st = _selState.get(this);
    return st && st.direction === "backward" ? r.startContainer : r.endContainer;
  },
  configurable: true,
  enumerable: true,
});

Object.defineProperty(Selection.prototype, "focusOffset", {
  get: function () {
    const r = selLive(this);
    if (!r) return 0;
    const st = _selState.get(this);
    return st && st.direction === "backward" ? r.startOffset : r.endOffset;
  },
  configurable: true,
  enumerable: true,
});

Selection.prototype.getRangeAt = function (index) {
  const r = selLive(this);
  if (!r || index >>> 0 !== 0) {
    throw new DOMException("Selection.getRangeAt: index out of range", "IndexSizeError");
  }
  return r;
};

Selection.prototype.deleteFromDocument = function () {
  const r = selLive(this);
  if (r) {
    _selSuppressDepth++;
    try {
      r.deleteContents();
    } finally {
      _selSuppressDepth--;
    }
    selScheduleChange(this);
  }
};

Selection.prototype.addRange = function (range) {
  if (!range) return;
  const st = _selState.get(this);
  if (!st) return;
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(range.startContainer, doc) || !isNodeInDocument(range.endContainer, doc)) {
    return;
  }
  if (selLive(this)) return;
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = range;
  range._selection = this;
  st.direction = range.collapsed ? "none" : "forward";
  selScheduleChange(this);
};

Selection.prototype.removeRange = function (range) {
  const st = _selState.get(this);
  const current = selLive(this);
  if (!st || current !== range) {
    throw new DOMException("removeRange: the given Range is not in the selection", "NotFoundError");
  }
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = null;
  st.direction = "none";
  selScheduleChange(this);
};

Selection.prototype.removeAllRanges = function () {
  const st = _selState.get(this);
  if (!st) return;
  const hadRange = st.range !== null;
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = null;
  st.direction = "none";
  if (hadRange) selScheduleChange(this);
};

Selection.prototype.empty = function () {
  this.removeAllRanges();
};

Selection.prototype.collapse = function (node, offset) {
  const st = _selState.get(this);
  if (!st) return;
  if (node === null || node === undefined) {
    this.removeAllRanges();
    return;
  }
  const o = offset === undefined ? 0 : Number(offset);
  if (o < 0) {
    throw new DOMException("collapse: offset out of bounds", "IndexSizeError");
  }
  const maxLen = getNodeLength(node);
  if (o > maxLen) {
    throw new DOMException("collapse: offset out of bounds", "IndexSizeError");
  }
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(node, doc)) {
    return;
  }
  const r = new Range();
  r.setStart(node, o);
  r.setEnd(node, o);
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = r;
  r._selection = this;
  st.direction = "none";
  selScheduleChange(this);
};

Selection.prototype.setPosition = function (node, offset) {
  this.collapse(node, offset);
};

Selection.prototype.collapseToStart = function () {
  const r = selLive(this);
  if (!r) throw new DOMException("collapseToStart: there is no selection", "InvalidStateError");
  this.collapse(r.startContainer, r.startOffset);
};

Selection.prototype.collapseToEnd = function () {
  const r = selLive(this);
  if (!r) throw new DOMException("collapseToEnd: there is no selection", "InvalidStateError");
  this.collapse(r.endContainer, r.endOffset);
};

Selection.prototype.extend = function (node, offset) {
  if (!node) throw new TypeError("extend: node required");
  const st = _selState.get(this);
  const r = selLive(this);
  if (!st || !r) throw new DOMException("extend: there is no selection", "InvalidStateError");
  const o = offset === undefined ? 0 : Number(offset);
  if (o < 0) {
    throw new DOMException("extend: offset out of bounds", "IndexSizeError");
  }
  const maxLen = getNodeLength(node);
  if (o > maxLen) {
    throw new DOMException("extend: offset out of bounds", "IndexSizeError");
  }
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(node, doc)) {
    return;
  }

  const anchorNode = this.anchorNode;
  const anchorOffset = this.anchorOffset;
  if (!anchorNode) return;

  const cmp = compareBoundaryPoints(anchorNode, anchorOffset, node, o);
  let isBackward = false;
  let startNode, startOffset, endNode, endOffset;
  if (cmp > 0) {
    isBackward = true;
    startNode = node;
    startOffset = o;
    endNode = anchorNode;
    endOffset = anchorOffset;
  } else {
    isBackward = false;
    startNode = anchorNode;
    startOffset = anchorOffset;
    endNode = node;
    endOffset = o;
  }

  _selSuppressDepth++;
  try {
    r.setStart(startNode, startOffset);
    r.setEnd(endNode, endOffset);
  } finally {
    _selSuppressDepth--;
  }
  st.direction = (startNode === endNode && startOffset === endOffset) ? "none" : (isBackward ? "backward" : "forward");
  selScheduleChange(this);
};

Selection.prototype.setBaseAndExtent = function (anchorNode, anchorOffset, focusNode, focusOffset) {
  if (!anchorNode || !focusNode) throw new TypeError("setBaseAndExtent: nodes required");
  const st = _selState.get(this);
  if (!st) return;
  const ao = anchorOffset === undefined ? 0 : Number(anchorOffset);
  const fo = focusOffset === undefined ? 0 : Number(focusOffset);
  if (ao < 0 || ao > getNodeLength(anchorNode)) {
    throw new DOMException("setBaseAndExtent: anchor offset out of bounds", "IndexSizeError");
  }
  if (fo < 0 || fo > getNodeLength(focusNode)) {
    throw new DOMException("setBaseAndExtent: focus offset out of bounds", "IndexSizeError");
  }
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(anchorNode, doc) || !isNodeInDocument(focusNode, doc)) {
    return;
  }
  const cmp = compareBoundaryPoints(anchorNode, ao, focusNode, fo);
  let isBackward = false;
  let startNode, startOffset, endNode, endOffset;
  if (cmp > 0) {
    isBackward = true;
    startNode = focusNode;
    startOffset = fo;
    endNode = anchorNode;
    endOffset = ao;
  } else {
    isBackward = false;
    startNode = anchorNode;
    startOffset = ao;
    endNode = focusNode;
    endOffset = fo;
  }
  const r = new Range();
  r.setStart(startNode, startOffset);
  r.setEnd(endNode, endOffset);
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = r;
  r._selection = this;
  st.direction = (startNode === endNode && startOffset === endOffset) ? "none" : (isBackward ? "backward" : "forward");
  selScheduleChange(this);
};

Selection.prototype.selectAllChildren = function (node) {
  if (!node) throw new TypeError("selectAllChildren: node required");
  const st = _selState.get(this);
  if (!st) return;
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(node, doc)) return;
  const childCount = node.childNodes ? node.childNodes.length : 0;
  const r = new Range();
  r.setStart(node, 0);
  r.setEnd(node, childCount);
  if (st.range && st.range._selection === this) {
    st.range._selection = null;
  }
  st.range = r;
  r._selection = this;
  st.direction = "forward";
  selScheduleChange(this);
};

Selection.prototype.containsNode = function (node, allowPartialContainment) {
  const st = _selState.get(this);
  const r = selLive(this);
  if (!st || !r || !node) return false;
  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  if (!isNodeInDocument(node, doc)) return false;
  const parent = node.parentNode;
  if (!parent) return false;
  const kids = parent.childNodes || parent._children || [];
  let idx = -1;
  for (let i = 0; i < kids.length; i++) {
    if (kids[i] === node) { idx = i; break; }
  }
  if (idx < 0) return false;
  if (allowPartialContainment) {
    const startBeforeEnd = compareBoundaryPoints(parent, idx, r.endContainer, r.endOffset) < 0 ||
      (compareBoundaryPoints(parent, idx, r.endContainer, r.endOffset) === 0 && r.collapsed);
    const endAfterStart = compareBoundaryPoints(parent, idx + 1, r.startContainer, r.startOffset) > 0 ||
      (compareBoundaryPoints(parent, idx + 1, r.startContainer, r.startOffset) === 0 && r.collapsed);
    return startBeforeEnd && endAfterStart;
  }
  return compareBoundaryPoints(parent, idx, r.startContainer, r.startOffset) >= 0 &&
         compareBoundaryPoints(parent, idx + 1, r.endContainer, r.endOffset) <= 0;
};

Selection.prototype.modify = function (alter, direction, granularity) {
  const st = _selState.get(this);
  const r = selLive(this);
  if (!st || !r) return;
  const alt = String(alter || "move").toLowerCase();
  const dir = String(direction || "forward").toLowerCase();
  const gran = String(granularity || "character").toLowerCase();
  const isFwd = dir === "forward" || dir === "right";

  let curNode = this.focusNode;
  let curOffset = this.focusOffset;
  if (!curNode) return;

  const doc = st.doc || (typeof document !== "undefined" ? document : null);
  const root = (doc && (doc.body || doc.documentElement)) || getNodeRoot(curNode);
  const textNodes = [];
  (function collectText(n) {
    if (!n) return;
    if (n.nodeType === 3) {
      textNodes.push(n);
      return;
    }
    const kids = n.childNodes || n._children || [];
    for (let i = 0; i < kids.length; i++) collectText(kids[i]);
  })(root);

  const findNextText = (fromNode, fromOffset, forward) => {
    for (let i = 0; i < textNodes.length; i++) {
      const tn = forward ? textNodes[i] : textNodes[textNodes.length - 1 - i];
      const len = getNodeLength(tn);
      if (len === 0) continue;
      if (forward) {
        if (compareBoundaryPoints(tn, 0, fromNode, fromOffset) >= 0) return tn;
      } else {
        if (compareBoundaryPoints(tn, len, fromNode, fromOffset) <= 0) return tn;
      }
    }
    return null;
  };

  if (curNode.nodeType !== 3) {
    const nextTn = findNextText(curNode, curOffset, isFwd);
    if (!nextTn) return;
    curNode = nextTn;
    curOffset = isFwd ? 0 : getNodeLength(nextTn);
  }

  const txt = String(curNode.data !== undefined ? curNode.data : (curNode.textContent || ""));
  let newNode = curNode;
  let newOffset = curOffset;

  if (gran === "character") {
    if (isFwd) {
      if (curOffset < txt.length) {
        newOffset = curOffset + 1;
      } else {
        const idx = textNodes.indexOf(curNode);
        for (let i = idx + 1; i < textNodes.length; i++) {
          if (getNodeLength(textNodes[i]) > 0) {
            newNode = textNodes[i];
            newOffset = 1;
            break;
          }
        }
      }
    } else {
      if (curOffset > 0) {
        newOffset = curOffset - 1;
      } else {
        const idx = textNodes.indexOf(curNode);
        for (let i = idx - 1; i >= 0; i--) {
          const l = getNodeLength(textNodes[i]);
          if (l > 0) {
            newNode = textNodes[i];
            newOffset = l - 1;
            break;
          }
        }
      }
    }
  } else if (gran === "word") {
    if (isFwd) {
      let i = curOffset;
      while (i < txt.length && /\s/.test(txt[i])) i++;
      while (i < txt.length && !/\s/.test(txt[i])) i++;
      if (i === curOffset && curOffset >= txt.length) {
        const idx = textNodes.indexOf(curNode);
        for (let j = idx + 1; j < textNodes.length; j++) {
          const nt = String(textNodes[j].data !== undefined ? textNodes[j].data : (textNodes[j].textContent || ""));
          if (nt.length > 0) {
            newNode = textNodes[j];
            let k = 0;
            while (k < nt.length && /\s/.test(nt[k])) k++;
            while (k < nt.length && !/\s/.test(nt[k])) k++;
            newOffset = k;
            break;
          }
        }
      } else {
        newOffset = i;
      }
    } else {
      let i = curOffset;
      while (i > 0 && /\s/.test(txt[i - 1])) i--;
      while (i > 0 && !/\s/.test(txt[i - 1])) i--;
      newOffset = i;
    }
  } else if (gran === "line" || gran === "paragraph" || gran === "sentence") {
    newOffset = isFwd ? txt.length : 0;
  } else if (gran === "documentboundary") {
    if (textNodes.length > 0) {
      newNode = isFwd ? textNodes[textNodes.length - 1] : textNodes[0];
      newOffset = isFwd ? getNodeLength(newNode) : 0;
    }
  }

  if (alt === "extend") {
    this.extend(newNode, newOffset);
  } else {
    this.collapse(newNode, newOffset);
  }
};

Selection.prototype.toString = function () {
  const r = selLive(this);
  if (r && !r.collapsed) {
    const isHtmlInert = function (node) {
      let cur = node;
      while (cur) {
        if (cur.nodeType === 1) {
          const ns = cur.namespaceURI;
          if ((!ns || ns === "http://www.w3.org/1999/xhtml") && typeof cur.hasAttribute === "function" && cur.hasAttribute("inert")) {
            return true;
          }
        }
        cur = cur.parentNode;
      }
      return false;
    };
    const root = r.commonAncestorContainer;
    if (root) {
      let out = "";
      const sc = r.startContainer, so = r.startOffset;
      const ec = r.endContainer, eo = r.endOffset;
      const walkNonInert = function (n) {
        if (!n) return;
        if (n.nodeType === 1) {
          const ns = n.namespaceURI;
          if ((!ns || ns === "http://www.w3.org/1999/xhtml") && typeof n.hasAttribute === "function" && n.hasAttribute("inert")) {
            return;
          }
        }
        if (n.nodeType === 3) {
          if (isHtmlInert(n)) return;
          const txt = n.data !== undefined ? String(n.data) : String(n.textContent || "");
          if (n === sc && n === ec) {
            out += txt.slice(so, eo);
          } else if (n === sc) {
            out += txt.slice(so);
          } else if (n === ec) {
            out += txt.slice(0, eo);
          } else if (compareBoundaryPoints(n, txt.length, sc, so) > 0 && compareBoundaryPoints(n, 0, ec, eo) < 0) {
            out += txt;
          }
          return;
        }
        const kids = n.childNodes || n._children || [];
        for (let i = 0; i < kids.length; i++) walkNonInert(kids[i]);
      };
      walkNonInert(root);
      return out;
    }
    return r.toString ? r.toString() : "";
  }
  const st = _selState.get(this);
  const doc = (st && st.doc) || (typeof document !== "undefined" ? document : null);
  const ae = doc ? doc.activeElement : null;
  if (ae && ae.nodeType === 1) {
    const tag = String(ae.tagName || ae.localName || "").toLowerCase();
    if (tag === "input" || tag === "textarea") {
      const s = ae._selectionStart || 0;
      const e = ae._selectionEnd || 0;
      if (e > s) {
        const val = typeof getValueRaw === "function" ? getValueRaw(ae) : (ae._value !== undefined ? ae._value : (ae.value || ""));
        return String(val || "").slice(s, e);
      }
    }
  }
  return "";
};

markNative(Selection, "Selection");
markNative(Selection.prototype.getRangeAt, "getRangeAt");
markNative(Selection.prototype.addRange, "addRange");
markNative(Selection.prototype.removeRange, "removeRange");
markNative(Selection.prototype.removeAllRanges, "removeAllRanges");
markNative(Selection.prototype.empty, "empty");
markNative(Selection.prototype.collapse, "collapse");
markNative(Selection.prototype.setPosition, "setPosition");
markNative(Selection.prototype.collapseToStart, "collapseToStart");
markNative(Selection.prototype.collapseToEnd, "collapseToEnd");
markNative(Selection.prototype.extend, "extend");
markNative(Selection.prototype.setBaseAndExtent, "setBaseAndExtent");
markNative(Selection.prototype.selectAllChildren, "selectAllChildren");
markNative(Selection.prototype.containsNode, "containsNode");
markNative(Selection.prototype.toString, "toString");
