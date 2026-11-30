#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <sys/user.h>
#include <string>
#include <cstdio>

int main(int argc, char* argv[]) {
    // Modification #3
    std::string policy = "fifo";
    int max_pages = 10;
    bool verbose = false;
    bool quiet = false;
    int i = 1;

    while (i < argc) {

    std::string arg = argv[i];

    if (arg == "-p" && i + 1 < argc) {
        policy = argv[i + 1];
        i += 2;
    }

    else if (arg == "-n" && i + 1 < argc) {
        try {
            size_t pos;
            std::string value = argv[i + 1];
            max_pages = std::stoi(value, &pos);

            if (pos != value.size() || max_pages <= 0) {
                std::cerr << "Invalid page allocation\n";
                return 1;
            }
        }
        catch (...) {
            std::cerr << "Invalid page allocation\n";
            return 1;
        }

        i += 2;
    }

    else if (arg == "-v") {
        verbose = true;
        i++;
    }

    else if (arg == "-q") {
        quiet = true;
        i++;
    }

    else if (arg == "--") {
        i++;
        break;
    }

    else if (arg[0] == '-') {
        std::cerr << "Invalid option\n";
        return 1;
    }

    else {
        break;
    }
}
    std::cout << "Policy: " << policy << std::endl;
    std::cout << "Page allocation: " << max_pages << std::endl;
    std::cout << "Verbose: " << verbose << std::endl;
    std::cout << "Quiet: " << quiet << std::endl;
    std::cout << "Executable: " << argv[i] << std::endl;
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        execvp(argv[i], &argv[i]);
        perror("execvp");
        _exit(1);
        
    } else {

    struct user_regs_struct regs;
    int status;

    long page_size = sysconf(_SC_PAGESIZE);

    // Wait for child to start executable
    if (waitpid(ch_pid, &status, 0) == -1) {
        perror("waitpid");
        return 1;
    }

    while (WIFSTOPPED(status)) {

        // Get CPU registers
        if (ptrace(PTRACE_GETREGS, ch_pid,
                   nullptr, &regs) == -1) {
            perror("PTRACE_GETREGS");
            return 1;
        }

        // Modification #1
        unsigned long long mem_addr = regs.rip;

        // Modification #2
        unsigned long long page_num =
            mem_addr / page_size;

        std::cout << "Address: "
                  << std::hex << mem_addr
                  << " Page: " << page_num
                  << std::dec << std::endl;

        // Move to the next instruction
        if (ptrace(PTRACE_SINGLESTEP, ch_pid,
                   nullptr, nullptr) == -1) {
            perror("PTRACE_SINGLESTEP");
            return 1;
        }

        // Wait for the child
        if (waitpid(ch_pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }

        // Stop when the child terminates
        if (WIFEXITED(status) ||
            WIFSIGNALED(status)) {
            break;
        }
    }

    std::cout << "From Parent" << std::endl;
}
    return 0;
}
