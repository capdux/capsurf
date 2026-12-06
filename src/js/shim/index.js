// src/js/shim/index.js -> sunk to CP (index_boot_impl.cp + index_doc_ext_impl.cp)
function installShim(global) {
  if (typeof global.__capsurf_install_index_boot === "function") global.__capsurf_install_index_boot(global);
  if (typeof installElementExtensions === "function" && typeof Element !== "undefined" && Element.prototype) installElementExtensions(Element.prototype);
  if (typeof installHtmlClasses === "function") installHtmlClasses(global);
  if (typeof installInputElement === "function") installInputElement(global);
  if (typeof installTextAreaElement === "function") installTextAreaElement(global);
  if (typeof installSelectElement === "function") installSelectElement(global);
  if (typeof installButtonElement === "function") installButtonElement(global);
  if (typeof installFormElement === "function") installFormElement(global);
  if (typeof installFieldSetElement === "function") installFieldSetElement(global);
  if (typeof installLabelElement === "function") installLabelElement(global);
  if (typeof installWindow === "function") installWindow(global);
  if (typeof global.__capsurf_install_index_doc_ext === "function") global.__capsurf_install_index_doc_ext();
}
installShim(typeof window !== "undefined" ? window : globalThis);
