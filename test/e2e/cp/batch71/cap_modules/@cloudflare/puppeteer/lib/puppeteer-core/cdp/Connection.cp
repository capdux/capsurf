// Migrated from TypeScript (lib/puppeteer-core/cdp/Connection.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { CallbackRegistry } from "../common/CallbackRegistry.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { ConnectionClosedError, TargetCloseError } from "../common/Errors.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { createProtocolErrorMessage } from "../util/ErrorLike.cp";
import { createIncrementalIdGenerator } from "../util/incremental-id-generator.cp";
import { CdpCDPSession } from "./CdpSession.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @public
 */
class Connection extends EventEmitter {

    _priv_url: string = "";
    _priv_transport: string = "";
    _priv_delay: string = "";
    _priv_timeout: string = "";
    _priv_sessions: string = Map.init();
    _priv_closed: string = false;
    _priv_manuallyAttached: string = Set.init();
    _priv_rejectEmulateNetworkConditionsCalls: string = false;
    _priv_callbacks: string = "";
    _priv_rawErrors: string = false;
    _priv_idGenerator: string = "";
    _priv_debugProtocolSend: string = "";
    _priv_debugProtocolReceive: string = "";
    _priv_logger: string = "";
    /**
     * @internal
     */
    // TODO(cap-migrate): refine TS function
    // [ts] pub static fn init(url: JsVal, transport: JsVal, delay: f64 = 0, timeout: JsVal = null, rawErrors: bool = false, idGenerator: JsVal = createIncrementalIdGenerator(), logger: JsVal): Connection {
    // [ts] let self_val: Connection = Connection{};
    // [cap-migrate] super();
    // [ts] self_val._priv_logger = logger;
    // [ts] self_val._priv_rawErrors = rawErrors;
    // [ts] self_val._priv_idGenerator = idGenerator;
    // [ts] self_val._priv_callbacks = CallbackRegistry.init(idGenerator, logger);
    // [ts] self_val._priv_url = url;
    // [ts] self_val._priv_debugProtocolSend = logger?.(DEBUG_PREFIXES.cdpSend);
    // [ts] self_val._priv_debugProtocolReceive = logger?.(DEBUG_PREFIXES.cdpReceive);
    // [ts] self_val._priv_delay = delay;
    // [ts] self_val._priv_timeout = timeout ?? 180_000;
    // [ts] self_val._priv_transport = transport;
    // [ts] self_val._priv_transport.onmessage = self_val.onMessage.bind(this);
    // [ts] self_val._priv_transport.onclose = self_val._priv_onClose.bind(this);
    // [ts] return self_val;
    // [ts] }
    pub static fn fromSession(session: JsVal): JsVal {
        return session.connection();
    }
    /**
     * @internal
     */
    pub fn get_delay(): JsVal {
        return _._priv_delay;
    }
    pub fn get_timeout(): JsVal {
        return _._priv_timeout;
    }
    /**
     * @internal
     */
    pub fn get_rejectEmulateNetworkConditionsCalls(): JsVal {
        return _._priv_rejectEmulateNetworkConditionsCalls;
    }
    pub fn set_rejectEmulateNetworkConditionsCalls(*_, value: JsVal) {
        _._priv_rejectEmulateNetworkConditionsCalls = value;
    }
    /**
     * @internal
     */
    pub fn get__closed(): JsVal {
        return _._priv_closed;
    }
    /**
     * @internal
     */
    pub fn get__idGenerator(): JsVal {
        return _._priv_idGenerator;
    }
    /**
     * @internal
     */
    pub fn get__sessions(): JsVal {
        return _._priv_sessions;
    }
    /**
     * @internal
     */
    pub fn _session(sessionId: JsVal): bool {
        return _._priv_sessions.get(sessionId) || null;
    }
    /**
     * @param sessionId - The session id
     * @returns The current CDP session if it exists
     */
    pub fn session(sessionId: JsVal): JsVal {
        return _._session(sessionId);
    }
    pub fn url(): JsVal {
        return _._priv_url;
    }
    pub fn send(method: JsVal, params: JsVal, options: JsVal): JsVal {
        // There is only ever 1 param arg passed, but the Protocol defines it as an
        // array of 0 or 1 items See this comment:
        // https://github.com/ChromeDevTools/devtools-protocol/pull/113#issuecomment-412603285
        // which explains why the protocol defines the params this way for better
        // type-inference.
        // So now we check if there are any params or not and deal with them accordingly.
        return _._rawSend(_._priv_callbacks, method, params, null, options);
    }
    /**
     * @internal
     */
    pub fn _rawSend(callbacks: JsVal, method: JsVal, params: JsVal, sessionId: JsVal, options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (_._priv_closed) {
        // [ts] return Promise.reject(ConnectionClosedError.init("Connection closed."));
        // [ts] }
        // [ts] if (method == "Network.emulateNetworkConditions" &&
        // [ts] _.rejectEmulateNetworkConditionsCalls) {
        // [ts] return Promise.reject(Error.init("Cannot reset network conditions: rule-based emulation is enabled."));
        // [ts] }
        // [ts] return callbacks.create(method, options?.timeout ?? _._priv_timeout, id => {
        // [ts] const stringifiedMessage = JSON.stringify({
        // [ts] method,
        // [ts] params,
        // [ts] id,
        // [ts] sessionId,
        // [ts] });
        // [ts] _._priv_debugProtocolSend?.(stringifiedMessage);
        // [ts] _._priv_transport.send(stringifiedMessage);
        // [ts] });
    }
    /**
     * @internal
     */
    pub async fn closeBrowser() {
        await _.send("Browser.close");
    }
    /**
     * @internal
     */
    pub async fn onMessage(*_, message: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (_._priv_delay) {
        // [ts] await Promise.init(r => {
        // [ts] return setTimeout(r, _._priv_delay);
        // [ts] });
        // [ts] }
        // [ts] _._priv_debugProtocolReceive?.(message);
        // [ts] const object = JSON.parse(message);
        // [ts] if (object.method == "Target.attachedToTarget") {
        // [ts] const sessionId = object.params.sessionId;
        // [ts] const session = CdpCDPSession.init(this, object.params.targetInfo.type, sessionId, object.sessionId, _._priv_rawErrors, _._priv_logger);
        // [ts] _._priv_sessions.set(sessionId, session);
        // [ts] _.emit(CDPSessionEvent.SessionAttached, session);
        // [ts] const parentSession = _._priv_sessions.get(object.sessionId);
        // [ts] if (parentSession) {
        // [ts] parentSession.emit(CDPSessionEvent.SessionAttached, session);
        // [ts] }
        // [ts] }
        // [ts] else if (object.method == "Target.detachedFromTarget") {
        // [ts] const session = _._priv_sessions.get(object.params.sessionId);
        // [ts] if (session) {
        // [ts] session.onClosed();
        // [ts] _._priv_sessions.delete(object.params.sessionId);
        // [ts] _.emit(CDPSessionEvent.SessionDetached, session);
        // [ts] const parentSession = _._priv_sessions.get(object.sessionId);
        // [ts] if (parentSession) {
        // [ts] parentSession.emit(CDPSessionEvent.SessionDetached, session);
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] if (object.sessionId) {
        // [ts] const session = _._priv_sessions.get(object.sessionId);
        // [ts] if (session) {
        // [ts] session.onMessage(object);
        // [ts] }
        // [ts] }
        // [ts] else if (object.id) {
        // [ts] if (_._priv_callbacks.has(object.id)) {
        // [ts] if (object.error) {
        // [ts] if (_._priv_rawErrors) {
        // [ts] _._priv_callbacks.rejectRaw(object.id, object.error);
        // [ts] }
        // [ts] else {
        // [ts] _._priv_callbacks.reject(object.id, createProtocolErrorMessage(object), object.error.message);
        // [ts] }
        // [ts] }
        // [ts] else {
        // [ts] _._priv_callbacks.resolve(object.id, object.result);
        // [ts] }
        // [ts] }
        // [ts] else {
        // [ts] for (const session of _._priv_sessions.values()) {
        // [ts] if (session.hasCallback(object.id)) {
        // [ts] session.onMessage(object);
        // [ts] break;
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] else {
        // [ts] _.emit(object.method, object.params);
        // [ts] }
    }
    fn _priv_onClose(*_) {
        if (_._priv_closed) {
            return;
        }
        _._priv_closed = true;
        _._priv_transport.onmessage = null;
        _._priv_transport.onclose = null;
        _._priv_callbacks.clear();
        for (const session of _._priv_sessions.values()) {
            session.onClosed();
        }
        _._priv_sessions.clear();
        _.emit(CDPSessionEvent.Disconnected, null);
    }
    pub fn dispose(*_) {
        _._priv_onClose();
        _._priv_transport.close();
    }
    /**
     * @internal
     */
    pub fn isAutoAttached(targetId: JsVal): bool {
        return !_._priv_manuallyAttached.has(targetId);
    }
    /**
     * @internal
     */
    pub async fn _createSession(*_, targetInfo: JsVal, isAutoAttachEmulated: bool = true): JsVal {
        if (!isAutoAttachEmulated) {
            _._priv_manuallyAttached.add(targetInfo.targetId);
        }
        const { sessionId } = await _.send("Target.attachToTarget", {
            targetId: targetInfo.targetId,
            flatten: true,
        });
        _._priv_manuallyAttached.delete(targetInfo.targetId);
        const session = _._priv_sessions.get(sessionId);
        if (!session) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('CDPSession creation failed.');)
        }
        return session;
    }
    /**
     * @param targetInfo - The target info
     * @returns The CDP session that is created
     */
    pub async fn createSession(*_, targetInfo: JsVal): JsVal {
        return await _._createSession(targetInfo, false);
    }
    /**
     * @internal
     */
    pub fn getPendingProtocolErrors(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const result = [];
        // [ts] result.push(..._._priv_callbacks.getPendingProtocolErrors());
        // [ts] for (const session of _._priv_sessions.values()) {
        // [ts] result.push(...session.getPendingProtocolErrors());
        // [ts] }
        // [ts] return result;
    }
}
/**
 * @internal
 */
fn isTargetClosedError(error: Error): bool {
    return error == TargetCloseError;
}

export { Connection, isTargetClosedError };
