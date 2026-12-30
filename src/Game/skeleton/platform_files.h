// Ours (#6143): the platform layer's file calls for a unit that reads no game
// header, as skeleton/platform.h does (it reads rwcore.h): Core/UserSettings.cpp,
// which port/linux/tests/user_settings.cpp tests alone and gives its own
// definitions of these. Windows' are osw.cpp's, the ports' osw_linux.cpp's
#pragma once

#include <stdio.h>

// what's been written to file put on the disk (Windows' _commit, the ports'
// fsync), false if it couldn't be
bool psFileCommit(FILE *file);

// from put in to's place at once, to replaced if it's there, and on the disk
// before this returns (Windows' MoveFileExA with MOVEFILE_REPLACE_EXISTING and
// MOVEFILE_WRITE_THROUGH, the ports' rename). Both are real paths, the user
// folder's: the ports don't look them up in any case, as platform.h's
// psFileReplace does a game path
bool psFileMoveOver(const char *from, const char *to);
