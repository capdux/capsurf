// src/js/shim/element/element.js — thin bridge to CP native src/js/impl/element_ext_impl.cp

function installElementExtensions(proto) {
  if (typeof globalThis.__capsurf_register_element_ext === "function") globalThis.__capsurf_register_element_ext(proto);
}
