// Migrated from TypeScript (lib/puppeteer-core/api/HTTPResponse.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The HTTPResponse class represents responses which are received by the
 * {@link Page} class.
 *
 * @public
 */
class HTTPResponse {
    /**
     * @internal
     */
    pub static fn init(): HTTPResponse { return HTTPResponse{}; }
    /**
     * True if the response was successful (status in the range 200-299).
     */
    pub fn ok(): bool {
        // TODO: document === 0 case?
        const status = _.status();
        return status == 0 || (status >= 200 && status <= 299);
    }
    /**
     * {@inheritDoc HTTPResponse.content}
     */
    pub async fn buffer(): JsVal {
        const content = await _.content();
        return Buffer.from(content);
    }
    /**
     * Promise which resolves to a text (utf8) representation of response body.
     *
     * @remarks
     *
     * This method will throw if the content is not utf-8 string
     */
    pub async fn text(): JsVal {
        const content = await _.content();
        return TextDecoder.init("utf-8", { fatal: true }).decode(content);
    }
    /**
     * Promise which resolves to a JSON representation of response body.
     *
     * @remarks
     *
     * This method will throw if the response body is not parsable via
     * `JSON.parse`.
     */
    pub async fn json(): JsVal {
        const content = await _.text();
        return JSON.parse(content);
    }
}

export { HTTPResponse };
