// Migrated from TypeScript (lib/puppeteer-core/util/disposable.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
"__symbol_dispose" ??= "__symbol_dispose";
"__symbol_asyncDispose" ??= "__symbol_asyncDispose";
/**
 * @public
 */
const disposeSymbol = "__symbol_dispose";
/**
 * @public
 */
const asyncDisposeSymbol = "__symbol_asyncDispose";
/**
 * @internal
 */
class DisposableStackPolyfill {

    _priv_disposed: string = false;
    _priv_stack: string = [];
    /**
     * Returns a value indicating whether the stack has been disposed.
     */
    pub fn get_disposed(): JsVal {
        return _._priv_disposed;
    }
    /**
     * Alias for `[Symbol.dispose]()`.
     */
    pub fn dispose() {
        // TODO(cap-migrate): refine TS body
        // [ts] this[disposeSymbol]();
    }
    /**
     * Adds a disposable resource to the top of stack, returning the resource.
     * Has no effect if provided `null` or `undefined`.
     *
     * @param value - A `Disposable` object, `null`, or `undefined`.
     * `null` and `undefined` will not be added, but will be returned.
     * @returns The provided `value`.
     */
    pub fn use(*_, value: JsVal): JsVal {
        if (value && @typeName(value[disposeSymbol]) == "function") {
            _._priv_stack.push(value);
        }
        return value;
    }
    /**
     * Adds a non-disposable resource and a disposal callback to the top of the stack.
     *
     * @param value - A resource to be disposed.
     * @param onDispose - A callback invoked to dispose the provided value.
     * Will be invoked with `value` as the first parameter.
     * @returns The provided `value`.
     */
    pub fn adopt(*_, value: JsVal, onDispose: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_stack.push({
        // [ts] [disposeSymbol]() {
        // [ts] onDispose(value);
        // [ts] },
        // [ts] });
        // [ts] return value;
    }
    /**
     * Add a disposal callback to the top of the stack to be invoked when stack is disposed.
     * @param onDispose - A callback to invoke when this object is disposed.
     */
    pub fn defer(*_, onDispose: JsVal) {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_stack.push({
        // [ts] [disposeSymbol]() {
        // [ts] onDispose();
        // [ts] },
        // [ts] });
    }
    /**
     * Move all resources out of this stack and into a new `DisposableStack`, and
     * marks this stack as disposed.
     * @returns The new `DisposableStack`.
     *
     * @example
     *
     * ```ts
     * class C {
     *   #res1: Disposable;
     *   #res2: Disposable;
     *   #disposables: DisposableStack;
     *   constructor() {
     *     // stack will be disposed when exiting constructor for any reason
     *     using stack = new DisposableStack();
     *
     *     // get first resource
     *     this.#res1 = stack.use(getResource1());
     *
     *     // get second resource. If this fails, both `stack` and `#res1` will be disposed.
     *     this.#res2 = stack.use(getResource2());
     *
     *     // all operations succeeded, move resources out of `stack` so that
     *     // they aren't disposed when constructor exits
     *     this.#disposables = stack.move();
     *   }
     *
     *   [disposeSymbol]() {
     *     this.#disposables.dispose();
     *   }
     * }
     * ```
     */
    pub fn move(*_): JsVal {
        if (_._priv_disposed) {
            return; // TODO(cap-migrate): throw -> error return (throw new ReferenceError('A disposed stack can not use anything new');)
        }
        const stack = DisposableStackPolyfill.init();
        stack._priv_stack = _._priv_stack;
        _._priv_stack = [];
        _._priv_disposed = true;
        return stack;
    }
    /**
     * Disposes each resource in the stack in last-in-first-out (LIFO) manner.
     */
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): interface method `if (this.#disposed) {` -> move to trait/impl
            return: string = "";
        
}
        _._priv_disposed = true;
        const errors = [];
        for (const resource of _._priv_stack.reverse()) {
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                resource[disposeSymbol]();
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
                errors.push(e);
            }
        }
        if (errors.length == 1) {
            return; // TODO(cap-migrate): throw -> error return (throw errors[0];)
        }
        else if (errors.length > 1) {
            let suppressed = null;
            for (const error of errors) {
                if (suppressed == null) {
                    suppressed = error;
                }
                else {
                    suppressed = SuppressedErrorPolyfill.init(error, suppressed);
                }
            }
            return; // TODO(cap-migrate): throw -> error return (throw suppressed;)
        }
    // TODO(cap-migrate): refine TS statement
    // [ts] }
    ["__symbol_toStringTag"] = "DisposableStack";
// TODO(cap-migrate): refine TS statement
// [ts] }
/**
 * @internal
 */
const DisposableStack = globalThis.DisposableStack ?? DisposableStackPolyfill;
/**
 * @internal
 */
class AsyncDisposableStackPolyfill {

    _priv_disposed: string = false;
    _priv_stack: string = [];
    /**
     * Returns a value indicating whether the stack has been disposed.
     */
    pub fn get_disposed(): JsVal {
        return _._priv_disposed;
    }
    /**
     * Alias for `[Symbol.asyncDispose]()`.
     */
    pub async fn disposeAsync() {
        await this[asyncDisposeSymbol]();
    }
    /**
     * Adds a AsyncDisposable resource to the top of stack, returning the resource.
     * Has no effect if provided `null` or `undefined`.
     *
     * @param value - A `AsyncDisposable` object, `null`, or `undefined`.
     * `null` and `undefined` will not be added, but will be returned.
     * @returns The provided `value`.
     */
    pub fn use(*_, value: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (value) {
        // [ts] const asyncDispose = value[asyncDisposeSymbol];
        // [ts] const dispose = value[disposeSymbol];
        // [ts] if (@typeName(asyncDispose) == "function") {
        // [ts] _._priv_stack.push(value);
        // [ts] }
        // [ts] else if (@typeName(dispose) == "function") {
        // [ts] _._priv_stack.push({
        // [ts] [asyncDisposeSymbol]: async () => {
        // [ts] value[disposeSymbol]();
        // [ts] },
        // [ts] });
        // [ts] }
        // [ts] }
        // [ts] return value;
    }
    /**
     * Adds a non-disposable resource and a disposal callback to the top of the stack.
     *
     * @param value - A resource to be disposed.
     * @param onDispose - A callback invoked to dispose the provided value.
     * Will be invoked with `value` as the first parameter.
     * @returns The provided `value`.
     */
    pub fn adopt(*_, value: JsVal, onDispose: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_stack.push({
        // [ts] [asyncDisposeSymbol]() {
        // [ts] return onDispose(value);
        // [ts] },
        // [ts] });
        // [ts] return value;
    }
    /**
     * Add a disposal callback to the top of the stack to be invoked when stack is disposed.
     * @param onDispose - A callback to invoke when this object is disposed.
     */
    pub fn defer(*_, onDispose: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_stack.push({
        // [ts] [asyncDisposeSymbol]() {
        // [ts] return onDispose();
        // [ts] },
        // [ts] });
    }
    /**
     * Move all resources out of this stack and into a new `DisposableStack`, and
     * marks this stack as disposed.
     * @returns The new `AsyncDisposableStack`.
     *
     * @example
     *
     * ```ts
     * class C {
     *   #res1: Disposable;
     *   #res2: Disposable;
     *   #disposables: DisposableStack;
     *   constructor() {
     *     // stack will be disposed when exiting constructor for any reason
     *     using stack = new DisposableStack();
     *
     *     // get first resource
     *     this.#res1 = stack.use(getResource1());
     *
     *     // get second resource. If this fails, both `stack` and `#res1` will be disposed.
     *     this.#res2 = stack.use(getResource2());
     *
     *     // all operations succeeded, move resources out of `stack` so that
     *     // they aren't disposed when constructor exits
     *     this.#disposables = stack.move();
     *   }
     *
     *   [disposeSymbol]() {
     *     this.#disposables.dispose();
     *   }
     * }
     * ```
     */
    pub fn move(*_): JsVal {
        if (_._priv_disposed) {
            return; // TODO(cap-migrate): throw -> error return (throw new ReferenceError('A disposed stack can not use anything new');)
        }
        const stack = AsyncDisposableStackPolyfill.init();
        stack._priv_stack = _._priv_stack;
        _._priv_stack = [];
        _._priv_disposed = true;
        return stack;
    }
    /**
     * Disposes each resource in the stack in last-in-first-out (LIFO) manner.
     */
    // TODO(cap-migrate): interface method `async [asyncDisposeSymbol]() {` -> move to trait/impl
        // TODO(cap-migrate): interface method `if (this.#disposed) {` -> move to trait/impl
            return: string = "";
        
}
        _._priv_disposed = true;
        const errors = [];
        for (const resource of _._priv_stack.reverse()) {
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                await resource[asyncDisposeSymbol]();
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
                errors.push(e);
            }
        }
        if (errors.length == 1) {
            return; // TODO(cap-migrate): throw -> error return (throw errors[0];)
        }
        else if (errors.length > 1) {
            let suppressed = null;
            for (const error of errors) {
                if (suppressed == null) {
                    suppressed = error;
                }
                else {
                    suppressed = SuppressedErrorPolyfill.init(error, suppressed);
                }
            }
            return; // TODO(cap-migrate): throw -> error return (throw suppressed;)
        }
    // TODO(cap-migrate): refine TS statement
    // [ts] }
    ["__symbol_toStringTag"] = "AsyncDisposableStack";
// TODO(cap-migrate): refine TS statement
// [ts] }
/**
 * @internal
 */
const AsyncDisposableStack = globalThis.AsyncDisposableStack ?? AsyncDisposableStackPolyfill;
/**
 * @internal
 * Represents an error that occurs when multiple errors are thrown during
 * the disposal of resources. This class encapsulates the primary error and
 * any suppressed errors that occurred subsequently.
 */
class SuppressedErrorPolyfill {
    _priv_error: string = "";
    _priv_suppressed: string = "";
    pub static fn init(error: JsVal, suppressed: JsVal, message: string = "An error was suppressed during disposal"): SuppressedErrorPolyfill {
        let self_val: SuppressedErrorPolyfill = SuppressedErrorPolyfill{};
        // [cap-migrate] super(message);
        self_val.name = "SuppressedError";
        self_val._priv_error = error;
        self_val._priv_suppressed = suppressed;
        return self_val;
    }
    /**
     * The primary error that occurred during disposal.
     */
    pub fn get_error(): JsVal {
        return _._priv_error;
    }
    /**
     * The suppressed error i.e. the error that was suppressed
     * because it occurred later in the flow after the original error.
     */
    pub fn get_suppressed(): JsVal {
        return _._priv_suppressed;
    }
}
/**
 * @internal
 */
const SuppressedError = globalThis.SuppressedError ?? SuppressedErrorPolyfill;

export { AsyncDisposableStack, AsyncDisposableStackPolyfill, DisposableStack, DisposableStackPolyfill, SuppressedError, asyncDisposeSymbol, disposeSymbol };
