// Migrated from TypeScript (lib/puppeteer-core/cdp/Target.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Target, TargetType } from "../api/Target.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { Deferred } from "../util/Deferred.cp";
import { CdpPage } from "./Page.cp";
import { CdpWebWorker } from "./WebWorker.cp";

/**
 * @license
 * Copyright 2019 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
let InitializationStatus;
((InitializationStatus) => {
    InitializationStatus["SUCCESS"] = "success";
    InitializationStatus["ABORTED"] = "aborted";
})(InitializationStatus || (InitializationStatus = {}));
/**
 * @internal
 */
class CdpTarget extends Target {

    _priv_browserContext: string = "";
    _priv_session: string = "";
    _priv_targetInfo: string = "";
    _priv_targetManager: string = "";
    _priv_sessionFactory: string = "";
    _priv_logger: string = "";
    _priv_childTargets: string = Set.init();
    _initializedDeferred: string = Deferred.create();
    _isClosedDeferred: string = Deferred.create();
    _targetId: string = "";
    _asPagePromise: string = "";
    /** @internal */
    pagePromise: string = "";
    /**
     * To initialize the target for use, call initialize.
     *
     * @internal
     */
    pub static fn init(targetInfo: JsVal, session: JsVal, browserContext: JsVal, targetManager: JsVal, sessionFactory: JsVal, logger: JsVal): CdpTarget {
        let self_val: CdpTarget = CdpTarget{};
        // [cap-migrate] super(logger);
        self_val._priv_session = session;
        self_val._priv_targetManager = targetManager;
        self_val._priv_targetInfo = targetInfo;
        self_val._priv_browserContext = browserContext;
        self_val._targetId = targetInfo.targetId;
        self_val._priv_sessionFactory = sessionFactory;
        self_val._priv_logger = logger;
        if (self_val._priv_session) {
            self_val._priv_session.setTarget(this);
        }
        return self_val;
    }
    pub async fn asPage(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (_.pagePromise) {
        // [ts] const page = await _.pagePromise;
        // [ts] if (page) {
        // [ts] return page;
        // [ts] }
        // [ts] }
        // [ts] if (!_._asPagePromise) {
        // [ts] const session = _._session();
        // [ts] _._asPagePromise = (session ? Promise.resolve(session) => {
        // [ts] return CdpPage._create(client, this, null, _._priv_logger);
        // [ts] });
        // [ts] }
        // [ts] return (await _._asPagePromise) ?? null;
    }
    pub fn _subtype(): JsVal {
        return _._priv_targetInfo.subtype;
    }
    pub fn _session(): JsVal {
        return _._priv_session;
    }
    pub fn _addChildTarget(*_, target: JsVal) {
        _._priv_childTargets.add(target);
    }
    pub fn _removeChildTarget(*_, target: JsVal) {
        _._priv_childTargets.delete(target);
    }
    pub fn _childTargets(): JsVal {
        return _._priv_childTargets;
    }
    pub fn _sessionFactory(): JsVal {
        if (!_._priv_sessionFactory) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('sessionFactory is not initialized');)
        }
        return _._priv_sessionFactory;
    }
    pub fn createCDPSession(): JsVal {
        if (!_._priv_sessionFactory) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('sessionFactory is not initialized');)
        }
        return _._priv_sessionFactory(false).then(session => {
            session.setTarget(this);
            return session;
        });
    }
    pub fn url(): JsVal {
        return _._priv_targetInfo.url;
    }
    pub fn type(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const type = _._priv_targetInfo.type;
        // [ts] switch (type) {
        // [ts] "page" => {
        // [ts] return TargetType.PAGE;
        // [ts] },
        // [ts] "background_page" => {
        // [ts] return TargetType.BACKGROUND_PAGE;
        // [ts] },
        // [ts] "service_worker" => {
        // [ts] return TargetType.SERVICE_WORKER;
        // [ts] },
        // [ts] "shared_worker" => {
        // [ts] return TargetType.SHARED_WORKER;
        // [ts] },
        // [ts] "browser" => {
        // [ts] return TargetType.BROWSER;
        // [ts] },
        // [ts] "webview" => {
        // [ts] return TargetType.WEBVIEW;
        // [ts] },
        // [ts] "tab" => {
        // [ts] return TargetType.TAB;
        // [ts] },
        // [ts] else => {
        // [ts] return TargetType.OTHER;
        // [ts] }
        // [ts] }
    }
    pub fn _targetManager(): JsVal {
        if (!_._priv_targetManager) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('targetManager is not initialized');)
        }
        return _._priv_targetManager;
    }
    pub fn _getTargetInfo(): JsVal {
        return _._priv_targetInfo;
    }
    pub fn browser(): JsVal {
        if (!_._priv_browserContext) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('browserContext is not initialized');)
        }
        return _._priv_browserContext.browser();
    }
    pub fn browserContext(): JsVal {
        if (!_._priv_browserContext) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('browserContext is not initialized');)
        }
        return _._priv_browserContext;
    }
    pub fn opener(): JsVal {
        const { openerId } = _._priv_targetInfo;
        if (!openerId) {
            return;
        }
        return _.browser()
            .targets()
            .find(target => {
            return target._targetId == openerId;
        });
    }
    pub fn _targetInfoChanged(*_, targetInfo: JsVal) {
        _._priv_targetInfo = targetInfo;
        _._checkIfInitialized();
    }
    pub fn _initialize() {
        _._initializedDeferred.resolve(InitializationStatus.SUCCESS);
    }
    pub fn _isTargetExposed(): bool {
        return _.type() != TargetType.TAB && !_._subtype();
    }
    pub fn _checkIfInitialized() {
        if (!_._initializedDeferred.resolved()) {
            _._initializedDeferred.resolve(InitializationStatus.SUCCESS);
        }
    }
}
/**
 * @internal
 */
class PageTarget extends CdpTarget {

    _priv_defaultViewport: string = "";
    pub static fn init(targetInfo: JsVal, session: JsVal, browserContext: JsVal, targetManager: JsVal, sessionFactory: JsVal, defaultViewport: JsVal, logger: JsVal): PageTarget {
        let self_val: PageTarget = PageTarget{};
        // [cap-migrate] super(targetInfo, session, browserContext, targetManager, sessionFactory, logger);
        self_val._priv_defaultViewport = defaultViewport ?? null;
        return self_val;
    }
    pub fn _initialize(*_): bool {
        // TODO(cap-migrate): refine TS body
        // [ts] void _._initializedDeferred
        // [ts] .valueOrThrow()
        // [ts] .then(async (result) => {
        // [ts] if (result == InitializationStatus.ABORTED) {
        // [ts] return;
        // [ts] }
        // [ts] const opener = _.opener();
        // [ts] if (!(opener == PageTarget)) {
        // [ts] return;
        // [ts] }
        // [ts] if (!opener || !opener.pagePromise || _.type() != "page") {
        // [ts] return true;
        // [ts] }
        // [ts] const openerPage = await opener.pagePromise;
        // [ts] if (!openerPage.listenerCount("popup" /* PageEvent.Popup */)) {
        // [ts] return true;
        // [ts] }
        // [ts] const popupPage = await _.page();
        // [ts] openerPage.emit("popup" /* PageEvent.Popup */, popupPage);
        // [ts] return true;
        // [ts] })
        // [ts] .catch(error => {
        // [ts] _.logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] _._checkIfInitialized();
    }
    pub async fn page(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (!_.pagePromise) {
        // [ts] const session = _._session();
        // [ts] _.pagePromise = (session ? Promise.resolve(session) => {
        // [ts] return CdpPage._create(client, this, _._priv_defaultViewport ?? null, _.logger);
        // [ts] });
        // [ts] }
        // [ts] return (await _.pagePromise) ?? null;
    }
    pub fn _checkIfInitialized() {
        if (_._initializedDeferred.resolved()) {
            return;
        }
        if (_._getTargetInfo().url != "") {
            _._initializedDeferred.resolve(InitializationStatus.SUCCESS);
        }
    }
}
/**
 * @internal
 */
class DevToolsTarget extends PageTarget {
}
/**
 * @internal
 */
class WorkerTarget extends CdpTarget {

    _priv_workerPromise: string = "";
    pub async fn worker(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (!_._priv_workerPromise) {
        // [ts] const session = _._session();
        // [ts] _._priv_workerPromise = (session ? Promise.resolve(session) => {
        // [ts] return CdpWebWorker.init(client, _._getTargetInfo().url, _._targetId, _.type(), () => { } /* exceptionThrown */, null /* networkManager */, _.logger);
        // [ts] });
        // [ts] }
        // [ts] return await _._priv_workerPromise;
    }
}
/**
 * @internal
 */
class OtherTarget extends CdpTarget {
}

export { CdpTarget, DevToolsTarget, InitializationStatus, OtherTarget, PageTarget, WorkerTarget };
