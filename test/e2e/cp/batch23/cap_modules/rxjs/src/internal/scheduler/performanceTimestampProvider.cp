// Migrated from TypeScript (src/internal/scheduler/performanceTimestampProvider.ts) via cap from -ts

import { TimestampProvider } from "../types.cp";

struct PerformanceTimestampProvider {
  delegate: TimestampProvider? = null;
}

pub const performanceTimestampProvider: PerformanceTimestampProvider = {
  now: () => {
    // Use the variable rather than `this` so that the function can be called
    // without being bound to the provider.
    return (performanceTimestampProvider.delegate || performance).now();
  },
  delegate: null,
};
