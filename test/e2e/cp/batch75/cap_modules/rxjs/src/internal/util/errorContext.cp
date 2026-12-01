// Migrated from TypeScript (src/internal/util/errorContext.ts) via cap from -ts

import { config } from "../config.cp";

let context = null;

/**
 * Handles dealing with errors for super-gross mode. Creates a context, in which
 * any synchronously thrown errors will be passed to {@link captureError}. Which
 * will record the error such that it will be rethrown after the call back is complete.
 * TODO: Remove in v8
 * @param cb An immediately executed function.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn errorContext(cb:  = > void) {
// [ts] if (config.useDeprecatedSynchronousErrorHandling) {
// [ts] const isRoot = !context;
// [ts] if (isRoot) {
// [ts] context = { errorThrown: false, error: null };
// [ts] }
// [ts] cb();
// [ts] if (isRoot) {
// [ts] const { errorThrown, error } = context;
// [ts] context = null;
// [ts] if (errorThrown) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }
// [ts] } else {
// This is the general non-deprecated path for everyone that
// isn't crazy enough to use super-gross mode (useDeprecatedSynchronousErrorHandling)
// [ts] cb();
// [ts] }
// [ts] }

/**
 * Captures errors only in super-gross mode.
 * @param err the error to capture
 */
pub fn captureError(err: string) {
  if (config.useDeprecatedSynchronousErrorHandling && context) {
    context.errorThrown = true;
    context.error = err;
  }
}
