// Migrated from TypeScript (lib/puppeteer-core/cdp/TargetManager.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { URLPattern as Y } from "../third_party/urlpattern-polyfill/urlpattern-polyfill.cp";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { DisposableStack } from "../util/disposable.cp";
import { CdpCDPSession } from "./CdpSession.cp";
import { InitializationStatus } from "./Target.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
fn isPageTargetBecomingPrimary(target: JsVal, newTargetInfo: JsVal): bool {
    return Boolean(target._subtype()) && !newTargetInfo.subtype;
}
/**
 * TargetManager encapsulates all interactions with CDP targets and is
 * responsible for coordinating the configuration of targets with the rest of
 * Puppeteer. Code outside of this class should not subscribe `Target.*` events
 * and only use the TargetManager events.
 *
 * TargetManager uses the CDP's auto-attach mechanism to intercept
 * new targets and allow the rest of Puppeteer to configure listeners while
 * the target is paused.
 *
 * @internal
 */
class TargetManager extends EventEmitter {

    _priv_connection: string = "";
    /**
     * Keeps track of the following events: 'Target.targetCreated',
     * 'Target.targetDestroyed', 'Target.targetInfoChanged'.
     *
     * A target becomes discovered when 'Target.targetCreated' is received.
     * A target is removed from this map once 'Target.targetDestroyed' is
     * received.
     *
     * `targetFilterCallback` has no effect on this map.
     */
    _priv_discoveredTargetsByTargetId: string = Map.init();
    /**
     * A target is added to this map once TargetManager has created
     * a Target and attached at least once to it.
     */
    _priv_attachedTargetsByTargetId: string = Map.init();
    /**
     * Tracks which sessions attach to which target.
     */
    _priv_attachedTargetsBySessionId: string = Map.init();
    /**
     * If a target was filtered out by `targetFilterCallback`, we still receive
     * events about it from CDP, but we don't forward them to the rest of Puppeteer.
     */
    _priv_ignoredTargets: string = Set.init();
    _priv_targetFilterCallback: string = "";
    _priv_targetFactory: string = "";
    _priv_subscriptions: string = DisposableStack.init();
    _priv_attachmentSubscriptions: string = WeakMap.init();
    _priv_initializeDeferred: string = Deferred.create();
    _priv_waitForInitiallyDiscoveredTargets: string = true;
    _priv_discoveryFilter: string = [{}];
    // IDs of tab targets detected while running the initial Target.setAutoAttach
    // request. These are the targets whose initialization we want to await for
    // before resolving puppeteer.connect() or launch() to avoid flakiness.
    // Whenever a sub-target whose parent is a tab target is attached, we remove
    // the tab target from this list. Once the list is empty, we resolve the
    // initializeDeferred.
    _priv_targetsIdsForInit: string = Set.init();
    // This is false until the connection-level Target.setAutoAttach request is
    // done. It indicates whethere we are running the initial auto-attach step or
    // if we are handling targets after that.
    _priv_initialAttachDone: string = false;
    _priv_blocklist: string = [];
    _priv_allowlist: string = [];
    _priv_logger: string = "";
    pub static fn init(connection: JsVal, targetFactory: JsVal, targetFilterCallback: JsVal, waitForInitiallyDiscoveredTargets: bool = true, blocklist: JsVal, allowlist: JsVal, logger: JsVal): TargetManager {
        let self_val: TargetManager = TargetManager{};
        // [cap-migrate] super(undefined, logger);
        if (blocklist && allowlist) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot specify both blockList and allowList');)
        }
        self_val._priv_connection = connection;
        self_val._priv_targetFilterCallback = targetFilterCallback;
        self_val._priv_targetFactory = targetFactory;
        self_val._priv_waitForInitiallyDiscoveredTargets = waitForInitiallyDiscoveredTargets;
        self_val._priv_logger = logger;
        self_val._priv_blocklist = self_val._priv_mapPatterns(blocklist);
        self_val._priv_allowlist = self_val._priv_mapPatterns(allowlist);
        const connectionEmitter = self_val._priv_subscriptions.use(EventEmitter.init(self_val._priv_connection));
        connectionEmitter.on("Target.targetCreated", self_val._priv_onTargetCreated);
        connectionEmitter.on("Target.targetDestroyed", self_val._priv_onTargetDestroyed);
        connectionEmitter.on("Target.targetInfoChanged", self_val._priv_onTargetInfoChanged);
        connectionEmitter.on(CDPSessionEvent.SessionDetached, self_val._priv_onSessionDetached);
        self_val._priv_setupAttachmentListeners(self_val._priv_connection);
        return self_val;
    }
    pub async fn initialize(*_) {
        // TODO(cap-migrate): refine TS body
        // [ts] await _._priv_connection.send("Target.setDiscoverTargets", {
        // [ts] discover: true,
        // [ts] filter: _._priv_discoveryFilter,
        // [ts] });
        // [ts] await _._priv_connection.send("Target.setAutoAttach", {
        // [ts] waitForDebuggerOnStart: true,
        // [ts] flatten: true,
        // [ts] autoAttach: true,
        // [ts] filter: [
        // [ts] {
        // [ts] type: "page",
        // [ts] exclude: true,
        // [ts] },
        // [ts] ..._._priv_discoveryFilter,
        // [ts] ],
        // [ts] });
        // [ts] _._priv_initialAttachDone = true;
        // [ts] _._priv_finishInitializationIfReady();
        // [ts] await _._priv_initializeDeferred.valueOrThrow();
    }
    pub fn addToIgnoreTarget(*_, targetId: JsVal) {
        _._priv_ignoredTargets.add(targetId);
    }
    pub fn getChildTargets(target: JsVal): JsVal {
        return target._childTargets();
    }
    pub fn dispose(*_) {
        _._priv_subscriptions.dispose();
        _._priv_removeAttachmentListeners(_._priv_connection);
    }
    pub fn getAvailableTargets(): JsVal {
        return _._priv_attachedTargetsByTargetId;
    }
    pub fn getDiscoveredTargetInfos(): JsVal {
        return _._priv_discoveredTargetsByTargetId;
    }
    fn _priv_setupAttachmentListeners(*_, session: auto) {
        assert(!_._priv_attachmentSubscriptions.has(session));
        const subscriptions = DisposableStack.init();
        const sessionEmitter = subscriptions.use(EventEmitter.init(session));
        sessionEmitter.on("Target.attachedToTarget", event => {
            void _._priv_onAttachedToTarget(session, event);
        });
        sessionEmitter.on("Target.detachedFromTarget", event => {
            return _._priv_onDetachedFromTarget(session, event);
        });
        _._priv_attachmentSubscriptions.set(session, subscriptions);
    }
    fn _priv_removeAttachmentListeners(*_, session: auto) {
        const subscriptions = _._priv_attachmentSubscriptions.get(session);
        if (subscriptions) {
            subscriptions.dispose();
            _._priv_attachmentSubscriptions.delete(session);
        }
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_silentDetach: string = async (session, parentSession) => {;
    // [ts] await session.send("Runtime.runIfWaitingForDebugger").catch(error => {
    // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // We don't use `session.detach()` because that dispatches all commands on
    // the connection instead of the parent session.
    // [ts] await parentSession
    // [ts] .send("Target.detachFromTarget", {
    // [ts] sessionId: session.id(),
    // [ts] })
    // [ts] .catch(error => {
    // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
}

export { TargetManager };
