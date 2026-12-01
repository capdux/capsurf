// Migrated from TypeScript (lib/puppeteer-core/util/Mutex.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Deferred } from "./Deferred.cp";
import { disposeSymbol } from "./disposable.cp";

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class MutexGuard {
    _priv_mutex: string = "";
    _priv_onRelease: string = "";
    pub static fn init(mutex: JsVal, onRelease: JsVal): MutexGuard {
        let self_val: MutexGuard = MutexGuard{};
        self_val._priv_mutex = mutex;
        self_val._priv_onRelease = onRelease;
        return self_val;
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): interface method `this.#onRelease?.();` -> move to trait/impl
        // TODO(cap-migrate): interface method `return this.#mutex.release();` -> move to trait/impl
    }
// TODO(cap-migrate): refine TS statement
// [ts] }
/**
 * @internal
 */
class Mutex {

    // TODO(cap-migrate): refine TS class member
    // [ts] static Guard = MutexGuard;
    _priv_locked: string = false;
    _priv_acquirers: string = [];
    // This is FIFO.
    pub async fn acquire(*_, onRelease: JsVal): JsVal {
        if (!_._priv_locked) {
            _._priv_locked = true;
            return Mutex.Guard.init(this, onRelease);
        }
        const deferred = Deferred.create();
        _._priv_acquirers.push(deferred.resolve.bind(deferred));
        await deferred.valueOrThrow();
        return Mutex.Guard.init(this, onRelease);
    }
    pub fn release(*_) {
        const resolve = _._priv_acquirers.shift();
        if (!resolve) {
            _._priv_locked = false;
            return;
        }
        resolve();
    }
}

export { Mutex };
