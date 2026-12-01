// Migrated from TypeScript (src/internal/util/SequenceError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct SequenceError {}

pub struct SequenceErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (message: string): SequenceError;` -> move to trait/impl
}

/**
 * An error thrown when something is wrong with the sequence of
 * values arriving on the observable.
 *
 * @see {@link operators/single}
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const SequenceError: SequenceErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn SequenceErrorImpl(message: string) {
// [ts] _super(this);
// [ts] _.name = "SequenceError";
// [ts] _.message = message;
// [ts] }
// [ts] );
