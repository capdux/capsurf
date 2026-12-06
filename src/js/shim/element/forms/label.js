// src/js/shim/element/forms/label.js — thin bridge to CP native html_forms_aux_impl.cp

function collectLabelsArray(control) {
  return typeof globalThis.__capsurf_collectLabelsArray === "function" ? globalThis.__capsurf_collectLabelsArray(control) : [];
}

function getLabelsForControl(control) {
  return typeof globalThis.__capsurf_getLabelsForControl === "function" ? globalThis.__capsurf_getLabelsForControl(control) : [];
}

function installLabelElement(global) {
  if (typeof global.__capsurf_register_forms_aux === "function") global.__capsurf_register_forms_aux();
}
