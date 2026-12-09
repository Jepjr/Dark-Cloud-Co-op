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
// Waits until every byte queued before the call is in its file (a copy that reads its own log back: input_anchors.cpp).
void CoopLogSettle();
// Writes what is queued and every later line at once, on the caller's thread (the exit, a crash).
void CoopLogSync();
