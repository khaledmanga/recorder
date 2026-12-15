
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[]) {
  if (argc < 3) {
    fprintf(stderr, "Usage: ./main <action> <log_file> [type]\n");
    return 1;
  }

  char *action = argv[1];
  char *log_file = argv[2];

  FILE *file = fopen(log_file, "a");

  if (file == NULL) {
    perror("fopen");
    return 1;
  }

  if (strcmp(action, "start") == 0) {
    fprintf(file, "\n===== Recording started =====\n");
  } else if (strcmp(action, "stop") == 0) {
    fprintf(file, "\n===== Recording stopped =====\n");
  } else if (strcmp(action, "append") == 0) {
    if (argc != 4) {
      fprintf(stderr, "Missing message type\n");
      fclose(file);
      return 1;
    }

    int ch;

    fprintf(file, "[%s] ", argv[3]);

    while ((ch = getchar()) != EOF) {
      fputc(ch, file);
    }

    fputc('\n', file);
  } else if (strcmp(action, "tee") == 0) {
    int ch;

    while ((ch = getchar()) != EOF) {
      fputc(ch, stdout);
      fputc(ch, file);
    }

    fflush(stdout);
  } else {
    fprintf(stderr, "Unknown action: %s\n", action);
    fclose(file);
    return 1;
  }

  fclose(file);
  return 0;
}
