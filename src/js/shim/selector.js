// src/js/shim/selector.js (selector parser & matcher sunk to src/js/impl/selector_impl.cp & window_page_ops_impl.cp)
if (typeof globalThis.__capsurf_install_docfrag_selectors === "function") globalThis.__capsurf_install_docfrag_selectors();
if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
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
