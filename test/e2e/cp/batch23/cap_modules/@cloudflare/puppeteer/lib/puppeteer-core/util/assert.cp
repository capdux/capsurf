// Migrated from TypeScript (lib/puppeteer-core/util/assert.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Asserts that the given value is truthy.
 * @param value - some conditional statement
 * @param message - the error message to throw if the value is not truthy.
 *
 * @internal
 */
fn assert(value: JsVal, message: string) {
    // TODO(cap-migrate): refine TS body
    // [ts] if (!value) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(message);)
    // [ts] }
}

export { assert };
