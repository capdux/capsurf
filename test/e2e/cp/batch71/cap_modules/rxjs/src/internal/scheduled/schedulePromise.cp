// Migrated from TypeScript (src/internal/scheduled/schedulePromise.ts) via cap from -ts

import { innerFrom } from "../observable/innerFrom.cp";
import { observeOn } from "../operators/observeOn.cp";
import { subscribeOn } from "../operators/subscribeOn.cp";
import { SchedulerLike } from "../types.cp";

pub fn schedulePromise<T>(input: T, scheduler: SchedulerLike) {
  return innerFrom(input).pipe(subscribeOn(scheduler), observeOn(scheduler));
}
