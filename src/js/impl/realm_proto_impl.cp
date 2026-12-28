// src/js/impl/realm_proto_impl.cp
// WebIDL Relevant Realm per-iframe intrinsic root (FrameObjectProto)
// and Receiver-Realm prototype binding helper.

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_FreeValue,
    JS_DupValue,
    JS_Call,
    JS_IsFunction,
    JS_SetPrototype,
    JS_Eval,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    jsNull,
    jsUndefined,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    jsNewString,
} from "../qjs_engine.cp";

const REALM_PROP_CW: i32 = JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE;

fn rpIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn rpSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn rpClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn rpGetPropSafe(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): JSValue {
    if (!rpIsObj(obj)) return jsUndefined();
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        rpClearExc(ctx);
        return jsUndefined();
    }
    return v;
}

fn rpEvalCode(ctx: *JSContext, code: []const u8, filename: [*:0]const u8): JSValue {
    const v = unsafe { JS_Eval(ctx, @ptrCast(code.ptr), code.len, filename, 0) };
    if (jsIsException(v)) {
        rpClearExc(ctx);
        return jsUndefined();
    }
    return v;
}

fn rpIsIframeRealmWindow(ctx: *JSContext, global: JSValue, cand: JSValue): bool {
    if (!rpIsObj(cand)) return false;
    if (rpSameObj(cand, global)) return false;
    const rp_fn = rpGetPropSafe(ctx, cand, "__capsurf_realm_protos");
    const ok = JS_IsFunction(ctx, rp_fn);
    JS_FreeValue(ctx, rp_fn);
    return ok;
}

// Resolve a receiver's Relevant Realm iframe window (or jsNull() for top-level/fast-path).
// Zero heap allocations; fast-exits on top-level main document/nodes.
pub fn webidlResolveReceiverRealmWindow(ctx: *JSContext, receiver_obj: JSValue): JSValue {
    if (!rpIsObj(receiver_obj)) return jsNull();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (rpSameObj(receiver_obj, global)) return jsNull();
    if (rpIsIframeRealmWindow(ctx, global, receiver_obj)) {
        return JS_DupValue(ctx, receiver_obj);
    }

    // 1. Direct _realmWindow marker (Request, Response, FontFace, Range, CanvasRenderingContext2D, DOMImplementation, created Documents)
    const rw = rpGetPropSafe(ctx, receiver_obj, "_realmWindow");
    if (rpIsObj(rw)) {
        if (rpSameObj(rw, global)) {
            JS_FreeValue(ctx, rw);
            return jsNull();
        }
        if (rpIsIframeRealmWindow(ctx, global, rw)) {
            return rw;
        }
    }
    JS_FreeValue(ctx, rw);

    // 2. receiver.defaultView (Document / ParsedDocument)
    const dv = rpGetPropSafe(ctx, receiver_obj, "defaultView");
    if (rpIsObj(dv)) {
        if (rpSameObj(dv, global)) {
            JS_FreeValue(ctx, dv);
            return jsNull();
        }
        if (rpIsIframeRealmWindow(ctx, global, dv)) {
            return dv;
        }
    }
    JS_FreeValue(ctx, dv);

    // 3. receiver.ownerDocument -> _realmWindow / defaultView (Node, Element, Text, Attr, HTMLCanvasElement)
    const od = rpGetPropSafe(ctx, receiver_obj, "ownerDocument");
    if (rpIsObj(od)) {
        defer JS_FreeValue(ctx, od);
        const od_rw = rpGetPropSafe(ctx, od, "_realmWindow");
        if (rpIsObj(od_rw)) {
            if (rpSameObj(od_rw, global)) {
                JS_FreeValue(ctx, od_rw);
                return jsNull();
            }
            if (rpIsIframeRealmWindow(ctx, global, od_rw)) {
                return od_rw;
            }
        }
        JS_FreeValue(ctx, od_rw);

        const od_dv = rpGetPropSafe(ctx, od, "defaultView");
        if (rpIsObj(od_dv)) {
            if (rpSameObj(od_dv, global)) {
                JS_FreeValue(ctx, od_dv);
                return jsNull();
            }
            if (rpIsIframeRealmWindow(ctx, global, od_dv)) {
                return od_dv;
            }
        }
        JS_FreeValue(ctx, od_dv);
    } else {
        JS_FreeValue(ctx, od);
    }

    // 4. Secondary owner links: _ownerDoc / _doc / startContainer / _ownerElement / canvas
    const doc_props: [3][:0]const u8 = ["_ownerDoc", "_doc", "startContainer"];
    for (p of doc_props) {
        const ref_obj = rpGetPropSafe(ctx, receiver_obj, p.ptr);
        if (rpIsObj(ref_obj)) {
            const ref_rw = rpGetPropSafe(ctx, ref_obj, "_realmWindow");
            if (rpIsObj(ref_rw)) {
                if (rpSameObj(ref_rw, global)) {
                    JS_FreeValue(ctx, ref_rw);
                    JS_FreeValue(ctx, ref_obj);
                    return jsNull();
                }
                if (rpIsIframeRealmWindow(ctx, global, ref_rw)) {
                    JS_FreeValue(ctx, ref_obj);
                    return ref_rw;
                }
            }
            JS_FreeValue(ctx, ref_rw);

            const ref_dv = rpGetPropSafe(ctx, ref_obj, "defaultView");
            if (rpIsObj(ref_dv)) {
                if (rpSameObj(ref_dv, global)) {
                    JS_FreeValue(ctx, ref_dv);
                    JS_FreeValue(ctx, ref_obj);
                    return jsNull();
                }
                if (rpIsIframeRealmWindow(ctx, global, ref_dv)) {
                    JS_FreeValue(ctx, ref_obj);
                    return ref_dv;
                }
            }
            JS_FreeValue(ctx, ref_dv);

            const ref_od = rpGetPropSafe(ctx, ref_obj, "ownerDocument");
            if (rpIsObj(ref_od)) {
                const ref_od_dv = rpGetPropSafe(ctx, ref_od, "defaultView");
                JS_FreeValue(ctx, ref_od);
                if (rpIsObj(ref_od_dv)) {
                    if (rpSameObj(ref_od_dv, global)) {
                        JS_FreeValue(ctx, ref_od_dv);
                        JS_FreeValue(ctx, ref_obj);
                        return jsNull();
                    }
                    if (rpIsIframeRealmWindow(ctx, global, ref_od_dv)) {
                        JS_FreeValue(ctx, ref_obj);
                        return ref_od_dv;
                    }
                }
                JS_FreeValue(ctx, ref_od_dv);
            } else {
                JS_FreeValue(ctx, ref_od);
            }
        }
        JS_FreeValue(ctx, ref_obj);
    }

    const el_props: [2][:0]const u8 = ["_ownerElement", "canvas"];
    for (ep of el_props) {
        const el_obj = rpGetPropSafe(ctx, receiver_obj, ep.ptr);
        if (rpIsObj(el_obj)) {
            const el_rw = rpGetPropSafe(ctx, el_obj, "_realmWindow");
            if (rpIsObj(el_rw)) {
                if (rpSameObj(el_rw, global)) {
                    JS_FreeValue(ctx, el_rw);
                    JS_FreeValue(ctx, el_obj);
                    return jsNull();
                }
                if (rpIsIframeRealmWindow(ctx, global, el_rw)) {
                    JS_FreeValue(ctx, el_obj);
                    return el_rw;
                }
            }
            JS_FreeValue(ctx, el_rw);

            const el_od = rpGetPropSafe(ctx, el_obj, "ownerDocument");
            if (rpIsObj(el_od)) {
                const el_dv = rpGetPropSafe(ctx, el_od, "defaultView");
                JS_FreeValue(ctx, el_od);
                if (rpIsObj(el_dv)) {
                    if (rpSameObj(el_dv, global)) {
                        JS_FreeValue(ctx, el_dv);
                        JS_FreeValue(ctx, el_obj);
                        return jsNull();
                    }
                    if (rpIsIframeRealmWindow(ctx, global, el_dv)) {
                        JS_FreeValue(ctx, el_obj);
                        return el_dv;
                    }
                }
                JS_FreeValue(ctx, el_dv);
            } else {
                JS_FreeValue(ctx, el_od);
            }
        }
        JS_FreeValue(ctx, el_obj);
    }

    return jsNull();
}

// Bind result_obj's [[Prototype]] to owner_win's mirrored per-realm prototype chain
// (terminating at owner_win.Object.prototype = FrameObjectProto, whose [[Prototype]] is null).
pub fn webidlBindToRealmWindow(ctx: *JSContext, result_obj: JSValue, owner_win: JSValue, iface_name: []const u8, mark_realm_win: bool) {
    if (!rpIsObj(result_obj) || !rpIsObj(owner_win)) return;
    const rp_fn = rpGetPropSafe(ctx, owner_win, "__capsurf_realm_protos");
    if (!JS_IsFunction(ctx, rp_fn)) {
        JS_FreeValue(ctx, rp_fn);
        return;
    }
    defer JS_FreeValue(ctx, rp_fn);

    const iface_js = jsNewString(ctx, iface_name);
    defer JS_FreeValue(ctx, iface_js);

    let args: [2]JSValue = [iface_js, result_obj];
    const realm_proto = unsafe { JS_Call(ctx, rp_fn, owner_win, 2, @ptrCast(&args[0])) };
    if (jsIsException(realm_proto)) {
        rpClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, realm_proto);

    let skip_ce_proto = false;
    const ce_st = rpGetPropSafe(ctx, result_obj, "_customElementState");
    if (!jsIsUndefined(ce_st) && !jsIsNull(ce_st)) {
        let ce_len: usize = 0;
        const ce_ptr = JS_ToCStringLen2(ctx, &ce_len, ce_st, 0);
        if (ce_ptr != null) {
            const ce_s = unsafe { ce_ptr.?[0..ce_len] };
            if (std.mem.eql(u8, ce_s, "custom") ||
                std.mem.eql(u8, ce_s, "precustomized") ||
                std.mem.eql(u8, ce_s, "failed"))
            {
                skip_ce_proto = true;
            }
            JS_FreeCString(ctx, ce_ptr);
        }
    }
    JS_FreeValue(ctx, ce_st);

    if (!skip_ce_proto && rpIsObj(realm_proto)) {
        const rc = JS_SetPrototype(ctx, result_obj, realm_proto);
        if (rc < 0) rpClearExc(ctx);
    }

    if (mark_realm_win) {
        const drc = unsafe { JS_DefinePropertyValueStr(ctx, result_obj, "_realmWindow", JS_DupValue(ctx, owner_win), REALM_PROP_CW) };
        if (drc < 0) rpClearExc(ctx);
    }
}

pub fn webidlBindReceiverRealmProto(ctx: *JSContext, result_obj: JSValue, receiver_obj: JSValue, iface_name: []const u8) {
    if (!rpIsObj(result_obj) || !rpIsObj(receiver_obj)) return;
    const owner_win = webidlResolveReceiverRealmWindow(ctx, receiver_obj);
    if (!rpIsObj(owner_win)) {
        JS_FreeValue(ctx, owner_win);
        return;
    }
    defer JS_FreeValue(ctx, owner_win);
    webidlBindToRealmWindow(ctx, result_obj, owner_win, iface_name, false);
}

pub fn webidlBindReceiverRealmProtoWithMark(ctx: *JSContext, result_obj: JSValue, receiver_obj: JSValue, iface_name: []const u8) {
    if (!rpIsObj(result_obj) || !rpIsObj(receiver_obj)) return;
    const owner_win = webidlResolveReceiverRealmWindow(ctx, receiver_obj);
    if (!rpIsObj(owner_win)) {
        JS_FreeValue(ctx, owner_win);
        return;
    }
    defer JS_FreeValue(ctx, owner_win);
    webidlBindToRealmWindow(ctx, result_obj, owner_win, iface_name, true);
}

// Install per-realm FrameObjectProto, win.Object, win.__capsurf_realm_protos,
// and realm-tagged constructors (Request, Response, FontFace, Element, Uint8Array) on iframe win.
pub fn webidlInstallIframeRealm(ctx: *JSContext, win: JSValue) {
    if (!rpIsObj(win)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (rpSameObj(win, g)) return;

    let helper = rpGetPropSafe(ctx, g, "__capsurf_initIframeRealm");
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(win) {
            \\  if (!win || typeof win !== "object" || win === globalThis) return;
            \\  var TopObject = globalThis.Object;
            \\  var TopObjectProto = TopObject.prototype;
            \\  var ReflectObj = globalThis.Reflect;
            \\  var WeakMapCtor = globalThis.WeakMap;
            \\  var WeakSetCtor = globalThis.WeakSet;
            \\  var TypeErr = globalThis.TypeError;
            \\  var markNativeFn = globalThis.__capsurf_markNative || function (fn, name) { return fn; };
            \\
            \\  if (!globalThis.__capsurf_frameProtoToTop) {
            \\    globalThis.__capsurf_frameProtoToTop = new WeakMapCtor();
            \\  }
            \\  var frameProtoToTop = globalThis.__capsurf_frameProtoToTop;
            \\
            \\  function copyOwnDescriptors(dst, src, skipKey) {
            \\    var keys = ReflectObj.ownKeys(src);
            \\    for (var i = 0; i < keys.length; i++) {
            \\      var k = keys[i];
            \\      if (skipKey !== undefined && k === skipKey) continue;
            \\      try {
            \\        var desc = TopObject.getOwnPropertyDescriptor(src, k);
            \\        if (desc) TopObject.defineProperty(dst, k, desc);
            \\      } catch (e) {}
            \\    }
            \\  }
            \\
            \\  var realmProtoFn = win.__capsurf_realm_protos;
            \\  if (typeof realmProtoFn !== "function") {
            \\    // 1. Per-realm root prototype: [[Prototype]] === null so !(obj instanceof top.Object)
            \\    var FrameObjectProto = TopObject.create(null);
            \\    copyOwnDescriptors(FrameObjectProto, TopObjectProto, "constructor");
            \\
            \\    var FrameObject = function Object(value) {
            \\      if (value === undefined || value === null) {
            \\        return TopObject.create(FrameObjectProto);
            \\      }
            \\      if (typeof value === "object" || typeof value === "function") {
            \\        return value;
            \\      }
            \\      return TopObject(value);
            \\    };
            \\    TopObject.defineProperty(FrameObject, "prototype", {
            \\      value: FrameObjectProto,
            \\      writable: false,
            \\      enumerable: false,
            \\      configurable: false
            \\    });
            \\    TopObject.defineProperty(FrameObjectProto, "constructor", {
            \\      value: FrameObject,
            \\      writable: true,
            \\      enumerable: false,
            \\      configurable: true
            \\    });
            \\    var objKeys = ReflectObj.ownKeys(TopObject);
            \\    for (var oi = 0; oi < objKeys.length; oi++) {
            \\      var ok = objKeys[oi];
            \\      if (ok === "prototype" || ok === "length" || ok === "name") continue;
            \\      try {
            \\        var odesc = TopObject.getOwnPropertyDescriptor(TopObject, ok);
            \\        if (odesc) TopObject.defineProperty(FrameObject, ok, odesc);
            \\      } catch (e) {}
            \\    }
            \\    try { markNativeFn(FrameObject, "Object"); } catch (e) {}
            \\    try {
            \\      TopObject.defineProperty(win, "Object", {
            \\        value: FrameObject,
            \\        writable: true,
            \\        enumerable: false,
            \\        configurable: true
            \\      });
            \\    } catch (e) {
            \\      win.Object = FrameObject;
            \\    }
            \\
            \\    frameProtoToTop.set(FrameObjectProto, TopObjectProto);
            \\
            \\    var protoMap = new WeakMapCtor();
            \\    var ownFrameProtos = new WeakSetCtor();
            \\    protoMap.set(TopObjectProto, FrameObjectProto);
            \\    ownFrameProtos.add(FrameObjectProto);
            \\
            \\    function getFrameProtoForTopProto(topProto) {
            \\      if (!topProto || (typeof topProto !== "object" && typeof topProto !== "function")) {
            \\        return FrameObjectProto;
            \\      }
            \\      if (ownFrameProtos.has(topProto)) return topProto;
            \\      var canonical = frameProtoToTop.get(topProto);
            \\      if (canonical) topProto = canonical;
            \\      var cached = protoMap.get(topProto);
            \\      if (cached) return cached;
            \\      var parentTop = TopObject.getPrototypeOf(topProto);
            \\      var parentFrame = parentTop === null ? null : getFrameProtoForTopProto(parentTop);
            \\      var frameProto = TopObject.create(parentFrame);
            \\      protoMap.set(topProto, frameProto);
            \\      ownFrameProtos.add(frameProto);
            \\      frameProtoToTop.set(frameProto, topProto);
            \\      copyOwnDescriptors(frameProto, topProto, undefined);
            \\      return frameProto;
            \\    }
            \\
            \\    var namedCache = TopObject.create(null);
            \\    realmProtoFn = function(ifaceName, targetObj) {
            \\      if (targetObj && (typeof targetObj === "object" || typeof targetObj === "function")) {
            \\        var curProto = TopObject.getPrototypeOf(targetObj);
            \\        if (curProto && ownFrameProtos.has(curProto)) return curProto;
            \\        if (curProto) return getFrameProtoForTopProto(curProto);
            \\      }
            \\      if (typeof ifaceName === "string" && ifaceName.length > 0) {
            \\        if (namedCache[ifaceName]) return namedCache[ifaceName];
            \\        var ctor = globalThis[ifaceName];
            \\        if (ctor && (typeof ctor === "function" || typeof ctor === "object") && ctor.prototype) {
            \\          var fp = getFrameProtoForTopProto(ctor.prototype);
            \\          namedCache[ifaceName] = fp;
            \\          return fp;
            \\        }
            \\      }
            \\      return FrameObjectProto;
            \\    };
            \\    realmProtoFn.ObjectProto = FrameObjectProto;
            \\    realmProtoFn.getForProto = getFrameProtoForTopProto;
            \\    realmProtoFn.isOwnProto = function(p) { return Boolean(p && ownFrameProtos.has(p)); };
            \\    realmProtoFn.registerProto = function(topProto, frameProto) {
            \\      if (!topProto || !frameProto) return;
            \\      protoMap.set(topProto, frameProto);
            \\      ownFrameProtos.add(frameProto);
            \\      frameProtoToTop.set(frameProto, topProto);
            \\    };
            \\    try {
            \\      TopObject.defineProperty(win, "__capsurf_realm_protos", {
            \\        value: realmProtoFn,
            \\        writable: true,
            \\        enumerable: false,
            \\        configurable: true
            \\      });
            \\    } catch (e) {
            \\      win.__capsurf_realm_protos = realmProtoFn;
            \\    }
            \\  }
            \\
            \\  // Ensure per-iframe EventTarget.prototype inherits from FrameObjectProto (win.Object.prototype)
            \\  // so WindowProperties named property visibility & prototype chain see win.Object.prototype.
            \\  var frameObjProto = realmProtoFn && realmProtoFn.ObjectProto;
            \\  if (frameObjProto && win.EventTarget && win.EventTarget.prototype && globalThis.EventTarget && win.EventTarget.prototype !== globalThis.EventTarget.prototype) {
            \\    try {
            \\      if (TopObject.getPrototypeOf(win.EventTarget.prototype) === TopObjectProto) {
            \\        TopObject.setPrototypeOf(win.EventTarget.prototype, frameObjProto);
            \\      }
            \\      if (typeof realmProtoFn.registerProto === "function") {
            \\        realmProtoFn.registerProto(globalThis.EventTarget.prototype, win.EventTarget.prototype);
            \\      }
            \\    } catch (e) {}
            \\  }
            \\  if (realmProtoFn && typeof realmProtoFn.registerProto === "function") {
            \\    try {
            \\      if (win.HTMLElement && win.HTMLElement.prototype && globalThis.HTMLElement && win.HTMLElement.prototype !== globalThis.HTMLElement.prototype) {
            \\        realmProtoFn.registerProto(globalThis.HTMLElement.prototype, win.HTMLElement.prototype);
            \\      }
            \\      if (win.Element && win.Element.prototype && globalThis.Element && win.Element.prototype !== globalThis.Element.prototype) {
            \\        realmProtoFn.registerProto(globalThis.Element.prototype, win.Element.prototype);
            \\      }
            \\    } catch (e) {}
            \\  }
            \\
            \\  var pageGlobal = typeof window !== "undefined" ? window : globalThis;
            \\
            \\  // 2. Per-realm Element interface
            \\  if (typeof pageGlobal.Element === "function" && (!win.Element || win.Element === pageGlobal.Element || !win.Element.__capsurf_realm_wrapped)) {
            \\    var FrameElement = function Element() { throw new TypeErr("Illegal constructor"); };
            \\    var frameElProto = realmProtoFn("Element");
            \\    FrameElement.prototype = frameElProto;
            \\    try { TopObject.defineProperty(frameElProto, "constructor", { value: FrameElement, writable: true, enumerable: false, configurable: true }); } catch (e) {}
            \\    FrameElement.__capsurf_realm_wrapped = true;
            \\    try { markNativeFn(FrameElement, "Element"); } catch (e) {}
            \\    try { TopObject.defineProperty(win, "Element", { value: FrameElement, writable: true, enumerable: false, configurable: true }); } catch (e) { win.Element = FrameElement; }
            \\  }
            \\
            \\  // 3. Per-realm Uint8Array (rooted at FrameObjectProto)
            \\  var FrameUint8Array = win.Uint8Array;
            \\  if (typeof pageGlobal.Uint8Array === "function" && (!FrameUint8Array || FrameUint8Array === pageGlobal.Uint8Array || !FrameUint8Array.__capsurf_realm_wrapped)) {
            \\    var BaseU8 = pageGlobal.Uint8Array;
            \\    var frameU8Proto = realmProtoFn("Uint8Array");
            \\    FrameUint8Array = function Uint8Array() {
            \\      var arr = ReflectObj.construct(BaseU8, arguments);
            \\      TopObject.setPrototypeOf(arr, FrameUint8Array.prototype);
            \\      return arr;
            \\    };
            \\    FrameUint8Array.prototype = frameU8Proto;
            \\    try { TopObject.defineProperty(frameU8Proto, "constructor", { value: FrameUint8Array, writable: true, configurable: true }); } catch (e) {}
            \\    FrameUint8Array.__capsurf_realm_wrapped = true;
            \\    try { TopObject.setPrototypeOf(FrameUint8Array, BaseU8); } catch (e) {}
            \\    try { markNativeFn(FrameUint8Array, "Uint8Array"); } catch (e) {}
            \\    win.Uint8Array = FrameUint8Array;
            \\  }
            \\
            \\  // 4. Per-realm Request constructor
            \\  if (typeof pageGlobal.Request === "function" && (!win.Request || win.Request === pageGlobal.Request || !win.Request.__capsurf_realm_wrapped)) {
            \\    var BaseReq = pageGlobal.Request;
            \\    var frameReqProto = realmProtoFn("Request");
            \\    var FrameRequest = function Request(input, init) {
            \\      if (!new.target) {
            \\        throw new TypeErr("Failed to construct 'Request': Please use the 'new' operator.");
            \\      }
            \\      var r = ReflectObj.construct(BaseReq, arguments);
            \\      try { TopObject.setPrototypeOf(r, frameReqProto); } catch (e) {}
            \\      try { TopObject.defineProperty(r, "_realmWindow", { value: win, writable: true, configurable: true }); } catch (e) {}
            \\      return r;
            \\    };
            \\    FrameRequest.prototype = frameReqProto;
            \\    try { TopObject.defineProperty(frameReqProto, "constructor", { value: FrameRequest, writable: true, enumerable: false, configurable: true }); } catch (e) {}
            \\    FrameRequest.__capsurf_realm_wrapped = true;
            \\    try { TopObject.setPrototypeOf(FrameRequest, BaseReq); } catch (e) {}
            \\    try { markNativeFn(FrameRequest, "Request"); } catch (e) {}
            \\    win.Request = FrameRequest;
            \\  }
            \\
            \\  // 5. Per-realm Response constructor (preserves _realmUint8Array for bytes/arrayBuffer)
            \\  if (typeof pageGlobal.Response === "function" && (!win.Response || win.Response === pageGlobal.Response || !win.Response.__capsurf_realm_wrapped)) {
            \\    var BaseResp = pageGlobal.Response;
            \\    var frameRespProto = realmProtoFn("Response");
            \\    var FrameResponse = function Response(body, init) {
            \\      if (!new.target) {
            \\        throw new TypeErr("Failed to construct 'Response': Please use the 'new' operator.");
            \\      }
            \\      var r = ReflectObj.construct(BaseResp, arguments);
            \\      try { TopObject.setPrototypeOf(r, frameRespProto); } catch (e) {}
            \\      try { TopObject.defineProperty(r, "_realmWindow", { value: win, writable: true, configurable: true }); } catch (e) {}
            \\      if (FrameUint8Array) {
            \\        try { r._realmUint8Array = FrameUint8Array; } catch (e) {}
            \\      }
            \\      return r;
            \\    };
            \\    FrameResponse.prototype = frameRespProto;
            \\    try { TopObject.defineProperty(frameRespProto, "constructor", { value: FrameResponse, writable: true, enumerable: false, configurable: true }); } catch (e) {}
            \\    FrameResponse.__capsurf_realm_wrapped = true;
            \\    try { TopObject.setPrototypeOf(FrameResponse, BaseResp); } catch (e) {}
            \\    try { markNativeFn(FrameResponse, "Response"); } catch (e) {}
            \\    win.Response = FrameResponse;
            \\  }
            \\
            \\  // 6. Per-realm FontFace constructor
            \\  if (typeof pageGlobal.FontFace === "function" && (!win.FontFace || win.FontFace === pageGlobal.FontFace || !win.FontFace.__capsurf_realm_wrapped)) {
            \\    var BaseFF = pageGlobal.FontFace;
            \\    var frameFFProto = realmProtoFn("FontFace");
            \\    var FrameFontFace = function FontFace(family, source, descriptors) {
            \\      if (!new.target) {
            \\        throw new TypeErr("Failed to construct 'FontFace': Please use the 'new' operator.");
            \\      }
            \\      var f = ReflectObj.construct(BaseFF, arguments);
            \\      try { TopObject.setPrototypeOf(f, frameFFProto); } catch (e) {}
            \\      try { TopObject.defineProperty(f, "_realmWindow", { value: win, writable: true, configurable: true }); } catch (e) {}
            \\      return f;
            \\    };
            \\    FrameFontFace.prototype = frameFFProto;
            \\    try { TopObject.defineProperty(frameFFProto, "constructor", { value: FrameFontFace, writable: true, enumerable: false, configurable: true }); } catch (e) {}
            \\    FrameFontFace.__capsurf_realm_wrapped = true;
            \\    try { TopObject.setPrototypeOf(FrameFontFace, BaseFF); } catch (e) {}
            \\    try { markNativeFn(FrameFontFace, "FontFace"); } catch (e) {}
            \\    win.FontFace = FrameFontFace;
            \\  }
            \\})
        ;
        helper = rpEvalCode(ctx, js_src, "capsurf_init_iframe_realm.js");
        if (JS_IsFunction(ctx, helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_initIframeRealm", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        let args: [1]JSValue = [win];
        const r = unsafe { JS_Call(ctx, helper, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            rpClearExc(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, helper);
}
