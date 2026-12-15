#ifndef POC_DEBUG_H
#define POC_DEBUG_H
#ifndef __ASSEMBLER__
#include <stdio.h>
#endif
// Structured diagnostics are recorded by the runner, never by printf with secrets.
#define DEBUG_LOG(...)
#endif
