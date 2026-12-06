// src/js/runtime.js
// CapSurf High-Performance Native Web API Runtime
// Auto-bundled from src/js/shim/ (25 modules) - DO NOT EDIT BY HAND

(function (global) {
  "use strict";

  // =============================================================
  // Module: constants.js
  // =============================================================
  // src/js/shim/constants.js
  // Shared DOM node, namespace, viewport, and traversal constants.
  // Aligned with vendor/kitesurf/packages/dom-shim/src/constants.ts

  const ELEMENT_NODE = 1;
  const ATTRIBUTE_NODE = 2;
  const TEXT_NODE = 3;
  const CDATA_SECTION_NODE = 4;
  const ENTITY_REFERENCE_NODE = 5;
  const ENTITY_NODE = 6;
  const PROCESSING_INSTRUCTION_NODE = 7;
  const COMMENT_NODE = 8;
  const DOCUMENT_NODE = 9;
  const DOCUMENT_TYPE_NODE = 10;
  const DOCUMENT_FRAGMENT_NODE = 11;
  const NOTATION_NODE = 12;

  const DOCUMENT_POSITION_DISCONNECTED = 0x01;
  const DOCUMENT_POSITION_PRECEDING = 0x02;
  const DOCUMENT_POSITION_FOLLOWING = 0x04;
  const DOCUMENT_POSITION_CONTAINS = 0x08;
  const DOCUMENT_POSITION_CONTAINED_BY = 0x10;
  const DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC = 0x20;

  const HTML_NS = "http://www.w3.org/1999/xhtml";
  const SVG_NS = "http://www.w3.org/2000/svg";
  const MATHML_NS = "http://www.w3.org/1998/Math/MathML";
  const XML_NS = "http://www.w3.org/XML/1998/namespace";
  const XMLNS_NS = "http://www.w3.org/2000/xmlns/";

  const SHOW_ALL = 0xFFFFFFFF;
  const SHOW_ELEMENT = 0x1;
  const SHOW_ATTRIBUTE = 0x2;
  const SHOW_TEXT = 0x4;
  const SHOW_CDATA_SECTION = 0x8;
  const SHOW_ENTITY_REFERENCE = 0x10;
  const SHOW_ENTITY = 0x20;
  const SHOW_PROCESSING_INSTRUCTION = 0x40;
  const SHOW_COMMENT = 0x80;
  const SHOW_DOCUMENT = 0x100;
  const SHOW_DOCUMENT_TYPE = 0x200;
  const SHOW_DOCUMENT_FRAGMENT = 0x400;
  const SHOW_NOTATION = 0x800;

  const FILTER_ACCEPT = 1;
  const FILTER_REJECT = 2;
  const FILTER_SKIP = 3;

  // Helper: Masquerade engine/shim functions to stringify as `function <name>() { [native code] }`
  const _nativeFunctionNames = new WeakMap();
  const _origFunctionToString = Function.prototype.toString;
  const _patchedFunctionToString = function toString() {
    if (typeof this !== "function") {
      return _origFunctionToString.call(this);
    }
    const registeredName = _nativeFunctionNames.get(this);
    if (registeredName !== undefined) {
      return "function " + registeredName + "() { [native code] }";
    }
    const raw = _origFunctionToString.call(this);
    if (raw.indexOf("[native code]") !== -1) {
      const m = /^function\s*([^\(]*)\(\)\s*\{\s*\[native code\]\s*\}$/.exec(raw);
      if (m) {
        const nm = m[1].trim();
        return nm ? ("function " + nm + "() { [native code] }") : "function () { [native code] }";
      }
    }
    return raw;
  };
  _nativeFunctionNames.set(_patchedFunctionToString, "toString");
  try {
    Object.defineProperty(_patchedFunctionToString, "name", { value: "toString", configurable: true });
    Object.defineProperty(Function.prototype, "toString", {
      value: _patchedFunctionToString,
      writable: true,
      enumerable: false,
      configurable: true,
    });
  } catch (e) {}

  function markNative(fn, name) {
    if (typeof fn !== "function") return fn;
    try {
      const finalName = typeof name === "string" ? name : (fn.name || "");
      if (typeof name === "string" && name.length > 0) {
        Object.defineProperty(fn, "name", { value: name, configurable: true });
      }
      _nativeFunctionNames.set(fn, finalName);
    } catch (e) {}
    return fn;
  }

  // Global render configuration (toggleable at runtime)
  if (typeof globalThis.__CAP_RENDER_CONFIG === "undefined") {
    globalThis.__CAP_RENDER_CONFIG = {
      canvasRecording: false, // Default false: high-speed headless Agent mode; true: cloud visual vector recording
      animations: false,      // Default false: static headless mode; true: full WAAPI animation tick & timeline
    };
  }

  // DOMException is natively registered in CP (src/js/impl/core_events_impl.cp)
  if (typeof DOMException !== "undefined" && DOMException.prototype && typeof Symbol !== "undefined" && Symbol.toStringTag) {
    Object.defineProperty(DOMException.prototype, Symbol.toStringTag, {
      value: "DOMException",
      writable: false,
      enumerable: false,
      configurable: true,
    });
  }

  // Global kitesurf & capsurf internals stubs
  (function () {
    const ksSym = Symbol.for("kitesurf.internals");
    const csSym = Symbol.for("capsurf.internals");
    const rec = (typeof globalThis !== "undefined" && globalThis[ksSym]) || {
      canvasPushMs: 0,
      demandFontOutlines: function () {},
      fontsInflightCount: function () { return 0; },
      fontsReady: function () { return Promise.resolve(); },
    };
    let _clockFloorMs = (typeof rec.clockFloorMs === "number" && Number.isFinite(rec.clockFloorMs))
      ? rec.clockFloorMs
      : Date.now();
    if (!Object.getOwnPropertyDescriptor(rec, "clockFloorMs")) {
      Object.defineProperty(rec, "clockFloorMs", {
        get: function () {
          const now = Date.now();
          if (now > _clockFloorMs) _clockFloorMs = now;
          return _clockFloorMs;
        },
        set: function (v) {
          if (typeof v === "number" && Number.isFinite(v) && v > _clockFloorMs) {
            _clockFloorMs = v;
          }
        },
        enumerable: true,
        configurable: true,
      });
    }
    if (typeof globalThis !== "undefined") {
      if (!globalThis[ksSym]) {
        globalThis[ksSym] = rec;
      } else {
        if (globalThis[ksSym].canvasPushMs === undefined) globalThis[ksSym].canvasPushMs = 0;
        if (typeof globalThis[ksSym].fontsInflightCount !== "function") globalThis[ksSym].fontsInflightCount = function () { return 0; };
        if (typeof globalThis[ksSym].fontsReady !== "function") globalThis[ksSym].fontsReady = function () { return Promise.resolve(); };
        if (typeof globalThis[ksSym].demandFontOutlines !== "function") globalThis[ksSym].demandFontOutlines = function () {};
      }
      if (!globalThis[csSym]) globalThis[csSym] = globalThis[ksSym];
    }
    if (typeof window !== "undefined") {
      if (!window[ksSym]) {
        window[ksSym] = rec;
      } else {
        if (window[ksSym].canvasPushMs === undefined) window[ksSym].canvasPushMs = 0;
        if (typeof window[ksSym].fontsInflightCount !== "function") window[ksSym].fontsInflightCount = function () { return 0; };
        if (typeof window[ksSym].fontsReady !== "function") window[ksSym].fontsReady = function () { return Promise.resolve(); };
        if (typeof window[ksSym].demandFontOutlines !== "function") window[ksSym].demandFontOutlines = function () {};
      }
      if (!window[csSym]) window[csSym] = window[ksSym];
    }
  })();

  // V8-compatible Error.prototype.stack: lead with "Name: message" (or "Name" when message is empty)
  (function () {
    if (typeof Error === "undefined" || !Error.prototype) return;
    const desc = Object.getOwnPropertyDescriptor(Error.prototype, "stack");
    if (!desc || typeof desc.get !== "function" || !desc.configurable) return;
    const origGet = desc.get;
    const origSet = desc.set;
    Object.defineProperty(Error.prototype, "stack", {
      configurable: true,
      enumerable: Boolean(desc.enumerable),
      get: function () {
        const raw = origGet.call(this);
        if (typeof raw !== "string") return raw;
        let header;
        try {
          const name = this.name === undefined ? "Error" : String(this.name);
          const msg = this.message === undefined ? "" : String(this.message);
          header = name === "" ? msg : (msg === "" ? name : name + ": " + msg);
        } catch (_) {
          header = "Error";
        }
        if (!header) return raw;
        if (raw === header || raw.startsWith(header + "\n")) return raw;
        return raw ? header + "\n" + raw : header;
      },
      set: origSet,
    });
  })();

  // =============================================================
  // Module: util/strings.js
  // =============================================================
  // src/js/shim/util/strings.js — thin bridge to CP native window_page_ops_impl.cp

  function escapeHtml(str) { return globalThis.__capsurf_escapeHtml(str); }
  function unescapeHtml(str) { return globalThis.__capsurf_unescapeHtml(str); }
  function normalizeAttributeName(name) { return globalThis.__capsurf_normalizeAttributeName(name); }
  function errorMessage(err) { return normalizeErrorMessage(err instanceof Error ? err.message : String(err)); }
  function normalizeErrorMessage(s) { return globalThis.__capsurf_normalizeErrorMessage(s); }
  if (typeof globalThis.__capsurf_install_error_tostr === "function") globalThis.__capsurf_install_error_tostr();

  // =============================================================
  // Module: util/validation.js
  // =============================================================
  // src/js/shim/util/validation.js — thin bridge to CP native window_page_ops_impl.cp

  function isXmlName(name) { return globalThis.__capsurf_isXmlName(name); }
  function validateName(name) { return globalThis.__capsurf_validateName(name); }
  function validateAttributeName(name) { return globalThis.__capsurf_validateAttributeName(name); }

  // =============================================================
  // Module: events/event.js
  // =============================================================
  // Replaced by src/js/impl/events_core_impl.cp & src/js/impl/events_sub_impl.cp & src/js/impl/ui_events_impl.cp

  // =============================================================
  // Module: events/dispatch.js
  // =============================================================
  // Replaced by src/js/impl/events_core_impl.cp

  // =============================================================
  // Module: mutations/observer.js
  // =============================================================
  // src/js/shim/mutations/observer.js (MutationObserver & MutationRecord sunk to src/js/impl/node_core_impl.cp)
  const notifyMutation = global.__capsurf_notifyMutation;
  const suppressChildListMutations = global.__capsurf_suppressChildListMutations;

  // =============================================================
  // Module: collections.js
  // =============================================================
  // src/js/shim/collections.js — thin bridge to CP native collections_node_impl.cp & window_page_ops_impl.cp
  const makeHtmlCollection = global.__capsurf_makeHtmlCollection;
  const makeHtmlOptionsCollection = global.__capsurf_makeHtmlOptionsCollection;
  const makeHtmlAllCollection = global.__capsurf_makeHtmlAllCollection;
  const makeLiveNodeList = global.__capsurf_makeLiveNodeList;
  function getSelectOptionsCollection(select) { return globalThis.__capsurf_getSelectOptionsCollection(select); }
  function getElementChildren(parent) { return globalThis.__capsurf_getElementChildren(parent); }
  function getElementChildrenCollection(element) { return globalThis.__capsurf_getElementChildrenCollection(element); }

  // =============================================================
  // Module: cssom.js
  // =============================================================
  // src/js/shim/cssom.js -> sunk to CP (cssom_props_impl.cp, cssom_shorthand_tok_impl.cp, cssom_rules_impl.cp, cssom_computed_impl.cp)
  (function (global) {
    "use strict";
    const _inlineStyleLookup = new WeakMap();
    global.__capsurf_inlineStyleLookup = _inlineStyleLookup;
    if (typeof global.__capsurf_install_stylesheet_lists === "function") global.__capsurf_install_stylesheet_lists();
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_installGetComputedStyle === "function") {
      globalThis.__capsurf_installGetComputedStyle(global);
      globalThis.__capsurf_installGetComputedStyle(globalThis);
      if (typeof window !== "undefined") globalThis.__capsurf_installGetComputedStyle(window);
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_install_cssom_typed_tail === "function") globalThis.__capsurf_install_cssom_typed_tail();
  })(typeof window !== "undefined" ? window : globalThis);

  // =============================================================
  // Module: node-base.js
  // =============================================================
  // src/js/shim/node-base.js -> 100% sunk to native CP (src/js/impl/node_dom_core_impl.cp + src/js/impl/node_core_impl.cp)

  // =============================================================
  // Module: selector.js
  // =============================================================
  // src/js/shim/selector.js (selector parser & matcher sunk to src/js/impl/selector_impl.cp & window_page_ops_impl.cp)
  if (typeof globalThis.__capsurf_install_docfrag_selectors === "function") globalThis.__capsurf_install_docfrag_selectors();
  if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
    DocumentFragment.prototype.querySelector = wrapQuerySelector(function (sel) {
      const self = this;
      const found = findInSubtree(this, function (el) { return matchesElementSelector(el, sel, self); }, true);
      return found ? (typeof upgradeElement === "function" ? upgradeElement(found) : found) : null;
    });
    markNative(DocumentFragment.prototype.querySelector, "querySelector");
    DocumentFragment.prototype.querySelectorAll = wrapQuerySelectorAll(function (sel) {
      const self = this;
      return findInSubtree(this, function (el) { return matchesElementSelector(el, sel, self); }, false) || [];
    });
    markNative(DocumentFragment.prototype.querySelectorAll, "querySelectorAll");
  }

  // =============================================================
  // Module: element/element.js
  // =============================================================
  // src/js/shim/element/element.js — thin bridge to CP native src/js/impl/element_ext_impl.cp

  function installElementExtensions(proto) {
    if (typeof globalThis.__capsurf_register_element_ext === "function") globalThis.__capsurf_register_element_ext(proto);
  }

  // =============================================================
  // Module: element/html-element.js
  // =============================================================
  // src/js/shim/element/html-element.js — migrated to CP native src/js/impl/html_element_impl.cp

  function installHtmlElementExtensions(proto) {}

  // =============================================================
  // Module: element/html-classes.js
  // =============================================================
  // src/js/shim/element/html-classes.js — thin bridge to CP native html_innertext_slot_impl, html_image_iframe_impl, html_media_track_impl

  function installHtmlClasses(global) {
    if (typeof global.__capsurf_register_html_innertext_slot === "function") global.__capsurf_register_html_innertext_slot();
    if (typeof global.__capsurf_register_html_image_iframe === "function") global.__capsurf_register_html_image_iframe();
    if (typeof global.__capsurf_register_html_media_track === "function") global.__capsurf_register_html_media_track();
  }

  // =============================================================
  // Module: element/dialog.js
  // =============================================================
  // Replaced by src/js/impl/html_element_impl.cp

  // =============================================================
  // Module: element/forms/validity.js
  // =============================================================
  // src/js/shim/element/forms/validity.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/selection.js
  // =============================================================
  // src/js/shim/element/forms/selection.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/input.js
  // =============================================================
  // src/js/shim/element/forms/input.js
  // Aligned with vendor/kitesurf/packages/dom-shim/src/element/forms/input.ts

  const VALID_INPUT_TYPES = new Set([
    "button",
    "checkbox",
    "color",
    "date",
    "datetime-local",
    "email",
    "file",
    "hidden",
    "image",
    "month",
    "number",
    "password",
    "radio",
    "range",
    "reset",
    "search",
    "submit",
    "tel",
    "text",
    "time",
    "url",
    "week",
  ]);

  function normalizeInputType(raw) {
    if (!raw) return "text";
    const lower = String(raw).toLowerCase().trim();
    return VALID_INPUT_TYPES.has(lower) ? lower : "text";
  }

  function inputValueMode(type) {
    if (type === "checkbox" || type === "radio") return "default/on";
    if (type === "file") return "filename";
    if (
      type === "hidden" ||
      type === "submit" ||
      type === "reset" ||
      type === "image" ||
      type === "button"
    ) {
      return "default";
    }
    return "value";
  }

  function sanitizeForInput(el, raw) {
    const t = normalizeInputType(el.getAttribute ? el.getAttribute("type") : "");
    return sanitizeInputValue(t, raw, {
      multiple: el.hasAttribute ? el.hasAttribute("multiple") : false,
      minAttr: el.getAttribute ? el.getAttribute("min") : null,
      maxAttr: el.getAttribute ? el.getAttribute("max") : null,
      stepAttr: el.getAttribute ? el.getAttribute("step") : null,
    });
  }

  function findAssociatedForm(element) {
    if (!element) return null;
    const hasFormAttr = typeof element.hasAttribute === "function" && element.hasAttribute("form");
    const formAttr = (typeof element.getAttribute === "function") ? element.getAttribute("form") : null;
    if (hasFormAttr) {
      if (!formAttr || !element.isConnected) return null;
      const root = typeof element.getRootNode === "function" ? element.getRootNode() : null;
      if (root && typeof root.getElementById === "function") {
        const f = root.getElementById(formAttr);
        if (f && (f.tagName || "").toLowerCase() === "form") return f;
        return null;
      }
      // Walk root tree for detached documents/subtrees
      let walkRoot = root || element;
      while (!root && walkRoot.parentNode) walkRoot = walkRoot.parentNode;
      let found = null;
      function walkFind(n) {
        if (!n || found) return;
        if (n.nodeType === 1 && (n.tagName || "").toLowerCase() === "form") {
          const nid = typeof n.getAttribute === "function" ? n.getAttribute("id") : null;
          if (nid === formAttr) {
            found = n;
            return;
          }
        }
        let c = n.firstChild;
        while (c && !found) {
          walkFind(c);
          c = c.nextSibling;
        }
      }
      walkFind(walkRoot);
      return found || null;
    }
    let curr = element.parentElement || element.parentNode;
    while (curr) {
      if ((curr.tagName || "").toLowerCase() === "form") return curr;
      curr = curr.parentElement || curr.parentNode;
    }
    return null;
  }

  function installInputElement(global) {
    if (typeof global.__capsurf_register_html_input === "function") global.__capsurf_register_html_input();
  }

  // =============================================================
  // Module: element/forms/textarea.js
  // =============================================================
  // src/js/shim/element/forms/textarea.js — thin bridge to CP native html_forms_core_impl.cp

  function installTextAreaElement(global) {
    if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
  }

  // =============================================================
  // Module: element/forms/select.js
  // =============================================================
  // src/js/shim/element/forms/select.js — thin bridge to CP native html_forms_core_impl.cp

  function installSelectElement(global) {
    if (typeof global.__capsurf_register_html_forms_core === "function") global.__capsurf_register_html_forms_core();
  }

  // =============================================================
  // Module: element/forms/button.js
  // =============================================================
  // src/js/shim/element/forms/button.js — migrated to CP native src/js/impl/html_forms_extra_impl.cp

  // =============================================================
  // Module: element/forms/form.js
  // =============================================================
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

  // =============================================================
  // Module: element/forms/fieldset.js
  // =============================================================
  // src/js/shim/element/forms/fieldset.js — thin bridge to CP native html_forms_aux_impl.cp

  function installFieldSetElement(global) {
    if (typeof global.__capsurf_register_forms_aux === "function") global.__capsurf_register_forms_aux();
  }

  // =============================================================
  // Module: element/forms/label.js
  // =============================================================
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

  // =============================================================
  // Module: streams.js
  // =============================================================
  // Replaced by src/js/impl/streams_core_impl.cp & src/js/impl/encoding_impl.cp

  // =============================================================
  // Module: file.js
  // =============================================================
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

  // =============================================================
  // Module: form-data.js
  // =============================================================
  // Replaced by src/js/impl/formdata_filereader_impl.cp

  // =============================================================
  // Module: traversal.js
  // =============================================================
  // src/js/shim/traversal.js
  // NodeFilter, TreeWalker, NodeIterator -> native CP (src/js/impl/traversal_impl.cp)

  // =============================================================
  // Module: range.js
  // =============================================================
  // src/js/shim/range.js
  // AbstractRange, StaticRange, Range -> native CP (src/js/impl/range_impl.cp)
  // Selection -> native CP (src/js/impl/selection_impl.cp)

  // =============================================================
  // Module: parser.js
  // =============================================================
  // src/js/shim/parser.js — sunk to src/js/impl/html_shim_parser_impl.cp & src/js/impl/dom_parser_impl.cp

  // =============================================================
  // Module: xpath.js
  // =============================================================
  // Replaced by src/js/impl/xpath_impl.cp

  // =============================================================
  // Module: canvas2d.js
  // =============================================================
  // src/js/shim/canvas2d.js — completely sunk to src/js/impl/canvas2d_impl.cp

  // =============================================================
  // Module: animations.js
  // =============================================================
  // Replaced by src/js/impl/animations_impl.cp & src/js/impl/animations_css_impl.cp

  // =============================================================
  // Module: window.js
  // =============================================================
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

  // =============================================================
  // Module: fonts.js
  // =============================================================
  // src/js/shim/fonts.js — sunk to src/js/impl/fonts_impl.cp
  if (typeof global.__capsurf_fonts_init === "function") global.__capsurf_fonts_init();

  // =============================================================
  // Module: element/custom-element.js
  // =============================================================
  // Replaced by src/js/impl/html_element_impl.cp

  // =============================================================
  // Module: index.js
  // =============================================================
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

})(typeof window !== "undefined" ? window : globalThis);
