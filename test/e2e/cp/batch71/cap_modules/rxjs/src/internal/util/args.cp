// Migrated from TypeScript (src/internal/util/args.ts) via cap from -ts

import { SchedulerLike } from "../types.cp";
import { isFunction } from "./isFunction.cp";
import { isScheduler } from "./isScheduler.cp";

fn last<T>(arr: []T): T? {
  return arr[arr.length - 1];
}

pub fn popResultSelector(args: []string): string {
  return if (isFunction(last(args))) args.pop() else null;
}

pub fn popScheduler(args: []string): SchedulerLike? {
  return if (isScheduler(last(args))) args.pop() else null;
}

pub fn popNumber(args: []string, defaultValue: f64): f64 {
  return if (@typeName(last)(args) == "number") args.pop() else defaultValue;
}
