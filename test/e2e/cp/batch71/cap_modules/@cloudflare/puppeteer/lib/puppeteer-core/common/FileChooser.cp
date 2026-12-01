// Migrated from TypeScript (lib/puppeteer-core/common/FileChooser.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { assert } from "../util/assert.cp";

/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * File choosers let you react to the page requesting for a file.
 *
 * @remarks
 * `FileChooser` instances are returned via the {@link Page.waitForFileChooser} method.
 *
 * In browsers, only one file chooser can be opened at a time.
 * All file choosers must be accepted or canceled. Not doing so will prevent
 * subsequent file choosers from appearing.
 *
 * @example
 *
 * ```ts
 * const [fileChooser] = await Promise.all([
 *   page.waitForFileChooser(),
 *   page.click('#upload-file-button'), // some button that triggers file selection
 * ]);
 * await fileChooser.accept(['/tmp/myfile.pdf']);
 * ```
 *
 * @public
 */
class FileChooser {

    _priv_element: string = "";
    _priv_multiple: string = "";
    _priv_handled: string = false;
    /**
     * @internal
     */
    pub static fn init(element: JsVal, multiple: JsVal): FileChooser {
        let self_val: FileChooser = FileChooser{};
        self_val._priv_element = element;
        self_val._priv_multiple = multiple;
        return self_val;
    }
    /**
     * Whether file chooser allow for
     * {@link https://developer.mozilla.org/en-US/docs/Web/HTML/Element/input/file#attr-multiple | multiple}
     * file selection.
     */
    pub fn isMultiple(): JsVal {
        return _._priv_multiple;
    }
    /**
     * Accept the file chooser request with the given file paths.
     *
     * @remarks This will not validate whether the file paths exists. Also, if a
     * path is relative, then it is resolved against the
     * {@link https://nodejs.org/api/process.html#process_process_cwd | current working directory}.
     * For locals script connecting to remote chrome environments, paths must be
     * absolute.
     */
    pub async fn accept(*_, paths: JsVal) {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(!_._priv_handled, "Cannot accept FileChooser which is already handled!");
        // [ts] _._priv_handled = true;
        // [ts] await _._priv_element.uploadFile(...paths);
    }
    /**
     * Closes the file chooser without selecting any files.
     */
    pub async fn cancel(*_) {
        assert(!_._priv_handled, "Cannot cancel FileChooser which is already handled!");
        _._priv_handled = true;
        // XXX: These events should converted to trusted events. Perhaps do this
        // in `DOM.setFileInputFiles`?
        await _._priv_element.evaluate(element => {
            element.dispatchEvent(Event.init("cancel", { bubbles: true }));
        });
    }
}

export { FileChooser };
