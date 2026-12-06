// src/js/shim/element/forms/fieldset.js — thin bridge to CP native html_forms_aux_impl.cp

function installFieldSetElement(global) {
  if (typeof global.__capsurf_register_forms_aux === "function") global.__capsurf_register_forms_aux();
}
