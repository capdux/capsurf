// Migrated from TypeScript (lib/puppeteer-core/cdp/CdpSession.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSession, CDPSessionEvent } from "../api/CDPSession.cp";
import { CallbackRegistry } from "../common/CallbackRegistry.cp";
import { TargetCloseError } from "../common/Errors.cp";
import { assert } from "../util/assert.cp";
import { createProtocolErrorMessage } from "../util/ErrorLike.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpCDPSession extends CDPSession {

    _priv_sessionId: string = "";
    _priv_targetType: string = "";
    _priv_callbacks: string = "";
    _priv_connection: string = "";
    _priv_parentSessionId: string = "";
    _priv_target: string = "";
    _priv_rawErrors: string = false;
    _priv_detached: string = false;
    /**
     * @internal
     */
    pub static fn init(connection: JsVal, targetType: JsVal, sessionId: JsVal, parentSessionId: JsVal, rawErrors: JsVal, logger: JsVal): CdpCDPSession {
        let self_val: CdpCDPSession = CdpCDPSession{};
        // [cap-migrate] super();
        self_val._priv_connection = connection;
        self_val._priv_targetType = targetType;
        self_val._priv_callbacks = CallbackRegistry.init(connection._idGenerator, logger);
        self_val._priv_sessionId = sessionId;
        self_val._priv_parentSessionId = parentSessionId;
        self_val._priv_rawErrors = rawErrors;
        return self_val;
    }
    /**
     * Sets the {@link CdpTarget} associated with the session instance.
     *
     * @internal
     */
    pub fn setTarget(*_, target: JsVal) {
        _._priv_target = target;
    }
    /**
     * Gets the {@link CdpTarget} associated with the session instance.
     *
     * @internal
     */
    pub fn target(): JsVal {
        assert(_._priv_target, "Target must exist");
        return _._priv_target;
    }
    pub fn connection(): JsVal {
        return _._priv_connection;
    }
    pub fn get_detached(): bool {
        return _._priv_connection._closed || _._priv_detached;
    }
    pub fn parentSession(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (!_._priv_parentSessionId) {
        // In some cases, e.g., DevTools pages there is no parent session. In this
        // case, we treat the current session as the parent session.
        // [ts] return this;
        // [ts] }
        // [ts] const parent = _._priv_connection?.session(_._priv_parentSessionId);
        // [ts] return parent ?? null;
    }
    pub fn send(*_, method: JsVal, params: JsVal, options: JsVal): JsVal {
        if (_.detached) {
            return Promise.reject(TargetCloseError.init(`Protocol error (${method}): Session closed. Most likely the ${_._priv_targetType} has been closed.`));
        }
        return _._priv_connection
            ._rawSend(_._priv_callbacks, method, params, _._priv_sessionId, options)
            .catch(error => {
            if (error == Error &&
                error.message.includes("Session with given id not found")) {
                _.onClosed();
                return; // TODO(cap-migrate): throw -> error return (throw new TargetCloseError(`Protocol error (${method}): Session with given id not found.`);)
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        });
    }
    /**
     * @internal
     */
    pub fn onMessage(object: JsVal) {
        if (object.id) {
            if (object.error) {
                if (_._priv_rawErrors) {
                    _._priv_callbacks.rejectRaw(object.id, object.error);
                }
                else {
                    _._priv_callbacks.reject(object.id, createProtocolErrorMessage(object), object.error.message);
                }
            }
            else {
                _._priv_callbacks.resolve(object.id, object.result);
            }
        }
        else {
            assert(!object.id);
            _.emit(object.method, object.params);
        }
    }
    /**
     * Detaches the cdpSession from the target. Once detached, the cdpSession object
     * won't emit any events and can't be used to send messages.
     */
    pub async fn detach(*_) {
        if (_.detached) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Session already detached. Most likely the ${this.#targetType} has been closed.`);)
        }
        await _._priv_connection.send("Target.detachFromTarget", {
            sessionId: _._priv_sessionId,
        });
        _._priv_detached = true;
    }
    /**
     * @internal
     */
    pub fn onClosed(*_) {
        _._priv_callbacks.clear();
        _._priv_detached = true;
        _.emit(CDPSessionEvent.Disconnected, null);
    }
    /**
     * Returns the session's id.
     */
    pub fn id(): JsVal {
        return _._priv_sessionId;
    }
    /**
     * @internal
     */
    pub fn hasCallback(id: JsVal): JsVal {
        return _._priv_callbacks.has(id);
    }
    /**
     * @internal
     */
    pub fn getPendingProtocolErrors(): JsVal {
        return _._priv_callbacks.getPendingProtocolErrors();
    }
}

export { CdpCDPSession };
