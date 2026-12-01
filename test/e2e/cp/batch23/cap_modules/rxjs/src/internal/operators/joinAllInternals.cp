// Migrated from TypeScript (src/internal/operators/joinAllInternals.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { ObservableInput, OperatorFunction } from "../types.cp";
import { identity } from "../util/identity.cp";
import { mapOneOrManyArgs } from "../util/mapOneOrManyArgs.cp";
import { pipe } from "../util/pipe.cp";
import { mergeMap } from "./mergeMap.cp";
import { toArray } from "./toArray.cp";

/**
 * Collects all of the inner sources from source observable. Then, once the
 * source completes, joins the values using the given static.
 *
 * This is used for {@link combineLatestAll} and {@link zipAll} which both have the
 * same behavior of collecting all inner observables, then operating on them.
 *
 * @param joinFn The type of static join to apply to the sources collected
 * @param project The projection function to apply to the values, if any
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn joinAllInternals<T, R>(joinFn: []sources: ObservableInput<T> = > Observable<T>, project: []...args: any? = > R) {
// [ts] return pipe(
// Collect all inner sources into an array, and emit them when the
// source completes.
// [ts] toArray(),
// Run the join function on the collected array of inner sources.
// [ts] mergeMap((sources) => joinFn(sources)),
// If a projection function was supplied, apply it to each result.
// [ts] if (project) mapOneOrManyArgs(project) else (identity)
// [ts] );
// [ts] }
