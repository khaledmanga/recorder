#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  int command_pipe[2];
  int result_pipe[2];

  pipe(command_pipe);
  pipe(result_pipe);

  pid_t pid = fork();

  if (pid == 0) {
    char *args[] = {"bash", NULL};
    execvp(args[0], args);
    close(command_pipe[1]);
    close(result_pipe[0]);
  } else {
    close(command_pipe[0]);
    close(result_pipe[1]);
    waitpid(pid, NULL, 0);
  }

  return 0;
}
