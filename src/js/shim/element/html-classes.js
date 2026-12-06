// src/js/shim/element/html-classes.js — thin bridge to CP native html_innertext_slot_impl, html_image_iframe_impl, html_media_track_impl

function installHtmlClasses(global) {
  if (typeof global.__capsurf_register_html_innertext_slot === "function") global.__capsurf_register_html_innertext_slot();
  if (typeof global.__capsurf_register_html_image_iframe === "function") global.__capsurf_register_html_image_iframe();
  if (typeof global.__capsurf_register_html_media_track === "function") global.__capsurf_register_html_media_track();
}
