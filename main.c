#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  pid_t pid = fork();

  if (pid == 0) {
    char *args[] = {"bash", NULL};
    execvp(args[0], args);
  }

  waitpid(pid, NULL, 0);

  return 0;
}
