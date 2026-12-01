// Migrated from TypeScript (src/internal/operators/zipAll.ts) via cap from -ts

import { OperatorFunction, ObservableInput } from "../types.cp";
import { zip } from "../observable/zip.cp";
import { joinAllInternals } from "./joinAllInternals.cp";

/**
 * Collects all observable inner sources from the source, once the source completes,
 * it will subscribe to all inner sources, combining their values by index and emitting
 * them.
 *
 * @see {@link zipWith}
 * @see {@link zip}
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn zipAll<T>(): OperatorFunction<ObservableInput<T>, []T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zipAll<T>(): OperatorFunction<string, []T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zipAll<T, R>(project: []...values: T = > R): OperatorFunction<ObservableInput<T>, R>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zipAll<R>(project: ...values: Array<string> = > R): OperatorFunction<string, R>

// TODO(cap-migrate): refine TS function
// [ts] pub fn zipAll<T, R>(project: []...values: T? = > R) {
// [ts] return joinAllInternals(zip, project);
// [ts] }
