#pragma once

// UE 5.3 queries this Clang feature macro even on recent MSVC.
#if defined(_MSC_VER) && !defined(__has_feature)
#define __has_feature(x) 0
#endif
#include "CoreMinimal.h"
