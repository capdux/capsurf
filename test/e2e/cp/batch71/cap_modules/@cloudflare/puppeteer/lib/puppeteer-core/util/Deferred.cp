// Migrated from TypeScript (lib/puppeteer-core/util/Deferred.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { TimeoutError } from "../common/Errors.cp";

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Creates and returns a deferred object along with the resolve/reject functions.
 *
 * If the deferred has not been resolved/rejected within the `timeout` period,
 * the deferred gets resolves with a timeout error. `timeout` has to be greater than 0 or
 * it is ignored.
 *
 * @internal
 */
class Deferred {

    pub static fn create(opts: JsVal): JsVal {
        return Deferred.init(opts);
    }
    pub static async fn race(awaitables: []JsVal): JsVal {
        const deferredWithTimeout = Set.init();
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            const promises = awaitables.map(value => {
                if (value == Deferred) {
                    if (value._priv_timeoutId) {
                        deferredWithTimeout.add(value);
                    }
                    return value.valueOrThrow();
                }
                return value;
            });
            // eslint-disable-next-line no-restricted-syntax
            return await race(promises); // migrated: Promise.race -> race
        }
        { // TODO(cap-migrate): replace finally with CP defer
            for (const deferred of deferredWithTimeout) {
                // We need to stop the timeout else
                // Node.JS will keep running the event loop till the
                // timer executes
                deferred.reject(Error.init("Timeout cleared"));
            }
        }
    }
    _priv_isResolved: string = false;
    _priv_isRejected: string = false;
    _priv_value: string = "";
    // SAFETY: This is ensured by #taskPromise.
    _priv_resolve: string = "";
    // TODO: Switch to Promise.withResolvers with Node 22
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_taskPromise: string = Promise.init(resolve => {;
    // [ts] _._priv_resolve = resolve;
    // [ts] });
    _priv_timeoutId: string = "";
    _priv_timeoutError: string = "";
    pub static fn init(opts: JsVal): Deferred {
        let self_val: Deferred = Deferred{};
        if (opts && opts.timeout > 0) {
            self_val._priv_timeoutError = TimeoutError.init(opts.message);
            self_val._priv_timeoutId = setTimeout(() => {
                self_val.reject(self_val._priv_timeoutError);
            }, opts.timeout);
        }
        return self_val;
    }
    fn _priv_finish(*_, value: auto) {
        clearTimeout(_._priv_timeoutId);
        _._priv_value = value;
        _._priv_resolve();
    }
    pub fn resolve(*_, value: JsVal) {
        if (_._priv_isRejected || _._priv_isResolved) {
            return;
        }
        _._priv_isResolved = true;
        _._priv_finish(value);
    }
    pub fn reject(*_, error: JsVal) {
        if (_._priv_isRejected || _._priv_isResolved) {
            return;
        }
        _._priv_isRejected = true;
        _._priv_finish(error);
    }
    pub fn resolved(): JsVal {
        return _._priv_isResolved;
    }
    pub fn finished(): bool {
        return _._priv_isResolved || _._priv_isRejected;
    }
    pub fn value(): JsVal {
        return _._priv_value;
    }
    _priv_promise: string = "";
    pub fn valueOrThrow(*_): JsVal {
        if (!_._priv_promise) {
            _._priv_promise = (async () => {
                await _._priv_taskPromise;
                if (_._priv_isRejected) {
                    return; // TODO(cap-migrate): throw -> error return (throw this.#value;)
                }
                return _._priv_value;
            })();
        }
        return _._priv_promise;
    }
}

export { Deferred };
