#define _POSIX_C_SOURCE 200809L
#include "common.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;

static int64_t millis(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int launch(char **argv, int fd[4], pid_t *pid) {
  posix_spawnattr_t attr;
  posix_spawn_file_actions_t actions;
  int rc = posix_spawnattr_init(&attr);
  if (rc) return rc;
  rc = posix_spawn_file_actions_init(&actions);
  if (!rc) {
    rc = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
    if (!rc) rc = posix_spawnattr_setpgroup(&attr, 0);
    if (!rc) rc = posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    if (!rc) rc = posix_spawn_file_actions_adddup2(&actions, fd[1], 1);
    if (!rc) rc = posix_spawn_file_actions_adddup2(&actions, fd[3], 2);
    for (int i = 0; i < 4 && !rc; i++)
      rc = posix_spawn_file_actions_addclose(&actions, fd[i]);
    if (!rc) rc = posix_spawnp(pid, argv[0], &actions, &attr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
  }
  posix_spawnattr_destroy(&attr);
  return rc;
}

FN(runProcess) {
  REQUIRE(args[0]->type == OBJ_LIST && LIST(args[0])->size, "Expected nonempty argv.");
  double timeout = args[1]->type == OBJ_NUMBER_INT ? (double)((Number*)args[1])->as.i :
                   args[1]->type == OBJ_NUMBER_FLOAT ? ((Number*)args[1])->as.f : 0;
  REQUIRE(timeout > 0 && timeout <= 86400, "Expected timeout in (0,86400] seconds.");
  List *items = LIST(args[0]);
  for (size_t i = 0; i < items->size; i++)
    REQUIRE(textArg(items->objects[i]), "Invalid process argument.");
  char **argv = calloc(items->size+1, sizeof(char*));
  if (!argv) return NULL;
  for (size_t i = 0; i < items->size; i++) argv[i] = STR(items->objects[i])->value;
  int fd[4] = {-1,-1,-1,-1};
  pid_t pid;
  int rc = 0;
  if (pipe(fd) || pipe(fd+2)) rc = errno;
  else if (fd[0] <= 2 || fd[2] <= 2) rc = EBADF;
  else rc = launch(argv, fd, &pid);
  free(argv);
  if (rc) {
    for (int i = 0; i < 4; i++) if (fd[i] >= 0) close(fd[i]);
    return FAIL(strerror(rc));
  }
  close(fd[1]);
  close(fd[3]);
  struct pollfd streams[2] = {{fd[0], POLLIN, 0}, {fd[2], POLLIN, 0}};
  Buffer output[2] = {{0}};
  int64_t deadline = millis() + (int64_t)(timeout*1000);
  int status = 0;
  // Keep the group leader unreaped while descendants can still hold pipes open.
  for (;;) {
    bool drained = streams[0].fd < 0 && streams[1].fd < 0;
    if (drained) {
      pid_t got = waitpid(pid, &status, WNOHANG);
      if (got == pid) break;
      if (got < 0 && errno != EINTR) { rc = errno; break; }
    }
    int64_t left = deadline - millis();
    if (left <= 0) { rc = ETIMEDOUT; break; }
    int ready = poll(streams, 2, drained && left > 5 ? 5 : (int)left);
    if (ready < 0) {
      if (errno == EINTR) continue;
      rc = errno;
      break;
    }
    for (int i = 0; i < 2; i++) {
      if (!streams[i].revents) continue;
      char buf[8192];
      ssize_t n = read(streams[i].fd, buf, sizeof buf);
      if (n < 0) { if (errno != EINTR) rc = errno; }
      else if (n == 0) { close(streams[i].fd); streams[i].fd = -1; }
      else if (!append(&output[i], buf, n)) rc = EFBIG;
    }
    if (rc) break;
  }
  if (rc) {
    if (rc != ECHILD) {
      kill(-pid, SIGKILL);
      while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    for (int i = 0; i < 2; i++) {
      if (streams[i].fd >= 0) close(streams[i].fd);
      free(output[i].data);
    }
    return FAIL(strerror(rc));
  }
  int code = WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
  return triple(OBJ(initInt(code)), finish(output), finish(output+1));
}

void init_process(SymbolTable *table) { BIND("process_run", runProcess, 2); }
