#pragma once
#include <windows.h>

namespace coop {
constexpr unsigned Join = 1, Select = 2, Ready = 4, Leave = 8, Toggle = 16;
// Each bit denotes a lobby command. Only the game window can produce commands.
unsigned lobby_key_edges(HWND game_window, bool focused);
void release_lobby_keys();
}
