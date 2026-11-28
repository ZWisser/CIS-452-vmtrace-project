#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>

int main(int argc, char* argv[]) {
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        char *args[] = {(char *) "ls", (char *) "-l", nullptr};
        execvp(args[0], args);
    } else {
        user_regs_struct regs;
	long page_size = sysconf(_SC_PAGESIZE);
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);
        perror("After first wait in parent");
        ptrace((__ptrace_request) PTRACE_SETOPTIONS, ch_pid, nullptr, PTRACE_O_TRACESYSGOOD);
        perror("After PTRACE_SETOPTIONS");
        // Start tracing at the (first) system call of the child process
        ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        perror("After PTRACE_SINGLESTEP");
        while(true) {
            int status;
	    pid_t who = wait(&status);

	    if (who == -1) {
		perror("After parent wait in loop");
		break;
	    }

	    if (WIFEXITED(status) || WIFSIGNALED(status)) {
		break;
	    }

	    if (WIFSTOPPED(status) == 0) {
		continue;
	    }
            // Get information about the current system call
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, nullptr, &regs);
            if (errno)
                perror("After PTRACE_GETREGS");
            unsigned long long page_num = regs.rip / page_size;

	    std::printf("At: %llx Page: %llx\n", regs.rip, page_num);
            // Continue tracing to the next system call of the child process
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        std::cout << "From Parent" << std::endl;
    }
    return 0;
}
