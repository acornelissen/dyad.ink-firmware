#pragma once

#include <cstdint>

// The most recent file operation in this server session. Never retain client paths for the UI.
enum class TransferResult : uint8_t { Waiting, ClientSeen, Uploaded, Downloaded, Failed };
