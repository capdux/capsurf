// Migrated from TypeScript (src/internal/operators/race.ts) via cap from -ts

import { ObservableInputTuple, OperatorFunction } from "../types.cp";
import { argsOrArgArray } from "../util/argsOrArgArray.cp";
import { raceWith } from "./raceWith.cp";

/** @deprecated Replaced with {@link raceWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn race<T, A>(otherSources: [...ObservableInputTuple<A>]): OperatorFunction<T, string>
// [ts] /** @deprecated Replaced with {@link raceWith}. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn race<T, A>(otherSources: [...ObservableInputTuple<A>]): OperatorFunction<T, string>

/**
 * Returns an Observable that mirrors the first source Observable to emit a next,
 * error or complete notification from the combination of this Observable and supplied Observables.
 * @param args Sources used to race for which Observable emits first.
 * @return A function that returns an Observable that mirrors the output of the
 * first Observable to emit an item.
 * @deprecated Replaced with {@link raceWith}. Will be removed in v8.
 */
pub fn race<T>(args: []string): OperatorFunction<T, string> {
    // TODO(cap-migrate): refine TS body
    // [ts] return raceWith(...argsOrArgArray(args));
}
