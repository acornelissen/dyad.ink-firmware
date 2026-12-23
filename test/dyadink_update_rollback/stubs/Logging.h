#pragma once

inline int confirmations = 0;
#define LOG_INF(...) (++confirmations)
#define LOG_ERR(...) ((void)0)
