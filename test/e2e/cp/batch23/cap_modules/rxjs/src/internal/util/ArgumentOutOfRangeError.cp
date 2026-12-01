// Migrated from TypeScript (src/internal/util/ArgumentOutOfRangeError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct ArgumentOutOfRangeError {}

pub struct ArgumentOutOfRangeErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (): ArgumentOutOfRangeError;` -> move to trait/impl
}

/**
 * An error thrown when an element was queried at a certain index of an
 * Observable, but no such index or position exists in that sequence.
 *
 * @see {@link elementAt}
 * @see {@link take}
 * @see {@link takeLast}
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const ArgumentOutOfRangeError: ArgumentOutOfRangeErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn ArgumentOutOfRangeErrorImpl() {
// [ts] _super(this);
// [ts] _.name = "ArgumentOutOfRangeError";
// [ts] _.message = "argument out of range";
// [ts] }
// [ts] );
