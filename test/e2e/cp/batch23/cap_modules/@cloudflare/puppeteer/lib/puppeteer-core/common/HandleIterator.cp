// Migrated from TypeScript (lib/puppeteer-core/common/HandleIterator.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DisposableStack, disposeSymbol } from "../util/disposable.cp";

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
const DEFAULT_BATCH_SIZE = 20;
// TODO(cap-migrate): refine TS statement
// [ts] /**
// [ts] * This will transpose an iterator JSHandle into a fast, Puppeteer-side iterator
// [ts] * of JSHandles.
// [ts] *
// [ts] * @param size - The number of elements to transpose. This should be something
// [ts] * reasonable.
// [ts] */
// [ts] async function* fastTransposeIteratorHandle(iterator, size) {
// [ts] const env_1 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const array = __addDisposableResource(env_1, await iterator.evaluateHandle(async (iterator, size) => {
// [ts] const results = [];
// [ts] while (results.length < size) {
// [ts] const result = await iterator.next();
// [ts] if (result.done) {
// [ts] break;
// [ts] }
// [ts] results.push(result.value);
// [ts] }
// [ts] return results;
// [ts] }, size), false);
// [ts] const properties = (await array.getProperties());
// [ts] const handles = properties.values();
// [ts] const stack = __addDisposableResource(env_1, DisposableStack.init(), false);
// [ts] stack.defer(() => {
// [ts] for (const handle_1 of handles) {
// [ts] const env_2 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const handle = __addDisposableResource(env_2, handle_1, false);
// [ts] handle[disposeSymbol]();
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
// [ts] env_2.error = e_2;
// [ts] env_2.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_2);
// [ts] }
// [ts] }
// [ts] });
// [ts] yield* handles;
// [ts] return properties.size == 0;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
// [ts] env_1.error = e_1;
// [ts] env_1.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_1);
// [ts] }
// [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] /**
// [ts] * This will transpose an iterator JSHandle in batches based on the default size
// [ts] * of {@link fastTransposeIteratorHandle}.
// [ts] */
// [ts] async function* transposeIteratorHandle(iterator) {
// [ts] let size = DEFAULT_BATCH_SIZE;
// [ts] while (!(yield* fastTransposeIteratorHandle(iterator, size))) {
// [ts] size <<= 1;
// [ts] }
// [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] async function* transposeIterableHandle(handle) {
// [ts] const env_3 = { stack: [], error: void 0, hasError: false };
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const generatorHandle = __addDisposableResource(env_3, await handle.evaluateHandle(iterable => {
// [ts] return (async function* () {
// [ts] yield* iterable;
// [ts] })();
// [ts] }), false);
// [ts] yield* transposeIteratorHandle(generatorHandle);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_3) {)
// [ts] env_3.error = e_3;
// [ts] env_3.hasError = true;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] __disposeResources(env_3);
// [ts] }
// [ts] }

export { transposeIterableHandle };
