// Migrated from TypeScript (src/internal/operators/zip.ts) via cap from -ts

import { zip as zipStatic } from "../observable/zip.cp";
import { ObservableInput, ObservableInputTuple, OperatorFunction, Cons } from "../types.cp";
import { operate } from "../util/lift.cp";

/** @deprecated Replaced with {@link zipWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<T, A>(otherInputs: [...ObservableInputTuple<A>]): OperatorFunction<T, Cons<T, A>>
// [ts] /** @deprecated Replaced with {@link zipWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<T, A, R>(otherInputsAndProject: [...ObservableInputTuple<A>], project: ...values: Cons<T, A> = > R): OperatorFunction<T, R>
// [ts] /** @deprecated Replaced with {@link zipWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<T, A>(otherInputs: [...ObservableInputTuple<A>]): OperatorFunction<T, Cons<T, A>>
// [ts] /** @deprecated Replaced with {@link zipWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<T, A, R>(otherInputsAndProject: string): OperatorFunction<T, R>

/**
 * @deprecated Replaced with {@link zipWith}. Will be removed in v8.
 */
pub fn zip<T, R>(sources: string): OperatorFunction<T, string> {
    // TODO(cap-migrate): refine TS body
    // [ts] return operate((source, subscriber) => {
    // [ts] zipStatic(source, ...(sources)).subscribe(subscriber);
    // [ts] });
}
