// Migrated from TypeScript (lib/puppeteer-core/api/Frame.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { EventEmitter } from "../common/EventEmitter.cp";
import { getQueryHandlerAndSelector } from "../common/GetQueryHandler.cp";
import { transposeIterableHandle } from "../common/HandleIterator.cp";
import { withSourcePuppeteerURLIfNone } from "../common/util.cp";
import { environment } from "../environment.cp";
import { assert } from "../util/assert.cp";
import { throwIfDisposed } from "../util/decorators.cp";
import { NodeLocator, FunctionLocator } from "./locators/locators.cp";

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
 * We use symbols to prevent external parties listening to these events.
 * They are internal to Puppeteer.
 *
 * @internal
 */
// eslint-disable-next-line @typescript-eslint/no-namespace
let FrameEvent;
((FrameEvent) => {
    FrameEvent.FrameNavigated = "__symbol_Frame.FrameNavigated";
    FrameEvent.FrameSwapped = "__symbol_Frame.FrameSwapped";
    FrameEvent.LifecycleEvent = "__symbol_Frame.LifecycleEvent";
    FrameEvent.FrameNavigatedWithinDocument = "__symbol_Frame.FrameNavigatedWithinDocument";
    FrameEvent.FrameDetached = "__symbol_Frame.FrameDetached";
    FrameEvent.FrameSwappedByActivation = "__symbol_Frame.FrameSwappedByActivation";
})(FrameEvent || (FrameEvent = {}));
/**
 * @internal
 */
const throwIfDetached = throwIfDisposed(frame => {
    return `Attempted to use detached Frame '${frame._id}'.`;
});
/**
 * Represents a DOM frame.
 *
 * To understand frames, you can think of frames as `<iframe>` elements. Just
 * like iframes, frames can be nested, and when JavaScript is executed in a
 * frame, the JavaScript does not affect frames inside the ambient frame the
 * JavaScript executes in.
 *
 * @example
 * At any point in time, {@link Page | pages} expose their current frame
 * tree via the {@link Page.mainFrame} and {@link Frame.childFrames} methods.
 *
 * @example
 * An example of dumping frame tree:
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * const page = await browser.newPage();
 * await page.goto('https://www.google.com/chrome/browser/canary.html');
 * dumpFrameTree(page.mainFrame(), '');
 * await browser.close();
 *
 * function dumpFrameTree(frame, indent) {
 *   console.log(indent + frame.url());
 *   for (const child of frame.childFrames()) {
 *     dumpFrameTree(child, indent + '  ');
 *   }
 * }
 * ```
 *
 * @example
 * An example of getting text from an iframe element:
 *
 * ```ts
 * const frames = page.frames();
 * let frame = null;
 * for (const currentFrame of frames) {
 *   const frameElement = await currentFrame.frameElement();
 *   const name = await frameElement.evaluate(el => el.getAttribute('name'));
 *   if (name === 'myframe') {
 *     frame = currentFrame;
 *     break;
 *   }
 * }
 * if (frame) {
 *   const text = await frame.$eval(
 *     '.selector',
 *     element => element.textContent,
 *   );
 *   console.log(text);
 * } else {
 *   console.error('Frame with name "myframe" not found.');
 * }
 * ```
 *
 * @remarks
 * Frame lifecycles are controlled by three events that are all dispatched on
 * the parent {@link Frame.page | page}:
 *
 * - {@link PageEvent.FrameAttached}
 * - {@link PageEvent.FrameNavigated}
 * - {@link PageEvent.FrameDetached}
 *
 * @public
 */
// TODO(cap-migrate): refine TS statement
// [ts] let Frame = (() => {
// [ts] let _classSuper = EventEmitter;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _frameElement_decorators;
// [ts] let _evaluateHandle_decorators;
// [ts] let _evaluate_decorators;
// [ts] let _locator_decorators;
// [ts] let _$_decorators;
// [ts] let _$$_decorators;
// [ts] let _$eval_decorators;
// [ts] let _$$eval_decorators;
// [ts] let _waitForSelector_decorators;
// [ts] let _waitForFunction_decorators;
// [ts] let _content_decorators;
// [ts] let _addScriptTag_decorators;
// [ts] let _addStyleTag_decorators;
// [ts] let _click_decorators;
// [ts] let _focus_decorators;
// [ts] let _hover_decorators;
// [ts] let _select_decorators;
// [ts] let _tap_decorators;
// [ts] let _type_decorators;
// [ts] let _title_decorators;
// [ts] return class Frame extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] _frameElement_decorators = [throwIfDetached];
// [ts] _evaluateHandle_decorators = [throwIfDetached];
// [ts] _evaluate_decorators = [throwIfDetached];
// [ts] _locator_decorators = [throwIfDetached];
// [ts] _$_decorators = [throwIfDetached];
// [ts] _$$_decorators = [throwIfDetached];
// [ts] _$eval_decorators = [throwIfDetached];
// [ts] _$$eval_decorators = [throwIfDetached];
// [ts] _waitForSelector_decorators = [throwIfDetached];
// [ts] _waitForFunction_decorators = [throwIfDetached];
// [ts] _content_decorators = [throwIfDetached];
// [ts] _addScriptTag_decorators = [throwIfDetached];
// [ts] _addStyleTag_decorators = [throwIfDetached];
// [ts] _click_decorators = [throwIfDetached];
// [ts] _focus_decorators = [throwIfDetached];
// [ts] _hover_decorators = [throwIfDetached];
// [ts] _select_decorators = [throwIfDetached];
// [ts] _tap_decorators = [throwIfDetached];
// [ts] _type_decorators = [throwIfDetached];
// [ts] _title_decorators = [throwIfDetached];
// [ts] __esDecorate(this, null, _frameElement_decorators, { kind: "method", name: "frameElement", static: false, private: false, access: { has: obj => "frameElement" == obj, get: obj => obj.frameElement }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _evaluateHandle_decorators, { kind: "method", name: "evaluateHandle", static: false, private: false, access: { has: obj => "evaluateHandle" == obj, get: obj => obj.evaluateHandle }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _evaluate_decorators, { kind: "method", name: "evaluate", static: false, private: false, access: { has: obj => "evaluate" == obj, get: obj => obj.evaluate }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _locator_decorators, { kind: "method", name: "locator", static: false, private: false, access: { has: obj => "locator" == obj, get: obj => obj.locator }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$_decorators, { kind: "method", name: "$", static: false, private: false, access: { has: obj => "$" == obj, get: obj => obj.$ }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$$_decorators, { kind: "method", name: "$$", static: false, private: false, access: { has: obj => "$$" == obj, get: obj => obj.$$ }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$eval_decorators, { kind: "method", name: "$eval", static: false, private: false, access: { has: obj => "$eval" == obj, get: obj => obj.$eval }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$$eval_decorators, { kind: "method", name: "$$eval", static: false, private: false, access: { has: obj => "$$eval" == obj, get: obj => obj.$$eval }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _waitForSelector_decorators, { kind: "method", name: "waitForSelector", static: false, private: false, access: { has: obj => "waitForSelector" == obj, get: obj => obj.waitForSelector }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _waitForFunction_decorators, { kind: "method", name: "waitForFunction", static: false, private: false, access: { has: obj => "waitForFunction" == obj, get: obj => obj.waitForFunction }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _content_decorators, { kind: "method", name: "content", static: false, private: false, access: { has: obj => "content" == obj, get: obj => obj.content }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _addScriptTag_decorators, { kind: "method", name: "addScriptTag", static: false, private: false, access: { has: obj => "addScriptTag" == obj, get: obj => obj.addScriptTag }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _addStyleTag_decorators, { kind: "method", name: "addStyleTag", static: false, private: false, access: { has: obj => "addStyleTag" == obj, get: obj => obj.addStyleTag }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _click_decorators, { kind: "method", name: "click", static: false, private: false, access: { has: obj => "click" == obj, get: obj => obj.click }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _focus_decorators, { kind: "method", name: "focus", static: false, private: false, access: { has: obj => "focus" == obj, get: obj => obj.focus }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _hover_decorators, { kind: "method", name: "hover", static: false, private: false, access: { has: obj => "hover" == obj, get: obj => obj.hover }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _select_decorators, { kind: "method", name: "select", static: false, private: false, access: { has: obj => "select" == obj, get: obj => obj.select }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _tap_decorators, { kind: "method", name: "tap", static: false, private: false, access: { has: obj => "tap" == obj, get: obj => obj.tap }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _type_decorators, { kind: "method", name: "type", static: false, private: false, access: { has: obj => "type" == obj, get: obj => obj.type }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _title_decorators, { kind: "method", name: "title", static: false, private: false, access: { has: obj => "title" == obj, get: obj => obj.title }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _id = __runInitializers(this, _instanceExtraInitializers);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _parentId;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _name;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _hasStartedLoading = false;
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
// [ts] }
// [ts] _priv__document;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _priv_document() {
// [ts] if (!_._priv__document) {
// [ts] _._priv__document = _.mainRealm().evaluateHandle(() => {
// [ts] return document;
// [ts] });
// [ts] }
// [ts] return _._priv__document;
// [ts] }
// [ts] /**
// [ts] * Used to clear the document handle that has been destroyed.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] clearDocumentHandle: () => {
// [ts] _._priv__document = null;
// [ts] }
// [ts] /**
// [ts] * @returns The frame element associated with this frame (if any).
// [ts] */
// [ts] frameElement: async () => {
// [ts] const env_1 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const parentFrame = _.parentFrame();
// [ts] if (!parentFrame) {
// [ts] return null;
// [ts] }
// [ts] const list = __addDisposableResource(env_1, await parentFrame.isolatedRealm().evaluateHandle(() => {
// [ts] return document.querySelectorAll("iframe,frame");
// [ts] }), false);
// [ts] for await (const iframe_1 of transposeIterableHandle(list)) {
// [ts] const env_2 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const iframe = __addDisposableResource(env_2, iframe_1, false);
// [ts] const frame = await iframe.contentFrame();
// [ts] if (frame?._id == _._id) {
// [ts] return (await parentFrame
// [ts] .mainRealm()
// [ts] .adoptHandle(iframe));
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
// [ts] env_2.error = e_1;
// [ts] env_2.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_2);
// [ts] }
// [ts] }
// [ts] return null;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
// [ts] env_1.error = e_2;
// [ts] env_1.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_1);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Behaves identically to {@link Page.evaluateHandle} except it's run within
// [ts] * the context of this frame.
// [ts] *
// [ts] * See {@link Page.evaluateHandle} for details.
// [ts] */
// [ts] evaluateHandle: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, pageFunction);
// [ts] return await _.mainRealm().evaluateHandle(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * Behaves identically to {@link Page.evaluate} except it's run within
// [ts] * the context of this frame.
// [ts] *
// [ts] * See {@link Page.evaluate} for details.
// [ts] */
// [ts] evaluate: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluate.name, pageFunction);
// [ts] return await _.mainRealm().evaluate(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] locator: (input) => {
// [ts] if (@typeName(input) == "string") {
// [ts] return NodeLocator.create(this, input);
// [ts] }
// [ts] else {
// [ts] return FunctionLocator.create(this, input);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Queries the frame for an element matching the given selector.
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
// [ts] * @returns A {@link ElementHandle | element handle} to the first element
// [ts] * matching the given selector. Otherwise, `null`.
// [ts] */
// [ts] async $(selector) {
// eslint-disable-next-line @puppeteer/use-using -- This is cached.
// [ts] const document = await _._priv_document();
// [ts] return await document.$(selector);
// [ts] }
// [ts] /**
// [ts] * Queries the frame for all elements matching the given selector.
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
// [ts] * @returns An array of {@link ElementHandle | element handles} that point to
// [ts] * elements matching the given selector.
// [ts] */
// [ts] async $$(selector, options) {
// eslint-disable-next-line @puppeteer/use-using -- This is cached.
// [ts] const document = await _._priv_document();
// [ts] return await document.$$(selector, options);
// [ts] }
// [ts] /**
// [ts] * Runs the given function on the first element matching the given selector in
// [ts] * the frame.
// [ts] *
// [ts] * If the given function returns a promise, then this method will wait till
// [ts] * the promise resolves.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const searchValue = await frame.$eval('#search', el => el.value);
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
// [ts] * @param pageFunction - The function to be evaluated in the frame's context.
// [ts] * The first element matching the selector will be passed to the function as
// [ts] * its first argument.
// [ts] * @param args - Additional arguments to pass to `pageFunction`.
// [ts] * @returns A promise to the result of the function.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $eval(selector, pageFunction, ...args) {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$eval.name, pageFunction);
// [ts-skip] // eslint-disable-next-line @puppeteer/use-using -- This is cached.
// [ts-skip] const document = await this.#document();
// [ts-skip] return await document.$eval(selector, pageFunction, ...args);
// [ts-skip] }
// [ts] /**
// [ts] * Runs the given function on an array of elements matching the given selector
// [ts] * in the frame.
// [ts] *
// [ts] * If the given function returns a promise, then this method will wait till
// [ts] * the promise resolves.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const divsCounts = await frame.$$eval('div', divs => divs.length);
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
// [ts] * @param pageFunction - The function to be evaluated in the frame's context.
// [ts] * An array of elements matching the given selector will be passed to the
// [ts] * function as its first argument.
// [ts] * @param args - Additional arguments to pass to `pageFunction`.
// [ts] * @returns A promise to the result of the function.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $$eval(selector, pageFunction, ...args) {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$$eval.name, pageFunction);
// [ts-skip] // eslint-disable-next-line @puppeteer/use-using -- This is cached.
// [ts-skip] const document = await this.#document();
// [ts-skip] return await document.$$eval(selector, pageFunction, ...args);
// [ts-skip] }
// [ts] /**
// [ts] * Waits for an element matching the given selector to appear in the frame.
// [ts] *
// [ts] * This method works across navigations.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * const browser = await puppeteer.launch();
// [ts] * const page = await browser.newPage();
// [ts] * let currentURL;
// [ts] * page
// [ts] *   .mainFrame()
// [ts] *   .waitForSelector('img')
// [ts] *   .then(() => console.log('First URL with image: ' + currentURL));
// [ts] *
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
// [ts] * @param selector - The selector to query and wait for.
// [ts] * @param options - Options for customizing waiting behavior.
// [ts] * @returns An element matching the given selector.
// [ts] * @throws Throws if an element matching the given selector doesn't appear.
// [ts] */
// [ts] waitForSelector: async (selector, options) => {
// [ts] const { updatedSelector, QueryHandler, polling } = getQueryHandlerAndSelector(selector);
// [ts] return (await QueryHandler.waitFor(this, updatedSelector, {
// [ts] polling,
// [ts] ...options,
// [ts] }));
// [ts] }
// [ts] /**
// [ts] * @example
// [ts] * The `waitForFunction` can be used to observe viewport size change:
// [ts] *
// [ts] * ```ts
// [ts] * import puppeteer from 'puppeteer';
// [ts] *
// [ts] * const browser = await puppeteer.launch();
// [ts] * const page = await browser.newPage();
// [ts] * const watchDog = page
// [ts] *   .mainFrame()
// [ts] *   .waitForFunction('window.innerWidth < 100');
// [ts] * page.setViewport({width: 50, height: 50});
// [ts] * await watchDog;
// [ts] * await browser.close();
// [ts] * ```
// [ts] *
// [ts] * To pass arguments from Node.js to the predicate of `page.waitForFunction` function:
// [ts] *
// [ts] * ```ts
// [ts] * const selector = '.foo';
// [ts] * await frame.waitForFunction(
// [ts] *   selector => !!document.querySelector(selector),
// [ts] *   {}, // empty options object
// [ts] *   selector,
// [ts] * );
// [ts] * ```
// [ts] *
// [ts] * @param pageFunction - the function to evaluate in the frame context.
// [ts] * @param options - options to configure the polling method, timeout and signal.
// [ts] * @param args - arguments to pass to the `pageFunction`.
// [ts] * @returns the promise which resolve when the `pageFunction` returns a truthy value.
// [ts] */
// [ts] waitForFunction: async (pageFunction, options, args) => {
// [ts] return await _.mainRealm().waitForFunction(pageFunction, options, ...args);
// [ts] }
// [ts] /**
// [ts] * The full HTML contents of the frame, including the DOCTYPE.
// [ts] */
// [ts] content: async () => {
// [ts] return await _.evaluate(() => {
// [ts] let content = "";
// [ts] for (const node of document.childNodes) {
// [ts] switch (node) {
// [ts] document.documentElement => {
// [ts] content += document.documentElement.outerHTML;
// break;
// [ts] },
// [ts] else => {
// [ts] content += XMLSerializer.init().serializeToString(node);
// break;
// [ts] }
// [ts] }
// [ts] }
// [ts] return content;
// [ts] });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] setFrameContent: async (content) => {
// [ts] return await _.evaluate(html => {
// [ts] document.open();
// [ts] document.write(html);
// [ts] document.close();
// [ts] }, content);
// [ts] }
// [ts] /**
// [ts] * The frame's `name` attribute as specified in the tag.
// [ts] *
// [ts] * @remarks
// [ts] * If the name is empty, it returns the `id` attribute instead.
// [ts] *
// [ts] * @remarks
// [ts] * This value is calculated once when the frame is created, and will not
// [ts] * update if the attribute is changed later.
// [ts] *
// [ts] * @deprecated Use
// [ts] *
// [ts] * ```ts
// [ts] * const element = await frame.frameElement();
// [ts] * const nameOrId = await element.evaluate(frame => frame.name ?? frame.id);
// [ts] * ```
// [ts] */
// [ts] name: () => {
// [ts] return _._name || "";
// [ts] }
// [ts] /**
// [ts] * Is`true` if the frame has been detached. Otherwise, `false`.
// [ts] *
// [ts] * @deprecated Use the `detached` getter.
// [ts] */
// [ts] isDetached: () => {
// [ts] return _.detached;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] get disposed() {
// [ts] return _.detached;
// [ts] }
// [ts] /**
// [ts] * Adds a `<script>` tag into the page with the desired url or content.
// [ts] *
// [ts] * @param options - Options for the script.
// [ts] * @returns An {@link ElementHandle | element handle} to the injected
// [ts] * `<script>` element.
// [ts] */
// [ts] addScriptTag: async (options) => {
// [ts] let { content = "", type } = options;
// [ts] const { path } = options;
// [ts] if (!!options.url + +!!path + +!!content != 1) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Exactly one of `url`, `path`, or `content` must be specified.');)
// [ts] }
// [ts] if (path) {
// [ts] content = await environment.value.readFile(path, "utf8");
// [ts] content += `//# sourceURL=${path.replace("\\n", "")}`;
// [ts] }
// [ts] type = type ?? "text/javascript";
// [ts] return await _.mainRealm().transferHandle(await _.isolatedRealm().evaluateHandle(async (_p) => {
// [ts] return await Promise.init((resolve, reject) => {
// [ts] const script = document.createElement("script");
// [ts] script.type = type;
// [ts] script.text = content;
// [ts] script.addEventListener("error", event => {
// [ts] reject(Error.init(event.message ?? "Could not load script"));
// [ts] }, { once: true });
// [ts] if (id) {
// [ts] script.id = id;
// [ts] }
// [ts] if (url) {
// [ts] script.src = url;
// [ts] script.addEventListener("load", () => {
// [ts] resolve(script);
// [ts] }, { once: true });
// [ts] document.head.appendChild(script);
// [ts] }
// [ts] else {
// [ts] document.head.appendChild(script);
// [ts] resolve(script);
// [ts] }
// [ts] });
// [ts] }, { ...options, type, content }));
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] addStyleTag: async (options) => {
// [ts] let { content = "" } = options;
// [ts] const { path } = options;
// [ts] if (!!options.url + +!!path + +!!content != 1) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Exactly one of `url`, `path`, or `content` must be specified.');)
// [ts] }
// [ts] if (path) {
// [ts] content = await environment.value.readFile(path, "utf8");
// [ts] content += "/*# sourceURL=" + path.replace("\\n", "") + "*/";
// [ts] options.content = content;
// [ts] }
// [ts] return await _.mainRealm().transferHandle(await _.isolatedRealm().evaluateHandle(async (_p) => {
// [ts] return await Promise.init((resolve, reject) => {
// [ts] let element;
// [ts] if (!url) {
// [ts] element = document.createElement("style");
// [ts] element.appendChild(document.createTextNode(content));
// [ts] }
// [ts] else {
// [ts] const link = document.createElement("link");
// [ts] link.rel = "stylesheet";
// [ts] link.href = url;
// [ts] element = link;
// [ts] }
// [ts] element.addEventListener("load", () => {
// [ts] resolve(element);
// [ts] }, { once: true });
// [ts] element.addEventListener("error", event => {
// [ts] reject(Error.init(event.message ?? "Could not load style"));
// [ts] }, { once: true });
// [ts] document.head.appendChild(element);
// [ts] return element;
// [ts] });
// [ts] }, options));
// [ts] }
// [ts] /**
// [ts] * Clicks the first element found that matches `selector`.
// [ts] *
// [ts] * @remarks
// [ts] * If `click()` triggers a navigation event and there's a separate
// [ts] * `page.waitForNavigation()` promise to be resolved, you may end up with a
// [ts] * race condition that yields unexpected results. The correct pattern for
// [ts] * click and wait for navigation is the following:
// [ts] *
// [ts] * ```ts
// [ts] * const [response] = await Promise.all([
// [ts] *   page.waitForNavigation(waitOptions),
// [ts] *   frame.click(selector, clickOptions),
// [ts] * ]);
// [ts] * ```
// [ts] *
// [ts] * @param selector - The selector to query for.
// [ts] */
// [ts] click: async (selector, options) => {
// [ts] const env_3 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_3, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] await handle.click(options);
// [ts] await handle.dispose();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_3) {)
// [ts] env_3.error = e_3;
// [ts] env_3.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_3);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Focuses the first element that matches the `selector`.
// [ts] *
// [ts] * @param selector - The selector to query for.
// [ts] * @throws Throws if there's no element matching `selector`.
// [ts] */
// [ts] focus: async (selector) => {
// [ts] const env_4 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_4, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] await handle.focus();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_4) {)
// [ts] env_4.error = e_4;
// [ts] env_4.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_4);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Hovers the pointer over the center of the first element that matches the
// [ts] * `selector`.
// [ts] *
// [ts] * @param selector - The selector to query for.
// [ts] * @throws Throws if there's no element matching `selector`.
// [ts] */
// [ts] hover: async (selector) => {
// [ts] const env_5 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_5, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] await handle.hover();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_5) {)
// [ts] env_5.error = e_5;
// [ts] env_5.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_5);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Selects a set of value on the first `<select>` element that matches the
// [ts] * `selector`.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * frame.select('select#colors', 'blue'); // single selection
// [ts] * frame.select('select#colors', 'red', 'green', 'blue'); // multiple selections
// [ts] * ```
// [ts] *
// [ts] * @param selector - The selector to query for.
// [ts] * @param values - The array of values to select. If the `<select>` has the
// [ts] * `multiple` attribute, all values are considered, otherwise only the first
// [ts] * one is taken into account.
// [ts] * @returns the list of values that were successfully selected.
// [ts] * @throws Throws if there's no `<select>` matching `selector`.
// [ts] */
// [ts] select: async (selector, values) => {
// [ts] const env_6 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_6, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] return await handle.select(...values);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_6) {)
// [ts] env_6.error = e_6;
// [ts] env_6.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_6);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Taps the first element that matches the `selector`.
// [ts] *
// [ts] * @param selector - The selector to query for.
// [ts] * @throws Throws if there's no element matching `selector`.
// [ts] */
// [ts] tap: async (selector) => {
// [ts] const env_7 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_7, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] await handle.tap();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_7) {)
// [ts] env_7.error = e_7;
// [ts] env_7.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_7);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Sends a `keydown`, `keypress`/`input`, and `keyup` event for each character
// [ts] * in the text.
// [ts] *
// [ts] * @remarks
// [ts] * To press a special key, like `Control` or `ArrowDown`, use
// [ts] * {@link Keyboard.press}.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * await frame.type('#mytextarea', 'Hello'); // Types instantly
// [ts] * await frame.type('#mytextarea', 'World', {delay: 100}); // Types slower, like a user
// [ts] * ```
// [ts] *
// [ts] * @param selector - the selector for the element to type into. If there are
// [ts] * multiple the first will be used.
// [ts] * @param text - text to type into the element
// [ts] * @param options - takes one option, `delay`, which sets the time to wait
// [ts] * between key presses in milliseconds. Defaults to `0`.
// [ts] */
// [ts] type: async (selector, text, options) => {
// [ts] const env_8 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_8, await _.$(selector), false);
// [ts] assert(handle, `No element found for selector: ${selector}`);
// [ts] await handle.type(text, options);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_8) {)
// [ts] env_8.error = e_8;
// [ts] env_8.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_8);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * The frame's title.
// [ts] */
// [ts] title: async () => {
// [ts] return await _.isolatedRealm().evaluate(() => {
// [ts] return document.title;
// [ts] });
// [ts] }
// [ts] };
// [ts] })();

export { Frame, FrameEvent, throwIfDetached };
