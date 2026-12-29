#include "../../include/repl/input.h"
#include "../../include/utils.h"

#include "../../include/builtIns/ctools.h"

#include "../../include/token.h"
#include "../../include/lexer.h"
#include "../../include/parser.h"
#include "../../include/node.h"
#include "../../include/error.h"

#include "../../include/object.h"
#include "../../include/vm.h"

#include "../../include/ansi-colors.h"
#include "../../include/repl/repl.h"
#include "../../include/memarena.h"
#include "../../include/repl/printast.h"
#include "../../include/repl/help.h"
#include "../../include/repl/readfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>

bool _DEBUG = false;
bool _IS_COLORED = true;
int _FLOAT_PRECISION = 6;
char *_CODE = NULL;
char *_INPUT_FILE = NULL;
bool _PRINT_LAST_RESULT = false;
int POOL_SIZE = 512;
bool _SKIP_EVAL = false;
size_t ARENA_BLOCK_SIZE = (32 * 1024); // 32 Kb
SymbolTable* variables = NULL;
VM* vm = NULL;
int exitcode = 0;
bool _CLEANUP = false;
bool _ARGS_ONLY = false;
static bool exitRequested = false;

String** argVect;
uint64_t argVectSize = 1;
uint64_t argVectCap = 64;

char** rawPositionalArgs;
uint64_t rawArgsSize = 0;
uint64_t rawArgsCap = 64;

static inline void appendRawArg(char* s) {
  if (rawArgsSize >= rawArgsCap) {
    rawArgsCap *= 2;
    rawPositionalArgs = realloc(rawPositionalArgs, sizeof(char*) * rawArgsCap);
  }

  rawPositionalArgs[rawArgsSize++] = s;
}

static inline void arcExit(int code) {
  if (_CLEANUP) {
    if (variables) freeTable(variables);

    if (argVect) {
      for (uint64_t i = 1; i < argVectSize; i++) {
        freeObject((Object*)argVect[i]);
      }

      free(argVect);
    }

    freeMemPools();
    freeArenas();
  }

  exit(code);
}

static inline void appendArgv(String* s) {
  if (!s) return;

  if (argVectSize >= argVectCap) {
    argVectCap *= 2;

    argVect = realloc(argVect, sizeof(String*) * argVectCap);
  }
  
  argVect[argVectSize++] = s;
}

#define MAX_REPL_PRINT_DEPTH 64

static void printObjInternalDepth(Object* obj, int depth) {
  if (!obj) {
    printf("NULL");
    return;
  }

  if (obj->type == OBJ_NUMBER_INT) {
    printf("%s%s%" PRId64 "%s",
      COLOR(ANSI_BRIGHT_CYAN_FG),
      COLOR(ANSI_BOLD),
      ((Number*)obj)->as.i,
      COLOR(ANSI_RESET));

  } else if (obj->type == OBJ_NUMBER_FLOAT) {
    printf("%s%s%.*f%s",
      COLOR(ANSI_BRIGHT_CYAN_FG),
      COLOR(ANSI_BOLD),
      _FLOAT_PRECISION,
      ((Number*)obj)->as.f,
      COLOR(ANSI_RESET));

  } else if (obj->type == OBJ_STRING) {
    String* str = (String*)obj;
    printf("%s%s",
      COLOR(ANSI_BRIGHT_GREEN_FG),
      COLOR(ANSI_BOLD));
    if (str->value && str->len > 0) fwrite(str->value, 1, (size_t)str->len, stdout);
    printf("%s", COLOR(ANSI_RESET));

  } else if (obj->type == OBJ_LIST) {
    if (depth >= MAX_REPL_PRINT_DEPTH) {
      printf("[...]");
      return;
    }

    List* list = (List*)obj;

    putchar('[');

    for (uint64_t i = 0; i < list->size; i++) {
      printObjInternalDepth(list->objects[i], depth + 1);

      if (i + 1 < list->size)
        printf(", ");
    }

    putchar(']');
  } else if (obj->type == OBJ_RETURN) {
    Return* ret = (Return*)obj;

    printObjInternalDepth(ret->value, depth + 1);
  } else if (obj->type == OBJ_FILE) {
    File* file = (File*)obj;
    printf("FILE:%s|%s", file->fname, file->fmod);
  } else if (obj->type == OBJ_CLASS) {
    Class* class = (Class*)obj;
    printf("CLASS:%s", class->name);
  } else if (obj->type == OBJ_INSTANCE) {
    Instance* instance = (Instance*)obj;
    printf("INSTANCE::");
    printObjInternalDepth((Object*)instance->klass, depth + 1);
  } else if (obj->type == OBJ_POINTER) {
    printf("<pointer 0x%" PRIxPTR ">", (uintptr_t)((Pointer*)obj)->ptr);
  } else if (obj->type == OBJ_NULL) {
    printf("NULL");
  }
}

void printObj(Object* obj) {
  printObjInternalDepth(obj, 0);
  putchar('\n');
}

int parseInt(const char *s, int *out) {
  char *end = NULL;
  errno = 0;

  long val = strtol(s, &end, 10);

  if (errno != 0) return 0; // overflow / underflow

  while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r') end++;

  if (*end != '\0') return 0; // invalid chars
  if (val < INT_MIN || val > INT_MAX) return 0;

  *out = (int)val;
  return 1;
}

static inline void run(char *text, Error **error, SymbolTable* variables, char *filename) {
  Lexer *lexer = initLexer(stringDup(filename), text);

  if (!lexer) {
    printf("%sArc: %sFailed to initialize lexer.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
    return;
  }

  Parser* parser = initParser(lexer, error);

  if (!parser) {
    return;
  }

  ASTNode* ast = parseProgram(parser);

  if (_DEBUG) {
    printf("%sAST tree: ", COLOR(ANSI_CYAN_FG));
    printAST(ast);
    if (_IS_COLORED) printf("%s\n\n", ANSI_RESET);
    else puts("\n"); // puts adds an additional newline
  }

  if (!ast) {
    exitcode = 1;
    if (_DEBUG) printf("%sArc: %sFailed to construct AST.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));

    if (*error) { 
      char *errStr = errorAsString(*error);
      printf("%s%s%s\n", COLOR(ANSI_BRIGHT_RED_FG), errStr, COLOR(ANSI_RESET));
      free(errStr);

      freeError(*error);
      *error = NULL;
    } 

    return;
  }

  Chunk* chunk = compileAST(ast, error, filename, text);

  if (!chunk) {
    exitcode = 1;
    if (*error) { 
      char *errStr = errorAsString(*error);
      printf("%s%s%s\n", COLOR(ANSI_BRIGHT_RED_FG), errStr, COLOR(ANSI_RESET));
      free(errStr);

      freeError(*error);
      *error = NULL;
    }

    printf("%sArc: %sFailed to compile AST tree to bytecode.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
    return;
  }

  if (_DEBUG) {
    disassembleChunk(chunk, "main");
  }
  
  if (!_SKIP_EVAL) {
    vm = initVM(chunk, variables, error, filename, text);
    if (_DEBUG) printf("[vm] Starting vmRun...\n");
    Object* result = vmRun(vm);
    if (_DEBUG) printf("[vm] vmRun returned. Result: %p, Error: %p\n", (void*)result, (void*)*error);

    bool vmExited = vm->exitRequested;
    int64_t vmExitCode = vm->exitCode;
    deinitVM(vm);

    if (!result) {
      freeChunk(chunk);

      if (vmExited) {
        exitcode = (int)vmExitCode;
        exitRequested = true;
        return;
      }

      exitcode = 1;

      if (*error) { 
        char *errStr = errorAsString(*error);
        printf("%s%s%s\n", COLOR(ANSI_BRIGHT_RED_FG), errStr, COLOR(ANSI_RESET));
        free(errStr);

        freeError(*error);
        *error = NULL;
      } else {
        printf("%sArc: %sFailed to execute bytecode.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
      }

      return;
    }

    if (_PRINT_LAST_RESULT) printObj(result); 

    freeObject(result);
  }

  freeChunk(chunk);
}

void parseArguments(int argc, char **argv) {
  if (argc < 2) return; // repl

  for (int i = 1; i < argc; i++) {
    if (_ARGS_ONLY) {
      if (!_INPUT_FILE) {
        _INPUT_FILE = argv[i];
      } else {
        appendRawArg(argv[i]);
      }
      continue;
    }
    
    if (strcmp(argv[i], "--") == 0) {
      _ARGS_ONLY = true;
      continue;
    }

    if (argv[i][0] != '-') {
      if (!_INPUT_FILE) {
        _INPUT_FILE = argv[i];
      } else {
        appendRawArg(argv[i]);
      }
      continue;
    }

    if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--debug") == 0) {
      _DEBUG = true;
      continue;
    } else if (strcmp(argv[i], "-S") == 0 || strcmp(argv[i], "--skip-evaluation") == 0) {
      _SKIP_EVAL = true;
      continue;
    } else if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--float-precision") == 0) {
      if (i + 1 >= argc) {
        printf("%sArc: %sprecision cannot be empty.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      int precision;

      if (!parseInt(argv[++i], &precision)) {
        printf("%sArc: %sprecision must be a valid integer%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      _FLOAT_PRECISION = precision;
    } else if (strcmp(argv[i], "-m") == 0 || strcmp(argv[i], "--mempool-size") == 0) {
      if (i + 1 >= argc) {
        printf("%sArc: %smemory pool size cannot be empty.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      int mempoolSize;

      if (!parseInt(argv[++i], &mempoolSize)) {
        printf("%sArc: %smemory pool size must be a valid integer%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      if (mempoolSize < 8) {
        printf("%sArc: %smemory pool size must be greater than or equal to 8%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      POOL_SIZE = mempoolSize;

    } else if (strcmp(argv[i], "-A") == 0 || strcmp(argv[i], "--arena-block-size") == 0) {
      if (i + 1 >= argc) {
        printf("%sArc: %sarena block size cannot be empty.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      int arenaBlockSize;

      if (!parseInt(argv[++i], &arenaBlockSize)) {
        printf("%sArc: %sarena block size must be a valid integer%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1); 
      }

      if (arenaBlockSize < 4) {
        printf("%sArc: %sarena block size must be greater than or equal to 4 Kb.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      ARENA_BLOCK_SIZE = arenaBlockSize * 1024; // convert to Kbs
    } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--code") == 0) {
      if (i + 1 >= argc) {
        printf("%sArc: %scode cannot be empty.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
        arcExit(1);
      }

      _CODE = argv[++i];
    } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--disable-colored-formatting") == 0){
      _IS_COLORED = false;
      continue;
    } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      printHelp();
      arcExit(0);
    } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--last-result") == 0) {
      _PRINT_LAST_RESULT = true;
      continue;
    } else if (strcmp(argv[i], "-C") == 0 || strcmp(argv[i], "--cleanup") == 0) {
      _CLEANUP = true;
      continue;
    } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
      printf("Arc - version %u.%u.%u\n", _MAJOR_VER, _MINOR_VER, _PATCH_VER);
      arcExit(0);
    } else {
      printf("%sArc: %sunknown argument \"%s\"%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_WHITE_FG), argv[i], COLOR(ANSI_RESET));
      arcExit(1);
    }
  }
}

int main(int argc, char **argv) {
  #ifndef ARC_EXCLUDE_CTOOLS
    atexit(ctoolsCleanup);
  #endif // ARC_EXCLUDE_CTOOLS

  char *userInput = NULL; 
  
  argVect = malloc(sizeof(String*) * argVectCap);

  if (!argVect) {
    printf("%sArc: %sFailed to initialize argv.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_BLUE_FG), COLOR(ANSI_RESET));

    return 1;
  }

  rawPositionalArgs = malloc(sizeof(char*) * rawArgsCap);

  if (!rawPositionalArgs) {
    printf("%sArc: %sFailed to initialize argument buffer.%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BRIGHT_RED_FG), COLOR(ANSI_RESET));
    return 1;
  }

  parseArguments(argc, argv);
  
  initArenas();
  initMemPools();

  variables = createTable(1024, NULL);

  if (_DEBUG) { 
    printf("[debug] memory pool size: %d bytes\n", POOL_SIZE);
    printf("[debug] arena block size: %zu bytes\n", ARENA_BLOCK_SIZE);
  }
  
  char *arg0raw = _INPUT_FILE ? _INPUT_FILE : argv[0];
  String* arg0 = initString(arg0raw, strlen(arg0raw));

  argVect[0] = arg0;

  for (uint64_t i = 0; i < rawArgsSize; i++) {
    String* arg = initString(rawPositionalArgs[i], strlen(rawPositionalArgs[i]));
    appendArgv(arg);
  }

  free(rawPositionalArgs);
  
  if (_DEBUG) printf("[debug] argc: %zu\n", argVectSize);

  Number* argumentCount = initInt(argVectSize);
  setTable(variables, internIdentifier("argc", 4), VAL_OBJ((Object*)argumentCount));

  List* list = initList((Object**)argVect, argVectSize, argVectCap); 
  free(argVect);

  setTable(variables, internIdentifier("argv", 4), VAL_OBJ((Object*)list));
  freeObject((Object*)list);

  registerBuiltins(variables);

  char *code = NULL;

  if (_CODE) {
    code = _CODE;
  } else if (_INPUT_FILE) {
    code = readFile(_INPUT_FILE);

    if (!code) {
      if (_CLEANUP) {
        freeTable(variables);
        freeMemPools();
        freeArenas();
      }
      return 1;
    }

    if (_DEBUG) {
      printf("%sArc: %s%sFile contents:%s\n%s%s\n", COLOR(ANSI_CYAN_FG), COLOR(ANSI_BOLD), COLOR(ANSI_BRIGHT_BLUE_FG), COLOR(ANSI_WHITE_FG), code, COLOR(ANSI_RESET));
    }
  }

  if (code) {
    Error *error = NULL;
    run(code, &error, variables, _INPUT_FILE ? _INPUT_FILE : "<stdin>");
    
    if (_CLEANUP) {
      freeTable(variables);
      freeMemPools();
      freeArenas();
    }

    return exitcode;
  }

  char *prompt;

  if (_IS_COLORED) prompt = "\033[36mArc > \033[0m";
  else prompt = "Arc > ";

  for (;;) {
    userInput = input(prompt);

    if (!userInput) {
      if (_CLEANUP) {
        freeTable(variables);
        freeArenas();
        freeMemPools();
      }

      break;
    }

    if (userInput[0] == '\0') {
      free(userInput);
      continue;
    }

    if (strcmp(userInput, "exit") == 0) {
      if (_CLEANUP) {
        free(userInput);
        freeTable(variables);
        freeMemPools();
        freeArenas();
      }
      return 0;
    } else if (strcmp(userInput, "clear") == 0) {
      printf("\033[2J\033[H");
      free(userInput);
      continue;
    }

    char *source = arenaAlloc(stringArena, strlen(userInput) + 1);
    if (source) {
      memcpy(source, userInput, strlen(userInput) + 1);
    } else {
      source = userInput;
    }

    Error *error = NULL;

    run(source, &error, variables, "<stdin>");

    if (source != userInput) free(userInput);

    if (exitRequested) {
      if (_CLEANUP) {
        freeTable(variables);
        freeMemPools();
        freeArenas();
      }

      return exitcode;
    }

    if (error) {
      char *errStr = errorAsString(error);
      printf("%s%s%s\n", COLOR(ANSI_BRIGHT_RED_FG), errStr, COLOR(ANSI_RESET));
      free(errStr);
      freeError(error);
    }
  }

  return exitcode;
}
