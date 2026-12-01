#include "pdf_text.h"
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

extern char** environ;

bool looksLikePdf(const string& bytes) {
    return bytes.compare(0, 5, "%PDF-") == 0;
}

// Writes `bytes` to a new private temp file (mode 0600) and returns its path, or "" on failure.
static string writeTempPdf(const string& bytes) {
    const char* dir = getenv("TMPDIR");
    string path = string(dir && *dir ? dir : "/tmp") + "/advisor-audit-XXXXXX.pdf";
    int fd = mkstemps(path.data(), 4);   // replaces the XXXXXX; 4 = length of ".pdf"
    if (fd < 0) return "";
    size_t written = 0;
    while (written < bytes.size()) {
        ssize_t n = write(fd, bytes.data() + written, bytes.size() - written);
        if (n <= 0) { close(fd); unlink(path.c_str()); return ""; }
        written += static_cast<size_t>(n);
    }
    close(fd);
    return path;
}

bool pdfToText(const string& pdfBytes, string& text, string& error) {
    text.clear();
    if (!looksLikePdf(pdfBytes)) { error = "the file is not a PDF"; return false; }

    string path = writeTempPdf(pdfBytes);
    if (path.empty()) { error = "could not write a temporary file"; return false; }

    // Run pdftotext directly (no shell), reading its output through a pipe.
    int out[2];
    if (pipe(out) != 0) { unlink(path.c_str()); error = "could not create a pipe"; return false; }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, out[0]);
    posix_spawn_file_actions_addclose(&actions, out[1]);

    string arg0 = "pdftotext", layout = "-layout", enc = "-enc", utf8 = "UTF-8", dash = "-";
    char* argv[] = { arg0.data(), layout.data(), enc.data(), utf8.data(), path.data(), dash.data(), nullptr };

    pid_t pid;
    int spawned = posix_spawnp(&pid, "pdftotext", &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(out[1]);

    if (spawned != 0) {
        close(out[0]);
        unlink(path.c_str());
        error = "pdftotext was not found: install Poppler (brew install poppler)";
        return false;
    }

    char buffer[8192];
    ssize_t n;
    while ((n = read(out[0], buffer, sizeof buffer)) > 0) text.append(buffer, static_cast<size_t>(n));
    close(out[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    unlink(path.c_str());

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "pdftotext could not read this PDF";
        text.clear();
        return false;
    }
    return true;
}
