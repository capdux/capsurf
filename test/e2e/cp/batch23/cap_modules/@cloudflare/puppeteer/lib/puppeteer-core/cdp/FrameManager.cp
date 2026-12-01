// Migrated from TypeScript (lib/puppeteer-core/cdp/FrameManager.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { FrameEvent } from "../api/Frame.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { UTILITY_WORLD_NAME, PuppeteerURL } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { DisposableStack, disposeSymbol } from "../util/disposable.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { CdpIssue } from "./CdpIssue.cp";
import { CdpPreloadScript } from "./CdpPreloadScript.cp";
import { isTargetClosedError } from "./Connection.cp";
import { CdpDeviceRequestPromptManager } from "./DeviceRequestPrompt.cp";
import { ExecutionContext } from "./ExecutionContext.cp";
import { CdpFrame } from "./Frame.cp";
import { FrameManagerEvent } from "./FrameManagerEvents.cp";
import { FrameTree } from "./FrameTree.cp";
import { IsolatedWorld } from "./IsolatedWorld.cp";
import { MAIN_WORLD, PUPPETEER_WORLD } from "./IsolatedWorlds.cp";
import { NetworkManager } from "./NetworkManager.cp";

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
const CHROME_EXTENSION_PREFIX = "chrome-extension://";
/**
 * A frame manager manages the frames for a given {@link Page | page}.
 *
 * @internal
 */
class FrameManager extends EventEmitter {

    _priv_page: string = "";
    _priv_networkManager: string = "";
    _priv_timeoutSettings: string = "";
    _priv_isolatedWorlds: string = Set.init();
    _priv_client: string = "";
    _priv_scriptsToEvaluateOnNewDocument: string = Map.init();
    _priv_bindings: string = Set.init();
    _frameTree: string = FrameTree.init();
    /**
     * Set of frame IDs stored to indicate if a frame has received a
     * frameNavigated event so that frame tree responses could be ignored as the
     * frameNavigated event usually contains the latest information.
     */
    _priv_frameNavigatedReceived: string = Set.init();
    _priv_deviceRequestPromptManagerMap: string = WeakMap.init();
    _priv_frameTreeHandled: string = "";
    _priv_logger: string = "";
    pub fn get_timeoutSettings(): JsVal {
        return _._priv_timeoutSettings;
    }
    pub fn get_networkManager(): JsVal {
        return _._priv_networkManager;
    }
    pub fn get_client(): JsVal {
        return _._priv_client;
    }
    pub static fn init(client: JsVal, page: JsVal, timeoutSettings: JsVal, logger: JsVal): FrameManager {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: FrameManager = FrameManager{};
        // [cap-migrate] super(undefined, logger);
        // [ts] self_val._priv_client = client;
        // [ts] self_val._priv_page = page;
        // [ts] self_val._priv_networkManager = NetworkManager.init(this, page.browser().isNetworkEnabled(), logger);
        // [ts] self_val._priv_timeoutSettings = timeoutSettings;
        // [ts] self_val._priv_logger = logger;
        // [ts] self_val.setupEventListeners(self_val._priv_client);
        // [ts] client.once(CDPSessionEvent.Disconnected, () => {
        // [ts] void self_val._priv_onClientDisconnect(client).catch(error => {
        // [ts] self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] });
        // [ts] return self_val;
    }
    /**
     * Called when the frame's client is disconnected. We don't know if the
     * disconnect means that the frame is removed or if it will be replaced by a
     * new frame. Therefore, we wait for a swap event.
     */
    async fn _priv_onClientDisconnect(client: auto) {
        const env_1 = { stack: [], error: void 0, hasError: false };
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            const mainFrame = _._frameTree.getMainFrame();
            if (!mainFrame) {
                return;
            }
            // If the disconnected client is not the current one, it means a swap
            // has already happened.
            if (_._priv_client != client) {
                return;
            }
            if (!_._priv_page.browser().connected || _._priv_page.isClosed()) {
                // If the browser is not connected or the page is closed, we know
                // that activation will not happen.
                _._priv_removeFramesRecursively(mainFrame);
                return;
            }
            for (const child of mainFrame.childFrames()) {
                _._priv_removeFramesRecursively(child);
            }
            const swapped = Deferred.create();
            const subscriptions = __addDisposableResource(env_1, DisposableStack.init(), false);
            const frameEmitter = subscriptions.use(EventEmitter.init(mainFrame));
            const pageEmitter = subscriptions.use(EventEmitter.init(_._priv_page));
            frameEmitter.once(FrameEvent.FrameSwappedByActivation, () => {
                swapped.resolve();
            });
            pageEmitter.once("close" /* PageEvent.Close */, () => {
                swapped.reject(Error.init("Page closed"));
            });
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                await swapped.valueOrThrow();
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch {)
                _._priv_removeFramesRecursively(mainFrame);
            }
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
            env_1.error = e_1;
            env_1.hasError = true;
        }
        { // TODO(cap-migrate): replace finally with CP defer
            __disposeResources(env_1);
        }
    }
    /**
     * When the main frame is replaced by another main frame,
     * we maintain the main frame object identity while updating
     * its frame tree and ID.
     */
    pub async fn swapFrameTree(*_, client: JsVal) {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_client = client;
        // [ts] const frame = _._frameTree.getMainFrame();
        // [ts] if (frame) {
        // [ts] _._priv_frameNavigatedReceived.add(_._priv_client.target()._targetId);
        // [ts] _._frameTree.removeFrame(frame);
        // [ts] frame.updateId(_._priv_client.target()._targetId);
        // [ts] _._frameTree.addFrame(frame);
        // [ts] frame.updateClient(client);
        // [ts] }
        // [ts] _.setupEventListeners(client);
        // [ts] client.once(CDPSessionEvent.Disconnected, () => {
        // [ts] void _._priv_onClientDisconnect(client).catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] });
        // [ts] await _.initialize(client, frame);
        // [ts] await _._priv_networkManager.addClient(client);
        // [ts] if (frame) {
        // [ts] frame.emit(FrameEvent.FrameSwappedByActivation, null);
        // [ts] }
    }
    pub async fn registerSpeculativeSession(client: JsVal) {
        await _._priv_networkManager.addClient(client);
    }
    pub fn setupEventListeners(*_, session: JsVal) {
        session.on("Page.frameAttached", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onFrameAttached(session, event.frameId, event.parentFrameId);
        });
        session.on("Page.frameNavigated", async (event) => {
            _._priv_frameNavigatedReceived.add(event.frame.id);
            await _._priv_frameTreeHandled?.valueOrThrow();
            void _._priv_onFrameNavigated(event.frame, event.type);
        });
        session.on("Page.navigatedWithinDocument", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onFrameNavigatedWithinDocument(event.frameId, event.url);
        });
        session.on("Page.frameDetached", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onFrameDetached(event.frameId, event.reason);
        });
        session.on("Page.frameStartedLoading", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onFrameStartedLoading(event.frameId);
        });
        session.on("Page.frameStoppedLoading", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onFrameStoppedLoading(event.frameId);
        });
        session.on("Runtime.executionContextCreated", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onExecutionContextCreated(event.context, session);
        });
        session.on("Page.lifecycleEvent", async (event) => {
            await _._priv_frameTreeHandled?.valueOrThrow();
            _._priv_onLifecycleEvent(event);
        });
        session.on("Audits.issueAdded", event => {
            _._priv_page.emit("issue" /* PageEvent.Issue */, CdpIssue.init(event.issue));
        });
    }
    pub async fn initialize(*_, client: JsVal, frame: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] _._priv_frameTreeHandled?.resolve();
        // [ts] _._priv_frameTreeHandled = Deferred.create();
        // We need to schedule all these commands while the target is paused,
        // therefore, it needs to happen synchronously. At the same time we
        // should not start processing execution context and frame events before
        // we received the initial information about the frame tree.
        // [ts] await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] _._priv_networkManager.addClient(client),
        // [ts] client.send("Page.enable"),
        // [ts] client.send("Page.getFrameTree").then((_p) => {
        // [ts] _._priv_handleFrameTree(client, frameTree);
        // [ts] _._priv_frameTreeHandled?.resolve();
        // [ts] }),
        // [ts] client.send("Page.setLifecycleEventsEnabled", { enabled: true }),
        // [ts] client.send("Runtime.enable").then(() => {
        // [ts] return _._priv_createIsolatedWorld(client, UTILITY_WORLD_NAME);
        // [ts] }),
        // [ts] ...(frame ? Array.from(_._priv_scriptsToEvaluateOnNewDocument.values()) => {
        // [ts] return frame?.addPreloadScript(script);
        // [ts] }),
        // [ts] ...(frame ? Array.from(_._priv_bindings.values()) => {
        // [ts] return frame?.addExposedFunctionBinding(binding);
        // [ts] }),
        // [ts] _._priv_page.browser().isIssuesEnabled() && client.send("Audits.enable"),
        // [ts] ]);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] _._priv_frameTreeHandled?.resolve();
        // The target might have been closed before the initialization finished.
        // [ts] if (isErrorLike(error) && isTargetClosedError(error)) {
        // [ts] return;
        // [ts] }
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
        // [ts] }
    }
    pub fn page(): JsVal {
        return _._priv_page;
    }
    pub fn mainFrame(): JsVal {
        const mainFrame = _._frameTree.getMainFrame();
        assert(mainFrame, "Requesting main frame too early!");
        return mainFrame;
    }
    pub fn frames(): JsVal {
        return Array.from(_._frameTree.frames());
    }
    pub fn frame(frameId: JsVal): bool {
        return _._frameTree.getById(frameId) || null;
    }
    async fn _priv_forEachFrame(action: auto) {
        await joinAll(_.frames().map(async (frame) => { // migrated: Promise.all -> joinAll
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                await action(frame);
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
                // Only an out-of-process frame has a session of its own to lose.
                if (frame._client() == _._priv_client ||
                    !isErrorLike(error) ||
                    !isTargetClosedError(error)) {
                    return; // TODO(cap-migrate): throw -> error return (throw error;)
                }
            }
        }));
    }
    pub async fn addExposedFunctionBinding(*_, binding: JsVal): JsVal {
        _._priv_bindings.add(binding);
        await _._priv_forEachFrame(frame => {
            return frame.addExposedFunctionBinding(binding);
        });
    }
    pub async fn removeExposedFunctionBinding(*_, binding: JsVal): JsVal {
        _._priv_bindings.delete(binding);
        await _._priv_forEachFrame(frame => {
            return frame.removeExposedFunctionBinding(binding);
        });
    }
    pub async fn evaluateOnNewDocument(*_, source: JsVal): JsVal {
        const { identifier } = await _.mainFrame()
            ._client()
            .send("Page.addScriptToEvaluateOnNewDocument", {
            source,
        });
        const preloadScript = CdpPreloadScript.init(_.mainFrame(), identifier, source);
        _._priv_scriptsToEvaluateOnNewDocument.set(identifier, preloadScript);
        await _._priv_forEachFrame(frame => {
            return frame.addPreloadScript(preloadScript);
        });
        return { identifier };
    }
    pub async fn removeScriptToEvaluateOnNewDocument(*_, identifier: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const preloadScript = _._priv_scriptsToEvaluateOnNewDocument.get(identifier);
        // [ts] if (!preloadScript) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Script to evaluate on new document with id ${identifier} not found`);)
        // [ts] }
        // [ts] _._priv_scriptsToEvaluateOnNewDocument.delete(identifier);
        // [ts] await joinAll(_.frames().map(frame => { // migrated: Promise.all -> joinAll
        // [ts] const identifier = preloadScript.getIdForFrame(frame);
        // [ts] if (!identifier) {
        // [ts] return;
        // [ts] }
        // [ts] return frame
        // [ts] ._client()
        // [ts] .send("Page.removeScriptToEvaluateOnNewDocument", {
        // [ts] identifier,
        // [ts] })
        // [ts] .catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] }));
    }
    pub fn onAttachedToTarget(*_, target: JsVal) {
        // TODO(cap-migrate): refine TS body
        // [ts] if (target._getTargetInfo().type != "iframe") {
        // [ts] return;
        // [ts] }
        // [ts] const frame = _.frame(target._getTargetInfo().targetId);
        // [ts] if (frame) {
        // [ts] frame.updateClient(target._session());
        // [ts] }
        // [ts] _.setupEventListeners(target._session());
        // [ts] void _.initialize(target._session(), frame).catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
    }
    pub fn _deviceRequestPromptManager(*_, client: JsVal): JsVal {
        let manager = _._priv_deviceRequestPromptManagerMap.get(client);
        if (manager == null) {
            manager = CdpDeviceRequestPromptManager.init(client, _._priv_timeoutSettings);
            _._priv_deviceRequestPromptManagerMap.set(client, manager);
        }
        return manager;
    }
    fn _priv_onLifecycleEvent(event: auto) {
        const frame = _.frame(event.frameId);
        if (!frame) {
            return;
        }
        frame._onLifecycleEvent(event.loaderId, event.name);
        _.emit(FrameManagerEvent.LifecycleEvent, frame);
        frame.emit(FrameEvent.LifecycleEvent, null);
    }
    fn _priv_onFrameStartedLoading(frameId: auto) {
        const frame = _.frame(frameId);
        if (!frame) {
            return;
        }
        frame._onLoadingStarted();
    }
    fn _priv_onFrameStoppedLoading(frameId: auto) {
        const frame = _.frame(frameId);
        if (!frame) {
            return;
        }
        frame._onLoadingStopped();
        _.emit(FrameManagerEvent.LifecycleEvent, frame);
        frame.emit(FrameEvent.LifecycleEvent, null);
    }
    fn _priv_handleFrameTree(*_, session: auto, frameTree: auto) {
        if (frameTree.frame.parentId) {
            _._priv_onFrameAttached(session, frameTree.frame.id, frameTree.frame.parentId);
        }
        if (!_._priv_frameNavigatedReceived.has(frameTree.frame.id)) {
            void _._priv_onFrameNavigated(frameTree.frame, "Navigation");
        }
        else {
            _._priv_frameNavigatedReceived.delete(frameTree.frame.id);
        }
        if (!frameTree.childFrames) {
            return;
        }
        for (const child of frameTree.childFrames) {
            _._priv_handleFrameTree(session, child);
        }
    }
    fn _priv_onFrameAttached(session: auto, frameId: auto, parentFrameId: auto) {
        let frame = _.frame(frameId);
        if (frame) {
            const parentFrame = _.frame(parentFrameId);
            if (session && parentFrame && frame.client != parentFrame?.client) {
                // If an OOP iframes becomes a normal iframe
                // again it is first attached to the parent frame before the
                // target is removed.
                frame.updateClient(session);
            }
            return;
        }
        frame = CdpFrame.init(this, frameId, parentFrameId, session, _._priv_logger);
        _._frameTree.addFrame(frame);
        _.emit(FrameManagerEvent.FrameAttached, frame);
    }
    async fn _priv_onFrameNavigated(framePayload: auto, navigationType: auto) {
        const frameId = framePayload.id;
        const isMainFrame = !framePayload.parentId;
        let frame = _._frameTree.getById(frameId);
        // Detach all child frames first.
        if (frame) {
            for (const child of frame.childFrames()) {
                _._priv_removeFramesRecursively(child);
            }
        }
        // Update or create main frame.
        if (isMainFrame) {
            if (frame) {
                // Update frame id to retain frame identity on cross-process navigation.
                _._frameTree.removeFrame(frame);
                frame._id = frameId;
            }
            else {
                // Initial main frame navigation.
                frame = CdpFrame.init(this, frameId, null, _._priv_client, _._priv_logger);
            }
            _._frameTree.addFrame(frame);
        }
        frame = await _._frameTree.waitForFrame(frameId);
        frame._navigated(framePayload);
        _.emit(FrameManagerEvent.FrameNavigated, frame);
        frame.emit(FrameEvent.FrameNavigated, navigationType);
    }
    async fn _priv_createIsolatedWorld(*_, session: auto, name: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const key = `${session.id()}:${name}`;
        // [ts] if (_._priv_isolatedWorlds.has(key)) {
        // [ts] return;
        // [ts] }
        // [ts] await session.send("Page.addScriptToEvaluateOnNewDocument", {
        // [ts] source: `//# sourceURL=${PuppeteerURL.INTERNAL_URL}`,
        // [ts] worldName: name,
        // [ts] });
        // [ts] await joinAll(_.frames() // migrated: Promise.all -> joinAll
        // [ts] .filter(frame => {
        // [ts] return frame.client == session;
        // [ts] })
        // [ts] .map(frame => {
        // Frames might be removed before we send this, so we don't want to
        // throw an error.
        // [ts] return session
        // [ts] .send("Page.createIsolatedWorld", {
        // [ts] frameId: frame._id,
        // [ts] worldName: name,
        // [ts] grantUniveralAccess: true,
        // [ts] })
        // [ts] .catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] }));
        // [ts] _._priv_isolatedWorlds.add(key);
    }
    fn _priv_onFrameNavigatedWithinDocument(frameId: auto, url: auto) {
        const frame = _.frame(frameId);
        if (!frame) {
            return;
        }
        frame._navigatedWithinDocument(url);
        _.emit(FrameManagerEvent.FrameNavigatedWithinDocument, frame);
        frame.emit(FrameEvent.FrameNavigatedWithinDocument, null);
        _.emit(FrameManagerEvent.FrameNavigated, frame);
        frame.emit(FrameEvent.FrameNavigated, "Navigation");
    }
    fn _priv_onFrameDetached(frameId: auto, reason: auto) {
        const frame = _.frame(frameId);
        if (!frame) {
            return;
        }
        switch (reason) {
                // Only remove the frame if the reason for the detached event is
                // an actual removement of the frame.
                // For frames that become OOP iframes, the reason would be 'swap'.
                "remove" => {
                _._priv_removeFramesRecursively(frame);
                // break;
            },
                "swap" => {
                _.emit(FrameManagerEvent.FrameSwapped, frame);
                frame.emit(FrameEvent.FrameSwapped, null);
                // break;
            }
        }
    }
    fn _priv_isExtensionOrigin(origin: auto) {
        return origin.startsWith(CHROME_EXTENSION_PREFIX);
    }
    fn _priv_extractExtensionId(origin: auto) {
        if (!origin || !_._priv_isExtensionOrigin(origin)) {
            return null;
        }
        const pathPart = origin.substring(CHROME_EXTENSION_PREFIX.length);
        const slashIndex = pathPart.indexOf("/");
        // if there's no / it means that pathPart is now the extensionId, otherwise
        // we take everything until the first /
        return if (slashIndex == -1) pathPart else pathPart.substring(0, slashIndex);
    }
    fn _priv_onExecutionContextCreated(contextPayload: auto, session: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const auxData = contextPayload.auxData;
        // [ts] const origin = contextPayload.origin;
        // [ts] const frameId = auxData && auxData.frameId;
        // [ts] const frame = if (@typeName(frameId) == "string") _.frame(frameId) else null;
        // [ts] let world;
        // [ts] if (frame) {
        // Only care about execution contexts created for the current session.
        // [ts] if (frame.client != session) {
        // [ts] return;
        // [ts] }
        // [ts] if (contextPayload.auxData && contextPayload.auxData["isDefault"]) {
        // [ts] world = frame.worlds[MAIN_WORLD];
        // [ts] }
        // [ts] else if (contextPayload.name == UTILITY_WORLD_NAME) {
        // In case of multiple sessions to the same target, there's a race between
        // connections so we might end up creating multiple isolated worlds.
        // We can use either.
        // [ts] world = frame.worlds[PUPPETEER_WORLD];
        // [ts] }
        // [ts] else if (_._priv_isExtensionOrigin(origin)) {
        // [ts] const extId = _._priv_extractExtensionId(origin);
        // [ts] if (!extId) {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.("Error while parsing extension id");
        // [ts] return;
        // [ts] }
        // [ts] if (frame.extensionWorlds[extId]) {
        // [ts] world = frame.extensionWorlds[extId];
        // [ts] }
        // [ts] else {
        // [ts] world = IsolatedWorld.init(frame, _.timeoutSettings, extId, _._priv_logger);
        // [ts] frame.extensionWorlds[extId] = world;
        // [ts] frame.registerWorldListeners(world);
        // [ts] world.origin = origin;
        // [ts] world.setWorldId(extId);
        // [ts] }
        // [ts] }
        // [ts] }
        // If there is no world, the context is not meant to be handled by us.
        // [ts] if (!world) {
        // [ts] return;
        // [ts] }
        // [ts] const context = ExecutionContext.init(frame?.client || _._priv_client, contextPayload, world, _._priv_logger);
        // [ts] world.setContext(context);
    }
    fn _priv_removeFramesRecursively(frame: auto) {
        for (const child of frame.childFrames()) {
            _._priv_removeFramesRecursively(child);
        }
        _._frameTree.removeFrame(frame);
        _.emit(FrameManagerEvent.FrameDetached, frame);
        frame.emit(FrameEvent.FrameDetached, frame);
        // Needs to be last to ensure events
        // sent before handlers are cleared.
        frame[disposeSymbol]();
    }
}

export { FrameManager };
