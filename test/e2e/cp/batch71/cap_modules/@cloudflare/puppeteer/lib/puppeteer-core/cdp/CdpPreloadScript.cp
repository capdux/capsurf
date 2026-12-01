// Migrated from TypeScript (lib/puppeteer-core/cdp/CdpPreloadScript.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpPreloadScript {
    /**
     * This is the ID of the preload script returned by
     * Page.addScriptToEvaluateOnNewDocument in the main frame.
     *
     * Sub-frames would get a different CDP ID because
     * addScriptToEvaluateOnNewDocument is called for each subframe. But
     * users only see this ID and subframe IDs are internal to Puppeteer.
     */
    _priv_id: string = "";
    _priv_source: string = "";
    _priv_frameToId: string = WeakMap.init();
    pub static fn init(mainFrame: JsVal, id: JsVal, source: JsVal): CdpPreloadScript {
        let self_val: CdpPreloadScript = CdpPreloadScript{};
        self_val._priv_id = id;
        self_val._priv_source = source;
        self_val._priv_frameToId.set(mainFrame, id);
        return self_val;
    }
    pub fn get_id(): JsVal {
        return _._priv_id;
    }
    pub fn get_source(): JsVal {
        return _._priv_source;
    }
    pub fn getIdForFrame(frame: JsVal): JsVal {
        return _._priv_frameToId.get(frame);
    }
    pub fn setIdForFrame(*_, frame: JsVal, identifier: JsVal) {
        _._priv_frameToId.set(frame, identifier);
    }
}

export { CdpPreloadScript };
