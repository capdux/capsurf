// Migrated from TypeScript (lib/puppeteer-core/cdp/Page.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { firstValueFrom, from, raceWith } from "../third_party/rxjs/rxjs.cp";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { Page } from "../api/Page.cp";
import { WebWorkerEvent, WebWorker } from "../api/WebWorker.cp";
import { ConsoleMessage } from "../common/ConsoleMessage.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { TargetCloseError } from "../common/Errors.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { FileChooser } from "../common/FileChooser.cp";
import { NetworkManagerEvent } from "../common/NetworkManagerEvents.cp";
import { validateDialogType, evaluationString, parsePDFOptions, timeout, getReadableFromProtocolStream, getReadableAsTypedArray } from "../common/util.cp";
import { environment } from "../environment.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { AsyncDisposableStack } from "../util/disposable.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { Binding } from "./Binding.cp";
import { CdpBluetoothEmulation } from "./BluetoothEmulation.cp";
import { CdpCDPSession } from "./CdpSession.cp";
import { isTargetClosedError } from "./Connection.cp";
import { Coverage } from "./Coverage.cp";
import { CdpDialog } from "./Dialog.cp";
import { EmulationManager } from "./EmulationManager.cp";
import { FrameManager } from "./FrameManager.cp";
import { FrameManagerEvent } from "./FrameManagerEvents.cp";
import { CdpKeyboard, CdpMouse, CdpTouchscreen } from "./Input.cp";
import { MAIN_WORLD } from "./IsolatedWorlds.cp";
import { releaseObject } from "./JSHandle.cp";
import { CdpScreenRecording } from "./ScreenRecording.cp";
import { Tracing } from "./Tracing.cp";
import { convertConsoleMessageLevel, pageBindingInitString, createClientError, createConsoleMessage } from "./utils.cp";
import { WebMCP } from "./WebMCP.cp";
import { CdpWebWorker } from "./WebWorker.cp";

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
fn convertSameSiteFromPuppeteerToCdp(sameSite: CookieSameSite?): Protocol.Network.CookieSameSite? {
    switch (sameSite) {
            "Strict", "Lax", "None" => {
            return sameSite;
        },
        else => {
            return null;
        }
    }
}
/**
 * @internal
 */
class CdpPage extends Page {

    pub static async fn _create(client: JsVal, target: JsVal, defaultViewport: JsVal, logger: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const page = CdpPage.init(client, target, logger);
        // [ts] await page._priv_initialize();
        // [ts] if (defaultViewport) {
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] await page.setViewport(defaultViewport);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] if (isErrorLike(err) && isTargetClosedError(err)) {
        // [ts] page.logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] }
        // [ts] else {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw err;)
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] return page;
    }
    _priv_closed: string = false;
    _priv_targetManager: string = "";
    _priv_cdpBluetoothEmulation: string = "";
    _priv_primaryTargetClient: string = "";
    _priv_primaryTarget: string = "";
    _priv_tabTargetClient: string = "";
    _priv_tabTarget: string = "";
    _priv_keyboard: string = "";
    _priv_mouse: string = "";
    _priv_touchscreen: string = "";
    _priv_frameManager: string = "";
    _priv_emulationManager: string = "";
    _priv_tracing: string = "";
    _priv_webmcp: string = "";
    _priv_bindings: string = Map.init();
    _priv_exposedFunctions: string = Map.init();
    _priv_coverage: string = "";
    _priv_viewport: string = "";
    _priv_workers: string = Map.init();
    _priv_fileChooserDeferreds: string = Set.init();
    _priv_sessionCloseDeferred: string = Deferred.create();
    _priv_serviceWorkerBypassed: string = false;
    _priv_userDragInterceptionEnabled: string = false;
    pub static fn init(client: JsVal, target: JsVal, logger: JsVal): CdpPage {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: CdpPage = CdpPage{};
        // [cap-migrate] super(logger);
        // [ts] self_val._priv_primaryTargetClient = client;
        // [ts] self_val._priv_tabTargetClient = client.parentSession();
        // [ts] assert(self_val._priv_tabTargetClient, "Tab target session is not defined.");
        // [ts] self_val._priv_tabTarget = self_val._priv_tabTargetClient.target();
        // [ts] assert(self_val._priv_tabTarget, "Tab target is not defined.");
        // [ts] self_val._tabId = self_val._priv_tabTarget._getTargetInfo().targetId;
        // [ts] self_val._priv_primaryTarget = target;
        // [ts] self_val._priv_targetManager = target._targetManager();
        // [ts] self_val._priv_keyboard = CdpKeyboard.init(client);
        // [ts] self_val._priv_mouse = CdpMouse.init(client, self_val._priv_keyboard);
        // [ts] self_val._priv_touchscreen = CdpTouchscreen.init(client, self_val._priv_keyboard);
        // [ts] self_val._priv_frameManager = FrameManager.init(client, this, self_val._timeoutSettings, logger);
        // [ts] self_val._priv_emulationManager = EmulationManager.init(client, self_val.logger);
        // [ts] self_val._priv_tracing = Tracing.init(client, self_val.logger);
        // [ts] self_val._priv_webmcp = WebMCP.init(client, self_val._priv_frameManager, logger);
        // [ts] self_val._priv_coverage = Coverage.init(client);
        // [ts] self_val._priv_viewport = null;
        // Use browser context's connection, as current Bluetooth emulation in Chromium is
        // implemented on the browser context level, and not tight to the specific tab.
        // [ts] self_val._priv_cdpBluetoothEmulation = CdpBluetoothEmulation.init(self_val._priv_primaryTargetClient.connection());
        // [ts] const frameManagerEmitter = EventEmitter.init(self_val._priv_frameManager);
        // [ts] frameManagerEmitter.on(FrameManagerEvent.FrameAttached, frame => {
        // [ts] self_val.emit("frameattached" /* PageEvent.FrameAttached */, frame);
        // [ts] });
        // [ts] frameManagerEmitter.on(FrameManagerEvent.FrameDetached, frame => {
        // [ts] self_val.emit("framedetached" /* PageEvent.FrameDetached */, frame);
        // [ts] });
        // [ts] frameManagerEmitter.on(FrameManagerEvent.FrameNavigated, frame => {
        // [ts] self_val.emit("framenavigated" /* PageEvent.FrameNavigated */, frame);
        // [ts] });
        // [ts] frameManagerEmitter.on(FrameManagerEvent.ConsoleApiCalled, (_p) => {
        // [ts] self_val._priv_onConsoleAPI(world, event);
        // [ts] });
        // [ts] frameManagerEmitter.on(FrameManagerEvent.BindingCalled, (_p) => {
        // [ts] void self_val._priv_onBindingCalled(world, event);
        // [ts] });
        // [ts] const networkManagerEmitter = EventEmitter.init(self_val._priv_frameManager.networkManager);
        // [ts] networkManagerEmitter.on(NetworkManagerEvent.Request, request => {
        // [ts] self_val.emit("request" /* PageEvent.Request */, request);
        // [ts] });
        // [ts] networkManagerEmitter.on(NetworkManagerEvent.RequestServedFromCache, request => {
        // [ts] self_val.emit("requestservedfromcache" /* PageEvent.RequestServedFromCache */, request);
        // [ts] });
        // [ts] networkManagerEmitter.on(NetworkManagerEvent.Response, response => {
        // [ts] self_val.emit("response" /* PageEvent.Response */, response);
        // [ts] });
        // [ts] networkManagerEmitter.on(NetworkManagerEvent.RequestFailed, request => {
        // [ts] self_val.emit("requestfailed" /* PageEvent.RequestFailed */, request);
        // [ts] });
        // [ts] networkManagerEmitter.on(NetworkManagerEvent.RequestFinished, request => {
        // [ts] self_val.emit("requestfinished" /* PageEvent.RequestFinished */, request);
        // [ts] });
        // [ts] self_val._priv_tabTargetClient.on(CDPSessionEvent.Swapped, self_val._priv_onActivation.bind(this));
        // [ts] self_val._priv_tabTargetClient.on(CDPSessionEvent.Ready, self_val._priv_onSecondaryTarget.bind(this));
        // [ts] self_val._priv_targetManager.on("targetGone" /* TargetManagerEvent.TargetGone */, self_val._priv_onDetachedFromTarget);
        // [ts] void self_val._priv_tabTarget._isClosedDeferred
        // [ts] .valueOrThrow()
        // [ts] .then(() => {
        // [ts] self_val._priv_targetManager.off("targetGone" /* TargetManagerEvent.TargetGone */, self_val._priv_onDetachedFromTarget);
        // [ts] self_val.emit("close" /* PageEvent.Close */, null);
        // [ts] self_val._priv_closed = true;
        // [ts] })
        // [ts] .catch(error => {
        // [ts] self_val.logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] self_val._priv_setupPrimaryTargetListeners();
        // [ts] self_val._priv_attachExistingTargets();
        // [ts] return self_val;
    }
    fn _priv_attachExistingTargets() {
        // TODO(cap-migrate): refine TS body
        // [ts] const queue = [];
        // [ts] for (const childTarget of _._priv_targetManager.getChildTargets(_._priv_primaryTarget)) {
        // [ts] queue.push(childTarget);
        // [ts] }
        // [ts] let idx = 0;
        // [ts] while (idx < queue.length) {
        // [ts] const next = queue[idx];
        // [ts] idx++;
        // [ts] const session = next._session();
        // [ts] if (session) {
        // [ts] _._priv_onAttachedToTarget(session);
        // [ts] }
        // [ts] for (const childTarget of _._priv_targetManager.getChildTargets(next)) {
        // [ts] queue.push(childTarget);
        // [ts] }
        // [ts] }
    }
    async fn _priv_onActivation(*_, newSession: auto) {
        // TODO: Remove assert once we have separate Event type for CdpCDPSession.
        assert(newSession == CdpCDPSession, "CDPSession is not instance of CdpCDPSession");
        _._priv_primaryTargetClient = newSession;
        _._priv_primaryTarget = newSession.target();
        assert(_._priv_primaryTarget, "Missing target on swap");
        _._priv_keyboard.updateClient(newSession);
        _._priv_mouse.updateClient(newSession);
        _._priv_touchscreen.updateClient(newSession);
        _._priv_emulationManager.updateClient(newSession);
        _._priv_tracing.updateClient(newSession);
        _._priv_webmcp.updateClient(newSession);
        _._priv_coverage.updateClient(newSession);
        await _._priv_frameManager.swapFrameTree(newSession);
        _._priv_setupPrimaryTargetListeners();
    }
    async fn _priv_onSecondaryTarget(session: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(session == CdpCDPSession);
        // [ts] if (session.target()._subtype() != "prerender") {
        // [ts] return;
        // [ts] }
        // [ts] void _._priv_frameManager.registerSpeculativeSession(session).catch(error => {
        // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] void _._priv_emulationManager
        // [ts] .registerSpeculativeSession(session)
        // [ts] .catch(error => {
        // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
    }
    /**
     * Sets up listeners for the primary target. The primary target can change
     * during a navigation to a prerended page.
     */
    fn _priv_setupPrimaryTargetListeners() {
        // TODO(cap-migrate): refine TS body
        // [ts] const clientEmitter = EventEmitter.init(_._priv_primaryTargetClient);
        // [ts] clientEmitter.on(CDPSessionEvent.Ready, _._priv_onAttachedToTarget);
        // [ts] clientEmitter.on(CDPSessionEvent.Disconnected, () => {
        // [ts] _._priv_sessionCloseDeferred.reject(TargetCloseError.init("Target closed"));
        // [ts] });
        // [ts] clientEmitter.on("Page.domContentEventFired", () => {
        // [ts] _.emit("domcontentloaded" /* PageEvent.DOMContentLoaded */, null);
        // [ts] });
        // [ts] clientEmitter.on("Page.loadEventFired", () => {
        // [ts] _.emit("load" /* PageEvent.Load */, null);
        // [ts] });
        // [ts] clientEmitter.on("Page.javascriptDialogOpening", _._priv_onDialog.bind(this));
        // [ts] clientEmitter.on("Runtime.exceptionThrown", _._priv_handleException.bind(this));
        // [ts] clientEmitter.on("Inspector.targetCrashed", _._priv_onTargetCrashed.bind(this));
        // [ts] clientEmitter.on("Performance.metrics", _._priv_emitMetrics.bind(this));
        // [ts] clientEmitter.on("Log.entryAdded", _._priv_onLogEntryAdded.bind(this));
        // [ts] clientEmitter.on("Page.fileChooserOpened", _._priv_onFileChooser.bind(this));
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onDetachedFromTarget: string = (target) => {;
    // [ts] const sessionId = target._session()?.id();
    // [ts] const worker = _._priv_workers.get(sessionId);
    // [ts] if (!worker) {
    // [ts] return;
    // [ts] }
    // [ts] _._priv_workers.delete(sessionId);
    // [ts] _.emit("workerdestroyed" /* PageEvent.WorkerDestroyed */, worker);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onAttachedToTarget: string = (session) => {;
    // [ts] assert(session == CdpCDPSession);
    // [ts] _._priv_frameManager.onAttachedToTarget(session.target());
    // [ts] if (session.target()._getTargetInfo().type == "worker") {
    // [ts] const worker = CdpWebWorker.init(session, session.target().url(), session.target()._targetId, session.target().type(), _._priv_handleException.bind(this), _._priv_frameManager.networkManager, _.logger);
    // [ts] _._priv_workers.set(session.id(), worker);
    // [ts] worker.internalEmitter.on(WebWorkerEvent.Console, message => {
    // [ts] const noListenersForConsoleOnPage = _.listenerCount("console" /* PageEvent.Console */) == 0;
    // [ts] const noListenersForConsoleOnWorker = worker.listenerCount(WebWorkerEvent.Console) == 0;
    // [ts] if (noListenersForConsoleOnPage && noListenersForConsoleOnWorker) {
    // eslint-disable-next-line max-len -- The comment is long.
    // eslint-disable-next-line @puppeteer/use-using -- These are not owned by this function.
    // [ts] for (const arg of message.args()) {
    // [ts] void arg.dispose().catch(error => {
    // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // [ts] }
    // [ts] return;
    // [ts] }
    // [ts] if (!noListenersForConsoleOnPage) {
    // [ts] _.emit("console" /* PageEvent.Console */, message);
    // [ts] }
    // [ts] });
    // [ts] _.emit("workercreated" /* PageEvent.WorkerCreated */, worker);
    // [ts] }
    // [ts] session.on(CDPSessionEvent.Ready, _._priv_onAttachedToTarget);
    // [ts] };
    async fn _priv_initialize() {
        // TODO(cap-migrate): refine TS body
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] _._priv_frameManager.initialize(_._priv_primaryTargetClient),
        // [ts] _._priv_primaryTargetClient.send("Performance.enable"),
        // [ts] _._priv_primaryTargetClient.send("Log.enable"),
        // [ts] _._priv_webmcp.initialize(),
        // [ts] ]);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] if (isErrorLike(err) && isTargetClosedError(err)) {
        // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] }
        // [ts] else {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw err;)
        // [ts] }
        // [ts] }
    }
    pub async fn resize(params: JsVal) {
        const windowId = await _.windowId();
        await _._priv_primaryTargetClient.send("Browser.setContentsSize", {
            windowId: Number(windowId),
            width: params.contentWidth,
            height: params.contentHeight,
        });
    }
    pub async fn windowId(): JsVal {
        const { windowId } = await _._priv_primaryTargetClient.send("Browser.getWindowForTarget");
        return windowId.toString();
    }
    async fn _priv_onFileChooser(*_, event: auto) {
        const env_1 = { stack: [], error: void 0, hasError: false };
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            if (!_._priv_fileChooserDeferreds.size) {
                return;
            }
            const frame = _._priv_frameManager.frame(event.frameId);
            assert(frame, "This should never happen.");
            // This is guaranteed to be an HTMLInputElement handle by the event.
            const handle = __addDisposableResource(env_1, (await frame.worlds[MAIN_WORLD].adoptBackendNode(event.backendNodeId)), false);
            const fileChooser = FileChooser.init(handle.move(), event.mode != "selectSingle");
            for (const promise of _._priv_fileChooserDeferreds) {
                promise.resolve(fileChooser);
            }
            _._priv_fileChooserDeferreds.clear();
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
            env_1.error = e_1;
            env_1.hasError = true;
        }
        { // TODO(cap-migrate): replace finally with CP defer
            __disposeResources(env_1);
        }
    }
    pub fn _client(): JsVal {
        return _._priv_primaryTargetClient;
    }
    pub fn _isUrlAllowed(url: JsVal): JsVal {
        return _._priv_targetManager.isUrlAllowed(url);
    }
    pub fn isServiceWorkerBypassed(): JsVal {
        return _._priv_serviceWorkerBypassed;
    }
    pub fn isDragInterceptionEnabled(): JsVal {
        return _._priv_userDragInterceptionEnabled;
    }
    pub fn isJavaScriptEnabled(): JsVal {
        return _._priv_emulationManager.javascriptEnabled;
    }
    pub async fn openDevTools(): JsVal {
        const pageTargetId = _.target()._targetId;
        const browser = _.browser();
        const devtoolsTargetId = await browser._hasDevToolsTarget(_.target()._targetId);
        if (devtoolsTargetId) {
            return await browser._getDevToolsTargetPage(devtoolsTargetId);
        }
        const devtoolsPage = await browser._createDevToolsPage(pageTargetId);
        return devtoolsPage;
    }
    pub async fn hasDevTools(): JsVal {
        const browser = _.browser();
        const targetId = await browser._hasDevToolsTarget(_.target()._targetId);
        return Boolean(targetId);
    }
    pub async fn waitForFileChooser(*_, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const needsEnable = _._priv_fileChooserDeferreds.size == 0;
        // [ts] const { timeout = _._timeoutSettings.timeout() } = options;
        // [ts] const deferred = Deferred.create({
        // [ts] message: `Waiting for \`FileChooser\` failed: ${timeout}ms exceeded`,
        // [ts] timeout,
        // [ts] });
        // [ts] if (options.signal) {
        // [ts] options.signal.addEventListener("abort", () => {
        // [ts] deferred.reject(options.signal?.reason);
        // [ts] }, { once: true });
        // [ts] }
        // [ts] _._priv_fileChooserDeferreds.add(deferred);
        // [ts] let enablePromise;
        // [ts] if (needsEnable) {
        // [ts] enablePromise = _._priv_primaryTargetClient.send("Page.setInterceptFileChooserDialog", {
        // [ts] enabled: true,
        // [ts] });
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const [result] = await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] deferred.valueOrThrow(),
        // [ts] enablePromise,
        // [ts] ]);
        // [ts] return result;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] _._priv_fileChooserDeferreds.delete(deferred);
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
        // [ts] }
    }
    pub async fn setGeolocation(options: JsVal): JsVal {
        return await _._priv_emulationManager.setGeolocation(options);
    }
    pub fn target(): JsVal {
        return _._priv_primaryTarget;
    }
    pub fn browser(): JsVal {
        return _._priv_primaryTarget.browser();
    }
    pub fn browserContext(): JsVal {
        return _._priv_primaryTarget.browserContext();
    }
    fn _priv_onTargetCrashed() {
        _.emit("error" /* PageEvent.Error */, Error.init("Page crashed!"));
    }
    fn _priv_onLogEntryAdded(event: auto) {
        const { level, text, args, source, url, lineNumber, stackTrace } = event.entry;
        if (args) {
            args.map(arg => {
                void releaseObject(_._priv_primaryTargetClient, arg, _.logger);
            });
        }
        if (source != "worker") {
            _.emit("console" /* PageEvent.Console */, ConsoleMessage.init(convertConsoleMessageLevel(level), text, [], [{ url, lineNumber }], null, stackTrace, _._priv_primaryTarget._targetId));
        }
    }
    pub fn mainFrame(): JsVal {
        return _._priv_frameManager.mainFrame();
    }
    pub fn get_keyboard(): JsVal {
        return _._priv_keyboard;
    }
    pub fn get_touchscreen(): JsVal {
        return _._priv_touchscreen;
    }
    pub fn get_coverage(): JsVal {
        return _._priv_coverage;
    }
    pub fn get_tracing(): JsVal {
        return _._priv_tracing;
    }
    pub fn get_webmcp(): JsVal {
        return _._priv_webmcp;
    }
    pub fn frames(): JsVal {
        return _._priv_frameManager.frames();
    }
    pub fn workers(): JsVal {
        return Array.from(_._priv_workers.values());
    }
    pub async fn setRequestInterception(value: JsVal): JsVal {
        return await _._priv_frameManager.networkManager.setRequestInterception(value);
    }
    pub async fn setBypassServiceWorker(*_, bypass: JsVal): JsVal {
        _._priv_serviceWorkerBypassed = bypass;
        return await _._priv_primaryTargetClient.send("Network.setBypassServiceWorker", { bypass });
    }
    pub async fn setDragInterception(*_, enabled: JsVal): JsVal {
        _._priv_userDragInterceptionEnabled = enabled;
        return await _._priv_primaryTargetClient.send("Input.setInterceptDrags", {
            enabled,
        });
    }
    pub async fn setOfflineMode(enabled: JsVal): JsVal {
        return await _._priv_frameManager.networkManager.setOfflineMode(enabled);
    }
    pub async fn emulateNetworkConditions(networkConditions: JsVal): JsVal {
        return await _._priv_frameManager.networkManager.emulateNetworkConditions(networkConditions);
    }
    pub async fn emulateFocusedPage(enabled: JsVal): JsVal {
        return await _._priv_emulationManager.emulateFocus(enabled);
    }
    pub fn setDefaultNavigationTimeout(timeout: JsVal) {
        _._timeoutSettings.setDefaultNavigationTimeout(timeout);
    }
    pub fn setDefaultTimeout(timeout: JsVal) {
        _._timeoutSettings.setDefaultTimeout(timeout);
    }
    pub fn getDefaultTimeout(): JsVal {
        return _._timeoutSettings.timeout();
    }
    pub fn getDefaultNavigationTimeout(): JsVal {
        return _._timeoutSettings.navigationTimeout();
    }
    pub async fn queryObjects(prototypeHandle: JsVal): JsVal {
        assert(!prototypeHandle.disposed, "Prototype JSHandle is disposed!");
        assert(prototypeHandle.id, "Prototype JSHandle must not be referencing primitive value");
        const response = await _.mainFrame().client.send("Runtime.queryObjects", {
            prototypeObjectId: prototypeHandle.id,
        });
        return _.mainFrame()
            .mainRealm()
            .createCdpHandle(response.objects);
    }
    pub async fn cookies(urls: []JsVal): JsVal {
        const originalCookies = (await _._priv_primaryTargetClient.send("Network.getCookies", {
            urls: if (urls.length) urls else [_.url()],
        })).cookies;
        const unsupportedCookieAttributes = ["sourcePort"];
        const filterUnsupportedAttributes = (cookie) => {
            for (const attr of unsupportedCookieAttributes) {
                delete cookie[attr];
            }
            return cookie;
        };
        return originalCookies.map(filterUnsupportedAttributes).map(cookie => {
            return {
                ...cookie,
                // TODO: a breaking change is needed in Puppeteer types to support other
                // partition keys.
                partitionKey: if (cookie.partitionKey) cookie.partitionKey.topLevelSite else null,
            };
        });
    }
    pub async fn deleteCookie(cookies: []JsVal): JsVal {
        const pageURL = _.url();
        for (const cookie of cookies) {
            const item = {
                ...cookie,
                partitionKey: convertCookiesPartitionKeyFromPuppeteerToCdp(cookie.partitionKey),
            };
            if (!cookie.url && pageURL.startsWith("http")) {
                item.url = pageURL;
            }
            const partitionKeys = [];
            if (item.url && !item.partitionKey) {
                // Network.getCookies is target-scoped, so it returns partitioned
                // cookies visible from this page rather than every browser partition.
                const { cookies: matchingCookies } = await _._priv_primaryTargetClient.send("Network.getCookies", {
                    urls: [item.url],
                });
                for (const matchingCookie of matchingCookies) {
                    if (matchingCookie.name == item.name &&
                        matchingCookie.partitionKey &&
                        !partitionKeys.some(partitionKey => {
                            return (partitionKey.topLevelSite ==
                                matchingCookie.partitionKey.topLevelSite &&
                                partitionKey.hasCrossSiteAncestor ==
                                    matchingCookie.partitionKey.hasCrossSiteAncestor);
                        })) {
                        partitionKeys.push(matchingCookie.partitionKey);
                    }
                }
            }
            await _._priv_primaryTargetClient.send("Network.deleteCookies", item);
            for (const partitionKey of partitionKeys) {
                await _._priv_primaryTargetClient.send("Network.deleteCookies", {
                    ...item,
                    partitionKey,
                });
            }
        }
    }
    pub async fn setCookie(cookies: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const pageURL = _.url();
        // [ts] const startsWithHTTP = pageURL.startsWith("http");
        // [ts] const items = cookies.map(cookie => {
        // [ts] const item = Object.assign({}, cookie);
        // [ts] if (!item.url && startsWithHTTP) {
        // [ts] item.url = pageURL;
        // [ts] }
        // [ts] assert(item.url != "about:blank", `Blank page can not have cookie "${item.name}"`);
        // [ts] assert(!String.prototype.startsWith.call(item.url || "", "data:"), `Data URL page can not have cookie "${item.name}"`);
        // [ts] return item;
        // [ts] });
        // [ts] await _.deleteCookie(...items);
        // [ts] if (items.length) {
        // [ts] await _._priv_primaryTargetClient.send("Network.setCookies", {
        // [ts] cookies: items.map(cookieParam => {
        // [ts] return {
        // [ts] ...cookieParam,
        // [ts] partitionKey: convertCookiesPartitionKeyFromPuppeteerToCdp(cookieParam.partitionKey),
        // [ts] sameSite: convertSameSiteFromPuppeteerToCdp(cookieParam.sameSite),
        // [ts] };
        // [ts] }),
        // [ts] });
        // [ts] }
    }
    // TODO(cap-migrate): refine TS function
    // [ts] pub async fn exposeFunction(*_, name: auto, // eslint-disable-next-line @typescript-eslint/no-unsafe-function-type pptrFunction: auto) {
    // TODO(cap-migrate): interface method `if (this.#bindings.has(name)) {` -> move to trait/impl
    // TODO(cap-migrate): interface method `throw new Error(`Failed to add page binding with name ${name}: window['${name}'] already exists!`);` -> move to trait/impl
    // [ts] }
    // [ts] const source = pageBindingInitString("exposedFun", name);
    // [ts] let binding;
    // [ts] switch (@typeName(pptrFunction)) {
    // [ts] "function" => {
    // [ts] binding = Binding.init(name, pptrFunction, source, _.logger);
    // break;
    // [ts] },
    // [ts] else => {
    // [ts] binding = Binding.init(name, pptrFunction.default, source, _.logger);
    // break;
    // [ts] }
    // [ts] }
    // [ts] _._priv_bindings.set(name, binding);
    // [ts] const [{ identifier }] = await joinAll([ // migrated: Promise.all -> joinAll
    // [ts] _._priv_frameManager.evaluateOnNewDocument(source),
    // [ts] _._priv_frameManager.addExposedFunctionBinding(binding),
    // [ts] ]);
    // [ts] _._priv_exposedFunctions.set(name, identifier);
    // [ts] }
    // [ts] async removeExposedFunction(name: JsVal) {
    // [ts] const exposedFunctionId = _._priv_exposedFunctions.get(name);
    // [ts] if (!exposedFunctionId) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Function with name "${name}" does not exist`);)
    // [ts] }
    // #bindings must be updated together with #exposedFunctions.
    // [ts] const binding = _._priv_bindings.get(name);
    // [ts] _._priv_exposedFunctions.delete(name);
    // [ts] _._priv_bindings.delete(name);
    // [ts] await joinAll([ // migrated: Promise.all -> joinAll
    // [ts] _._priv_frameManager.removeScriptToEvaluateOnNewDocument(exposedFunctionId),
    // [ts] _._priv_frameManager.removeExposedFunctionBinding(binding),
    // [ts] ]);
    // [ts] }
    // [ts] async authenticate(credentials: JsVal): JsVal {
    // [ts] return await _._priv_frameManager.networkManager.authenticate(credentials);
    // [ts] }
    // [ts] async setExtraHTTPHeaders(headers: JsVal): JsVal {
    // [ts] return await _._priv_frameManager.networkManager.setExtraHTTPHeaders(headers);
    // [ts] }
    // [ts] async setUserAgent(userAgentOrOptions: string, userAgentMetadata: JsVal): JsVal {
    // [ts] if (@typeName(userAgentOrOptions) == "string") {
    // [ts] return await _._priv_frameManager.networkManager.setUserAgent(userAgentOrOptions, userAgentMetadata);
    // [ts] }
    // [ts] else {
    // [ts] const userAgent = userAgentOrOptions.userAgent ?? (await _.browser().userAgent());
    // [ts] return await _._priv_frameManager.networkManager.setUserAgent(userAgent, userAgentOrOptions.userAgentMetadata, userAgentOrOptions.platform);
    // [ts] }
    // [ts] }
    // [ts] async metrics(): JsVal {
    // [ts] const response = await _._priv_primaryTargetClient.send("Performance.getMetrics");
    // [ts] return _._priv_buildMetricsObject(response.metrics);
    // [ts] }
    // [ts] async captureHeapSnapshot(options: JsVal) {
    // [ts] const env_2 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const stream = environment.value.createWriteStream(options.path);
    // [ts] const streamPromise = Promise.init((resolve, reject) => {
    // [ts] stream.on("error", reject);
    // [ts] stream.on("finish", resolve);
    // [ts] });
    // [ts] const client = _._priv_primaryTargetClient;
    // [ts] await client.send("HeapProfiler.enable");
    // [ts] await client.send("HeapProfiler.collectGarbage");
    // [ts] const clientEmitter = __addDisposableResource(env_2, EventEmitter.init(client), false);
    // [ts] clientEmitter.on("HeapProfiler.addHeapSnapshotChunk", event => {
    // [ts] stream.write(event.chunk);
    // [ts] });
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] await client.send("HeapProfiler.takeHeapSnapshot", {
    // [ts] reportProgress: false,
    // [ts] });
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] await client.send("HeapProfiler.disable");
    // [ts] }
    // [ts] stream.end();
    // [ts] await streamPromise;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
    // [ts] env_2.error = e_2;
    // [ts] env_2.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] __disposeResources(env_2);
    // [ts] }
    // [ts] }
    // [ts] _priv_emitMetrics(event) {
    // [ts] _.emit("metrics" /* PageEvent.Metrics */, {
    // [ts] title: event.title,
    // [ts] metrics: _._priv_buildMetricsObject(event.metrics),
    // [ts] });
    // [ts] }
    // [ts] _priv_buildMetricsObject(metrics) {
    // [ts] const result = {};
    // [ts] for (const metric of metrics || []) {
    // [ts] if (supportedMetrics.has(metric.name)) {
    // [ts] result[metric.name] = metric.value;
    // [ts] }
    // [ts] }
    // [ts] return result;
    // [ts] }
    // [ts] _priv_handleException(exception) {
    // [ts] _.emit("pageerror" /* PageEvent.PageError */, createClientError(exception.exceptionDetails));
    // [ts] }
    // [ts] _priv_onConsoleAPI(world, event, values) {
    // [ts] if (!values) {
    // [ts] values = event.args.map(arg => {
    // [ts] return world.createCdpHandle(arg);
    // [ts] });
    // [ts] }
    // [ts] const hasPageConsoleListeners = _.listenerCount("console" /* PageEvent.Console */) > 0;
    // [ts] const hasWorkerConsoleListeners = world.environment == WebWorker &&
    // [ts] world.environment.listenerCount(WebWorkerEvent.Console) > 0;
    // [ts] if (!hasPageConsoleListeners) {
    // [ts] if (!hasWorkerConsoleListeners) {
    // eslint-disable-next-line max-len -- The comment is long.
    // eslint-disable-next-line @puppeteer/use-using -- These are not owned by this function.
    // [ts] for (const value of values) {
    // [ts] void value.dispose().catch(error => {
    // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // [ts] }
    // [ts] }
    // [ts] return;
    // [ts] }
    // [ts] let targetId;
    // [ts] if (world.environment.client == CdpCDPSession) {
    // [ts] targetId = world.environment.client.target()._targetId;
    // [ts] }
    // [ts] _.emit("console" /* PageEvent.Console */, createConsoleMessage(event, values, targetId));
    // [ts] }
    // [ts] async _priv_onBindingCalled(world, event) {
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
    // [ts] if (type != "exposedFun") {
    // [ts] return;
    // [ts] }
    // [ts] const context = world.context;
    // [ts] if (!context) {
    // [ts] return;
    // [ts] }
    // [ts] const binding = _._priv_bindings.get(name);
    // [ts] await binding?.run(context, seq, args, isTrivial);
    // [ts] }
    // [ts] _priv_onDialog(event) {
    // [ts] const type = validateDialogType(event.type);
    // [ts] const dialog = CdpDialog.init(_._priv_primaryTargetClient, type, event.message, event.defaultPrompt);
    // [ts] _.emit("dialog" /* PageEvent.Dialog */, dialog);
    // [ts] }
    // [ts] async reload(options: JsVal): JsVal {
    // [ts] const [result] = await joinAll([ // migrated: Promise.all -> joinAll
    // [ts] _.waitForNavigation({
    // [ts] ...options,
    // [ts] ignoreSameDocumentNavigation: true,
    // [ts] }),
    // [ts] _._priv_primaryTargetClient.send("Page.reload", {
    // [ts] ignoreCache: options?.ignoreCache ?? false,
    // [ts] }),
    // [ts] ]);
    // [ts] return result;
    // [ts] }
    // [ts] async createCDPSession(): JsVal {
    // [ts] return await _.target().createCDPSession();
    // [ts] }
    // [ts] async goBack(options: JsVal = {}): JsVal {
    // [ts] return await _._priv_go(-1, options);
    // [ts] }
    // [ts] async goForward(options: JsVal = {}): JsVal {
    // [ts] return await _._priv_go(1, options);
    // [ts] }
    // [ts] async _priv_go(delta, options) {
    // [ts] const history = await _._priv_primaryTargetClient.send("Page.getNavigationHistory");
    // [ts] const entry = history.entries[history.currentIndex + delta];
    // [ts] if (!entry) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('History entry to navigate to not found.');)
    // [ts] }
    // [ts] const result = await joinAll([ // migrated: Promise.all -> joinAll
    // [ts] _.waitForNavigation(options),
    // [ts] _._priv_primaryTargetClient.send("Page.navigateToHistoryEntry", {
    // [ts] entryId: entry.id,
    // [ts] }),
    // [ts] ]);
    // [ts] return result[0];
    // [ts] }
    // [ts] async bringToFront() {
    // [ts] await _._priv_primaryTargetClient.send("Page.bringToFront");
    // [ts] }
    // [ts] async setJavaScriptEnabled(enabled: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.setJavaScriptEnabled(enabled);
    // [ts] }
    // [ts] async setBypassCSP(enabled: JsVal) {
    // [ts] await _._priv_primaryTargetClient.send("Page.setBypassCSP", { enabled });
    // [ts] }
    // [ts] async triggerExtensionAction(extension: JsVal): JsVal {
    // [ts] return await extension.triggerAction(this);
    // [ts] }
    // [ts] async emulateMediaType(type: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateMediaType(type);
    // [ts] }
    // [ts] async emulateCPUThrottling(factor: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateCPUThrottling(factor);
    // [ts] }
    // [ts] async emulateMediaFeatures(features: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateMediaFeatures(features);
    // [ts] }
    // [ts] async emulateTimezone(timezoneId: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateTimezone(timezoneId);
    // [ts] }
    // [ts] async emulateLocale(locale: JsVal) {
    // [ts] await _._priv_emulationManager.emulateLocale(locale);
    // [ts] await _._priv_frameManager.networkManager.setAcceptLanguage(locale);
    // [ts] }
    // [ts] async emulateIdleState(overrides: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateIdleState(overrides);
    // [ts] }
    // [ts] async emulateVisionDeficiency(type: JsVal): JsVal {
    // [ts] return await _._priv_emulationManager.emulateVisionDeficiency(type);
    // [ts] }
    // [ts] async setViewport(viewport: JsVal) {
    // [ts] const needsReload = await _._priv_emulationManager.emulateViewport(viewport);
    // [ts] _._priv_viewport = viewport;
    // [ts] if (needsReload) {
    // [ts] await _.reload();
    // [ts] }
    // [ts] }
    // [ts] viewport(): JsVal {
    // [ts] return _._priv_viewport;
    // [ts] }
    // [ts] async evaluateOnNewDocument(pageFunction: JsVal, ...args: JsVal[]): JsVal {
    // [ts] const source = evaluationString(pageFunction, ...args);
    // [ts] return await _._priv_frameManager.evaluateOnNewDocument(source);
    // [ts] }
    // [ts] async removeScriptToEvaluateOnNewDocument(identifier: JsVal): JsVal {
    // [ts] return await _._priv_frameManager.removeScriptToEvaluateOnNewDocument(identifier);
    // [ts] }
    // [ts] async setCacheEnabled(enabled: boolean = true) {
    // [ts] await _._priv_frameManager.networkManager.setCacheEnabled(enabled);
    // [ts] }
    // [ts] async _screenshot(options: JsVal): JsVal {
    // [ts] const env_3 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const { fromSurface, omitBackground, optimizeForSpeed, quality, clip: userClip, type, captureBeyondViewport, } = options;
    // [ts] const stack = __addDisposableResource(env_3, AsyncDisposableStack.init(), true);
    // [ts] if (omitBackground && (type == "png" || type == "webp")) {
    // [ts] await _._priv_emulationManager.setTransparentBackgroundColor();
    // [ts] stack.defer(async () => {
    // [ts] await _._priv_emulationManager
    // [ts] .resetDefaultBackgroundColor()
    // [ts] .catch(error => {
    // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // [ts] });
    // [ts] }
    // [ts] let clip = userClip;
    // [ts] if (clip && !captureBeyondViewport) {
    // [ts] const viewport = await _.mainFrame()
    // [ts] .isolatedRealm()
    // [ts] .evaluate(() => {
    // [ts] const { height, pageLeft: x, pageTop: y, width, } = window.visualViewport;
    // [ts] return { x, y, height, width };
    // [ts] });
    // [ts] clip = getIntersectionRect(clip, viewport);
    // [ts] }
    // [ts] const { data } = await _._priv_primaryTargetClient.send("Page.captureScreenshot", {
    // [ts] format: type,
    // [ts] optimizeForSpeed,
    // [ts] fromSurface,
    // [ts] ...(if (quality != null) { quality: Math.round(quality) } else {}),
    // [ts] ...(if (clip) { clip: { ...clip, scale: clip.scale ?? 1 } } else {}),
    // [ts] captureBeyondViewport,
    // [ts] });
    // [ts] return data;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_3) {)
    // [ts] env_3.error = e_3;
    // [ts] env_3.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] const result_1 = __disposeResources(env_3);
    // [ts] if (result_1)
    // [ts] await result_1;
    // [ts] }
    // [ts] }
    // [ts] async createPDFStream(options: JsVal = {}): JsVal {
    // [ts] const { timeout: ms = _._timeoutSettings.timeout() } = options;
    // [ts] const { landscape, displayHeaderFooter, headerTemplate, footerTemplate, printBackground, scale, width: paperWidth, height: paperHeight, margin, pageRanges, preferCSSPageSize, omitBackground, tagged: generateTaggedPDF, outline: generateDocumentOutline, waitForFonts, } = parsePDFOptions(options);
    // [ts] if (omitBackground) {
    // [ts] await _._priv_emulationManager.setTransparentBackgroundColor();
    // [ts] }
    // [ts] if (waitForFonts) {
    // [ts] await firstValueFrom(from(_.mainFrame()
    // [ts] .isolatedRealm()
    // [ts] .evaluate(() => {
    // [ts] return document.fonts.ready;
    // [ts] })).pipe(raceWith(timeout(ms))));
    // [ts] }
    // [ts] const printCommandPromise = _._priv_primaryTargetClient.send("Page.printToPDF", {
    // [ts] transferMode: "ReturnAsStream",
    // [ts] landscape,
    // [ts] displayHeaderFooter,
    // [ts] headerTemplate,
    // [ts] footerTemplate,
    // [ts] printBackground,
    // [ts] scale,
    // [ts] paperWidth,
    // [ts] paperHeight,
    // [ts] marginTop: margin.top,
    // [ts] marginBottom: margin.bottom,
    // [ts] marginLeft: margin.left,
    // [ts] marginRight: margin.right,
    // [ts] pageRanges,
    // [ts] preferCSSPageSize,
    // [ts] generateTaggedPDF,
    // [ts] generateDocumentOutline,
    // [ts] });
    // [ts] const result = await firstValueFrom(from(printCommandPromise).pipe(raceWith(timeout(ms))));
    // [ts] if (omitBackground) {
    // [ts] await _._priv_emulationManager.resetDefaultBackgroundColor();
    // [ts] }
    // [ts] assert(result.stream, "`stream` is missing from `Page.printToPDF");
    // [ts] return await getReadableFromProtocolStream(_._priv_primaryTargetClient, result.stream);
    // [ts] }
    // [ts] async pdf(options: JsVal = {}): JsVal {
    // [ts] const { path = null } = options;
    // [ts] const readable = await _.createPDFStream(options);
    // [ts] const typedArray = await getReadableAsTypedArray(readable, path, _.logger);
    // [ts] assert(typedArray, "Could not create typed array");
    // [ts] return typedArray;
    // [ts] }
    // [ts] async close(options: JsVal = { runBeforeUnload: null }) {
    // [ts] const env_4 = { stack: [], error: void 0, hasError: false };
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] const _guard = __addDisposableResource(env_4, await _.browserContext().waitForScreenshotOperations(), false);
    // [ts] const connection = _._priv_primaryTargetClient.connection();
    // [ts] assert(connection, "Connection closed. Most likely the page has been closed.");
    // [ts] const runBeforeUnload = !!options.runBeforeUnload;
    // [ts] if (runBeforeUnload) {
    // [ts] await _._priv_primaryTargetClient.send("Page.close");
    // [ts] }
    // [ts] else {
    // [ts] await connection.send("Target.closeTarget", {
    // [ts] targetId: _._priv_primaryTarget._targetId,
    // [ts] });
    // [ts] await _._priv_tabTarget._isClosedDeferred.valueOrThrow();
    // [ts] }
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_4) {)
    // [ts] env_4.error = e_4;
    // [ts] env_4.hasError = true;
    // [ts] }
    // [ts] { // TODO(cap-migrate): replace finally with CP defer
    // [ts] __disposeResources(env_4);
    // [ts] }
    // [ts] }
    // [ts] isClosed(): JsVal {
    // [ts] return _._priv_closed;
    // [ts] }
    // [ts] get mouse(): JsVal {
    // [ts] return _._priv_mouse;
    // [ts] }
    // [ts] /**
    // [ts] * This method is typically coupled with an action that triggers a device
    // [ts] * request from an api such as WebBluetooth.
    // [ts] *
    // [ts] * :::caution
    // [ts] *
    // [ts] * This must be called before the device request is made. It will not return a
    // [ts] * currently active device prompt.
    // [ts] *
    // [ts] * :::
    // [ts] *
    // [ts] * @example
    // [ts] *
    // [ts] * ```ts
    // [ts] * const [devicePrompt] = Promise.all([
    // [ts] *   page.waitForDevicePrompt(),
    // [ts] *   page.click('#connect-bluetooth'),
    // [ts] * ]);
    // [ts] * await devicePrompt.select(
    // [ts] *   await devicePrompt.waitForDevice(({name}) => name.includes('My Device')),
    // [ts] * );
    // [ts] * ```
    // [ts] */
    // [ts] async waitForDevicePrompt(options: JsVal = {}): JsVal {
    // [ts] return await _.mainFrame().waitForDevicePrompt(options);
    // [ts] }
    // [ts] get bluetooth(): JsVal {
    // [ts] return _._priv_cdpBluetoothEmulation;
    // [ts] }
    // [ts] extensionRealms(): JsVal {
    // [ts] return _.mainFrame().extensionRealms();
    // [ts] }
    // [ts] /**
    // [ts] * @internal
    // [ts] */
    // [ts] createScreenRecording(options: JsVal): JsVal {
    // [ts] return CdpScreenRecording.init(this, options, _.logger);
    // [ts] }
    // [ts] }
    // [ts] const supportedMetrics = Set.init([
    // [ts] "Timestamp",
    // [ts] "Documents",
    // [ts] "Frames",
    // [ts] "JSEventListeners",
    // [ts] "Nodes",
    // [ts] "LayoutCount",
    // [ts] "RecalcStyleCount",
    // [ts] "LayoutDuration",
    // [ts] "RecalcStyleDuration",
    // [ts] "ScriptDuration",
    // [ts] "TaskDuration",
    // [ts] "JSHeapUsedSize",
    // [ts] "JSHeapTotalSize",
    // [ts] ]);
    // [ts] /** @see https://w3c.github.io/webdriver-bidi/#rectangle-intersection */
    // [ts] fn getIntersectionRect(clip: JsVal, viewport: JsVal): JsVal {
    // Note these will already be normalized.
    // [ts] const x = Math.max(clip.x, viewport.x);
    // [ts] const y = Math.max(clip.y, viewport.y);
    // [ts] return {
    // [ts] x,
    // [ts] y,
    // [ts] width: Math.max(Math.min(clip.x + clip.width, viewport.x + viewport.width) - x, 0),
    // [ts] height: Math.max(Math.min(clip.y + clip.height, viewport.y + viewport.height) - y, 0),
    // [ts] };
    // [ts] }
    // [ts] /**
    // [ts] * @internal
    // [ts] */
    // [ts] fn convertCookiesPartitionKeyFromPuppeteerToCdp(partitionKey: string?): Protocol.Network.CookiePartitionKey? {
    // [ts] if (partitionKey == null) {
    // [ts] return null;
    // [ts] }
    // [ts] if (@typeName(partitionKey) == "string") {
    // [ts] return {
    // [ts] topLevelSite: partitionKey,
    // [ts] hasCrossSiteAncestor: false,
    // [ts] };
    // [ts] }
    // [ts] return {
    // [ts] topLevelSite: partitionKey.sourceOrigin,
    // [ts] hasCrossSiteAncestor: partitionKey.hasCrossSiteAncestor ?? false,
    // [ts] };
    // [ts] }
    // [ts] export { CdpPage, convertCookiesPartitionKeyFromPuppeteerToCdp, convertSameSiteFromPuppeteerToCdp
}
