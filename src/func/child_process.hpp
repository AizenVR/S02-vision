#pragma once

// Android API 23-compatible process launcher for a short-lived system command.
// The forked child invokes only async-signal-safe functions before execv.
#include <cerrno>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace child_process {
    struct Result {
        // 1=success; 2=fork/exec unavailable; 3=command failed or wait error.
        int code = 2;
        int fork_errno = 0;
        int exit_code = -1;
    };

    inline Result run(const char* executable, char* const argv[]) {
        Result output{};
        const pid_t pid = ::fork();
        if (pid == 0) {
            ::execv(executable, argv);
            ::_exit(127);
        }
        if (pid < 0) {
            output.fork_errno = errno;
            return output;
        }

        int status = 0;
        pid_t waited = -1;
        do {
            waited = ::waitpid(pid, &status, 0);
        } while (waited < 0 && errno == EINTR);
        if (waited != pid || !WIFEXITED(status)) {
            output.code = 3;
            return output;
        }
        output.exit_code = WEXITSTATUS(status);
        output.code = output.exit_code == 0 ? 1 : (output.exit_code == 127 ? 2 : 3);
        return output;
    }
}
