#include "pdf_text.h"

#include <cerrno>
#include <cstdio>
#include <memory>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

extern char** environ;

using TempFile = unique_ptr<FILE, decltype(&fclose)>;

bool looksLikePdf(const string& bytes) {
    return bytes.compare(0, 5, "%PDF-") == 0;
}

// Keep the temporary file open; never reopen it by pathname.
static TempFile writeTempPdf(const string& bytes) {
    TempFile file(tmpfile(), &fclose);
    if (!file) return file;

    const int fd = fileno(file.get());
    if (fd < 0 || fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
        file.reset();
        return file;
    }

    if (fwrite(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()
        || fflush(file.get()) != 0
        || fseek(file.get(), 0, SEEK_SET) != 0) {
        file.reset();
    }

    return file;
}

bool pdfToText(const string& pdfBytes, string& text, string& error) {
    text.clear();
    error.clear();

    if (!looksLikePdf(pdfBytes)) {
        error = "the file is not a PDF";
        return false;
    }

    auto input = writeTempPdf(pdfBytes);
    if (!input) {
        error = "could not write a temporary file";
        return false;
    }

    int out[2];
    if (pipe(out) != 0) {
        error = "could not create a pipe";
        return false;
    }

    posix_spawn_file_actions_t actions;
    int setup = posix_spawn_file_actions_init(&actions);
    if (setup != 0) {
        close(out[0]);
        close(out[1]);
        error = "could not initialize PDF conversion";
        return false;
    }

    const int inputFd = fileno(input.get());

    setup = posix_spawn_file_actions_adddup2(
        &actions, inputFd, STDIN_FILENO);

    if (setup == 0) {
        setup = posix_spawn_file_actions_adddup2(
            &actions, out[1], STDOUT_FILENO);
    }
    if (setup == 0) {
        setup = posix_spawn_file_actions_addclose(&actions, out[0]);
    }
    if (setup == 0 && out[1] != STDOUT_FILENO) {
        setup = posix_spawn_file_actions_addclose(&actions, out[1]);
    }
    if (setup == 0 && inputFd != STDIN_FILENO) {
        setup = posix_spawn_file_actions_addclose(&actions, inputFd);
    }

    if (setup != 0) {
        posix_spawn_file_actions_destroy(&actions);
        close(out[0]);
        close(out[1]);
        error = "could not configure PDF conversion";
        return false;
    }

    string command = "pdftotext";
    string layout = "-layout";
    string encoding = "-enc";
    string utf8 = "UTF-8";
    string dash = "-";

    char* argv[] = {
        command.data(), layout.data(), encoding.data(),
        utf8.data(), dash.data(), dash.data(), nullptr
    };

    pid_t pid = -1;
    const int spawned = posix_spawnp(
        &pid, command.c_str(), &actions, nullptr, argv, environ);

    posix_spawn_file_actions_destroy(&actions);
    close(out[1]);
    input.reset();

    if (spawned != 0) {
        close(out[0]);
        error = spawned == ENOENT
            ? "pdftotext was not found: install Poppler"
            : "could not start pdftotext";
        return false;
    }

    bool readFailed = false;
    char buffer[8192];

    while (true) {
        const ssize_t n = read(out[0], buffer, sizeof buffer);
        if (n > 0) {
            text.append(buffer, static_cast<size_t>(n));
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            readFailed = true;
            break;
        }
    }
    close(out[0]);

    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    if (readFailed || waited < 0) {
        text.clear();
        error = "could not collect PDF conversion output";
        return false;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        text.clear();
        error = "pdftotext could not read this PDF";
        return false;
    }

    return true;
}