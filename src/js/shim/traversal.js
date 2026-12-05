// src/js/shim/traversal.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/traversal.ts

const NodeFilter = {
  SHOW_ALL: SHOW_ALL,
  SHOW_ELEMENT: SHOW_ELEMENT,
  SHOW_ATTRIBUTE: SHOW_ATTRIBUTE,
  SHOW_TEXT: SHOW_TEXT,
  SHOW_CDATA_SECTION: SHOW_CDATA_SECTION,
  SHOW_ENTITY_REFERENCE: SHOW_ENTITY_REFERENCE,
  SHOW_ENTITY: SHOW_ENTITY,
  SHOW_PROCESSING_INSTRUCTION: SHOW_PROCESSING_INSTRUCTION,
  SHOW_COMMENT: SHOW_COMMENT,
  SHOW_DOCUMENT: SHOW_DOCUMENT,
  SHOW_DOCUMENT_TYPE: SHOW_DOCUMENT_TYPE,
  SHOW_DOCUMENT_FRAGMENT: SHOW_DOCUMENT_FRAGMENT,
  SHOW_NOTATION: SHOW_NOTATION,
  FILTER_ACCEPT: FILTER_ACCEPT,
  FILTER_REJECT: FILTER_REJECT,
  FILTER_SKIP: FILTER_SKIP,
};

function filterNode(node, whatToShow, filter, state) {
  if (state && state.active) {
    const DOMEx = typeof DOMException !== "undefined" ? DOMException : Error;
    throw new DOMEx("The object is in an invalid state.", "InvalidStateError");
  }
  const type = node.nodeType;
  const bit = 1 << (type - 1);
  if (!(whatToShow & bit)) {
    return FILTER_SKIP;
  }
  if (filter === null || filter === undefined) return FILTER_ACCEPT;
  let filterOwnRealm = null;
  try {
    filterOwnRealm = filter && filter.__capsurf_realm;
  } catch (e) {}
  const realm = filterOwnRealm || (state && state.filterRealm) || null;
  if (realm) {
    const fe = (realm.document && realm.document._iframeElement) || null;
    if ((fe && (!fe.isConnected || fe._capsurf_disconnected)) ||
        (typeof global !== "undefined" && realm !== global && realm !== global.window && realm.parent === null)) {
      throw new TypeError("Cannot execute NodeFilter callback from a detached browsing context.");
    }
  }
  let res;
  if (state) state.active = true;
  try {
    if (typeof filter === "function") {
      res = filter(node);
    } else {
      const acceptNode = filter.acceptNode;
      if (typeof acceptNode !== "function") {
        throw new TypeError("Failed to execute 'acceptNode' on 'NodeFilter': The provided value is not a function.");
      }
      res = acceptNode.call(filter, node);
    }
  } finally {
    if (state) state.active = false;
  }
  return (Number(res) >>> 0) & 0xFFFF;
}

const _twState = new WeakMap();
if (typeof global !== "undefined" && !Array.isArray(global.__capsurf_active_window_stack)) {
  global.__capsurf_active_window_stack = [];
}

function _getFilterRealm(filter) {
  if (!filter) return null;
  try {
    if (filter.__capsurf_realm) return filter.__capsurf_realm;
  } catch (e) {}
  const stack = typeof global !== "undefined" ? global.__capsurf_active_window_stack : null;
  if (Array.isArray(stack) && stack.length > 0) {
    return stack[stack.length - 1];
  }
  return null;
}

function TreeWalker(root, whatToShow, filter) {
  if (!root || typeof root.nodeType !== "number") throw new TypeError("Root node required");
  _twState.set(this, {
    root: root,
    whatToShow: whatToShow !== undefined ? (Number(whatToShow) >>> 0) : SHOW_ALL,
    filter: filter || null,
    filterRealm: _getFilterRealm(filter),
    currentNode: root,
    active: false,
  });
}

["root", "whatToShow", "filter"].forEach(function (prop) {
  Object.defineProperty(TreeWalker.prototype, prop, {
    get: function () {
      const st = _twState.get(this);
      if (!st) throw new TypeError("Illegal invocation");
      return st[prop];
    },
    configurable: true,
    enumerable: true,
  });
});
Object.defineProperty(TreeWalker.prototype, "currentNode", {
  get: function () {
    const st = _twState.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    return st.currentNode;
  },
  set: function (v) {
    const st = _twState.get(this);
    if (!st) throw new TypeError("Illegal invocation");
    if (!v || typeof v.nodeType !== "number") throw new TypeError("Failed to set 'currentNode': value is not of type 'Node'.");
    st.currentNode = v;
  },
  configurable: true,
  enumerable: true,
});

TreeWalker.prototype.parentNode = function () {
  const st = _twState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.currentNode;
  while (node && node !== st.root) {
    node = node.parentNode || node.parentElement;
    if (node) {
      const res = filterNode(node, st.whatToShow, st.filter, st);
      if (res === FILTER_ACCEPT) {
        st.currentNode = node;
        return node;
      }
    }
  }
  return null;
};

function traverseChildren(walker, isFirst) {
  const st = _twState.get(walker);
  if (!st) throw new TypeError("Illegal invocation");
  let node = isFirst ? st.currentNode.firstChild : st.currentNode.lastChild;
  while (node) {
    const result = filterNode(node, st.whatToShow, st.filter, st);
    if (result === FILTER_ACCEPT) {
      st.currentNode = node;
      return node;
    }
    if (result === FILTER_SKIP) {
      const child = isFirst ? node.firstChild : node.lastChild;
      if (child) {
        node = child;
        continue;
      }
    }
    while (node) {
      const sibling = isFirst ? node.nextSibling : node.previousSibling;
      if (sibling) {
        node = sibling;
        break;
      }
      const parent = node.parentNode || node.parentElement;
      if (!parent || parent === st.root || parent === st.currentNode) return null;
      node = parent;
    }
  }
  return null;
}

function traverseSiblings(walker, isNext) {
  const st = _twState.get(walker);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.currentNode;
  if (node === st.root) return null;
  while (true) {
    let sibling = isNext ? node.nextSibling : node.previousSibling;
    while (sibling) {
      node = sibling;
      const result = filterNode(node, st.whatToShow, st.filter, st);
      if (result === FILTER_ACCEPT) {
        st.currentNode = node;
        return node;
      }
      sibling = isNext ? node.firstChild : node.lastChild;
      if (result === FILTER_REJECT || !sibling) {
        sibling = isNext ? node.nextSibling : node.previousSibling;
      }
    }
    node = node.parentNode || node.parentElement;
    if (!node || node === st.root) return null;
    if (filterNode(node, st.whatToShow, st.filter, st) === FILTER_ACCEPT) return null;
  }
}

TreeWalker.prototype.firstChild = function () {
  return traverseChildren(this, true);
};

TreeWalker.prototype.lastChild = function () {
  return traverseChildren(this, false);
};

TreeWalker.prototype.previousSibling = function () {
  return traverseSiblings(this, false);
};

TreeWalker.prototype.nextSibling = function () {
  return traverseSiblings(this, true);
};

TreeWalker.prototype.nextNode = function () {
  const st = _twState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.currentNode;
  let result = FILTER_ACCEPT;
  while (true) {
    while (result !== FILTER_REJECT && node.firstChild) {
      node = node.firstChild;
      result = filterNode(node, st.whatToShow, st.filter, st);
      if (result === FILTER_ACCEPT) {
        st.currentNode = node;
        return node;
      }
    }
    let following = null;
    while (node) {
      if (node === st.root) return null;
      if (node.nextSibling) {
        following = node.nextSibling;
        break;
      }
      node = node.parentNode || node.parentElement;
    }
    if (!following) return null;
    node = following;
    result = filterNode(node, st.whatToShow, st.filter, st);
    if (result === FILTER_ACCEPT) {
      st.currentNode = node;
      return node;
    }
  }
};

TreeWalker.prototype.previousNode = function () {
  const st = _twState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.currentNode;
  while (node !== st.root) {
    let sibling = node.previousSibling;
    while (sibling) {
      node = sibling;
      let result = filterNode(node, st.whatToShow, st.filter, st);
      while (result !== FILTER_REJECT && node.lastChild) {
        node = node.lastChild;
        result = filterNode(node, st.whatToShow, st.filter, st);
      }
      if (result === FILTER_ACCEPT) {
        st.currentNode = node;
        return node;
      }
      sibling = node.previousSibling;
    }
    if (node === st.root) return null;
    const parent = node.parentNode || node.parentElement;
    if (!parent) return null;
    node = parent;
    if (filterNode(node, st.whatToShow, st.filter, st) === FILTER_ACCEPT) {
      st.currentNode = node;
      return node;
    }
  }
  return null;
};

markNative(TreeWalker, "TreeWalker");
Object.defineProperty(TreeWalker.prototype, Symbol.toStringTag, {
  value: "TreeWalker",
  configurable: true,
});
markNative(TreeWalker.prototype.parentNode, "parentNode");
markNative(TreeWalker.prototype.firstChild, "firstChild");
markNative(TreeWalker.prototype.lastChild, "lastChild");
markNative(TreeWalker.prototype.previousSibling, "previousSibling");
markNative(TreeWalker.prototype.nextSibling, "nextSibling");
markNative(TreeWalker.prototype.nextNode, "nextNode");
markNative(TreeWalker.prototype.previousNode, "previousNode");

const _niState = new WeakMap();
const _activeNodeIterators = [];

function _niIsSameNode(a, b) {
  if (a === b) return true;
  return !!(a && b && a._nid !== undefined && b._nid !== undefined && a._nid === b._nid && a.ownerDocument === b.ownerDocument);
}

function _niIsInclusiveAncestor(ancestor, node) {
  if (!ancestor || !node) return false;
  if (_niIsSameNode(ancestor, node)) return true;
  return typeof ancestor.contains === "function" && ancestor.contains(node);
}

global.__capsurf_onNodeRemovedForIterators = function (parent, removedNode, prevSibling, nextSibling) {
  for (let i = 0; i < _activeNodeIterators.length; i++) {
    const ni = _activeNodeIterators[i];
    const st = _niState.get(ni);
    if (!st) continue;
    if (!_niIsInclusiveAncestor(removedNode, st.referenceNode) || _niIsInclusiveAncestor(removedNode, st.root)) {
      continue;
    }
    if (st.pointerBeforeReferenceNode) {
      let next = nextSibling || null;
      if (!next) {
        let cur = parent;
        while (cur && !_niIsSameNode(cur, st.root)) {
          if (cur.nextSibling) {
            next = cur.nextSibling;
            break;
          }
          cur = cur.parentNode || cur.parentElement;
        }
      }
      if (next) {
        st.referenceNode = next;
        st.walker.currentNode = next;
        continue;
      }
    }
    let prev = prevSibling || null;
    if (prev) {
      while (prev.lastChild) {
        prev = prev.lastChild;
      }
    } else {
      prev = parent;
    }
    st.referenceNode = prev;
    st.pointerBeforeReferenceNode = false;
    st.walker.currentNode = prev;
  }
};

function NodeIterator(root, whatToShow, filter) {
  if (!root) throw new TypeError("Root node required");
  const wts = whatToShow !== undefined ? Number(whatToShow) : SHOW_ALL;
  const flt = filter || null;
  _niState.set(this, {
    root: root,
    whatToShow: wts,
    filter: flt,
    filterRealm: _getFilterRealm(flt),
    referenceNode: root,
    pointerBeforeReferenceNode: true,
    firstCall: true,
    walker: new TreeWalker(root, wts, flt),
    active: false,
  });
  _activeNodeIterators.push(this);
}

["root", "whatToShow", "filter", "referenceNode", "pointerBeforeReferenceNode"].forEach(function (prop) {
  Object.defineProperty(NodeIterator.prototype, prop, {
    get: function () {
      const st = _niState.get(this);
      if (!st) throw new TypeError("Illegal invocation");
      return st[prop];
    },
    configurable: true,
    enumerable: true,
  });
});

function _niNextInTree(root, node) {
  if (node.firstChild) return node.firstChild;
  let cur = node;
  while (cur && cur !== root) {
    if (cur.nextSibling) return cur.nextSibling;
    cur = cur.parentNode || cur.parentElement;
  }
  return null;
}

function _niPrevInTree(root, node) {
  if (node === root) return null;
  if (node.previousSibling) {
    let cur = node.previousSibling;
    while (cur.lastChild) cur = cur.lastChild;
    return cur;
  }
  return node.parentNode || node.parentElement || null;
}

NodeIterator.prototype.nextNode = function () {
  const st = _niState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.referenceNode;
  let beforeNode = st.pointerBeforeReferenceNode;
  while (true) {
    if (!beforeNode) {
      node = _niNextInTree(st.root, node);
      if (!node) return null;
    } else {
      beforeNode = false;
    }
    if (filterNode(node, st.whatToShow, st.filter, st) === FILTER_ACCEPT) {
      st.referenceNode = node;
      st.pointerBeforeReferenceNode = false;
      return node;
    }
  }
};

NodeIterator.prototype.previousNode = function () {
  const st = _niState.get(this);
  if (!st) throw new TypeError("Illegal invocation");
  let node = st.referenceNode;
  let beforeNode = st.pointerBeforeReferenceNode;
  while (true) {
    if (beforeNode) {
      node = _niPrevInTree(st.root, node);
      if (!node) return null;
    } else {
      beforeNode = true;
    }
    if (filterNode(node, st.whatToShow, st.filter, st) === FILTER_ACCEPT) {
      st.referenceNode = node;
      st.pointerBeforeReferenceNode = true;
      return node;
    }
  }
};

NodeIterator.prototype.detach = function () {};

markNative(NodeIterator, "NodeIterator");
Object.defineProperty(NodeIterator.prototype, Symbol.toStringTag, {
  value: "NodeIterator",
  configurable: true,
});
markNative(NodeIterator.prototype.nextNode, "nextNode");
markNative(NodeIterator.prototype.previousNode, "previousNode");
markNative(NodeIterator.prototype.detach, "detach");
