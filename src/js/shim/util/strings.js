// src/js/shim/util/strings.js — thin bridge to CP native window_page_ops_impl.cp

function escapeHtml(str) { return globalThis.__capsurf_escapeHtml(str); }
function unescapeHtml(str) { return globalThis.__capsurf_unescapeHtml(str); }
function normalizeAttributeName(name) { return globalThis.__capsurf_normalizeAttributeName(name); }
function errorMessage(err) { return normalizeErrorMessage(err instanceof Error ? err.message : String(err)); }
function normalizeErrorMessage(s) { return globalThis.__capsurf_normalizeErrorMessage(s); }
if (typeof globalThis.__capsurf_install_error_tostr === "function") globalThis.__capsurf_install_error_tostr();
