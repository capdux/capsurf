// Migrated from TypeScript (src/internal/scheduled/scheduleObservable.ts) via cap from -ts

import { innerFrom } from "../observable/innerFrom.cp";
import { observeOn } from "../operators/observeOn.cp";
import { subscribeOn } from "../operators/subscribeOn.cp";
import { InteropObservable, SchedulerLike } from "../types.cp";

pub fn scheduleObservable<T>(input: InteropObservable<T>, scheduler: SchedulerLike) {
  return innerFrom(input).pipe(subscribeOn(scheduler), observeOn(scheduler));
}
