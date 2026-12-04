#include "executor.h"
#include "parser.h"
#include "shell.h"

#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static void init_signals(void) {
  struct sigaction sa = {.sa_handler = SIG_IGN};
  sigemptyset(&sa.sa_mask);
  sigaction(SIGINT, &sa, NULL);
}

static void reap_background_jobs(void) {
  int status;
  pid_t pid;
  while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    printf("[bg] pid %d exited (%d)\n", pid,
           WIFEXITED(status) ? WEXITSTATUS(status) : -1);
  }
}

static void print_prompt(void) {
  char cwd[MAX_PATH_LEN];
  if (getcwd(cwd, sizeof(cwd))) {
    printf("%s:%s$ ", SHELL_NAME, cwd);
  } else {
    printf("%s$ ", SHELL_NAME);
  }
  fflush(stdout);
}

int main(void) {
  char line[MAX_INPUT_LEN];
  init_signals();

  while (1) {
    reap_background_jobs();
    print_prompt();
    if (fgets(line, sizeof(line), stdin) == NULL) {
      printf("\n");
      break;
    }

    Pipeline *pl = parse_line(line);
    if (!pl) {
      continue;
    }

    int status = execute_pipeline(pl);
    free_pipeline(pl);

    if (status == SHELL_EXIT_REQUESTED) {
      break;
    }
  }
  return SHELL_OK;
}