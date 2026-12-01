// Migrated from TypeScript (src/internal/util/EmptyError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct EmptyError {}

pub struct EmptyErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (): EmptyError;` -> move to trait/impl
}

/**
 * An error thrown when an Observable or a sequence was queried but has no
 * elements.
 *
 * @see {@link first}
 * @see {@link last}
 * @see {@link single}
 * @see {@link firstValueFrom}
 * @see {@link lastValueFrom}
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const EmptyError: EmptyErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn EmptyErrorImpl() {
// [ts] _super(this);
// [ts] _.name = "EmptyError";
// [ts] _.message = "no elements in sequence";
// [ts] }
// [ts] );
