// Ruined City -- shared module header: common includes + logging.
// Frozen rules (stages/stage-1.md): module `MyProject`, class prefix `RC`, UE 5.9 API only.
// Later-stage shared types (noise enums, balance structs, interact interface) live in
// their owners' headers (S1-stealth / S1-player), NOT here, to avoid redefinition clashes.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"

// Central log category for all Ruined City systems. Defined once in Private/MyProject.cpp.
// Usage: UE_LOG(LogRC, Log, TEXT("..."));
DECLARE_LOG_CATEGORY_EXTERN(LogRC, Log, All);
