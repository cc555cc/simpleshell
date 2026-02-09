// This is the code skeleton for Lab 2. If you do not need it, you may also build your code from scratch.

/*
Lab 2 – A Simple Shell

Requirements (Refer to the document for accuracy and details):
- internal commands: cd, clr, dir, environ, echo, help, pause, quit
- external commands: fork + exec
- redirection: <, >, >> (stdout redirection also for internal: dir/environ/echo/help)
- background: '&' at end => do not wait
- batch input: myshell batchfile (EOF => exit)
- env:
    shell=<fullpath>/myshell  (set in main)
    parent=<fullpath>/myshell (set in child before exec)
- prompt includes current directory

*/

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <stdbool.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>



#define MAX_LINE 1024
#define MAX_ARGS 128
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

FILE *redirect_file = NULL; //global variable to store the file for redirection, used in redirection handler and internal command handlers

//Function declarations (forward declarations)//
static int process_line(char *line);
static int external_command_handler(char *tokens[], int numTokens, bool background);
static void cd_handler(char *tokens[], int numTokens);
static void clr_handler(void);
static void dir_handler(char *tokens[], int numTokens);
static void environ_handler(void);
static void echo_handler(char *tokens[], int numTokens);
static void help_handler(void);
static void pause_handler(void);
static char *missing_arg(void);

static void reap_zombies(void) {
    while (waitpid(-1, NULL, WNOHANG) > 0){} //loop as long as waitpid returns a positive value//
}

/*
-clean the input
-tokenize input
-parse the command
-identify the command type
-execute
-control the shell
*/
static int process_line(char *line) {
    char *tokens[MAX_ARGS]; //assuming the maxmium number of tokens is 128//
    int numTokens = 0;
    bool background = false; //flag for background execution//

    //#1 clean the line//
    //remove trailing new line character//
    if(line[strlen(line)-1] == '\n'){
        line[strlen(line)-1] = '\0';
    }

    //check for empty line//
    bool is_Empty = true;
    for(int i = 0; line[i] != '\0'; i++){
        if(line[i] != ' ' && line[i] != '\t'){
            is_Empty = false;
            break;
        }
    }

    if(is_Empty){
        fprintf(stderr, "invalid command\n");
        return 1; //ignore the line and continue//
    }

    //#2 tokenize the input//
    char *token = strtok(line, " \t"); //extract the first token//
    while(token != NULL && numTokens < MAX_ARGS - 1){ //as long as there are tokens//
        tokens[numTokens++] = token;  //storing token and increment token counter//
        token = strtok(NULL, " \t"); //move on to the next token//
    }
    tokens[numTokens] = NULL; //NULL-terminate for execvp

    for(int i = 0; i < numTokens; i++){
        printf("%s ", tokens[i]);
    }

    //#3 parse the command//

    //check for background execution (&)//
    if(numTokens > 0 && strcmp(tokens[numTokens-1], "&") == 0){ //check for & at the end of the tokens//
        background = true;
        numTokens--; //remove & from tokens//
        tokens[numTokens] = NULL;
    }

    //identify redirection operator and file//
    int saved_stdout = -1;
    int saved_stdin = -1;
    
    for(int i = 0; i < numTokens; i++){
        if(i + 1 < numTokens){
            if(strcmp(tokens[i], ">") == 0){  
                redirect_file = fopen(tokens[i+1], "w"); //open the file for writing//
                if(redirect_file == NULL){
                    perror("fopen failed");
                    return 1;
                }
                saved_stdout = dup(STDOUT_FILENO); //save the current stdout//
                if(dup2(fileno(redirect_file), STDOUT_FILENO) == -1){
                    perror("dup2 failed");
                    return 1;
                }
                numTokens = i; //truncate tokens at redirection operator//
                tokens[numTokens] = NULL;
                break;
            }else if(strcmp(tokens[i], ">>") == 0){  
                redirect_file = fopen(tokens[i+1], "a"); //open the file for appending//
                if(redirect_file == NULL){
                    perror("fopen failed");
                    return 1;
                }
                saved_stdout = dup(STDOUT_FILENO); //save the current stdout//
                if(dup2(fileno(redirect_file), STDOUT_FILENO) == -1){
                    perror("dup2 failed");
                    return 1;
                }
                numTokens = i; //truncate tokens at redirection operator//
                tokens[numTokens] = NULL;
                break;
            }else if(strcmp(tokens[i], "<") == 0){
                redirect_file = fopen(tokens[i+1], "r"); //open the file for reading//
                if(redirect_file == NULL){
                    perror("fopen failed");
                    return 1;
                }
                saved_stdin = dup(STDIN_FILENO);
                if(dup2(fileno(redirect_file), STDIN_FILENO) == -1){
                    perror("dup2 failed");
                    return 1;
                }
                numTokens = i; //truncate tokens at redirection operator//
                tokens[numTokens] = NULL;
                break;
            }
        }
    }    
    
    //internal commands: cd, clr, dir, environ, echo, help, pause, quit//
    //compare the tokens to internal commands using strcmp(A,B)//
    if (strcmp(tokens[0], "quit") == 0) {
        return 0; //immediately exit the shell//
    } else if (strcmp(tokens[0], "cd") == 0) {
        cd_handler(tokens, numTokens);
    } else if (strcmp(tokens[0], "clr") == 0) {
        clr_handler();
    }else if(strcmp(tokens[0], "dir") == 0){
        dir_handler(tokens, numTokens);
    }else if(strcmp(tokens[0], "environ") == 0){
        environ_handler();
    }else if(strcmp(tokens[0], "echo") == 0){
        echo_handler(tokens, numTokens);
    }else if(strcmp(tokens[0], "help") == 0){
        help_handler();
    }else if(strcmp(tokens[0], "pause") == 0){
        pause_handler();
    }else{ //run ecterernal command if no matching internal command, refers to external command handler//
        external_command_handler(tokens, numTokens, background);
    }   

    //restore stdout/stdin if they were redirected//
    if (redirect_file != NULL){
        fflush(stdout);
        fflush(stderr);
        if(saved_stdout != -1){
            dup2(saved_stdout, STDOUT_FILENO);
            close(saved_stdout);
        }
        if(saved_stdin != -1){
            dup2(saved_stdin, STDIN_FILENO);
            close(saved_stdin);
        }
        fclose(redirect_file);
        redirect_file = NULL;
    }
    return 1; //return 1 to continue the shell after executing the command//
}

/*
handle external commands, requires creating new process and execute the user's command in the child process
-tokens: array of tokenized command and arguments
-numTokens: number of tokens
-background: if true, don't wait for child process (& was specified)
*/
static int external_command_handler(char *tokens[], int numTokens, bool background){
    pid_t pid = fork(); //create a child process//
    if(pid == 0){ //run in child process: user's command//
        execvp(tokens[0], tokens); //changing the child process to run the first argument as command//
        perror("execvp failed"); //handle error if execvp fails//
        exit(1);
    }else if(pid > 0){ //run in parent process//
        //parent process//
        if(!background){ //if not background, wait for child//
            int status;
            waitpid(pid, &status, 0);
        }
        //if background, return immediately (child runs in background)
    }else{
        perror("fork failed");
    }
    return 0;
}

//handler functions//
/* cd command handler
move from current address to the address specified by the argument
*/
static void cd_handler(char *tokens[], int numTokens){
    if(numTokens < 2){
        fprintf(stderr, "%s", missing_arg());
        return;
    }else{
        if(chdir(tokens[1]) != 0){ //change directory//
            perror("chdir failed");
        }
    }
}

/* clr command handler
clear the terminal screen
apply ANSI escape sequences to clear the screen and fflush the output buffer
*/
static void clr_handler(void){
    printf("\033[2J\033[H"); //clear screen and move cursor to top-left//
    fflush(stdout);
}

/* dir command handler
list the contents within the current directory
*/
static void dir_handler(char *tokens[], int numTokens){
    char dir_path[PATH_MAX];
    //determine the directory to list//
    if(numTokens < 2){ //no argument provided//
        if(getcwd(dir_path, sizeof(dir_path)) == NULL){ //then list the current directory//
            perror("getcwd failed");
            return;
        }
    }else{
        char cwd[PATH_MAX];
        if (strcmp(tokens[1], ".") == 0){ //current directory//
            if(getcwd(dir_path, sizeof(dir_path)) == NULL){
                perror("getcwd failed");
                return;
            }
        }else if(strcmp(tokens[1], "~") == 0){ //home directory//
            char *home = getenv("HOME");
            if (home != NULL){
                snprintf(dir_path, sizeof(dir_path), "%s", home);
            }else{
                perror("getenv failed");
                return;
            }
        }else if(strcmp(tokens[1], "..") == 0){ //parent directory//
            if(getcwd(cwd, sizeof(cwd)) != NULL){
                snprintf(dir_path, sizeof(dir_path), "%s/..", cwd);
            }else{
                perror("getcwd failed");
                return;
            }
        }else{  //specific directory//
            snprintf(dir_path, sizeof(dir_path), "%s", tokens[1]);
        }
    }
    
    //list the contents of the directory
    DIR *dir = opendir(dir_path);
    if(dir == NULL){
        perror("opendir failed");
        return;
    }
    
    //read and print each entry in the directory//
    struct dirent *entry;
    while((entry = readdir(dir)) != NULL){
        printf("%s\n", entry->d_name);
    }
    
    closedir(dir);
}
/*
environ command handler
print all environment variables
*/
static void environ_handler(void){
    extern char **environ; //access the environment variables//

    for(char **env = environ; *env != NULL; env++){
        printf("%s\n", *env);
    }
}

/*
echo command handler
print the arguments provided by the user
*/

static void echo_handler(char *tokens[], int numTokens){
    if(numTokens < 2){
        fprintf(stderr, "%s", missing_arg());
        return;
    }else{
        for(int i = 1; i < numTokens; i++){
            printf("%s ", tokens[i]);
        }
        printf("\n");
    }
}

/*
help command handler
display the help documentation
*/
static void help_handler(void){
    printf("Help documentation for myShell:\n");
    printf("Internal commands:\n");
    printf("cd <directory> - change the current directory to <directory>\n");
    printf("clr - clear the terminal screen\n");
    printf("dir <directory> - list the contents of <directory>\n");
    printf("environ - display all environment variables\n");
    printf("echo <message> - display <message> on the terminal\n");
    printf("help - display this help documentation\n");
    printf("pause - pause the shell until 'Enter' is pressed\n");
    printf("quit - exit the shell\n");
    printf("External commands: any command not reconignized as an internal command in the shell will be treated as an external command\n");
    printf("Redirection: use <, >, >> to redirect input/output\n");
    printf("End of help documentation\n");
}

/*
pause command handler
pause the shell until any character is pressed, using getChar() to wait for key press
*/
static void pause_handler(void){
    printf("myShell is paused. Press any key to continue...\n");
    getchar(); 
}

char *missing_arg(void){
    return "your command is missing necessary arguments\n correct format: cd <directory>\n";
}

int main(int argc, char *argv[]) {
    //TODO: set environment variable "shell" to the full path of myshell
    char shell_path[PATH_MAX]; //storing the result of realpath

    if(realpath(argv[0], shell_path) != NULL){
        setenv("shell", shell_path,1);
    }



    FILE *in = stdin;
    if (argc == 2) {
        in = fopen(argv[1], "r");
        if (!in) { perror("fopen"); return 1; }
    } else if (argc > 2) {
        fprintf(stderr, "Usage: %s [batchfile]\n", argv[0]);
        return 1;
    }

    char line[MAX_LINE];
    char cwd[PATH_MAX];

    while (1) {
        reap_zombies();

        if (in == stdin) {
            if (getcwd(cwd, sizeof(cwd)) == NULL) { perror("getcwd"); break; }
            printf(">myshell:%s$ ", cwd);
            fflush(stdout);
        }

        if (!fgets(line, sizeof(line), in)) break; // EOF => exit (batch requirement)

        if (process_line(line) == 0) break;
    }

    if (in != stdin) fclose(in);
    return 0;
}


/*
========================
Guidance / Hints
Content: Chenyu NING
Email: chenyu.ning@ontariotechu.ca
Format: chatGPT (Be an honest person)

*This section contains function descriptions intended to guide you when implementing the corresponding features. 
*If you do not need this guidance, you may delete it directly. 
*Based on these descriptions, you should be able to complete this assignment independently.
========================

--------------------------------------------------
1.i cd
--------------------------------------------------
fgets(buffer, size, stdin)
    - reads an entire line from standard input stdin (until '\n' or EOF)
    - includes the '\n' character in buffer
    - returns buffer on success, NULL on failure
    - used in this shell to read a complete command entered by the user

strtok(char *str, const char *delim)
    - used to split a string using delimiters
    - *modifies the original string* (by inserting '\0')
    - this lab assumes all arguments are separated by spaces or tabs

strcmp(str1, str2)
    - compares two strings
    - returns 0 if they are exactly the same

getcwd(char *buf, size)
    - retrieves the current working directory
    - returns buf on success, NULL on failure

--------------------------------------------------
1.ii clr
--------------------------------------------------
fflush(stdout)
    - forcibly flushes the stdout buffer
    - ensures output is immediately displayed in the terminal

ANSI escape sequences
    - terminals interpret certain strings beginning with '\033' as control commands
    - commonly used for clearing the screen, moving the cursor, changing colors, etc.

Common examples:
    \033[2J        clear the screen
    \033[H         move cursor to the top-left corner
    \033[K         clear from cursor to end of line
    \033[2K        clear the entire line
    \033[row;colH  move cursor to the specified row and column
    \033[31m       red text
    \033[0m        reset styles

--------------------------------------------------
1.iii dir
--------------------------------------------------
strcat(dest, src)
    - appends src to the end of dest
    - requires dest to have sufficient space

DIR *opendir(const char *path)
    - opens a directory
    - returns DIR* on success, NULL on failure

struct dirent *readdir(DIR *dir)
    - reads an entry from the directory
    - returns a struct dirent* containing the filename and other information
    - returns NULL when no more entries are available

closedir(DIR *dir)
    - closes the directory stream and releases resources

--------------------------------------------------
1.iv environ
--------------------------------------------------
extern char **environ
    - a global variable provided by the C runtime
    - environ is a NULL-terminated array of strings
    - the environ command simply prints this array

--------------------------------------------------
1.vi help
--------------------------------------------------
fork()
    - creates a child process
    - both parent and child continue execution from the return point of fork
    - return values:
        * returns 0 in the child process
        * returns the child PID (>0) in the parent process
        * returns -1 on failure

Why must the shell use fork?
    - exec-family functions *replace the current process*
    - if the shell directly uses exec to run an external program, the shell itself will terminate
    - correct approach:
        shell (parent)
            └── fork
                  └── child -> exec external program

execvp(file, argv)
    - replaces the current process image with a new program
    - file: program name (searched in PATH)
    - argv: argument array, must be NULL-terminated
    - does not return on success, returns -1 on failure

wait(&status)
    - blocks until any child process terminates
    - status stores the child's exit status

waitpid(pid, &status, options)
    - waits for a specific child process
    - commonly used options:
        * 0        : blocking
        * WNOHANG  : non-blocking (used to reap zombie processes in background execution)

--------------------------------------------------
1.vii pause
--------------------------------------------------
getchar()
    - reads a single character from stdin
    - blocks if no input is available (used for pause)

--------------------------------------------------
1.ix shell environment
--------------------------------------------------
realpath(path, resolved_path)
    - resolves a relative path into an absolute path
    - used to set shell=<absolute_path>/myshell

setenv(name, value, overwrite)
    - sets an environment variable
    - overwrite=1 allows an existing value to be replaced

getenv(name)
    - retrieves the value of an environment variable
    - returns NULL if it does not exist

--------------------------------------------------
3. external command
--------------------------------------------------
fopen(filename, mode)
    - opens a file and returns a FILE*
    - common modes:
        "r"  read-only (error if file does not exist)
        "w"  write (create if not exists, truncate if exists)
        "a"  append (create if not exists)

FILE* vs file descriptor
    - FILE* is an abstraction provided by the C standard library
    - internally, it still interacts with the OS using file descriptors (int)
    - fileno(FILE*) retrieves the corresponding file descriptor

--------------------------------------------------
4. i/o-redirection
--------------------------------------------------
dup(fd)
    - duplicates a file descriptor
    - returns a new fd pointing to the same file

dup2(oldfd, newfd)
    - duplicates oldfd onto the specified descriptor number newfd
    - if newfd is already open, it is closed first

Core idea of redirection:
    - stdout is essentially file descriptor 1
    - by redirecting fd=1 to a file, printf will write to that file

Redirection strategy for internal commands:
    1. save the current stdout
    2. dup2 stdout to the file
    3. execute the internal command
    4. restore stdout

Redirection strategy for external commands:
    - modify stdin/stdout in the child process
    - exec the external program
    - this does not affect the parent shell

--------------------------------------------------
5. background execution
--------------------------------------------------

Zombie process
    - the child process has terminated
    - the parent process has not called wait
    - if the parent directly returns to the main loop instead of calling waitpid,
      it effectively implements background execution

waitpid(-1, NULL, WNOHANG)
    - does not block the process
    - reaps any terminated child process
    - returns immediately if no child process has terminated

*/
