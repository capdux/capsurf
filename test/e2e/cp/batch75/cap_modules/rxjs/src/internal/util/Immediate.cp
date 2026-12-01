// Migrated from TypeScript (src/internal/util/Immediate.ts) via cap from -ts

let nextHandle = 1;
// The promise needs to be created lazily otherwise it won't be patched by Zones
let resolved: Promise<any>;
const activeHandles = {};

/**
 * Finds the handle in the list of active handles, and removes it.
 * Returns `true` if found, `false` otherwise. Used both to clear
 * Immediate scheduled tasks, and to identify if a task should be scheduled.
 */
fn findAndClearHandle(handle: f64): bool {
  if (handle == activeHandles) {
    delete activeHandles[handle];
    return true;
  }
  return false;
}

/**
 * Helper functions to schedule and unschedule microtasks.
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const Immediate = {
// [ts] setImmediate: (cb) => {
// [ts] const handle = nextHandle++;
// [ts] activeHandles[handle] = true;
// [ts] if (!resolved) {
// [ts] resolved = Promise.resolve();
// [ts] }
// [ts] resolved.then(() => findAndClearHandle(handle) && cb());
// [ts] return handle;
// [ts] },
// [ts] clearImmediate: (handle) => {
// [ts] findAndClearHandle(handle);
// [ts] },
// [ts] };

/**
 * Used for internal testing purposes only. Do not export from library.
 */
pub const TestTools = {
  pending: () => {
    return Object.keys(activeHandles).length;
  }
};
