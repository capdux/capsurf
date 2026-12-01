// Migrated from TypeScript (lib/puppeteer-core/cdp/Frame.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Frame, FrameEvent, throwIfDetached } from "../api/Frame.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { UnsupportedOperation } from "../common/Errors.cp";
import { Deferred } from "../util/Deferred.cp";
import { disposeSymbol } from "../util/disposable.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { Accessibility } from "./Accessibility.cp";
import { FrameManagerEvent } from "./FrameManagerEvents.cp";
import { IsolatedWorld } from "./IsolatedWorld.cp";
import { PUPPETEER_WORLD, MAIN_WORLD } from "./IsolatedWorlds.cp";
import { LifecycleWatcher } from "./LifecycleWatcher.cp";
import { CDP_BINDING_PREFIX } from "./utils.cp";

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
/**
 * @internal
 */
// TODO(cap-migrate): refine TS statement
// [ts] let CdpFrame = (() => {
// [ts] let _classSuper = Frame;
// [ts] let _instanceExtraInitializers = [];
// [ts] let _goto_decorators;
// [ts] let _waitForNavigation_decorators;
// [ts] let _setContent_decorators;
// [ts] let _addPreloadScript_decorators;
// [ts] let _addExposedFunctionBinding_decorators;
// [ts] let _removeExposedFunctionBinding_decorators;
// [ts] let _waitForDevicePrompt_decorators;
// [ts] return class CdpFrame extends _classSuper {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(_classSuper["__symbol_metadata"] ?? null) else void 0;
// [ts] __esDecorate(this, null, _goto_decorators, { kind: "method", name: "goto", static: false, private: false, access: { has: obj => "goto" == obj, get: obj => obj.goto }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _waitForNavigation_decorators, { kind: "method", name: "waitForNavigation", static: false, private: false, access: { has: obj => "waitForNavigation" == obj, get: obj => obj.waitForNavigation }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _setContent_decorators, { kind: "method", name: "setContent", static: false, private: false, access: { has: obj => "setContent" == obj, get: obj => obj.setContent }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _addPreloadScript_decorators, { kind: "method", name: "addPreloadScript", static: false, private: false, access: { has: obj => "addPreloadScript" == obj, get: obj => obj.addPreloadScript }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _addExposedFunctionBinding_decorators, { kind: "method", name: "addExposedFunctionBinding", static: false, private: false, access: { has: obj => "addExposedFunctionBinding" == obj, get: obj => obj.addExposedFunctionBinding }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _removeExposedFunctionBinding_decorators, { kind: "method", name: "removeExposedFunctionBinding", static: false, private: false, access: { has: obj => "removeExposedFunctionBinding" == obj, get: obj => obj.removeExposedFunctionBinding }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, null, _waitForDevicePrompt_decorators, { kind: "method", name: "waitForDevicePrompt", static: false, private: false, access: { has: obj => "waitForDevicePrompt" == obj, get: obj => obj.waitForDevicePrompt }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] _priv_url = (__runInitializers(this, _instanceExtraInitializers), "");
// [ts] _priv_detached = false;
// [ts] _priv_client;
// [ts] _frameManager;
// [ts] _loaderId = "";
// [ts] _lifecycleEvents = Set.init();
// [ts] _id;
// [ts] _parentId;
// [ts] accessibility;
// [ts] worlds;
// [ts] extensionWorlds = {};
// [ts] _priv_logger;
// [ts] constructor: (frameManager, frameId, parentFrameId, client, logger) => {
// [ts] super(logger);
// [ts] _._frameManager = frameManager;
// [ts] _._priv_url = "";
// [ts] _._id = frameId;
// [ts] _._parentId = parentFrameId;
// [ts] _._priv_detached = false;
// [ts] _._priv_client = client;
// [ts] _._priv_logger = logger;
// [ts] _._loaderId = "";
// [ts] _.worlds = {
// [ts] [MAIN_WORLD]: IsolatedWorld.init(this, _._frameManager.timeoutSettings, MAIN_WORLD, logger),
// [ts] [PUPPETEER_WORLD]: IsolatedWorld.init(this, _._frameManager.timeoutSettings, PUPPETEER_WORLD, logger),
// [ts] };
// [ts] _.accessibility = Accessibility.init(_.worlds[MAIN_WORLD], frameId, logger);
// [ts] _.on(FrameEvent.FrameSwappedByActivation, () => {
// Emulate loading process for swapped frames.
// [ts] _._onLoadingStarted();
// [ts] _._onLoadingStopped();
// [ts] });
// [ts] _.registerWorldListeners(_.worlds[MAIN_WORLD]);
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] registerWorldListeners: (world) => {
// [ts] world.emitter.on("consoleapicalled", event => {
// [ts] _._frameManager.emit(FrameManagerEvent.ConsoleApiCalled, [
// [ts] world,
// [ts] event,
// [ts] ]);
// [ts] });
// [ts] world.emitter.on("bindingcalled", event => {
// [ts] _._frameManager.emit(FrameManagerEvent.BindingCalled, [world, event]);
// [ts] });
// [ts] }
// [ts] /**
// [ts] * This is used internally in DevTools.
// [ts] *
// [ts] * @internal
// [ts] */
// [ts] _client: () => {
// [ts] return _._priv_client;
// [ts] }
// [ts] /**
// [ts] * Updates the frame ID with the new ID. This happens when the main frame is
// [ts] * replaced by a different frame.
// [ts] */
// [ts] updateId: (id) => {
// [ts] _._id = id;
// [ts] }
// [ts] updateClient: (client) => {
// [ts] _._priv_client = client;
// [ts] }
// [ts] page: () => {
// [ts] return _._frameManager.page();
// [ts] }
// [ts] goto: async (url, options) => {
// [ts] if (!_.page()._isUrlAllowed(url)) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Navigation to ${url} is blocked by blocklist/allowlist rules`);)
// [ts] }
// [ts] const { referer = _._frameManager.networkManager.extraHTTPHeaders()["referer"], referrerPolicy = _._frameManager.networkManager.extraHTTPHeaders()["referer-policy"], waitUntil = ["load"], timeout = _._frameManager.timeoutSettings.navigationTimeout(), } = options;
// [ts] let ensureNewDocumentNavigation = false;
// [ts] const watcher = LifecycleWatcher.init(_._frameManager.networkManager, this, waitUntil, timeout);
// [ts] let error = await Deferred.race([
// [ts] navigate(if (_._priv_client, url, referer, referrerPolicy) referrerPolicyToProtocol(referrerPolicy) else null, _._id),
// [ts] watcher.terminationPromise(),
// [ts] ]);
// [ts] if (!error) {
// [ts] error = await Deferred.race([
// [ts] watcher.terminationPromise(),
// [ts] if (ensureNewDocumentNavigation) watcher.newDocumentNavigationPromise() else watcher.sameDocumentNavigationPromise(),
// [ts] ]);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (error) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] return await watcher.navigationResponse();
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] watcher.dispose();
// [ts] }
// [ts] async fn navigate(client: JsVal, url: JsVal, referrer: JsVal, referrerPolicy: JsVal, frameId: JsVal): JsVal {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const response = await client.send("Page.navigate", {
// [ts] url,
// [ts] referrer,
// [ts] frameId,
// [ts] referrerPolicy,
// [ts] });
// [ts] ensureNewDocumentNavigation = !!response.loaderId;
// [ts] if (response.errorText == "net::ERR_HTTP_RESPONSE_CODE_FAILURE") {
// [ts] return null;
// [ts] }
// [ts] return if (response.errorText) Error.init(`${response.errorText} at ${url}`) else null;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] if (isErrorLike(error)) {
// [ts] return error;
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }
// [ts] }
// [ts] waitForNavigation: async (options) => {
// [ts] const { waitUntil = ["load"], timeout = _._frameManager.timeoutSettings.navigationTimeout(), signal, } = options;
// [ts] const watcher = LifecycleWatcher.init(_._frameManager.networkManager, this, waitUntil, timeout, signal);
// [ts] const error = await Deferred.race([
// [ts] watcher.terminationPromise(),
// [ts] ...(if (options.ignoreSameDocumentNavigation) [] else [watcher.sameDocumentNavigationPromise()]),
// [ts] watcher.newDocumentNavigationPromise(),
// [ts] ]);
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (error) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] const result = await Deferred.race([watcher.terminationPromise(), watcher.navigationResponse()]);
// [ts] if (result == Error) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] return result || null;
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] watcher.dispose();
// [ts] }
// [ts] }
// [ts] get client() {
// [ts] return _._priv_client;
// [ts] }
// [ts] mainRealm: () => {
// [ts] return _.worlds[MAIN_WORLD];
// [ts] }
// [ts] isolatedRealm: () => {
// [ts] return _.worlds[PUPPETEER_WORLD];
// [ts] }
// [ts] setContent: async (html, options) => {
// [ts] const { waitUntil = ["load"], timeout = _._frameManager.timeoutSettings.navigationTimeout(), } = options;
// We rely upon the fact that the document is reopened, which resets the
// frame lifecycle with an "init" lifecycle event.
// @see https://crrev.com/608658
// [ts] await _.setFrameContent(html);
// [ts] const watcher = LifecycleWatcher.init(_._frameManager.networkManager, this, waitUntil, timeout);
// [ts] const error = await Deferred.race([
// [ts] watcher.terminationPromise(),
// [ts] watcher.lifecyclePromise(),
// [ts] ]);
// [ts] watcher.dispose();
// [ts] if (error) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] setFrameContent: async (content) => {
// Writing the content from the page would go through document.write, which
// makes Chrome treat parser-blocking cross-site scripts in it as an
// intervention candidate and may block them outright.
// [ts] await _._priv_client.send("Page.setDocumentContent", {
// [ts] frameId: _._id,
// [ts] html: content,
// [ts] });
// [ts] }
// [ts] url: () => {
// [ts] return _._priv_url;
// [ts] }
// [ts] parentFrame: () => {
// [ts] return _._frameManager._frameTree.parentFrame(_._id) || null;
// [ts] }
// [ts] childFrames: () => {
// [ts] return _._frameManager._frameTree.childFrames(_._id);
// [ts] }
// [ts] _priv_deviceRequestPromptManager() {
// [ts] return _._frameManager._deviceRequestPromptManager(_._priv_client);
// [ts] }
// [ts] addPreloadScript: async (preloadScript) => {
// [ts] const parentFrame = _.parentFrame();
// [ts] if (parentFrame && _._priv_client == parentFrame.client) {
// [ts] return;
// [ts] }
// [ts] if (preloadScript.getIdForFrame(this)) {
// [ts] return;
// [ts] }
// [ts] const { identifier } = await _._priv_client.send("Page.addScriptToEvaluateOnNewDocument", {
// [ts] source: preloadScript.source,
// [ts] });
// [ts] preloadScript.setIdForFrame(this, identifier);
// [ts] }
// [ts] addExposedFunctionBinding: async (binding) => {
// If a frame has not started loading, it might never start. Rely on
// addScriptToEvaluateOnNewDocument in that case.
// [ts] if (this != _._frameManager.mainFrame() && !_._hasStartedLoading) {
// [ts] return;
// [ts] }
// [ts] await joinAll([ // migrated: Promise.all -> joinAll
// [ts] _._priv_client.send("Runtime.addBinding", {
// [ts] name: CDP_BINDING_PREFIX + binding.name,
// [ts] }),
// [ts] _.evaluate(binding.initSource).catch(error => {
// [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] }),
// [ts] ]);
// [ts] }
// [ts] removeExposedFunctionBinding: async (binding) => {
// If a frame has not started loading, it might never start. Rely on
// addScriptToEvaluateOnNewDocument in that case.
// [ts] if (this != _._frameManager.mainFrame() && !_._hasStartedLoading) {
// [ts] return;
// [ts] }
// [ts] await joinAll([ // migrated: Promise.all -> joinAll
// [ts] _._priv_client.send("Runtime.removeBinding", {
// [ts] name: CDP_BINDING_PREFIX + binding.name,
// [ts] }),
// [ts] _.evaluate(name => {
// Removes the dangling Puppeteer binding wrapper.
// @ts-expect-error: In a different context.
// [ts] globalThis[name] = null;
// [ts] }, binding.name).catch(error => {
// [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] }),
// [ts] ]);
// [ts] }
// [ts] waitForDevicePrompt: async (options) => {
// [ts] return await _._priv_deviceRequestPromptManager().waitForDevicePrompt(options);
// [ts] }
// [ts] _navigated: (framePayload) => {
// [ts] _._name = framePayload.name;
// [ts] _._priv_url = `${framePayload.url}${framePayload.urlFragment || ""}`;
// [ts] }
// [ts] _navigatedWithinDocument: (url) => {
// [ts] _._priv_url = url;
// [ts] }
// [ts] _onLifecycleEvent: (loaderId, name) => {
// [ts] if (name == "init") {
// [ts] _._loaderId = loaderId;
// [ts] _._lifecycleEvents.clear();
// [ts] }
// [ts] _._lifecycleEvents.add(name);
// [ts] }
// [ts] _onLoadingStopped: () => {
// [ts] _._lifecycleEvents.add("DOMContentLoaded");
// [ts] _._lifecycleEvents.add("load");
// [ts] }
// [ts] _onLoadingStarted: () => {
// [ts] _._hasStartedLoading = true;
// [ts] }
// [ts] get detached() {
// [ts] return _._priv_detached;
// [ts] }
// [ts] [(_goto_decorators = [throwIfDetached], _waitForNavigation_decorators = [throwIfDetached], _setContent_decorators = [throwIfDetached], _addPreloadScript_decorators = [throwIfDetached], _addExposedFunctionBinding_decorators = [throwIfDetached], _removeExposedFunctionBinding_decorators = [throwIfDetached], _waitForDevicePrompt_decorators = [throwIfDetached], disposeSymbol)]() {
// [ts] if (_._priv_detached) {
// [ts] return;
// [ts] }
// [ts] _._priv_detached = true;
// [ts] _.worlds[MAIN_WORLD][disposeSymbol]();
// [ts] _.worlds[PUPPETEER_WORLD][disposeSymbol]();
// [ts] for (const extensionWorld of Object.values(_.extensionWorlds)) {
// [ts] extensionWorld[disposeSymbol]();
// [ts] }
// [ts] super[disposeSymbol]();
// [ts] }
// [ts] exposeFunction: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new UnsupportedOperation();)
// [ts] }
// [ts] frameElement: async () => {
// [ts] const parent = _.parentFrame();
// [ts] if (!parent) {
// [ts] return null;
// [ts] }
// [ts] const { backendNodeId } = await parent.client.send("DOM.getFrameOwner", {
// [ts] frameId: _._id,
// [ts] });
// [ts] return (await parent
// [ts] .mainRealm()
// [ts] .adoptBackendNode(backendNodeId));
// [ts] }
// [ts] /**
// [ts] * @public
// [ts] */
// [ts] extensionRealms: () => {
// [ts] return Object.values(_.extensionWorlds);
// [ts] }
// [ts] };
// [ts] })();
/**
 * @internal
 */
fn referrerPolicyToProtocol(referrerPolicy: string): Protocol.Page.ReferrerPolicy {
    // See
    // https://chromedevtools.github.io/devtools-protocol/tot/Page/#type-ReferrerPolicy
    // We need to convert from Web-facing phase to CDP's camelCase.
    return referrerPolicy.replaceAll("-.", match_val => {
        return match_val[1].toUpperCase();
    });
}

export { CdpFrame, referrerPolicyToProtocol };
