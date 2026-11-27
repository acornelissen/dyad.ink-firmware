#pragma once

#include <string>

#include "BookProgressPlace.h"

// Saved reading percentage, or -1 when unavailable. Never builds reading caches.
// `place`, when given, is filled for a reflowable book part way through whose
// chapter page count was saved, and left as it was otherwise.
int loadBookProgress(const std::string& path, BookProgressPlace* place = nullptr);
