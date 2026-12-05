// src/js/shim/events/dispatch.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/events/dispatch.ts

const nodeListenersMap = new WeakMap();
const hydratedHandlersMap = new WeakMap();
const eventHandlerSlotsMap = new WeakMap();
let _currentEvent = undefined;
let _errorReportingDepth = 0;

function getWindowEvent(win) {
  if (!win || win === global || (typeof window !== "undefined" && win === window) || (typeof globalThis !== "undefined" && win === globalThis)) {
    return _currentEvent;
  }
  try {
    return win.event;
  } catch (e) {
    return undefined;
  }
}

function setWindowEvent(win, ev) {
  if (!win || win === global || (typeof window !== "undefined" && win === window) || (typeof globalThis !== "undefined" && win === globalThis)) {
    _currentEvent = ev;
    return;
  }
  try {
    win.event = ev;
  } catch (e) {}
}

const callbackRealmMap = new WeakMap();

function setCallbackRealm(obj, realm) {
  if (obj && (typeof obj === "function" || typeof obj === "object") && realm) {
    try {
      callbackRealmMap.set(obj, realm);
    } catch (_) {}
  }
}

function getCallbackRealm(cb) {
  if (cb && (typeof cb === "function" || typeof cb === "object")) {
    const mapped = callbackRealmMap.get(cb);
    if (mapped) return mapped;
    try {
      if (cb.__capsurf_realm) return cb.__capsurf_realm;
    } catch (_) {}
  }
  return typeof window !== "undefined" ? window : global;
}

if (typeof global !== "undefined") {
  global.__capsurf_getWindowEvent = getWindowEvent;
  global.__capsurf_setWindowEvent = setWindowEvent;
  global.__capsurf_getCallbackRealm = getCallbackRealm;
  global.__capsurf_setCallbackRealm = setCallbackRealm;
}
if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_getWindowEvent = getWindowEvent;
  globalThis.__capsurf_setWindowEvent = setWindowEvent;
  globalThis.__capsurf_getCallbackRealm = getCallbackRealm;
  globalThis.__capsurf_setCallbackRealm = setCallbackRealm;
}

function _invokeEventHandlerFn(target, eventType, fn, event) {
  if (typeof fn !== "function") return;
  try {
    const ret = fn.call(target, event);
    if (eventType === "beforeunload") {
      if (typeof BeforeUnloadEvent === "function" && event instanceof BeforeUnloadEvent) {
        if (ret !== null && ret !== undefined) {
          if (event.returnValue === "") {
            try { event.returnValue = String(ret); } catch (_) {}
          }
          event.preventDefault();
        }
      }
    } else if (ret === false) {
      event.preventDefault();
    }
  } catch (e) {
    if (typeof reportError === "function") reportError(e);
    else if (typeof console !== "undefined" && console.error) console.error(e);
  }
}

function setEventHandlerSlot(target, eventType, fn) {
  if (!target || typeof target !== "object") return;
  const t = String(eventType).toLowerCase();
  let slots = eventHandlerSlotsMap.get(target);
  if (!slots) {
    if (fn === null || fn === undefined) return;
    slots = new Map();
    eventHandlerSlotsMap.set(target, slots);
  }
  const existing = slots.get(t);
  if (fn !== null && (typeof fn === "function" || typeof fn === "object")) {
    if (existing) {
      existing.fn = fn;
    } else {
      const slot = {
        fn: fn,
        wrapper: function (event) {
          if (event && typeof event === "object") event._handledByOnProp = true;
          _invokeEventHandlerFn(this, t, slot.fn, event);
        },
      };
      slots.set(t, slot);
      if (typeof target.addEventListener === "function") {
        target.addEventListener(t, slot.wrapper, false);
      }
    }
  } else if (existing) {
    slots.delete(t);
    if (typeof target.removeEventListener === "function") {
      target.removeEventListener(t, existing.wrapper, false);
    }
  }
}
global.__capsurf_setEventHandlerSlot = setEventHandlerSlot;

function _hydrateContentAttrHandler(target, eventType) {
  if (!target || typeof target !== "object") return;
  const t = String(eventType).toLowerCase();
  const propName = "on" + t;
  const slots = eventHandlerSlotsMap.get(target);
  if (slots && slots.has(t)) return;
  let hydrated = hydratedHandlersMap.get(target);
  if (!hydrated) {
    hydrated = Object.create(null);
    hydratedHandlersMap.set(target, hydrated);
  }
  if (hydrated[propName]) return;
  hydrated[propName] = true;
  if (
    typeof target.getAttribute === "function" &&
    propName !== "ontouchstart" && propName !== "ontouchmove" &&
    propName !== "ontouchend" && propName !== "ontouchcancel"
  ) {
    if (target.ownerDocument && target.ownerDocument.defaultView === null) return;
    const attrVal = target.getAttribute(propName);
    if (typeof attrVal === "string") {
      try {
        const fn = propName === "onerror"
          ? new Function("event", "source", "lineno", "colno", "error", attrVal)
          : new Function("event", attrVal);
        setEventHandlerSlot(target, t, fn);
      } catch (e) {
        if (typeof reportError === "function") reportError(e);
      }
    }
  }
}

global.__capsurf_markHtmlEventHandlerHydrated = function (target, propName) {
  if (!target || typeof target !== "object") return;
  let hydrated = hydratedHandlersMap.get(target);
  if (!hydrated) {
    hydrated = Object.create(null);
    hydratedHandlersMap.set(target, hydrated);
  }
  hydrated[String(propName).toLowerCase()] = true;
};

global.__capsurf_syncContentEventHandlerAttr = function (el, propName, attrVal) {
  if (!el || typeof el !== "object") return;
  const p = String(propName).toLowerCase();
  if (!p.startsWith("on") || p.length <= 2) return;
  if (p === "ontouchstart" || p === "ontouchmove" || p === "ontouchend" || p === "ontouchcancel") return;
  const t = p.slice(2);
  if (typeof global.__capsurf_clearHtmlEventHandlerCache === "function") {
    global.__capsurf_clearHtmlEventHandlerCache(el, p);
  }
  if (attrVal === null || attrVal === undefined) {
    setEventHandlerSlot(el, t, null);
    return;
  }
  try {
    const fn = p === "onerror"
      ? new Function("event", "source", "lineno", "colno", "error", String(attrVal))
      : new Function("event", String(attrVal));
    setEventHandlerSlot(el, t, fn);
  } catch (e) {
    setEventHandlerSlot(el, t, null);
    if (typeof reportError === "function") reportError(e);
  }
};

function getListeners(target) {
  if (!target || typeof target !== "object") return null;
  let map = nodeListenersMap.get(target);
  if (!map) {
    map = new Map();
    nodeListenersMap.set(target, map);
  }
  return map;
}

function EventTarget() {
  if (this && this.constructor && this.constructor.name === "CapSurfWebSocket") {
    const ws = this;
    const handlers = { onopen: null, onerror: null, onclose: null, onmessage: null };
    ["onopen", "onerror", "onclose", "onmessage"].forEach(function (prop) {
      Object.defineProperty(ws, prop, {
        configurable: true,
        enumerable: true,
        get: function () {
          const fn = handlers[prop];
          if (typeof fn !== "function") return fn;
          return function (ev) {
            if (ev && typeof ev === "object") {
              ev._handledByOnProp = true;
              if (prop === "onmessage" && ws.binaryType === "arraybuffer" && ev.data && ArrayBuffer.isView(ev.data)) {
                ev.data = ev.data.buffer.slice(ev.data.byteOffset, ev.data.byteOffset + ev.data.byteLength);
              }
            }
            return fn.call(this, ev);
          };
        },
        set: function (v) {
          handlers[prop] = typeof v === "function" ? v : null;
        },
      });
    });
  }
}

const PHASE_NONE = 0;
const PHASE_CAPTURING = 1;
const PHASE_AT_TARGET = 2;
const PHASE_BUBBLING = 3;

function _isValidEventTargetReceiver(t) {
  if (!t || typeof t !== "object") return false;
  if (t instanceof EventTarget) return true;
  if (t === global || (typeof window !== "undefined" && t === window) || (typeof globalThis !== "undefined" && t === globalThis)) return true;
  if (t.nodeType === 1 || t.nodeType === 9 || t.nodeType === 11 || t._isEventTarget) return true;
  if (typeof t.window === "object" && t.window === t) return true;
  return false;
}

function isAbortSignal(value) {
  if (!value || typeof value !== "object") return false;
  if (typeof AbortSignal === "function" && value instanceof AbortSignal) return true;
  return (
    typeof value.aborted === "boolean" &&
    typeof value.addEventListener === "function" &&
    typeof value.removeEventListener === "function"
  );
}

function extractListenerSignal(options) {
  if (options === null || options === undefined || typeof options !== "object") {
    return undefined;
  }
  if (!("signal" in options)) return undefined;
  const raw = options.signal;
  if (raw === undefined) return undefined;
  if (!isAbortSignal(raw)) {
    throw new TypeError(
      "Failed to execute 'addEventListener' on 'EventTarget': member signal is not of type AbortSignal."
    );
  }
  return raw;
}

EventTarget.prototype.addEventListener = function addEventListener(type, callback) {
  if (!_isValidEventTargetReceiver(this)) {
    throw new TypeError("Failed to execute 'addEventListener' on 'EventTarget': Illegal invocation");
  }
  const options = arguments[2];
  // Per WHATWG DOM spec, flatten options BEFORE checking if callback is null
  let capture = false;
  let once = false;
  let passive = undefined;
  if (options !== null && options !== undefined && typeof options === "object") {
    capture = Boolean(options.capture);
    once = Boolean(options.once);
    if (options.passive !== undefined) {
      passive = Boolean(options.passive);
    }
  } else {
    capture = Boolean(options);
  }
  const signal = extractListenerSignal(options);
  if (arguments.length < 2 || type === undefined || type === null || callback === null || callback === undefined) return;
  if (typeof callback !== "function" && typeof callback !== "object") return;
  if (signal && signal.aborted) return;
  const map = getListeners(this);
  if (!map) return;
  const t = String(type).toLowerCase();
  _hydrateContentAttrHandler(this, t);
  if (passive === undefined) {
    const isPassiveEvent = t === "touchstart" || t === "touchmove" || t === "wheel" || t === "mousewheel";
    const isPassiveTarget = this === global ||
      (typeof window !== "undefined" && this === window) ||
      (typeof document !== "undefined" && document && (this === document || this === document.documentElement || this === document.body));
    passive = Boolean(isPassiveEvent && isPassiveTarget);
  }
  let list = map.get(t);
  if (!list) {
    list = [];
    map.set(t, list);
  }
  for (let i = 0; i < list.length; i++) {
    if (list[i].callback === callback && list[i].capture === capture) {
      return;
    }
  }
  const entry = { callback: callback, capture: capture, once: once, passive: passive };
  if (signal && typeof signal.addEventListener === "function") {
    const self = this;
    const onAbort = function () {
      self.removeEventListener(type, callback, capture);
    };
    signal.addEventListener("abort", onAbort, { once: true });
    entry.detachAbort = function () {
      if (typeof signal.removeEventListener === "function") {
        signal.removeEventListener("abort", onAbort);
      }
    };
  }
  list.push(entry);
};

EventTarget.prototype.removeEventListener = function removeEventListener(type, callback) {
  if (!_isValidEventTargetReceiver(this)) {
    throw new TypeError("Failed to execute 'removeEventListener' on 'EventTarget': Illegal invocation");
  }
  const options = arguments[2];
  // Per WHATWG DOM spec, flatten options BEFORE checking if callback is null
  const capture = (options !== null && options !== undefined && typeof options === "object")
    ? Boolean(options.capture)
    : Boolean(options);
  if (!type || callback === null || callback === undefined) return;
  if (typeof callback !== "function" && typeof callback !== "object") return;
  const map = getListeners(this);
  if (!map) return;
  const t = String(type).toLowerCase();
  _hydrateContentAttrHandler(this, t);
  const list = map.get(t);
  if (!list) return;
  for (let i = 0; i < list.length; i++) {
    if (list[i].callback === callback && list[i].capture === capture) {
      if (typeof list[i].detachAbort === "function") {
        list[i].detachAbort();
        list[i].detachAbort = undefined;
      }
      list[i].removed = true;
      list.splice(i, 1);
      return;
    }
  }
};

const canonicalNodeIds = new WeakMap();

function recordCanonicalId(el) {
  if (!el || typeof el !== "object") return;
  if (typeof el._id === "number" && !canonicalNodeIds.has(el)) {
    canonicalNodeIds.set(el, el._id);
  }
  if (typeof el._nid === "number" && !canonicalNodeIds.has(el)) {
    canonicalNodeIds.set(el, el._nid);
  }
}

function getCanonicalId(el) {
  return canonicalNodeIds.get(el);
}

global.__capsurf_recordCanonicalId = recordCanonicalId;
global.__capsurf_getCanonicalId = getCanonicalId;

function getNodeRoot(node) {
  if (!node || typeof node !== "object") return null;
  if (typeof node.getRootNode === "function") {
    return node.getRootNode();
  }
  let cur = node;
  while (cur && cur.parentNode) cur = cur.parentNode;
  return cur;
}

function isShadowRootNode(node) {
  return Boolean(node && node.nodeType === 11 && node.host);
}

function isShadowIncludingInclusiveAncestor(ancestor, node) {
  if (!ancestor || !node) return false;
  if (ancestor === node) return true;
  let cur = node;
  const seen = new Set();
  while (cur && !seen.has(cur)) {
    seen.add(cur);
    if (cur === ancestor) return true;
    if (cur.parentNode) {
      cur = cur.parentNode;
    } else if (cur.host) {
      cur = cur.host;
    } else {
      break;
    }
  }
  return false;
}

function retargetEventTarget(target, currentTarget) {
  let a = target;
  const seen = new Set();
  while (a && !seen.has(a)) {
    seen.add(a);
    const root = getNodeRoot(a);
    if (isShadowRootNode(root) && !isShadowIncludingInclusiveAncestor(root, currentTarget)) {
      a = root.host;
    } else {
      break;
    }
  }
  return a;
}

function getClosedShadowRootsForNode(node) {
  const closedSet = new Set();
  let cur = node;
  const seen = new Set();
  while (cur && !seen.has(cur)) {
    seen.add(cur);
    const r = getNodeRoot(cur);
    if (isShadowRootNode(r)) {
      if (r.mode === "closed") closedSet.add(r);
      cur = r.host;
    } else {
      break;
    }
  }
  return closedSet;
}

function filterComposedPath(fullPath, currentTarget, closedRootsSnapshot) {
  if (!fullPath || fullPath.length === 0) return [];
  if (!currentTarget) return [];
  const ctIdx = fullPath.indexOf(currentTarget);
  const ctClosedSet = (closedRootsSnapshot && ctIdx !== -1 && closedRootsSnapshot[ctIdx])
    ? closedRootsSnapshot[ctIdx]
    : null;
  const result = [];
  for (let i = 0; i < fullPath.length; i++) {
    const node = fullPath[i];
    let hidden = false;
    const nodeClosedSet = (closedRootsSnapshot && closedRootsSnapshot[i]) ? closedRootsSnapshot[i] : null;
    if (nodeClosedSet) {
      nodeClosedSet.forEach(function (r) {
        if (hidden) return;
        const allowed = ctClosedSet ? ctClosedSet.has(r) : isShadowIncludingInclusiveAncestor(r, currentTarget);
        if (!allowed) hidden = true;
      });
    } else {
      let cur = node;
      const seen = new Set();
      while (cur && !seen.has(cur)) {
        seen.add(cur);
        const r = getNodeRoot(cur);
        if (isShadowRootNode(r)) {
          if (r.mode === "closed" && !isShadowIncludingInclusiveAncestor(r, currentTarget)) {
            hidden = true;
            break;
          }
          cur = r.host;
        } else {
          break;
        }
      }
    }
    if (!hidden) {
      result.push(node);
    }
  }
  return result;
}
global.__capsurf_filterComposedPath = filterComposedPath;

const _eventsInFlight = new WeakSet();

const LEGACY_EVENT_MAP = {
  transitionend: "webkitTransitionEnd",
  animationend: "webkitAnimationEnd",
  animationstart: "webkitAnimationStart",
};

function _isElementDisabledForActivation(el) {
  return Boolean(el && (el.disabled === true || (typeof el.hasAttribute === "function" && el.hasAttribute("disabled"))));
}

function _getAnchorHref(el) {
  if (!el || typeof el.getAttribute !== "function") return null;
  const raw = el.getAttribute("href");
  if (raw !== null && raw !== undefined) return raw;
  if (el.namespaceURI === "http://www.w3.org/2000/svg") {
    return el.getAttribute("xlink:href");
  }
  return null;
}

function _isFirstSummaryOfDetails(el) {
  if (!el || el.nodeType !== 1) return false;
  const tag = String(el.localName || el.tagName || "").toLowerCase();
  if (tag !== "summary") return false;
  const parent = el.parentElement || el.parentNode;
  if (!parent || parent.nodeType !== 1) return false;
  if (String(parent.localName || parent.tagName || "").toLowerCase() !== "details") return false;
  const kids = parent._children || (parent.childNodes ? Array.from(parent.childNodes) : []);
  for (let i = 0; i < kids.length; i++) {
    const k = kids[i];
    if (k && k.nodeType === 1 && String(k.localName || k.tagName || "").toLowerCase() === "summary") {
      return k === el;
    }
  }
  return false;
}

function _findActivationTarget(path, isBubbles, target) {
  if (!path || path.length === 0) return null;
  const maxIdx = isBubbles ? path.length - 1 : 0;
  let sawInteractiveDescendant = false;
  for (let i = 0; i <= maxIdx; i++) {
    const node = path[i];
    if (!node || node.nodeType !== 1) continue;
    const tag = String(node.localName || node.tagName || "").toLowerCase();
    if (tag === "input") {
      const iType = String((typeof node.getAttribute === "function" ? node.getAttribute("type") : "") || node.type || "text").toLowerCase();
      if (iType === "checkbox" || iType === "radio") {
        return { node: node, kind: iType };
      }
      if (typeof isSubmitOrResetButton === "function" && isSubmitOrResetButton(node)) {
        return { node: node, kind: "button" };
      }
      if (iType === "file" && !_isElementDisabledForActivation(node)) {
        return { node: node, kind: "file" };
      }
      if (iType !== "hidden") {
        sawInteractiveDescendant = true;
      }
    } else if (tag === "button") {
      if (typeof isSubmitOrResetButton === "function" && isSubmitOrResetButton(node)) {
        return { node: node, kind: "button" };
      }
      sawInteractiveDescendant = true;
    } else if (tag === "a" || tag === "area") {
      const href = _getAnchorHref(node);
      if (href !== null && href !== "") {
        return { node: node, kind: "anchor" };
      }
    } else if (tag === "summary") {
      if (_isFirstSummaryOfDetails(node)) {
        return { node: node, kind: "summary" };
      }
    } else if (tag === "label") {
      if (!sawInteractiveDescendant) {
        if (typeof global.__capsurf_upgradeElement === "function") {
          global.__capsurf_upgradeElement(node);
        }
        const ctrl = node.control;
        if (ctrl && typeof global.__capsurf_upgradeElement === "function") {
          global.__capsurf_upgradeElement(ctrl);
        }
        if (ctrl && ctrl !== target && !(typeof ctrl.contains === "function" && ctrl.contains(target))) {
          if (!_isElementDisabledForActivation(ctrl)) {
            return { node: node, kind: "label", control: ctrl };
          }
        }
        sawInteractiveDescendant = true;
      }
    } else if (tag === "select") {
      if (!_isElementDisabledForActivation(node)) {
        return { node: node, kind: "select" };
      }
      sawInteractiveDescendant = true;
    } else if (
      tag === "textarea" ||
      tag === "details" ||
      tag === "embed" ||
      tag === "iframe" ||
      ((tag === "audio" || tag === "video") && node.hasAttribute && node.hasAttribute("controls")) ||
      ((tag === "img" || tag === "object") && node.hasAttribute && node.hasAttribute("usemap"))
    ) {
      sawInteractiveDescendant = true;
    }
  }
  return null;
}

function internalDispatch(target, event, trusted) {
  if (!event || typeof event !== "object") {
    throw new TypeError("Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
  }
  const eventState = typeof _eventState !== "undefined" ? _eventState.get(event) : null;
  if (eventState && eventState.initialized === false) {
    throw new DOMException("The event provided is uninitialized.", "InvalidStateError");
  }
  if (_eventsInFlight.has(event)) {
    throw new DOMException("The event is already being dispatched.", "InvalidStateError");
  }
  _eventsInFlight.add(event);
  if (eventState) {
    eventState.isDispatching = true;
    eventState.dispatched = true;
  }

  const prevWindowEvent = _currentEvent;
  let _postDispatchPath = null;
  let _postDispatchOrigRelated = null;
  let _postDispatchComposed = false;
  let _postDispatchTarget = target;
  let _postDispatchTargetRoot = null;
  let _postDispatchTargetInShadow = false;
  let _postDispatchRelatedRoot = null;
  let _postDispatchRelatedInShadow = false;
  try {
    if (target && typeof target === "object") {
      const targetId = target._id;
      if (trusted) {
        const canonical = canonicalNodeIds.get(target);
        if (canonical !== undefined && targetId !== undefined && targetId !== canonical) {
          throw new TypeError("Invalid trusted event target");
        }
      }
    }

    // Freeze dispatch metadata from internal state before touching page-owned accessors
    const rawType = eventState ? eventState.type : (event._type !== undefined ? event._type : event.type);
    if (typeof rawType !== "string") {
      throw new TypeError("Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
    }
    const eventType = rawType.toLowerCase();
    const isBubbles = eventState ? Boolean(eventState.bubbles) : Boolean(event.bubbles);
    const isComposed = eventState ? Boolean(eventState.composed) : Boolean(event.composed);
    _postDispatchComposed = isComposed;

    if (eventType === "load" && (target === global || (typeof window !== "undefined" && target === window))) {
      try {
        const doc = global.document || (typeof document !== "undefined" ? document : null);
        if (doc && typeof doc.querySelectorAll === "function") {
          const styles = doc.querySelectorAll("style");
          for (let si = 0; si < styles.length; si++) {
            const stEl = styles[si];
            if (!stEl || stEl._styleLoadDispatched) continue;
            const stType = String((stEl.getAttribute && stEl.getAttribute("type")) || "").trim().toLowerCase();
            if (stType && stType !== "text/css") continue;
            stEl._styleLoadDispatched = true;
            const onloadAttr = stEl.getAttribute ? stEl.getAttribute("onload") : null;
            if (typeof onloadAttr === "string" && onloadAttr.length > 0 && typeof stEl.onload !== "function") {
              try { stEl.onload = new Function("event", onloadAttr); } catch (e) {}
            }
            const stEv = typeof Event === "function" ? new Event("load", { bubbles: false, cancelable: false }) : { type: "load", bubbles: false, cancelable: false };
            try { dispatchTrustedEvent(stEl, stEv); } catch (e) {}
          }
        }
      } catch (e) {}
    }

    if (typeof _setEventTrusted === "function") {
      _setEventTrusted(event, Boolean(trusted));
    } else {
      event._isTrusted = Boolean(trusted);
    }

    // Access relatedTarget while event is locked so re-entrant getters throw InvalidStateError
    // and thrown getters cleanly unlock in finally
    const origRelated = event.relatedTarget;
    _postDispatchOrigRelated = origRelated;
    void origRelated;

    const eventTarget = (event && event._overrideTarget) ? event._overrideTarget : target;
    _postDispatchTarget = eventTarget;
    _postDispatchTargetRoot = getNodeRoot(_postDispatchTarget);
    _postDispatchTargetInShadow = isShadowRootNode(_postDispatchTargetRoot);
    _postDispatchRelatedRoot = origRelated ? getNodeRoot(origRelated) : null;
    _postDispatchRelatedInShadow = origRelated ? isShadowRootNode(_postDispatchRelatedRoot) : false;
    if (eventState) {
      eventState.target = eventTarget;
    } else {
      try {
        Object.defineProperty(event, "target", { value: eventTarget, configurable: true });
      } catch (e) {
        event.target = eventTarget;
      }
    }
    const targetRoot = getNodeRoot(target);

    // 1. Build propagation path from target up to window (supporting ShadowRoot & <slot>)
    const path = [];
    const pathInShadow = [];
    const closedRootsSnapshot = [];
    let curr = target;
    const visited = new Set();
    while (curr) {
      if (visited.has(curr)) break;
      visited.add(curr);
      path.push(curr);
      pathInShadow.push(Boolean(curr && curr.nodeType && isShadowRootNode(getNodeRoot(curr))));
      closedRootsSnapshot.push(getClosedShadowRootsForNode(curr));

      if (curr === (typeof window !== "undefined" ? window : globalThis)) {
        break;
      }

      if (typeof document !== "undefined" && curr === document) {
        if (typeof window !== "undefined" && !visited.has(window) && eventType !== "load") {
          path.push(window);
          pathInShadow.push(false);
          closedRootsSnapshot.push(new Set());
        }
        break;
      }

      // If curr is a slottable child of a shadow host, route through its assigned <slot>
      if ((curr.nodeType === 1 || curr.nodeType === 3) && curr.parentNode && curr.parentNode._shadowRoot) {
        if (typeof global.__capsurf_findAssignedSlot === "function") {
          const assignedSlot = global.__capsurf_findAssignedSlot(curr, true);
          if (assignedSlot && !visited.has(assignedSlot)) {
            curr = assignedSlot;
            continue;
          }
        }
      }

      // If curr is a ShadowRoot, cross to host only if event.composed or curr !== targetRoot
      if (isShadowRootNode(curr)) {
        if (isComposed || curr !== targetRoot) {
          curr = curr.host;
          continue;
        } else {
          break;
        }
      }

      let parent = null;
      try {
        parent = curr.parentNode || curr.parentElement;
      } catch (e) {}

      if (!parent) {
        if (typeof document !== "undefined" && curr !== document && !isShadowRootNode(curr) && curr.isConnected && !visited.has(document)) {
          parent = document;
        }
      }
      curr = parent;
    }

    if (origRelated) {
      let skipAll = false;
      for (let i = 0; i < path.length; i++) {
        if (retargetEventTarget(origRelated, path[i]) === retargetEventTarget(eventTarget, path[i])) {
          if (i === 0) {
            if (origRelated !== eventTarget) {
              skipAll = true;
              break;
            }
          } else if (origRelated !== eventTarget || retargetEventTarget(eventTarget, path[i]) !== eventTarget) {
            path.length = i;
            break;
          }
        }
      }
      if (skipAll) {
        if (eventState) {
          eventState.target = null;
          eventState.relatedTarget = null;
          eventState._hasRetargetedRelated = true;
        }
        return eventState ? !eventState.canceled : !event._canceled;
      }
    }

    _postDispatchPath = path;
    if (eventState) {
      eventState.path = path;
      eventState.closedRootsSnapshot = closedRootsSnapshot;
    }

    let lookupEventType = eventType;
    const legacyType = LEGACY_EVENT_MAP[eventType];
    if (trusted && legacyType) {
      const legacyKey = legacyType.toLowerCase();
      let hasStandard = false;
      let hasLegacy = false;
      const stdPropName = "on" + eventType;
      for (let i = 0; i < path.length; i++) {
        const n = path[i];
        const m = getListeners(n);
        if (m) {
          const stdList = m.get(eventType);
          if (stdList && stdList.length > 0) {
            hasStandard = true;
            break;
          }
          const legList = m.get(legacyKey);
          if (legList && legList.length > 0) {
            hasLegacy = true;
          }
        }
        if (n && typeof n === "object" && typeof n[stdPropName] === "function") {
          hasStandard = true;
          break;
        }
      }
      if (!hasStandard && hasLegacy) {
        lookupEventType = legacyKey;
      }
    }

    function isStopped() {
      return eventState ? eventState.stopPropagation : Boolean(event._stopped);
    }
    function isImmediateStopped() {
      return eventState ? eventState.stopImmediatePropagation : Boolean(event._immediateStopped);
    }

    function reportListenerError(e, cb) {
      if (_errorReportingDepth >= 8) return;
      _errorReportingDepth++;
      try {
        const win = getCallbackRealm(cb);
        const msg = (e && typeof e === "object" && "message" in e) ? String(e.message) : String(e);
        if (win && typeof win.dispatchEvent === "function" && typeof ErrorEvent === "function") {
          const errEvt = new ErrorEvent("error", {
            message: msg,
            filename: (e && e.fileName) ? String(e.fileName) : "",
            lineno: (e && Number(e.lineNumber)) || 0,
            colno: (e && Number(e.columnNumber)) || 0,
            error: e,
            cancelable: true,
            bubbles: false,
          });
          win.dispatchEvent(errEvt);
        } else if (win && typeof win.onerror === "function") {
          try { win.onerror.call(win, msg, "", 0, 0, e); } catch (e2) {}
        }
      } catch (_re) {
      } finally {
        _errorReportingDepth--;
      }
    }

    function invoke(entry, phase, entryInShadow) {
      const _entryInShadow = Boolean(entryInShadow);
      try {
      const retargeted = retargetEventTarget(eventTarget, entry);
      const retargetedRelated = origRelated ? retargetEventTarget(origRelated, entry) : null;
      const effectivePhase = (entry === retargeted) ? PHASE_AT_TARGET : phase;
      if (eventState) {
        eventState.target = retargeted;
        eventState.currentTarget = entry;
        eventState.eventPhase = effectivePhase;
        if (origRelated) {
          eventState.relatedTarget = retargetedRelated;
          eventState._hasRetargetedRelated = true;
        }
      } else {
        event.target = retargeted;
        event.currentTarget = entry;
        event.eventPhase = effectivePhase;
      }

      if (phase === PHASE_AT_TARGET && (entry === global || (typeof window !== "undefined" && entry === window)) && eventType === "load" && global.__capsurf_bodyOnloadPending) {
        global.__capsurf_bodyOnloadPending = false;
        const bodyOnloadFn = entry.onload;
        if (typeof bodyOnloadFn === "function") {
          event._handledByOnProp = true;
          try {
            bodyOnloadFn.call(entry, event);
          } catch (e) {
            reportListenerError(e);
          }
        }
      }

      const map = getListeners(entry);
      if (map) {
        const list = map.get(lookupEventType);
        if (list && list.length > 0) {
          const passes = phase === PHASE_AT_TARGET ? [true, false] : [null];
          for (let p = 0; p < passes.length; p++) {
            const copy = list.slice();
            const wantCapture = passes[p];
            for (let i = 0; i < copy.length; i++) {
              if (isImmediateStopped()) return;
              const item = copy[i];
              if (item.removed) continue;
              if (phase === PHASE_CAPTURING && !item.capture) continue;
              if (phase === PHASE_BUBBLING && item.capture) continue;
              if (wantCapture !== null && Boolean(item.capture) !== wantCapture) continue;

              if (item.once) {
                if (typeof item.detachAbort === "function") {
                  item.detachAbort();
                  item.detachAbort = undefined;
                }
                item.removed = true;
                entry.removeEventListener(lookupEventType, item.callback, item.capture);
              }
              const prevPassive = eventState ? eventState.inPassiveListener : false;
              if (eventState) eventState.inPassiveListener = Boolean(item.passive);
              const cbRealm = getCallbackRealm(item.callback);
              const savedRealmEvent = getWindowEvent(cbRealm);
              setWindowEvent(cbRealm, _entryInShadow ? undefined : event);
              try {
                if (typeof item.callback === "function") {
                  item.callback.call(entry, event);
                } else if (item.callback && typeof item.callback === "object") {
                  const handleFn = item.callback.handleEvent;
                  if (typeof handleFn !== "function") {
                    const RealmTypeError = (cbRealm && typeof cbRealm.TypeError === "function") ? cbRealm.TypeError : TypeError;
                    throw new RealmTypeError("Failed to execute 'handleEvent' on 'EventListener': The callback provided as parameter 2 is not a function.");
                  }
                  handleFn.call(item.callback, event);
                }
              } catch (e) {
                reportListenerError(e, item.callback);
              } finally {
                setWindowEvent(cbRealm, savedRealmEvent);
                if (eventState) eventState.inPassiveListener = prevPassive;
              }
            }
          }
        }
      }

      // Inline event handler (e.g. element.onclick, element.onsubmit)
      const _entrySlots = eventHandlerSlotsMap.get(entry);
      if ((phase === PHASE_AT_TARGET || phase === PHASE_BUBBLING) && !event._handledByOnProp && !(_entrySlots && _entrySlots.has(eventType))) {
        const propName = "on" + eventType;
        let hydrated = hydratedHandlersMap.get(entry);
        if (!hydrated) {
          hydrated = Object.create(null);
          hydratedHandlersMap.set(entry, hydrated);
        }
        const hasOwnProp = Object.prototype.hasOwnProperty.call(entry, propName);
        if (!hydrated[propName]) {
          hydrated[propName] = true;
          if (!hasOwnProp && typeof entry.getAttribute === "function" &&
              !(entry.ownerDocument && entry.ownerDocument.defaultView === null) &&
              propName !== "ontouchstart" && propName !== "ontouchmove" &&
              propName !== "ontouchend" && propName !== "ontouchcancel") {
            const attrVal = entry.getAttribute(propName);
            if (typeof attrVal === "string" && attrVal && entry[propName] == null) {
              try {
                entry[propName] = propName === "onerror"
                  ? new Function("event", "source", "lineno", "colno", "error", attrVal)
                  : new Function("event", attrVal);
              } catch (e) {}
            }
          } else if (
            !hasOwnProp &&
            (entry === global || (typeof window !== "undefined" && entry === window)) &&
            typeof document !== "undefined" &&
            document &&
            document.body &&
            typeof document.body.getAttribute === "function"
          ) {
            const WINDOW_BODY_HANDLERS = {
              onafterprint: 1, onbeforeprint: 1, onbeforeunload: 1, onblur: 1,
              onerror: 1, onfocus: 1, onhashchange: 1, onlanguagechange: 1,
              onload: 1, onmessage: 1, onmessageerror: 1, onoffline: 1,
              ononline: 1, onpagehide: 1, onpagereveal: 1, onpageshow: 1, onpageswap: 1, onpopstate: 1,
              onrejectionhandled: 1, onresize: 1, onscroll: 1, onstorage: 1,
              onunhandledrejection: 1, onunload: 1,
            };
            if (WINDOW_BODY_HANDLERS[propName] && !Object.prototype.hasOwnProperty.call(document.body, propName)) {
              const bodyAttr = document.body.getAttribute(propName);
              if (typeof bodyAttr === "string" && bodyAttr && entry[propName] === undefined) {
                try {
                  entry[propName] = propName === "onerror"
                    ? new Function("event", "source", "lineno", "colno", "error", bodyAttr)
                    : new Function("event", bodyAttr);
                } catch (e) {}
              }
            }
          }
        }
        const fn = entry[propName];
        if (typeof fn === "function" && !isImmediateStopped()) {
          const fnRealm = getCallbackRealm(fn);
          const savedFnEvent = getWindowEvent(fnRealm);
          setWindowEvent(fnRealm, _entryInShadow ? undefined : event);
          try {
            let ret;
            if (propName === "onerror" && (entry === global || (typeof window !== "undefined" && entry === window) || (entry && typeof entry === "object" && entry.window === entry)) && typeof ErrorEvent === "function" && event instanceof ErrorEvent) {
              ret = fn.call(entry, event.message, event.filename, event.lineno, event.colno, event.error);
              if (ret === true) {
                event.preventDefault();
              }
            } else {
              ret = fn.call(entry, event);
              if (propName === "onbeforeunload") {
                if (typeof BeforeUnloadEvent === "function" && event instanceof BeforeUnloadEvent) {
                  if (ret !== null && ret !== undefined) {
                    if (event.returnValue === "") {
                      try { event.returnValue = String(ret); } catch (_) {}
                    }
                    event.preventDefault();
                  }
                }
              } else if (ret === false) {
                event.preventDefault();
              }
            }
          } catch (e) {
            reportListenerError(e, fn);
          } finally {
            setWindowEvent(fnRealm, savedFnEvent);
          }
        }
      }
      } finally {
      }
    }

    const MouseEventCtor = typeof MouseEvent === "function"
      ? MouseEvent
      : (typeof global !== "undefined" && typeof global.MouseEvent === "function" ? global.MouseEvent : null);
    const isClickActivationEvent = eventType === "click" && (!MouseEventCtor || event instanceof MouseEventCtor);
    const activationInfo = isClickActivationEvent ? _findActivationTarget(path, isBubbles, target) : null;
    if (isClickActivationEvent) event._activationHandled = true;
    let preClickState = null;
    if (activationInfo && (activationInfo.kind === "checkbox" || activationInfo.kind === "radio") && !event._checkablePreClickHandled) {
      const actEl = activationInfo.node;
      const setRaw = global.__capsurf_setCheckedRawOn;
      const findPeer = global.__capsurf_findCheckedRadioPeer;
      const preChecked = Boolean(actEl.checked);
      const preIndeterminate = Boolean(actEl.indeterminate);
      const prevCheckedRadio = (activationInfo.kind === "radio" && !preChecked && typeof findPeer === "function")
        ? findPeer(actEl)
        : null;
      event._checkablePreClickHandled = true;
      if (typeof setRaw === "function") {
        setRaw(actEl, activationInfo.kind === "checkbox" ? !preChecked : true);
      } else {
        actEl.checked = activationInfo.kind === "checkbox" ? !preChecked : true;
      }
      actEl.indeterminate = false;
      preClickState = {
        el: actEl,
        kind: activationInfo.kind,
        preChecked: preChecked,
        preIndeterminate: preIndeterminate,
        prevCheckedRadio: prevCheckedRadio,
      };
    }

    // Phase 1: Capturing (from top down to target's parent)
    for (let i = path.length - 1; i >= 1; i--) {
      if (isStopped()) break;
      invoke(path[i], PHASE_CAPTURING, pathInShadow[i]);
    }

    // Phase 2: At Target
    if (!isStopped()) {
      invoke(target, PHASE_AT_TARGET, pathInShadow[0]);
    }

    // Phase 3: Bubbling (from target's parent up to top, if bubbles is true)
    if (isBubbles && !isStopped()) {
      for (let i = 1; i < path.length; i++) {
        if (isStopped()) break;
        invoke(path[i], PHASE_BUBBLING, pathInShadow[i]);
      }
    }

    // Reset eventPhase/currentTarget/path (and shadow-scoped targets) before activation behavior
    {
      const preOut = (_postDispatchPath && _postDispatchPath.length > 0) ? _postDispatchPath[_postDispatchPath.length - 1] : _postDispatchTarget;
      const preOutRoot = getNodeRoot(preOut);
      const preTRoot = getNodeRoot(_postDispatchTarget);
      const preClear = isShadowRootNode(preTRoot) && (preOutRoot === preTRoot || !_postDispatchComposed);
      if (eventState) {
        eventState.eventPhase = PHASE_NONE;
        eventState.currentTarget = null;
        eventState.path = null;
        if (preClear) eventState.target = null;
        if (_postDispatchOrigRelated) {
          const preRRoot = getNodeRoot(_postDispatchOrigRelated);
          if (preClear || (isShadowRootNode(preRRoot) && preOutRoot === preRRoot)) {
            eventState.relatedTarget = null;
            eventState._hasRetargetedRelated = true;
          }
        }
      }
    }

    // Activation behavior for click events
    const wasCanceled = eventState ? eventState.canceled : Boolean(event._canceled);
    if (wasCanceled) {
      if (preClickState) {
        const setRaw = global.__capsurf_setCheckedRawOn;
        if (typeof setRaw === "function") {
          setRaw(preClickState.el, preClickState.preChecked);
        } else {
          preClickState.el.checked = preClickState.preChecked;
        }
        preClickState.el.indeterminate = preClickState.preIndeterminate;
        if (preClickState.prevCheckedRadio) {
          if (typeof setRaw === "function") {
            setRaw(preClickState.prevCheckedRadio, true);
          } else {
            preClickState.prevCheckedRadio.checked = true;
          }
        }
      }
    } else if (activationInfo) {
      event._activationHandled = true;
      const actEl = activationInfo.node;
      if (activationInfo.kind === "checkbox" || activationInfo.kind === "radio") {
        if (preClickState && actEl.isConnected) {
          try {
            const EventCtor = typeof Event === "function" ? Event : (global.Event || null);
            if (EventCtor && (preClickState.kind === "checkbox" || !preClickState.preChecked)) {
              dispatchTrustedEvent(actEl, new EventCtor("input", { bubbles: true, cancelable: false, composed: true }));
              dispatchTrustedEvent(actEl, new EventCtor("change", { bubbles: true, cancelable: false }));
            }
          } catch (e) {}
        }
      } else if (activationInfo.kind === "button") {
        if (typeof handleButtonActivation === "function") {
          handleButtonActivation(actEl);
        }
      } else if (activationInfo.kind === "file") {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_notifyFileChooser === "function") {
          globalThis.__capsurf_notifyFileChooser(actEl);
        }
      } else if (activationInfo.kind === "anchor") {
        const rawHref = _getAnchorHref(actEl) ?? actEl.href;
        const href = typeof rawHref === "string" ? rawHref : (rawHref && typeof rawHref.baseVal === "string" ? rawHref.baseVal : "");
        if (href) {
          const tgtAttr = String((typeof actEl.getAttribute === "function" ? actEl.getAttribute("target") : actEl.target) || "").toLowerCase();
          if (tgtAttr === "_blank" && typeof globalThis.open === "function") {
            const relAttr = String((typeof actEl.getAttribute === "function" ? actEl.getAttribute("rel") : actEl.rel) || "").toLowerCase();
            const isNoop = /(?:^|\s)(noopener|noreferrer)(?:$|\s)/.test(relAttr);
            globalThis.open(href, "_blank", isNoop ? "noopener" : "");
          } else {
            const loc = (typeof location !== "undefined") ? location : ((typeof window !== "undefined") ? window.location : null);
            if (loc) {
              if (href.startsWith("#")) {
                loc.hash = href;
              } else {
                loc.href = href;
              }
            }
          }
        }
      } else if (activationInfo.kind === "summary") {
        const parent = actEl.parentElement || actEl.parentNode;
        if (parent) {
          parent.open = !parent.open;
          if (typeof parent.dispatchEvent === "function") {
            try {
              parent.dispatchEvent(new Event("toggle", { bubbles: false, cancelable: false }));
            } catch (e) {}
          }
        }
      } else if (activationInfo.kind === "label") {
        const ctrl = activationInfo.control;
        if (ctrl && typeof ctrl.dispatchEvent === "function") {
          const PC = (typeof PointerEvent === "function" && event instanceof PointerEvent) ? PointerEvent : null;
          const MC = PC || MouseEventCtor || Event;
          const fwdInit = {
            bubbles: true,
            cancelable: true,
            composed: true,
            view: event.view || null,
            detail: event.detail || 0,
            screenX: event.screenX || 0,
            screenY: event.screenY || 0,
            clientX: event.clientX || 0,
            clientY: event.clientY || 0,
            ctrlKey: Boolean(event.ctrlKey),
            altKey: Boolean(event.altKey),
            shiftKey: Boolean(event.shiftKey),
            metaKey: Boolean(event.metaKey),
            button: event.button || 0,
            buttons: event.buttons || 0,
          };
          if (PC) {
            fwdInit.pointerId = event.pointerId !== undefined ? event.pointerId : -1;
            fwdInit.pointerType = event.pointerType !== undefined ? event.pointerType : "";
            fwdInit.isPrimary = Boolean(event.isPrimary);
          }
          const fwdEvt = new MC("click", fwdInit);
          internalDispatch(ctrl, fwdEvt, Boolean(event.isTrusted));
        }
      } else if (activationInfo.kind === "select") {
        if (!event._ksSelectHandled && typeof global.__capsurf_toggleSelectDropdown === "function") {
          event._ksSelectHandled = true;
          global.__capsurf_toggleSelectDropdown(actEl);
        }
      }
    }
  } finally {
    _eventsInFlight.delete(event);
    const outermost = (_postDispatchPath && _postDispatchPath.length > 0) ? _postDispatchPath[_postDispatchPath.length - 1] : _postDispatchTarget;
    const outRoot = getNodeRoot(outermost);
    const clearTarget = _postDispatchTargetInShadow && (outRoot === _postDispatchTargetRoot || !_postDispatchComposed);
    if (eventState) {
      eventState.isDispatching = false;
      eventState.eventPhase = PHASE_NONE;
      eventState.currentTarget = null;
      eventState.stopPropagation = false;
      eventState.stopImmediatePropagation = false;
      eventState.path = null;
      if (clearTarget) {
        eventState.target = null;
      } else {
        eventState.target = retargetEventTarget(_postDispatchTarget, outermost);
      }
      if (_postDispatchOrigRelated) {
        eventState._hasRetargetedRelated = true;
        if (clearTarget || (_postDispatchRelatedInShadow && outRoot === _postDispatchRelatedRoot)) {
          eventState.relatedTarget = null;
        } else {
          eventState.relatedTarget = retargetEventTarget(_postDispatchOrigRelated, outermost);
        }
      }
    } else {
      event._isDispatching = false;
      event.eventPhase = PHASE_NONE;
      event.currentTarget = null;
      if (clearTarget) {
        try { event.target = null; } catch (e) {}
      }
    }
    _currentEvent = prevWindowEvent;
  }

  return eventState ? !eventState.canceled : !event._canceled;
}

EventTarget.prototype.dispatchEvent = function (event) {
  if (!event || typeof event !== "object") {
    throw new TypeError("Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
  }
  if (_eventsInFlight.has(event)) {
    throw new DOMException("The event is already being dispatched.", "InvalidStateError");
  }
  let trusted = false;
  if (this && typeof document !== "undefined" && this === document && this._hostInteractivePendingDCL) {
    const evState = typeof _eventState !== "undefined" ? _eventState.get(event) : null;
    const evType = String((evState ? evState.type : (event._type !== undefined ? event._type : event.type)) || "").toLowerCase();
    if (evType === "domcontentloaded") {
      this._hostInteractivePendingDCL = false;
      trusted = true;
    }
  }
  return internalDispatch(this, event, trusted);
};

function dispatchTrustedEvent(target, event) {
  if (!target || !event) return false;
  const st = typeof _eventState !== "undefined" ? _eventState.get(event) : null;
  if (!st && typeof event._type !== "string" && typeof event.type !== "string") {
    const fallbackCtor = typeof MouseEvent === "function" ? MouseEvent : (typeof Event === "function" ? Event : null);
    if (fallbackCtor) {
      event = new fallbackCtor("click", { bubbles: true, cancelable: true, composed: true });
    }
  }
  return internalDispatch(target, event, true);
}
global.__capsurf_dispatchTrustedEvent = dispatchTrustedEvent;
if (typeof globalThis !== "undefined") {
  globalThis.__capsurf_dispatchTrustedEvent = dispatchTrustedEvent;
}

markNative(EventTarget, "EventTarget");
markNative(EventTarget.prototype.addEventListener, "addEventListener");
markNative(EventTarget.prototype.removeEventListener, "removeEventListener");
markNative(EventTarget.prototype.dispatchEvent, "dispatchEvent");

let _inReportError = false;
function reportError(err) {
  if (arguments.length < 1) {
    throw new TypeError("Failed to execute 'reportError': 1 argument required, but only 0 present.");
  }
  if (_inReportError) return;
  _inReportError = true;
  try {
    const target = (typeof window !== "undefined" && window) ? window : globalThis;
    if (target && typeof target.dispatchEvent === "function" && typeof ErrorEvent === "function") {
      let msg = "";
      if (err === null || (typeof err !== "object" && typeof err !== "function")) {
        msg = "Uncaught " + String(err);
      } else if (err instanceof Error) {
        const d = Object.getOwnPropertyDescriptor(err, "message");
        msg = (d && "value" in d) ? String(d.value) : "Error";
      } else {
        msg = "Uncaught " + Object.prototype.toString.call(err);
      }
      let filename = "";
      let lineno = 0;
      let colno = 0;
      try {
        const stLines = String(new Error().stack || "").split("\n");
        for (let si = 0; si < stLines.length; si++) {
          const line = stLines[si];
          if (!line || line.indexOf("reportError") !== -1) continue;
          const m = /(?:at\s+.*?\(|at\s+|@)([^\s()]+):(\d+):(\d+)/.exec(line) || /([^\s()]+):(\d+)/.exec(line);
          if (m) {
            filename = m[1];
            lineno = parseInt(m[2], 10) || 1;
            colno = m[3] ? (parseInt(m[3], 10) || 1) : 1;
            break;
          }
        }
      } catch (_) {}
      if (typeof location !== "undefined" && location && location.href) {
        if (!filename || filename === "<eval>" || filename === "eval" || filename === "<wpt-script>" || filename === "<input>") {
          filename = String(location.href);
        } else if (filename.indexOf("://") === -1) {
          const relPath = filename.charAt(0) === "/" ? filename : ("/" + filename);
          try { filename = new URL(relPath, location.href).href; } catch (_u) {}
        }
      }
      const evt = new ErrorEvent("error", {
        message: msg,
        filename: filename,
        lineno: lineno,
        colno: colno,
        error: err,
        cancelable: true,
      });
      target.dispatchEvent(evt);
    }
  } finally {
    _inReportError = false;
  }
}
markNative(reportError, "reportError");
global.reportError = reportError;
if (typeof globalThis !== "undefined") globalThis.reportError = reportError;
if (typeof window !== "undefined" && window) window.reportError = reportError;
