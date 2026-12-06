// src/js/shim/window.js -> sunk to CP (window_core_env_impl.cp, window_css_*, window_lifecycle_doc_impl.cp, window_kbd_focus_impl.cp, window_hit_pointer_impl.cp, window_tail_globals_impl.cp)
function installWindow(global) {
  if (typeof global.__capsurf_install_window_core_env === "function") global.__capsurf_install_window_core_env();
  if (typeof global.__capsurf_install_css_typed_om === "function") global.__capsurf_install_css_typed_om();
  if (typeof global.__capsurf_install_window_lifecycle_doc === "function") global.__capsurf_install_window_lifecycle_doc();

  const _checkGlobalThis = global.__capsurf_checkGlobalThis;
  // 11. Unforgeable window properties (WHATWG Window IDL: [LegacyUnforgeable, Readonly])
  if (global.document) {
    try {
      const docRef = global.document;
      const dDesc = Object.getOwnPropertyDescriptor(global, "document");
      if (!dDesc || dDesc.configurable) {
        Object.defineProperty(global, "document", {
          get: function () {
            if (typeof _checkGlobalThis === "function") _checkGlobalThis(this);
            if (typeof global.__capsurf_active_window_stack !== "undefined" && global.__capsurf_active_window_stack.length > 0) {
              const aw = global.__capsurf_active_window_stack[global.__capsurf_active_window_stack.length - 1];
              if (aw && aw !== global && aw.document) return aw.document;
            }
            return docRef;
          },
          configurable: false,
          enumerable: true,
        });
      }
    } catch (e) {}
  }
  try {
    const wDesc = Object.getOwnPropertyDescriptor(global, "window");
    if (!wDesc || wDesc.configurable) {
      Object.defineProperty(global, "window", {
        get: function () { if (typeof _checkGlobalThis === "function") _checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}
  try {
    const tDesc = Object.getOwnPropertyDescriptor(global, "top");
    if (!tDesc || tDesc.configurable) {
      Object.defineProperty(global, "top", {
        get: function () { if (typeof _checkGlobalThis === "function") _checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}

  if (typeof global.__capsurf_install_window_misc_tail === "function") global.__capsurf_install_window_misc_tail();
  if (typeof global.__capsurf_install_window_kbd_focus === "function") global.__capsurf_install_window_kbd_focus();
  if (typeof global.__capsurf_install_window_hit_pointer === "function") global.__capsurf_install_window_hit_pointer();
  if (typeof global.__capsurf_install_window_tail_globals === "function") global.__capsurf_install_window_tail_globals();
}
