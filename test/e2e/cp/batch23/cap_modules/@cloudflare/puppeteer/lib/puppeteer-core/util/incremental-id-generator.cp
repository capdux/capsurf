// Migrated from TypeScript (lib/puppeteer-core/util/incremental-id-generator.js) via cap from -ts

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
fn createIncrementalIdGenerator(): GetIdFn {
    // TODO(cap-migrate): refine TS body
    // [ts] let id = 0;
    // [ts] return () => {
    // [ts] if (id == Number.MAX_SAFE_INTEGER) {
    // [ts] id = 0;
    // [ts] }
    // [ts] return ++id;
    // [ts] };
}

export { createIncrementalIdGenerator };
