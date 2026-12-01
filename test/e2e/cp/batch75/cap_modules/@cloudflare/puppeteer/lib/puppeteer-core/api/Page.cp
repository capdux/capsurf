// Migrated from TypeScript (lib/puppeteer-core/api/Page.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { ReplaySubject, mergeMap, mergeScan, takeUntil, startWith, raceWith, map, firstValueFrom, distinctUntilChanged, switchMap, merge, from, first, concat, filter, take, of, EMPTY, timer } from "../third_party/rxjs/rxjs.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { TargetCloseError } from "../common/Errors.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { TimeoutSettings } from "../common/TimeoutSettings.cp";
import { fromEmitterEvent, withSourcePuppeteerURLIfNone, filterAsync, fromAbortSignal, timeout, NETWORK_IDLE_TIME, isString } from "../common/util.cp";
import { environment } from "../environment.cp";
import { guarded } from "../util/decorators.cp";
import { DisposableStack, AsyncDisposableStack, disposeSymbol, asyncDisposeSymbol } from "../util/disposable.cp";
import { stringToTypedArray } from "../util/encoding.cp";
import { NodeLocator, FunctionLocator, Locator } from "./locators/locators.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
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
 * @internal
 */
fn setDefaultScreenshotOptions(options: ScreenshotOptions) {
    options.optimizeForSpeed ??= false;
    options.type ??= "png";
    options.fromSurface ??= true;
    options.fullPage ??= false;
    options.omitBackground ??= false;
    options.encoding ??= "binary";
    options.captureBeyondViewport ??= true;
}
/**
 * Page provides methods to interact with a single tab or
 * {@link https://developer.chrome.com/extensions/background_pages | extension background page}
 * in the browser.
 *
 * :::note
 *
 * One Browser instance might have multiple Page instances.
 *
 * :::
 *
 * @example
 * This example creates a page, navigates it to a URL, and then saves a screenshot:
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * const page = await browser.newPage();
 * await page.goto('https://example.com');
 * await page.screenshot({path: 'screenshot.png'});
 * await browser.close();
 * ```
 *
 * The Page class extends from Puppeteer's {@link EventEmitter} class and will
 * emit various events which are documented in the {@link PageEvent} enum.
 *
 * @example
 * This example logs a message for a single page `load` event:
 *
 * ```ts
 * page.once('load', () => console.log('Page loaded!'));
 * ```
 *
 * To unsubscribe from events use the {@link EventEmitter.off} method:
 *
 * ```ts
 * function logRequest(interceptedRequest) {
 *   console.log('A request was made:', interceptedRequest.url());
 * }
 * page.on('request', logRequest);
 * // Sometime later...
 * page.off('request', logRequest);
 * ```
 *
 * @public
 */
// TODO(cap-migrate): refine TS statement
// [ts] let Page = (() => {
// [ts] let _classSuper = EventEmitter;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _screenshot_decorators;
// [ts] return class Page extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] __esDecorate(this, null, _screenshot_decorators, { kind: "method", name: "screenshot", static: false, private: false, access: { has: obj => "screenshot" == obj, get: obj => obj.screenshot }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _isDragging = (__runInitializers(this, _instanceExtraInitializers), false);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _timeoutSettings = TimeoutSettings.init();
// [ts] /**
// [ts] * Internal API to get an implementation-specific identifier
// [ts] * for the tab. In Chrome, it is a tab target id. If unknown,
// [ts] * returns an empty string.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] _tabId = "";
// [ts] _priv_requestHandlers = WeakMap.init();
// [ts] _priv_inflight$ = ReplaySubject.init(1);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] logger;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] constructor: (logger) => {
// [ts] super(null, logger);
// [ts] _.logger = logger;
// [ts] fromEmitterEvent(this, "request" /* PageEvent.Request */)
// [ts] .pipe(mergeMap(originalRequest => {
// [ts] return concat(of(1), merge(fromEmitterEvent(this, "requestfailed" /* PageEvent.RequestFailed */), fromEmitterEvent(this, "requestfinished" /* PageEvent.RequestFinished */), fromEmitterEvent(this, "response" /* PageEvent.Response */).pipe(map(response => {
// [ts] return response.request();
// [ts] }))).pipe(filter(request => {
// [ts] return request.id == originalRequest.id;
// [ts] }), take(1), map(() => {
// [ts] return -1;
// [ts] })));
// [ts] }), mergeScan((acc, addend) => {
// [ts] return of(acc + addend);
// [ts] }, 0), takeUntil(fromEmitterEvent(this, "close" /* PageEvent.Close */)), startWith(0))
// [ts] .subscribe(_._priv_inflight$);
// [ts] }
// [ts] /**
// [ts] * Listen to page events.
// [ts] *
// [ts] * @remarks
// [ts] * This method exists to define event typings and handle proper wireup of
// [ts] * cooperative request interception. Actual event listening and dispatching is
// [ts] * delegated to {@link EventEmitter}.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] on: (type, handler) => {
// [ts] if (type != "request" /* PageEvent.Request */) {
// [ts] return super.on(type, handler);
// [ts] }
// [ts] let wrapper = _._priv_requestHandlers.get(handler);
// [ts] if (wrapper == null) {
// [ts] wrapper = (event) => {
// [ts] event.enqueueInterceptAction(() => {
// [ts] return handler(event);
// [ts] });
// [ts] };
// [ts] _._priv_requestHandlers.set(handler, wrapper);
// [ts] }
// [ts] return super.on(type, wrapper);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] off: (type, handler) => {
// [ts] if (type == "request" /* PageEvent.Request */) {
// [ts] handler =
// [ts] _._priv_requestHandlers.get(handler) || handler;
// [ts] }
// [ts] return super.off(type, handler);
// [ts] }
// [ts] /**
// [ts] * {@inheritDoc Accessibility}
// [ts] */
// [ts] get accessibility() {
// [ts] return _.mainFrame().accessibility;
// [ts] }
// [ts] locator: (input) => {
// [ts] if (@typeName(input) == "string") {
// [ts] return NodeLocator.create(this, input);
// [ts] }
// [ts] else {
// [ts] return FunctionLocator.create(this, input);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * A shortcut for {@link Locator.race} that does not require static imports.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] locatorRace: (locators) => {
// [ts] return Locator.race(locators);
// [ts] }
// [ts] /**
// [ts] * Finds the first element that matches the selector. If no element matches
// [ts] * the selector, the return value resolves to `null`.
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.$ | Page.mainFrame().$(selector) }.
// [ts] */
// [ts] async $(selector) {
// [ts] return await _.mainFrame().$(selector);
// [ts] }
// [ts] /**
// [ts] * Finds elements on the page that match the selector. If no elements
// [ts] * match the selector, the return value resolves to `[]`.
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.$$ | Page.mainFrame().$$(selector) }.
// [ts] */
// [ts] async $$(selector, options) {
// [ts] return await _.mainFrame().$$(selector, options);
// [ts] }
// [ts] /**
// [ts] * @remarks
// [ts] *
// [ts] * The only difference between {@link Page.evaluate | page.evaluate} and
// [ts] * `page.evaluateHandle` is that `evaluateHandle` will return the value
// [ts] * wrapped in an in-page object.
// [ts] *
// [ts] * If the function passed to `page.evaluateHandle` returns a Promise, the
// [ts] * function will wait for the promise to resolve and return its value.
// [ts] *
// [ts] * You can pass a string instead of a function (although functions are
// [ts] * recommended as they are easier to debug and use with TypeScript):
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const aHandle = await page.evaluateHandle('document');
// [ts] * ```
// [ts] *
// [ts] * @example
// [ts] * {@link JSHandle} instances can be passed as arguments to the `pageFunction`:
// [ts] *
// [ts] * ```ts
// [ts] * const aHandle = await page.evaluateHandle(() => document.body);
// [ts] * const resultHandle = await page.evaluateHandle(
// [ts] *   body => body.innerHTML,
// [ts] *   aHandle,
// [ts] * );
// [ts] * console.log(await resultHandle.jsonValue());
// [ts] * await resultHandle.dispose();
// [ts] * ```
// [ts] *
// [ts] * Most of the time this function returns a {@link JSHandle},
// [ts] * but if `pageFunction` returns a reference to an element,
// [ts] * you instead get an {@link ElementHandle} back:
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const button = await page.evaluateHandle(() =>
// [ts] *   document.querySelector('button'),
// [ts] * );
// [ts] * // can call `click` because `button` is an `ElementHandle`
// [ts] * await button.click();
// [ts] * ```
// [ts] *
// [ts] * The TypeScript definitions assume that `evaluateHandle` returns
// [ts] * a `JSHandle`, but if you know it's going to return an
// [ts] * `ElementHandle`, pass it as the generic argument:
// [ts] *
// [ts] * ```ts
// [ts] * const button = await page.evaluateHandle<ElementHandle>(...);
// [ts] * ```
// [ts] *
// [ts] * @param pageFunction - a function that is run within the page
// [ts] * @param args - arguments to be passed to the pageFunction
// [ts] */
// [ts] evaluateHandle: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, pageFunction);
// [ts] return await _.mainFrame().evaluateHandle(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * This method finds the first element within the page that matches the selector
// [ts] * and passes the result as the first argument to the `pageFunction`.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * If no element is found matching `selector`, the method will throw an error.
// [ts] *
// [ts] * If `pageFunction` returns a promise `$eval` will wait for the promise to
// [ts] * resolve and then return its value.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const searchValue = await page.$eval('#search', el => el.value);
// [ts] * const preloadHref = await page.$eval('link[rel=preload]', el => el.href);
// [ts] * const html = await page.$eval('.main-container', el => el.outerHTML);
// [ts] * ```
// [ts] *
// [ts] * If you are using TypeScript, you may have to provide an explicit type to the
// [ts] * first argument of the `pageFunction`.
// [ts] * By default it is typed as `Element`, but you may need to provide a more
// [ts] * specific sub-type:
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * // if you don't provide HTMLInputElement here, TS will error
// [ts] * // as `value` is not on `Element`
// [ts] * const searchValue = await page.$eval(
// [ts] *   '#search',
// [ts] *   (el: HTMLInputElement) => el.value,
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * The compiler should be able to infer the return type
// [ts] * from the `pageFunction` you provide. If it is unable to, you can use the generic
// [ts] * type to tell the compiler what return type you expect from `$eval`:
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * // The compiler can infer the return type in this case, but if it can't
// [ts] * // or if you want to be more explicit, provide it as the generic type.
// [ts] * const searchValue = await page.$eval<string>(
// [ts] *   '#search',
// [ts] *   (el: HTMLInputElement) => el.value,
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * @param pageFunction - the function to be evaluated in the page context.
// [ts] * Will be passed the result of the element matching the selector as its
// [ts] * first argument.
// [ts] * @param args - any additional arguments to pass through to `pageFunction`.
// [ts] *
// [ts] * @returns The result of calling `pageFunction`. If it returns an element it
// [ts] * is wrapped in an {@link ElementHandle}, else the raw value itself is
// [ts] * returned.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $eval(selector, pageFunction, ...args) {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$eval.name, pageFunction);
// [ts-skip] return await this.mainFrame().$eval(selector, pageFunction, ...args);
// [ts-skip] }
// [ts] /**
// [ts] * This method returns all elements matching the selector and passes the
// [ts] * resulting array as the first argument to the `pageFunction`.
// [ts] *
// [ts] * @remarks
// [ts] * If `pageFunction` returns a promise `$$eval` will wait for the promise to
// [ts] * resolve and then return its value.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * // get the amount of divs on the page
// [ts] * const divCount = await page.$$eval('div', divs => divs.length);
// [ts] *
// [ts] * // get the text content of all the `.options` elements:
// [ts] * const options = await page.$$eval('div > span.options', options => {
// [ts] *   return options.map(option => option.textContent);
// [ts] * });
// [ts] * ```
// [ts] *
// [ts] * If you are using TypeScript, you may have to provide an explicit type to the
// [ts] * first argument of the `pageFunction`.
// [ts] * By default it is typed as `Element[]`, but you may need to provide a more
// [ts] * specific sub-type:
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * await page.$$eval('input', elements => {
// [ts] *   return elements.map(e => e.value);
// [ts] * });
// [ts] * ```
// [ts] *
// [ts] * The compiler should be able to infer the return type
// [ts] * from the `pageFunction` you provide. If it is unable to, you can use the generic
// [ts] * type to tell the compiler what return type you expect from `$$eval`:
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const allInputValues = await page.$$eval('input', elements =>
// [ts] *   elements.map(e => e.textContent),
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * @param pageFunction - the function to be evaluated in the page context.
// [ts] * Will be passed an array of matching elements as its first argument.
// [ts] * @param args - any additional arguments to pass through to `pageFunction`.
// [ts] *
// [ts] * @returns The result of calling `pageFunction`. If it returns an element it
// [ts] * is wrapped in an {@link ElementHandle}, else the raw value itself is
// [ts] * returned.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $$eval(selector, pageFunction, ...args) {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$$eval.name, pageFunction);
// [ts-skip] return await this.mainFrame().$$eval(selector, pageFunction, ...args);
// [ts-skip] }
// [ts] /**
// [ts] * Adds a `<script>` tag into the page with the desired URL or content.
// [ts] *
// [ts] * @remarks
// [ts] * Shortcut for
// [ts] * {@link Frame.addScriptTag | page.mainFrame().addScriptTag(options)}.
// [ts] *
// [ts] * @param options - Options for the script.
// [ts] * @returns An {@link ElementHandle | element handle} to the injected
// [ts] * `<script>` element.
// [ts] */
// [ts] addScriptTag: async (options) => {
// [ts] return await _.mainFrame().addScriptTag(options);
// [ts] }
// [ts] addStyleTag: async (options) => {
// [ts] return await _.mainFrame().addStyleTag(options);
// [ts] }
// [ts] /**
// [ts] * The page's URL.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.url | page.mainFrame().url()}.
// [ts] */
// [ts] url: () => {
// [ts] return _.mainFrame().url();
// [ts] }
// [ts] /**
// [ts] * The full HTML contents of the page, including the DOCTYPE.
// [ts] */
// [ts] content: async () => {
// [ts] return await _.mainFrame().content();
// [ts] }
// [ts] /**
// [ts] * Set the content of the page.
// [ts] *
// [ts] * @param html - HTML markup to assign to the page.
// [ts] * @param options - Parameters that has some properties.
// [ts] */
// [ts] setContent: async (html, options) => {
// [ts] await _.mainFrame().setContent(html, options);
// [ts] }
// [ts] /**
// [ts] * {@inheritDoc Frame.goto}
// [ts] */
// [ts] goto: async (url, options) => {
// [ts] return await _.mainFrame().goto(url, options);
// [ts] }
// [ts] /**
// [ts] * Waits for the page to navigate to a new URL or to reload. It is useful when
// [ts] * you run code that will indirectly cause the page to navigate.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const [response] = await Promise.all([
// [ts] *   page.waitForNavigation(), // The promise resolves after navigation has finished
// [ts] *   page.click('a.my-link'), // Clicking the link will indirectly cause a navigation
// [ts] * ]);
// [ts] * ```
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Usage of the
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/API/History_API | History API}
// [ts] * to change the URL is considered a navigation.
// [ts] *
// [ts] * @param options - Navigation parameters which might have the following
// [ts] * properties:
// [ts] * @returns A `Promise` which resolves to the main resource response.
// [ts] *
// [ts] * - In case of multiple redirects, the navigation will resolve with the
// [ts] *   response of the last redirect.
// [ts] * - In case of navigation to a different anchor or navigation due to History
// [ts] *   API usage, the navigation will resolve with `null`.
// [ts] */
// [ts] waitForNavigation: async (options) => {
// [ts] return await _.mainFrame().waitForNavigation(options);
// [ts] }
// [ts] /**
// [ts] * @param urlOrPredicate - A URL or predicate to wait for
// [ts] * @param options - Optional waiting parameters
// [ts] * @returns Promise which resolves to the matched request
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const firstRequest = await page.waitForRequest(
// [ts] *   'https://example.com/resource',
// [ts] * );
// [ts] * const finalRequest = await page.waitForRequest(
// [ts] *   request => request.url() === 'https://example.com',
// [ts] * );
// [ts] * return finalRequest.response()?.ok();
// [ts] * ```
// [ts] *
// [ts] * @remarks
// [ts] * Optional Waiting Parameters have:
// [ts] *
// [ts] * - `timeout`: Maximum wait time in milliseconds, defaults to `30` seconds, pass
// [ts] *   `0` to disable the timeout. The default value can be changed by using the
// [ts] *   {@link Page.setDefaultTimeout} method.
// [ts] *
// [ts] * - `signal`: A signal object that allows you to cancel a waitForRequest call.
// [ts] */
// [ts] waitForRequest: (urlOrPredicate, options) => {
// [ts] const { timeout: ms = _._timeoutSettings.timeout(), signal } = options;
// [ts] if (@typeName(urlOrPredicate) == "string") {
// [ts] const url = urlOrPredicate;
// [ts] urlOrPredicate = (request) => {
// [ts] return request.url() == url;
// [ts] };
// [ts] }
// [ts] const observable$ = fromEmitterEvent(this, "request" /* PageEvent.Request */).pipe(filterAsync(urlOrPredicate), raceWith(timeout(ms), fromAbortSignal(signal), fromEmitterEvent(this, "close" /* PageEvent.Close */).pipe(map(() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TargetCloseError('Page closed!');)
// [ts] }))));
// [ts] return firstValueFrom(observable$);
// [ts] }
// [ts] /**
// [ts] * @param urlOrPredicate - A URL or predicate to wait for.
// [ts] * @param options - Optional waiting parameters
// [ts] * @returns Promise which resolves to the matched response.
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const firstResponse = await page.waitForResponse(
// [ts] *   'https://example.com/resource',
// [ts] * );
// [ts] * const finalResponse = await page.waitForResponse(
// [ts] *   response =>
// [ts] *     response.url() === 'https://example.com' && response.status() === 200,
// [ts] * );
// [ts] * const finalResponse = await page.waitForResponse(async response => {
// [ts] *   return (await response.text()).includes('<html>');
// [ts] * });
// [ts] * return finalResponse.ok();
// [ts] * ```
// [ts] *
// [ts] * @remarks
// [ts] * Optional Parameter have:
// [ts] *
// [ts] * - `timeout`: Maximum wait time in milliseconds, defaults to `30` seconds,
// [ts] *   pass `0` to disable the timeout. The default value can be changed by using
// [ts] *   the {@link Page.setDefaultTimeout} method.
// [ts] *
// [ts] * - `signal`: A signal object that allows you to cancel a waitForResponse call.
// [ts] */
// [ts] waitForResponse: (urlOrPredicate, options) => {
// [ts] const { timeout: ms = _._timeoutSettings.timeout(), signal } = options;
// [ts] if (@typeName(urlOrPredicate) == "string") {
// [ts] const url = urlOrPredicate;
// [ts] urlOrPredicate = (response) => {
// [ts] return response.url() == url;
// [ts] };
// [ts] }
// [ts] const observable$ = fromEmitterEvent(this, "response" /* PageEvent.Response */).pipe(filterAsync(urlOrPredicate), raceWith(timeout(ms), fromAbortSignal(signal), fromEmitterEvent(this, "close" /* PageEvent.Close */).pipe(map(() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TargetCloseError('Page closed!');)
// [ts] }))));
// [ts] return firstValueFrom(observable$);
// [ts] }
// [ts] /**
// [ts] * Waits for the network to be idle.
// [ts] *
// [ts] * @remarks The function will always wait at least the
// [ts] * set {@link WaitForNetworkIdleOptions.idleTime | IdleTime}.
// [ts] *
// [ts] * @param options - Options to configure waiting behavior.
// [ts] * @returns A promise which resolves once the network is idle.
// [ts] */
// [ts] waitForNetworkIdle: (options) => {
// [ts] return firstValueFrom(_.waitForNetworkIdle$(options));
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] waitForNetworkIdle$(options = {}) {
// [ts] const { timeout: ms = _._timeoutSettings.timeout(), idleTime = NETWORK_IDLE_TIME, concurrency = 0, signal, } = options;
// [ts] return _._priv_inflight$.pipe(map(inflight => {
// [ts] return inflight > concurrency;
// [ts] }), distinctUntilChanged(), switchMap(isInflightOverConcurrency => {
// [ts] if (isInflightOverConcurrency) {
// [ts] return EMPTY;
// [ts] }
// [ts] return timer(idleTime);
// [ts] }), map(() => { }), raceWith(timeout(ms), fromAbortSignal(signal), fromEmitterEvent(this, "close" /* PageEvent.Close */).pipe(map(() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TargetCloseError('Page closed!');)
// [ts] }))));
// [ts] }
// [ts] /**
// [ts] * Waits for a frame matching the given conditions to appear.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const frame = await page.waitForFrame(async frame => {
// [ts] *   const frameElement = await frame.frameElement();
// [ts] *   if (!frameElement) {
// [ts] *     return false;
// [ts] *   }
// [ts] *   const name = await frameElement.evaluate(el => el.getAttribute('name'));
// [ts] *   return name === 'test';
// [ts] * });
// [ts] * ```
// [ts] */
// [ts] waitForFrame: async (urlOrPredicate, options) => {
// [ts] const { timeout: ms = _.getDefaultTimeout(), signal } = options;
// [ts] const predicate = isString(urlOrPredicate) ? (frame) => {
// [ts] return urlOrPredicate == frame.url();
// [ts] } : urlOrPredicate;
// [ts] return await firstValueFrom(merge(fromEmitterEvent(this, "frameattached" /* PageEvent.FrameAttached */), fromEmitterEvent(this, "framenavigated" /* PageEvent.FrameNavigated */), from(_.frames())).pipe(filterAsync(predicate), first(), raceWith(timeout(ms), fromAbortSignal(signal), fromEmitterEvent(this, "close" /* PageEvent.Close */).pipe(map(() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TargetCloseError('Page closed.');)
// [ts] })))));
// [ts] }
// [ts] /**
// [ts] * Emulates a given device's metrics and user agent.
// [ts] *
// [ts] * To aid emulation, Puppeteer provides a list of known devices that can be
// [ts] * via {@link KnownDevices}.
// [ts] *
// [ts] * @remarks
// [ts] * This method is a shortcut for calling two methods:
// [ts] * {@link Page.(setUserAgent:2) } and {@link Page.setViewport}.
// [ts] *
// [ts] * This method will resize the page. A lot of websites don't expect phones to
// [ts] * change size, so you should emulate before navigating to the page.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * import {KnownDevices} from 'puppeteer';
// [ts] * const iPhone = KnownDevices['iPhone 17 Pro'];
// [ts] *
// [ts] * const browser = await puppeteer.launch();
// [ts] * const page = await browser.newPage();
// [ts] * await page.emulate(iPhone);
// [ts] * await page.goto('https://www.google.com');
// [ts] * // other actions...
// [ts] * await browser.close();
// [ts] * ```
// [ts] */
// [ts] emulate: async (device) => {
// [ts] await joinAll([ // migrated: Promise.all -> joinAll
// [ts] _.setUserAgent({ userAgent: device.userAgent }),
// [ts] _.setViewport(device.viewport),
// [ts] ]);
// [ts] }
// [ts] /**
// [ts] * Evaluates a function in the page's context and returns the result.
// [ts] *
// [ts] * If the function passed to `page.evaluate` returns a Promise, the
// [ts] * function will wait for the promise to resolve and return its value.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const result = await frame.evaluate(() => {
// [ts] *   return Promise.resolve(8 * 7);
// [ts] * });
// [ts] * console.log(result); // prints "56"
// [ts] * ```
// [ts] *
// [ts] * You can pass a string instead of a function (although functions are
// [ts] * recommended as they are easier to debug and use with TypeScript):
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const aHandle = await page.evaluate('1 + 2');
// [ts] * ```
// [ts] *
// [ts] * To get the best TypeScript experience, you should pass in as the
// [ts] * generic the type of `pageFunction`:
// [ts] *
// [ts] * ```ts
// [ts] * const aHandle = await page.evaluate(() => 2);
// [ts] * ```
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * {@link ElementHandle} instances (including {@link JSHandle}s) can be passed
// [ts] * as arguments to the `pageFunction`:
// [ts] *
// [ts] * ```ts
// [ts] * const bodyHandle = await page.$('body');
// [ts] * const html = await page.evaluate(body => body.innerHTML, bodyHandle);
// [ts] * await bodyHandle.dispose();
// [ts] * ```
// [ts] *
// [ts] * @param pageFunction - a function that is run within the page
// [ts] * @param args - arguments to be passed to the pageFunction
// [ts] *
// [ts] * @returns the return value of `pageFunction`.
// [ts] */
// [ts] evaluate: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluate.name, pageFunction);
// [ts] return await _.mainFrame().evaluate(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _maybeWriteTypedArrayToFile: async (path, typedArray) => {
// [ts] if (!path) {
// [ts] return;
// [ts] }
// [ts] await environment.value.writeFile(path, typedArray);
// [ts] }
// [ts] /**
// [ts] * Captures a screencast of this {@link Page | page}. Works in Chrome 153+.
// [ts] *
// [ts] * @example
// [ts] * Recording a {@link Page | page}:
// [ts] *
// [ts] * ```
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * // Launch a browser
// [ts] * const browser = await puppeteer.launch();
// [ts] *
// [ts] * // Create a new page
// [ts] * const page = await browser.newPage();
// [ts] *
// [ts] * // Go to your site.
// [ts] * await page.goto("https://www.example.com");
// [ts] *
// [ts] * // Start recording.
// [ts] * const recorder = await page.screencast({path: 'recording.webm'});
// [ts] *
// [ts] * // Do something.
// [ts] *
// [ts] * // Stop recording.
// [ts] * await recorder.stop();
// [ts] *
// [ts] * browser.close();
// [ts] * ```
// [ts] *
// [ts] * @param options - Configures screencast behavior.
// [ts] *
// [ts] * @deprecated Use {@link Page.record} instead.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * By default, all recordings will be {@link https://www.webmproject.org/ | WebM} format using
// [ts] * the {@link https://www.webmproject.org/vp9/ | VP9} video codec, with a frame rate of 30 FPS.
// [ts] *
// [ts] * You must have {@link https://ffmpeg.org/ | ffmpeg} installed on your system.
// [ts] */
// [ts] screencast: async (options) => {
// [ts] const ScreenRecorder = environment.value.ScreenRecorder;
// [ts] const [width, height, devicePixelRatio] = await _._priv_getNativePixelDimensions();
// [ts] let crop;
// [ts] if (options.crop) {
// [ts] const { x, y, width: cropWidth, height: cropHeight, } = roundRectangle(normalizeRectangle(options.crop));
// [ts] if (x < 0 || y < 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`crop.x\` and \`crop.y\` must be greater than or equal to 0.`);)
// [ts] }
// [ts] if (cropWidth <= 0 || cropHeight <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`crop.height\` and \`crop.width\` must be greater than or equal to 0.`);)
// [ts] }
// [ts] const viewportWidth = width / devicePixelRatio;
// [ts] const viewportHeight = height / devicePixelRatio;
// [ts] if (x + cropWidth > viewportWidth) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`crop.width\` cannot be larger than the viewport width (${viewportWidth}).`);)
// [ts] }
// [ts] if (y + cropHeight > viewportHeight) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`crop.height\` cannot be larger than the viewport height (${viewportHeight}).`);)
// [ts] }
// [ts] crop = {
// [ts] x: x * devicePixelRatio,
// [ts] y: y * devicePixelRatio,
// [ts] width: cropWidth * devicePixelRatio,
// [ts] height: cropHeight * devicePixelRatio,
// [ts] };
// [ts] }
// [ts] if (options.speed != null && options.speed <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`speed\` must be greater than 0.`);)
// [ts] }
// [ts] if (options.scale != null && options.scale <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`\`scale\` must be greater than 0.`);)
// [ts] }
// [ts] if (options.path && environment.value.path) {
// [ts] await environment.value.mkdir(environment.value.path.dirname(options.path), { recursive: options.overwrite ?? true });
// [ts] }
// [ts] const stream = options.path ? environment.value.createWriteStream(options.path, {
// [ts] encoding: "binary",
// [ts] overwrite: options.overwrite,
// [ts] }) : null;
// [ts] const recorder = ScreenRecorder.init(this, width, height, {
// [ts] ...options,
// [ts] crop,
// [ts] }, _.logger);
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await _._startScreencast();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] void recorder.stop();
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] if (stream) {
// [ts] recorder.pipe(stream);
// [ts] }
// [ts] return recorder;
// [ts] }
// [ts] /**
// [ts] * Records this {@link Page | page} using the Chrome DevTools Protocol
// [ts] * {@link https://chromedevtools.github.io/devtools-protocol/tot/Page/#method-startScreenRecording | Page.startScreenRecording}
// [ts] * API.
// [ts] *
// [ts] * Outputs mp4 video stream.
// [ts] *
// [ts] * @example
// [ts] * Recording a {@link Page | page}:
// [ts] *
// [ts] * ```ts
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * // Launch a browser
// [ts] * const browser = await puppeteer.launch();
// [ts] *
// [ts] * // Create a new page
// [ts] * const page = await browser.newPage();
// [ts] *
// [ts] * // Go to your site.
// [ts] * await page.goto('https://www.example.com');
// [ts] *
// [ts] * // Start recording.
// [ts] * const recorder = await page.record({path: 'recording.mp4'});
// [ts] *
// [ts] * // Do something.
// [ts] *
// [ts] * // Stop recording.
// [ts] * await recorder.stop();
// [ts] *
// [ts] * await browser.close();
// [ts] * ```
// [ts] *
// [ts] * @param options - Configures recording behavior.
// [ts] *
// [ts] * @experimental
// [ts] */
// [ts] record: async (options) => {
// [ts] if (options.maxWidth != null && options.maxWidth <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('`maxWidth` must be greater than 0.');)
// [ts] }
// [ts] if (options.maxHeight != null && options.maxHeight <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('`maxHeight` must be greater than 0.');)
// [ts] }
// [ts] if (options.frameRate != null && options.frameRate <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('`frameRate` must be greater than 0.');)
// [ts] }
// [ts] if (options.fps != null && options.fps <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('`fps` must be greater than 0.');)
// [ts] }
// [ts] if (options.path && environment.value.path) {
// [ts] await environment.value.mkdir(environment.value.path.dirname(options.path), { recursive: options.overwrite ?? true });
// [ts] }
// [ts] const stream = options.path ? environment.value.createWriteStream(options.path, {
// [ts] encoding: "binary",
// [ts] overwrite: options.overwrite,
// [ts] }) : null;
// [ts] const recording = _.createScreenRecording(options);
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await recording._start();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] void recording.stop();
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] if (stream) {
// [ts] recording.pipe(stream);
// [ts] }
// [ts] return recording;
// [ts] }
// [ts] _priv_screencastSessionCount = 0;
// [ts] _priv_startScreencastPromise;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _startScreencast: async () => {
// [ts] ++_._priv_screencastSessionCount;
// [ts] if (!_._priv_startScreencastPromise) {
// [ts] const client = _.mainFrame().client;
// [ts] const firstFrame = Promise.init(resolve => {
// [ts] return client.once("Page.screencastFrame", () => {
// [ts] return resolve();
// [ts] });
// [ts] });
// [ts] _._priv_startScreencastPromise = client
// [ts] .send("Page.startScreencast", { format: "png" })
// [ts] .then(() => {
// [ts] return firstFrame;
// [ts] });
// [ts] }
// [ts] await _._priv_startScreencastPromise;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _stopScreencast: async () => {
// [ts] --_._priv_screencastSessionCount;
// [ts] if (!_._priv_startScreencastPromise) {
// [ts] return;
// [ts] }
// [ts] _._priv_startScreencastPromise = null;
// [ts] if (_._priv_screencastSessionCount == 0) {
// [ts] await _.mainFrame().client.send("Page.stopScreencast");
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Gets the native, non-emulated dimensions of the viewport.
// [ts] */
// [ts] async _priv_getNativePixelDimensions() {
// [ts] const env_1 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const viewport = _.viewport();
// [ts] const stack = __addDisposableResource(env_1, DisposableStack.init(), false);
// [ts] if (viewport && viewport.deviceScaleFactor != 0) {
// [ts] await _.setViewport({ ...viewport, deviceScaleFactor: 0 });
// [ts] stack.defer(() => {
// [ts] void _.setViewport(viewport).catch(error => {
// [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] });
// [ts] });
// [ts] }
// [ts] return await _.mainFrame()
// [ts] .isolatedRealm()
// [ts] .evaluate(() => {
// [ts] return [
// [ts] window.visualViewport.width * window.devicePixelRatio,
// [ts] window.visualViewport.height * window.devicePixelRatio,
// [ts] window.devicePixelRatio,
// [ts] ];
// [ts] });
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
// [ts] env_1.error = e_1;
// [ts] env_1.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_1);
// [ts] }
// [ts] }
// [ts] screenshot: async (userOptions) => {
// [ts] const env_2 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const _guard = __addDisposableResource(env_2, await _.browserContext().startScreenshot(), false);
// [ts] const options = {
// [ts] ...userOptions,
// [ts] clip: userOptions.clip ? {
// [ts] ...userOptions.clip,
// [ts] } : null,
// [ts] };
// [ts] if (options.type == null && options.path != null) {
// [ts] const filePath = options.path;
// Note we cannot use Node.js here due to browser compatibility.
// [ts] const extension = filePath
// [ts] .slice(filePath.lastIndexOf(".") + 1)
// [ts] .toLowerCase();
// [ts] switch (extension) {
// [ts] "png" => {
// [ts] options.type = "png";
// break;
// [ts] },
// [ts] "jpeg", "jpg" => {
// [ts] options.type = "jpeg";
// break;
// [ts] },
// [ts] "webp" => {
// [ts] options.type = "webp";
// break;
// [ts] }
// [ts] }
// [ts] }
// [ts] if (options.quality != null) {
// [ts] if (options.quality < 0 || options.quality > 100) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Expected 'quality' (${options.quality}) to be between 0 and 100, inclusive.`);)
// [ts] }
// [ts] if (options.type == null ||
// [ts] !["jpeg", "webp"].includes(options.type)) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`${options.type ?? 'png'} screenshots do not support 'quality'.`);)
// [ts] }
// [ts] }
// [ts] if (options.clip) {
// [ts] if (options.clip.width <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("'width' in 'clip' must be positive.");)
// [ts] }
// [ts] if (options.clip.height <= 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("'height' in 'clip' must be positive.");)
// [ts] }
// [ts] }
// [ts] setDefaultScreenshotOptions(options);
// [ts] const stack = __addDisposableResource(env_2, AsyncDisposableStack.init(), true);
// [ts] if (options.clip) {
// [ts] if (options.fullPage) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("'clip' and 'fullPage' are mutually exclusive");)
// [ts] }
// [ts] options.clip = roundRectangle(normalizeRectangle(options.clip));
// [ts] }
// [ts] else {
// [ts] if (options.fullPage) {
// If `captureBeyondViewport` is `false`, then we set the viewport to
// capture the full page. Note this may be affected by on-page CSS and
// JavaScript.
// [ts] if (!options.captureBeyondViewport) {
// [ts] const scrollDimensions = await _.mainFrame()
// [ts] .isolatedRealm()
// [ts] .evaluate(() => {
// [ts] const element = document.documentElement;
// [ts] return {
// [ts] width: element.scrollWidth,
// [ts] height: element.scrollHeight,
// [ts] };
// [ts] });
// [ts] const viewport = _.viewport();
// [ts] await _.setViewport({
// [ts] ...viewport,
// [ts] ...scrollDimensions,
// [ts] });
// [ts] stack.defer(async () => {
// [ts] await _.setViewport(viewport).catch(error => {
// [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] });
// [ts] });
// [ts] }
// [ts] }
// [ts] else {
// [ts] options.captureBeyondViewport = false;
// [ts] }
// [ts] }
// [ts] const data = await _._screenshot(options);
// [ts] if (options.encoding == "base64") {
// [ts] return data;
// [ts] }
// [ts] const typedArray = stringToTypedArray(data, true);
// [ts] await _._maybeWriteTypedArrayToFile(options.path, typedArray);
// [ts] return typedArray;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
// [ts] env_2.error = e_2;
// [ts] env_2.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] const result_1 = __disposeResources(env_2);
// [ts] if (result_1)
// [ts] await result_1;
// [ts] }
// [ts] }
// [ts] /**
// [ts] * The page's title
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.title | page.mainFrame().title()}.
// [ts] */
// [ts] title: async () => {
// [ts] return await _.mainFrame().title();
// [ts] }
// [ts] /**
// [ts] * This method fetches an element with `selector`, scrolls it into view if
// [ts] * needed, and then uses {@link Page.mouse} to click in the center of the
// [ts] * element. If there's no element matching `selector`, the method throws an
// [ts] * error.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Bear in mind that if `click()` triggers a navigation event and
// [ts] * there's a separate `page.waitForNavigation()` promise to be resolved, you
// [ts] * may end up with a race condition that yields unexpected results. The
// [ts] * correct pattern for click and wait for navigation is the following:
// [ts] *
// [ts] * ```ts
// [ts] * const [response] = await Promise.all([
// [ts] *   page.waitForNavigation(waitOptions),
// [ts] *   page.click(selector, clickOptions),
// [ts] * ]);
// [ts] * ```
// [ts] *
// [ts] * Shortcut for {@link Frame.click | page.mainFrame().click(selector[, options]) }.
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}. If there are
// [ts] * multiple elements satisfying the `selector`, the first will be clicked
// [ts] * @param options - `Object`
// [ts] * @returns Promise which resolves when the element matching `selector` is
// [ts] * successfully clicked. The Promise will be rejected if there is no element
// [ts] * matching `selector`.
// [ts] */
// [ts] click: (selector, options) => {
// [ts] return _.mainFrame().click(selector, options);
// [ts] }
// [ts] /**
// [ts] * This method fetches an element with `selector` and focuses it. If
// [ts] * there's no element matching `selector`, the method throws an error.
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * If there are multiple elements satisfying the selector, the first
// [ts] * will be focused.
// [ts] * @returns Promise which resolves when the element matching selector
// [ts] * is successfully focused. The promise will be rejected if there is
// [ts] * no element matching selector.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for
// [ts] * {@link Frame.focus | page.mainFrame().focus(selector)}.
// [ts] */
// [ts] focus: (selector) => {
// [ts] return _.mainFrame().focus(selector);
// [ts] }
// [ts] /**
// [ts] * This method fetches an element with `selector`, scrolls it into view if
// [ts] * needed, and then uses {@link Page.mouse}
// [ts] * to hover over the center of the element.
// [ts] * If there's no element matching `selector`, the method throws an error.
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}. If there are
// [ts] * multiple elements satisfying the `selector`, the first will be hovered.
// [ts] * @returns Promise which resolves when the element matching `selector` is
// [ts] * successfully hovered. Promise gets rejected if there's no element matching
// [ts] * `selector`.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Page.hover | page.mainFrame().hover(selector)}.
// [ts] */
// [ts] hover: (selector) => {
// [ts] return _.mainFrame().hover(selector);
// [ts] }
// [ts] /**
// [ts] * Triggers a `change` and `input` event once all the provided options have been
// [ts] * selected. If there's no `<select>` element matching `selector`, the method
// [ts] * throws an error.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * page.select('select#colors', 'blue'); // single selection
// [ts] * page.select('select#colors', 'red', 'green', 'blue'); // multiple selections
// [ts] * ```
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * @param values - Values of options to select. If the `<select>` has the
// [ts] * `multiple` attribute, all values are considered, otherwise only the first one
// [ts] * is taken into account.
// [ts] * @returns
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.select | page.mainFrame().select()}
// [ts] */
// [ts] select: (selector, values) => {
// [ts] return _.mainFrame().select(selector, ...values);
// [ts] }
// [ts] /**
// [ts] * This method fetches an element with `selector`, scrolls it into view if
// [ts] * needed, and then uses {@link Page.touchscreen}
// [ts] * to tap in the center of the element.
// [ts] * If there's no element matching `selector`, the method throws an error.
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}. If there are multiple elements satisfying the
// [ts] * selector, the first will be tapped.
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Shortcut for {@link Frame.tap | page.mainFrame().tap(selector)}.
// [ts] */
// [ts] tap: (selector) => {
// [ts] return _.mainFrame().tap(selector);
// [ts] }
// [ts] /**
// [ts] * Sends a `keydown`, `keypress/input`, and `keyup` event for each character
// [ts] * in the text.
// [ts] *
// [ts] * To press a special key, like `Control` or `ArrowDown`, use {@link Keyboard.press}.
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * await page.type('#mytextarea', 'Hello');
// [ts] * // Types instantly
// [ts] * await page.type('#mytextarea', 'World', {delay: 100});
// [ts] * // Types slower, like a user
// [ts] * ```
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * @param text - A text to type into a focused element.
// [ts] * @param options - have property `delay` which is the Time to wait between
// [ts] * key presses in milliseconds. Defaults to `0`.
// [ts] * @returns
// [ts] */
// [ts] type: (selector, text, options) => {
// [ts] return _.mainFrame().type(selector, text, options);
// [ts] }
// [ts] /**
// [ts] * Wait for the `selector` to appear in page. If at the moment of calling the
// [ts] * method the `selector` already exists, the method will return immediately. If
// [ts] * the `selector` doesn't appear after the `timeout` milliseconds of waiting, the
// [ts] * function will throw.
// [ts] *
// [ts] * @example
// [ts] * This method works across navigations:
// [ts] *
// [ts] * ```ts
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * const browser = await puppeteer.launch();
// [ts] * const page = await browser.newPage();
// [ts] * let currentURL;
// [ts] * page
// [ts] *   .waitForSelector('img')
// [ts] *   .then(() => console.log('First URL with image: ' + currentURL));
// [ts] * for (currentURL of [
// [ts] *   'https://example.com',
// [ts] *   'https://google.com',
// [ts] *   'https://bbc.com',
// [ts] * ]) {
// [ts] *   await page.goto(currentURL);
// [ts] * }
// [ts] * await browser.close();
// [ts] * ```
// [ts] *
// [ts] * @param selector -
// [ts] * {@link https://pptr.dev/guides/page-interactions#selectors | selector}
// [ts] * to query the page for.
// [ts] * {@link https://developer.mozilla.org/en-US/docs/Web/CSS/CSS_Selectors | CSS selectors}
// [ts] * can be passed as-is and a
// [ts] * {@link https://pptr.dev/guides/page-interactions#non-css-selectors | Puppeteer-specific selector syntax}
// [ts] * allows querying by
// [ts] * {@link https://pptr.dev/guides/page-interactions#text-selectors--p-text | text},
// [ts] * {@link https://pptr.dev/guides/page-interactions#aria-selectors--p-aria | a11y role and name},
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#xpath-selectors--p-xpath | xpath}
// [ts] * and
// [ts] * {@link https://pptr.dev/guides/page-interactions#querying-elements-in-shadow-dom | combining these queries across shadow roots}.
// [ts] * Alternatively, you can specify the selector type using a
// [ts] * {@link https://pptr.dev/guides/page-interactions#prefixed-selector-syntax | prefix}.
// [ts] * @param options - Optional waiting parameters
// [ts] * @returns Promise which resolves when element specified by selector string
// [ts] * is added to DOM. Resolves to `null` if waiting for hidden: `true` and
// [ts] * selector is not found in DOM.
// [ts] *
// [ts] * @remarks
// [ts] * The optional Parameter in Arguments `options` are:
// [ts] *
// [ts] * - `visible`: A boolean wait for element to be present in DOM and to be
// [ts] *   visible, i.e. to not have `display: none` or `visibility: hidden` CSS
// [ts] *   properties. Defaults to `false`.
// [ts] *
// [ts] * - `hidden`: Wait for element to not be found in the DOM or to be hidden,
// [ts] *   i.e. have `display: none` or `visibility: hidden` CSS properties. Defaults to
// [ts] *   `false`.
// [ts] *
// [ts] * - `timeout`: maximum time to wait for in milliseconds. Defaults to `30000`
// [ts] *   (30 seconds). Pass `0` to disable timeout. The default value can be changed
// [ts] *   by using the {@link Page.setDefaultTimeout} method.
// [ts] *
// [ts] * - `signal`: A signal object that allows you to cancel a waitForSelector call.
// [ts] */
// [ts] waitForSelector: async (selector, options) => {
// [ts] return await _.mainFrame().waitForSelector(selector, options);
// [ts] }
// [ts] /**
// [ts] * Waits for the provided function, `pageFunction`, to return a truthy value when
// [ts] * evaluated in the page's context.
// [ts] *
// [ts] * @example
// [ts] * {@link Page.waitForFunction} can be used to observe a viewport size change:
// [ts] *
// [ts] * ```ts
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * const browser = await puppeteer.launch();
// [ts] * const page = await browser.newPage();
// [ts] * const watchDog = page.waitForFunction('window.innerWidth < 100');
// [ts] * await page.setViewport({width: 50, height: 50});
// [ts] * await watchDog;
// [ts] * await browser.close();
// [ts] * ```
// [ts] *
// [ts] * @example
// [ts] * Arguments can be passed from Node.js to `pageFunction`:
// [ts] *
// [ts] * ```ts
// [ts] * const selector = '.foo';
// [ts] * await page.waitForFunction(
// [ts] *   selector => !!document.querySelector(selector),
// [ts] *   {},
// [ts] *   selector,
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * @example
// [ts] * The provided `pageFunction` can be asynchronous:
// [ts] *
// [ts] * ```ts
// [ts] * const username = 'github-username';
// [ts] * await page.waitForFunction(
// [ts] *   async username => {
// [ts] *     const githubResponse = await fetch(
// [ts] *       `https://api.github.com/users/${username}`,
// [ts] *     );
// [ts] *     const githubUser = await githubResponse.json();
// [ts] *     // show the avatar
// [ts] *     const img = document.createElement('img');
// [ts] *     img.src = githubUser.avatar_url;
// [ts] *     // wait 3 seconds
// [ts] *     await new Promise((resolve, reject) => setTimeout(resolve, 3000));
// [ts] *     img.remove();
// [ts] *   },
// [ts] *   {},
// [ts] *   username,
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * @param pageFunction - Function to be evaluated in browser context until it returns a
// [ts] * truthy value.
// [ts] * @param options - Options for configuring waiting behavior.
// [ts] */
// [ts] waitForFunction: (pageFunction, options, args) => {
// [ts] return _.mainFrame().waitForFunction(pageFunction, options, ...args);
// [ts] }
// [ts] [(_screenshot_decorators = [guarded(() => {
// [ts] return _.browser();
// [ts] })], disposeSymbol)]() {
// [ts] return void this[asyncDisposeSymbol]().catch(error => {
// [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] });
// [ts] }
// [ts] async [asyncDisposeSymbol]() {
// [ts] await _.close();
// [ts] await super[asyncDisposeSymbol]();
// [ts] }
// [ts] };
// [ts] })();
/**
 * @internal
 */
const supportedMetrics = Set.init([
    "Timestamp",
    "Documents",
    "Frames",
    "JSEventListeners",
    "Nodes",
    "LayoutCount",
    "RecalcStyleCount",
    "LayoutDuration",
    "RecalcStyleDuration",
    "ScriptDuration",
    "TaskDuration",
    "JSHeapUsedSize",
    "JSHeapTotalSize",
]);
/** @see https://w3c.github.io/webdriver-bidi/#normalize-rect */
fn normalizeRectangle(clip: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return {
    // [ts] ...clip,
    // [ts] ...(clip.width < 0 ? {
    // [ts] x: clip.x + clip.width,
    // [ts] width: -clip.width,
    // [ts] } : {
    // [ts] x: clip.x,
    // [ts] width: clip.width,
    // [ts] }),
    // [ts] ...(clip.height < 0 ? {
    // [ts] y: clip.y + clip.height,
    // [ts] height: -clip.height,
    // [ts] } : {
    // [ts] y: clip.y,
    // [ts] height: clip.height,
    // [ts] }),
    // [ts] };
}
fn roundRectangle(clip: JsVal): JsVal {
    const x = Math.round(clip.x);
    const y = Math.round(clip.y);
    const width = Math.round(clip.width + clip.x - x);
    const height = Math.round(clip.height + clip.y - y);
    return { ...clip, x, y, width, height };
}

export { Page, setDefaultScreenshotOptions, supportedMetrics };
