// Migrated from TypeScript (src/internal/util/NotFoundError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct NotFoundError {}

pub struct NotFoundErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (message: string): NotFoundError;` -> move to trait/impl
}

/**
 * An error thrown when a value or values are missing from an
 * observable sequence.
 *
 * @see {@link operators/single}
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const NotFoundError: NotFoundErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn NotFoundErrorImpl(message: string) {
// [ts] _super(this);
// [ts] _.name = "NotFoundError";
// [ts] _.message = message;
// [ts] }
// [ts] );
