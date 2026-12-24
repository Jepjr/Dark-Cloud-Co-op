#pragma once

#include <cstddef>
#include <cstdio>

// coop-loghitch (Jep's 12-09 split playtest: a hitch every few seconds, 65-127 ms, with ~4 log lines a frame on stderr): this copy's
// stdout and stderr lines are written to their files by a thread of their own, never by the thread that logs them (the game's, the
// split window's). A line is copied into a queue (8 MB) and the writer thread writes it, in the order lines came, whatever stream.
// A full queue drops the line and counts it ("log: N lines dropped" once there is room): it never waits for the disk.
// Every printf and fprintf on stdout or stderr comes here through the UCRT's wrap (coop_core.cpp), the other direct writes by name.

// Writes size bytes to stream (stdout or stderr; any other stream at once, as fwrite).
void CoopLogWrite(std::FILE *stream, const char *data, std::size_t size);
// coop-redsB: size bytes to a file of this copy's own beside the log (netplay-diag.jsonl), queued as the log's lines are: the file's
// every write comes this way (the queue writes its fd, past the stream's buffer), and CoopLogFileClose closes it once they are in it.
// now: on the caller's thread (a test's twin).
void CoopLogFileWrite(std::FILE *file, const char *data, std::size_t size, bool now = false);
void CoopLogFileClose(std::FILE *file);
// Waits until every byte queued before the call is in its file (a copy that reads its own log back: input_anchors.cpp).
void CoopLogSettle();
// Writes what is queued and every later line at once, on the caller's thread (the exit, a crash).
void CoopLogSync();
// coop-lobbyflake: DC_COOP_MUTATE=log_pieces (the twin of the log-race row): the UCRT's fwrite/fputs/puts/fputc on stdout and stderr
// unwrapped, a line kept in the pieces it was written in, each written by _write, as before.
bool CoopLogPieces();
// coop-lobbyflake test hook (DC_QA_LOG_RACE=<ms>): a thread of this process writes lines through every way a line reaches stdout or
// stderr (fwrite, fputs, puts, fputc, a printf in two parts, a printf) for up to that long, at least 2000 rounds once the other
// process of `key` (role 0 or 1: a split session's view 0 and its window owner, who share one log file) races too. Off in play.
void CoopLogRace(const char *key, int role);
