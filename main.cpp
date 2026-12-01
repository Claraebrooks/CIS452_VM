#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <sys/user.h>
#include <string>
#include <cstdio>
#include <deque>
#include <algorithm>
#include <iomanip>
#include <list>
#include <vector>

// FIFO
std::deque<unsigned long long> fifo_pages;
bool fifo(unsigned long long page, int max_pages) {
    auto it = std::find(fifo_pages.begin(),fifo_pages.end(),page);
    
    if (it != fifo_pages.end()) {
        return false;
    }
    if (fifo_pages.size() >= max_pages) {
        fifo_pages.pop_front();
    }
    
    fifo_pages.push_back(page);
    return true;
}

//LRU
std::list<unsigned long long> lru_pages;
bool lru(unsigned long long page, int max_pages) {
    auto it = std::find(lru_pages.begin(), lru_pages.end(), page);

    if (it != lru_pages.end()) {
        lru_pages.erase(it);
        lru_pages.push_back(page);
        return false;
    }
    if (lru_pages.size() >= max_pages) {
        lru_pages.pop_front();
    }

    lru_pages.push_back(page);
    return true;
}

//CLOCK Data Structure
struct ClockPage {
    unsigned long long page;
    bool reference;
};

std::vector<ClockPage> clock_pages;
size_t clock_hand = 0;

// CLOCK
bool clockReplacement(unsigned long long page, int max_pages) {
    for (auto &entry : clock_pages) {
        if (entry.page == page) {
            entry.reference = true;
            return false;
        }
    }

    if (clock_pages.size() < max_pages) {
        clock_pages.push_back({page, true});
        return true;
    }

    while (clock_pages[clock_hand].reference) {
        clock_pages[clock_hand].reference = false;
        clock_hand = (clock_hand + 1) % max_pages;
    }

    clock_pages[clock_hand] = {page, true};
    clock_hand = (clock_hand + 1) % max_pages;

    return true;
}

// LFU
struct LFUPage {
    unsigned long long page;
    unsigned long long frequency;
};

std::vector<LFUPage> lfu_pages;
bool lfu(unsigned long long page, int max_pages) {
    for (auto &entry : lfu_pages) {
        if (entry.page == page) {
            entry.frequency++;
            return false;
        }
    }
    if (lfu_pages.size() >= max_pages) {
        auto victim = std::min_element(lfu_pages.begin(), lfu_pages.end(), [](const LFUPage &a, const LFUPage &b) {
            return a.frequency < b.frequency;
            }
        );

        lfu_pages.erase(victim);
    }

    lfu_pages.push_back({page, 1});
    return true;
}

int main(int argc, char* argv[]) {
    
    // Mod #3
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
        } else if (arg == "-v") {
            verbose = true;
            i++;
        } else if (arg == "-q") {
            quiet = true;
            i++;
        } else if (arg == "--") {
            i++;
            break;
        } else if (arg[0] == '-') {
            std::cerr << "Invalid option\n";
            return 1;
        } else {
            break;
            }
        }
    
        // Validate replacement policy
    if (policy != "fifo" &&
        policy != "lru" &&
        policy != "clock" &&
        policy != "lfu") {
    
        std::cerr << "Invalid replacement policy\n";
        return 1;
    }
    
    // Validate target executable
    if (i >= argc) {
        std::cerr << "No executable provided\n";
        return 1;
    }
        pid_t ch_pid = fork();
        if (ch_pid == 0) {
            ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
            execvp(argv[i], &argv[i]);
            perror("execvp");
            _exit(1);
        } else {
        struct user_regs_struct regs;
        int status;
        long page_size = sysconf(_SC_PAGESIZE);
        unsigned long long ref_count = 0;
        unsigned long long page_faults = 0;
        unsigned long long previous_page = 0;
        bool first_reference = true;
    
        // Wait for child to start executable
        if (waitpid(ch_pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }
    
        while (WIFSTOPPED(status)) {    
            if (ptrace(PTRACE_GETREGS, ch_pid, nullptr, &regs) == -1) {
                perror("PTRACE_GETREGS");
                return 1;
            }
    
            // Mod#1
            unsigned long long mem_addr = regs.rip;
    
            // Mod #2
            unsigned long long page_num =
            mem_addr / page_size;
            ref_count++;
    
            if (policy == "fifo") {
                if (fifo(page_num, max_pages)) {
                    page_faults++;
                }
            } else if (policy == "lru") {
                if (lru(page_num, max_pages)) {
                    page_faults++;
                }
            } else if (policy == "clock") {
                if (clockReplacement(page_num, max_pages)) {
                    page_faults++;
                }
            } else if (policy == "lfu") {
                if (lfu(page_num, max_pages)) {
                    page_faults++;
                }
            }
            
        bool page_changed =
            first_reference || page_num != previous_page;
        if (!quiet && (verbose || page_changed)) {
            std::cout << "[" << ref_count
                      << "/" << page_faults
                      << "] At: "
                      << std::hex << mem_addr;        
            if (page_changed) {
                std::cout << " Page: " << page_num;
            }
        
            std::cout << std::dec << std::endl;
        }
        
        previous_page = page_num;
        first_reference = false;

            if (ptrace(PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr) == -1) {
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
    
        double fault_percentage = 0.0;
    
    if (ref_count > 0) {
        fault_percentage =
            100.0 * page_faults / ref_count;
    }
    
        std::cout << "Page Allocation: "
              << max_pages
              << ", RefCount: "
              << ref_count
              << ", Page Faults: "
              << page_faults
              << " ("
              << std::fixed
              << std::setprecision(4)
              << fault_percentage
              << "%)"
              << std::endl;
        }
        return 0;
    }
