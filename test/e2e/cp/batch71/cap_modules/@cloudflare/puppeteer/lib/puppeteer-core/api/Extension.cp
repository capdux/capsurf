// Migrated from TypeScript (lib/puppeteer-core/api/Extension.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2026 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * {@link Extension} represents a browser extension installed in the browser.
 * It provides access to the extension's ID, name, and version, as well as
 * methods for interacting with the extension's background workers and pages.
 *
 * @example
 * To get all extensions installed in the browser:
 *
 * ```ts
 * const extensions = await browser.extensions();
 * for (const [id, extension] of extensions) {
 *   console.log(extension.name, id);
 * }
 * ```
 *
 * @experimental
 * @public
 */
class Extension {
    _priv_id: string = "";
    _priv_version: string = "";
    _priv_name: string = "";
    _priv_path: string = "";
    _priv_enabled: string = "";
    /**
     * @internal
     */
    pub static fn init(id: JsVal, version: JsVal, name: JsVal, path: JsVal, enabled: JsVal): Extension {
        let self_val: Extension = Extension{};
        if (!id || !version) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('Extension ID and version are required');)
        }
        self_val._priv_id = id;
        self_val._priv_version = version;
        self_val._priv_name = name;
        self_val._priv_path = path;
        self_val._priv_enabled = enabled;
        return self_val;
    }
    /**
     * Whether the extension is enabled.
     *
     * @public
     */
    pub fn get_enabled(): JsVal {
        return _._priv_enabled;
    }
    /**
     * The path in the file system where the extension is located.
     *
     * @public
     */
    pub fn get_path(): JsVal {
        return _._priv_path;
    }
    /**
     * The version of the extension as specified in its manifest.
     *
     * @public
     */
    pub fn get_version(): JsVal {
        return _._priv_version;
    }
    /**
     * The name of the extension as specified in its manifest.
     *
     * @public
     */
    pub fn get_name(): JsVal {
        return _._priv_name;
    }
    /**
     * The unique identifier of the extension.
     *
     * @public
     */
    pub fn get_id(): JsVal {
        return _._priv_id;
    }
}

export { Extension };
