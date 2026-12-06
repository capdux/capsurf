// src/js/shim/file.js — FileList/DataTransfer* sunk to src/js/impl/blob_file_impl.cp
function stringToUtf8(str) {
  return typeof globalThis.__capsurf_utf8_encode === "function" ? globalThis.__capsurf_utf8_encode(String(str)) : new Uint8Array(0);
}
function utf8ToString(bytes) {
  return typeof globalThis.__capsurf_utf8_decode === "function" ? globalThis.__capsurf_utf8_decode(bytes) : "";
}
function createFileList(initialFiles) {
  return typeof globalThis.__capsurf_createFileList === "function" ? globalThis.__capsurf_createFileList(initialFiles) : [];
}
