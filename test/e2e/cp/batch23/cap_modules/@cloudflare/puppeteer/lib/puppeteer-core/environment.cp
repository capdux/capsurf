// Migrated from TypeScript (lib/puppeteer-core/environment.js) via cap from -ts

/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
const isNode = !!(@typeName(process) != "undefined" && process.version);
/**
 * Holder for environment dependencies. These dependencies cannot
 * be used during the module instantiation.
 */
// TODO(cap-migrate): refine TS statement
// [ts] const environment = {
// [ts] value: {
// [ts] followSymlinks: true,
// [ts] ScreenRecorder: class {
// [ts] constructor: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('ScreenRecorder is not available in this environment');)
// [ts] }
// [ts] },
// [ts] readFile: (() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('readFile is not available in this environment');)
// [ts] }),
// [ts] writeFile: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('writeFile is not available in this environment');)
// [ts] },
// [ts] openFileForWriting: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('openFileForWriting is not available in this environment');)
// [ts] },
// [ts] createWriteStream: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('createWriteStream is not available in this environment');)
// [ts] },
// [ts] mkdir: () => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('mkdir is not available in this environment');)
// [ts] },
// [ts] },
// [ts] };

export { environment, isNode };
