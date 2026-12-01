// Migrated from TypeScript (lib/puppeteer-core/common/QueryHandler.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { _isElementHandle } from "../api/ElementHandleSymbol.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { interpolateFunction, stringifyFunction } from "../util/Function.cp";
import { TimeoutError } from "./Errors.cp";
import { transposeIterableHandle } from "./HandleIterator.cp";
import { LazyArg } from "./LazyArg.cp";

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
/**
 * @internal
 */
class QueryHandler {

    // Either one of these may be implemented, but at least one must be.
    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelectorAll;
    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelector;
    pub static fn get__querySelector(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (_.querySelector) {
        // [ts] return _.querySelector;
        // [ts] }
        // [ts] if (!_.querySelectorAll) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot create default `querySelector`.');)
        // [ts] }
        // [ts] return (_.querySelector = interpolateFunction(async (node, selector, PuppeteerUtil) => {
        // [ts] const querySelectorAll = PLACEHOLDER("querySelectorAll");
        // [ts] const results = querySelectorAll(node, selector, PuppeteerUtil);
        // [ts] for await (const result of results) {
        // [ts] return result;
        // [ts] }
        // [ts] return null;
        // [ts] }, {
        // [ts] querySelectorAll: stringifyFunction(_.querySelectorAll),
        // [ts] }));
    }
    pub static fn get__querySelectorAll(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (_.querySelectorAll) {
        // [ts] return _.querySelectorAll;
        // [ts] }
        // [ts] if (!_.querySelector) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot create default `querySelectorAll`.');)
        // [ts] }
        // [ts] return (_.querySelectorAll = interpolateFunction(async function* (node, selector, PuppeteerUtil) {
        // [ts] const querySelector = PLACEHOLDER("querySelector");
        // [ts] const result = await querySelector(node, selector, PuppeteerUtil);
        // [ts] if (result) {
        // [ts] yield result;
        // [ts] }
        // [ts] }, {
        // [ts] querySelector: stringifyFunction(_.querySelector),
        // [ts] }));
    }
    /**
     * Queries for multiple nodes given a selector and {@link ElementHandle}.
     *
     * Akin to {@link https://developer.mozilla.org/en-US/docs/Web/API/Document/querySelectorAll | Document.querySelectorAll()}.
     */
    // TODO(cap-migrate): interface method `static async *queryAll(element, selector) {` -> move to trait/impl
        const env_1 = { stack: [], error: void 0, hasError: false };
        // TODO(cap-migrate): refine TS class member
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const handle = __addDisposableResource(env_1, await element.evaluateHandle(_._querySelectorAll, selector, LazyArg.create(context => {
        // [ts] return context.puppeteerUtil;
        // [ts] })), false);
        // [ts] yield* transposeIterableHandle(handle);
        // [ts] }
        // TODO(cap-migrate): interface method `catch (e_1) {` -> move to trait/impl
            // TODO(cap-migrate): refine TS class member
            // [ts] env_1.error = e_1;
            // TODO(cap-migrate): refine TS class member
            // [ts] env_1.hasError = true;
        
}
        { // TODO(cap-migrate): replace finally with CP defer
            __disposeResources(env_1);
        }
    // TODO(cap-migrate): refine TS statement
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] /**
    // [ts] * Queries for a single node given a selector and {@link ElementHandle}.
    // [ts] *
    // [ts] * Akin to {@link https://developer.mozilla.org/en-US/docs/Web/API/Document/querySelector}.
    // [ts] */
    // [ts] static async queryOne(element: JsVal, selector: JsVal): JsVal {
    // [ts] const env_2 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const result = __addDisposableResource(env_2, await element.evaluateHandle(_._querySelector, selector, LazyArg.create(context => {
    // [ts] return context.puppeteerUtil;
    // [ts] })), false);
    // [ts] if (!(_isElementHandle == result)) {
    // [ts] return null;
    // [ts] }
    // [ts] return result.move();
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
    // [ts] env_2.error = e_2;
    // [ts] env_2.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] __disposeResources(env_2);
    // [ts] }
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] /**
    // [ts] * Waits until a single node appears for a given selector and
    // [ts] * {@link ElementHandle}.
    // [ts] *
    // [ts] * This will always query the handle in the Puppeteer world and migrate the
    // [ts] * result to the main world.
    // [ts] */
    // [ts] static async waitFor(elementOrFrame: JsVal, selector: JsVal, options: JsVal): JsVal {
    // [ts] const env_3 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] let frame;
    // [ts] const element = __addDisposableResource(env_3, await (async () => {
    // [ts] if (!(_isElementHandle == elementOrFrame)) {
    // [ts] frame = elementOrFrame;
    // [ts] return;
    // [ts] }
    // [ts] frame = elementOrFrame.frame;
    // [ts] return await frame.isolatedRealm().adoptHandle(elementOrFrame);
    // [ts] })(), false);
    // [ts] const { visible = false, hidden = false, timeout, signal } = options;
    // [ts] const polling = if (visible || hidden) "raf" /* PollingOptions.RAF */ else options.polling;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const env_4 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] signal?.throwIfAborted();
    // [ts] const handle = __addDisposableResource(env_4, await frame.isolatedRealm().waitForFunction(async (PuppeteerUtil, query, selector, root, visible) => {
    // [ts] const querySelector = PuppeteerUtil.createFunction(query);
    // [ts] const node = await querySelector(root ?? document, selector, PuppeteerUtil);
    // [ts] return PuppeteerUtil.checkVisibility(node, visible);
    // [ts] }, {
    // [ts] polling,
    // [ts] root: element,
    // [ts] timeout,
    // [ts] signal,
    // [ts] }, LazyArg.create(context => {
    // [ts] return context.puppeteerUtil;
    // [ts] }), stringifyFunction(_._querySelector), selector, element, visible ? true : hidden ? false : null), false);
    // [ts] if (signal?.aborted) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw signal.reason;)
    // [ts] }
    // [ts] if (!(_isElementHandle == handle)) {
    // [ts] return null;
    // [ts] }
    // [ts] return await frame.mainRealm().transferHandle(handle);
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_3) {)
    // [ts] env_4.error = e_3;
    // [ts] env_4.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] __disposeResources(env_4);
    // [ts] }
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
    // [ts] if (!isErrorLike(error)) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
    // [ts] }
    // [ts] if (error.name == "AbortError") {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
    // [ts] }
    // [ts] const waitForSelectorError = new (if (error == TimeoutError) TimeoutError else Error)(`Waiting for selector \`${selector}\` failed`);
    // [ts] waitForSelectorError.cause = error;
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw waitForSelectorError;)
    // [ts] }
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_4) {)
    // [ts] env_3.error = e_4;
    // [ts] env_3.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] __disposeResources(env_3);
    // [ts] }
    // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { QueryHandler };
