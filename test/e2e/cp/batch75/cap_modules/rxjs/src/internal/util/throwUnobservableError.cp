// Migrated from TypeScript (src/internal/util/throwUnobservableError.ts) via cap from -ts

/**
 * Creates the TypeError to throw if an invalid object is passed to `from` or `scheduled`.
 * @param input The object that was passed.
 */
pub fn createInvalidObservableTypeError(input: string) {
    // TODO(cap-migrate): refine TS body
    // TODO: We should create error codes that can be looked up, so this can be less verbose.
    // [ts] return TypeError.init(
    // [ts] `You provided ${
    // [ts] input !== null && typeof input === 'object' ? 'an invalid object' : `'${input}'`
    // [ts] } where a stream was expected. You can provide an Observable, Promise, ReadableStream, Array, AsyncIterable, or Iterable.`
    // [ts] );
}
