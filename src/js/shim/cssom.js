// src/js/shim/cssom.js -> sunk to CP (cssom_props_impl.cp, cssom_shorthand_tok_impl.cp, cssom_rules_impl.cp, cssom_computed_impl.cp)
(function (global) {
  "use strict";
  const _inlineStyleLookup = new WeakMap();
  global.__capsurf_inlineStyleLookup = _inlineStyleLookup;
  if (typeof global.__capsurf_install_stylesheet_lists === "function") global.__capsurf_install_stylesheet_lists();
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_installGetComputedStyle === "function") {
    globalThis.__capsurf_installGetComputedStyle(global);
    globalThis.__capsurf_installGetComputedStyle(globalThis);
    if (typeof window !== "undefined") globalThis.__capsurf_installGetComputedStyle(window);
  }
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_install_cssom_typed_tail === "function") globalThis.__capsurf_install_cssom_typed_tail();
})(typeof window !== "undefined" ? window : globalThis);
