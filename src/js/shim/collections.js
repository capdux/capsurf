// src/js/shim/collections.js (HTMLCollection, HTMLFormControlsCollection, RadioNodeList,
// HTMLOptionsCollection, HTMLAllCollection, NodeList sunk to src/js/impl/collections_node_impl.cp)
const makeHtmlCollection = global.__capsurf_makeHtmlCollection;
const makeHtmlOptionsCollection = global.__capsurf_makeHtmlOptionsCollection;
const makeHtmlAllCollection = global.__capsurf_makeHtmlAllCollection;
const makeLiveNodeList = global.__capsurf_makeLiveNodeList;

const selectOptionsCache = new WeakMap();
function getSelectOptionsCollection(select) {
  if (!select || typeof select !== "object") return null;
  let coll = selectOptionsCache.get(select);
  if (!coll) {
    coll = makeHtmlOptionsCollection(select);
    selectOptionsCache.set(select, coll);
  }
  return coll;
}

const elementChildrenCache = new WeakMap();
function getElementChildren(parent) {
  const kids = [];
  const up = typeof upgradeElement === "function" ? upgradeElement : (typeof globalThis !== "undefined" && globalThis.upgradeElement);
  if (parent && parent.nodeType === 9) {
    const de = parent.documentElement;
    if (de && de.nodeType === 1) {
      if (up) up(de);
      kids.push(de);
    }
    return kids;
  }
  if (parent && parent.firstChild !== undefined) {
    let child = parent.firstChild;
    while (child) {
      if (child.nodeType === 1) {
        if (up) up(child);
        kids.push(child);
      }
      child = child.nextSibling;
    }
    return kids;
  }
  if (parent && parent._children) {
    for (let i = 0; i < parent._children.length; i++) {
      const c = parent._children[i];
      if (c && c.nodeType === 1) {
        if (up) up(c);
        kids.push(c);
      }
    }
  }
  return kids;
}
function getElementChildrenCollection(element) {
  if (!element || typeof element !== "object") return null;
  let coll = elementChildrenCache.get(element);
  if (!coll) {
    coll = makeHtmlCollection(function () { return getElementChildren(element); });
    elementChildrenCache.set(element, coll);
  }
  return coll;
}
