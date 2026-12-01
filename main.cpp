#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>
#include <string>
#include <cstdlib>
#include <vector>

void FIFO(std::vector<unsigned long long>& allocated_pages, unsigned long long page_num) {
	
	allocated_pages.erase(allocated_pages.begin());

	allocated_pages.push_back(page_num);
}

void LRU(std::vector<unsigned long long>& allocated_pages, unsigned long long page_num, int index) {
	
	if (index == -1) {
		index = 0;
	} 
	allocated_pages.erase(allocated_pages.begin() + index);

	allocated_pages.push_back(page_num);
}

void CLOCK(std::vector<unsigned long long>& allocated_pages,
 unsigned long long page_num, int& clock_pointer, std::vector<int>& reference) {

	while (reference[clock_pointer] == 1) {

		reference[clock_pointer] = 0;
		
		clock_pointer++;
		if (clock_pointer >= allocated_pages.size()) {
			clock_pointer = 0;
		}
	}

	allocated_pages[clock_pointer] = page_num;

	reference[clock_pointer] = 1;
	
	clock_pointer++;
	if (clock_pointer >= allocated_pages.size()) {
		clock_pointer = 0;
	}
}

void LFU(std::vector<unsigned long long>& allocated_pages,
 unsigned long long page_num, std::vector<int>& frequency) {
	
	int least = frequency[0];
	int position = 0;

	for (int i = 0; i < allocated_pages.size(); i++) {
		if (frequency[i] < least) {
			position = i;
			least = frequency[i];
		}
	}
	allocated_pages[position] = page_num;
	frequency[position] = 1;
}

int main(int argc, char* argv[]) {
    
    std::string policy = "";
    int page_allocation = 10;
    bool verbose = false;
    bool quiet = false;

    int i = 1;
    
    while (i < argc) {
    
	std::string arg = argv[i];
    
	if (arg == "-p") {

		if (i + 1 >= argc) {
			std::cerr << "Error: Missing policy\n";
			return 1;
		}
		
		policy = argv[i + 1];
		i += 2;
	}	
	else if (arg == "-n") {
		if (i + 1 >= argc) {
			std::cerr << "Error: Missing page allocation\n";
			return 1;
		}
		page_allocation = std::atoi(argv[i + 1]);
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
	else {
		break;
	}

    }

    if (policy != "fifo" && policy != "lru" && policy != "clock" && policy != "lfu") {

   	std::cerr << "Error: Invalid and or missing policy\n";
   	return 1;
    }

    if (page_allocation <= 0) {
	std::cerr << "Error: Invalid page allocation (less than or equal to zero)\n";
	return 1;
    }

    if (i >= argc) {
	std::cerr << "Error: missing executable\n";
	return 1;
    }
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        //char *args[] = {(char *) "ls", (char *) "-l", nullptr};
        execvp(argv[i], &argv[i]);
	
	perror("Error: execvp");
	_exit(1);
    } else {
        user_regs_struct regs;
	long page_size = sysconf(_SC_PAGESIZE);

	std::vector<unsigned long long> allocated_pages;
	unsigned long long instruction_count = 0;
	unsigned long long page_fault_count = 0;

	unsigned long long previous_page = 0;
	std::vector<int> reference;
	int clock_pointer = 0;

	std::vector<int> frequency;
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);
	if (quiet == false) {
        	perror("After first wait in parent");
	}
        ptrace((__ptrace_request) PTRACE_SETOPTIONS, ch_pid, nullptr, PTRACE_O_TRACESYSGOOD);
	if (quiet == false) {
        perror("After PTRACE_SETOPTIONS");
        }
	// Start tracing at the (first) system call of the child process
        ptrace((__ptrace_request) PTRACE_CONT, ch_pid, nullptr, nullptr);
        if (quiet == false) {
		perror("After PTRACE_CONT");
        }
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
		
	    instruction_count++;

	    int page_index = -1;

	    for (int j = 0; j < allocated_pages.size(); j++) {
		if (allocated_pages[j] == page_num) {
			page_index = j;
			break;
		}
	   
	    }
	    if (page_index == -1) {
		page_fault_count++;
	    
		if (allocated_pages.size() < page_allocation) {
			allocated_pages.push_back(page_num);
			reference.push_back(1);
			frequency.push_back(1);
		}
		else if (policy == "fifo") {
			FIFO(allocated_pages, page_num);
		}
		else if (policy == "lru") {
			LRU(allocated_pages, page_num, page_index);
		}
		else if (policy == "clock") {
			CLOCK(allocated_pages, page_num, clock_pointer, reference);
		}
		else if (policy == "lfu") {
			LFU(allocated_pages, page_num, frequency);
		}
	    }
	    else if (policy == "lru") {
                LRU(allocated_pages, page_num, page_index);
            }
	    else if (policy == "clock") {
		reference[page_index] = 1;
	    }
	    else if (policy == "lfu") {
		frequency[page_index] += 1;
	    }
	    // this is where I need to add in the quiet and verbose part
	    if (quiet == false) {
		if (instruction_count == 1 || page_num != previous_page) {
			std::printf("[%llu/%llu] At: %llx Page: %llx\n", instruction_count, page_fault_count, regs.rip, page_num);
		}
		else if (verbose == true) {
			std::printf("[%llu/%llu] At: %llx\n", instruction_count, page_fault_count, regs.rip);
		}
	    }
	    previous_page = page_num;
	    //std::printf("At: %llx Page: %llx\n", regs.rip, page_num);
            // Continue tracing to the next system call of the child process
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        //std::cout << "From Parent" << std::endl;
	std::cout << "Instruction Count: " << instruction_count << std::endl;
	std::cout << "Page Fault Count: " << page_fault_count << std::endl;
}
    return 0;
}
