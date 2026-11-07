#pragma once

// The About screen's credits on panel B: dyad.ink's firmware is a fork of
// CrossPoint Reader, and its display drivers come from the FreeInk SDK, itself
// derived from the OpenX4 E-Paper Community SDK. All three are MIT: the
// copyright lines and the permission notice must travel with every copy,
// binaries included. test/dyadink_credits checks this text against LICENSE,
// freeink-sdk/LICENSE and freeink-sdk/NOTICE word for word.
//
// English only, like the rest of About and like the licences themselves.
namespace credits {

constexpr const char* HEADING = "Based on CrossPoint Reader";

constexpr const char* THANKS =
    "dyad.ink's firmware is a fork of CrossPoint Reader, the open-source e-reader firmware built by the CrossPoint "
    "community. Thank you to everyone who made it.";

constexpr const char* SOURCE = "github.com/crosspoint-reader/crosspoint-reader";

constexpr const char* COPYRIGHTS[] = {
    "Copyright (c) 2025 CrossPoint Reader organization",
    "Copyright (c) 2026 FreeInk",
    "Copyright (c) 2025 Open X4 E-Paper Contributors",
};

constexpr const char* LICENCE_NAME = "MIT License";

// The permission notice the three share, a paragraph each.
constexpr const char* MIT_NOTICE[] = {
    "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated "
    "documentation files (the \"Software\"), to deal in the Software without restriction, including without "
    "limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the "
    "Software, and to permit persons to whom the Software is furnished to do so, subject to the following "
    "conditions:",
    "The above copyright notice and this permission notice shall be included in all copies or substantial portions "
    "of the Software.",
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED "
    "TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL "
    "THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF "
    "CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER "
    "DEALINGS IN THE SOFTWARE.",
};

}  // namespace credits
