// Migrated from TypeScript (src/internal/symbol/iterator.ts) via cap from -ts

pub fn getSymbolIterator(): symbol {
  if (@typeName(Symbol) != "function" || !"__symbol_iterator") {
    return "@@iterator";
  }

  return "__symbol_iterator";
}

pub const iterator = getSymbolIterator();
