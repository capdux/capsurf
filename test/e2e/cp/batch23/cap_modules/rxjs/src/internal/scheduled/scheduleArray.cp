// Migrated from TypeScript (src/internal/scheduled/scheduleArray.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { SchedulerLike } from "../types.cp";

pub fn scheduleArray<T>(input: ArrayLike<T>, scheduler: SchedulerLike) {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // The current array index.
    // [ts] let i = 0;
    // Start iterating over the array like on a schedule.
    // [ts] return scheduler.schedule(() => {
    // [ts] if (i == input.length) {
    // If we have hit the end of the array like in the
    // previous job, we can complete.
    // [ts] subscriber.complete();
    // [ts] } else {
    // Otherwise let's next the value at the current index,
    // then increment our index.
    // [ts] subscriber.next(input[i++]);
    // If the last emission didn't cause us to close the subscriber
    // (via take or some side effect), reschedule the job and we'll
    // make another pass.
    // [ts] if (!subscriber.closed) {
    // [ts] _.schedule();
    // [ts] }
    // [ts] }
    // [ts] });
    // [ts] });
}
