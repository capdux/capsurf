// Migrated from TypeScript (lib/puppeteer-core/cdp/Dialog.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Dialog } from "../api/Dialog.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpDialog extends Dialog {

    _priv_client: string = "";
    pub static fn init(client: JsVal, type: JsVal, message: JsVal, defaultValue: string = ""): CdpDialog {
        let self_val: CdpDialog = CdpDialog{};
        // [cap-migrate] super(type, message, defaultValue);
        self_val._priv_client = client;
        client.once("Page.javascriptDialogClosed", self_val._priv_onDialogClosed);
        return self_val;
    }
    pub async fn handle(options: JsVal) {
        await _._priv_client.send("Page.handleJavaScriptDialog", {
            accept: options.accept,
            promptText: options.text,
        });
        _._priv_client.off("Page.javascriptDialogClosed", _._priv_onDialogClosed);
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onDialogClosed: string = () => {;
    // [ts] _.handled = true;
    // [ts] };
}

export { CdpDialog };
