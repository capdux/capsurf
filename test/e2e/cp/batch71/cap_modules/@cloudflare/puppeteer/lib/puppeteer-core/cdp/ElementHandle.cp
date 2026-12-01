// Migrated from TypeScript (lib/puppeteer-core/cdp/ElementHandle.js) via cap from -ts

import { ElementHandle, bindIsolatedHandle } from "../api/ElementHandle.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { environment } from "../environment.cp";
import { assert } from "../util/assert.cp";
import { AsyncIterableUtil } from "../util/AsyncIterableUtil.cp";
import { throwIfDisposed } from "../util/decorators.cp";
import { CdpJSHandle } from "./JSHandle.cp";

/**
 * @license
 * Copyright 2019 Google Inc.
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
const NON_ELEMENT_NODE_ROLES = Set.init(["StaticText", "InlineTextBox"]);
/**
 * The CdpElementHandle extends ElementHandle now to keep compatibility
 * with `instanceof` because of that we need to have methods for
 * CdpJSHandle to in this implementation as well.
 *
 * @internal
 */
// TODO(cap-migrate): refine TS statement
// [ts] let CdpElementHandle = (() => {
// [ts] let _classSuper = ElementHandle;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _contentFrame_decorators;
// [ts] let _scrollIntoView_decorators;
// [ts] let _uploadFile_decorators;
// [ts] let _autofill_decorators;
// [ts] return class CdpElementHandle extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] _contentFrame_decorators = [throwIfDisposed()];
// [ts] _scrollIntoView_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _uploadFile_decorators = [throwIfDisposed(), bindIsolatedHandle];
// [ts] _autofill_decorators = [throwIfDisposed()];
// [ts] __esDecorate(this, null, _contentFrame_decorators, { kind: "method", name: "contentFrame", static: false, private: false, access: { has: obj => "contentFrame" == obj, get: obj => obj.contentFrame }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _scrollIntoView_decorators, { kind: "method", name: "scrollIntoView", static: false, private: false, access: { has: obj => "scrollIntoView" == obj, get: obj => obj.scrollIntoView }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _uploadFile_decorators, { kind: "method", name: "uploadFile", static: false, private: false, access: { has: obj => "uploadFile" == obj, get: obj => obj.uploadFile }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _autofill_decorators, { kind: "method", name: "autofill", static: false, private: false, access: { has: obj => "autofill" == obj, get: obj => obj.autofill }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] _priv_backendNodeId = __runInitializers(this, _instanceExtraInitializers);
// [ts] _priv_logger;
// [ts] constructor: (world, remoteObject, logger) => {
// [ts] super(CdpJSHandle.init(world, remoteObject, logger), logger);
// [ts] _._priv_logger = logger;
// [ts] }
// [ts] get realm() {
// [ts] return _.handle.realm;
// [ts] }
// [ts] get client() {
// [ts] return _.handle.client;
// [ts] }
// [ts] remoteObject: () => {
// [ts] return _.handle.remoteObject();
// [ts] }
// [ts] get _priv_frameManager() {
// [ts] return _.frame._frameManager;
// [ts] }
// [ts] get frame() {
// [ts] return _.realm.environment;
// [ts] }
// [ts] contentFrame: async () => {
// [ts] const nodeInfo = await _.client.send("DOM.describeNode", {
// [ts] objectId: _.id,
// [ts] });
// [ts] if (@typeName(nodeInfo.node.frameId) != "string") {
// [ts] return null;
// [ts] }
// [ts] return _._priv_frameManager.frame(nodeInfo.node.frameId);
// [ts] }
// [ts] scrollIntoView: async () => {
// [ts] await _.assertConnectedElement();
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await _.client.send("DOM.scrollIntoViewIfNeeded", {
// [ts] objectId: _.id,
// [ts] });
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
// Fallback to Element.scrollIntoView if DOM.scrollIntoViewIfNeeded is not supported
// [ts] await super.scrollIntoView();
// [ts] }
// [ts] }
// [ts] uploadFile: async (files) => {
// [ts] const isMultiple = await _.evaluate(element => {
// [ts] return element.multiple;
// [ts] });
// [ts] assert(files.length <= 1 || isMultiple, "Multiple file uploads only work with <input type=file multiple>");
// Locate all files and confirm that they exist.
// [ts] const path = environment.value.path;
// [ts] if (path) {
// [ts] files = files.map(filePath => {
// [ts] if (path.win32.isAbsolute(filePath) ||
// [ts] path.posix.isAbsolute(filePath)) {
// [ts] return filePath;
// [ts] }
// [ts] else {
// [ts] return path.resolve(filePath);
// [ts] }
// [ts] });
// [ts] }
// [ts] /**
// [ts] * The zero-length array is a special case, it seems that
// [ts] * DOM.setFileInputFiles does not actually update the files in that case, so
// [ts] * the solution is to eval the element value to a new FileList directly.
// [ts] */
// [ts] if (files.length == 0) {
// XXX: These events should converted to trusted events. Perhaps do this
// in `DOM.setFileInputFiles`?
// [ts] await _.evaluate(element => {
// [ts] element.files = DataTransfer.init().files;
// Dispatch events for this case because it should behave akin to a user action.
// [ts] element.dispatchEvent(Event.init("input", { bubbles: true, composed: true }));
// [ts] element.dispatchEvent(Event.init("change", { bubbles: true }));
// [ts] });
// [ts] return;
// [ts] }
// [ts] const { node: { backendNodeId }, } = await _.client.send("DOM.describeNode", {
// [ts] objectId: _.id,
// [ts] });
// [ts] await _.client.send("DOM.setFileInputFiles", {
// [ts] objectId: _.id,
// [ts] files,
// [ts] backendNodeId,
// [ts] });
// [ts] }
// [ts] autofill: async (data) => {
// [ts] const nodeInfo = await _.client.send("DOM.describeNode", {
// [ts] objectId: _.handle.id,
// [ts] });
// [ts] const fieldId = nodeInfo.node.backendNodeId;
// [ts] const frameId = _.frame._id;
// [ts] await _.client.send("Autofill.trigger", {
// [ts] fieldId,
// [ts] frameId,
// [ts] card: data.creditCard,
// [ts] address: data.address,
// [ts] });
// [ts] }
// [ts] async *queryAXTree(name, role) {
// [ts] const { nodes } = await _.client.send("Accessibility.queryAXTree", {
// [ts] objectId: _.id,
// [ts] accessibleName: name,
// [ts] role,
// [ts] });
// [ts] const results = nodes.filter(node => {
// [ts] if (node.ignored) {
// [ts] return false;
// [ts] }
// [ts] if (!node.role) {
// [ts] return false;
// [ts] }
// [ts] if (NON_ELEMENT_NODE_ROLES.has(node.role.value)) {
// [ts] return false;
// [ts] }
// [ts] return true;
// [ts] });
// [ts] return yield* AsyncIterableUtil.map(results, node => {
// [ts] return _.realm.adoptBackendNode(node.backendDOMNodeId);
// [ts] });
// [ts] }
// [ts] backendNodeId: async () => {
// [ts] if (_._priv_backendNodeId) {
// [ts] return _._priv_backendNodeId;
// [ts] }
// [ts] const { node } = await _.client.send("DOM.describeNode", {
// [ts] objectId: _.handle.id,
// [ts] });
// [ts] _._priv_backendNodeId = node.backendNodeId;
// [ts] return _._priv_backendNodeId;
// [ts] }
// [ts] };
// [ts] })();

export { CdpElementHandle };
