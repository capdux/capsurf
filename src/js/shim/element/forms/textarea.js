// src/js/shim/element/forms/textarea.js — thin bridge to CP native html_forms_core_impl.cp

function installTextAreaElement(global) {
  if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
}
