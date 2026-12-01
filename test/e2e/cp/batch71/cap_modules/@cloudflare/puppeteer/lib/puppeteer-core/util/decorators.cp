// Migrated from TypeScript (lib/puppeteer-core/util/decorators.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { disposeSymbol, asyncDisposeSymbol } from "./disposable.cp";
import { Mutex } from "./Mutex.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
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
const instances = WeakSet.init();
fn moveable(Class: JsVal, _unused: JsVal): JsVal {
    let hasDispose = false;
    if (Class.prototype[disposeSymbol]) {
        const dispose = Class.prototype[disposeSymbol];
        Class.prototype[disposeSymbol] = () => {
            if (instances.has(this)) {
                instances.delete(this);
                return;
            }
            return dispose.call(this);
        };
        hasDispose = true;
    }
    if (Class.prototype[asyncDisposeSymbol]) {
        const asyncDispose = Class.prototype[asyncDisposeSymbol];
        Class.prototype[asyncDisposeSymbol] = () => {
            if (instances.has(this)) {
                instances.delete(this);
                return;
            }
            return asyncDispose.call(this);
        };
        hasDispose = true;
    }
    if (hasDispose) {
    }
    return Class;
}
// TODO(cap-migrate): refine TS function
// [ts] fn throwIfDisposed(message: auto = value = > { return `Attempted to use disposed ${value.constructor.name}.`; }) {
// [ts] return (target, _unused) => {
// [ts] return (args) => {
// [ts] if (_.disposed) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(message(this));)
// [ts] }
// [ts] return target.call(this, ...args);
// [ts] };
// [ts] };
// [ts] }
/**
 * The decorator only invokes the target if the target has not been invoked with
 * the same arguments before. The decorated method throws an error if it's
 * invoked with a different number of elements: if you decorate a method, it
 * should have the same number of arguments
 *
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn invokeAtMostOnceForArguments(target: []this: unknown, ...args: any, _unused: string): string {
// [ts] const cache = WeakMap.init();
// [ts] let cacheDepth = -1;
// [ts] return (args) => {
// [ts] if (cacheDepth == -1) {
// [ts] cacheDepth = args.length;
// [ts] }
// [ts] if (cacheDepth != args.length) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Memoized method was called with the wrong number of arguments');)
// [ts] }
// [ts] let freshArguments = false;
// [ts] let cacheIterator = cache;
// [ts] for (const arg of args) {
// [ts] if (cacheIterator.has(arg)) {
// [ts] cacheIterator = cacheIterator.get(arg);
// [ts] }
// [ts] else {
// [ts] freshArguments = true;
// [ts] cacheIterator.set(arg, WeakMap.init());
// [ts] cacheIterator = cacheIterator.get(arg);
// [ts] }
// [ts] }
// [ts] if (!freshArguments) {
// [ts] return;
// [ts] }
// [ts] return target.call(this, ...args);
// [ts] };
// [ts] }
fn guarded(getKey: auto = () => { return this; }) {
    // TODO(cap-migrate): refine TS body
    // [ts] return (target, _unused) => {
    // [ts] const mutexes = WeakMap.init();
    // [ts] return async (args) => {
    // [ts] const env_1 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const key = getKey.call(this);
    // [ts] let mutex = mutexes.get(key);
    // [ts] if (!mutex) {
    // [ts] mutex = Mutex.init();
    // [ts] mutexes.set(key, mutex);
    // [ts] }
    // [ts] const _ = __addDisposableResource(env_1, await mutex.acquire(), true);
    // [ts] return await target.call(this, ...args);
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
    // [ts] env_1.error = e_1;
    // [ts] env_1.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] const result_1 = __disposeResources(env_1);
    // [ts] if (result_1) {
    // [ts] await result_1;
    // [ts] }
    // [ts] }
    // [ts] };
    // [ts] };
}

export { guarded, invokeAtMostOnceForArguments, moveable, throwIfDisposed };
