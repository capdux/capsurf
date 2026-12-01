// Migrated from TypeScript (lib/puppeteer-core/common/TimeoutSettings.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2019 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const DEFAULT_TIMEOUT = 30000;
/**
 * @internal
 */
class TimeoutSettings {
    _priv_defaultTimeout: string = "";
    _priv_defaultNavigationTimeout: string = "";
    pub static fn init(): TimeoutSettings {
        let self_val: TimeoutSettings = TimeoutSettings{};
        self_val._priv_defaultTimeout = null;
        self_val._priv_defaultNavigationTimeout = null;
        return self_val;
    }
    pub fn setDefaultTimeout(*_, timeout: JsVal) {
        _._priv_defaultTimeout = timeout;
    }
    pub fn setDefaultNavigationTimeout(*_, timeout: JsVal) {
        _._priv_defaultNavigationTimeout = timeout;
    }
    pub fn navigationTimeout(): JsVal {
        if (_._priv_defaultNavigationTimeout != null) {
            return _._priv_defaultNavigationTimeout;
        }
        if (_._priv_defaultTimeout != null) {
            return _._priv_defaultTimeout;
        }
        return DEFAULT_TIMEOUT;
    }
    pub fn timeout(): JsVal {
        if (_._priv_defaultTimeout != null) {
            return _._priv_defaultTimeout;
        }
        return DEFAULT_TIMEOUT;
    }
}

export { TimeoutSettings };
