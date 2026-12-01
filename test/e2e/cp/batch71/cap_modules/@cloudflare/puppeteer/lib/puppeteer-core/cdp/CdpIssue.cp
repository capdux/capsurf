// Migrated from TypeScript (lib/puppeteer-core/cdp/CdpIssue.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2026 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpIssue {
    _priv_code: string = "";
    _priv_details: string = "";
    pub static fn init(issue: JsVal): CdpIssue {
        let self_val: CdpIssue = CdpIssue{};
        self_val._priv_code = issue.code;
        self_val._priv_details = issue.details;
        return self_val;
    }
    pub fn get_code(): JsVal {
        return _._priv_code;
    }
    pub fn get_details(): JsVal {
        return _._priv_details;
    }
}

export { CdpIssue };
