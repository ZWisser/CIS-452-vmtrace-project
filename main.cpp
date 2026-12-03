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

// First in First out replacement policy
void FIFO(std::vector<unsigned long long>& allocated_pages, unsigned long long page_num) {
	
	// this removes the first page that was added to the vector
	allocated_pages.erase(allocated_pages.begin());

	// this adds the new page to the end of the vector
	allocated_pages.push_back(page_num);
}

// Least Recently Used
void LRU(std::vector<unsigned long long>& allocated_pages, unsigned long long page_num, int index) {
	
	// this checks if the requested page is not already in the vector
	if (index == -1) {
		
		// this selects the least recently used page for removal
		index = 0;
	} 

	// this removes the page on the vector that was used the least
	allocated_pages.erase(allocated_pages.begin() + index);

	// this adds the new page to the end of the vector
	allocated_pages.push_back(page_num);
}

// Clock replacement policy
void CLOCK(std::vector<unsigned long long>& allocated_pages,
 unsigned long long page_num, int& clock_pointer, std::vector<int>& reference) {

	// this searches for a page with a reference of 0
	while (reference[clock_pointer] == 1) {
		
		// this gives the current page a second chance by setting its reference to 0
		reference[clock_pointer] = 0;
		
		// this moves the clock pointer to the next page
		clock_pointer++;

		// this returns the clock pointer to the beginning of the vector if it reaches the end of the vector
		if (clock_pointer >= allocated_pages.size()) {
			clock_pointer = 0;
		}
	}

	// this replaces the selected page with the new page
	allocated_pages[clock_pointer] = page_num;

	// this sets the reference of the new page to 1
	reference[clock_pointer] = 1;
	
	//this moves the clock pointer to the next page
	clock_pointer++;

	// this return the clock pointer to the beginning of the vector if it reaches the end of the vector
	if (clock_pointer >= allocated_pages.size()) {
		clock_pointer = 0;
	}
}

// Least Frequently Used replacement policy
void LFU(std::vector<unsigned long long>& allocated_pages,
 unsigned long long page_num, std::vector<int>& frequency) {
	
	// this initializes the lowest frequency to the first's page frequency
	int least = frequency[0];

	// this stores the poiting of the least frequently used page
	int position = 0;

	// this searches through the allocated pages
	for (int i = 0; i < allocated_pages.size(); i++) {

		// this checks if the current page has a lower frequency 
		if (frequency[i] < least) {

			// if so then it will update the position to the least frequenctly used page
			position = i;

			// if so then it will update the lowest recorded frequency
			least = frequency[i];
		}
	}

	// this replaces the least frequently used page with the new page
	allocated_pages[position] = page_num;

	// this initializes the frequency of the new page to 1
	frequency[position] = 1;
}

int main(int argc, char* argv[]) {

    // this initializes the default for the program    
    std::string policy = "";
    int page_allocation = 10;
    bool verbose = false;
    bool quiet = false;

    // this starts at the first command-line argument
    int i = 1;
    
    // this goes through the command-line arguments
    while (i < argc) {
	
	std::string arg = argv[i];

	// this checks for the page replacement policy
	if (arg == "-p") {

		// this checks if the policy is missing
		if (i + 1 >= argc) {
			std::cerr << "Error: Missing policy\n";
			return 1;
		}
		
		// this stores the selected replacement policy
		policy = argv[i + 1];
		i += 2;
	}	
	
	// this checks for the page allocation argument
	else if (arg == "-n") {

		// this checks if the page allocation is missing
		if (i + 1 >= argc) {
			std::cerr << "Error: Missing page allocation\n";
			return 1;
		}

		// this converts the page allocation argument into an interger
		page_allocation = std::atoi(argv[i + 1]);
		i += 2;
	}

	// this enables verbose mode
	else if (arg == "-v") {
		
		verbose = true;
		i++;
	}

	// this enables quiet mode
	else if (arg == "-q") {
		
		quiet = true;
		i++;
	}

	// this stops processing options when the executable is reached
	else {
		break;
	}

    }

    // this checks if the replacement policy is valid
    if (policy != "fifo" && policy != "lru" && policy != "clock" && policy != "lfu") {

   	std::cerr << "Error: Invalid and or missing policy\n";
   	return 1;
    }

    // this checks if the page allocation is greater than 0
    if (page_allocation <= 0) {
	std::cerr << "Error: Invalid page allocation (less than or equal to zero)\n";
	return 1;
    }

    // this checks if an executable was provided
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
	
	// this reports an error if the executable has failed to start
	perror("Error: execvp");
	_exit(1);
    } else {
	
	// this stores the register information of the child process
        user_regs_struct regs;

	// this retrieves the page size of the system
	long page_size = sysconf(_SC_PAGESIZE);

	// this stores the pages that are currently allocated
	std::vector<unsigned long long> allocated_pages;

	// this keeps track of the instruction count and page fault count
	unsigned long long instruction_count = 0;
	unsigned long long page_fault_count = 0;
	bool page_fault_dect = false;

	// this stgores the page of the previous instruction
	unsigned long long previous_page = 0;

	// these are used by the Clock replacement policy
	std::vector<int> reference;
	int clock_pointer = 0;

	// stors the access frequency for the LFU replacement policy
	std::vector<int> frequency;
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);

	// this prevents the debugging message from appearing in quiet mode
	if (quiet == false) {
        	perror("After first wait in parent");
	}
        ptrace((__ptrace_request) PTRACE_SETOPTIONS, ch_pid, nullptr, PTRACE_O_TRACESYSGOOD);

	// this prevents the debugging message from appearing in quiet mode
	if (quiet == false) {
        perror("After PTRACE_SETOPTIONS");
        }
	// Start tracing at the (first) system call of the child process
        ptrace((__ptrace_request) PTRACE_CONT, ch_pid, nullptr, nullptr);
        if (quiet == false) {
		perror("After PTRACE_CONT");
        }
	while(true) {

	    // this waits for the child process and retrieves its status
            int status;
	    pid_t who = wait(&status);

	    page_fault_dect = false;

	    // this checks if an error occured while waiting
	    if (who == -1) {
		perror("After parent wait in loop");
		break;
	    }

	    // this stopes tracing if the child exits or is terminated
	    if (WIFEXITED(status) || WIFSIGNALED(status)) {
		break;
	    }

	    // this skips the current iteraction if the child has not stopped.
	    if (WIFSTOPPED(status) == 0) {
		continue;
	    }
            // Get information about the current system call
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, nullptr, &regs);
            if (errno)
                perror("After PTRACE_GETREGS");

	    // this calcualted the page number using the instruction address
            unsigned long long page_num = regs.rip / page_size;
	
	    // this increases the total number of instructions traced
	    instruction_count++;

	    // a value of -1 indiciates that the page has not been found
	    int page_index = -1;

	    // this searches the allocated pages for the current page
	    for (int j = 0; j < allocated_pages.size(); j++) {
		if (allocated_pages[j] == page_num) {

			// this stores the position of the page if it is found
			page_index = j;
			break;
		}
	   
	    }

	    // this checks if the requested page is not currently allocated
	    if (page_index == -1) {

		// this increases the page fault count
		page_fault_count++;
		page_fault_dect = true;
	    
		// this checks if the there is still room to allocate another page
		if (allocated_pages.size() < page_allocation) {

			// this addes the new page without replacing an existing
			allocated_pages.push_back(page_num);

			// this intiializes the reference and frequency of the new page
			reference.push_back(1);
			frequency.push_back(1);
		}

		// if the allocation is full and the selected replacement polcy is used to replace an existing page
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

	    // if the page is already allocated, LRU moves it to the end of the vector to mark it as the most recently used page
	    else if (policy == "lru") {
                LRU(allocated_pages, page_num, page_index);
            }

	    // if the page is already allocated, Clock sets its reference to 1
	    else if (policy == "clock") {
		reference[page_index] = 1;
	    }

	    // if the page is already allocated, LFU increases its frequency
	    else if (policy == "lfu") {
		frequency[page_index] += 1;
	    }

	    // this prevents instruction tracing output when quiet mode is enabled
	    if (quiet == false) {

		// this displays the instruction address and page number for the first instruction or when the page changes
		if (instruction_count == 1 || page_num != previous_page) {
			std::printf("[%llu/%llu] At: %llx Page: %llx\n", instruction_count, page_fault_count, regs.rip, page_num);
		}

		// verbose mode alos displays instruction on the same page
		else if (verbose == true) {
			std::printf("[%llu/%llu] At: %llx\n", instruction_count, page_fault_count, regs.rip);
		}
	    }
	    if (quiet == true) {

		// this displays the page fault number
		if (page_fault_dect == true) {
			std::printf("Page Fault #%llu at %llx\n", page_fault_count, regs.rip);
		}
	    }

	    // this stores the current page for comparison with the next instruction
	    previous_page = page_num;
	    //std::printf("At: %llx Page: %llx\n", regs.rip, page_num);
            // Continue tracing to the next system call of the child process
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }

	// this displays the final instruction cound and page fault count
        //std::cout << "From Parent" << std::endl;
	std::cout << "Instruction Count: " << instruction_count << std::endl;
	std::cout << "Page Fault Count: " << page_fault_count << std::endl;
}
    return 0;
}
