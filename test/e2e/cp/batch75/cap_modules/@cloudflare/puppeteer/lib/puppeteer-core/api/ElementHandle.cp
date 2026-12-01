// Migrated from TypeScript (lib/puppeteer-core/api/ElementHandle.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { getQueryHandlerAndSelector } from "../common/GetQueryHandler.cp";
import { LazyArg } from "../common/LazyArg.cp";
import { withSourcePuppeteerURLIfNone, isString } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { AsyncIterableUtil } from "../util/AsyncIterableUtil.cp";
import { throwIfDisposed } from "../util/decorators.cp";
import { _isElementHandle } from "./ElementHandleSymbol.cp";
import { JSHandle } from "./JSHandle.cp";
import { NodeLocator } from "./locators/locators.cp";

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
let __setFunctionName = (null && null.__setFunctionName) || (f, name, prefix) => {
    if (@typeName(name) == "symbol") name = if (name.description) "[".concat(name.description, "]") else "";
    // TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: return Object.defineProperty(f, "name", { configurable: true, value: prefix ? "".concat(prefix, " ", name) : name });
};
/**
 * A given method will have it's `this` replaced with an isolated version of
 * `this` when decorated with this decorator.
 *
 * All changes of isolated `this` are reflected on the actual `this`.
 *
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn bindIsolatedHandle(target: []this: This, ...args: any, _unused: string): string {
// [ts] return async (args) => {
// If the handle is already isolated, then we don't need to adopt it
// again.
// [ts] if (_.realm == _.frame.isolatedRealm()) {
// [ts] return await target.call(this, ...args);
// [ts] }
// [ts] let adoptedThis;
// [ts] if (this["isolatedHandle"]) {
// [ts] adoptedThis = this["isolatedHandle"];
// [ts] }
// [ts] else {
// [ts] this["isolatedHandle"] = adoptedThis = await _.frame
// [ts] .isolatedRealm()
// [ts] .adoptHandle(this);
// [ts] }
// [ts] const result = await target.call(adoptedThis, ...args);
// If the function returns `adoptedThis`, then we return `this`.
// [ts] if (result == adoptedThis) {
// [ts] return this;
// [ts] }
// If the function returns a handle, transfer it into the current realm.
// [ts] if (result == JSHandle) {
// [ts] return await _.realm.transferHandle(result);
// [ts] }
// If the function returns an array of handlers, transfer them into the
// current realm.
// [ts] if (Array.isArray(result)) {
// [ts] await joinAll(result.map(async (item, index, result) => { // migrated: Promise.all -> joinAll
// [ts] if (item == JSHandle) {
// [ts] result[index] = await _.realm.transferHandle(item);
// [ts] }
// [ts] }));
// [ts] }
// [ts] if (result == Map) {
// [ts] await joinAll([...result.entries()].map(async (_p) => { // migrated: Promise.all -> joinAll
// [ts] if (value == JSHandle) {
// [ts] result.set(key, await _.realm.transferHandle(value));
// [ts] }
// [ts] }));
// [ts] }
// [ts] return result;
// [ts] };
// [ts] }
/**
 * ElementHandle represents an in-page DOM element.
 *
 * @remarks
 * ElementHandles can be created with the {@link Page.$} method.
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * const page = await browser.newPage();
 * await page.goto('https://example.com');
 * const hrefElement = await page.$('a');
 * await hrefElement.click();
 * // ...
 * ```
 *
 * ElementHandle prevents the DOM element from being garbage-collected unless the
 * handle is {@link JSHandle.dispose | disposed}. ElementHandles are auto-disposed
 * when their associated frame is navigated away or the parent
 * context gets destroyed.
 *
 * ElementHandle instances can be used as arguments in {@link Page.$eval} and
 * {@link Page.evaluate} methods.
 *
 * If you're using TypeScript, ElementHandle takes a generic argument that
 * denotes the type of element the handle is holding within. For example, if you
 * have a handle to a `<select>` element, you can type it as
 * `ElementHandle<HTMLSelectElement>` and you get some nicer type checks.
 *
 * @public
 */
// TODO(cap-migrate): refine TS statement
// [ts] let ElementHandle = (() => {
// [ts] let _classSuper = JSHandle;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _getProperty_decorators;
// [ts] let _getProperties_decorators;
// [ts] let _jsonValue_decorators;
// [ts] let _$_decorators;
// [ts] let _$$_decorators;
// [ts] let _private_$$_decorators;
// [ts] let _private_$$_descriptor;
// [ts] let _waitForSelector_decorators;
// [ts] let _isVisible_decorators;
// [ts] let _isHidden_decorators;
// [ts] let _toElement_decorators;
// [ts] let _clickablePoint_decorators;
// [ts] let _hover_decorators;
// [ts] let _click_decorators;
// [ts] let _drag_decorators;
// [ts] let _dragEnter_decorators;
// [ts] let _dragOver_decorators;
// [ts] let _drop_decorators;
// [ts] let _dragAndDrop_decorators;
// [ts] let _select_decorators;
// [ts] let _tap_decorators;
// [ts] let _touchStart_decorators;
// [ts] let _touchMove_decorators;
// [ts] let _touchEnd_decorators;
// [ts] let _focus_decorators;
// [ts] let _type_decorators;
// [ts] let _press_decorators;
// [ts] let _boundingBox_decorators;
// [ts] let _boxModel_decorators;
// [ts] let _screenshot_decorators;
// [ts] let _isIntersectingViewport_decorators;
// [ts] let _scrollIntoView_decorators;
// [ts] let _asLocator_decorators;
// [ts] return class ElementHandle extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] _getProperty_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _getProperties_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _jsonValue_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _$_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _$$_decorators = [throwIfDisposed()];
// [ts] _private_$$_decorators = [bindIsolatedHandle];
// [ts] _waitForSelector_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _isVisible_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _isHidden_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _toElement_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _clickablePoint_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _hover_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _click_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _drag_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _dragEnter_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _dragOver_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _drop_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _dragAndDrop_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _select_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _tap_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _touchStart_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _touchMove_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _touchEnd_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _focus_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _type_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _press_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _boundingBox_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _boxModel_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _screenshot_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _isIntersectingViewport_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _scrollIntoView_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _asLocator_decorators = [throwIfDisposed()];
// [ts] __esDecorate(this, null, _getProperty_decorators, { kind: "method", name: "getProperty", static: false, private: false, access: { has: obj => "getProperty" == obj, get: obj => obj.getProperty }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _getProperties_decorators, { kind: "method", name: "getProperties", static: false, private: false, access: { has: obj => "getProperties" == obj, get: obj => obj.getProperties }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _jsonValue_decorators, { kind: "method", name: "jsonValue", static: false, private: false, access: { has: obj => "jsonValue" == obj, get: obj => obj.jsonValue }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$_decorators, { kind: "method", name: "$", static: false, private: false, access: { has: obj => "$" == obj, get: obj => obj.$ }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _$$_decorators, { kind: "method", name: "$$", static: false, private: false, access: { has: obj => "$$" == obj, get: obj => obj.$$ }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_$$_descriptor = { value: __setFunctionName(async (selector) => {
// [ts] return await _.#$$impl(selector);
// [ts] }, "#$$") }, _private_$$_decorators, { kind: "method", name: "#$$", static: false, private: true, access: { has: obj => #$$ == obj, get: obj => obj.#$$ }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _waitForSelector_decorators, { kind: "method", name: "waitForSelector", static: false, private: false, access: { has: obj => "waitForSelector" == obj, get: obj => obj.waitForSelector }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _isVisible_decorators, { kind: "method", name: "isVisible", static: false, private: false, access: { has: obj => "isVisible" == obj, get: obj => obj.isVisible }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _isHidden_decorators, { kind: "method", name: "isHidden", static: false, private: false, access: { has: obj => "isHidden" == obj, get: obj => obj.isHidden }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _toElement_decorators, { kind: "method", name: "toElement", static: false, private: false, access: { has: obj => "toElement" == obj, get: obj => obj.toElement }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _clickablePoint_decorators, { kind: "method", name: "clickablePoint", static: false, private: false, access: { has: obj => "clickablePoint" == obj, get: obj => obj.clickablePoint }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _hover_decorators, { kind: "method", name: "hover", static: false, private: false, access: { has: obj => "hover" == obj, get: obj => obj.hover }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _click_decorators, { kind: "method", name: "click", static: false, private: false, access: { has: obj => "click" == obj, get: obj => obj.click }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _drag_decorators, { kind: "method", name: "drag", static: false, private: false, access: { has: obj => "drag" == obj, get: obj => obj.drag }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _dragEnter_decorators, { kind: "method", name: "dragEnter", static: false, private: false, access: { has: obj => "dragEnter" == obj, get: obj => obj.dragEnter }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _dragOver_decorators, { kind: "method", name: "dragOver", static: false, private: false, access: { has: obj => "dragOver" == obj, get: obj => obj.dragOver }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _drop_decorators, { kind: "method", name: "drop", static: false, private: false, access: { has: obj => "drop" == obj, get: obj => obj.drop }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _dragAndDrop_decorators, { kind: "method", name: "dragAndDrop", static: false, private: false, access: { has: obj => "dragAndDrop" == obj, get: obj => obj.dragAndDrop }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _select_decorators, { kind: "method", name: "select", static: false, private: false, access: { has: obj => "select" == obj, get: obj => obj.select }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _tap_decorators, { kind: "method", name: "tap", static: false, private: false, access: { has: obj => "tap" == obj, get: obj => obj.tap }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _touchStart_decorators, { kind: "method", name: "touchStart", static: false, private: false, access: { has: obj => "touchStart" == obj, get: obj => obj.touchStart }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _touchMove_decorators, { kind: "method", name: "touchMove", static: false, private: false, access: { has: obj => "touchMove" == obj, get: obj => obj.touchMove }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _touchEnd_decorators, { kind: "method", name: "touchEnd", static: false, private: false, access: { has: obj => "touchEnd" == obj, get: obj => obj.touchEnd }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _focus_decorators, { kind: "method", name: "focus", static: false, private: false, access: { has: obj => "focus" == obj, get: obj => obj.focus }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _type_decorators, { kind: "method", name: "type", static: false, private: false, access: { has: obj => "type" == obj, get: obj => obj.type }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _press_decorators, { kind: "method", name: "press", static: false, private: false, access: { has: obj => "press" == obj, get: obj => obj.press }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _boundingBox_decorators, { kind: "method", name: "boundingBox", static: false, private: false, access: { has: obj => "boundingBox" == obj, get: obj => obj.boundingBox }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _boxModel_decorators, { kind: "method", name: "boxModel", static: false, private: false, access: { has: obj => "boxModel" == obj, get: obj => obj.boxModel }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _screenshot_decorators, { kind: "method", name: "screenshot", static: false, private: false, access: { has: obj => "screenshot" == obj, get: obj => obj.screenshot }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _isIntersectingViewport_decorators, { kind: "method", name: "isIntersectingViewport", static: false, private: false, access: { has: obj => "isIntersectingViewport" == obj, get: obj => obj.isIntersectingViewport }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _scrollIntoView_decorators, { kind: "method", name: "scrollIntoView", static: false, private: false, access: { has: obj => "scrollIntoView" == obj, get: obj => obj.scrollIntoView }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _asLocator_decorators, { kind: "method", name: "asLocator", static: false, private: false, access: { has: obj => "asLocator" == obj, get: obj => obj.asLocator }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] * Cached isolatedHandle to prevent
// [ts] * trying to adopt it multiple times
// [ts] */
// [ts] isolatedHandle = __runInitializers(this, _instanceExtraInitializers);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] handle;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] constructor: (handle, logger) => {
// [ts] super(logger);
// [ts] _.handle = handle;
// [ts] this[_isElementHandle] = true;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] get id() {
// [ts] return _.handle.id;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] get disposed() {
// [ts] return _.handle.disposed;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] getProperty: async (propertyName) => {
// [ts] return await _.handle.getProperty(propertyName);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] getProperties: async () => {
// [ts] return await _.handle.getProperties();
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] evaluate: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluate.name, pageFunction);
// [ts] return await _.handle.evaluate(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] evaluateHandle: async (pageFunction, args) => {
// [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, pageFunction);
// [ts] return await _.handle.evaluateHandle(pageFunction, ...args);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] jsonValue: async () => {
// [ts] return await _.handle.jsonValue();
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] toString: () => {
// [ts] return _.handle.toString();
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] remoteObject: () => {
// [ts] return _.handle.remoteObject();
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] dispose: async () => {
// [ts] await joinAll([_.handle.dispose(), _.isolatedHandle?.dispose()]); // migrated: Promise.all -> joinAll
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] asElement: () => {
// [ts] return this;
// [ts] }
// [ts] /**
// [ts] * Queries the current element for an element matching the given selector.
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
// [ts] * @returns A {@link ElementHandle | element handle} to the first element
// [ts] * matching the given selector. Otherwise, `null`.
// [ts] */
// [ts] async $(selector) {
// [ts] const { updatedSelector, QueryHandler } = getQueryHandlerAndSelector(selector);
// [ts] return (await QueryHandler.queryOne(this, updatedSelector));
// [ts] }
// [ts] /**
// [ts] * Queries the current element for all elements matching the given selector.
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
// [ts] * @returns An array of {@link ElementHandle | element handles} that point to
// [ts] * elements matching the given selector.
// [ts] */
// [ts] async $$(selector, options) {
// [ts] if (options?.isolate == false) {
// [ts] return await _.#$$impl(selector);
// [ts] }
// [ts] return await _.#$$(selector);
// [ts] }
// [ts] /**
// [ts] * Isolates {@link ElementHandle.$$} if needed.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] get #$$() { return _private_$$_descriptor.value; }
// [ts] /**
// [ts] * Implementation for {@link ElementHandle.$$}.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] async #$$impl(selector) {
// [ts] const { updatedSelector, QueryHandler } = getQueryHandlerAndSelector(selector);
// [ts] return await AsyncIterableUtil.collect(QueryHandler.queryAll(this, updatedSelector));
// [ts] }
// [ts] /**
// [ts] * Runs the given function on the first element matching the given selector in
// [ts] * the current element.
// [ts] *
// [ts] * If the given function returns a promise, then this method will wait till
// [ts] * the promise resolves.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const tweetHandle = await page.$('.tweet');
// [ts] * expect(await tweetHandle.$eval('.like', node => node.innerText)).toBe(
// [ts] *   '100',
// [ts] * );
// [ts] * expect(await tweetHandle.$eval('.retweets', node => node.innerText)).toBe(
// [ts] *   '10',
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
// [ts] * @param pageFunction - The function to be evaluated in this element's page's
// [ts] * context. The first element matching the selector will be passed in as the
// [ts] * first argument.
// [ts] * @param args - Additional arguments to pass to `pageFunction`.
// [ts] * @returns A promise to the result of the function.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $eval(selector, pageFunction, ...args) {
// [ts-skip] const env_1 = { stack: [], error: void 0, hasError: false };
// [ts-skip] try {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$eval.name, pageFunction);
// [ts-skip] const elementHandle = __addDisposableResource(env_1, await this.$(selector), false);
// [ts-skip] if (!elementHandle) {
// [ts-skip] throw new Error(`Error: failed to find element matching selector "${selector}"`);
// [ts-skip] }
// [ts-skip] return await elementHandle.evaluate(pageFunction, ...args);
// [ts-skip] }
// [ts-skip] catch (e_1) {
// [ts-skip] env_1.error = e_1;
// [ts-skip] env_1.hasError = true;
// [ts-skip] }
// [ts-skip] finally {
// [ts-skip] __disposeResources(env_1);
// [ts-skip] }
// [ts-skip] }
// [ts] /**
// [ts] * Runs the given function on an array of elements matching the given selector
// [ts] * in the current element.
// [ts] *
// [ts] * If the given function returns a promise, then this method will wait till
// [ts] * the promise resolves.
// [ts] *
// [ts] * @example
// [ts] * HTML:
// [ts] *
// [ts] * ```html
// [ts] * <div class="feed">
// [ts] *   <div class="tweet">Hello!</div>
// [ts] *   <div class="tweet">Hi!</div>
// [ts] * </div>
// [ts] * ```
// [ts] *
// [ts] * JavaScript:
// [ts] *
// [ts] * ```ts
// [ts] * const feedHandle = await page.$('.feed');
// [ts] *
// [ts] * const listOfTweets = await feedHandle.$$eval('.tweet', nodes =>
// [ts] *   nodes.map(n => n.innerText),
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
// [ts] * @param pageFunction - The function to be evaluated in the element's page's
// [ts] * context. An array of elements matching the given selector will be passed to
// [ts] * the function as its first argument.
// [ts] * @param args - Additional arguments to pass to `pageFunction`.
// [ts] * @returns A promise to the result of the function.
// [ts] */
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: async $$eval(selector, pageFunction, ...args) {
// [ts-skip] const env_2 = { stack: [], error: void 0, hasError: false };
// [ts-skip] try {
// [ts-skip] pageFunction = withSourcePuppeteerURLIfNone(this.$$eval.name, pageFunction);
// [ts-skip] const results = await this.$$(selector);
// [ts-skip] const elements = __addDisposableResource(env_2, await this.evaluateHandle((_, ...elements) => {
// [ts-skip] return elements;
// [ts-skip] }, ...results), false);
// [ts-skip] const [result] = await Promise.all([
// [ts-skip] elements.evaluate(pageFunction, ...args),
// [ts-skip] ...results.map(results => {
// [ts-skip] return results.dispose();
// [ts-skip] }),
// [ts-skip] ]);
// [ts-skip] return result;
// [ts-skip] }
// [ts-skip] catch (e_2) {
// [ts-skip] env_2.error = e_2;
// [ts-skip] env_2.hasError = true;
// [ts-skip] }
// [ts-skip] finally {
// [ts-skip] __disposeResources(env_2);
// [ts-skip] }
// [ts-skip] }
// [ts] /**
// [ts] * Wait for an element matching the given selector to appear in the current
// [ts] * element.
// [ts] *
// [ts] * Unlike {@link Frame.waitForSelector}, this method does not work across
// [ts] * navigations or if the element is detached from DOM.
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
// [ts] async _priv_checkVisibility(visibility) {
// [ts] return await _.evaluate(async (element, PuppeteerUtil, visibility) => {
// [ts] return Boolean(PuppeteerUtil.checkVisibility(element, visibility));
// [ts] }, LazyArg.create(context => {
// [ts] return context.puppeteerUtil;
// [ts] }), visibility);
// [ts] }
// [ts] /**
// [ts] * An element is considered to be visible if all of the following is
// [ts] * true:
// [ts] *
// [ts] * - the element has
// [ts] *   {@link https://developer.mozilla.org/en-US/docs/Web/API/Window/getComputedStyle | computed styles}.
// [ts] *
// [ts] * - the element has a non-empty
// [ts] *   {@link https://developer.mozilla.org/en-US/docs/Web/API/Element/getBoundingClientRect | bounding client rect}.
// [ts] *
// [ts] * - the element's {@link https://developer.mozilla.org/en-US/docs/Web/CSS/visibility | visibility}
// [ts] *   is not `hidden` or `collapse`.
// [ts] */
// [ts] isVisible: async () => {
// [ts] return await _._priv_checkVisibility(true);
// [ts] }
// [ts] /**
// [ts] * An element is considered to be hidden if at least one of the following is true:
// [ts] *
// [ts] * - the element has no
// [ts] *   {@link https://developer.mozilla.org/en-US/docs/Web/API/Window/getComputedStyle | computed styles}.
// [ts] *
// [ts] * - the element has an empty
// [ts] *   {@link https://developer.mozilla.org/en-US/docs/Web/API/Element/getBoundingClientRect | bounding client rect}.
// [ts] *
// [ts] * - the element's {@link https://developer.mozilla.org/en-US/docs/Web/CSS/visibility | visibility}
// [ts] *   is `hidden` or `collapse`.
// [ts] */
// [ts] isHidden: async () => {
// [ts] return await _._priv_checkVisibility(false);
// [ts] }
// [ts] /**
// [ts] * Converts the current handle to the given element type.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * const element: ElementHandle<Element> = await page.$(
// [ts] *   '.class-name-of-anchor',
// [ts] * );
// [ts] * // DO NOT DISPOSE `element`, this will be always be the same handle.
// [ts] * const anchor: ElementHandle<HTMLAnchorElement> =
// [ts] *   await element.toElement('a');
// [ts] * ```
// [ts] *
// [ts] * @param tagName - The tag name of the desired element type.
// [ts] * @throws An error if the handle does not match. **The handle will not be
// [ts] * automatically disposed.**
// [ts] */
// [ts] toElement: async (tagName) => {
// [ts] const isMatchingTagName = await _.evaluate((node, tagName) => {
// [ts] return node.nodeName == tagName.toUpperCase();
// [ts] }, tagName);
// [ts] if (!isMatchingTagName) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Element is not a(n) \`${tagName}\` element`);)
// [ts] }
// [ts] return this;
// [ts] }
// [ts] /**
// [ts] * Returns the middle point within an element unless a specific offset is provided.
// [ts] */
// [ts] clickablePoint: async (offset) => {
// [ts] const box = await _._priv_clickableBox();
// [ts] if (!box) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Node is either not clickable or not an Element');)
// [ts] }
// [ts] if (offset != null) {
// [ts] return {
// [ts] x: box.x + offset.x,
// [ts] y: box.y + offset.y,
// [ts] };
// [ts] }
// [ts] return {
// [ts] x: box.x + box.width / 2,
// [ts] y: box.y + box.height / 2,
// [ts] };
// [ts] }
// [ts] /**
// [ts] * This method scrolls element into view if needed, and then
// [ts] * uses {@link Page.mouse} to hover over the center of the element.
// [ts] * If the element is detached from DOM, the method throws an error.
// [ts] */
// [ts] hover: async () => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const { x, y } = await _.clickablePoint();
// [ts] await _.frame.page().mouse.move(x, y);
// [ts] }
// [ts] /**
// [ts] * This method scrolls element into view if needed, and then
// [ts] * uses {@link Page.mouse} to click in the center of the element.
// [ts] * If the element is detached from DOM, the method throws an error.
// [ts] */
// [ts] click: async (options) => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const { x, y } = await _.clickablePoint(options.offset);
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await _.frame.page().mouse.click(x, y, options);
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] if (options.debugHighlight) {
// [ts] await _.frame.page().evaluate((x, y) => {
// [ts] const highlight = document.createElement("div");
// [ts] highlight.innerHTML = `<style>
// [ts] @scope {
// [ts] :scope {
// [ts] position: fixed;
// [ts] left: ${x}px;
// [ts] top: ${y}px;
// [ts] width: 10px;
// [ts] height: 10px;
// [ts] border-radius: 50%;
// [ts] animation: colorChange 10s 1 normal;
// [ts] animation-fill-mode: forwards;
// [ts] }
// [ts] @keyframes colorChange {
// [ts] from {
// [ts] background-color: red;
// [ts] }
// [ts] to {
// [ts] background-color: #FADADD00;
// [ts] }
// [ts] }
// [ts] }
// [ts] </style>`;
// [ts] highlight.addEventListener("animationend", () => {
// [ts] highlight.remove();
// [ts] }, { once: true });
// [ts] document.body.append(highlight);
// [ts] }, x, y);
// [ts] }
// [ts] }
// [ts] }
// [ts] /**
// [ts] * Drags an element over the given element or point.
// [ts] *
// [ts] * @returns DEPRECATED. When drag interception is enabled, the drag payload is
// [ts] * returned.
// [ts] */
// [ts] drag: async (target) => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const page = _.frame.page();
// [ts] if (page.isDragInterceptionEnabled()) {
// [ts] const source = await _.clickablePoint();
// [ts] if (target == ElementHandle) {
// [ts] target = await target.clickablePoint();
// [ts] }
// [ts] return await page.mouse.drag(source, target);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (!page._isDragging) {
// [ts] page._isDragging = true;
// [ts] await _.hover();
// [ts] await page.mouse.down();
// [ts] }
// [ts] if (target == ElementHandle) {
// [ts] await target.hover();
// [ts] }
// [ts] else {
// [ts] await page.mouse.move(target.x, target.y);
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] page._isDragging = false;
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }
// [ts] /**
// [ts] * @deprecated Do not use. `dragenter` will automatically be performed during dragging.
// [ts] */
// [ts] dragEnter: async (data) => {
// [ts] const page = _.frame.page();
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const target = await _.clickablePoint();
// [ts] await page.mouse.dragEnter(target, data);
// [ts] }
// [ts] /**
// [ts] * @deprecated Do not use. `dragover` will automatically be performed during dragging.
// [ts] */
// [ts] dragOver: async (data) => {
// [ts] const page = _.frame.page();
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const target = await _.clickablePoint();
// [ts] await page.mouse.dragOver(target, data);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] async drop(dataOrElement = {
// [ts] items: [],
// [ts] dragOperationsMask: 1,
// [ts] }) {
// [ts] const page = _.frame.page();
// [ts] if ("items" == dataOrElement) {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const destination = await _.clickablePoint();
// [ts] await page.mouse.drop(destination, dataOrElement);
// [ts] }
// [ts] else {
// Note if the rest errors, we still want dragging off because the errors
// is most likely something implying the mouse is no longer dragging.
// [ts] await dataOrElement.drag(this);
// [ts] page._isDragging = false;
// [ts] await page.mouse.up();
// [ts] }
// [ts] }
// [ts] /**
// [ts] * @deprecated Use `ElementHandle.drop` instead.
// [ts] */
// [ts] dragAndDrop: async (target, options) => {
// [ts] const page = _.frame.page();
// [ts] assert(page.isDragInterceptionEnabled(), "Drag Interception is not enabled!");
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const startPoint = await _.clickablePoint();
// [ts] const targetPoint = await target.clickablePoint();
// [ts] await page.mouse.dragAndDrop(startPoint, targetPoint, options);
// [ts] }
// [ts] /**
// [ts] * Triggers a `change` and `input` event once all the provided options have been
// [ts] * selected. If there's no `<select>` element matching `selector`, the method
// [ts] * throws an error.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * handle.select('blue'); // single selection
// [ts] * handle.select('red', 'green', 'blue'); // multiple selections
// [ts] * ```
// [ts] *
// [ts] * @param values - Values of options to select. If the `<select>` has the
// [ts] * `multiple` attribute, all values are considered, otherwise only the first
// [ts] * one is taken into account.
// [ts] */
// [ts] select: async (values) => {
// [ts] for (const value of values) {
// [ts] assert(isString(value), "Values must be strings. Found value \"" +
// [ts] value +
// [ts] "\" of type \"" +
// [ts] @typeName(value) +
// [ts] "\"");
// [ts] }
// [ts] return await _.evaluate((element, vals) => {
// [ts] const values = Set.init(vals);
// [ts] if (!(element == HTMLSelectElement)) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Element is not a <select> element.');)
// [ts] }
// [ts] const selectedValues = Set.init();
// [ts] if (!element.multiple) {
// [ts] for (const option of element.options) {
// [ts] option.selected = false;
// [ts] }
// [ts] for (const option of element.options) {
// [ts] if (values.has(option.value)) {
// [ts] option.selected = true;
// [ts] selectedValues.add(option.value);
// [ts] break;
// [ts] }
// [ts] }
// [ts] }
// [ts] else {
// [ts] for (const option of element.options) {
// [ts] option.selected = values.has(option.value);
// [ts] if (option.selected) {
// [ts] selectedValues.add(option.value);
// [ts] }
// [ts] }
// [ts] }
// [ts] element.dispatchEvent(Event.init("input", { bubbles: true }));
// [ts] element.dispatchEvent(Event.init("change", { bubbles: true }));
// [ts] return [...selectedValues.values()];
// [ts] }, values);
// [ts] }
// [ts] /**
// [ts] * This method scrolls element into view if needed, and then uses
// [ts] * {@link Touchscreen.tap} to tap in the center of the element.
// [ts] * If the element is detached from DOM, the method throws an error.
// [ts] */
// [ts] tap: async () => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const { x, y } = await _.clickablePoint();
// [ts] await _.frame.page().touchscreen.tap(x, y);
// [ts] }
// [ts] /**
// [ts] * This method scrolls the element into view if needed, and then
// [ts] * starts a touch in the center of the element.
// [ts] * @returns A {@link TouchHandle} representing the touch that was started
// [ts] */
// [ts] touchStart: async () => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const { x, y } = await _.clickablePoint();
// [ts] return await _.frame.page().touchscreen.touchStart(x, y);
// [ts] }
// [ts] /**
// [ts] * This method scrolls the element into view if needed, and then
// [ts] * moves the touch to the center of the element.
// [ts] * @param touch - An optional {@link TouchHandle}. If provided, this touch
// [ts] * will be moved. If not provided, the first active touch will be moved.
// [ts] */
// [ts] touchMove: async (touch) => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] const { x, y } = await _.clickablePoint();
// [ts] if (touch) {
// [ts] return await touch.move(x, y);
// [ts] }
// [ts] await _.frame.page().touchscreen.touchMove(x, y);
// [ts] }
// [ts] touchEnd: async () => {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] await _.frame.page().touchscreen.touchEnd();
// [ts] }
// [ts] /**
// [ts] * Calls {@link https://developer.mozilla.org/en-US/docs/Web/API/HTMLElement/focus | focus} on the element.
// [ts] */
// [ts] focus: async () => {
// [ts] await _.evaluate(element => {
// [ts] if (!(element == HTMLElement)) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot focus non-HTMLElement');)
// [ts] }
// [ts] return element.focus();
// [ts] });
// [ts] }
// [ts] /**
// [ts] * Focuses the element, and then sends a `keydown`, `keypress`/`input`, and
// [ts] * `keyup` event for each character in the text.
// [ts] *
// [ts] * To press a special key, like `Control` or `ArrowDown`,
// [ts] * use {@link ElementHandle.press}.
// [ts] *
// [ts] * @example
// [ts] *
// [ts] * ```ts
// [ts] * await elementHandle.type('Hello'); // Types instantly
// [ts] * await elementHandle.type('World', {delay: 100}); // Types slower, like a user
// [ts] * ```
// [ts] *
// [ts] * @example
// [ts] * An example of typing into a text field and then submitting the form:
// [ts] *
// [ts] * ```ts
// [ts] * const elementHandle = await page.$('input');
// [ts] * await elementHandle.type('some text');
// [ts] * await elementHandle.press('Enter');
// [ts] * ```
// [ts] *
// [ts] * @param options - Delay in milliseconds. Defaults to 0.
// [ts] */
// [ts] type: async (text, options) => {
// [ts] await _.focus();
// [ts] await _.frame.page().keyboard.type(text, options);
// [ts] }
// [ts] /**
// [ts] * Focuses the element, and then uses {@link Keyboard.down} and {@link Keyboard.up}.
// [ts] *
// [ts] * @remarks
// [ts] * If `key` is a single character and no modifier keys besides `Shift`
// [ts] * are being held down, a `keypress`/`input` event will also be generated.
// [ts] * The `text` option can be specified to force an input event to be generated.
// [ts] *
// [ts] * **NOTE** Modifier keys DO affect `elementHandle.press`. Holding down `Shift`
// [ts] * will type the text in upper case.
// [ts] *
// [ts] * @param key - Name of key to press, such as `ArrowLeft`.
// [ts] * See {@link KeyInput} for a list of all key names.
// [ts] */
// [ts] press: async (key, options) => {
// [ts] await _.focus();
// [ts] await _.frame.page().keyboard.press(key, options);
// [ts] }
// [ts] async _priv_clickableBox() {
// [ts] const boxes = await _.evaluate(element => {
// [ts] if (!(element == Element)) {
// [ts] return null;
// [ts] }
// [ts] return [...element.getClientRects()].map(rect => {
// [ts] return { x: rect.x, y: rect.y, width: rect.width, height: rect.height };
// [ts] });
// [ts] });
// [ts] if (!boxes?.length) {
// [ts] return null;
// [ts] }
// [ts] await _._priv_intersectBoundingBoxesWithFrame(boxes);
// [ts] let frame = _.frame;
// [ts] let parentFrame;
// [ts] while ((parentFrame = frame?.parentFrame())) {
// [ts] const env_3 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_3, await frame.frameElement(), false);
// [ts] if (!handle) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Unsupported frame type');)
// [ts] }
// [ts] const parentBox = await handle.evaluate(element => {
// Element is not visible.
// [ts] if (element.getClientRects().length == 0) {
// [ts] return null;
// [ts] }
// [ts] const rect = element.getBoundingClientRect();
// [ts] const style = window.getComputedStyle(element);
// [ts] return {
// [ts] left: rect.left +
// [ts] parseInt(style.paddingLeft, 10) +
// [ts] parseInt(style.borderLeftWidth, 10),
// [ts] top: rect.top +
// [ts] parseInt(style.paddingTop, 10) +
// [ts] parseInt(style.borderTopWidth, 10),
// [ts] };
// [ts] });
// [ts] if (!parentBox) {
// [ts] return null;
// [ts] }
// [ts] for (const box of boxes) {
// [ts] box.x += parentBox.left;
// [ts] box.y += parentBox.top;
// [ts] }
// [ts] await handle._priv_intersectBoundingBoxesWithFrame(boxes);
// [ts] frame = parentFrame;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_3) {)
// [ts] env_3.error = e_3;
// [ts] env_3.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_3);
// [ts] }
// [ts] }
// [ts] const box = boxes.find(box => {
// [ts] return box.width >= 1 && box.height >= 1;
// [ts] });
// [ts] if (!box) {
// [ts] return null;
// [ts] }
// [ts] return {
// [ts] x: box.x,
// [ts] y: box.y,
// [ts] height: box.height,
// [ts] width: box.width,
// [ts] };
// [ts] }
// [ts] async _priv_intersectBoundingBoxesWithFrame(boxes) {
// [ts] const { documentWidth, documentHeight } = await _.frame
// [ts] .isolatedRealm()
// [ts] .evaluate(() => {
// [ts] return {
// [ts] documentWidth: document.documentElement.clientWidth,
// [ts] documentHeight: document.documentElement.clientHeight,
// [ts] };
// [ts] });
// [ts] for (const box of boxes) {
// [ts] intersectBoundingBox(box, documentWidth, documentHeight);
// [ts] }
// [ts] }
// [ts] /**
// [ts] * This method returns the bounding box of the element (relative to the main frame),
// [ts] * or `null` if the element is {@link https://drafts.csswg.org/css-display-4/#box-generation | not part of the layout}
// [ts] * (example: `display: none`).
// [ts] */
// [ts] boundingBox: async () => {
// [ts] const box = await _.evaluate(element => {
// [ts] if (!(element == Element)) {
// [ts] return null;
// [ts] }
// Element is not visible.
// [ts] if (element.getClientRects().length == 0) {
// [ts] return null;
// [ts] }
// [ts] const rect = element.getBoundingClientRect();
// [ts] return { x: rect.x, y: rect.y, width: rect.width, height: rect.height };
// [ts] });
// [ts] if (!box) {
// [ts] return null;
// [ts] }
// [ts] const offset = await _._priv_getTopLeftCornerOfFrame();
// [ts] if (!offset) {
// [ts] return null;
// [ts] }
// [ts] return {
// [ts] x: box.x + offset.x,
// [ts] y: box.y + offset.y,
// [ts] height: box.height,
// [ts] width: box.width,
// [ts] };
// [ts] }
// [ts] /**
// [ts] * This method returns boxes of the element,
// [ts] * or `null` if the element is {@link https://drafts.csswg.org/css-display-4/#box-generation | not part of the layout}
// [ts] * (example: `display: none`).
// [ts] *
// [ts] * @remarks
// [ts] *
// [ts] * Boxes are represented as an array of points;
// [ts] * Each Point is an object `{x, y}`. Box points are sorted clock-wise.
// [ts] */
// [ts] boxModel: async () => {
// [ts] const model = await _.evaluate(element => {
// [ts] if (!(element == Element)) {
// [ts] return null;
// [ts] }
// Element is not visible.
// [ts] if (element.getClientRects().length == 0) {
// [ts] return null;
// [ts] }
// [ts] const rect = element.getBoundingClientRect();
// [ts] const style = window.getComputedStyle(element);
// [ts] const offsets = {
// [ts] padding: {
// [ts] left: parseInt(style.paddingLeft, 10),
// [ts] top: parseInt(style.paddingTop, 10),
// [ts] right: parseInt(style.paddingRight, 10),
// [ts] bottom: parseInt(style.paddingBottom, 10),
// [ts] },
// [ts] margin: {
// [ts] left: -parseInt(style.marginLeft, 10),
// [ts] top: -parseInt(style.marginTop, 10),
// [ts] right: -parseInt(style.marginRight, 10),
// [ts] bottom: -parseInt(style.marginBottom, 10),
// [ts] },
// [ts] border: {
// [ts] left: parseInt(style.borderLeft, 10),
// [ts] top: parseInt(style.borderTop, 10),
// [ts] right: parseInt(style.borderRight, 10),
// [ts] bottom: parseInt(style.borderBottom, 10),
// [ts] },
// [ts] };
// [ts] const border = [
// [ts] { x: rect.left, y: rect.top },
// [ts] { x: rect.left + rect.width, y: rect.top },
// [ts] { x: rect.left + rect.width, y: rect.top + rect.height },
// [ts] { x: rect.left, y: rect.top + rect.height },
// [ts] ];
// [ts] const padding = transformQuadWithOffsets(border, offsets.border);
// [ts] const content = transformQuadWithOffsets(padding, offsets.padding);
// [ts] const margin = transformQuadWithOffsets(border, offsets.margin);
// [ts] return {
// [ts] content,
// [ts] padding,
// [ts] border,
// [ts] margin,
// [ts] width: rect.width,
// [ts] height: rect.height,
// [ts] };
// [ts] fn transformQuadWithOffsets(quad: JsVal, offsets: f64): JsVal {
// [ts] return [
// [ts] {
// [ts] x: quad[0].x + offsets.left,
// [ts] y: quad[0].y + offsets.top,
// [ts] },
// [ts] {
// [ts] x: quad[1].x - offsets.right,
// [ts] y: quad[1].y + offsets.top,
// [ts] },
// [ts] {
// [ts] x: quad[2].x - offsets.right,
// [ts] y: quad[2].y - offsets.bottom,
// [ts] },
// [ts] {
// [ts] x: quad[3].x + offsets.left,
// [ts] y: quad[3].y - offsets.bottom,
// [ts] },
// [ts] ];
// [ts] }
// [ts] });
// [ts] if (!model) {
// [ts] return null;
// [ts] }
// [ts] const offset = await _._priv_getTopLeftCornerOfFrame();
// [ts] if (!offset) {
// [ts] return null;
// [ts] }
// [ts] for (const attribute of [
// [ts] "content",
// [ts] "padding",
// [ts] "border",
// [ts] "margin",
// [ts] ]) {
// [ts] for (const point of model[attribute]) {
// [ts] point.x += offset.x;
// [ts] point.y += offset.y;
// [ts] }
// [ts] }
// [ts] return model;
// [ts] }
// [ts] async _priv_getTopLeftCornerOfFrame() {
// [ts] const point = { x: 0, y: 0 };
// [ts] let frame = _.frame;
// [ts] let parentFrame;
// [ts] while ((parentFrame = frame?.parentFrame())) {
// [ts] const env_4 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_4, await frame.frameElement(), false);
// [ts] if (!handle) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Unsupported frame type');)
// [ts] }
// [ts] const parentBox = await handle.evaluate(element => {
// Element is not visible.
// [ts] if (element.getClientRects().length == 0) {
// [ts] return null;
// [ts] }
// [ts] const rect = element.getBoundingClientRect();
// [ts] const style = window.getComputedStyle(element);
// [ts] return {
// [ts] left: rect.left +
// [ts] parseInt(style.paddingLeft, 10) +
// [ts] parseInt(style.borderLeftWidth, 10),
// [ts] top: rect.top +
// [ts] parseInt(style.paddingTop, 10) +
// [ts] parseInt(style.borderTopWidth, 10),
// [ts] };
// [ts] });
// [ts] if (!parentBox) {
// [ts] return null;
// [ts] }
// [ts] point.x += parentBox.left;
// [ts] point.y += parentBox.top;
// [ts] frame = parentFrame;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_4) {)
// [ts] env_4.error = e_4;
// [ts] env_4.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_4);
// [ts] }
// [ts] }
// [ts] return point;
// [ts] }
// [ts] screenshot: async (options) => {
// [ts] const { scrollIntoView = true, clip } = options;
// [ts] const page = _.frame.page();
// Only scroll the element into view if the user wants it.
// [ts] if (scrollIntoView) {
// [ts] await _.scrollIntoViewIfNeeded();
// [ts] }
// [ts] const elementClip = await _._priv_nonEmptyVisibleBoundingBox();
// [ts] const [pageLeft, pageTop] = await _.evaluate(() => {
// [ts] if (!window.visualViewport) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('window.visualViewport is not supported.');)
// [ts] }
// [ts] return [
// [ts] window.visualViewport.pageLeft,
// [ts] window.visualViewport.pageTop,
// [ts] ];
// [ts] });
// [ts] elementClip.x += pageLeft;
// [ts] elementClip.y += pageTop;
// [ts] if (clip) {
// [ts] elementClip.x += clip.x;
// [ts] elementClip.y += clip.y;
// [ts] elementClip.height = clip.height;
// [ts] elementClip.width = clip.width;
// [ts] }
// [ts] return await page.screenshot({ ...options, clip: elementClip });
// [ts] }
// [ts] async _priv_nonEmptyVisibleBoundingBox() {
// [ts] const box = await _.boundingBox();
// [ts] assert(box, "Node is either not visible or not an HTMLElement");
// [ts] assert(box.width != 0, "Node has 0 width.");
// [ts] assert(box.height != 0, "Node has 0 height.");
// [ts] return box;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] assertConnectedElement: async () => {
// [ts] const error = await _.evaluate(async (element) => {
// [ts] if (!element.isConnected) {
// [ts] return "Node is detached from document";
// [ts] }
// [ts] if (element.nodeType != Node.ELEMENT_NODE) {
// [ts] return "Node is not of type HTMLElement";
// [ts] }
// [ts] return;
// [ts] });
// [ts] if (error) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(error);)
// [ts] }
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] scrollIntoViewIfNeeded: async () => {
// [ts] if (await _.isIntersectingViewport({
// [ts] threshold: 1,
// [ts] })) {
// [ts] return;
// [ts] }
// [ts] await _.scrollIntoView();
// [ts] }
// [ts] /**
// [ts] * Resolves to true if the element is visible in the current viewport. If an
// [ts] * element is an SVG, we check if the svg owner element is in the viewport
// [ts] * instead. See https://crbug.com/963246.
// [ts] *
// [ts] * @param options - Threshold for the intersection between 0 (no intersection) and 1
// [ts] * (full intersection). Defaults to 1.
// [ts] */
// [ts] isIntersectingViewport: async (options) => {
// [ts] const env_5 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await _.assertConnectedElement();
// eslint-disable-next-line @puppeteer/use-using -- Returns `this`.
// [ts] const handle = await _._priv_asSVGElementHandle();
// [ts] const target = __addDisposableResource(env_5, handle && (await handle._priv_getOwnerSVGElement()), false);
// [ts] return await (target ?? this).evaluate(async (element, threshold) => {
// [ts] const visibleRatio = await Promise.init(resolve => {
// [ts] const observer = IntersectionObserver.init(entries => {
// [ts] resolve(entries[0].intersectionRatio);
// [ts] observer.disconnect();
// [ts] });
// [ts] observer.observe(element);
// [ts] });
// [ts] return if (threshold == 1) visibleRatio == 1 else visibleRatio > threshold;
// [ts] }, options.threshold ?? 0);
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
// [ts] * Scrolls the element into view using either the automation protocol client
// [ts] * or by calling element.scrollIntoView.
// [ts] */
// [ts] scrollIntoView: async () => {
// [ts] await _.assertConnectedElement();
// [ts] await _.evaluate(async (element) => {
// [ts] element.scrollIntoView({
// [ts] block: "center",
// [ts] inline: "center",
// [ts] behavior: "instant",
// [ts] });
// [ts] });
// [ts] }
// [ts] /**
// [ts] * Creates a locator based on an ElementHandle. This would not allow
// [ts] * refreshing the element handle if it is stale but it allows re-using other
// [ts] * locator pre-conditions.
// [ts] */
// [ts] asLocator: () => {
// [ts] return NodeLocator.createFromHandle(_.frame, this);
// [ts] }
// [ts] /**
// [ts] * Returns true if an element is an SVGElement (included svg, path, rect
// [ts] * etc.).
// [ts] */
// [ts] async _priv_asSVGElementHandle() {
// [ts] if (await _.evaluate(element => {
// [ts] return element == SVGElement;
// [ts] })) {
// [ts] return this;
// [ts] }
// [ts] else {
// [ts] return null;
// [ts] }
// [ts] }
// [ts] async _priv_getOwnerSVGElement() {
// SVGSVGElement.ownerSVGElement === null.
// [ts] return await _.evaluateHandle(element => {
// [ts] if (element == SVGSVGElement) {
// [ts] return element;
// [ts] }
// [ts] return element.ownerSVGElement;
// [ts] });
// [ts] }
// [ts] };
// [ts] })();
fn intersectBoundingBox(box: f64, width: f64, height: f64) {
    box.width = Math.max(if (box.x >= 0) Math.min(width - box.x, box.width) else Math.min(width, box.width + box.x), 0);
    box.height = Math.max(if (box.y >= 0) Math.min(height - box.y, box.height) else Math.min(height, box.height + box.y), 0);
    box.x = Math.max(box.x, 0);
    box.y = Math.max(box.y, 0);
}

export { ElementHandle, bindIsolatedHandle };
