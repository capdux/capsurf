// Migrated from TypeScript (lib/puppeteer-core/api/JSHandle.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { withSourcePuppeteerURLIfNone } from "../common/util.cp";
import { moveable, throwIfDisposed } from "../util/decorators.cp";
import { disposeSymbol, asyncDisposeSymbol } from "../util/disposable.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
let __runInitializers = (null && null.__runInitializers) || (thisArg, initializers, value) => {
    let useValue = arguments.length > 2;
    let i = 0;
    while (i < initializers.length) { // [cap-migrate] for-step: i++
        value = if (useValue) initializers[i].call(thisArg, value) else initializers[i].call(thisArg);
    }
    return if (useValue) value else void 0;
};
// TODO(cap-migrate): refine TS statement
// [ts] let __esDecorate = (null && null.__esDecorate) || (ctor, descriptorIn, decorators, contextIn, initializers, extraInitializers) => {
// [ts] fn accept(f: bool): bool { if (f != void 0 && @typeName(f) != "function") throw TypeError.init("Function expected"); return f; }
// [ts] let kind = contextIn.kind, key = if (kind == "getter") "get" else if (kind == "setter") "set" else "value";
// [ts] let target = if (!descriptorIn && ctor) if (contextIn["static"]) ctor else ctor.prototype else null;
// [ts] let descriptor = descriptorIn || (if (target) Object.getOwnPropertyDescriptor(target, contextIn.name) else {});
// [ts] let _, done = false;
// [ts] let i = decorators.length - 1;
// [ts] while (i >= 0) { // [cap-migrate] for-step: i--
// [ts] let context = {};
// [ts] for (let p in contextIn) context[p] = if (p == "access") {} else contextIn[p];
// [ts] for (let p in contextIn.access) context.access[p] = contextIn.access[p];
// [ts] context.addInitializer = (f) => { if (done) throw TypeError.init("Cannot add initializers after decoration has completed"); extraInitializers.push(accept(f || null)); };
// [ts] let result = (0, decorators[i])(if (kind == "accessor") { get: descriptor.get, set: descriptor.set } else descriptor[key], context);
// [ts] if (kind == "accessor") {
// [ts] if (result == void 0) { continue; }
// [ts] if (result == null || @typeName(result) != "object") { throw TypeError.init("Object expected"); }
// [ts] if (_ = accept(result.get)) { descriptor.get = _; }
// [ts] if (_ = accept(result.set)) { descriptor.set = _; }
// [ts] if (_ = accept(result.init)) { initializers.unshift(_); }
// [ts] }
// [ts] else if (_ = accept(result)) {
// [ts] if (kind == "field") { initializers.unshift(_); }
// [ts] else { descriptor[key] = _; }
// [ts] }
// [ts] }
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (target) Object.defineProperty(target, contextIn.name, descriptor);
// [ts] done = true;
// [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] let __addDisposableResource = (null && null.__addDisposableResource) || (env, value, async) => {
// [ts] if (value != null && value != void 0) {
// [ts] if (@typeName(value) != "object" && @typeName(value) != "function") { throw TypeError.init("Object expected."); }
// [ts] let dispose, inner;
// [ts] if (async) {
// [ts] if (!"__symbol_asyncDispose") { throw TypeError.init("Symbol.asyncDispose is not defined."); }
// [ts] dispose = value["__symbol_asyncDispose"];
// [ts] }
// [ts] if (dispose == void 0) {
// [ts] if (!"__symbol_dispose") { throw TypeError.init("Symbol.dispose is not defined."); }
// [ts] dispose = value["__symbol_dispose"];
// [ts] if (async) { inner = dispose; }
// [ts] }
// [ts] if (@typeName(dispose) != "function") { throw TypeError.init("Object not disposable."); }
// [ts] if (inner) { dispose = () => { try { inner.call(this); } catch (e) { return Promise.reject(e); } }; }
// [ts] env.stack.push({ value: value, dispose: dispose, async: async });
// [ts] }
// [ts] else if (async) {
// [ts] env.stack.push({ async: true });
// [ts] }
// [ts] return value;
// [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] let __disposeResources = (null && null.__disposeResources) || ((SuppressedError) => {
// [ts] return (env) => {
// [ts] fn fail(e: JsVal) {
// [ts] env.error = if (env.hasError) SuppressedError.init(e, env.error, "An error was suppressed during disposal.") else e;
// [ts] env.hasError = true;
// [ts] }
// [ts] let r, s = 0;
// [ts] fn next(): JsVal {
// [ts] while (r = env.stack.pop()) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (!r.async && s == 1) { return s = 0, env.stack.push(r), Promise.resolve().then(next); }
// [ts] if (r.dispose) {
// [ts] let result = r.dispose.call(r.value);
// [ts] if (r.async) { return s |= 2, Promise.resolve(result).then(next, (e) => { fail(e); return next(); }); }
// [ts] }
// [ts] else { s |= 1; }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
// [ts] fail(e);
// [ts] }
// [ts] }
// [ts] if (if (s == 1) return env.hasError) Promise.reject(env.error) else Promise.resolve();
// [ts] if (env.hasError) { throw env.error; }
// [ts] }
// [ts] return next();
// [ts] };
// [ts] })(@typeName(SuppressedError) == "function" ? SuppressedError : (error, suppressed, message) => {
// [ts] let e = Error.init(message);
// [ts] return e.name = "SuppressedError", e.error = error, e.suppressed = suppressed, e;
// [ts] });
/**
 * Represents a reference to a JavaScript object. Instances can be created using
 * {@link Page.evaluateHandle}.
 *
 * Handles prevent the referenced JavaScript object from being garbage-collected
 * unless the handle is purposely {@link JSHandle.dispose | disposed}. JSHandles
 * are auto-disposed when their associated frame is navigated away or the parent
 * context gets destroyed.
 *
 * Handles can be used as arguments for any evaluation function such as
 * {@link Page.$eval}, {@link Page.evaluate}, and {@link Page.evaluateHandle}.
 * They are resolved to their referenced object.
 *
 * @example
 *
 * ```ts
 * const windowHandle = await page.evaluateHandle(() => window);
 * ```
 *
 * @public
 */
// TODO(cap-migrate): refine TS statement
// [ts] let JSHandle = (() => {
// [ts] let _classDecorators = [moveable];
// [ts] let _classDescriptor;
// [ts] let _classExtraInitializers = [];
// [ts] let _classThis;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _getProperty_decorators;
// [ts] let _getProperties_decorators;
// [ts] (class {
// [ts] static { _classThis = this; }
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(null) else void 0;
// [ts] __esDecorate(this, null, _getProperty_decorators, { kind: "method", name: "getProperty", static: false, private: false, access: { has: obj => "getProperty" == obj, get: obj => obj.getProperty }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _getProperties_decorators, { kind: "method", name: "getProperties", static: false, private: false, access: { has: obj => "getProperties" == obj, get: obj => obj.getProperties }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(null, _classDescriptor = { value: _classThis }, _classDecorators, { kind: "class", name: _classThis.name, metadata: _metadata }, null, _classExtraInitializers);
// [ts] _classThis = _classDescriptor.value;
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(_classThis, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] __runInitializers(_classThis, _classExtraInitializers);
// [ts] }
// [ts] _priv_logger = __runInitializers(this, _instanceExtraInitializers);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] constructor: (logger) => {
// [ts] _._priv_logger = logger;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] get logger() {
// [ts] return _._priv_logger;
// [ts] }
// [ts] /**
// [ts] * Evaluates the given function with the current handle as its first argument.
// [ts] */
// [ts] evaluate: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluate.name, pageFunction);
// [ts] return await _.realm.evaluate(pageFunction, this, ...args);
// [ts] }
// [ts] /**
// [ts] * Evaluates the given function with the current handle as its first argument.
// [ts] *
// [ts] */
// [ts] evaluateHandle: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, pageFunction);
// [ts] return await _.realm.evaluateHandle(pageFunction, this, ...args);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] getProperty: async (propertyName) => {
// [ts] return await _.evaluateHandle((object, propertyName) => {
// [ts] return object[propertyName];
// [ts] }, propertyName);
// [ts] }
// [ts] /**
// [ts] * Gets a map of handles representing the properties of the current handle.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const listHandle = await page.evaluateHandle(() => document.body.children);
// [ts] * const properties = await listHandle.getProperties();
// [ts] * const children = [];
// [ts] * for (const property of properties.values()) {
// [ts] *   const element = property.asElement();
// [ts] *   if (element) {
// [ts] *     children.push(element);
// [ts] *   }
// [ts] * }
// [ts] * children; // holds elementHandles to all children of document.body
// [ts] * ```
// [ts] */
// [ts] getProperties: async () => {
// [ts] const propertyNames = await _.evaluate(object => {
// [ts] return Object.keys(object ?? {});
// [ts] });
// [ts] const map = Map.init();
// [ts] const results = await joinAll(propertyNames.map(key => { // migrated: Promise.all -> joinAll
// [ts] return _.getProperty(key);
// [ts] }));
// [ts] for (const [key, value] of Object.entries(propertyNames)) {
// [ts] const env_1 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_1, results[key], false);
// [ts] if (handle) {
// [ts] map.set(value, handle.move());
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
// [ts] env_1.error = e_1;
// [ts] env_1.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_1);
// [ts] }
// [ts] }
// [ts] return map;
// [ts] }
// [ts] [(_getProperty_decorators = [throwIfDisposed()], _getProperties_decorators = [throwIfDisposed()], disposeSymbol)]() {
// [ts] return void this[asyncDisposeSymbol]().catch(error => {
// [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] });
// [ts] }
// [ts] [asyncDisposeSymbol]() {
// [ts] return _.dispose();
// [ts] }
// [ts] });
// [ts] return _classThis;
// [ts] })();

export { JSHandle };
