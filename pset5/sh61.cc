#include "sh61.hh"
#include <cstring>
#include <cerrno>
#include <vector>
#include <sys/stat.h>
#include <sys/wait.h>

// For the love of God
#undef exit
#define exit __DO_NOT_CALL_EXIT__READ_PROBLEM_SET_DESCRIPTION__


// struct command
//    Data structure describing a command. Add your own stuff.

struct command {
    std::vector<std::string> args;
    pid_t pid = -1;      // process ID running this command, -1 if none
    int pipefds[2] = {-1,-1}; // file descriptors for pipe
    command();
    ~command();

    void run();
};


// command::command()
//    This constructor function initializes a `command` structure. You may
//    add stuff to it as you grow the command structure.

command::command() {
}


// command::~command()
//    This destructor function is called to delete a command.

command::~command() {
}


// COMMAND EXECUTION

// command::run()
//    Creates a single child process running the command in `this`, and
//    sets `this->pid` to the pid of the child process.
//
//    If a child process cannot be created, this function should call
//    `_exit(EXIT_FAILURE)` (that is, `_exit(1)`) to exit the containing
//    shell or subshell. If this function returns to its caller,
//    `this->pid > 0` must always hold.
//
//    Note that this function must return to its caller *only* in the parent
//    process. The code that runs in the child process must `execvp` and/or
//    `_exit`.
//
//    PHASE 1: Fork a child process and run the command using `execvp`.
//       This will require creating a vector of `char*` arguments using
//       `this->args[N].c_str()`. Note that the last element of the vector
//       must be a `nullptr`.
//    PHASE 4: Set up a pipeline if appropriate. This may require creating a
//       new pipe (`pipe` system call), and/or replacing the child process's
//       standard input/output with parts of the pipe (`dup2` and `close`).
//       Draw pictures!
//    PHASE 7: Handle redirections.

int success; //global variable which is 0 upon failure, 1 on success

//Handles redirections
void redirection_helper(std::vector<std::string>& args) {
    int file_descriptor = -1; // file descriptor for redirection initially initialized to invalid
    for (size_t i = 0; i < args.size();){
        //checks if current argument is redirection operator 
        if (args[i] == "<" || args[i] == ">" || args[i] == "2>"){
            if (i+1 >= args.size()){
                //if no file name provided, exit child process and print error
                fprintf(stderr, "Error: There is no filename given for redirection \n");
                _exit(EXIT_FAILURE);
            }
            //get filename from argument after redirection operator (i+1)
            const char* filename = args[i+1].c_str();

            //checks type of redirection
            if (args[i]== "<"){
                file_descriptor = open(filename, O_RDONLY); //read only in coordination with redirection operator <
                if (file_descriptor == -1){
                    perror(filename);
                    _exit(EXIT_FAILURE);
                }
                dup2(file_descriptor, STDIN_FILENO); //redirects input to file
            }
            else if (args[i] == ">") {
                file_descriptor = open(filename, O_WRONLY| O_CREAT | O_TRUNC, 0666); //write, create, trunc (clears file) only in coordination with redirection operator >
                if (file_descriptor == -1){
                    perror(filename);
                    _exit(EXIT_FAILURE);
                }
                dup2(file_descriptor, STDOUT_FILENO); 
            }
            else if (args[i] == "2>") {
                file_descriptor = open(filename, O_WRONLY| O_CREAT | O_TRUNC, 0666); 
                if (file_descriptor == -1){
                    perror(filename);
                    _exit(EXIT_FAILURE);
                }
                dup2(file_descriptor, STDERR_FILENO); //redirects input to file
            }
            //get rid of redirection operator and file name as handled above  
            args.erase(args.begin()+i, args.begin()+i+2);
        }
        else {
            i++;
        }
    }
    //ensures file descriptor is closed after being opened
    if (file_descriptor != -1){
        close(file_descriptor);
    }
}

//run commands
void command::run() {
    assert(this->pid == -1);
    assert(this->args.size() > 0);
    //Handles the cd command in parent shell
    if (this -> args[0] == "cd"){
        if (this->args.size() < 2){
            fprintf(stderr, "cd: doesn't have argument\n"); 
            success = 0;
    }
    else {
        if (chdir(this->args[1].c_str()) == -1) {
            success = 0;
        }
        else {
            success = 1;
        }
    }
    return;
    //fprintf(stderr, "command::run not done yet\n");
}
pid_t p1 = fork();
if (p1 == -1) {
    //if fork fails
    perror("fork");
    _exit(EXIT_FAILURE);
}
else if (p1 == 0){
    //now we are in the child process
    //Handles pipelines
    //checks if read end of pipe is valid and if so redirect standard input to read from it 
    if (pipefds[0] != -1) {
        dup2(pipefds[0], STDIN_FILENO); //pipeline input
        close(pipefds[0]);
    }
    //checks if write end of pipe is valid and if so redirect standard input to write to it 
    if (pipefds[1] != -1) {
        dup2(pipefds[1], STDOUT_FILENO); //pipeline output
        close(pipefds[1]);
    }

    redirection_helper(this->args);

    //loop through arguments and prepare in a vector so that can use for execvp
    std::vector<char*> trans_args;
    for (const auto& arg: this->args){
        trans_args.push_back(const_cast<char*>(arg.c_str())); //the argument after being turned into a string must be casted to a char* as that is the input for execvp
    }
    trans_args.push_back(nullptr);
    execvp(trans_args[0], trans_args.data()); //executes command (first argument in vector), and the rest of the arguments are those for the command
    perror("execvp");
    //exit child process if execvp fails
    _exit(EXIT_FAILURE);
}
else {
    //stores child pid in parent process
    this->pid = p1;
}
}

// run_list(c)
//    Run the command *list* contained in `section`.
//
//    PHASE 1: Use `waitpid` to wait for the command started by `c->run()`
//        to finish.
//
//    The remaining phases may require that you introduce helper functions
//    (e.g., to process a pipeline), write code in `command::run`, and/or
//    change `struct command`.
//
//    It is possible, and not too ugly, to handle lists, conditionals,
//    *and* pipelines entirely within `run_list`, but in general it is clearer
//    to introduce `run_conditional` and `run_pipeline` functions that
//    are called by `run_list`. It’s up to you.
//
//    PHASE 2: Introduce a loop to run a list of commands, waiting for each
//       to finish before going on to the next.
//    PHASE 3: Change the loop to handle conditional chains.
//    PHASE 4: Change the loop to handle pipelines. Start all processes in
//       the pipeline in parallel. The status of a pipeline is the status of
//       its LAST command.
//    PHASE 5: Change the loop to handle background conditional chains.
//       This may require adding another call to `fork()`!


void run_pipeline(shell_parser pipeline) {
    int prev_pipe[2] = {-1, -1}; //used to track previous pipe data
    pid_t last_pid = -1; //tracker for last command PID
    
    auto curr_command = pipeline.first_command();
    while (curr_command){
        command* c = new command;
        auto tok = curr_command.first_token();
        while (tok) {
            c->args.push_back(tok.str());
            tok.next();
        }
     int curr_pipe[2] = {-1, -1}; //track current pipe data
     auto next_command = curr_command;
     next_command.next_command();
     bool next_command_exists = static_cast<bool>(next_command);

    //begins pipeline work by checking if next command exists and setting up pipeline if it does
     if (next_command_exists) {
        //pipeline creation and if it fails return error
        if(pipe(curr_pipe) == -1){
            perror("pipe");
            _exit(EXIT_FAILURE);
        }
     }

     c->pipefds[0] = prev_pipe[0];  //read end of past pipe assigned to input of curr command 
     c->pipefds[1] = curr_pipe[1];  //write end of current connected to output of curr command

     c->run();
     last_pid = c->pid;

    //close unused parent pipe ends after used by current command
    if(c->pipefds[1] != 1) {
        close (c->pipefds[1]);
    }
    if(c->pipefds[0] != 1) {
        close (c->pipefds[0]);
    }

    //update previoous pipe to current pipe for next iteration
    prev_pipe[0] = curr_pipe[0];
    prev_pipe[1] = curr_pipe[1];

    delete c;
    curr_command.next_command();



    }
    //close last pipes used pipe ends, the remaining parent process pipe ends are closed
    if(prev_pipe[0] != -1) {
        close (prev_pipe[0]);
    }
    if(prev_pipe[1] != -1) {
        close (prev_pipe[1]);
    }
    //only check status and waitpid for last command to complete
    if (last_pid > 0) {
        int status;
        waitpid(last_pid, &status, 0);
        //checks if process exits normally and successfully
        success = (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
}

void run_conditional(shell_parser conditional) {
    //determines if current conditional runs
    bool run = true;
    auto pipeline = conditional.first_pipeline();
    //form the BNF grammar we know that conditionals consist of pipelines connected by operators
    //we must loop through each pipeline
    while (pipeline){
        if (run){
            run_pipeline(pipeline);
        }
        //checks operation type to update run (determines if should run next command)
        if (pipeline.op() == TYPE_AND){
            //next pipeline only runs if current run is success
            run = success;
        }
        else if (pipeline.op() == TYPE_OR){
            //next pipeline only runs if current run is fail
            run = !success;
        }
        else {
            run = true;
        }
        pipeline.next_pipeline();
    }
}


void run_background(shell_parser conditional){
    //create new child process for background command
    if (fork() == 0){
        //in background run conditionals
        run_conditional(conditional);
        _exit(EXIT_SUCCESS);
    }
    //parent continues without waiting for child process to finish
}


// void run_list(shell_parser sec) {
//     //at outermost step we loop through all conditionals
//     auto conditional = sec.first_conditional();
//     while (conditional) {
//         bool background = (conditional.op() == TYPE_BACKGROUND);
//         if (background) {
//             run_background(conditional);
//         }
//         else {
//             run_conditional(conditional);
//         }
//         conditional.next_conditional();
//     }
// }


void run_list(shell_parser sec) {
    shell_parser condsec = sec.first_conditional();
    while (condsec) {
        if (condsec.op() != TYPE_BACKGROUND) {
            run_conditional(condsec);
        } else {
            pid_t p = fork();
            assert(p >= 0);
            if (p == 0) {
                run_conditional(condsec);
            }
        }
        condsec.next_conditional();
    }
}


int main(int argc, char* argv[]) {
    FILE* command_file = stdin;
    bool quiet = false;

    // Check for `-q` option: be quiet (print no prompts)
    if (argc > 1 && strcmp(argv[1], "-q") == 0) {
        quiet = true;
        --argc, ++argv;
    }

    // Check for filename option: read commands from file
    if (argc > 1) {
        command_file = fopen(argv[1], "rb");
        if (!command_file) {
            perror(argv[1]);
            return 1;
        }
    }

    // - Put the shell into the foreground
    // - Ignore the SIGTTOU signal, which is sent when the shell is put back
    //   into the foreground
    claim_foreground(0);
    set_signal_handler(SIGTTOU, SIG_IGN);

    char buf[BUFSIZ];
    int bufpos = 0;
    bool needprompt = true;

    while (!feof(command_file)) {
        // Print the prompt at the beginning of the line 
        if (needprompt && !quiet) {
            printf("sh61[%d]$ ", getpid());
            fflush(stdout);
            needprompt = false; 
        }
 
        // Read a string, checking for error or EOF
        if (fgets(&buf[bufpos], BUFSIZ - bufpos, command_file) == nullptr) {
            if (ferror(command_file) && errno == EINTR) {
                // ignore EINTR errors
                clearerr(command_file);
                buf[bufpos] = 0;
            } else {
                if (ferror(command_file)) {
                    perror("sh61");
                }
                break;
            }
        }

        // If a complete command line has been provided, run it
        bufpos = strlen(buf);
        if (bufpos == BUFSIZ - 1 || (bufpos > 0 && buf[bufpos - 1] == '\n')) {
            run_list(shell_parser{buf});
            bufpos = 0;
            needprompt = 1;
        }

        // Handle zombie processes and/or interrupt requests
        //when child process finishes it is zombie process until parent reads its exit status
        //checks for any exitted child process and prevents parent from blocking if child hasn't exitted
        //if child exits, cleans process and removes zombie state, if none exit then loop ends
        //-1 matches any child process 
        while (waitpid(-1, nullptr, WNOHANG) > 0) {
        }
    }

    return 0;
}
