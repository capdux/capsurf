// Migrated from TypeScript (lib/puppeteer-core/cdp/ScreenRecording.js) via cap from -ts

import { CDPSessionEvent } from "../api/CDPSession.cp";
import { ScreenRecording } from "../api/ScreenRecording.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { guarded } from "../util/decorators.cp";
import { stringToTypedArray } from "../util/encoding.cp";

/**
 * @license
 * Copyright 2026 Google Inc.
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
/**
 * @internal
 */
// TODO(cap-migrate): refine TS statement
// [ts] let CdpScreenRecording = (() => {
// [ts] let _classSuper = ScreenRecording;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _stop_decorators;
// [ts] return class CdpScreenRecording extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] _stop_decorators = [guarded()];
// [ts] __esDecorate(this, null, _stop_decorators, { kind: "method", name: "stop", static: false, private: false, access: { has: obj => "stop" == obj, get: obj => obj.stop }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] _priv_streamHandle = __runInitializers(this, _instanceExtraInitializers);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] constructor: (page, options, logger) => {
// [ts] super(page, options, logger);
// [ts] const { client } = _.page.mainFrame();
// [ts] client?.once?.(CDPSessionEvent.Disconnected, () => {
// [ts] void _.stop().catch(err => {
// [ts] _.logger(DEBUG_PREFIXES.error)?.(err);
// [ts] });
// [ts] });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] _start: async () => {
// [ts] const { client } = _.page.mainFrame();
// [ts] const frameRate = _.options.frameRate ?? _.options.fps;
// @ts-expect-error Page.startScreenRecording is not yet in devtools-protocol
// [ts] const result = (await client.send("Page.startScreenRecording", {
// [ts] audio: _.options.audio,
// [ts] maxWidth: _.options.maxWidth,
// [ts] maxHeight: _.options.maxHeight,
// [ts] frameRate,
// [ts] }));
// [ts] _._priv_streamHandle = result.stream;
// [ts] }
// [ts] /**
// [ts] * Stops the screen recording.
// [ts] *
// [ts] * @public
// [ts] */
// [ts] stop: async () => {
// [ts] if (_.stopped) {
// [ts] return;
// [ts] }
// [ts] _.stopped = true;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const { client } = _.page.mainFrame();
// [ts] await client
// @ts-expect-error Page.stopScreenRecording is not yet in devtools-protocol
// [ts] .send("Page.stopScreenRecording")
// [ts] .catch(err => {
// [ts] _.logger(DEBUG_PREFIXES.error)?.(err);
// [ts] });
// [ts] if (!_._priv_streamHandle) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Screen recording stream handle is missing.');)
// [ts] }
// [ts] let eof = false;
// [ts] while (!eof) {
// [ts] const { data, base64Encoded, eof: isEof, } = await client.send("IO.read", { handle: _._priv_streamHandle });
// [ts] eof = isEof;
// [ts] if (data) {
// [ts] const buffer = stringToTypedArray(data, base64Encoded ?? false);
// [ts] _.controller.enqueue(buffer);
// [ts] for (const dest of _.destinations) {
// [ts] dest.write(buffer);
// [ts] }
// [ts] }
// [ts] }
// [ts] await client.send("IO.close", { handle: _._priv_streamHandle }).catch(err => {
// [ts] _.logger(DEBUG_PREFIXES.error)?.(err);
// [ts] });
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] await _.closeDestinations();
// [ts] }
// [ts] }
// [ts] };
// [ts] })();

export { CdpScreenRecording };
