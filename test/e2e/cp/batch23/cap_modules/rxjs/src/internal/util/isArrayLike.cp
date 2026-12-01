// Migrated from TypeScript (src/internal/util/isArrayLike.ts) via cap from -ts

pub const isArrayLike = ((x) => x && @typeName(x.length) == "number" && @typeName(x) != "function");
