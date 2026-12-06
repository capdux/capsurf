// src/js/shim/events/event.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/events/event.ts

const _eventState = new WeakMap();
const _trustedFlags = new WeakMap();
function _setEventTrusted(ev, val) {
  if (ev && typeof ev === "object") {
    _trustedFlags.set(ev, Boolean(val));
  }
}
const _customEventState = new WeakMap();

const _internalConstruct = Symbol("internalConstruct");

function nullableDouble(value, member) {
  if (value === undefined || value === null) return null;
  const n = Number(value);
  if (!Number.isFinite(n)) throw new TypeError(member + " is not a finite number.");
  return n;
}

// -------------------------------------------------------------
// Base Event
// -------------------------------------------------------------
function _getIsTrusted() {
  return Boolean(_trustedFlags.get(this));
}

function Event(type, options) {
  if (arguments.length === 0) {
    throw new TypeError("Failed to construct 'Event': 1 argument required, but only 0 present.");
  }
  const typeStr = String(type);
  const opts = (options !== null && typeof options === "object") ? options : {};
  const rawBubbles = Boolean(opts.bubbles);
  const rawCancelable = Boolean(opts.cancelable);
  const rawComposed = Boolean(opts.composed);
  const s = {
    type: typeStr,
    bubbles: rawBubbles,
    cancelable: rawCancelable,
    composed: rawComposed,
    timeStamp: typeof performance !== "undefined" && performance.now ? performance.now() : Date.now(),
    target: null,
    currentTarget: null,
    relatedTarget: null,
    eventPhase: 0,
    stopPropagation: false,
    stopImmediatePropagation: false,
    canceled: false,
    isDispatching: false,
    dispatched: false,
    initialized: true,
    path: null,
  };
  _eventState.set(this, s);
  _trustedFlags.set(this, false);

  Object.defineProperty(this, "isTrusted", {
    get: _getIsTrusted,
    set: undefined,
    enumerable: true,
    configurable: false,
  });
}

Event.NONE = 0;
Event.CAPTURING_PHASE = 1;
Event.AT_TARGET = 2;
Event.BUBBLING_PHASE = 3;

Event.prototype.NONE = 0;
Event.prototype.CAPTURING_PHASE = 1;
Event.prototype.AT_TARGET = 2;
Event.prototype.BUBBLING_PHASE = 3;

Object.defineProperty(Event.prototype, "type", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.type : "";
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "bubbles", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.bubbles : false;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "cancelable", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.cancelable : false;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "composed", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.composed : false;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "timeStamp", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.timeStamp : 0;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "target", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.target : null;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.target = v;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "srcElement", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.target : null;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "currentTarget", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.currentTarget : null;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.currentTarget = v;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "eventPhase", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.eventPhase : 0;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.eventPhase = Number(v);
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "defaultPrevented", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.canceled : false;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "returnValue", {
  get: function () {
    const s = _eventState.get(this);
    return s ? !s.canceled : true;
  },
  set: function (v) {
    if (v === false) this.preventDefault();
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "cancelBubble", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.stopPropagation : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s && v) s.stopPropagation = true;
  },
  enumerable: false,
  configurable: true,
});

// Non-enumerable internal helpers for dispatch.js
Object.defineProperty(Event.prototype, "_stopped", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.stopPropagation : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.stopPropagation = Boolean(v);
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_immediateStopped", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.stopImmediatePropagation : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.stopImmediatePropagation = Boolean(v);
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_canceled", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.canceled : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.canceled = Boolean(v);
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_isDispatching", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.isDispatching : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) {
      s.isDispatching = Boolean(v);
      if (v) s.dispatched = true;
    }
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_isTrusted", {
  get: function () {
    return Boolean(_trustedFlags.get(this));
  },
  set: function (v) {
    _trustedFlags.set(this, Boolean(v));
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_type", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.type : "";
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_path", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.path : null;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.path = v;
  },
  enumerable: false,
  configurable: true,
});

Object.defineProperty(Event.prototype, "_dispatched", {
  get: function () {
    const s = _eventState.get(this);
    return s ? s.dispatched : false;
  },
  set: function (v) {
    const s = _eventState.get(this);
    if (s) s.dispatched = Boolean(v);
  },
  enumerable: false,
  configurable: true,
});

Event.prototype.stopPropagation = function () {
  const s = _eventState.get(this);
  if (s) s.stopPropagation = true;
};

Event.prototype.stopImmediatePropagation = function () {
  const s = _eventState.get(this);
  if (s) {
    s.stopPropagation = true;
    s.stopImmediatePropagation = true;
  }
};

Event.prototype.preventDefault = function () {
  const s = _eventState.get(this);
  if (s && s.cancelable && !s.inPassiveListener) {
    s.canceled = true;
  }
};

Event.prototype.composedPath = function () {
  const s = _eventState.get(this);
  if (!s || !s.path || s.path.length === 0) return [];
  if (typeof global.__capsurf_filterComposedPath === "function") {
    return global.__capsurf_filterComposedPath(s.path, s.currentTarget, s.closedRootsSnapshot);
  }
  return s.path.slice();
};

Event.prototype.initEvent = function (type, bubbles, cancelable) {
  if (arguments.length < 1) {
    throw new TypeError("Event.initEvent: type argument is required");
  }
  const s = _eventState.get(this);
  if (!s || s.dispatched) return;
  s.type = String(type);
  s.bubbles = Boolean(bubbles);
  s.cancelable = Boolean(cancelable);
  s.canceled = false;
  s.stopPropagation = false;
  s.stopImmediatePropagation = false;
  s.target = null;
  s.initialized = true;
};

markNative(Event, "Event");
markNative(Event.prototype.stopPropagation, "stopPropagation");
markNative(Event.prototype.stopImmediatePropagation, "stopImmediatePropagation");
markNative(Event.prototype.preventDefault, "preventDefault");
markNative(Event.prototype.composedPath, "composedPath");
markNative(Event.prototype.initEvent, "initEvent");
if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_event_subclasses === "function") { globalThis.__capsurf_register_event_subclasses(); }

// -------------------------------------------------------------
// CustomEvent
// -------------------------------------------------------------
function CustomEvent(type, options) {
  Event.call(this, type, options);
  const opts = (options !== null && typeof options === "object") ? options : {};
  _customEventState.set(this, {
    detail: opts.detail !== undefined ? opts.detail : null,
  });
}
CustomEvent.prototype = Object.create(Event.prototype);
CustomEvent.prototype.constructor = CustomEvent;
markNative(CustomEvent, "CustomEvent");

Object.defineProperty(CustomEvent.prototype, "detail", {
  get: function () {
    const s = _customEventState.get(this);
    if (!s) throw new TypeError("Illegal invocation");
    return s.detail;
  },
  enumerable: false,
  configurable: true,
});

CustomEvent.prototype.initCustomEvent = function (type, bubbles, cancelable, detail) {
  if (arguments.length < 1) {
    throw new TypeError("CustomEvent.initCustomEvent: type argument is required");
  }
  const es = _eventState.get(this);
  if (!es || es.dispatched) return;
  this.initEvent(type, bubbles, cancelable);
  const s = _customEventState.get(this);
  if (s) {
    s.detail = detail !== undefined ? detail : null;
  }
};
markNative(CustomEvent.prototype.initCustomEvent, "initCustomEvent");

if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_ui_event_subclasses === "function") { globalThis.__capsurf_register_ui_event_subclasses(); }
