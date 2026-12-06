// src/js/shim/element/forms/form.js — thin bridge to CP native html_forms_core_impl.cp

function collectFormControls(form) {
  return typeof globalThis.__capsurf_collectFormControls === "function" ? globalThis.__capsurf_collectFormControls(form) : [];
}

function submitForm(form, submitter) {
  if (typeof globalThis.__capsurf_submitForm === "function") return globalThis.__capsurf_submitForm(form, submitter);
}

function installFormElement(global) {
  if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
}
