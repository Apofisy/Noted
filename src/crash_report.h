#ifndef NOTED_CRASH_REPORT_H
#define NOTED_CRASH_REPORT_H
/* Problem reports.
 *
 * If Noted stops because of an error, it writes a small technical report to its data
 * folder: the version, the Windows version, what kind of error it was, and where in
 * the program it happened (names of program files and positions in them). It never
 * contains the text of a note, a title, a file name or a user name.
 *
 * Nothing is ever sent by Noted itself. The person is shown exactly what the report
 * says, and if they agree, their browser opens a bug report on GitHub with it filled
 * in. It goes to GitHub only when they press Submit there. */
#include <windows.h>

#define NOTED_VERSION_TEXT L"1.1.0"
#define NOTED_ISSUES_URL L"https://github.com/Apofisy/Noted/issues/new"

/* Call first thing: remembers the data folder and catches errors from now on. */
void CrashReportInstall(const wchar_t *data_folder, BOOL portable);
/* A report from an earlier run is waiting. */
BOOL CrashReportPending(void);
void CrashReportDiscard(void);
/* The words the person is shown (and that go into the form): the version, the edition,
 * Windows, and - when with_crash is set and one is waiting - the saved crash report. */
void CrashReportText(wchar_t *text, size_t capacity, BOOL with_crash);
/* Opens the bug form / the idea form on GitHub in the default browser. */
BOOL CrashReportOpenBug(BOOL with_crash);
BOOL CrashReportOpenIdea(void);
/* Pieces of the above, public so the tests can reach them. */
size_t CrashReportEncode(const wchar_t *text, char *out, size_t capacity); /* %-encoded UTF-8 */
BOOL CrashReportBugUrl(wchar_t *url, size_t capacity, BOOL with_crash);
/* Writes the report the way the error handler does, for a given exception code and
 * address. Used by the tests and by the hidden "--crash-test" switch. */
void CrashReportWrite(unsigned long code, const void *address);
#endif
