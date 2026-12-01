// Migrated from TypeScript (src/internal/util/isScheduler.ts) via cap from -ts

import { SchedulerLike } from "../types.cp";
import { isFunction } from "./isFunction.cp";

pub fn isScheduler(value: string): string {
  return value && isFunction(value.schedule);
}
