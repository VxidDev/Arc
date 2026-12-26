#ifndef BUILTINS_H
#define BUILTINS_H

#include "symbol-table.h"

void initPlatformModule(SymbolTable* globals);
void initCoreModule(SymbolTable* globals);
#ifdef ARC_EXTRAS
void init_regex(SymbolTable* globals);
void init_csv(SymbolTable* globals);
void init_base64(SymbolTable* globals);
void init_uuid(SymbolTable* globals);
void init_json(SymbolTable* globals);
void init_toml(SymbolTable* globals);
void init_sqlite(SymbolTable* globals);
void init_process(SymbolTable* globals);
void init_http(SymbolTable* globals);
void init_compression(SymbolTable* globals);
#endif
void initMathModule(SymbolTable* globals);
void initSysModule(SymbolTable* globals);
void initTimeModule(SymbolTable* globals);
void initCTools(SymbolTable* globals);
void initLibtools(SymbolTable* globals);
void initRandomModule(SymbolTable* globals);

#endif // !BUILTINS_H
