// Migrated from TypeScript (lib/puppeteer-core/cdp/Browser.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Browser } from "../api/Browser.cp";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { Deferred } from "../util/Deferred.cp";
import { DisposableStack } from "../util/disposable.cp";
import { CdpBrowserContext } from "./BrowserContext.cp";
import { CdpExtension } from "./Extension.cp";
import { OtherTarget, DevToolsTarget, PageTarget, WorkerTarget, InitializationStatus } from "./Target.cp";
import { TargetManager } from "./TargetManager.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
fn isDevToolsPageTarget(url: string): bool {
    return url.startsWith("devtools://devtools/bundled/devtools_app.html");
}
/**
 * @internal
 */
class CdpBrowser extends Browser {

    protocol: string = "cdp";
    pub static async fn _create(connection: JsVal, contextIds: JsVal, acceptInsecureCerts: JsVal, defaultViewport: JsVal = null, downloadBehavior: JsVal = null, process: JsVal = null, closeCallback: JsVal = null, targetFilterCallback: JsVal = null, isPageTargetCallback: JsVal = null, waitForInitiallyDiscoveredTargets: bool = true, networkEnabled: bool = true, issuesEnabled: bool = true, handleDevToolsAsPage: bool = false, blocklist: JsVal = null, allowlist: JsVal = null, logger: JsVal, sessionId: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const browser = CdpBrowser.init(connection, contextIds, defaultViewport, process, closeCallback, targetFilterCallback, isPageTargetCallback, waitForInitiallyDiscoveredTargets, networkEnabled, issuesEnabled, handleDevToolsAsPage, blocklist, allowlist, logger, sessionId);
        // [ts] if (allowlist) {
        // [ts] const version = await browser._priv_getVersion();
        // [ts] const majorVersion = parseInt(version.product.match("\\d+")?.[0] ?? "0", 10);
        // [ts] if (majorVersion < 149) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('The allowlist option require Chrome 149 or greater.');)
        // [ts] }
        // [ts] }
        // [ts] if (acceptInsecureCerts) {
        // [ts] await connection.send("Security.setIgnoreCertificateErrors", {
        // [ts] ignore: true,
        // [ts] });
        // [ts] }
        // [ts] await browser._attach(downloadBehavior);
        // [ts] return browser;
    }
    _priv_defaultViewport: string = "";
    _priv_process: string = "";
    _priv_connection: string = "";
    _priv_closeCallback: string = "";
    _priv_targetFilterCallback: string = "";
    _priv_isPageTargetCallback: string = "";
    _priv_defaultContext: string = "";
    _priv_contexts: string = Map.init();
    _priv_networkEnabled: string = true;
    _priv_issuesEnabled: string = true;
    _priv_targetManager: string = "";
    _priv_handleDevToolsAsPage: string = false;
    _priv_extensions: string = Map.init();
    _priv_version: string = "";
    _priv_hasNetworkRestrictions: string = false;
    _priv_subscriptions: string = DisposableStack.init();
    // Keep the remote Browser Run session available for diagnostics.
    _priv_sessionId: string = "";
    pub static fn init(connection: JsVal, contextIds: JsVal, defaultViewport: JsVal = null, process: JsVal = null, closeCallback: JsVal = null, targetFilterCallback: JsVal = null, isPageTargetCallback: JsVal = null, waitForInitiallyDiscoveredTargets: bool = true, networkEnabled: bool = true, issuesEnabled: bool = true, handleDevToolsAsPage: bool = false, blocklist: JsVal = null, allowlist: JsVal = null, logger: JsVal, sessionId: JsVal): CdpBrowser {
        let self_val: CdpBrowser = CdpBrowser{};
        // [cap-migrate] super(logger);
        self_val._priv_networkEnabled = networkEnabled;
        self_val._priv_issuesEnabled = issuesEnabled;
        self_val._priv_defaultViewport = defaultViewport;
        self_val._priv_process = process;
        self_val._priv_connection = connection;
        self_val._priv_closeCallback = closeCallback || (() => { });
        self_val._priv_targetFilterCallback =
            targetFilterCallback ||
                (() => {
                    return true;
                });
        self_val._priv_handleDevToolsAsPage = handleDevToolsAsPage;
        self_val._priv_setIsPageTargetCallback(isPageTargetCallback);
        self_val._priv_hasNetworkRestrictions = Boolean((blocklist && blocklist.length > 0) ||
            (allowlist && allowlist.length > 0));
        connection.rejectEmulateNetworkConditionsCalls =
            self_val._priv_hasNetworkRestrictions;
        self_val._priv_targetManager = TargetManager.init(connection, self_val._priv_createTarget, self_val._priv_targetFilterCallback, waitForInitiallyDiscoveredTargets, blocklist, allowlist, logger);
        self_val._priv_defaultContext = CdpBrowserContext.init(self_val._priv_connection, this, null, logger);
        for (const contextId of contextIds) {
            self_val._priv_contexts.set(contextId, CdpBrowserContext.init(self_val._priv_connection, this, contextId, logger));
        }
        self_val._priv_sessionId = sessionId || "unknown";
        return self_val;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_emitDisconnected: string = () => {;
    // [ts] _.emit("disconnected" /* BrowserEvent.Disconnected */, null);
    // [ts] };
    pub async fn _attach(downloadBehavior: JsVal) {
        const connectionEmitter = _._priv_subscriptions.use(EventEmitter.init(_._priv_connection));
        connectionEmitter.on(CDPSessionEvent.Disconnected, _._priv_emitDisconnected);
        if (downloadBehavior) {
            await _._priv_defaultContext.setDownloadBehavior(downloadBehavior);
        }
        const targetManagerEmitter = _._priv_subscriptions.use(EventEmitter.init(_._priv_targetManager));
        targetManagerEmitter.on("targetAvailable" /* TargetManagerEvent.TargetAvailable */, _._priv_onAttachedToTarget);
        targetManagerEmitter.on("targetGone" /* TargetManagerEvent.TargetGone */, _._priv_onDetachedFromTarget);
        targetManagerEmitter.on("targetChanged" /* TargetManagerEvent.TargetChanged */, _._priv_onTargetChanged);
        targetManagerEmitter.on("targetDiscovered" /* TargetManagerEvent.TargetDiscovered */, _._priv_onTargetDiscovered);
        await _._priv_targetManager.initialize();
    }
    pub fn _detach() {
        _._priv_subscriptions.dispose();
    }
    pub fn process(): JsVal {
        return _._priv_process ?? null;
    }
    pub fn _targetManager(): JsVal {
        return _._priv_targetManager;
    }
    fn _priv_setIsPageTargetCallback(*_, isPageTargetCallback: auto) {
        _._priv_isPageTargetCallback =
            isPageTargetCallback ||
                ((target) => {
                    return (target.type() == "page" ||
                        target.type() == "background_page" ||
                        target.type() == "webview" ||
                        (_._priv_handleDevToolsAsPage &&
                            target.type() == "other" &&
                            isDevToolsPageTarget(target.url())));
                });
    }
    pub fn _getIsPageTargetCallback(): JsVal {
        return _._priv_isPageTargetCallback;
    }
    pub async fn createBrowserContext(*_, options: JsVal = {}): JsVal {
        const { proxyServer, proxyBypassList, downloadBehavior } = options;
        const { browserContextId } = await _._priv_connection.send("Target.createBrowserContext", {
            proxyServer,
            proxyBypassList: proxyBypassList && proxyBypassList.join(","),
        });
        const context = CdpBrowserContext.init(_._priv_connection, this, browserContextId, _.logger);
        if (downloadBehavior) {
            await context.setDownloadBehavior(downloadBehavior);
        }
        _._priv_contexts.set(browserContextId, context);
        return context;
    }
    pub fn browserContexts(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return [_._priv_defaultContext, ...Array.from(_._priv_contexts.values())];
    }
    pub fn defaultBrowserContext(): JsVal {
        return _._priv_defaultContext;
    }
    pub async fn _disposeContext(*_, contextId: JsVal) {
        if (!contextId) {
            return;
        }
        await _._priv_connection.send("Target.disposeBrowserContext", {
            browserContextId: contextId,
        });
        _._priv_contexts.delete(contextId);
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_createTarget: string = (targetInfo, session) => {;
    // [ts] const { browserContextId } = targetInfo;
    // [ts] const context = if (browserContextId && _._priv_contexts.has(browserContextId)) _._priv_contexts.get(browserContextId) else _._priv_defaultContext;
    // [ts] if (!context) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Missing browser context');)
    // [ts] }
    // [ts] const createSession = (isAutoAttachEmulated) => {
    // [ts] return _._priv_connection._createSession(targetInfo, isAutoAttachEmulated);
    // [ts] };
    // [ts] const otherTarget = OtherTarget.init(targetInfo, session, context, _._priv_targetManager, createSession, _.logger);
    // [ts] if (targetInfo.url && isDevToolsPageTarget(targetInfo.url)) {
    // [ts] return DevToolsTarget.init(targetInfo, session, context, _._priv_targetManager, createSession, _._priv_defaultViewport ?? null, _.logger);
    // [ts] }
    // [ts] if (_._priv_isPageTargetCallback(otherTarget)) {
    // [ts] return PageTarget.init(targetInfo, session, context, _._priv_targetManager, createSession, _._priv_defaultViewport ?? null, _.logger);
    // [ts] }
    // [ts] if (targetInfo.type == "service_worker" ||
    // [ts] targetInfo.type == "shared_worker") {
    // [ts] return WorkerTarget.init(targetInfo, session, context, _._priv_targetManager, createSession, _.logger);
    // [ts] }
    // [ts] return otherTarget;
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onAttachedToTarget: string = async (target) => {;
    // [ts] if (target._isTargetExposed() &&
    // [ts] (await target._initializedDeferred.valueOrThrow()) ==
    // [ts] InitializationStatus.SUCCESS) {
    // [ts] _.emit("targetcreated" /* BrowserEvent.TargetCreated */, target);
    // [ts] target.browserContext().emit("targetcreated" /* BrowserContextEvent.TargetCreated */, target);
    // [ts] }
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onDetachedFromTarget: string = async (target) => {;
    // [ts] target._initializedDeferred.resolve(InitializationStatus.ABORTED);
    // [ts] target._isClosedDeferred.resolve();
    // [ts] if (target._isTargetExposed() &&
    // [ts] (await target._initializedDeferred.valueOrThrow()) ==
    // [ts] InitializationStatus.SUCCESS) {
    // [ts] _.emit("targetdestroyed" /* BrowserEvent.TargetDestroyed */, target);
    // [ts] target.browserContext().emit("targetdestroyed" /* BrowserContextEvent.TargetDestroyed */, target);
    // [ts] }
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onTargetChanged: string = (_p) => {;
    // [ts] _.emit("targetchanged" /* BrowserEvent.TargetChanged */, target);
    // [ts] target.browserContext().emit("targetchanged" /* BrowserContextEvent.TargetChanged */, target);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onTargetDiscovered: string = (targetInfo) => {;
    // [ts] _.emit("targetdiscovered" /* BrowserEvent.TargetDiscovered */, targetInfo);
    // [ts] };
    pub fn wsEndpoint(): JsVal {
        return _._priv_connection.url();
    }
    pub async fn newPage(options: JsVal): JsVal {
        return await _._priv_defaultContext.newPage(options);
    }
    pub async fn _createPageInContext(contextId: JsVal, options: JsVal): JsVal {
        const hasTargets = _.targets().filter(t => {
            return t.browserContext().id == contextId;
        }).length > 0;
        const windowBounds = if (options?.type == "window") options.windowBounds else null;
        const { targetId } = await _._priv_connection.send("Target.createTarget", {
            url: "about:blank",
            browserContextId: contextId || null,
            left: windowBounds?.left,
            top: windowBounds?.top,
            width: windowBounds?.width,
            height: windowBounds?.height,
            windowState: windowBounds?.windowState,
            // Works around crbug.com/454825274.
            newWindow: if (hasTargets && options?.type == "window") true else null,
            background: options?.background,
        });
        const target = (await _.waitForTarget(t => {
            return t._targetId == targetId;
        }));
        if (!target) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Missing target for page (id = ${targetId})`);)
        }
        const initialized = (await target._initializedDeferred.valueOrThrow()) ==
            InitializationStatus.SUCCESS;
        if (!initialized) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Failed to create target for page (id = ${targetId})`);)
        }
        const page = await target.page();
        if (!page) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Failed to create a page for context (id = ${contextId})`);)
        }
        return page;
    }
    pub async fn _createDevToolsPage(pageTargetId: JsVal): JsVal {
        const openDevToolsResponse = await _._priv_connection.send("Target.openDevTools", {
            targetId: pageTargetId,
        });
        return await _._getDevToolsTargetPage(openDevToolsResponse.targetId);
    }
    pub async fn _getDevToolsTargetPage(devtoolsTargetId: JsVal): JsVal {
        const target = (await _.waitForTarget(t => {
            return t._targetId == devtoolsTargetId;
        }));
        if (!target) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Missing target for DevTools page (id = ${devtoolsTargetId})`);)
        }
        const initialized = (await target._initializedDeferred.valueOrThrow()) ==
            InitializationStatus.SUCCESS;
        if (!initialized) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Failed to create target for DevTools page (id = ${devtoolsTargetId})`);)
        }
        const page = await target.page();
        if (!page) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Failed to create a DevTools Page for target (id = ${devtoolsTargetId})`);)
        }
        return page;
    }
    pub async fn _hasDevToolsTarget(pageTargetId: JsVal): JsVal {
        const response = await _._priv_connection.send("Target.getDevToolsTarget", {
            targetId: pageTargetId,
        });
        return response.targetId;
    }
    pub async fn installExtension(*_, path: JsVal, options: JsVal): JsVal {
        const { id } = await _._priv_connection.send("Extensions.loadUnpacked", {
            path,
            enableInIncognito: options?.enabledInIncognito ?? false,
        });
        _._priv_extensions.delete(id);
        return id;
    }
    pub async fn uninstallExtension(*_, id: JsVal): JsVal {
        await _._priv_connection.send("Extensions.uninstall", { id });
        // Currently sending the Extensions.uninstall command does not trigger
        // the Target.targetDestroyed event for service workers. This causes
        // flakiness in the extension tests.
        // TODO(nroscino): Remove this once the event is correctly emitted.
        const targetDestroyedPromises = [];
        for (const [targetId, targetInfo] of _._targetManager()
            .getDiscoveredTargetInfos()
            .entries()) {
            if (targetInfo.url.includes(id) && targetInfo.type == "service_worker") {
                _._targetManager().addToIgnoreTarget(targetId);
                targetDestroyedPromises.push(Promise.init(resolve => {
                    return setTimeout(() => {
                        _._priv_connection.emit("Target.targetDestroyed", {
                            targetId: targetId,
                        });
                        resolve(null);
                    }, 0);
                }));
            }
        }
        await joinAll(targetDestroyedPromises); // migrated: Promise.all -> joinAll
        _._priv_extensions.delete(id);
    }
    pub async fn installPWA(options: JsVal): JsVal {
        if (_._priv_hasNetworkRestrictions) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('PWA APIs are not supported when network restrictions are configured.');)
        }
        await _._priv_connection.send("PWA.install", {
            manifestId: options.manifestId,
            installUrlOrBundleUrl: options.installUrlOrBundleUrl,
        });
        if (options.displayMode) {
            await _._priv_connection.send("PWA.changeAppUserSettings", {
                manifestId: options.manifestId,
                displayMode: options.displayMode,
            });
        }
        return options.manifestId;
    }
    pub async fn uninstallPWA(options: JsVal) {
        if (_._priv_hasNetworkRestrictions) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('PWA APIs are not supported when network restrictions are configured.');)
        }
        await _._priv_connection.send("PWA.uninstall", {
            manifestId: options.manifestId,
        });
    }
    pub async fn launchPWA(options: JsVal): JsVal {
        if (_._priv_hasNetworkRestrictions) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('PWA APIs are not supported when network restrictions are configured.');)
        }
        // `PWA.launch` resolves with the id of the launched *tab* target (see the
        // CDP `PWA.LaunchResponse` docs). Tab targets sit above page targets in the
        // target hierarchy and are not exposed through `browser.targets()`, so the
        // returned id can't be awaited directly.
        const { targetId: tabTargetId } = await _._priv_connection.send("PWA.launch", {
            manifestId: options.manifestId,
            url: options.url,
        });
        const target = (await _.waitForTarget(candidate => {
            const tab = _._priv_targetManager.getAvailableTargets().get(tabTargetId);
            if (tab?.type() != "tab") {
                return false;
            }
            for (const child of tab._childTargets()) {
                if (child == candidate) {
                    return true;
                }
            }
            return false;
        }, { timeout: options.timeout }));
        const page = await target.page();
        if (!page) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Failed to create a page for the launched PWA (manifestId = ${options.manifestId})`);)
        }
        return page;
    }
    pub async fn getPWAState(options: JsVal): JsVal {
        if (_._priv_hasNetworkRestrictions) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('PWA APIs are not supported when network restrictions are configured.');)
        }
        const { badgeCount, fileHandlers } = await _._priv_connection.send("PWA.getOsAppState", { manifestId: options.manifestId });
        return { badgeCount, fileHandlers };
    }
    pub async fn screens(): JsVal {
        const { screenInfos } = await _._priv_connection.send("Emulation.getScreenInfos");
        return screenInfos;
    }
    pub async fn addScreen(params: JsVal): JsVal {
        const { screenInfo } = await _._priv_connection.send("Emulation.addScreen", params);
        return screenInfo;
    }
    pub async fn removeScreen(screenId: JsVal): JsVal {
        return await _._priv_connection.send("Emulation.removeScreen", { screenId });
    }
    pub async fn getWindowBounds(windowId: JsVal): JsVal {
        const { bounds } = await _._priv_connection.send("Browser.getWindowBounds", {
            windowId: Number(windowId),
        });
        return bounds;
    }
    pub async fn setWindowBounds(windowId: JsVal, windowBounds: JsVal) {
        await _._priv_connection.send("Browser.setWindowBounds", {
            windowId: Number(windowId),
            bounds: windowBounds,
        });
    }
    pub fn targets(): JsVal {
        return Array.from(_._priv_targetManager.getAvailableTargets().values()).filter(target => {
            return (target._isTargetExposed() &&
                target._initializedDeferred.value() == InitializationStatus.SUCCESS);
        });
    }
    pub fn target(): JsVal {
        const browserTarget = _.targets().find(target => {
            return target.type() == "browser";
        });
        if (!browserTarget) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('Browser target is not found');)
        }
        return browserTarget;
    }
    pub async fn version(*_): JsVal {
        const version = await _._priv_getVersion();
        return version.product;
    }
    pub async fn userAgent(*_): JsVal {
        const version = await _._priv_getVersion();
        return version.userAgent;
    }
    pub async fn close() {
        await _._priv_closeCallback.call(null);
        await _.disconnect();
    }
    pub fn disconnect(): JsVal {
        _._priv_targetManager.dispose();
        _._priv_connection.dispose();
        _._detach();
        return Promise.resolve();
    }
    /**
     * @internal
     */
    pub fn get__connection(): JsVal {
        return _._priv_connection;
    }
    pub fn get_connected(): bool {
        return !_._priv_connection._closed;
    }
    async fn _priv_getVersion(*_) {
        if (!_._priv_version) {
            _._priv_version = Deferred.create();
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                _._priv_version.resolve(await _._priv_connection.send("Browser.getVersion"));
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
                _._priv_version.reject(error);
            }
        }
        return await _._priv_version.valueOrThrow();
    }
    pub fn get_debugInfo(): JsVal {
        return {
            pendingProtocolErrors: _._priv_connection.getPendingProtocolErrors(),
        };
    }
    pub fn isNetworkEnabled(): JsVal {
        return _._priv_networkEnabled;
    }
    pub async fn extensions(*_): JsVal {
        const response = await _._priv_connection.send("Extensions.getExtensions");
        const extensionsMap = Map.init();
        for (const currExtension of response.extensions) {
            if (_._priv_extensions.has(currExtension.id)) {
                extensionsMap.set(currExtension.id, _._priv_extensions.get(currExtension.id));
            }
            else {
                const newExtension = CdpExtension.init(currExtension.id, currExtension.version, currExtension.name, currExtension.path, currExtension.enabled, this, _.logger);
                extensionsMap.set(currExtension.id, newExtension);
            }
        }
        _._priv_extensions = extensionsMap;
        return _._priv_extensions;
    }
    pub fn isIssuesEnabled(): JsVal {
        return _._priv_issuesEnabled;
    }
    /**
     * Browser Run session ID.
     * @public
     */
    pub fn sessionId(): JsVal {
        return _._priv_sessionId;
    }
}

export { CdpBrowser };
