/* --mailbox-check FILE: a typed hardware session's records, checked against
   the CRC-16 the console photographed. Runs no emulation (docs/runner.md and
   docs/conformance.md). */
#ifndef COGMASTER_RUNNER_MAILBOX_CHECK_H
#define COGMASTER_RUNNER_MAILBOX_CHECK_H

/* Reads the session CSV at path, recomputes each console block's CRC-16 over
   its 16 records and compares it with the typed value. Returns
   COGMASTER__EXIT_OK when every block agrees, COGMASTER__EXIT_FAILURE when
   the file cannot be read, COGMASTER__EXIT_USAGE for a malformed row or a
   file that is not a session, and COGMASTER__EXIT_MISMATCH when a record is
   missing or a block's CRC differs. Every refusal names the row. */
int cogmaster__mailbox_check(const char *path);

#endif /* COGMASTER_RUNNER_MAILBOX_CHECK_H */
