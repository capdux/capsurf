// src/js/shim/util/validation.js — thin bridge to CP native window_page_ops_impl.cp

function isXmlName(name) { return globalThis.__capsurf_isXmlName(name); }
function validateName(name) { return globalThis.__capsurf_validateName(name); }
function validateAttributeName(name) { return globalThis.__capsurf_validateAttributeName(name); }
