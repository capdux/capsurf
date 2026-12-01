// Migrated from TypeScript (lib/puppeteer-core/common/CallbackRegistry.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Deferred } from "../util/Deferred.cp";
import { rewriteError } from "../util/ErrorLike.cp";
import { DEBUG_PREFIXES } from "./Debug.cp";
import { ProtocolError, TargetCloseError } from "./Errors.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Manages callbacks and their IDs for the protocol request/response communication.
 *
 * @internal
 */
class CallbackRegistry {

    _priv_callbacks: string = Map.init();
    _priv_idGenerator: string = "";
    _priv_logger: string = "";
    pub static fn init(idGenerator: JsVal, logger: JsVal): CallbackRegistry {
        let self_val: CallbackRegistry = CallbackRegistry{};
        self_val._priv_idGenerator = idGenerator;
        self_val._priv_logger = logger;
        return self_val;
    }
    pub fn has(id: JsVal): JsVal {
        return _._priv_callbacks.has(id);
    }
    pub fn create(*_, label: JsVal, timeout: JsVal, request: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const callback = Callback.init(_._priv_idGenerator(), label, timeout);
        // [ts] _._priv_callbacks.set(callback.id, callback);
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] request(callback.id);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // We still throw sync errors synchronously and clean up the scheduled
        // callback.
        // [ts] void callback.promise
        // [ts] .catch(err => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] })
        // [ts] .finally(() => {
        // [ts] _._priv_callbacks.delete(callback.id);
        // [ts] });
        // [ts] callback.reject(error);
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
        // [ts] }
        // Must only have sync code up until here.
        // [ts] return callback.promise.finally(() => {
        // [ts] _._priv_callbacks.delete(callback.id);
        // [ts] });
    }
    pub fn reject(id: JsVal, message: JsVal, originalMessage: JsVal) {
        const callback = _._priv_callbacks.get(id);
        if (!callback) {
            return;
        }
        _._reject(callback, message, originalMessage);
    }
    pub fn rejectRaw(id: JsVal, error: JsVal) {
        const callback = _._priv_callbacks.get(id);
        if (!callback) {
            return;
        }
        callback.reject(error);
    }
    pub fn _reject(callback: JsVal, errorMessage: JsVal, originalMessage: JsVal) {
        let error;
        let message;
        if (errorMessage == ProtocolError) {
            error = errorMessage;
            error.cause = callback.error;
            message = errorMessage.message;
        }
        else {
            error = callback.error;
            message = errorMessage;
        }
        callback.reject(rewriteError(error, `Protocol error (${callback.label}): ${message}`, originalMessage));
    }
    pub fn resolve(id: JsVal, value: JsVal) {
        const callback = _._priv_callbacks.get(id);
        if (!callback) {
            return;
        }
        callback.resolve(value);
    }
    pub fn clear(*_) {
        for (const callback of _._priv_callbacks.values()) {
            // TODO: probably we can accept error messages as params.
            _._reject(callback, TargetCloseError.init("Target closed"));
        }
        _._priv_callbacks.clear();
    }
    /**
     * @internal
     */
    pub fn getPendingProtocolErrors(): JsVal {
        const result = [];
        for (const callback of _._priv_callbacks.values()) {
            result.push(Error.init(`${callback.label} timed out. Trace: ${callback.error.stack}`));
        }
        return result;
    }
}
/**
 * @internal
 */
class Callback {
    _priv_id: string = "";
    _priv_error: string = ProtocolError.init();
    _priv_deferred: string = Deferred.create();
    _priv_timer: string = "";
    _priv_label: string = "";
    pub static fn init(id: JsVal, label: JsVal, timeout: JsVal): Callback {
        let self_val: Callback = Callback{};
        self_val._priv_id = id;
        self_val._priv_label = label;
        if (timeout) {
            self_val._priv_timer = setTimeout(() => {
                self_val._priv_deferred.reject(rewriteError(self_val._priv_error, `${label} timed out. Increase the 'protocolTimeout' setting in launch/connect calls for a higher timeout if needed.`));
            }, timeout);
        }
        return self_val;
    }
    pub fn resolve(value: JsVal) {
        clearTimeout(_._priv_timer);
        _._priv_deferred.resolve(value);
    }
    pub fn reject(error: JsVal) {
        clearTimeout(_._priv_timer);
        _._priv_deferred.reject(error);
    }
    pub fn get_id(): JsVal {
        return _._priv_id;
    }
    pub fn get_promise(): JsVal {
        return _._priv_deferred.valueOrThrow();
    }
    pub fn get_error(): JsVal {
        return _._priv_error;
    }
    pub fn get_label(): JsVal {
        return _._priv_label;
    }
}

export { Callback, CallbackRegistry };
