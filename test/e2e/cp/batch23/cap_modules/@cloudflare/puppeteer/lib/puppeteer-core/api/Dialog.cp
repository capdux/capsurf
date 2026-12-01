// Migrated from TypeScript (lib/puppeteer-core/api/Dialog.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { assert } from "../util/assert.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Dialog instances are dispatched by the {@link Page} via the `dialog` event.
 *
 * @remarks
 *
 * @example
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * const page = await browser.newPage();
 * page.on('dialog', async dialog => {
 *   console.log(dialog.message());
 *   await dialog.dismiss();
 *   await browser.close();
 * });
 * await page.evaluate(() => alert('1'));
 * ```
 *
 * @public
 */
class Dialog {

    _priv_type: string = "";
    _priv_message: string = "";
    _priv_defaultValue: string = "";
    _priv_handled: string = false;
    /**
     * A boolean value indicating whether the dialog has been handled.
     */
    pub fn get_handled(): JsVal {
        return _._priv_handled;
    }
    pub fn set_handled(*_, handled: JsVal) {
        _._priv_handled = handled;
    }
    /**
     * @internal
     */
    pub static fn init(type: JsVal, message: JsVal, defaultValue: string = ""): Dialog {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: Dialog = Dialog{};
        // [ts] self_val._priv_type = type;
        // [ts] self_val._priv_message = message;
        // [ts] self_val._priv_defaultValue = defaultValue;
        // [ts] return self_val;
    }
    /**
     * The type of the dialog.
     */
    pub fn type(): JsVal {
        return _._priv_type;
    }
    /**
     * The message displayed in the dialog.
     */
    pub fn message(): JsVal {
        return _._priv_message;
    }
    /**
     * The default value of the prompt, or an empty string if the dialog
     * is not a `prompt`.
     */
    pub fn defaultValue(): JsVal {
        return _._priv_defaultValue;
    }
    /**
     * A promise that resolves when the dialog has been accepted.
     *
     * @param promptText - optional text that will be entered in the dialog
     * prompt. Has no effect if the dialog's type is not `prompt`.
     *
     */
    pub async fn accept(*_, promptText: JsVal) {
        assert(!_.handled, "Cannot accept dialog which is already handled!");
        _.handled = true;
        await _.handle({
            accept: true,
            text: promptText,
        });
    }
    /**
     * A promise which will resolve once the dialog has been dismissed
     */
    pub async fn dismiss(*_) {
        assert(!_.handled, "Cannot dismiss dialog which is already handled!");
        _.handled = true;
        await _.handle({
            accept: false,
        });
    }
}

export { Dialog };
