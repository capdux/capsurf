// src/js/shim/selector.js (selector parser & matcher sunk to src/js/impl/selector_impl.cp)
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
