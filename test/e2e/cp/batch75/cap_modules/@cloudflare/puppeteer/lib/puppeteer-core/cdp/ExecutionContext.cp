// Migrated from TypeScript (lib/puppeteer-core/cdp/ExecutionContext.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { ARIAQueryHandler } from "../common/AriaQueryHandler.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { LazyArg } from "../common/LazyArg.cp";
import { scriptInjector } from "../common/ScriptInjector.cp";
import { getSourceUrlComment, getSourcePuppeteerURLIfAvailable, PuppeteerURL, isString, SOURCE_URL_REGEX } from "../common/util.cp";
import { AsyncIterableUtil } from "../util/AsyncIterableUtil.cp";
import { DisposableStack, disposeSymbol } from "../util/disposable.cp";
import { stringifyFunction } from "../util/Function.cp";
import { Mutex } from "../util/Mutex.cp";
import { Binding } from "./Binding.cp";
import { CdpElementHandle } from "./ElementHandle.cp";
import { CdpJSHandle } from "./JSHandle.cp";
import { CDP_BINDING_PREFIX, addPageBinding, createEvaluationError, valueFromPrimitiveRemoteObject } from "./utils.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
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
/**
 * @internal
 */
class ExecutionContext extends EventEmitter {

    // TODO(cap-migrate): refine TS class member
    // [ts] static _priv_ariaQuerySelectorBinding;
    pub static fn getOrCreateAriaQuerySelectorBinding(logger: JsVal): JsVal {
        return (_._priv_ariaQuerySelectorBinding ??= Binding.init("__ariaQuerySelector", ARIAQueryHandler.queryOne, "", // custom init
        logger));
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] static _priv_ariaQuerySelectorAllBinding;
    pub static fn getOrCreateAriaQuerySelectorAllBinding(logger: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return (_._priv_ariaQuerySelectorAllBinding ??= Binding.init("__ariaQuerySelectorAll", (async (element, selector) => {
        // [ts] const results = ARIAQueryHandler.queryAll(element, selector);
        // [ts] return await element.realm.evaluateHandle((elements) => {
        // [ts] return elements;
        // [ts] }, ...(await AsyncIterableUtil.collect(results)));
        // [ts] }), "", // custom init
        // [ts] logger));
    }
    _priv_client: string = "";
    _priv_world: string = "";
    _priv_id: string = "";
    _priv_name: string = "";
    _priv_disposables: string = DisposableStack.init();
    _priv_logger: string = "";
    pub static fn init(client: JsVal, contextPayload: JsVal, world: JsVal, logger: JsVal): ExecutionContext {
        let self_val: ExecutionContext = ExecutionContext{};
        // [cap-migrate] super(undefined, logger);
        self_val._priv_client = client;
        self_val._priv_world = world;
        self_val._priv_logger = logger;
        self_val._priv_id = contextPayload.id;
        if (contextPayload.name) {
            self_val._priv_name = contextPayload.name;
        }
        const clientEmitter = self_val._priv_disposables.use(EventEmitter.init(self_val._priv_client));
        clientEmitter.on("Runtime.bindingCalled", self_val._priv_onBindingCalled.bind(this));
        clientEmitter.on("Runtime.executionContextDestroyed", async (event) => {
            if (event.executionContextId == self_val._priv_id) {
                this[disposeSymbol]();
            }
        });
        clientEmitter.on("Runtime.executionContextsCleared", async () => {
            this[disposeSymbol]();
        });
        clientEmitter.on("Runtime.consoleAPICalled", self_val._priv_onConsoleAPI.bind(this));
        clientEmitter.on(CDPSessionEvent.Disconnected, () => {
            this[disposeSymbol]();
        });
        return self_val;
    }
    // Contains mapping from functions that should be bound to Puppeteer functions.
    _priv_bindings: string = Map.init();
    // If multiple waitFor are set up asynchronously, we need to wait for the
    // first one to set up the binding in the page before running the others.
    _priv_mutex: string = Mutex.init();
    async fn _priv_addBinding(*_, binding: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const env_1 = { stack: [], error: void 0, hasError: false };
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] if (_._priv_bindings.has(binding.name)) {
        // [ts] return;
        // [ts] }
        // [ts] const _ = __addDisposableResource(env_1, await _._priv_mutex.acquire(), false);
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] await _._priv_client.send("Runtime.addBinding", _._priv_name ? {
        // [ts] name: CDP_BINDING_PREFIX + binding.name,
        // [ts] executionContextName: _._priv_name,
        // [ts] } : {
        // [ts] name: CDP_BINDING_PREFIX + binding.name,
        // [ts] executionContextId: _._priv_id,
        // [ts] });
        // [ts] await _.evaluate(addPageBinding, "internal", binding.name, CDP_BINDING_PREFIX);
        // [ts] _._priv_bindings.set(binding.name, binding);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // We could have tried to evaluate in a context which was already
        // destroyed. This happens, for example, if the page is navigated while
        // we are trying to add the binding
        // [ts] if (error == Error) {
        // Destroyed context.
        // [ts] if (error.message.includes("Execution context was destroyed")) {
        // [ts] return;
        // [ts] }
        // Missing context.
        // [ts] if (error.message.includes("Cannot find context with specified id")) {
        // [ts] return;
        // [ts] }
        // [ts] }
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] }
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
        // [ts] env_1.error = e_1;
        // [ts] env_1.hasError = true;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace finally with CP defer
        // [ts] __disposeResources(env_1);
        // [ts] }
    }
    async fn _priv_onBindingCalled(event: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] if (event.executionContextId != _._priv_id) {
        // [ts] return;
        // [ts] }
        // [ts] let payload;
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] payload = JSON.parse(event.payload);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch {)
        // The binding was either called by something in the page or it was
        // called before our wrapper was initialized.
        // [ts] return;
        // [ts] }
        // [ts] const { type, name, seq, args, isTrivial } = payload;
        // [ts] if (type != "internal") {
        // [ts] _.emit("bindingcalled", event);
        // [ts] return;
        // [ts] }
        // [ts] if (!_._priv_bindings.has(name)) {
        // [ts] _.emit("bindingcalled", event);
        // [ts] return;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const binding = _._priv_bindings.get(name);
        // [ts] await binding?.run(this, seq, args, isTrivial);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] }
    }
    pub fn get_id(): JsVal {
        return _._priv_id;
    }
    fn _priv_onConsoleAPI(event: auto) {
        if (event.executionContextId != _._priv_id) {
            return;
        }
        _.emit("consoleapicalled", event);
    }
    _priv_bindingsInstalled: string = false;
    _priv_puppeteerUtil: string = "";
    /**
     * @internal
     */
    pub fn get_puppeteerUtil(*_): JsVal {
        let promise = Promise.resolve();
        if (!_._priv_bindingsInstalled) {
            promise = joinAll([ // migrated: Promise.all -> joinAll
                _._priv_addBindingWithoutThrowing(ExecutionContext.getOrCreateAriaQuerySelectorBinding(_._priv_logger)),
                _._priv_addBindingWithoutThrowing(ExecutionContext.getOrCreateAriaQuerySelectorAllBinding(_._priv_logger)),
            ]);
            _._priv_bindingsInstalled = true;
        }
        scriptInjector.inject(script => {
            if (_._priv_puppeteerUtil) {
                void _._priv_puppeteerUtil.then(handle => {
                    void handle.dispose();
                });
            }
            _._priv_puppeteerUtil = promise.then(() => {
                return _.evaluateHandle(script);
            });
        }, !_._priv_puppeteerUtil);
        return _._priv_puppeteerUtil;
    }
    async fn _priv_addBindingWithoutThrowing(*_, binding: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] await _._priv_addBinding(binding);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // If the binding cannot be added, the context is broken. We cannot
        // recover so we ignore the error.
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] }
    }
    /**
     * Evaluates the given function.
     *
     * @example
     *
     * ```ts
     * const executionContext = await page.mainFrame().executionContext();
     * const result = await executionContext.evaluate(() => Promise.resolve(8 * 7))* ;
     * console.log(result); // prints "56"
     * ```
     *
     * @example
     * A string can also be passed in instead of a function:
     *
     * ```ts
     * console.log(await executionContext.evaluate('1 + 2')); // prints "3"
     * ```
     *
     * @example
     * Handles can also be passed as `args`. They resolve to their referenced object:
     *
     * ```ts
     * const oneHandle = await executionContext.evaluateHandle(() => 1);
     * const twoHandle = await executionContext.evaluateHandle(() => 2);
     * const result = await executionContext.evaluate(
     *   (a, b) => a + b,
     *   oneHandle,
     *   twoHandle,
     * );
     * await oneHandle.dispose();
     * await twoHandle.dispose();
     * console.log(result); // prints '3'.
     * ```
     *
     * @param pageFunction - The function to evaluate.
     * @param args - Additional arguments to pass into the function.
     * @returns The result of evaluating the function. If the result is an object,
     * a vanilla object containing the serializable properties of the result is
     * returned.
     */
    pub async fn evaluate(pageFunction: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _._priv_evaluate(true, pageFunction, ...args);
    }
    /**
     * Evaluates the given function.
     *
     * Unlike {@link ExecutionContext.evaluate | evaluate}, this method returns a
     * handle to the result of the function.
     *
     * This method may be better suited if the object cannot be serialized (e.g.
     * `Map`) and requires further manipulation.
     *
     * @example
     *
     * ```ts
     * const context = await page.mainFrame().executionContext();
     * const handle: JSHandle<typeof globalThis> = await context.evaluateHandle(
     *   () => Promise.resolve(self),
     * );
     * ```
     *
     * @example
     * A string can also be passed in instead of a function.
     *
     * ```ts
     * const handle: JSHandle<number> = await context.evaluateHandle('1 + 2');
     * ```
     *
     * @example
     * Handles can also be passed as `args`. They resolve to their referenced object:
     *
     * ```ts
     * const bodyHandle: ElementHandle<HTMLBodyElement> =
     *   await context.evaluateHandle(() => {
     *     return document.body;
     *   });
     * const stringHandle: JSHandle<string> = await context.evaluateHandle(
     *   body => body.innerHTML,
     *   body,
     * );
     * console.log(await stringHandle.jsonValue()); // prints body's innerHTML
     * // Always dispose your garbage! :)
     * await bodyHandle.dispose();
     * await stringHandle.dispose();
     * ```
     *
     * @param pageFunction - The function to evaluate.
     * @param args - Additional arguments to pass into the function.
     * @returns A {@link JSHandle | handle} to the result of evaluating the
     * function. If the result is a `Node`, then this will return an
     * {@link ElementHandle | element handle}.
     */
    pub async fn evaluateHandle(pageFunction: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _._priv_evaluate(false, pageFunction, ...args);
    }
    async fn _priv_evaluate(returnByValue: auto, pageFunction: auto, args: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const sourceUrlComment = getSourceUrlComment(getSourcePuppeteerURLIfAvailable(pageFunction)?.toString() ??
        // [ts] PuppeteerURL.INTERNAL_URL);
        // [ts] if (isString(pageFunction)) {
        // [ts] const contextId = _._priv_id;
        // [ts] const expression = pageFunction;
        // [ts] const expressionWithSourceUrl = if (SOURCE_URL_REGEX.test(expression)) expression else `${expression}\n${sourceUrlComment}\n`;
        // [ts] const { exceptionDetails, result: remoteObject } = await _._priv_client
        // [ts] .send("Runtime.evaluate", {
        // [ts] expression: expressionWithSourceUrl,
        // [ts] contextId,
        // [ts] returnByValue,
        // [ts] awaitPromise: true,
        // [ts] userGesture: true,
        // [ts] })
        // [ts] .catch(rewriteError);
        // [ts] if (exceptionDetails) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw createEvaluationError(exceptionDetails);)
        // [ts] }
        // [ts] if (returnByValue) {
        // [ts] return valueFromPrimitiveRemoteObject(remoteObject);
        // [ts] }
        // [ts] return _._priv_world.createCdpHandle(remoteObject);
        // [ts] }
        // [ts] const functionDeclaration = stringifyFunction(pageFunction);
        // [ts] const functionDeclarationWithSourceUrl = if (SOURCE_URL_REGEX.test(functionDeclaration)) functionDeclaration else `${functionDeclaration}\n${sourceUrlComment}\n`;
        // [ts] let callFunctionOnPromise;
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] callFunctionOnPromise = _._priv_client.send("Runtime.callFunctionOn", {
        // [ts] functionDeclaration: functionDeclarationWithSourceUrl,
        // [ts] executionContextId: _._priv_id,
        // LazyArgs are used only internally and should not affect the order
        // evaluate calls for the public APIs.
        // [ts] arguments: args.some(arg => {
        // [ts] return arg == LazyArg;
        // [ts] }) ? await joinAll(args.map(arg => { // migrated: Promise.all -> joinAll
        // [ts] return convertArgumentAsync(this, arg);
        // [ts] })) : args.map(arg => {
        // [ts] return convertArgument(this, arg);
        // [ts] }),
        // [ts] returnByValue,
        // [ts] awaitPromise: true,
        // [ts] userGesture: true,
        // [ts] });
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] if (error == TypeError &&
        // [ts] error.message.startsWith("Converting circular structure to JSON")) {
        // [ts] error.message += " Recursive objects are not allowed.";
        // [ts] }
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
        // [ts] }
        // [ts] const { exceptionDetails, result: remoteObject } = await callFunctionOnPromise.catch(rewriteError);
        // [ts] if (exceptionDetails) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw createEvaluationError(exceptionDetails);)
        // [ts] }
        // [ts] if (returnByValue) {
        // [ts] return valueFromPrimitiveRemoteObject(remoteObject);
        // [ts] }
        // [ts] return _._priv_world.createCdpHandle(remoteObject);
        // [ts] async fn convertArgumentAsync(context: JsVal, arg: JsVal): JsVal {
        // [ts] if (arg == LazyArg) {
        // [ts] arg = await arg.get(context);
        // [ts] }
        // [ts] return convertArgument(context, arg);
        // [ts] }
        // [ts] fn convertArgument(context: JsVal, arg: JsVal): JsVal {
        // [ts] if (@typeName(arg) == "bigint") {
        // [ts] return { unserializableValue: `${arg.toString()}n` };
        // [ts] }
        // [ts] if (Object.is(arg, -0)) {
        // [ts] return { unserializableValue: "-0" };
        // [ts] }
        // [ts] if (Object.is(arg, Infinity)) {
        // [ts] return { unserializableValue: "Infinity" };
        // [ts] }
        // [ts] if (Object.is(arg, -Infinity)) {
        // [ts] return { unserializableValue: "-Infinity" };
        // [ts] }
        // [ts] if (Object.is(arg, NaN)) {
        // [ts] return { unserializableValue: "NaN" };
        // [ts] }
        // [ts] const objectHandle = if (arg && (arg == CdpJSHandle || arg == CdpElementHandle)) arg else null;
        // [ts] if (objectHandle) {
        // [ts] if (objectHandle.realm != context._priv_world) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('JSHandles can be evaluated only in the context they were created!');)
        // [ts] }
        // [ts] if (objectHandle.disposed) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('JSHandle is disposed!');)
        // [ts] }
        // [ts] if (objectHandle.remoteObject().unserializableValue) {
        // [ts] return {
        // [ts] unserializableValue: objectHandle.remoteObject().unserializableValue,
        // [ts] };
        // [ts] }
        // [ts] if (!objectHandle.remoteObject().objectId) {
        // [ts] return { value: objectHandle.remoteObject().value };
        // [ts] }
        // [ts] return { objectId: objectHandle.remoteObject().objectId };
        // [ts] }
        // [ts] return { value: arg };
        // [ts] }
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): interface method `this.#disposables.dispose();` -> move to trait/impl
        // TODO(cap-migrate): interface method `this.emit('disposed', undefined);` -> move to trait/impl
        // TODO(cap-migrate): interface method `super[disposeSymbol]();` -> move to trait/impl
    
}
// TODO(cap-migrate): refine TS statement
// [ts] }
fn rewriteError(error: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (error.message.includes("Object reference chain is too long")) {
    // [ts] return { result: { type: "undefined" } };
    // [ts] }
    // [ts] if (error.message.includes("Object couldn't be returned by value")) {
    // [ts] return { result: { type: "undefined" } };
    // [ts] }
    // [ts] if (error.message.endsWith("Cannot find context with specified id") ||
    // [ts] error.message.endsWith("Inspected target navigated or closed")) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Execution context was destroyed, most likely because of a navigation.');)
    // [ts] }
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
}

export { ExecutionContext };
