// src/js/impl/wtg/wtg_global_checks.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_FreeValue,
    JS_DupValue,
    JS_IsFunction,
    JS_Eval,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlThrowTypeError } from "../../webidl_runtime.cp";
import {
    WTG_CFUNC_CONSTRUCTOR_OR_FUNC,
    wtgCheckGlobalThis,
    wtgClearExc,
    wtgGetArg,
    wtgIsConfigurableOrMissing,
    wtgIsNativeObjFn,
    wtgIsObj,
    wtgIsProxyFn,
    wtgMarkNative,
    wtgSameObj,
    wtgSetGlobalAll,
    wtgSetGlobalNonEnum,
    wtgToJsString,
} from "./wtg_common.cp";

@c fn wtgSelfGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        JS_FreeValue(ctx, global);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return global;
}

fn wtgCreateDataPropOrThrow(ctx: *JSContext, global: JSValue, key_name: []const u8, val: JSValue): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const def_prop = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, def_prop);
    if (!JS_IsFunction(ctx, def_prop)) {
        return webidlThrowTypeError(ctx, "Cannot redefine property");
    }
    const desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, desc, "value", JS_DupValue(ctx, val));
        * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
    }
    const key = jsNewString(ctx, key_name);
    const args: [3]JSValue = [ global, key, desc ];
    const r = unsafe { JS_Call(ctx, def_prop, obj_ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, key);
    JS_FreeValue(ctx, desc);
    if (jsIsException(r)) return jsException();
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn wtgSelfSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return wtgCreateDataPropOrThrow(ctx, global, "self", wtgGetArg(argc, argv, 0));
}

@c fn wtgOriginGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const opaque_val = unsafe { JS_GetPropertyStr(ctx, global, "_opaqueSandbox") };
    if (jsIsException(opaque_val)) {
        wtgClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, opaque_val);
        if (jsToBool(ctx, opaque_val)) return jsNewString(ctx, "null");
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (wtgIsObj(loc)) {
        const orig = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
        if (!jsIsUndefined(orig)) {
            const s = wtgToJsString(ctx, orig);
            JS_FreeValue(ctx, orig);
            if (!jsIsException(s)) return s;
            wtgClearExc(ctx);
        } else {
            JS_FreeValue(ctx, orig);
        }
    }
    return jsNewString(ctx, "null");
}

@c fn wtgOriginSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return wtgCreateDataPropOrThrow(ctx, global, "origin", wtgGetArg(argc, argv, 0));
}

@c fn wtgNameGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, state, "val") };
}

@c fn wtgNameSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = unsafe { func_data[0] };
    const v = wtgGetArg(argc, argv, 0);
    const s = if (jsIsUndefined(v)) jsNewString(ctx, "undefined") else wtgToJsString(ctx, v);
    if (jsIsException(s)) return s;
    unsafe { * = JS_SetPropertyStr(ctx, state, "val", s); }
    return jsUndefined();
}

@c fn wtgGlobalCheckedWrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!wtgCheckGlobalThis(ctx, global, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const orig_fn = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_fn)) {
        return unsafe { JS_Call(ctx, orig_fn, global, argc, argv) };
    }
    return jsUndefined();
}

pub fn installGlobalReceiverChecks(ctx: *JSContext, global: JSValue) {
    if (wtgIsConfigurableOrMissing(ctx, global, global, "self")) {
        const g = JS_NewCFunction2(ctx, wtgSelfGet, "get self", 0, JS_CFUNC_generic, 0);
        const s = JS_NewCFunction2(ctx, wtgSelfSet, "set self", 1, JS_CFUNC_generic, 0);
        const atom = JS_NewAtom(ctx, "self");
        const r = JS_DefinePropertyGetSet(ctx, global, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (r < 0) wtgClearExc(ctx);
        JS_FreeAtom(ctx, atom);
    }

    if (wtgIsConfigurableOrMissing(ctx, global, global, "origin")) {
        const g = JS_NewCFunction2(ctx, wtgOriginGet, "get origin", 0, JS_CFUNC_generic, 0);
        const s = JS_NewCFunction2(ctx, wtgOriginSet, "set origin", 1, JS_CFUNC_generic, 0);
        const atom = JS_NewAtom(ctx, "origin");
        const r = JS_DefinePropertyGetSet(ctx, global, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (r < 0) wtgClearExc(ctx);
        JS_FreeAtom(ctx, atom);
    }

    if (wtgIsConfigurableOrMissing(ctx, global, global, "name")) {
        const cur_name = unsafe { JS_GetPropertyStr(ctx, global, "name") };
        const init_name = if (cur_name.tag == JS_TAG_STRING) cur_name else jsNewString(ctx, "");
        if (cur_name.tag != JS_TAG_STRING) JS_FreeValue(ctx, cur_name);
        const name_state = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, name_state, "val", init_name); }
        let ns_arr: [1]JSValue = [ name_state ];
        const g = unsafe { JS_NewCFunctionData2(ctx, wtgNameGet, "get name", 0, 0, 1, @ptrCast(&ns_arr[0])) };
        const s = unsafe { JS_NewCFunctionData2(ctx, wtgNameSet, "set name", 1, 0, 1, @ptrCast(&ns_arr[0])) };
        JS_FreeValue(ctx, name_state);
        const atom = JS_NewAtom(ctx, "name");
        const r = JS_DefinePropertyGetSet(ctx, global, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (r < 0) wtgClearExc(ctx);
        JS_FreeAtom(ctx, atom);
    }

    const orig_btoa = unsafe { JS_GetPropertyStr(ctx, global, "btoa") };
    if (JS_IsFunction(ctx, orig_btoa)) {
        let fd: [1]JSValue = [ orig_btoa ];
        const wrapped = unsafe { JS_NewCFunctionData2(ctx, wtgGlobalCheckedWrap, "btoa", 1, 0, 1, @ptrCast(&fd[0])) };
        wtgMarkNative(ctx, global, wrapped, "btoa");
        wtgSetGlobalAll(ctx, global, "btoa", wrapped);
        JS_FreeValue(ctx, wrapped);
    }
    JS_FreeValue(ctx, orig_btoa);

    const orig_atob = unsafe { JS_GetPropertyStr(ctx, global, "atob") };
    if (JS_IsFunction(ctx, orig_atob)) {
        let fd: [1]JSValue = [ orig_atob ];
        const wrapped = unsafe { JS_NewCFunctionData2(ctx, wtgGlobalCheckedWrap, "atob", 1, 0, 1, @ptrCast(&fd[0])) };
        wtgMarkNative(ctx, global, wrapped, "atob");
        wtgSetGlobalAll(ctx, global, "atob", wrapped);
        JS_FreeValue(ctx, wrapped);
    }
    JS_FreeValue(ctx, orig_atob);

    const orig_focus = unsafe { JS_GetPropertyStr(ctx, global, "focus") };
    let focus_fd: [1]JSValue = [ if (JS_IsFunction(ctx, orig_focus)) orig_focus else jsNull() ];
    const wrapped_focus = unsafe { JS_NewCFunctionData2(ctx, wtgGlobalCheckedWrap, "focus", 0, 0, 1, @ptrCast(&focus_fd[0])) };
    wtgMarkNative(ctx, global, wrapped_focus, "focus");
    wtgSetGlobalAll(ctx, global, "focus", wrapped_focus);
    JS_FreeValue(ctx, wrapped_focus);
    JS_FreeValue(ctx, orig_focus);

    const is_proxy_fn = JS_NewCFunction2(ctx, wtgIsProxyFn, "__capsurf_isProxy", 1, JS_CFUNC_generic, 0);
    wtgSetGlobalNonEnum(ctx, global, "__capsurf_isProxy", is_proxy_fn);
    JS_FreeValue(ctx, is_proxy_fn);

    const is_native_obj_fn = JS_NewCFunction2(ctx, wtgIsNativeObjFn, "__capsurf_isNativeObj", 1, JS_CFUNC_generic, 0);
    wtgSetGlobalNonEnum(ctx, global, "__capsurf_isNativeObj", is_native_obj_fn);
    JS_FreeValue(ctx, is_native_obj_fn);

    // Install [Replaceable] accessors, global receiver checks for accessors/ops,
    // WebIDL WindowProperties, resizable/growable AB checks, cross-realm DOM geometry,
    // unique accessor function objects, and immutable global prototype chain enforcement.
    const webidl_global_js =
        \\(function(g) {
        \\  function isGlobalThis(t) {
        \\    return t === undefined || t === null || t === g || t === g.window || t === g.globalThis;
        \\  }
        \\
        \\  // 1. Ensure DOMPointReadOnly, DOMPoint, DOMRectReadOnly, DOMRect, DOMQuad exist in this realm
        \\  if (typeof g.DOMPointReadOnly === "undefined") {
        \\    g.DOMPointReadOnly = function DOMPointReadOnly(x, y, z, w) {
        \\      if (!new.target) throw new g.TypeError("Illegal constructor");
        \\      this.x = x === undefined ? 0 : Number(x);
        \\      this.y = y === undefined ? 0 : Number(y);
        \\      this.z = z === undefined ? 0 : Number(z);
        \\      this.w = w === undefined ? 1 : Number(w);
        \\    };
        \\    g.DOMPointReadOnly.prototype.toJSON = function toJSON() {
        \\      if (!this || typeof this !== "object" || !("x" in this)) throw new g.TypeError("Illegal invocation");
        \\      var o = new g.Object();
        \\      o.x = this.x; o.y = this.y; o.z = this.z; o.w = this.w;
        \\      return o;
        \\    };
        \\  }
        \\  if (typeof g.DOMPoint === "undefined") {
        \\    g.DOMPoint = function DOMPoint(x, y, z, w) {
        \\      if (!new.target) throw new g.TypeError("Illegal constructor");
        \\      g.DOMPointReadOnly.call(this, x, y, z, w);
        \\    };
        \\    g.DOMPoint.prototype = Object.create(g.DOMPointReadOnly.prototype);
        \\    g.DOMPoint.prototype.constructor = g.DOMPoint;
        \\  }
        \\  if (typeof g.DOMRectReadOnly === "undefined") {
        \\    g.DOMRectReadOnly = function DOMRectReadOnly(x, y, width, height) {
        \\      if (!new.target) throw new g.TypeError("Illegal constructor");
        \\      this.x = x === undefined ? 0 : Number(x);
        \\      this.y = y === undefined ? 0 : Number(y);
        \\      this.width = width === undefined ? 0 : Number(width);
        \\      this.height = height === undefined ? 0 : Number(height);
        \\    };
        \\    Object.defineProperty(g.DOMRectReadOnly.prototype, "top", { get: function() { return Math.min(this.y, this.y + this.height); }, configurable: true });
        \\    Object.defineProperty(g.DOMRectReadOnly.prototype, "right", { get: function() { return Math.max(this.x, this.x + this.width); }, configurable: true });
        \\    Object.defineProperty(g.DOMRectReadOnly.prototype, "bottom", { get: function() { return Math.max(this.y, this.y + this.height); }, configurable: true });
        \\    Object.defineProperty(g.DOMRectReadOnly.prototype, "left", { get: function() { return Math.min(this.x, this.x + this.width); }, configurable: true });
        \\    g.DOMRectReadOnly.prototype.toJSON = function toJSON() {
        \\      if (!this || typeof this !== "object" || !("x" in this)) throw new g.TypeError("Illegal invocation");
        \\      var o = new g.Object();
        \\      o.x = this.x; o.y = this.y; o.width = this.width; o.height = this.height;
        \\      o.top = this.top; o.right = this.right; o.bottom = this.bottom; o.left = this.left;
        \\      return o;
        \\    };
        \\  }
        \\  if (typeof g.DOMRect === "undefined") {
        \\    g.DOMRect = function DOMRect(x, y, width, height) {
        \\      if (!new.target) throw new g.TypeError("Illegal constructor");
        \\      g.DOMRectReadOnly.call(this, x, y, width, height);
        \\    };
        \\    g.DOMRect.prototype = Object.create(g.DOMRectReadOnly.prototype);
        \\    g.DOMRect.prototype.constructor = g.DOMRect;
        \\  }
        \\  if (typeof g.DOMQuad === "undefined") {
        \\    g.DOMQuad = function DOMQuad(p1, p2, p3, p4) {
        \\      if (!new.target) throw new g.TypeError("Illegal constructor");
        \\      function mkPt(p, dx, dy) {
        \\        if (p && typeof p === "object") return new g.DOMPoint(p.x, p.y, p.z, p.w);
        \\        return new g.DOMPoint(dx, dy, 0, 1);
        \\      }
        \\      this.p1 = mkPt(p1, 0, 0);
        \\      this.p2 = mkPt(p2, 0, 0);
        \\      this.p3 = mkPt(p3, 0, 0);
        \\      this.p4 = mkPt(p4, 0, 0);
        \\    };
        \\    g.DOMQuad.prototype.toJSON = function toJSON() {
        \\      if (!this || typeof this !== "object" || !("p1" in this)) throw new g.TypeError("Illegal invocation");
        \\      var o = new g.Object();
        \\      o.p1 = this.p1; o.p2 = this.p2; o.p3 = this.p3; o.p4 = this.p4;
        \\      return o;
        \\    };
        \\  }
        \\
        \\  // 2. Document.prototype.body getter/setter `this` check & fullscreenEnabled [LegacyLenientSetter]
        \\  if (g.Document && g.Document.prototype) {
        \\    var bodyDesc = Object.getOwnPropertyDescriptor(g.Document.prototype, "body");
        \\    if (bodyDesc && bodyDesc.configurable && typeof bodyDesc.set === "function") {
        \\      var origBodyGet = typeof bodyDesc.get === "function" ? bodyDesc.get : null;
        \\      var origBodySet = bodyDesc.set;
        \\      var wrappedBodyGet = origBodyGet ? function() {
        \\        if (!this || typeof this !== "object" || Object.prototype.hasOwnProperty.call(this, "constructor") || !(this instanceof g.Document) || this.nodeType !== 9) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return origBodyGet.apply(this, arguments);
        \\      } : undefined;
        \\      if (wrappedBodyGet) {
        \\        try { Object.defineProperty(wrappedBodyGet, "name", { value: "get body", configurable: true }); } catch (e) {}
        \\      }
        \\      var wrappedBodySet = function(v) {
        \\        if (!this || typeof this !== "object" || Object.prototype.hasOwnProperty.call(this, "constructor") || !(this instanceof g.Document) || this.nodeType !== 9) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return origBodySet.apply(this, arguments);
        \\      };
        \\      try { Object.defineProperty(wrappedBodySet, "name", { value: "set body", configurable: true }); } catch (e) {}
        \\      Object.defineProperty(g.Document.prototype, "body", {
        \\        get: wrappedBodyGet,
        \\        set: wrappedBodySet,
        \\        enumerable: bodyDesc.enumerable !== false,
        \\        configurable: true
        \\      });
        \\    }
        \\    var fsDesc = Object.getOwnPropertyDescriptor(g.Document.prototype, "fullscreenEnabled");
        \\    if (!fsDesc || (fsDesc.configurable && !fsDesc.set)) {
        \\      var origFsGet = fsDesc && typeof fsDesc.get === "function" ? fsDesc.get : null;
        \\      var fsGet = function fullscreenEnabled() {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        if (this !== g.document && this._fullscreenEnabled === undefined && !this.defaultView) {
        \\          return false;
        \\        }
        \\        return origFsGet ? origFsGet.call(this) : false;
        \\      };
        \\      var fsSet = function fullscreenEnabled(v) {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return undefined;
        \\      };
        \\      try { Object.defineProperty(fsGet, "name", { value: "get fullscreenEnabled", configurable: true }); } catch (e) {}
        \\      try { Object.defineProperty(fsSet, "name", { value: "set fullscreenEnabled", configurable: true }); } catch (e) {}
        \\      try {
        \\        Object.defineProperty(g.Document.prototype, "fullscreenEnabled", {
        \\          get: fsGet,
        \\          set: fsSet,
        \\          enumerable: fsDesc ? fsDesc.enumerable : true,
        \\          configurable: true
        \\        });
        \\      } catch (e) {}
        \\    }
        \\    var fsStateDesc = Object.getOwnPropertyDescriptor(g.Document.prototype, "fullscreen");
        \\    if (!fsStateDesc || (fsStateDesc.configurable && !fsStateDesc.set)) {
        \\      var origFsStateGet = fsStateDesc && typeof fsStateDesc.get === "function" ? fsStateDesc.get : null;
        \\      var fsStateGet = function fullscreen() {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return origFsStateGet ? origFsStateGet.call(this) : false;
        \\      };
        \\      var fsStateSet = function fullscreen(v) {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return undefined;
        \\      };
        \\      try { Object.defineProperty(fsStateGet, "name", { value: "get fullscreen", configurable: true }); } catch (e) {}
        \\      try { Object.defineProperty(fsStateSet, "name", { value: "set fullscreen", configurable: true }); } catch (e) {}
        \\      try {
        \\        Object.defineProperty(g.Document.prototype, "fullscreen", {
        \\          get: fsStateGet,
        \\          set: fsStateSet,
        \\          enumerable: fsStateDesc ? fsStateDesc.enumerable : true,
        \\          configurable: true
        \\        });
        \\      } catch (e) {}
        \\    }
        \\    var fsElDesc = Object.getOwnPropertyDescriptor(g.Document.prototype, "fullscreenElement");
        \\    if (!fsElDesc || (fsElDesc.configurable && !fsElDesc.set)) {
        \\      var origFsElGet = fsElDesc && typeof fsElDesc.get === "function" ? fsElDesc.get : null;
        \\      var fsElGet = function fullscreenElement() {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return origFsElGet ? origFsElGet.call(this) : null;
        \\      };
        \\      var fsElSet = function fullscreenElement(v) {
        \\        if (!this || typeof this !== "object" || !(this instanceof g.Document)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\        return undefined;
        \\      };
        \\      try { Object.defineProperty(fsElGet, "name", { value: "get fullscreenElement", configurable: true }); } catch (e) {}
        \\      try { Object.defineProperty(fsElSet, "name", { value: "set fullscreenElement", configurable: true }); } catch (e) {}
        \\      try {
        \\        Object.defineProperty(g.Document.prototype, "fullscreenElement", {
        \\          get: fsElGet,
        \\          set: fsElSet,
        \\          enumerable: fsElDesc ? fsElDesc.enumerable : true,
        \\          configurable: true
        \\        });
        \\      } catch (e) {}
        \\    }
        \\  }
        \\
        \\  // 3. DOMParser new.target.prototype support (subclassing & cross-realm NewTarget)
        \\  if (typeof g.DOMParser === "function" && !g.DOMParser.__capsurfWrapped) {
        \\    var OrigDOMParser = g.DOMParser;
        \\    var WrappedDOMParser = function DOMParser() {
        \\      if (!new.target) {
        \\        throw new g.TypeError("Failed to construct 'DOMParser': Please use the 'new' operator.");
        \\      }
        \\      var inst = new OrigDOMParser();
        \\      var proto = new.target.prototype;
        \\      if (proto && (typeof proto === "object" || typeof proto === "function")) {
        \\        Object.setPrototypeOf(inst, proto);
        \\      } else if (typeof new.target === "function") {
        \\        try {
        \\          var ntProto = Object.getPrototypeOf(new.target);
        \\          var fnCtor = ntProto && ntProto.constructor;
        \\          if (typeof fnCtor === "function") {
        \\            var rProto = fnCtor("return typeof DOMParser === 'function' ? DOMParser.prototype : null")();
        \\            if (rProto && typeof rProto === "object") Object.setPrototypeOf(inst, rProto);
        \\          }
        \\        } catch (e) {}
        \\      }
        \\      return inst;
        \\    };
        \\    WrappedDOMParser.__capsurfWrapped = true;
        \\    try {
        \\      Object.defineProperty(WrappedDOMParser, "prototype", {
        \\        value: OrigDOMParser.prototype, writable: false, enumerable: false, configurable: false
        \\      });
        \\      Object.defineProperty(OrigDOMParser.prototype, "constructor", {
        \\        value: WrappedDOMParser, writable: true, enumerable: false, configurable: true
        \\      });
        \\      Object.setPrototypeOf(WrappedDOMParser, Object.getPrototypeOf(OrigDOMParser));
        \\      Object.defineProperty(g, "DOMParser", {
        \\        value: WrappedDOMParser, writable: true, enumerable: false, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\
        \\  // 4. Resizable ArrayBuffer & Growable SharedArrayBuffer checks
        \\  function isResizableOrGrowableViewOrBuf(v) {
        \\    if (!v || typeof v !== "object") return false;
        \\    if (v.resizable || v.growable) return true;
        \\    if (typeof ArrayBuffer !== "undefined" && ArrayBuffer.isView(v) && v.buffer) {
        \\      return !!(v.buffer.resizable || v.buffer.growable);
        \\    }
        \\    return false;
        \\  }
        \\  if (typeof g.SharedArrayBuffer === "function" && !g.SharedArrayBuffer.__capsurfWrapped) {
        \\    var OrigSAB = g.SharedArrayBuffer;
        \\    var WrappedSAB = function SharedArrayBuffer(len, opts) {
        \\      if (!new.target) throw new g.TypeError("Constructor SharedArrayBuffer requires 'new'");
        \\      if (opts && typeof opts === "object" && opts.maxByteLength !== undefined) {
        \\        try {
        \\          return Reflect.construct(OrigSAB, arguments, new.target);
        \\        } catch (e) {
        \\          var ab = new g.ArrayBuffer(len, opts);
        \\          try {
        \\            Object.defineProperty(ab, "growable", { get: function() { return true; }, configurable: true });
        \\          } catch (e2) {}
        \\          return ab;
        \\        }
        \\      }
        \\      return Reflect.construct(OrigSAB, arguments, new.target);
        \\    };
        \\    WrappedSAB.__capsurfWrapped = true;
        \\    WrappedSAB.prototype = OrigSAB.prototype;
        \\    try {
        \\      Object.defineProperty(OrigSAB.prototype, "constructor", {
        \\        value: WrappedSAB, writable: true, enumerable: false, configurable: true
        \\      });
        \\      Object.setPrototypeOf(WrappedSAB, Object.getPrototypeOf(OrigSAB));
        \\      Object.defineProperty(g, "SharedArrayBuffer", {
        \\        value: WrappedSAB, writable: true, enumerable: false, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\  if (typeof g.Response === "function" && !g.Response.__capsurfWrapped) {
        \\    var OrigResp = g.Response;
        \\    var WrappedResp = function Response(body, init) {
        \\      if (!new.target) throw new g.TypeError("Failed to construct 'Response': Please use the 'new' operator.");
        \\      if (isResizableOrGrowableViewOrBuf(body)) {
        \\        throw new g.TypeError("Failed to construct 'Response': Resizable ArrayBuffer is not allowed.");
        \\      }
        \\      return Reflect.construct(OrigResp, arguments, new.target);
        \\    };
        \\    WrappedResp.__capsurfWrapped = true;
        \\    WrappedResp.prototype = OrigResp.prototype;
        \\    try {
        \\      Object.defineProperty(OrigResp.prototype, "constructor", {
        \\        value: WrappedResp, writable: true, enumerable: false, configurable: true
        \\      });
        \\      Object.setPrototypeOf(WrappedResp, Object.getPrototypeOf(OrigResp));
        \\      ["error", "redirect", "json"].forEach(function(k) {
        \\        if (typeof OrigResp[k] === "function") {
        \\          Object.defineProperty(WrappedResp, k, {
        \\            value: OrigResp[k], writable: true, enumerable: true, configurable: true
        \\          });
        \\        }
        \\      });
        \\      Object.defineProperty(g, "Response", {
        \\        value: WrappedResp, writable: true, enumerable: false, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\  if (typeof g.FetchLaterResult === "undefined") {
        \\    var FetchLaterResult = function FetchLaterResult() {
        \\      throw new g.TypeError("Illegal constructor");
        \\    };
        \\    try {
        \\      Object.defineProperty(FetchLaterResult.prototype, "activated", {
        \\        get: function activated() {
        \\          if (!(this instanceof FetchLaterResult)) {
        \\            throw new g.TypeError("Illegal invocation");
        \\          }
        \\          return false;
        \\        },
        \\        enumerable: true,
        \\        configurable: true
        \\      });
        \\      Object.defineProperty(FetchLaterResult.prototype, Symbol.toStringTag, {
        \\        value: "FetchLaterResult", writable: false, enumerable: false, configurable: true
        \\      });
        \\      Object.defineProperty(FetchLaterResult, "prototype", {
        \\        value: FetchLaterResult.prototype, writable: false, enumerable: false, configurable: false
        \\      });
        \\      Object.defineProperty(g, "FetchLaterResult", {
        \\        value: FetchLaterResult, writable: true, enumerable: false, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\  if (typeof g.Sanitizer === "undefined") {
        \\    var Sanitizer = function Sanitizer() {
        \\      if (!new.target) {
        \\        throw new g.TypeError("Failed to construct 'Sanitizer': Please use the 'new' operator.");
        \\      }
        \\      if (arguments.length > 0 && arguments[0] !== undefined) {
        \\        var cfg = arguments[0];
        \\        if (typeof cfg === "string") {
        \\          if (cfg !== "default") {
        \\            throw new g.TypeError("Failed to construct 'Sanitizer': The provided value '" + cfg + "' is not a valid enum value of type SanitizerPresets.");
        \\          }
        \\        } else if (cfg !== null && typeof cfg !== "object") {
        \\          throw new g.TypeError("Failed to construct 'Sanitizer': The provided value is not of type '(SanitizerConfig or SanitizerPresets)'.");
        \\        }
        \\      }
        \\    };
        \\    try {
        \\      var sanProto = Sanitizer.prototype;
        \\      var sanCheckThis = function (self) {
        \\        if (!(self instanceof Sanitizer)) {
        \\          throw new g.TypeError("Illegal invocation");
        \\        }
        \\      };
        \\      var defineSanMethod = function (name, fn) {
        \\        Object.defineProperty(sanProto, name, {
        \\          value: fn, writable: true, enumerable: true, configurable: true
        \\        });
        \\      };
        \\      defineSanMethod("get", function get() {
        \\        sanCheckThis(this);
        \\        return {};
        \\      });
        \\      defineSanMethod("allowElement", function allowElement(element) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'allowElement' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("removeElement", function removeElement(element) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'removeElement' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("replaceElementWithChildren", function replaceElementWithChildren(element) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'replaceElementWithChildren' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("allowProcessingInstruction", function allowProcessingInstruction(pi) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'allowProcessingInstruction' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("removeProcessingInstruction", function removeProcessingInstruction(pi) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'removeProcessingInstruction' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("allowAttribute", function allowAttribute(attribute) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'allowAttribute' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("removeAttribute", function removeAttribute(attribute) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'removeAttribute' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("setComments", function setComments(allow) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'setComments' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("setDataAttributes", function setDataAttributes(allow) {
        \\        sanCheckThis(this);
        \\        if (arguments.length < 1) throw new g.TypeError("Failed to execute 'setDataAttributes' on 'Sanitizer': 1 argument required, but only 0 present.");
        \\        return false;
        \\      });
        \\      defineSanMethod("removeUnsafe", function removeUnsafe() {
        \\        sanCheckThis(this);
        \\        return false;
        \\      });
        \\      Object.defineProperty(sanProto, Symbol.toStringTag, {
        \\        value: "Sanitizer", writable: false, enumerable: false, configurable: true
        \\      });
        \\      Object.defineProperty(Sanitizer, "prototype", {
        \\        value: sanProto, writable: false, enumerable: false, configurable: false
        \\      });
        \\      Object.defineProperty(g, "Sanitizer", {
        \\        value: Sanitizer, writable: true, enumerable: false, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\  if (typeof g.fetchLater === "undefined") {
        \\    var fetchLater = function fetchLater(input) {
        \\      if (this != null && this !== g) {
        \\        throw new g.TypeError("Illegal invocation");
        \\      }
        \\      if (arguments.length < 1) {
        \\        throw new g.TypeError("Failed to execute 'fetchLater': 1 argument required, but only 0 present.");
        \\      }
        \\      var res = Object.create(g.FetchLaterResult.prototype);
        \\      return res;
        \\    };
        \\    try {
        \\      Object.defineProperty(g, "fetchLater", {
        \\        value: fetchLater, writable: true, enumerable: true, configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\  if (g.TextEncoder && g.TextEncoder.prototype && typeof g.TextEncoder.prototype.encodeInto === "function") {
        \\    var origEncodeInto = g.TextEncoder.prototype.encodeInto;
        \\    if (!origEncodeInto.__capsurfWrapped) {
        \\      var wrappedEncodeInto = function encodeInto(src, dest) {
        \\        if (isResizableOrGrowableViewOrBuf(dest)) {
        \\          throw new g.TypeError("Failed to execute 'encodeInto' on 'TextEncoder': Resizable ArrayBuffer is not allowed.");
        \\        }
        \\        return origEncodeInto.apply(this, arguments);
        \\      };
        \\      wrappedEncodeInto.__capsurfWrapped = true;
        \\      try {
        \\        Object.defineProperty(g.TextEncoder.prototype, "encodeInto", {
        \\          value: wrappedEncodeInto, writable: true, enumerable: true, configurable: true
        \\        });
        \\      } catch (e) {}
        \\    }
        \\  }
        \\
        \\  // 5. WindowProperties named properties object (WebIDL 3.8.2) & iframe realm isolation
        \\  function createWindowPropertiesProxy(win, eventTargetProto) {
        \\    var wpTarget = Object.create(eventTargetProto);
        \\    Object.defineProperty(wpTarget, Symbol.toStringTag, {
        \\      value: "WindowProperties", writable: false, enumerable: false, configurable: true
        \\    });
        \\    function isShadowedOnProto(prop) {
        \\      for (var p = eventTargetProto; p; p = Object.getPrototypeOf(p)) {
        \\        if (Object.prototype.hasOwnProperty.call(p, prop)) return true;
        \\      }
        \\      return false;
        \\    }
        \\    function resolveNamedProp(prop) {
        \\      if (typeof prop !== "string" || prop === "") return { found: false };
        \\      if (prop.charCodeAt(0) === 95 && (prop === "_frameElement" || prop.indexOf("__capsurf_") === 0)) return { found: false };
        \\      if (isShadowedOnProto(prop)) return { found: false };
        \\      var doc = win.document;
        \\      if (!doc || typeof doc.querySelectorAll !== "function") return { found: false };
        \\      var matches = null;
        \\      try {
        \\        var esc = prop.replace(/\\/g, "\\\\").replace(/"/g, '\\"');
        \\        if (prop.indexOf("\n") === -1 && prop.indexOf("\r") === -1) {
        \\          var sel = '[id="' + esc + '"],iframe[name="' + esc + '"],form[name="' + esc + '"],embed[name="' + esc + '"],img[name="' + esc + '"],object[name="' + esc + '"],applet[name="' + esc + '"]';
        \\          matches = doc.querySelectorAll(sel);
        \\        }
        \\      } catch (e) {
        \\        matches = null;
        \\      }
        \\      if (matches !== null) {
        \\        if (matches.length === 0) return { found: false };
        \\        var m0 = matches[0];
        \\        if (!m0) return { found: false };
        \\        var mtag = m0.tagName;
        \\        var mNamed = (mtag === "IFRAME" || mtag === "FORM" || mtag === "EMBED" || mtag === "IMG" || mtag === "OBJECT" || mtag === "APPLET") &&
        \\          typeof m0.getAttribute === "function" && m0.getAttribute("name") === prop;
        \\        if (mNamed && mtag === "IFRAME" && m0.contentWindow) return { found: true, value: m0.contentWindow };
        \\        return { found: true, value: m0 };
        \\      }
        \\      var all = doc.querySelectorAll("*");
        \\      for (var i = 0; i < all.length; i++) {
        \\        var el = all[i];
        \\        if (!el) continue;
        \\        var tag = el.tagName;
        \\        var isNamed = (tag === "IFRAME" || tag === "FORM" || tag === "EMBED" || tag === "IMG" || tag === "OBJECT" || tag === "APPLET") &&
        \\          typeof el.getAttribute === "function" && el.getAttribute("name") === prop;
        \\        if (isNamed) {
        \\          if (tag === "IFRAME" && el.contentWindow) return { found: true, value: el.contentWindow };
        \\          return { found: true, value: el };
        \\        }
        \\        var elId = el.id || (typeof el.getAttribute === "function" ? el.getAttribute("id") : "");
        \\        if (elId === prop) {
        \\          return { found: true, value: el };
        \\        }
        \\      }
        \\      return { found: false };
        \\    }
        \\    var wpProxy = new Proxy(wpTarget, {
        \\      getPrototypeOf: function() { return eventTargetProto; },
        \\      setPrototypeOf: function(t, proto) { return proto === eventTargetProto; },
        \\      isExtensible: function() { return true; },
        \\      preventExtensions: function() { return false; },
        \\      getOwnPropertyDescriptor: function(t, prop) {
        \\        if (prop === Symbol.toStringTag) return Object.getOwnPropertyDescriptor(t, prop);
        \\        var res = resolveNamedProp(prop);
        \\        if (res.found) return { value: res.value, writable: true, enumerable: false, configurable: true };
        \\        return undefined;
        \\      },
        \\      defineProperty: function() { return false; },
        \\      deleteProperty: function() { return false; },
        \\      ownKeys: function() { return [Symbol.toStringTag]; },
        \\      has: function(t, prop) {
        \\        if (prop === Symbol.toStringTag) return true;
        \\        if (resolveNamedProp(prop).found) return true;
        \\        return prop in eventTargetProto;
        \\      },
        \\      get: function(t, prop, receiver) {
        \\        if (prop === Symbol.toStringTag) return "WindowProperties";
        \\        var res = resolveNamedProp(prop);
        \\        if (res.found) return res.value;
        \\        return Reflect.get(eventTargetProto, prop, receiver);
        \\      },
        \\      set: function(t, prop, value, receiver) {
        \\        if (receiver === wpProxy) return false;
        \\        return Reflect.set(eventTargetProto, prop, value, receiver);
        \\      }
        \\    });
        \\    return wpProxy;
        \\  }
        \\
        \\  if (g.Window && g.Window.prototype && g.EventTarget && g.EventTarget.prototype) {
        \\    var curWinProtoParent = Object.getPrototypeOf(g.Window.prototype);
        \\    if (curWinProtoParent === g.EventTarget.prototype || (curWinProtoParent && curWinProtoParent[Symbol.toStringTag] === "WindowProperties")) {
        \\      var wp = createWindowPropertiesProxy(g, g.EventTarget.prototype);
        \\      try { Object.setPrototypeOf(g.Window.prototype, wp); } catch (e) {}
        \\    }
        \\  }
        \\
        \\  function fixIframeLoadedContent(win) {
        \\    if (!win || (typeof win !== "object" && typeof win !== "function")) return;
        \\    var FrameErr = win.TypeError || g.TypeError;
        \\    if (win.document && typeof win.document === "object") {
        \\      try {
        \\        var hdDesc = Object.getOwnPropertyDescriptor(win.document, "head");
        \\        if (hdDesc && hdDesc.configurable && ("value" in hdDesc || typeof hdDesc.get === "function")) {
        \\          var hdVal = hdDesc.value;
        \\          var hdOrigGet = hdDesc.get;
        \\          var targetDoc = win.document;
        \\          Object.defineProperty(win.document, "head", {
        \\            get: function head() {
        \\              if (this !== targetDoc) throw new FrameErr("Illegal invocation");
        \\              return hdOrigGet ? hdOrigGet.call(this) : hdVal;
        \\            },
        \\            enumerable: hdDesc.enumerable,
        \\            configurable: true
        \\          });
        \\        } else if (!hdDesc) {
        \\          var docProto = Object.getPrototypeOf(win.document);
        \\          if (docProto && !docProto.__capsurfHeadWrapped) {
        \\            docProto.__capsurfHeadWrapped = true;
        \\            wrapProtoRealmErrors(docProto, ["head"], false);
        \\          }
        \\        }
        \\        if (typeof win.document.createElement === "function") {
        \\          var sampleDiv = win.document.createElement("div");
        \\          var divProto = sampleDiv ? Object.getPrototypeOf(sampleDiv) : null;
        \\          if (divProto && divProto !== g.HTMLElement.prototype && !divProto.__capsurfWrapped) {
        \\            divProto.__capsurfWrapped = true;
        \\            wrapProtoRealmErrors(divProto, ["title", "hidden", "onclick", "click", "innerHTML", "remove"], false);
        \\            if (!("hidden" in divProto)) {
        \\              Object.defineProperty(divProto, "hidden", {
        \\                get: function hidden() {
        \\                  if (isInvalidDomThis(this, false)) throw new FrameErr("Illegal invocation");
        \\                  return this.hasAttribute ? this.hasAttribute("hidden") : false;
        \\                },
        \\                set: function hidden(v) {
        \\                  if (isInvalidDomThis(this, false)) throw new FrameErr("Illegal invocation");
        \\                  if (v) { if (this.setAttribute) this.setAttribute("hidden", ""); }
        \\                  else { if (this.removeAttribute) this.removeAttribute("hidden"); }
        \\                },
        \\                enumerable: true,
        \\                configurable: true
        \\              });
        \\            }
        \\          }
        \\        }
        \\      } catch (e) {}
        \\    }
        \\    if (win.text && typeof win.text === "object") {
        \\      try {
        \\        var ntDesc = Object.getOwnPropertyDescriptor(win.text, "nodeType");
        \\        if (ntDesc && ntDesc.configurable && ("value" in ntDesc || typeof ntDesc.get === "function")) {
        \\          var ntVal = ntDesc.value;
        \\          var ntOrigGet = ntDesc.get;
        \\          var targetText = win.text;
        \\          Object.defineProperty(win.text, "nodeType", {
        \\            get: function nodeType() {
        \\              if (this !== targetText) throw new FrameErr("Illegal invocation");
        \\              return ntOrigGet ? ntOrigGet.call(this) : ntVal;
        \\            },
        \\            enumerable: ntDesc.enumerable,
        \\            configurable: true
        \\          });
        \\        } else if (!ntDesc) {
        \\          var textProto = Object.getPrototypeOf(win.text);
        \\          if (textProto && !textProto.__capsurfNtWrapped) {
        \\            textProto.__capsurfNtWrapped = true;
        \\            wrapProtoRealmErrors(textProto, ["nodeType"], false);
        \\          }
        \\        }
        \\      } catch (e) {}
        \\    }
        \\  }
        \\
        \\  function fixIframeWindow(win) {
        \\    if (!win || (typeof win !== "object" && typeof win !== "function")) return;
        \\    fixIframeLoadedContent(win);
        \\    if (win.__capsurfWinFixed) return;
        \\    try { win.__capsurfWinFixed = true; } catch (e) {}
        \\    if (typeof win.DOMParser === "function" && !win.DOMParser.__capsurfNewTargetFixed) {
        \\      var OrigFrameDP = win.DOMParser;
        \\      var FixedFrameDP = function DOMParser() {
        \\        if (!new.target) {
        \\          throw new g.TypeError("Failed to construct 'DOMParser': Please use the 'new' operator.");
        \\        }
        \\        var inst = new OrigFrameDP();
        \\        var proto = new.target.prototype;
        \\        if (proto && (typeof proto === "object" || typeof proto === "function")) {
        \\          Object.setPrototypeOf(inst, proto);
        \\        } else if (typeof new.target === "function") {
        \\          try {
        \\            var ntProto = Object.getPrototypeOf(new.target);
        \\            var fnCtor = ntProto && ntProto.constructor;
        \\            if (typeof fnCtor === "function") {
        \\              var rProto = fnCtor("return typeof DOMParser === 'function' ? DOMParser.prototype : null")();
        \\              if (rProto && typeof rProto === "object") Object.setPrototypeOf(inst, rProto);
        \\            }
        \\          } catch (e) {}
        \\        }
        \\        return inst;
        \\      };
        \\      FixedFrameDP.__capsurfNewTargetFixed = true;
        \\      try {
        \\        Object.defineProperty(FixedFrameDP, "prototype", {
        \\          value: OrigFrameDP.prototype, writable: false, enumerable: false, configurable: false
        \\        });
        \\        Object.setPrototypeOf(FixedFrameDP, Object.getPrototypeOf(OrigFrameDP));
        \\        win.DOMParser = FixedFrameDP;
        \\      } catch (e) {}
        \\    }
        \\    if (!win.__capsurfWpIsolated && g.Window && g.Window.prototype && g.EventTarget && g.EventTarget.prototype) {
        \\      win.__capsurfWpIsolated = true;
        \\      try {
        \\        win.__capsurfObjProtoSnap = new Set(Object.getOwnPropertyNames(Object.prototype));
        \\        var winETProto = Object.create((win.Object && win.Object.prototype) || Object.prototype);
        \\        var etKeys = Object.getOwnPropertyNames(g.EventTarget.prototype);
        \\        for (var ei = 0; ei < etKeys.length; ei++) {
        \\          var ek = etKeys[ei];
        \\          if (ek === "constructor") continue;
        \\          var ed = Object.getOwnPropertyDescriptor(g.EventTarget.prototype, ek);
        \\          if (ed) Object.defineProperty(winETProto, ek, ed);
        \\        }
        \\        var winET = function EventTarget() {
        \\          return Reflect.construct(g.EventTarget, arguments, new.target || winET);
        \\        };
        \\        Object.defineProperty(winETProto, "constructor", { value: winET, writable: true, enumerable: false, configurable: true });
        \\        winET.prototype = winETProto;
        \\        Object.setPrototypeOf(winET, Object.getPrototypeOf(g.EventTarget));
        \\        var winWp = createWindowPropertiesProxy(win, winETProto);
        \\        var winWinProto = Object.create(winWp);
        \\        var winWin = function Window() {
        \\          throw new g.TypeError("Illegal constructor");
        \\        };
        \\        Object.defineProperty(winWinProto, "constructor", { value: winWin, writable: true, enumerable: false, configurable: true });
        \\        winWin.prototype = winWinProto;
        \\        Object.setPrototypeOf(winWin, Object.getPrototypeOf(g.Window));
        \\        win.EventTarget = winET;
        \\        win.Window = winWin;
        \\      } catch (e) {}
        \\    }
        \\    // Cross-realm DOM geometry (DOMPointReadOnly, DOMPoint, DOMRectReadOnly, DOMRect, DOMQuad)
        \\    var FrameObj = win.Object || g.Object;
        \\    var FrameErr = win.TypeError || g.TypeError;
        \\    if (typeof win.DOMPointReadOnly === "undefined") {
        \\      win.DOMPointReadOnly = function DOMPointReadOnly(x, y, z, w) {
        \\        if (!new.target) throw new FrameErr("Illegal constructor");
        \\        this.x = x === undefined ? 0 : Number(x);
        \\        this.y = y === undefined ? 0 : Number(y);
        \\        this.z = z === undefined ? 0 : Number(z);
        \\        this.w = w === undefined ? 1 : Number(w);
        \\      };
        \\      win.DOMPointReadOnly.prototype.toJSON = function toJSON() {
        \\        if (!this || typeof this !== "object" || !("x" in this)) throw new FrameErr("Illegal invocation");
        \\        var o = new FrameObj();
        \\        o.x = this.x; o.y = this.y; o.z = this.z; o.w = this.w;
        \\        return o;
        \\      };
        \\    }
        \\    if (typeof win.DOMPoint === "undefined") {
        \\      win.DOMPoint = function DOMPoint(x, y, z, w) {
        \\        if (!new.target) throw new FrameErr("Illegal constructor");
        \\        win.DOMPointReadOnly.call(this, x, y, z, w);
        \\      };
        \\      win.DOMPoint.prototype = Object.create(win.DOMPointReadOnly.prototype);
        \\      win.DOMPoint.prototype.constructor = win.DOMPoint;
        \\    }
        \\    if (typeof win.DOMRectReadOnly === "undefined") {
        \\      win.DOMRectReadOnly = function DOMRectReadOnly(x, y, width, height) {
        \\        if (!new.target) throw new FrameErr("Illegal constructor");
        \\        this.x = x === undefined ? 0 : Number(x);
        \\        this.y = y === undefined ? 0 : Number(y);
        \\        this.width = width === undefined ? 0 : Number(width);
        \\        this.height = height === undefined ? 0 : Number(height);
        \\      };
        \\      Object.defineProperty(win.DOMRectReadOnly.prototype, "top", { get: function() { return Math.min(this.y, this.y + this.height); }, configurable: true });
        \\      Object.defineProperty(win.DOMRectReadOnly.prototype, "right", { get: function() { return Math.max(this.x, this.x + this.width); }, configurable: true });
        \\      Object.defineProperty(win.DOMRectReadOnly.prototype, "bottom", { get: function() { return Math.max(this.y, this.y + this.height); }, configurable: true });
        \\      Object.defineProperty(win.DOMRectReadOnly.prototype, "left", { get: function() { return Math.min(this.x, this.x + this.width); }, configurable: true });
        \\      win.DOMRectReadOnly.prototype.toJSON = function toJSON() {
        \\        if (!this || typeof this !== "object" || !("x" in this)) throw new FrameErr("Illegal invocation");
        \\        var o = new FrameObj();
        \\        o.x = this.x; o.y = this.y; o.width = this.width; o.height = this.height;
        \\        o.top = this.top; o.right = this.right; o.bottom = this.bottom; o.left = this.left;
        \\        return o;
        \\      };
        \\    }
        \\    if (typeof win.DOMRect === "undefined") {
        \\      win.DOMRect = function DOMRect(x, y, width, height) {
        \\        if (!new.target) throw new FrameErr("Illegal constructor");
        \\        win.DOMRectReadOnly.call(this, x, y, width, height);
        \\      };
        \\      win.DOMRect.prototype = Object.create(win.DOMRectReadOnly.prototype);
        \\      win.DOMRect.prototype.constructor = win.DOMRect;
        \\    }
        \\    if (typeof win.DOMQuad === "undefined") {
        \\      win.DOMQuad = function DOMQuad(p1, p2, p3, p4) {
        \\        if (!new.target) throw new FrameErr("Illegal constructor");
        \\        function mkPt(p, dx, dy) {
        \\          if (p && typeof p === "object") return new win.DOMPoint(p.x, p.y, p.z, p.w);
        \\          return new win.DOMPoint(dx, dy, 0, 1);
        \\        }
        \\        this.p1 = mkPt(p1, 0, 0);
        \\        this.p2 = mkPt(p2, 0, 0);
        \\        this.p3 = mkPt(p3, 0, 0);
        \\        this.p4 = mkPt(p4, 0, 0);
        \\      };
        \\      win.DOMQuad.prototype.toJSON = function toJSON() {
        \\        if (!this || typeof this !== "object" || !("p1" in this)) throw new FrameErr("Illegal invocation");
        \\        var o = new FrameObj();
        \\        o.p1 = this.p1; o.p2 = this.p2; o.p3 = this.p3; o.p4 = this.p4;
        \\        return o;
        \\      };
        \\    }
        \\    // Global implicit `this` checks on iframe contentWindow
        \\    if (!win.__capsurfGlobalThisChecked) {
        \\      win.__capsurfGlobalThisChecked = true;
        \\      function isWinGlobalThis(t) {
        \\        return t === undefined || t === null || t === win;
        \\      }
        \\      var winReplaceables = [
        \\        "parent", "innerWidth", "innerHeight", "outerWidth", "outerHeight",
        \\        "screen", "length", "event", "scrollX", "scrollY",
        \\        "pageXOffset", "pageYOffset", "screenLeft", "screenTop", "screenX", "screenY",
        \\        "self"
        \\      ];
        \\      for (var wri = 0; wri < winReplaceables.length; wri++) {
        \\        (function(propName) {
        \\          var desc = Object.getOwnPropertyDescriptor(win, propName);
        \\          if (!desc) {
        \\            var holder = Object.getPrototypeOf(win);
        \\            while (holder && !desc) {
        \\              desc = Object.getOwnPropertyDescriptor(holder, propName);
        \\              holder = Object.getPrototypeOf(holder);
        \\            }
        \\          }
        \\          if (desc && desc.configurable === false) return;
        \\          var origGet = desc && typeof desc.get === "function" ? desc.get : null;
        \\          var initVal = desc && "value" in desc ? desc.value : (origGet ? undefined : win[propName]);
        \\          try {
        \\            Object.defineProperty(win, propName, {
        \\              get: function() {
        \\                "use strict";
        \\                if (!isWinGlobalThis(this)) throw new FrameErr("Illegal invocation");
        \\                return origGet ? origGet.call(win) : initVal;
        \\              },
        \\              set: function(v) {
        \\                "use strict";
        \\                if (!isWinGlobalThis(this)) throw new FrameErr("Illegal invocation");
        \\                Object.defineProperty(win, propName, { value: v, writable: true, enumerable: true, configurable: true });
        \\              },
        \\              enumerable: true,
        \\              configurable: true
        \\            });
        \\          } catch (e) {}
        \\        })(winReplaceables[wri]);
        \\      }
        \\      var winCheckedAccessors = [
        \\        "window", "document", "navigator", "onerror", "onoffline", "ononline",
        \\        "history", "status", "onclick", "name", "origin",
        \\        "frames", "top", "closed", "opener", "frameElement",
        \\        "customElements", "performance", "crypto", "localStorage",
        \\        "sessionStorage", "indexedDB", "visualViewport"
        \\      ];
        \\      var winWritableFallback = { status: true, onclick: true, name: true, onerror: true, onoffline: true, ononline: true, opener: true };
        \\      for (var wai = 0; wai < winCheckedAccessors.length; wai++) {
        \\        (function(propName) {
        \\          var desc = Object.getOwnPropertyDescriptor(win, propName);
        \\          if (!desc) {
        \\            var holder = Object.getPrototypeOf(win);
        \\            while (holder && !desc) {
        \\              desc = Object.getOwnPropertyDescriptor(holder, propName);
        \\              holder = Object.getPrototypeOf(holder);
        \\            }
        \\          }
        \\          if (desc && desc.configurable === false) return;
        \\          var origGet = desc && typeof desc.get === "function" ? desc.get : null;
        \\          var origSet = desc && typeof desc.set === "function" ? desc.set : null;
        \\          var hasVal = desc && ("value" in desc);
        \\          var stored = hasVal ? desc.value : (desc ? undefined : (propName === "history" ? g.history : (propName === "status" || propName === "name" ? "" : (propName === "onclick" ? null : win[propName]))));
        \\          var writable = origSet || (hasVal && desc.writable) || (!desc && !!winWritableFallback[propName]);
        \\          try {
        \\            Object.defineProperty(win, propName, {
        \\              get: function() {
        \\                "use strict";
        \\                if (!isWinGlobalThis(this)) throw new FrameErr("Illegal invocation");
        \\                return origGet ? origGet.call(win) : stored;
        \\              },
        \\              set: writable ? function(v) {
        \\                "use strict";
        \\                if (!isWinGlobalThis(this)) throw new FrameErr("Illegal invocation");
        \\                if (origSet) origSet.call(win, v);
        \\                else stored = v;
        \\              } : undefined,
        \\              enumerable: desc ? desc.enumerable : true,
        \\              configurable: true
        \\            });
        \\          } catch (e) {}
        \\        })(winCheckedAccessors[wai]);
        \\      }
        \\      if (typeof win.focus !== "function") {
        \\        win.focus = function focus() {
        \\          var fe = win.frameElement;
        \\          if (!fe && g.document && typeof g.document.querySelectorAll === "function") {
        \\            var ifs = g.document.querySelectorAll("iframe");
        \\            for (var ii = 0; ii < ifs.length; ii++) {
        \\              if (ifs[ii]._contentWindow === win) { fe = ifs[ii]; break; }
        \\            }
        \\          }
        \\          if (fe && g.document) {
        \\            try { g.document._activeElement = fe; } catch (e) {}
        \\          }
        \\        };
        \\      }
        \\      if (typeof win.blur !== "function") {
        \\        win.blur = function blur() {};
        \\      }
        \\      var winCheckedOps = [
        \\        "setInterval", "clearInterval", "setTimeout", "clearTimeout",
        \\        "addEventListener", "removeEventListener", "dispatchEvent",
        \\        "focus", "blur", "postMessage", "close", "stop", "open",
        \\        "alert", "confirm", "prompt", "print", "getSelection",
        \\        "getComputedStyle", "matchMedia", "atob", "btoa", "fetch",
        \\        "structuredClone", "reportError"
        \\      ];
        \\      for (var woi = 0; woi < winCheckedOps.length; woi++) {
        \\        (function(opName) {
        \\          var origFn = win[opName];
        \\          if (typeof origFn !== "function") return;
        \\          var wrapped = function() {
        \\            "use strict";
        \\            if (!isWinGlobalThis(this)) throw new FrameErr("Illegal invocation");
        \\            return origFn.apply(win, arguments);
        \\          };
        \\          try { Object.defineProperty(wrapped, "name", { value: opName, configurable: true }); } catch (e) {}
        \\          try { Object.defineProperty(wrapped, "length", { value: origFn.length, configurable: true }); } catch (e) {}
        \\          try {
        \\            Object.defineProperty(win, opName, { value: wrapped, writable: true, enumerable: true, configurable: true });
        \\          } catch (e) {}
        \\        })(winCheckedOps[woi]);
        \\      }
        \\    }
        \\  }
        \\
        \\  var storedDefLoc = g.__capsurf_defineIframeWindowLocation;
        \\  try {
        \\    Object.defineProperty(g, "__capsurf_defineIframeWindowLocation", {
        \\      configurable: true,
        \\      get: function() { return storedDefLoc; },
        \\      set: function(fn) {
        \\        if (typeof fn === "function" && !fn.__capsurfWrapped) {
        \\          var wrappedLoc = function(contentWindow, locMap) {
        \\            function isCWThis(t) {
        \\              return t === undefined || t === null || t === contentWindow;
        \\            }
        \\            var FrameErr = (contentWindow && contentWindow.TypeError) || g.TypeError;
        \\            Object.defineProperty(contentWindow, "location", {
        \\              enumerable: true,
        \\              configurable: false,
        \\              get: function() {
        \\                "use strict";
        \\                if (!isCWThis(this)) throw new FrameErr("Illegal invocation");
        \\                return locMap.get(contentWindow);
        \\              },
        \\              set: function(value) {
        \\                "use strict";
        \\                if (!isCWThis(this)) throw new FrameErr("Illegal invocation");
        \\                if (typeof value === "symbol") {
        \\                  throw new FrameErr("Cannot convert a Symbol value to a string");
        \\                }
        \\                var cur = locMap.get(contentWindow);
        \\                if (cur) cur.href = String(value);
        \\              }
        \\            });
        \\          };
        \\          wrappedLoc.__capsurfWrapped = true;
        \\          storedDefLoc = wrappedLoc;
        \\        } else {
        \\          storedDefLoc = fn;
        \\        }
        \\      }
        \\    });
        \\  } catch (e) {}
        \\
        \\  var storedDecorate = g.__capsurf_decorateIframeWindow;
        \\  try {
        \\    Object.defineProperty(g, "__capsurf_decorateIframeWindow", {
        \\      configurable: true,
        \\      get: function() { return storedDecorate; },
        \\      set: function(fn) {
        \\        if (typeof fn === "function" && !fn.__capsurfWrapped) {
        \\          var orig = fn;
        \\          var wrapped = function(win) {
        \\            var res = orig.apply(this, arguments);
        \\            fixIframeWindow(win);
        \\            return res;
        \\          };
        \\          wrapped.__capsurfWrapped = true;
        \\          storedDecorate = wrapped;
        \\        } else {
        \\          storedDecorate = fn;
        \\        }
        \\      }
        \\    });
        \\  } catch (e) {}
        \\
        \\  function cleanupIframeObjProto(cw) {
        \\    if (cw && cw.__capsurfObjProtoSnap) {
        \\      var snap = cw.__capsurfObjProtoSnap;
        \\      cw.__capsurfObjProtoSnap = null;
        \\      var curKeys = Object.getOwnPropertyNames(Object.prototype);
        \\      for (var ci = 0; ci < curKeys.length; ci++) {
        \\        var ck = curKeys[ci];
        \\        if (!snap.has(ck)) {
        \\          var cd = Object.getOwnPropertyDescriptor(Object.prototype, ck);
        \\          if (cd && cd.configurable) {
        \\            try { delete Object.prototype[ck]; } catch (e) {}
        \\          }
        \\        }
        \\      }
        \\    }
        \\  }
        \\  if (g.Element && g.Element.prototype && typeof g.Element.prototype.remove === "function") {
        \\    var origElRemove = g.Element.prototype.remove;
        \\    Object.defineProperty(g.Element.prototype, "remove", {
        \\      value: function remove() {
        \\        var cw = (this && this.nodeType === 1 && this.tagName === "IFRAME") ? this._contentWindow : null;
        \\        var r = origElRemove.apply(this, arguments);
        \\        if (cw) cleanupIframeObjProto(cw);
        \\        return r;
        \\      },
        \\      writable: true, enumerable: true, configurable: true
        \\    });
        \\  }
        \\  if (g.Node && g.Node.prototype && typeof g.Node.prototype.appendChild === "function") {
        \\    var origAppendChild = g.Node.prototype.appendChild;
        \\    Object.defineProperty(g.Node.prototype, "appendChild", {
        \\      value: function appendChild(child) {
        \\        var r = origAppendChild.apply(this, arguments);
        \\        if (child && child.nodeType === 1 && child.tagName === "IFRAME" && child._contentWindow) fixIframeWindow(child._contentWindow);
        \\        return r;
        \\      },
        \\      writable: true, enumerable: true, configurable: true
        \\    });
        \\  }
        \\  if (g.Element && g.Element.prototype && typeof g.Element.prototype.append === "function") {
        \\    var origElAppend = g.Element.prototype.append;
        \\    Object.defineProperty(g.Element.prototype, "append", {
        \\      value: function append() {
        \\        var r = origElAppend.apply(this, arguments);
        \\        for (var ai = 0; ai < arguments.length; ai++) {
        \\          var a = arguments[ai];
        \\          if (a && a.nodeType === 1 && a.tagName === "IFRAME" && a._contentWindow) fixIframeWindow(a._contentWindow);
        \\        }
        \\        return r;
        \\      },
        \\      writable: true, enumerable: true, configurable: true
        \\    });
        \\  }
        \\  if (g.HTMLIFrameElement && g.HTMLIFrameElement.prototype) {
        \\    var cwDesc = Object.getOwnPropertyDescriptor(g.HTMLIFrameElement.prototype, "contentWindow");
        \\    if (cwDesc && cwDesc.configurable && typeof cwDesc.get === "function") {
        \\      var origCwGet = cwDesc.get;
        \\      Object.defineProperty(g.HTMLIFrameElement.prototype, "contentWindow", {
        \\        get: function contentWindow() {
        \\          var w = origCwGet.apply(this, arguments);
        \\          if (w) fixIframeWindow(w);
        \\          return w;
        \\        },
        \\        enumerable: cwDesc.enumerable,
        \\        configurable: true
        \\      });
        \\    }
        \\  }
        \\
        \\  function wrapReplaceable(name) {
        \\    var desc = Object.getOwnPropertyDescriptor(g, name);
        \\    if (desc && desc.configurable === false) return;
        \\    var origGet = desc && typeof desc.get === "function" ? desc.get : null;
        \\    var initVal = desc && "value" in desc ? desc.value : (origGet ? undefined : g[name]);
        \\    var vpKey = name === "innerWidth" ? "__capsurf_viewportWidth" : (name === "innerHeight" ? "__capsurf_viewportHeight" : null);
        \\    var getter = function() {
        \\      if (!isGlobalThis(this)) throw new g.TypeError("Illegal invocation");
        \\      if (vpKey && typeof g[vpKey] === "number" && g[vpKey] > 0) return g[vpKey];
        \\      return origGet ? origGet.call(g) : initVal;
        \\    };
        \\    var setter = function(v) {
        \\      if (!isGlobalThis(this)) throw new g.TypeError("Illegal invocation");
        \\      Object.defineProperty(g, name, { value: v, writable: true, enumerable: true, configurable: true });
        \\    };
        \\    try {
        \\      Object.defineProperty(g, name, { get: getter, set: setter, enumerable: true, configurable: true });
        \\    } catch (e) {}
        \\  }
        \\  var replaceables = [
        \\    "parent", "innerWidth", "innerHeight", "outerWidth", "outerHeight",
        \\    "screen", "length", "event", "scrollX", "scrollY",
        \\    "pageXOffset", "pageYOffset", "screenLeft", "screenTop", "screenX", "screenY"
        \\  ];
        \\  for (var i = 0; i < replaceables.length; i++) wrapReplaceable(replaceables[i]);
        \\
        \\  function wrapCheckedAccessor(name) {
        \\    var holder = g;
        \\    var desc = null;
        \\    while (holder) {
        \\      desc = Object.getOwnPropertyDescriptor(holder, name);
        \\      if (desc) break;
        \\      holder = Object.getPrototypeOf(holder);
        \\    }
        \\    if (!desc || desc.configurable === false) return;
        \\    var origGet = typeof desc.get === "function" ? desc.get : null;
        \\    var origSet = typeof desc.set === "function" ? desc.set : null;
        \\    var hasVal = "value" in desc;
        \\    var stored = hasVal ? desc.value : undefined;
        \\    var getter = function() {
        \\      if (!isGlobalThis(this)) throw new g.TypeError("Illegal invocation");
        \\      return origGet ? origGet.call(g) : stored;
        \\    };
        \\    var setter = (origSet || (hasVal && desc.writable)) ? function(v) {
        \\      if (!isGlobalThis(this)) throw new g.TypeError("Illegal invocation");
        \\      if (origSet) origSet.call(g, v);
        \\      else stored = v;
        \\    } : undefined;
        \\    try {
        \\      Object.defineProperty(holder, name, { get: getter, set: setter, enumerable: desc.enumerable, configurable: true });
        \\    } catch (e) {}
        \\  }
        \\  var checkedAccessors = [
        \\    "location", "navigator", "onerror", "onoffline", "ononline",
        \\    "history", "status", "onclick", "self", "name", "origin",
        \\    "frames", "top", "closed", "opener", "frameElement",
        \\    "customElements", "performance", "crypto", "localStorage",
        \\    "sessionStorage", "indexedDB", "visualViewport"
        \\  ];
        \\  for (var j = 0; j < checkedAccessors.length; j++) wrapCheckedAccessor(checkedAccessors[j]);
        \\
        \\  var checkedOps = [
        \\    "setInterval", "clearInterval", "setTimeout", "clearTimeout",
        \\    "addEventListener", "removeEventListener", "dispatchEvent",
        \\    "focus", "blur", "postMessage", "close", "stop", "open",
        \\    "alert", "confirm", "prompt", "print", "getSelection",
        \\    "getComputedStyle", "matchMedia", "atob", "btoa", "fetch",
        \\    "structuredClone", "reportError"
        \\  ];
        \\  for (var k = 0; k < checkedOps.length; k++) {
        \\    (function(opName) {
        \\      var origFn = g[opName];
        \\      if (typeof origFn !== "function") return;
        \\      var wrapped = function() {
        \\        if (!isGlobalThis(this)) throw new g.TypeError("Illegal invocation");
        \\        return origFn.apply(g, arguments);
        \\      };
        \\      try { Object.defineProperty(wrapped, "name", { value: opName, configurable: true }); } catch (e) {}
        \\      try { Object.defineProperty(wrapped, "length", { value: origFn.length, configurable: true }); } catch (e) {}
        \\      try {
        \\        Object.defineProperty(g, opName, { value: wrapped, writable: true, enumerable: true, configurable: true });
        \\      } catch (e) {}
        \\    })(checkedOps[k]);
        \\  }
        \\
        \\  // Immutable prototype exotic objects on global prototype chain
        \\  var immSet = new WeakSet();
        \\  for (var cur = g; cur; cur = Object.getPrototypeOf(cur)) {
        \\    immSet.add(cur);
        \\  }
        \\  var origObjSetProto = Object.setPrototypeOf;
        \\  Object.setPrototypeOf = function setPrototypeOf(O, proto) {
        \\    if (O && (typeof O === "object" || typeof O === "function") && immSet.has(O)) {
        \\      if (Object.getPrototypeOf(O) === proto) return O;
        \\      throw new TypeError("Immutable prototype object cannot have their prototype set");
        \\    }
        \\    return origObjSetProto.call(Object, O, proto);
        \\  };
        \\  var origRefSetProto = Reflect.setPrototypeOf;
        \\  Reflect.setPrototypeOf = function setPrototypeOf(O, proto) {
        \\    if (O && (typeof O === "object" || typeof O === "function") && immSet.has(O)) {
        \\      return Object.getPrototypeOf(O) === proto;
        \\    }
        \\    return origRefSetProto.call(Reflect, O, proto);
        \\  };
        \\  var protoDesc = Object.getOwnPropertyDescriptor(Object.prototype, "__proto__");
        \\  if (protoDesc && protoDesc.configurable && typeof protoDesc.set === "function") {
        \\    var origProtoSet = protoDesc.set;
        \\    Object.defineProperty(Object.prototype, "__proto__", {
        \\      get: protoDesc.get,
        \\      set: function(proto) {
        \\        if (this && (typeof this === "object" || typeof this === "function") && immSet.has(this)) {
        \\          if (Object.getPrototypeOf(this) === proto) return;
        \\          throw new TypeError("Immutable prototype object cannot have their prototype set");
        \\        }
        \\        return origProtoSet.call(this, proto);
        \\      },
        \\      enumerable: false,
        \\      configurable: true
        \\    });
        \\  }
        \\
        \\  // 6. Cross-realm TypeError normalization & invalid `this` checks on DOM prototypes
        \\  var isProxyFn = typeof g.__capsurf_isProxy === "function" ? g.__capsurf_isProxy : null;
        \\  var isNativeObjFn = typeof g.__capsurf_isNativeObj === "function" ? g.__capsurf_isNativeObj : null;
        \\  function isInvalidDomThis(t, isEventTarget) {
        \\    if (!t || typeof t !== "object") return true;
        \\    if (isProxyFn && isProxyFn(t)) {
        \\      if (isEventTarget && (t._isWindow || t === g || t === g.window || typeof t.Window === "function")) return false;
        \\      return true;
        \\    }
        \\    var p = Object.getPrototypeOf(t);
        \\    if (!p || !Object.prototype.hasOwnProperty.call(p, "constructor")) return true;
        \\    if (Object.prototype.hasOwnProperty.call(t, "constructor")) return true;
        \\    if (isNativeObjFn && isNativeObjFn(t)) return false;
        \\    var ntDesc = Object.getOwnPropertyDescriptor(t, "nodeType");
        \\    if (ntDesc && (ntDesc.value === 3 || ntDesc.value === 4 || ntDesc.value === 8)) return false;
        \\    if (Object.prototype.hasOwnProperty.call(t, "_nid") || Object.prototype.hasOwnProperty.call(t, "_id") || Object.prototype.hasOwnProperty.call(t, "_data")) return false;
        \\    if (Object.getOwnPropertyNames(t).length === 0) return true;
        \\    return false;
        \\  }
        \\  function wrapProtoRealmErrors(proto, keys, isEventTarget) {
        \\    if (!proto) return;
        \\    for (var i = 0; i < keys.length; i++) {
        \\      (function(k) {
        \\        var d = Object.getOwnPropertyDescriptor(proto, k);
        \\        if (!d || !d.configurable) return;
        \\        if (typeof d.value === "function") {
        \\          var origM = d.value;
        \\          var wm = function() {
        \\            "use strict";
        \\            if (isInvalidDomThis(this, isEventTarget)) {
        \\              throw new g.TypeError("Illegal invocation");
        \\            }
        \\            try {
        \\              return origM.apply(this, arguments);
        \\            } catch (e) {
        \\              if (e && e.name === "TypeError") throw new g.TypeError(e.message);
        \\              throw e;
        \\            }
        \\          };
        \\          try { Object.defineProperty(wm, "name", { value: k, configurable: true }); } catch (e) {}
        \\          try { Object.defineProperty(wm, "length", { value: origM.length, configurable: true }); } catch (e) {}
        \\          try { Object.defineProperty(proto, k, { value: wm, writable: d.writable, enumerable: d.enumerable, configurable: true }); } catch (e) {}
        \\        } else if (d.get || d.set) {
        \\          var og = d.get;
        \\          var os = d.set;
        \\          var wg = og ? function() {
        \\            "use strict";
        \\            if (isInvalidDomThis(this, isEventTarget)) {
        \\              throw new g.TypeError("Illegal invocation");
        \\            }
        \\            try {
        \\              return og.apply(this, arguments);
        \\            } catch (e) {
        \\              if (e && e.name === "TypeError") throw new g.TypeError(e.message);
        \\              throw e;
        \\            }
        \\          } : undefined;
        \\          if (wg) {
        \\            try { Object.defineProperty(wg, "name", { value: "get " + k, configurable: true }); } catch (e) {}
        \\          }
        \\          var ws = os ? function(v) {
        \\            "use strict";
        \\            if (isInvalidDomThis(this, isEventTarget)) {
        \\              throw new g.TypeError("Illegal invocation");
        \\            }
        \\            try {
        \\              return os.apply(this, arguments);
        \\            } catch (e) {
        \\              if (e && e.name === "TypeError") throw new g.TypeError(e.message);
        \\              throw e;
        \\            }
        \\          } : undefined;
        \\          if (ws) {
        \\            try { Object.defineProperty(ws, "name", { value: "set " + k, configurable: true }); } catch (e) {}
        \\          }
        \\          try { Object.defineProperty(proto, k, { get: wg, set: ws, enumerable: d.enumerable, configurable: true }); } catch (e) {}
        \\        }
        \\      })(keys[i]);
        \\    }
        \\  }
        \\  if (g.HTMLElement) {
        \\    wrapProtoRealmErrors(g.HTMLElement.prototype, ["title", "hidden", "onclick", "click"], false);
        \\    if (!("hidden" in g.HTMLElement.prototype)) {
        \\      try {
        \\        Object.defineProperty(g.HTMLElement.prototype, "hidden", {
        \\          get: function hidden() {
        \\            if (isInvalidDomThis(this, false)) throw new g.TypeError("Illegal invocation");
        \\            return this.hasAttribute ? this.hasAttribute("hidden") : false;
        \\          },
        \\          set: function hidden(v) {
        \\            if (isInvalidDomThis(this, false)) throw new g.TypeError("Illegal invocation");
        \\            if (v) { if (this.setAttribute) this.setAttribute("hidden", ""); }
        \\            else { if (this.removeAttribute) this.removeAttribute("hidden"); }
        \\          },
        \\          enumerable: true,
        \\          configurable: true
        \\        });
        \\      } catch (e) {}
        \\    }
        \\  }
        \\  if (g.Element) wrapProtoRealmErrors(g.Element.prototype, ["innerHTML", "remove"], false);
        \\  if (g.CharacterData) wrapProtoRealmErrors(g.CharacterData.prototype, ["data", "remove"], false);
        \\  if (g.Text) wrapProtoRealmErrors(g.Text.prototype, ["data", "wholeText"], false);
        \\  if (g.Node) wrapProtoRealmErrors(g.Node.prototype, ["nodeType"], false);
        \\  if (g.Document) wrapProtoRealmErrors(g.Document.prototype, ["head", "title", "querySelector"], false);
        \\  if (g.HTMLDocument) wrapProtoRealmErrors(g.HTMLDocument.prototype, ["head", "title", "querySelector"], false);
        \\  if (g.EventTarget) wrapProtoRealmErrors(g.EventTarget.prototype, ["addEventListener", "removeEventListener", "dispatchEvent"], true);
        \\
        \\  // 7. Ensure every interface prototype accessor has unique getter/setter function objects
        \\  var seenPrototypes = new WeakSet([Function.prototype]);
        \\  var seenAccessorFns = new WeakSet();
        \\  var winKeys = Object.getOwnPropertyNames(g);
        \\  for (var wi = 0; wi < winKeys.length; wi++) {
        \\    var wk = winKeys[wi];
        \\    var wv;
        \\    try { wv = g[wk]; } catch (e) { continue; }
        \\    if (typeof wv !== "function") continue;
        \\    var wproto;
        \\    try { wproto = wv.prototype; } catch (e) { continue; }
        \\    if (!wproto || (typeof wproto !== "object" && typeof wproto !== "function") || seenPrototypes.has(wproto)) continue;
        \\    seenPrototypes.add(wproto);
        \\    var pkeys = Object.getOwnPropertyNames(wproto);
        \\    for (var pi = 0; pi < pkeys.length; pi++) {
        \\      var pk = pkeys[pi];
        \\      var pd = Object.getOwnPropertyDescriptor(wproto, pk);
        \\      if (!pd) continue;
        \\      var newGet = pd.get;
        \\      var newSet = pd.set;
        \\      var changed = false;
        \\      if (typeof newGet === "function") {
        \\        if (seenAccessorFns.has(newGet)) {
        \\          if (pd.configurable) {
        \\            newGet = (function(origG) {
        \\              return function() { return origG.apply(this, arguments); };
        \\            })(pd.get);
        \\            try { Object.defineProperty(newGet, "name", { value: "get " + pk, configurable: true }); } catch (e) {}
        \\            changed = true;
        \\          }
        \\        }
        \\        seenAccessorFns.add(newGet);
        \\      }
        \\      if (typeof newSet === "function") {
        \\        if (seenAccessorFns.has(newSet)) {
        \\          if (pd.configurable) {
        \\            newSet = (function(origS) {
        \\              return function(v) { return origS.apply(this, arguments); };
        \\            })(pd.set);
        \\            try { Object.defineProperty(newSet, "name", { value: "set " + pk, configurable: true }); } catch (e) {}
        \\            changed = true;
        \\          }
        \\        }
        \\        seenAccessorFns.add(newSet);
        \\      }
        \\      if (changed) {
        \\        try {
        \\          Object.defineProperty(wproto, pk, {
        \\            get: newGet,
        \\            set: newSet,
        \\            enumerable: pd.enumerable,
        \\            configurable: true
        \\          });
        \\        } catch (e) {}
        \\      }
        \\    }
        \\  }
        \\})
    ;
    const wg_fn = unsafe { JS_Eval(ctx, webidl_global_js.ptr, webidl_global_js.len, "<webidl-global>", 0) };
    if (!jsIsException(wg_fn) && JS_IsFunction(ctx, wg_fn)) {
        const wargs: [1]JSValue = [ global ];
        const wr = unsafe { JS_Call(ctx, wg_fn, jsUndefined(), 1, @ptrCast(&wargs[0])) };
        if (jsIsException(wr)) wtgClearExc(ctx) else JS_FreeValue(ctx, wr);
    } else if (jsIsException(wg_fn)) {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, wg_fn);
}

@c fn wtgSabCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    const args: [1]JSValue = [ wtgGetArg(argc, argv, 0) ];
    return unsafe { JS_CallConstructor(ctx, ab_ctor, 1, @ptrCast(&args[0])) };
}

pub fn installSharedArrayBufferFallback(ctx: *JSContext, global: JSValue) {
    const cur_sab = unsafe { JS_GetPropertyStr(ctx, global, "SharedArrayBuffer") };
    const has_sab = JS_IsFunction(ctx, cur_sab);
    JS_FreeValue(ctx, cur_sab);
    if (!has_sab) {
        const sab_ctor = JS_NewCFunction2(ctx, wtgSabCtor, "SharedArrayBuffer", 1, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
        unsafe { * = JS_SetPropertyStr(ctx, global, "SharedArrayBuffer", JS_DupValue(ctx, sab_ctor)); }
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        if (wtgIsObj(gt) && !wtgSameObj(gt, global)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, "SharedArrayBuffer", JS_DupValue(ctx, sab_ctor)); }
        }
        JS_FreeValue(ctx, gt);
        JS_FreeValue(ctx, sab_ctor);
    }
}
